// Writing a name on the lower screen (writeName.h).
#ifdef WIDE_TILES
#include "writeName.h"
#include "navFileOpsNames.h"
#include <algorithm>
#include <cstring>
#ifdef __arm__
#include <nds/input.h>
#else
#include "tilePageHost.h"
#endif

namespace WriteName {
using NavFileOps::sameName;
namespace {
// ------------------------------------------------------------------ letters
const char16_t *const letterRows[] = {u"qwertyuiop", u"asdfghjkl", u"zxcvbnm"};
const char16_t *const signRows[] = {u"1234567890", u"-'&!.,()+", u"_#%@=[]"};      // only what may stand in a name on the card
struct Forms { char16_t base; const char16_t *of; };
constexpr Forms formsOf[] = {
	{u'a', u"áàâäãåæăąā"}, {u'c', u"çćč"}, {u'd', u"ďđð"}, {u'e', u"éèêëěęėē"}, {u'g', u"ğģ"}, {u'i', u"íìîïıįī"}, {u'k', u"ķ"}, {u'l', u"łľļĺ"},
	{u'n', u"ñńňņ"}, {u'o', u"óòôöõøőœơō"}, {u'r', u"řŕ"}, {u's', u"šśşșß"}, {u't', u"ťţțþ"}, {u'u', u"úùûüűůųưū"}, {u'y', u"ýÿ"}, {u'z', u"žźż"}};
struct Own { char code[3]; const char16_t *first; };       // the forms a language has itself come before the others
constexpr Own ownOf[] = {
	{"de", u"äöüß"}, {"fr", u"éèêëàâæçîïôœùûüÿ"}, {"es", u"áéíóúüñ"}, {"gl", u"áéíóúüñ"}, {"pt", u"ãáâàçéêíõóôú"}, {"it", u"àèéìòù"}, {"ca", u"àçèéíïòóúü"},
	{"va", u"àçèéíïòóúü"}, {"pl", u"ąćęłńóśżź"}, {"cs", u"áčďěéíňóřšťůúýž"}, {"hu", u"áéíóöőúüű"}, {"tr", u"çğıöşü"}, {"ro", u"ăâîșț"}, {"da", u"æåéøö"},
	{"no", u"åæéøö"}, {"sv", u"åäéö"}, {"fi", u"äåö"}, {"nl", u"ëéïöóü"}, {"vi", u"ăâđêôơư"}};

char16_t smallOf(char16_t c) {
	if (c >= u'A' && c <= u'Z') return c + 0x20;
	if (c < 0xC0) return c;
	if (c <= 0xDE && c != 0xD7) return c + 0x20;
	if (c == 0x130) return 0x131;                              // here the capital of the i without a dot is the one with a dot: so I and i each have their other one
	if (c == 0x178) return 0xFF;
	if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177) || (c >= 0x1A0 && c <= 0x1A1) || (c >= 0x218 && c <= 0x21B)) return c | 1;
	if (c == 0x1AF) return 0x1B0;
	if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c & 1) ? c + 1 : c;
	return c;
}
bool isCapital(char16_t c) { return smallOf(c) != c; }
const char16_t *in(const char16_t *s, char16_t c) { for (; *s; ++s) if (*s == c) return s; return nullptr; }
const Forms *formsFor(char16_t small) {
	for (const Forms &f : formsOf) if (f.base == small || in(f.of, small)) return &f;
	return nullptr;
}
char16_t plainOf(char16_t c) {                                 // without its accent and as a capital: "pokemon" finds "Pokémon"
	if (c >= 0x80) { c = smallOf(c); if (const Forms *f = formsFor(c)) c = f->base; else c = char16_t(NavFileOps::foldChar(c)); }
	return c >= u'a' && c <= u'z' ? c - 0x20 : c;
}
bool isDigit(char16_t c) { return c >= u'0' && c <= u'9'; }
bool isLetter(char16_t c) { return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z') || (c >= 0xC0 && c != 0xD7 && c != 0xF7 && !(c >= 0x2000 && c <= 0x214F) && !(c >= 0x3000 && c <= 0x303F)); }
bool isMark(char16_t c) { return (c >= 0x300 && c <= 0x36F) || c == 0x3099 || c == 0x309A; }    // stands on the letter before it
bool isGap(char16_t c) { return c == u' ' || c == u'_' || c == u'(' || c == u'['; }

std::string to8(std::u16string_view s) {
	std::string out;
	for (size_t i = 0; i < s.size(); ++i) {
		u32 c = s[i];
		if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size()) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
		NavFileOps::appendUtf8(out, c);
	}
	return out;
}
int bytesOf(std::u16string_view s) { int n = 0; for (const char16_t c : s) n += c < 0x80 ? 1 : c < 0x800 ? 2 : c >= 0xD800 && c < 0xE000 ? 2 : 3; return n; }
u32 next8(const char *&p, const char *e) {                     // one letter; a byte that is none counts as itself
	const u8 c = u8(*p++); const int more = c < 0xC0 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
	if (!more || e - p < more) return c;
	u32 v = c & (0x3F >> more);
	for (int i = 0; i < more; ++i) v = v << 6 | (u8(*p++) & 0x3F);
	return v;
}
std::u16string to16(std::string_view s) {
	std::u16string out;
	for (const char *p = s.data(), *e = p + s.size(); p < e;) {
		const u32 c = next8(p, e);
		if (c >= 0x10000) { out += char16_t(0xD800 + ((c - 0x10000) >> 10)); out += char16_t(0xDC00 + ((c - 0x10000) & 0x3FF)); } else out += char16_t(c);
	}
	return out;
}
bool same(std::string_view a, std::string_view b) {            // NavFileOps::sameName without its copies, for a whole row of names
	bool wide = false;
	for (const char c : a) wide |= u8(c) >= 0x80;
	for (const char c : b) wide |= u8(c) >= 0x80;
	if (wide) return sameName(std::string(a), std::string(b));
	const auto up = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 0x20) : c; };
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return up(x) == up(y); });
}
std::string_view baseOf(std::string_view f) { const size_t d = f.rfind('.'); return d == f.npos || d == 0 ? f : f.substr(0, d); }
size_t before(const std::u16string &s, size_t end) {           // where the last whole letter begins
	while (end && isMark(s[end - 1])) --end;
	if (end) --end;
	if (end && s[end] >= 0xDC00 && s[end] < 0xE000) --end;
	return end;
}
constexpr u32 HashFrom = 2166136261u;
u32 hashOn(u32 h, char16_t c) { return (h ^ c) * 16777619u; }
}

char16_t capitalOf(char16_t c) {
	if (c >= u'a' && c <= u'z') return c - 0x20;
	if (c == 0x131) return 0x130;
	if (c < 0x80 || c == 0xDF) return c;                       // the sharp s has none
	return char16_t(c >= 0x218 && c <= 0x21B ? c & ~1 : c == 0x1A1 ? 0x1A0 : c == 0x1B0 ? 0x1AF : NavFileOps::foldChar(c));
}
int roomFor(const std::string &folder, bool game, int inside) {
	return int(NavFileOps::MaxPathBytes) - int(folder.size()) - (folder.empty() || folder.back() != '/') - (game ? 10 : inside > 0 ? inside + 1 : 0);      // "ramdisks/" and a save's number
}
std::string nameFrom(std::string_view t) {
	const size_t last = t.rfind('\n');
	if (last != t.npos && last) t = t.substr(0, last);          // who made it
	std::string out;
	const auto gap = [&]() { if (!out.empty() && out.back() != ' ') out += ' '; };
	for (const char *p = t.data(), *e = p + t.size(); p < e;) {
		const u32 c = next8(p, e);
		if (c <= u' ') gap();
		else if (c == u':') { if (p < e && u8(*p) > ' ') out += '-'; else { gap(); out += "- "; } }
		else if (c == u'/' || c == u'\\' || c == u'|') out += '-';
		else if (c == u'"') out += '\'';
		else if (c == u'*' || c == u'?' || c == u'<' || c == u'>' || c == 0x7F || c == 0xA9 || c == 0xAE || c == 0x2122) ;
		else NavFileOps::appendUtf8(out, c);
	}
	while (!out.empty() && (out.back() == ' ' || out.back() == '-')) out.pop_back();
	const size_t first = out.find_first_not_of(" ._-");
	return first == out.npos ? std::string() : out.substr(first);
}

// ------------------------------------------------------------------ what is written
Writer::Writer(Source &s, const Start &st) : source_(&s), usual_(st.usual), language_(st.language), own_(st.name), game_(st.game), fresh_(st.fresh), room_(st.room) {
	std::string shown = own_;
	if (game_) { shown = std::string(baseOf(own_)); ending_ = own_.substr(shown.size()); }
	old_ = to16(shown);
	for (const std::string &w : st.whole) {
		const std::u16string t = done(to16(w));
		if (t.empty() || !fits(t) || !can(t) || same(whole(t), own_) || judge(t) != Why::None || NavFileOps::checkNewName(whole(t)) != NavFileOps::NameProblem::None) continue;
		if (std::none_of(whole_.begin(), whole_.end(), [&](const std::string &o) { return same(o, to8(t)); })) whole_.push_back(to8(t));
	}
	look();
	while (scan_ >= 0) pass(1 << 20);                          // the first picture has its words
	stood_ = Seen;
	if (!whole_.empty() && shown_) { row_ = WordRow; col_ = 1; }
}
bool Writer::byItself(const std::u16string &t) {
	if (t.empty()) return true;
	const char16_t c = t.back();
	if (in(u" (_[-.&+", c)) return true;
	return t.size() > 1 && isCapital(c) && isCapital(t[t.size() - 2]);     // "RP" goes on as "RPG"
}
bool Writer::fits(const std::u16string &t) const { return bytesOf(t) + int(ending_.size()) <= room_ && int(t.size() + ending_.size()) <= NavFileOps::MaxNameUnits; }
bool Writer::can(const std::u16string &t) const {              // letters the card takes and the console can show
	for (const char16_t c : t) if (c < u' ' || in(u"\\/:*?\"<>|\x7F", c) || (c != u' ' && !(c >= 0xD800 && c < 0xE000) && !source_->drawn(c))) return false;
	return true;
}
std::u16string Writer::done(const std::u16string &t) const {
	size_t n = t.size();
	while (n && (t[n - 1] == u' ' || (ending_.empty() && t[n - 1] == u'.'))) --n;       // the card would drop them without a word
	return t.substr(0, n);
}
std::string Writer::whole(const std::u16string &t) const { return to8(t) + ending_; }
std::string Writer::name() const { return state_ != Finished || text_.empty() ? own_ : whole(done(text_)); }
Why Writer::judge(const std::u16string &t) const {
	const std::string n = whole(t);
	if (n == own_) return Why::None;
	const auto p = NavFileOps::checkNewName(n);
	if (p == NavFileOps::NameProblem::MenuName || p == NavFileOps::NameProblem::Reserved) return Why::Kept;
	if (!same(n, own_)) for (int i = 0, e = source_->beside(); i < e; ++i) {
		const std::string_view b = source_->besideName(i);
		if (same(b, n) || (game_ && !same(b, own_) && baseOf(b).size() != b.size() && same(baseOf(b), baseOf(n)))) return Why::Taken;       // two games of one name would share their saves
	}
	return Why::None;
}
void Writer::changed(bool words) {
	++change_;
	if (!words) return;
	const std::u16string t = done(text_);
	why_ = t.empty() ? Why::None : judge(t);
	look();
}
char16_t Writer::form() const {
	if (text_.empty()) return 0;
	const char16_t c = text_.back(), small = smallOf(c);
	const bool big = small != c;
	const Forms *f = formsFor(small);
	if (!f) return 0;
	char16_t all[24]; int n = 0;
	const auto add = [&](char16_t s) {
		const char16_t v = !big ? s : s == 0xDF ? 0 : capitalOf(s);
		if (v && n < 24 && source_->drawn(v) && std::find(all, all + n, v) == all + n) all[n++] = v;
	};
	add(f->base);
	for (const Own &o : ownOf) if (language_.compare(0, 2, o.code) == 0) for (const char16_t *s = o.first; *s; ++s) if (in(f->of, *s)) add(*s);
	for (const char16_t *s = f->of; *s; ++s) add(*s);
	const int at = std::find(all, all + n, c) - all;
	const char16_t to = n ? all[(at + 1) % n] : 0;
	return n < 2 || to == c ? 0 : to;
}

// ------------------------------------------------------------------ keys
Place Place::under(int top, int end) {                     // the lines from top to end are free
	Place p; const int over = end - top - (WordsY + WordHigh - KeysY);
	if (over >= 2) { p.y = top + over * 11 / 26; p.wordsY = p.y + WordsY - KeysY; return p; }
	p.step = (end - top - 4) / (Rows + 1); p.high = p.step - 2; p.y = top + 2; p.wordsY = p.y + p.step * Rows + 1; p.wordHigh = p.high + 1;
	return p;
}
Key Writer::at(int row, int col) const {
	const auto key = [&](Kind k, int first, int wide, char16_t l = 0) { const bool words = row == WordRow; return Key{k, u8(row), u8(first), u8(wide), l, u8(words ? place_.wordsY : place_.y + place_.step * row), words ? place_.wordHigh : place_.high}; };
	if (row == WordRow) { if (!shown_) return key(Kind::Word, 0, 0); const int w = Cols / shown_; return key(Kind::Word, col / w * w, w); }
	if (row == 0 && col >= 10) return key(Kind::Erase, 10, 2);
	if (row == 1 && col >= 10) return key(Kind::Done, 10, 2);
	if (row == 1 && col == 9) return key(Kind::Form, 9, 1, form());
	if (row == 2 && col == 0) return key(Kind::Capital, 0, 1);
	if (row == 2 && col == 11) return key(Kind::Signs, 11, 1);
	if (row == 2 && col >= 8) return key(Kind::Space, 8, 3);
	const char16_t c = (signs_ ? signRows : letterRows)[row][col - (row == 2)];
	return key(Kind::Letter, col, 1, !signs_ && capital() ? capitalOf(c) : c);
}
Key Writer::next(const Key &k) const {
	int row = k.row, col = k.col + k.wide;
	if (col >= Cols) { ++row; col = 0; }
	if (row > WordRow || (row == WordRow && !shown_)) return Key{Kind::Word, u8(row), 0, 0, 0};
	return at(row, col);
}
bool Writer::usable(const Key &k) const {
	switch (k.kind) {
	case Kind::Letter: return !(text_.empty() && (k.letter == u'.' || k.letter == u'_')) && source_->drawn(k.letter) && fits(text_ + k.letter);      // such a name would be hidden
	case Kind::Erase: return !text_.empty() || old_.size() > 1;
	case Kind::Form: { if (!k.letter) return false; std::u16string t = text_; t.back() = k.letter; return fits(t); }
	case Kind::Done: return why_ == Why::None;
	case Kind::Capital: return !signs_;
	case Kind::Space: return text_.empty() ? !old_.empty() && fits(old_ + u' ') : spaced_ || (text_.back() != u' ' && fits(text_ + u' '));
	case Kind::Signs: return true;
	case Kind::Word: return k.wide != 0;
	}
	return false;
}
bool Writer::penOn(const Key &k) const { return penHot_ && k.row == penRow_ && penCol_ >= k.col && penCol_ < k.col + k.wide; }
bool Writer::penAt(int x, int y, int &row, int &col) const {   // no gaps between the keys, and a little beyond the outer ones
	if (x < KeysX - 6 || x >= KeysX + KeyStep * Cols + 5) return false;
	const Place &p = place_;
	if (y >= p.y - 6 && y < p.y - 1 + p.step * Rows) row = std::max(0, y - (p.y - 1)) / p.step;
	else if (shown_ && y >= p.wordsY - 4 && y < p.wordsY + p.wordHigh + 5) row = WordRow;
	else return false;
	col = std::clamp((x - (KeysX - 1)) / KeyStep, 0, Cols - 1);
	return true;
}
Did Writer::move(int dx, int dy, bool fresh) {
	int row = row_, col = col_;
	const Key k = at(row_, col_);
	if (dx) {
		col = dx > 0 ? k.col + k.wide : k.col - 1;
		if (col < 0 || col >= Cols) { if (!fresh) return Did::Nothing; col = dx > 0 ? 0 : Cols - 1; }      // held, it stops at the edge; pressed there, it goes round
		const Key to = at(row, col);
		if (to.col == k.col) return Did::Bump;
		if (row == WordRow) col = to.col + to.wide / 2;
	} else {
		const int rows = shown_ ? Rows + 1 : Rows;
		row += dy;
		if (row < 0 || row >= rows) { if (!fresh) return Did::Nothing; row = (row + rows) % rows; }
	}
	row_ = row; col_ = col;
	return tell(Did::Step);
}
Did Writer::write(char16_t c) {
	std::u16string t = text_;
	if (spaced_ && in(u".,!)'-", c)) t.pop_back();              // "Bros" and "." is "Bros."
	t += c;
	if (!fits(t)) return Did::Bump;
	text_ = t; undo_ = spaced_ = flip_ = false; changed();
	return Did::Write;
}
Did Writer::space() {
	if (!usable(Key{Kind::Space, 0, 0, 0, 0})) return Did::Bump;
	if (spaced_) spaced_ = false;                              // it stands there already
	else if (text_.empty()) { before_.clear(); text_ = old_ + u' '; undo_ = true; }        // the old name stays, and one goes on behind it
	else { text_ += u' '; undo_ = false; }
	flip_ = signs_ = false; changed();
	return Did::Write;
}
Did Writer::erase(bool byB) {
	if (text_.empty()) {
		if (byB) { state_ = Left; return tell(Did::Back); }
		if (old_.size() < 2) return Did::Bump;
		text_ = old_.substr(0, before(old_, old_.size()));     // the key itself: only the end of the old name is wrong
	} else if (undo_) text_ = before_;                         // a word goes as it came
	else text_.erase(before(text_, text_.size()));
	undo_ = spaced_ = flip_ = false; changed();
	return Did::Erase;
}
Did Writer::turnForm() {
	const Key k = at(1, 9);
	if (!usable(k)) return Did::Bump;
	text_.back() = k.letter; undo_ = spaced_ = false; changed();
	return Did::Turn;
}
Did Writer::take(int i) {
	if (!standing_ || stood_ < Seen || i >= shown_) return Did::Nothing;           // a press that was there before the word is not meant for it
	const Offer &o = offers_[i];
	before_ = text_;
	if (o.whole) { text_ = o.text; row_ = 1; col_ = 10; }       // nothing is missing any more: the frame goes to Done
	else {
		size_t n = text_.size();
		while (n && !isGap(text_[n - 1])) --n;
		text_ = text_.substr(0, n) + o.text;
		if (fits(text_ + u' ')) { text_ += u' '; spaced_ = true; }
		if (row_ == WordRow) col_ = 1;                         // the best of the next ones
	}
	if (o.whole) spaced_ = false;
	undo_ = true; flip_ = signs_ = false; changed();
	return Did::Word;
}
Did Writer::finish() {
	const std::u16string t = done(text_);
	if (!t.empty() && why_ != Why::None) return Did::Bump;
	state_ = (t.empty() ? fresh_ : whole(t) != own_) ? Finished : Left;
	return tell(Did::Done);
}
Did Writer::press(const Key &k) {
	if (!usable(k)) return Did::Bump;
	switch (k.kind) {
	case Kind::Letter: return write(k.letter);
	case Kind::Erase: return erase(false);
	case Kind::Form: return turnForm();
	case Kind::Done: return finish();
	case Kind::Capital: flip_ = !flip_; return tell(Did::Turn);
	case Kind::Space: return space();
	case Kind::Signs: signs_ = !signs_; flip_ = false; return tell(Did::Turn);
	case Kind::Word: return take(k.col / k.wide);
	}
	return Did::Nothing;
}
void Writer::keys(unsigned pad, int x, int y) {
	const u8 n = (in_ + 1) % Samples;
	if (n == out_) { Sample &s = samples_[(in_ + Samples - 1) % Samples]; s.pad |= u16(pad); return; }        // the menu stood still: no press is lost, its length is
	samples_[in_] = Sample{u16(pad), u8(x), u8(y)}; in_ = n;
}
Did Writer::sample(const Sample &s) {
	const unsigned pad = s.pad, down = pad & ~was_;
	was_ = pad;
	if (standing_ && stood_ < Seen) ++stood_;
	const auto repeats = [](int &held, int &next) {              // as the lists are held: at once, after 18, ten a second, after a second twenty
		if (++held < next) return false;
		next += held < 18 + 60 ? 6 : 3; return true;
	};
	if (pad & KEY_TOUCH) {                                     // the pen comes first; what it lies on when it is lifted is written
		if (down & KEY_TOUCH) {
			penDown_ = true; penBack_ = -1;
			penHot_ = penBegan_ = penAt(s.x, s.y, penRow_, penCol_) && (penRow_ != WordRow || (standing_ && stood_ >= Seen));
			if (penHot_) {
				row_ = penRow_; col_ = penCol_; ++change_;
				if (at(penRow_, penCol_).kind == Kind::Erase) { penBack_ = 0; backNext_ = 18; return press(at(penRow_, penCol_)); }
			}
		} else if (penDown_ && penBack_ >= 0) { if (repeats(penBack_, backNext_) && !text_.empty()) return erase(false); }
		else if (penDown_ && penBegan_) {
			int row = 0, col = 0; const bool on = penAt(s.x, s.y, row, col) && (row == WordRow) == (penRow_ == WordRow) && at(row, col).kind != Kind::Erase;
			if (on != penHot_ || (on && (row != penRow_ || col != penCol_))) { penHot_ = on; if (on) { row_ = penRow_ = row; col_ = penCol_ = col; } ++change_; }
		}
		held_ = backHeld_ = -1;
		return Did::Nothing;
	}
	if (penDown_) {
		const bool hot = penHot_ && penBack_ < 0;
		penDown_ = penHot_ = penBegan_ = false; penBack_ = -1; ++change_;
		if (hot) return press(at(penRow_, penCol_));
	}
	if (down & KEY_B) { backHeld_ = 0; backNext_ = 18; return erase(true); }
	if (!(pad & KEY_B)) backHeld_ = -1;
	else if (backHeld_ >= 0 && repeats(backHeld_, backNext_)) return text_.empty() ? Did::Nothing : erase(true);      // held, it takes everything back and stops there: leaving is a press of its own
	Did did = Did::Nothing;
	if (down & KEY_A) did = press(at(row_, col_));
	else if (down & KEY_START) did = finish();
	else if (down & KEY_R) did = space();
	else if (down & KEY_X) did = press(at(2, 0));
	else if (down & KEY_Y) did = turnForm();
	else if (down & KEY_L) did = press(at(2, 11));
	if (state_ != Open) return did;
	constexpr unsigned Dirs = KEY_LEFT | KEY_RIGHT | KEY_UP | KEY_DOWN;
	if (const unsigned d = down & Dirs) { dir_ = d & -d; held_ = 0; next_ = 18; }          // the newest one counts
	else if (held_ < 0 || !(pad & dir_)) { held_ = -1; return did; }
	else if (!repeats(held_, next_)) return did;
	const Did step = move(dir_ == KEY_RIGHT ? 1 : dir_ == KEY_LEFT ? -1 : 0, dir_ == KEY_DOWN ? 1 : dir_ == KEY_UP ? -1 : 0, held_ == 0);
	return did == Did::Nothing ? step : did;
}
Did Writer::pass(int names) {
	while (out_ != in_ && state_ == Open) {
		const Sample s = samples_[out_]; out_ = (out_ + 1) % Samples;
		const Did d = sample(s);
		if (d != Did::Nothing) return d;
	}
	if (scan_ < 0 || state_ != Open) return Did::Nothing;
	const int inside = source_->inside(), all = inside + (part_.empty() && !last_ ? 0 : source_->beside());      // with nothing to go by, the rest of the row says nothing
	for (; names > 0 && scan_ < all; ++scan_, --names)
		if (scan_ < inside) weigh(source_->insideName(scan_), 12, true);
		else weigh(source_->besideName(scan_ - inside), 2, true);
	if (scan_ >= all && !penDown_) { offer(); scan_ = -1; ++change_; }                      // never under the pen
	return Did::Nothing;
}

// ------------------------------------------------------------------ the words offered
void Writer::look() {
	size_t n = text_.size();
	while (n && !isGap(text_[n - 1])) --n;
	part_.clear();
	for (size_t i = n; i < text_.size(); ++i) part_ += plainOf(text_[i]);
	had_.clear(); last_ = 0;
	u32 h = HashFrom; bool any = false, near = false;
	for (size_t i = 0; i < n; ++i) {
		const char16_t c = text_[i];
		if (isGap(c) || c == u'&' || c == u'+') { if (any) { had_.push_back(h); near = true; } if (c != u' ' && c != u'_') near = false; h = HashFrom; any = false; }
		else { h = hashOn(h, plainOf(c)); any = true; }
	}
	if (near && !had_.empty()) last_ = had_.back();
	foundCount_ = 0; scan_ = 0; standing_ = false; stood_ = 0;
}
void Writer::put(u32 hash, const char *at, int len, int score) {
	Found *least = nullptr;
	for (int i = 0; i < foundCount_; ++i) {
		Found &f = found_[i];
		if (f.hash == hash) { f.score = std::min(2000, f.score + score); return; }
		if (!least || f.score <= least->score) least = &f;
	}
	if (foundCount_ < Most) least = &found_[foundCount_++];
	else if (least->score > score) return;
	*least = Found{hash, at, u16(len), s16(score)};
}
void Writer::weigh(std::string_view name, int weight, bool file) {
	struct Token { const char *from, *at, *end; u32 hash; u16 count; bool small, soft, fit, letters, accent; };      // from: with the "&" before it. soft: only a space lies between it and the one before
	Token t[20]; int n = 0;
	if (file) { const std::string_view b = baseOf(name); if (name.size() - b.size() <= 5) name = b; }
	const char *p = name.data(), *const e = p + name.size(), *end = e;
	{ const char *q = p; while (q < e && isDigit(*q)) ++q; const char *r = q; while (r < e && (*r == ' ' || *r == '_' || *r == '-')) ++r; if (q - p >= 3 && r - q >= 2) p = r; }      // "0123 - "
	for (const char *q = p + 1; q < e; ++q) if (*q == '(' || *q == '[') { end = q; break; }              // "(USA) (En,Fr)"
	bool soft = false; const char *joint = nullptr;
	while (p < end && n < 20) {
		const char *const at = p; u32 c = next8(p, end);
		if (!isLetter(char16_t(c)) && !isDigit(char16_t(c))) {
			if (c == u'&' || c == u'+') joint = at; else if (c != u' ' && c != u'_') { soft = false; joint = nullptr; }
			continue;
		}
		Token k{joint ? joint : at, at, p, HashFrom, 0, c >= u'a' && c <= u'z', soft, true, false, false};
		for (;;) {
			const char16_t f = plainOf(char16_t(c));
			k.hash = hashOn(k.hash, f); k.fit &= k.count >= part_.size() || part_[k.count] == f; ++k.count; k.letters |= isLetter(char16_t(c)); k.accent |= c >= 0x80; k.end = p;
			if (p >= end) break;
			const char *q = p; c = next8(q, end);
			if (c == u'\'' || c == u'-' || c == u'.' || c == 0x2019) { if (q >= end) break; const char *r = q; const char16_t after = char16_t(next8(r, end)); if (!isLetter(after) && !isDigit(after)) break; }
			else if (!isLetter(char16_t(c)) && !isDigit(char16_t(c))) break;
			p = q;
		}
		t[n++] = k; soft = true; joint = nullptr;
	}
	for (int i = 0; i < n; ++i) {
		const Token &k = t[i];
		const bool follows = last_ && i && k.soft && t[i - 1].hash == last_;
		if (!k.fit || (k.count <= part_.size() && !(k.count == part_.size() && k.accent && !part_.empty()))) continue;
		if (follows) {                                         // "of the Mist", "& Luigi": what stands behind the last word elsewhere, as far as the next real word
			int j = i; u32 h = k.hash;
			while (t[j].small && j + 1 < n && t[j + 1].soft) h = h * 31 + t[++j].hash;
			if (!t[j].small) { const char *from = part_.empty() ? k.from : k.at; put(h, from, t[j].end - from, weight + 30); continue; }
		}
		if (!k.letters || k.count < 2 || (k.small && part_.empty())) continue;
		if (std::find(had_.begin(), had_.end(), k.hash) != had_.end()) continue;
		put(k.hash, k.at, k.end - k.at, weight);
	}
}
void Writer::offer() {
	weigh(own_, 16, game_);                                     // the name it has: often only a word of it changes
	int rank = 0;
	for (size_t i = 0; i < usual_.size(); ++rank) {             // the usual words come last and weigh little: what the games say goes before
		size_t j = usual_.find(' ', i); if (j == usual_.npos) j = usual_.size();
		u32 h = HashFrom; u32 count = 0; bool fit = true;
		for (const char *p = usual_.data() + i, *e = usual_.data() + j; p < e; ++count) { const char16_t f = plainOf(char16_t(next8(p, e))); h = hashOn(h, f); fit &= count >= part_.size() || part_[count] == f; }
		if (fit && count > part_.size() && std::find(had_.begin(), had_.end(), h) == had_.end()) put(h, usual_.data() + i, j - i, std::max(3, 14 - rank / 4));
		i = j + 1;
	}
	Offer some[12]; int wide[12], count = 0;
	const auto add = [&](std::u16string text, bool whole) {
		if (count == 12) return;
		for (int i = 0; i < count; ++i) if (same(to8(some[i].text), to8(text))) return;
		wide[count] = source_->wide(text); some[count++] = Offer{std::move(text), whole};
	};
	if (text_.empty()) for (const std::string &w : whole_) add(to16(w), true);
	size_t n = text_.size();
	while (n && !isGap(text_[n - 1])) --n;
	const std::u16string head = text_.substr(0, n);
	for (int left = foundCount_; left && count < 12; --left) {  // the best one that is left, of equals the first; only a dozen are ever wanted
		Found *best = found_;
		for (Found *f = found_; f < found_ + foundCount_; ++f) if (f->score > best->score) best = f;
		std::u16string w = to16(std::string_view(best->at, best->len)); best->score = -1;
		std::replace(w.begin(), w.end(), u'_', u' ');
		if (head.empty()) w[0] = capitalOf(w[0]);
		if (can(w) && fits(head + w) && head + w != text_) add(std::move(w), false);
	}
	shown_ = 0;
	for (int k = std::min(count, Words); k > 0 && !shown_; --k) {                          // the best one is always there, and beside it as many as have room
		const int room = Cols / k * KeyStep - 2 - 2 * WordPad;
		bool all = true;                                         // whole names are not passed over for a shorter word
		for (int i = 0; i < k; ++i) all &= wide[i] <= room || (i && !some[i].whole);
		if (!all) continue;
		int got = 0;
		for (int i = 0; i < count && got < k; ++i) if (wide[i] <= room) offers_[got++] = some[i];
		if (got == k) shown_ = k;
	}
	if (!shown_ && count && wide[0] > Cols * KeyStep - 2 - 2 * WordPad) { offers_[0] = some[0]; shown_ = 1; }        // too long for the whole row: the drawing ends it in "..."
	if (!shown_ && row_ == WordRow) row_ = Rows - 1;
	standing_ = true; stood_ = 0;
}

// ------------------------------------------------------------------ the name in the title box
Lines Writer::layLines(const std::u16string &t, bool old, int width, int most, int (*wide)(void *, std::u16string_view), void *with) {
	Lines out; out.old = old; most = std::clamp(most, 1, 2);
	const int n = int(t.size()), dots = wide(with, u"...");
	std::vector<s16> w(n, 0);
	for (int i = 0; i < n; ++i) { const bool two = t[i] >= 0xD800 && t[i] < 0xDC00 && i + 1 < n; w[i] = wide(with, std::u16string_view(t).substr(i, two ? 2 : 1)); if (two) ++i; }
	const auto fill = [&](int from, int first, int to[2]) {     // how many lines from here on; to: where each ends. first: already taken in the first line
		int lines = 0, i = from, used = first;
		while (i < n) {
			int gap = -1, j = i;
			while (j < n) {
				if (t[j] == u' ') gap = j;                         // a space at the end of a line needs no room
				else if (used + w[j] > width && j > i) break;
				used += w[j++];
			}
			const int cut = j >= n ? n : gap > i ? gap : j;
			if (lines < 2) to[lines] = cut;
			if (++lines > most) return lines;
			i = cut; while (i < n && cut < n && t[i] == u' ') ++i;
			used = 0;
		}
		return lines;
	};
	int to[2] = {0, 0}, from = 0, lines = fill(0, 0, to);
	if (!n) { out.count = 1; return out; }
	if (lines > most && !old) {                                // the end is what one writes on: whole words go at the beginning, and if that is not enough, letters
		out.cut = true;
		for (const bool words : {true, false}) for (int i = 1; i < n && lines > most; ++i) {
			if (t[i] == u' ' || isMark(t[i]) || (t[i] >= 0xDC00 && t[i] < 0xE000) || (words && t[i - 1] != u' ')) continue;
			from = i; lines = fill(from, dots, to);
		}
	}
	int i = from;
	for (int k = 0; k < std::min(lines, most); ++k) {
		out.line[k] = t.substr(i, to[k] - i); i = to[k];
		while (i < n && to[k] < n && t[i] == u' ') ++i;
	}
	out.count = std::min(lines, most);
	if (out.cut) out.line[0].insert(0, u"...");
	else if (lines > most) {                                   // the old name, pale: one knows it by its beginning
		out.cut = true; std::u16string &l = out.line[most - 1]; int used = dots;
		size_t k = 0; const size_t at = size_t(to[most - 1]) - l.size();
		while (k < l.size() && used + w[at + k] <= width) used += w[at + k++];
		l.resize(k); while (!l.empty() && l.back() == u' ') l.pop_back();
		l += u"...";
	}
	return out;
}
}
#endif
