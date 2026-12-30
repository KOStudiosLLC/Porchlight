#ifndef _GNU_SOURCE
#define _GNU_SOURCE   // fopencookie
#endif
#include "themeMake.h"
#ifndef HOME_GUEST
#include <malloc.h>
#include <new>
#include <nds.h>
#include <reent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include "Texture.h"
#include "fontHandler.h"
#include "language.h"
#include "themePackIo.h"
#include "ThemeTextures.h"
#include "../navCatalogue.h"
#include "../navTrace.h"

namespace {
constexpr uint32_t Piece = 16384;            // of the card a step: about 7 ms on a console
constexpr uint32_t Largest = 240 * 1024;     // a wallpaper's file is 60 to 220 KB; what is larger is left out
constexpr uint32_t Stack = 16384;            // coverLoad.cpp's
constexpr uint32_t StepUs = 3000;            // looking for files, a step (NavFolderPreview::StepBudgetMs)
constexpr char Own = 1, Next = 2;            // in asked: the theme's folder; between the names, and "\n" after the third
constexpr uint32_t Head = 512;               // of a font: where everything is
// A file of which only the beginning and the end were read; between them there is nothing.
struct Parts {
	const uint8_t *in;
	uint32_t size, from, at;
	static ssize_t read(void *self, char *to, size_t n)
	{
		Parts &p = *static_cast<Parts *>(self);
		const bool head = p.at < Head;
		if (!head && p.at < p.from) return 0;
		n = std::min<size_t>(n, (head ? std::min(Head, p.size) : p.size) - std::min(p.at, p.size));
		memcpy(to, p.in + (head ? p.at : Head + p.at - p.from), n);
		p.at += n;
		return n;
	}
	template <class Offset> static int seek(void *self, Offset *to, int whence)
	{
		Parts &p = *static_cast<Parts *>(self);
		const int64_t at = *to + (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (int64_t)p.at : (int64_t)p.size);
		if (at < 0 || at > 0x7FFFFFFF) return -1;
		*to = p.at = at;
		return 0;
	}
};
// What a theme with room for the photo asks for in place of the plain one (ThemeTextures.cpp, renderPhoto()).
const char *const photos[][2] = {{"/background/top", "/background/top_photo"},
	{"/ui/Lshoulder", "/ui/Lshoulder_photo"}, {"/ui/Lshoulder_greyed", "/ui/Lshoulder_photo_greyed"},
	{"/ui/Rshoulder", "/ui/Rshoulder_photo"}, {"/ui/Rshoulder_greyed", "/ui/Rshoulder_photo_greyed"}};
const char *const kinds[] = {".grf", ".png", ".bmp"};   // Texture::extensions, in its order
}

void themeWishAdd(std::string &asked, const std::string &a, const std::string &b, const std::string &c)
{
	const std::string &own = tfn().uiDirectory();
	const bool builtIn = own == tfn().fallbackDirectory();   // then only the first name is the theme's own
	const std::string *const names[] = {&a, &b, &c};
	for (int i = 0; i < 3; ++i) {
		const std::string &n = *names[i];
		if ((!i || !builtIn) && n.compare(0, own.size(), own) == 0 && n.size() > own.size()) (asked += Own).append(n, own.size(), std::string::npos);
		else asked += n;
		asked += i < 2 ? Next : '\n';
	}
}

ThemeMaker::ThemeMaker(const std::string &theme, const std::string &asked, bool photo, uint64_t key, uint32_t stamp)
	: files_(theme), asked_(asked), photo_(photo), key_(key), stamp_(stamp), stack_(new (std::nothrow) uint8_t[Stack]) {}
ThemeMaker::ThemeMaker(ThemePack::Recorder &&rec, uint64_t key, uint32_t stamp)
	: ThemeMaker("", "", false, key, stamp)
{
	rec_ = std::move(rec);
	phase_ = Phase::Next;                             // no name is asked for: the pack is next
}

ThemeMaker::~ThemeMaker()
{
	if (running_) threadJoin(&thread_);
	if (f_) fclose(f_);
	free(in_);
	free(out_);
}

void ThemeMaker::hurry()
{
	hurry_ = true;
	if (running_) threadJoin(&thread_);
	running_ = false;
}

uint32_t ThemeMaker::held() const { return rec_.bytes() + room_ + (in_ ? bytes_ : 0u) + Stack; }

ThemeMaker::State ThemeMaker::ends(State s)
{
	phase_ = Phase::Over;
	rec_.clear();
	return state_ = s;
}

bool ThemeMaker::next()
{
	if (at_ >= asked_.size()) {
		if (!photo_ || plain_ || asked_.empty()) return false;
		plain_ = true;                                // last of all the wallpaper without the photo (ThemeTextures::loadPlainTop)
		name_[0] = files_.uiDirectory() + photos[0][0];
		name_[1] = files_.fallbackDirectory() + photos[0][0];
		name_[2].clear();
		which_ = 0;
		return true;
	}
	for (std::string &n : name_) {
		const size_t end = asked_.find_first_of("\2\n", at_);
		if (end == std::string::npos) { at_ = asked_.size(); return false; }
		n = asked_[at_] == Own ? files_.uiDirectory() + asked_.substr(at_ + 1, end - at_ - 1) : asked_.substr(at_, end - at_);
		at_ = end + 1;
	}
	const std::string &own = files_.uiDirectory(), &other = files_.fallbackDirectory();
	for (const auto &p : photos) if (name_[0] == own + p[0] || name_[0] == own + p[1]) {
		const bool top = &p == photos;
		name_[2] = photo_ ? other + p[top] : "";
		name_[1] = photo_ ? own + p[0] : other + p[0];
		name_[0] = own + p[photo_];
		break;
	}
	which_ = 0;
	return true;
}

ThemeMaker::Found ThemeMaker::find(const uint32_t from)
{
	struct stat st;
	for (; which_ < 9; ++which_) {
		if (name_[which_ / 3].empty()) continue;
		if (navTicksToUs(navTicks() - from) >= StepUs) return Found::Later;   // a file that is not there costs a walk through its folder
		f_ = fopen((name_[which_ / 3] + kinds[which_ % 3]).c_str(), "rb");
		if (!f_) continue;
		setvbuf(f_, NULL, _IONBF, 0);
		bytes_ = fstat(fileno(f_), &st) == 0 ? (uint32_t)st.st_size : 0u;
		got_ = 0;
		return Found::Yes;
	}
	return Found::No;
}

// Below the menu's own thread: it runs only while that one waits.
void ThemeMaker::launch(Work work)
{
	work_ = work;
	known_ = good_ = done_ = false;
	running_ = true;
	threadPrepare(&thread_, below, this, stack_.get() + Stack, MAIN_THREAD_PRIO + 8);
	threadAttachLocalStorage(&thread_, nullptr);
	threadStart(&thread_);
}

int ThemeMaker::below(void *self)
{
	ThemeMaker &m = *static_cast<ThemeMaker *>(self);
	if (m.work_ == Work::Font) {
		Parts file{m.in_, m.bytes_, m.from_, 0};
		if (FILE *const f = fopencookie(&file, "rb", {Parts::read, nullptr, Parts::seek, nullptr})) {
			themePackAddFont(m.rec_, f, m.name_[0].c_str());
			fclose(f);
		}
	} else if (m.work_ == Work::Pack) {
		if (FILE *const f = fmemopen(m.out_, m.room_, "w+b")) {
			setvbuf(f, NULL, _IONBF, 0);
			m.good_ = m.rec_.writePacked(f, m.key_, m.stamp_);
			m.good_ = fclose(f) == 0 && m.good_;
		}
	} else {
		const Texture t(m.in_, m.bytes_);
		m.known_ = t.type() != TextureType::Unknown;
		m.good_ = m.known_ && t.texture();
		if (m.good_) themePackAdd(m.rec_, t, m.name_[0], m.name_[1], m.name_[2]);
		const std::string is = m.name_[0].substr(std::min(m.name_[0].size(), m.files_.uiDirectory().size()));
		const int wall = is == "/background/top" || is == "/background/top_photo" ? 1 : is == "/background/bottom" ? 2 : 0;
		if (m.good_ && wall && !m.plain_ && ThemeTextures::mainColourAdd(m.own_, t)) m.seen_ = m.seen_ | wall;
	}
	m.done_ = true;
	return 0;
}

bool ThemeMaker::some(uint32_t of)
{
	const uint32_t n = std::min(Piece, of - got_);
	if (fread(in_ + got_, 1, n, f_) != n) return false;
	got_ += n;
	return true;
}

// The change finds it missing and reads it from its file.
ThemeMaker::State ThemeMaker::leaveOut(Phase then)
{
	if (f_) fclose(f_);
	f_ = nullptr;
	free(in_);
	in_ = nullptr;
	phase_ = then;
	return state_;
}

// Beside a theme with much of its own there is not the megabyte that a first copy wants for a moment: the covers give way, once.
bool ThemeMaker::room()
{
	if (themePackRoom()) return true;
	if (lent_) return false;
	lent_ = true;
	return navStoreLends() && themePackRoom();
}

ThemeMaker::State ThemeMaker::step()
{
	if (phase_ == Phase::Over) return state_;
	if (running_) {
		if (!done_ && !hurry_) return state_;
		threadJoin(&thread_);
		running_ = false;
	}
	const uint32_t from = navTicks();
	for (;;) switch (phase_) {
	case Phase::Words:
		if (!stack_ || !room()) return ends(State::NoRoom);
		themePackInto(&rec_);
		langThemeCame(false);
		themePackInto(nullptr);
		phase_ = Phase::SmallFont;
		return state_;
	case Phase::SmallFont:
	case Phase::LargeFont: {
		large_ = phase_ == Phase::LargeFont;
		if (!room()) return ends(State::NoRoom);
		themePackInto(&rec_);
		name_[0] = fontToCopy(files_, large_);
		themePackInto(nullptr);
		phase_ = name_[0].empty() ? Phase::FontDone : Phase::FontHead;
		return state_;
	}
	case Phase::FontHead: {
		struct stat st;
		f_ = fopen(name_[0].c_str(), "rb");
		in_ = f_ ? static_cast<uint8_t *>(themePackTry(Head)) : nullptr;
		got_ = 0;
		if (!in_ || fstat(fileno(f_), &st) != 0 || (setvbuf(f_, NULL, _IONBF, 0), !some(Head))) return leaveOut(Phase::FontDone);
		// As FontGraphic::read(): the letters' size and number, and where their widths begin. The maps are the last thing in the file.
		const auto word = [this](uint32_t at) { uint32_t w; memcpy(&w, in_ + at, 4); return w; };
		const uint32_t letters = word(0x14 + in_[0x14]) - 0x10, widths = word(0x24);
		bytes_ = st.st_size;
		from_ = letters <= ThemePackFontTiles || widths < 8 + Head ? Head : (widths - 8) & ~511u;
		if (from_ >= bytes_ || bytes_ - from_ > Largest) return leaveOut(Phase::FontDone);
		uint8_t *const all = static_cast<uint8_t *>(themePackTry(Head + ((bytes_ - from_ + 511u) & ~511u)));
		if (!all) return leaveOut(Phase::FontDone);
		memcpy(all, in_, Head);
		free(in_);
		in_ = all;
		if (fseek(f_, from_, SEEK_SET) != 0) return leaveOut(Phase::FontDone);
		phase_ = Phase::FontRead;
		return state_;
	}
	case Phase::FontRead:
		if (!some(Head + bytes_ - from_)) return leaveOut(Phase::FontDone);
		if (got_ < Head + bytes_ - from_) return state_;
		fclose(f_);
		f_ = nullptr;
		phase_ = Phase::FontDone;
		launch(Work::Font);
		return state_;
	case Phase::FontDone:
		free(in_);
		in_ = nullptr;
		phase_ = large_ ? Phase::Next : Phase::LargeFont;
		return state_;
	case Phase::Next:
		if (next()) { phase_ = Phase::Find; break; }
		if (!stack_ || !room()) return ends(State::NoRoom);
		room_ = std::min<uint32_t>(rec_.bytes() + 65536u, 384u * 1024u);   // packed it is a quarter
		out_ = static_cast<uint8_t *>(themePackTry(room_));
		if (!out_ && !lent_ && (lent_ = true, navStoreLends())) out_ = static_cast<uint8_t *>(themePackTry(room_));
		if (!out_) return ends(State::NoRoom);
		phase_ = Phase::Packed;
		launch(Work::Pack);
		return state_;
	case Phase::Find:
		switch (find(from)) {
		case Found::Later: return state_;
		case Found::No: themePackAdd(rec_, Texture(nullptr, 0), name_[0], name_[1], name_[2]);   // no such file: that is known as well
			phase_ = Phase::Next; break;
		case Found::Yes: phase_ = Phase::Read; break;
		}
		if (navTicksToUs(navTicks() - from) < StepUs) break;
		return state_;
	case Phase::Read:
		if (!in_) {
			if (!room()) return ends(State::NoRoom);
			in_ = bytes_ && bytes_ <= Largest ? static_cast<uint8_t *>(themePackTry((bytes_ + 511u) & ~511u)) : nullptr;
		}
		if (!in_ || !some(bytes_)) return leaveOut(Phase::Next);
		if (got_ < bytes_) return state_;
		fclose(f_);
		f_ = nullptr;
		if (!room()) return ends(State::NoRoom);   // several passes since it was asked, and the thread cannot be refused
		phase_ = Phase::Unpack;
		launch(Work::Picture);
		return state_;
	case Phase::Unpack:
		free(in_);
		in_ = nullptr;
		phase_ = known_ ? Phase::Next : (++which_, Phase::Find);   // not a picture: the next name's turn, as in Texture's constructor
		break;
	case Phase::Packed: {
		ThemePack::PackedHeader h;
		memcpy(&h, out_, sizeof h);
		if (!good_ || rec_.overflow() || h.fileBytes > room_) return ends(State::Failed);
		bytes_ = h.fileBytes;
		return ends(State::Whole);
	}
	default: return ends(State::Failed);
	}
}

uint8_t *ThemeMaker::take(uint32_t &bytes)
{
	bytes = bytes_;
	uint8_t *const p = out_, *const less = static_cast<uint8_t *>(realloc(p, (bytes_ + 511u) & ~511u));
	out_ = nullptr;
	room_ = 0;
	return less ? less : p;
}
#endif
