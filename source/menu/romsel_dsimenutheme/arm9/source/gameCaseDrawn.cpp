#include "gameCaseDrawn.h"
#include "screenClock.h"
#include "navBeadInside.h"
#include "ownBox.h"
#include <optional>
#include "navBeside.h"
#include "navHomebrewTitle.h"
#include "navTitleOrder.h"
#include "iconTitle.h"
#include "navArtwork.h"
#include "navGameIdentity.h"
#include "iconCorners.h"
#include "navGameKey.h"
#include "ndsheaderbanner.h"
#include "navCatalogue.h"
#include "navTrace.h"
#include "common/firmFile.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "graphics/FontGraphic.h"
#ifdef HOME_GUEST
#include <nds.h>   // REG_VCOUNT
#endif
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

extern FontGraphic *largeFont;
#ifdef HOME_GUEST
extern volatile u32 vblankCount;
#endif

namespace GameCaseDrawn {
namespace {
using namespace NavBeads;
constexpr uint32_t Version = 5;   // of the drawing: another number is another key, so an older box is not shown again
constexpr const char *MapFile = "nitro:/graphics/beads/map.bin", *LetterFile = "nitro:/graphics/beads/letters.bin";
constexpr int AheadUs = 4000;     // of a pass of the menu at rest
bool noMap = false;   // said once: nothing is drawn in this session

// The title as it stands in the panel; a program without one goes by its file's name.
std::string titleOf(int slot) {
	const std::string title = isHomebrew[slot] ? navHomebrewSaid(slot).title : navFileOpsTitle(slot);
	if (!title.empty()) return title;
	const std::string file = navSlotFile(slot);
	return NavGameTitle::stem(file.substr(file.find_last_of('/') + 1));
}
std::u16string lettersOf(const std::string &title) { return NavTitleOrder::shaped(FontGraphic::utf8to16(title), FontGraphic::arabicForm).substr(0, TitleMost); }
int iconDot(const u8 *tiles, const u16 *palette, int x, int y) {
	const int c = tiles[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] >> (x & 1 ? 4 : 0) & 15;
	return c ? 0x8000 | palette[c] : 0;
}
void iconOf(const u8 *tiles, const u16 *palette, uint16_t *icon) {
	for (int i = 0; i < 1024; ++i) icon[i] = iconDot(tiles, palette, i & 31, i >> 5);
	IconCorners::clear(icon);   // the paper is no white ground
}

// The letters of one title: from our own face, and what that lacks from the menu's own font, brought to the same size.
struct Known { char16_t code; int16_t advance; uint8_t letter[LetterBytes]; };
struct TitleLetters final : Letters {
	std::unique_ptr<Known[]> known; int wanted = 0, read = 0; FILE *file = nullptr; uint16_t first[256] = {}, count = 0;
	~TitleLetters() { close(); }
	void close() { if (file) fclose(file); file = nullptr; }
	bool begin(const std::u16string &title) {
		std::u16string each = u".";
		for (const char16_t c : title + initials(title)) if (each.find(c) == each.npos) each += c;
		known.reset(new (std::nothrow) Known[each.size()]);
		if (!known) return false;
		for (const char16_t c : each) known[wanted++] = {c, -1, {}};
		file = fopen(LetterFile, "rb");
		uint8_t head[16];
		if (!file || fread(head, 1, 16, file) != 16 || memcmp(head, "BLET\1", 5) || head[8] != Em || head[9] != LetterW || head[10] != LetterH || head[11] != LetterBase
		    || fread(first, 2, 256, file) != 256) { close(); return true; }   // no face of our own: all in the menu's font
		count = head[6] | head[7] << 8;
		return true;
	}
	bool done() const { return read == wanted; }
	void next() {
		Known &k = known[read++];
		if (file && fromFile(k)) return;
		memset(k.letter, 0, sizeof(k.letter));
		if (largeFont) fromMenu(k);
	}
	bool fromFile(Known &k) {
		const int high = k.code >> 8;
		int lo = first[high], hi = high < 255 ? first[high + 1] : count;
		uint8_t entry[4];
		while (lo < hi) {   // the letters of one page lie in order
			const int mid = (lo + hi) >> 1;
			if (fseek(file, 528 + 4 * mid, SEEK_SET) || fread(entry, 1, 4, file) != 4) return false;
			const int code = entry[0] | entry[1] << 8;
			if (code == k.code) { k.advance = entry[2]; return !fseek(file, 528 + 4 * count + mid * LetterBytes, SEEK_SET) && fread(k.letter, 1, LetterBytes, file) == (size_t)LetterBytes; }
			if (code < k.code) lo = mid + 1; else hi = mid;
		}
		return false;
	}
	void fromMenu(Known &k) {
		FontGraphic::Letter scratch; FontGraphic::Glyph g;
		if (!largeFont->glyph(k.code, scratch, g)) return;
		const int base = std::min<int>(g.h, largeFont->capCentreRow() + 5), tall = 9;   // its capitals: 9 rows about their centre; ours: 20
		k.advance = std::min(127, (g.advance * 80 + tall / 2) / tall);
		for (int y = 0; y < LetterH; ++y) for (int x = 0; x < LetterW; ++x) {
			const int u = (x - 2) * tall * 128 / 20 - g.left * 128 + tall * 64 / 20 - 64, v = (y - LetterBase) * tall * 128 / 20 + base * 128 + tall * 64 / 20 - 64;
			const int i = u >> 7, j = v >> 7, a = u & 127, b = v & 127;
			const int t = (g.level(i, j) * (128 - a) + g.level(i + 1, j) * a) * (128 - b) + (g.level(i, j + 1) * (128 - a) + g.level(i + 1, j + 1) * a) * b;
			const int q = std::min(3, (t + 8192) >> 14);
			k.letter[(y * LetterW + x) >> 2] |= q << (6 - 2 * (x & 3));
		}
	}
	const Known *find(char16_t c) const { for (int i = 0; i < wanted; ++i) if (known[i].code == c) return known.get() + i; return nullptr; }
	int advance(char16_t c) override { const Known *k = find(c); return k && k->advance > 0 ? k->advance : k ? 40 : 0; }
	bool load(char16_t c, uint8_t *to) override { const Known *k = find(c); if (!k || k->advance <= 0) return false; memcpy(to, k->letter, LetterBytes); return true; }
	void arrange(std::u16string &line) override { NavTitleOrder::arrange(line); }
};

struct Job {
	enum class Do { Letters, Map, Colours, Title, Front, Back, BackTall, Spine, Look, Own, Made } now = Do::Letters;
	OwnBox::From from; std::unique_ptr<OwnBox::Reader> brought; u32 mark[2] = {}; u8 sides = 0;   // the pictures the program brings, if any: they come first
	char key[KeySize]; std::unique_ptr<u16[]> pixels; int row = 0; FILE *map = nullptr;
	bool apart = false;   // drawFor()'s
	bool early = false;   // front and spine are there, and are shown: the back is still being read (frontAlone)
	u32 passes = 0, time = 0, longest[11] = {};   // for the trace: calls, all of it and the longest step of each kind, in us
	std::u16string title; uint32_t seed; Rgb own;
	uint16_t icon[1024]; Picture picture; TitleLetters face; Print print{face};
	Cell cells[Width]; uint8_t place[Width * 2];
	alignas(Front) uint8_t frontRoom[sizeof(Front)]; Front *front = nullptr;
	alignas(Spine) uint8_t spineRoom[sizeof(Spine)]; Spine *spine = nullptr;
	~Job() { if (map) fclose(map); }
	void go(Do next) { now = next; row = 0; }
	bool brings() const { return now == Do::Look || now == Do::Own || now == Do::Made; }   // out of the pictures the program brings, or not known yet
	// The back's 115 rows lie at the foot of its face; from the top down they are spread over all 128.
	bool beads() {
		if (row < Height) {
			if (fseek(map, cellsAt(row), SEEK_SET) || fread(cells, 1, sizeof(cells), map) != sizeof(cells)) return false;
			if (fseek(map, placesAt(row), SEEK_SET) || fread(place, 1, sizeof(place), map) != sizeof(place)) return false;
			picture.row(cells, place, row, pixels.get() + FacePixels + (128 - Height + row) * 128); ++row;
		}
		return true;
	}
	bool spread() {
		u16 *to = pixels.get() + FacePixels;
		for (int n = 0; n < 4 && row < 128; ++n, ++row) {
			const int from = tallFrom(row);
			tallRow(row, to + (128 - Height + from) * 128, to + (128 - Height + std::min(Height - 1, from + 1)) * 128, to + row * 128);
		}
		return row == 128;
	}
	// About as much work as one row of beads, a millisecond or two: advance() makes as many as there is time for.
	enum class Step { Busy, Done, Failed, NoRoom };
	// Front, spine and back as the program brings them, the back last: nobody sees that first. One that is not there, or cannot be read, is plain, in the
	// colour round the front; without a front the box is drawn as for any other program.
	int turn = -1;
	Step ownPicture() {
		using OwnBox::Side; using Now = OwnBox::Reader::Now;
		static constexpr int Order[] = {0, 2, 1};
		if (turn >= 0) {
			const int side = Order[turn], across = side == 2 ? 16 : 128; u16 *const to = pixels.get() + side * FacePixels;
			const Now is = row ? brought->lines(2) : Now::Broken;   // (row: it was begun)
			if (is == Now::Busy) return Step::Busy;
			if (is != Now::Done) {
				if (!side) { brought.reset(); go(Do::Letters); return Step::Busy; }
				std::fill_n(to, across * 128, plain);
			}
			else if (side < 2) sides |= 1 << side;
			if (!side) plain = brought->rim();
		}
		if (++turn == 3) return Step::Done;
		const int side = Order[turn]; bool room;
		if (side == 1 && brought->has(Side::Back)) { std::fill_n(pixels.get() + FacePixels, FacePixels, plain); early = !apart; }
		row = brought->begin(Side(side), pixels.get() + side * FacePixels, side == 2 ? 16 : 128, room);
		return room ? Step::Busy : Step::NoRoom;
	}
	u16 plain = 0xFFFF;
	Step step() {
		switch (now) {
		case Do::Look:
			OwnBox::markOf(from.beside, mark);
			brought.reset(new (std::nothrow) OwnBox::Reader);
			if (brought && brought->look(from) && brought->has(OwnBox::Side::Front)) go(brought->made() ? Do::Made : Do::Own); else { brought.reset(); go(Do::Letters); }
			return Step::Busy;
		case Do::Own: return ownPicture();
		case Do::Made:   // finished on its maker's computer: only read
			switch (brought->read(pixels.get())) {
			case OwnBox::Reader::Now::Busy: return Step::Busy;
			case OwnBox::Reader::Now::Done: sides = brought->made() & 3; return Step::Done;
			default: go(Do::Own); return Step::Busy;   // it breaks off: out of the pictures
			}
		case Do::Letters:
			if (!face.done()) face.next();
			if (face.done()) { face.close(); go(Do::Map); }
			return Step::Busy;
		case Do::Map: {
			uint8_t head[1104];
			map = fopen(MapFile, "rb");
			if (!map || fread(head, 1, sizeof(head), map) != sizeof(head) || !picture.head(head)) return Step::Failed;
			go(Do::Colours);
			return Step::Busy;
		}
		case Do::Colours:
			if (plainIcon(icon)) letterIcon(print, title, seed, icon); else fillHoles(icon);
			own = paperFor(icon, seed); picture.onPaper(own);
			go(Do::Title);
			return Step::Busy;
		case Do::Title:
			front = new (frontRoom) Front(print, picture, icon, title, own);
			go(Do::Front);
			return Step::Busy;
		case Do::Front:
			for (int n = 0; n < 4 && row < 128; ++n, ++row) front->row(row, pixels.get() + row * 128);
			if (row < 128) return Step::Busy;
			spine = new (spineRoom) Spine(print, icon, title, own);
			go(Do::Spine);
			return Step::Busy;
		case Do::Back:
			if (!beads()) return Step::Failed;
			if (row == Height) go(Do::BackTall);
			return Step::Busy;
		case Do::BackTall:
			return spread() ? Step::Done : Step::Busy;
		// The back last: nobody sees that first, and it is a third of the work. The box is shown without it, in its own colour there (frontAlone).
		case Do::Spine:
			for (int n = 0; n < 4 && row < 128; ++n, ++row) spine->row(row, pixels.get() + FacePixels * 2 + row * 16);
			if (row < 128) return Step::Busy;
			std::fill_n(pixels.get() + FacePixels, FacePixels, u16(0x8000 | own.r >> 3 | (own.g >> 3) << 5 | (own.b >> 3) << 10)); early = !apart;
			closeUp(icon, print.mask, picture.mx, picture.my);
			oneColour(icon, own, picture.icon);
			go(Do::Back);
			return Step::Busy;
		}
		return Step::Failed;
	}
};
static_assert(sizeof(Print::mask) >= CloseUpRoom, "closeUp() works in it");
std::unique_ptr<Job> job;

// The finished box: shown out of memory until its file is whole. at: bytes of the file written, its head included.
struct Finished { std::unique_ptr<u16[]> pixels; char key[KeySize]; size_t at; u32 mark[2]; u8 sides; } finished{};
// What is known of each row's program: its box is on the card, it has art of its own, or neither.
enum class Has : u8 { Unknown, Box, Art, None };
struct Row { char key[KeySize]; Has has; u8 looked, sides; } rowOf[40];
#ifdef HOME_GUEST
// Home keeps no file that says which sides a box has: the last few it made, for a row that is left and comes back.
struct { char key[KeySize]; u8 sides; } told[8]; unsigned toldNext = 0;
u8 toldOf(const char *key) { for (const auto &t : told) if (!strcmp(t.key, key)) return t.sides; return 0; }
void tell(const char *key, u8 sides) {
	auto *to = &told[0]; while (to < told + 8 && strcmp(to->key, key)) ++to;
	if (to == told + 8) { to = &told[toldNext++ % 8]; snprintf(to->key, sizeof(to->key), "%s", key); }
	to->sides = sides;
}
#else
u8 toldOf(const char *) { return 0; }
void tell(const char *, u8) {}
#endif
Row &row(int slot, const char *key) {
	Row &r = rowOf[slot];
	if (strcmp(r.key, key)) { snprintf(r.key, sizeof(r.key), "%s", key); r.has = Has::Unknown; r.looked = 0; r.sides = toldOf(key); }
	return r;
}
void learn(const char *key, Has has) { for (auto &r : rowOf) if (!strcmp(r.key, key)) r.has = has; }
void cacheName(char *out, size_t size, const char *key, const char *end) { snprintf(out, size, "%s:/_nds/TWiLightMenu/cache/boxes/%s%s", ms().secondaryDevice ? "fat" : "sd", key, end); }
constexpr size_t Head = 32, Bytes = TexturePixels * sizeof(u16);
// Is it there, and still made from the picture beside the program? own: what it says of the sides the program brings.
bool onCard(const char *key, const std::string &beside, u8 *own) {
	char at[96]; cacheName(at, sizeof(at), key, ".bin");
	struct stat there;
	if (stat(at, &there) != 0 || there.st_size != (off_t)(Head + Bytes)) return false;
	if (!own) return true;
	struct { u32 mark[2]; u8 sides; } said = {}; u32 now[2]; OwnBox::markOf(beside, now);
	FILE *const file = fopen(at, "rb");
	const bool read = file && !fseek(file, 16, SEEK_SET) && fread(&said, 1, 9, file) == 9;
	if (file) fclose(file);
	*own = said.sides;
	return !read || !memcmp(now, said.mark, 8);
}
// The picture for a row's program: beside it, or in the covers' folder by its file name, as TWiLight Menu++ has it. The card is asked for that one (what
// is not there costs nothing, navKeptNames.h) and, in a list nobody has read by name (Recent), for the first: once for each. No name is no question: to the
// card's library an empty path is the folder one stands in, and that is there.
__attribute__((optimize("Os"))) std::string besideOf(int slot) {
	static struct { u32 of; u32 is; } asked[40];
	std::string at = navSlotBeside(slot, NavBeside::Cover);
	if (!at.empty() && !navSlotBesideUnread(slot)) return at;
	char named[300]; NavGameIdentity::keptPath(named, sizeof(named), sys().isRunFromSD() ? "sd" : "fat", "boxart", navSlotFile(slot).c_str(), ".png");
	const u32 of = crc(named, crc(at)) | 1;
	if (asked[slot].of != of) asked[slot] = {of, !at.empty() && !access(at.c_str(), F_OK) ? 1u : !access(named, F_OK) ? 2u : 0u};
	if (asked[slot].is != 1) at = asked[slot].is ? named : "";
	return at;
}
// Only homebrew is asked for pictures of its own: every game with a code has its art by that.
OwnBox::From fromOf(int slot) { return isHomebrew[slot] ? OwnBox::From{navSlotPath(slot), besideOf(slot), NavArtwork::original(slot)} : OwnBox::From{}; }
bool begin(const char *key, const std::string &title, const u8 *icon, const u16 *palette, const OwnBox::From &from) {
#ifdef HOME_GUEST
	finished.pixels.reset();   // one at a time
#endif
	job.reset(new (std::nothrow) Job);
	if (!job) return false;
	snprintf(job->key, sizeof(job->key), "%s", key);
	job->pixels.reset(new (std::nothrow) u16[TexturePixels]); job->seed = crc(title);
	job->title = lettersOf(title);
	iconOf(icon, palette, job->icon);
	if (!job->pixels || !job->face.begin(job->title)) { job.reset(); return false; }
	job->from = from;
	if (!from.program.empty()) job->now = Job::Do::Look;
	return true;
}
bool begin(int slot, const char *key) { return begin(key, titleOf(slot), bnriconTile[slot].icon, bnriconTile[slot].palette, fromOf(slot)); }
#ifdef HOME_GUEST
// With navTicks() a whole box was drawn in one pass there, half a second in which nothing moved.
u32 clock() { return ScreenClock::now(); }
u32 clockUs(u32 from) { return ScreenClock::us(from); }
#else
u32 clock() { return navTicks(); }
u32 clockUs(u32 from) { return navTicksToUs(navTicks() - from); }
#endif
Job::Step advance(int us) {
	const u32 from = clock();
	u32 spent = 0;
	auto step = Job::Step::Busy;
	do {
		u32 &longest = job->longest[(int)job->now];
		const bool was = job->early;
		step = job->step();
		if (job->early && !was) {
			for (auto &r : rowOf) if (!strcmp(r.key, job->key)) r.sides = job->sides;   // (a drawn one brings none)
			if (navTrace()) { char note[96]; snprintf(note, sizeof(note), "case: box %s has its front after %lu passes, %lu us", job->key, (unsigned long)job->passes, (unsigned long)(job->time + spent)); navLogNote(note); }
		}
		const u32 now = clockUs(from);
		longest = std::max(longest, now - spent); spent = now;
	} while (step == Job::Step::Busy && spent < (u32)us);
	++job->passes; job->time += spent;
	if (step == Job::Step::Busy) return step;
	if (navTrace()) {
		char note[190];
		int n = snprintf(note, sizeof(note), "case: box %s drawn in %lu passes, %lu us, longest steps", job->key, (unsigned long)job->passes, (unsigned long)job->time);
		for (const u32 us : job->longest) n += snprintf(note + n, sizeof(note) - n, " %lu", (unsigned long)us);
		navLogNote(note);
	}
	if (step == Job::Step::Done) { finished.pixels = std::move(job->pixels); memcpy(finished.key, job->key, KeySize); memcpy(finished.mark, job->mark, sizeof(finished.mark)); finished.sides = job->sides; finished.at = 0; tell(job->key, job->sides); for (auto &r : rowOf) if (!strcmp(r.key, job->key)) r.sides = job->sides; }
	else if (step == Job::Step::NoRoom) { learn(job->key, Has::Art); navLogNote("case: no memory for the program's own pictures now"); }   // not ahead again; draw() still does
	else { noMap = true; navLogNote("case: no light map, no box is drawn"); }
	job.reset();
	return step;
}
#ifndef HOME_GUEST
// A part of the file a call, closed each time: whatever ends the menu in between leaves a short file under another name.
void write() {
	char part[96], whole[96];
	cacheName(part, sizeof(part), finished.key, ".new");
	if (finished.at < Head + Bytes) {
		u8 head[Head] = {'T', 'W', 'C', 'B', 1, 7};
		memcpy(head + 8, finished.key, 4); head[12] = head[13] = 128; head[14] = 16; memcpy(head + 16, finished.mark, 8); head[24] = finished.sides;
		if (!finished.at) {
			char folder[64];
			const char *card = ms().secondaryDevice ? "fat" : "sd";
			snprintf(folder, sizeof(folder), "%s:/_nds/TWiLightMenu/cache", card); mkdir(folder, 0777);
			snprintf(folder, sizeof(folder), "%s:/_nds/TWiLightMenu/cache/boxes", card); mkdir(folder, 0777);
		}
		FILE *file = fopen(part, finished.at ? "ab" : "wb");
		const u8 *from = finished.at ? reinterpret_cast<const u8 *>(finished.pixels.get()) + finished.at - Head : head;
		const size_t n = finished.at ? std::min<size_t>(8192, Head + Bytes - finished.at) : Head;
		const bool wrote = file && fwrite(from, 1, n, file) == n;
		if (wrote && !finished.at) firmFile(file, part);
		const bool closed = file && fclose(file) == 0;
		if (wrote && closed) { finished.at += n; return; }
		unlink(part); learn(finished.key, Has::Art);   // a full or locked card: not drawn ahead again; draw() still does
	} else {
		cacheName(whole, sizeof(whole), finished.key, ".bin");
		unlink(whole);
		if (rename(part, whole) == 0) learn(finished.key, Has::Box); else { unlink(part); learn(finished.key, Has::Art); }
	}
	finished.pixels.reset();
}
#endif
}

u32 ownSum(u16 header, const std::string &beside, bool original) { return (beside.empty() ? header : crc(beside, header) | 0x10000) ^ (original ? 0x20000 : 0); }
void keyOf(const std::string &title, const u8 *icon, const u16 *palette, char *key, u32 own) {
	uint32_t sum = crc(title, Version);
	sum = crc({reinterpret_cast<const char *>(icon), 512}, sum);
	sum = crc({reinterpret_cast<const char *>(palette), 32}, sum);
	if (own) sum = crc({reinterpret_cast<const char *>(&own), 4}, sum);
	if (IconCorners::each([=](int x, int y) { return iconDot(icon, palette, x, y); }, [](int, int) {})) ++sum;   // drawn anew without its white corners: what the card has of it still shows them
	snprintf(key, KeySize, "%c%08lx", Mark, (unsigned long)sum);
}
const char *keyFor(int slot) {
	static char key[KeySize];
	key[0] = 0;
	if (noMap || slot < 0 || slot >= 40 || isDirectory[slot] || bnrRomType[slot] != 0) return key;
	if (navSlotFile(slot).empty()) return key;   // the row is not filled yet
	const std::string title = titleOf(slot);
	if (title.empty()) return key;
	keyOf(title, bnriconTile[slot].icon, bnriconTile[slot].palette, key, isHomebrew[slot] ? ownSum(headerCRC[slot], besideOf(slot), NavArtwork::original(slot)) : 0);
	return key;
}
bool letters(int slot, uint16_t *icon) {
	const std::string title = titleOf(slot);
	std::unique_ptr<TitleLetters> face(new (std::nothrow) TitleLetters);
	std::unique_ptr<Print> print(face ? new (std::nothrow) Print{*face} : nullptr);
	const std::u16string said = lettersOf(title);
	if (!print || said.empty() || !face->begin(said)) return false;
	while (!face->done()) face->next();
	face->close();
	letterIcon(*print, said, crc(title), icon);
	return true;
}
bool ground(int slot, uint16_t *icon, CasePlain::Ground &to) {
	const std::string title = titleOf(slot);
	iconOf(bnriconTile[slot].icon, bnriconTile[slot].palette, icon);
	if (!plainIcon(icon)) fillHoles(icon);
#ifdef HOME_GUEST
	else return false;   // its letters are on the card
#else
	else if (!letters(slot, icon)) return false;
#endif
	const Rgb own = paperFor(icon, crc(title)); const Color deep = deepOf(own);
	const size_t n = lettersOf(title).size(); const int clear = n < 14 ? 107 : n < 21 ? 109 : n < 42 ? 100 : 92;   // (FrontTitle::clear without the letters' widths, which are on the card: one, two or three lines)
	const Place at = Front::place(icon, clear - Front::Top); const auto tone = [](int r, int g, int b) { return CasePlain::rgb(r >> 3, g >> 3, b >> 3); };
	to = {tone(own.r, own.g, own.b), tone(deep.r, deep.g, deep.b), at.left, at.top, at.size.n, at.size.d, at.size.m, at.size.e, clear - 3};
	return true;
}
void path(char *out, size_t size, const char *key) {
	if (is(key)) cacheName(out, size, key, ".bin");
	else NavGameIdentity::keptPath(out, size, ms().secondaryDevice ? "fat" : "sd", "caseart", key, ".bin");
}

bool frontAlone(const char *key) { return job && job->early && !strcmp(job->key, key); }
void goesOn(int us) { if (job) advance(us); }
bool begun(const char *key) { return job && !strcmp(job->key, key); }
void forget(const char *but) {
	if (job && !job->apart && strcmp(job->key, but)) job.reset();
	if (finished.pixels && strcmp(finished.key, but)) finished.pixels.reset();
}
#ifdef HOME_GUEST
bool unwritten() { return false; }
#else
bool unwritten() { return bool(finished.pixels); }
#endif
const u16 *inHand(const char *key) { return frontAlone(key) ? job->pixels.get() : finished.pixels && !strcmp(finished.key, key) ? finished.pixels.get() : nullptr; }
void taken() {
#ifdef HOME_GUEST
	finished.pixels.reset();   // its memory is needed; the row keeps what the case has
#endif
}
void spoiled(const char *key) {
#ifndef HOME_GUEST
	char at[96]; cacheName(at, sizeof(at), key, ".bin"); unlink(at);
#endif
	learn(key, Has::None);
}
bool ready(int slot) {
	const char *key = keyFor(slot);
	if (!*key) return false;
	if (inHand(key)) return true;
	Row &r = row(slot, key);
	if (r.has == Has::Unknown && !r.looked) { r.looked = 1; if (isHomebrew[slot] ? onCard(key, besideOf(slot), &r.sides) : onCard(key, {}, nullptr)) r.has = Has::Box; else r.sides = toldOf(key); }
	return r.has == Has::Box;
}
unsigned brings(int slot) {
	ready(slot);
	const char *key = keyFor(slot);
	return *key ? row(slot, key).sides : 0;   // (Home draws a box into memory and hands it over: it is on no card, and still the program's own)
}
OwnBox::From from(int slot) { return fromOf(slot); }
static Draw drawOn(int us) {
	const auto step = advance(us);
	return step == Job::Step::Busy ? Draw::On : step == Job::Step::Done ? Draw::There : Draw::No;
}
Draw draw(int slot, int us) {
	if (ready(slot)) return Draw::There;
	const char *key = keyFor(slot);
	if (*key && job && job->apart && strcmp(job->key, key)) return Draw::On;
	if (!*key || ((!job || strcmp(job->key, key)) && !begin(slot, key))) return Draw::No;
	return drawOn(us);
}
Draw flat(int slot, int us, u8 *to) {
	const char *const key = keyFor(slot);
	if (!*key || !isHomebrew[slot]) return Draw::No;
	if (!ready(slot)) {
		if (begun(key) && !job->brings()) return Draw::No;
		const Draw now = draw(slot, us);
		if (now != Draw::There) return now;
	}
	if (!(row(slot, key).sides & 1)) return Draw::No;
	if (!to) return Draw::There;
	const u16 *front = inHand(key); std::unique_ptr<u16[]> read;
	if (!front) {
		char at[96]; path(at, sizeof(at), key); FILE *const file = fopen(at, "rb");
		read.reset(new (std::nothrow) u16[FacePixels]);
		const bool whole = file && read && !fseek(file, Head, SEEK_SET) && fread(read.get(), sizeof(u16), FacePixels, file) == FacePixels;
		if (file) fclose(file);
		if (!whole) { if (read) spoiled(key); return Draw::No; }
		front = read.get();
	}
	for (int y = 0; y < FlatHeight; ++y) {   // the case's face has them spread over 128 rows
		const int from = ((2 * y + 1) * 128 * 256 / FlatHeight - 256) / 2, part = from & 255; const u16 *const a = front + (from >> 8) * 128, *const b = a + 128;
		for (int x = 0; x < FlatWidth; ++x, *to++ = 255) for (int c = 0; c < 15; c += 5) *to++ = ((a[x] >> c & 31) * (256 - part) + (b[x] >> c & 31) * part) * 2106 >> 16;
	}
	return Draw::There;
}
Draw drawFor(const char *key, const std::string &title, const u8 *icon, const u16 *palette, const OwnBox::From &from, int us) {
	if (!frontAlone(key) && inHand(key)) return Draw::There;
	if (noMap || ((!job || strcmp(job->key, key)) && !begin(key, title, icon, palette, from))) return Draw::No;
	job->apart = true; job->early = false;
	return drawOn(us);
}
void letGo() { if (job && job->apart) job.reset(); }
bool writesNext() {
#ifdef HOME_GUEST
	return false;
#else
	return bool(finished.pixels);
#endif
}
bool service(bool quiet, int selected, Look (*look)(int slot, int n)) {
#ifdef HOME_GUEST
	return false;
#else
	static int next = 0, from = -1;
	if (!quiet) return false;
	if (finished.pixels) { write(); return true; }
	if (job) { advance(AheadUs); return true; }
	if (from != selected) { from = selected; next = 0; }   // the nearest rows first
	const int side = (next + 1) >> 1, slot = selected + (next & 1 ? side : -side);
	next = next < 79 ? next + 1 : 0;
	const char *key = slot >= 0 && slot < 40 ? keyFor(slot) : "";
	if (!*key) return false;
	Row &r = row(slot, key);
	if (r.has == Has::Box || r.has == Has::Art) return false;
	--next;   // this row again, until it is settled
	if (next < 0) next = 79;
	if (r.has == Has::None) { if (!begin(slot, key)) next = (next + 1) % 80; return false; }
	if (!r.looked) { ready(slot); return true; }
	switch (look(slot, r.looked - 1)) {
	case Look::Art: r.has = Has::Art; break;
	case Look::Nothing: ++r.looked; break;
	case Look::NoMore: r.has = Has::None; break;
	}
	return true;
#endif
}

namespace {
struct Opened { uint16_t icon[1024]; Picture picture; Rgb own; std::optional<Sticker> sticker; int row = 0; std::unique_ptr<OwnBox::Reader> brought; std::unique_ptr<u16[]> label; };
std::unique_ptr<Opened> openedOf[2];
// What a program said of itself when it was last looked into.
// Made at its first use: the menu reads this file's code only after its constructors have run (start_page_ds9.ld), so nothing global here may need one.
auto &bookletOf() { static struct { char key[KeySize]; OwnBox::Booklet is; u8 sides; } it; return it; }
void learnt(const OwnBox::Reader *from) {
	using OwnBox::Side;
	bookletOf().is = from ? from->booklet() : OwnBox::Booklet{};
	bookletOf().sides = from ? from->has(Side::Front) | from->has(Side::Back) << 1 : 0;
}
}
const OwnBox::Booklet &booklet(const char *key) { static const OwnBox::Booklet none; return is(key) && !strcmp(key, bookletOf().key) ? bookletOf().is : none; }
__attribute__((optimize("Os"))) const OwnBox::Booklet &bookletFor(int slot) {
	const char *const key = keyFor(slot);
	if (*key && strcmp(key, bookletOf().key)) {
		const OwnBox::From from = fromOf(slot);
		std::unique_ptr<OwnBox::Reader> brought(from.program.empty() ? nullptr : new (std::nothrow) OwnBox::Reader);
		snprintf(bookletOf().key, sizeof(bookletOf().key), "%s", key);
		learnt(brought && brought->look(from) ? brought.get() : nullptr);
	}
	return booklet(key);
}
unsigned pictures(int slot) { bookletFor(slot); return *keyFor(slot) ? bookletOf().sides : 0; }
__attribute__((optimize("Os"))) bool openCase(const std::string &title, const u8 *icon, const u16 *palette, const OwnBox::From &from, Whose whose) {
	auto &opened = openedOf[int(whose)];
	opened.reset(noMap ? nullptr : new (std::nothrow) Opened);
	if (!opened) return false;
	iconOf(icon, palette, opened->icon);
	const uint32_t seed = crc(title);
	uint8_t head[1104];
	FILE *const map = fopen(MapFile, "rb");
	bool there = map && fread(head, 1, sizeof(head), map) == sizeof(head) && opened->picture.head(head);
	if (map) fclose(map);
	if (!plainIcon(opened->icon)) fillHoles(opened->icon);
	else if (there) {   // its initials, as on the box
		const std::u16string said = lettersOf(title);
		std::unique_ptr<TitleLetters> face(new (std::nothrow) TitleLetters);
		std::unique_ptr<Print> print(face ? new (std::nothrow) Print{*face} : nullptr);
		there = print && !said.empty() && face->begin(initials(said));
		while (there && !face->done()) face->next();
		if (there) letterIcon(*print, said, seed, opened->icon);
	}
	if (!there) { opened.reset(); return false; }
	opened->own = paperFor(opened->icon, seed);
	if (!from.program.empty()) {   // the label it brings goes over that
		opened->brought.reset(new (std::nothrow) OwnBox::Reader);
		const bool any = opened->brought && opened->brought->look(from);
		if (whose == Whose::Menu && any) learnt(opened->brought.get());
		if (any && opened->brought->has(OwnBox::Side::Label)) opened->label.reset(new (std::nothrow) u16[Sticker::W * Sticker::H]);
		bool room;
		if (!opened->label || !opened->brought->begin(OwnBox::Side::Label, opened->label.get(), Sticker::W, room)) { opened->label.reset(); opened->brought.reset(); }
	}
	return true;
}
bool openCase(int slot, Whose whose) {
	if (slot < 0 || slot >= 40 || isDirectory[slot] || bnrRomType[slot] != 0 || navSlotFile(slot).empty()) return false;
	const std::string title = titleOf(slot);
	if (whose == Whose::Menu) { learnt(nullptr); snprintf(bookletOf().key, sizeof(bookletOf().key), "%s", keyFor(slot)); }
	return !title.empty() && openCase(title, bnriconTile[slot].icon, bnriconTile[slot].palette, fromOf(slot), whose);
}
bool openCase(int slot) { return openCase(slot, Whose::Menu); }
bool inside(u16 *card, int rows, Whose whose) {
	auto &opened = openedOf[int(whose)];
	if (!opened) return true;
	Opened &o = *opened;
	if (o.brought) {
		const auto now = o.brought->lines(rows);
		if (now == OwnBox::Reader::Now::Busy) return false;
		if (now != OwnBox::Reader::Now::Done) o.label.reset();   // it breaks off: the label out of the icon
		o.brought.reset();
	}
	if (o.label) {
		for (; rows > 0 && o.row < 128; ++o.row, --rows) Sticker::brought(o.row, o.label.get(), card + o.row * 128);
		if (o.row < 128) return false;
		opened.reset();
		return true;
	}
	if (!o.sticker) o.sticker.emplace(o.picture, o.icon, o.own);
	for (; rows > 0 && o.row < 128; ++o.row, --rows) o.sticker->row(o.row, card + o.row * 128);
	if (o.row < 128) return false;
	opened.reset();
	return true;
}
void shutCase(Whose whose) { openedOf[int(whose)].reset(); }
}
