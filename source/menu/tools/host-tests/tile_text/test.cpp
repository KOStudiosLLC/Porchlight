// The text to read and the pages "What's new" and "Version history": tileText.cpp, pageNews.cpp and tilePages.cpp with a lower screen that only keeps count, on
// a computer's own files. Where the lines break is compared with a plain way of doing it, and with session M's drawing in the menu's own narrow letters.
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include "../../../universal/source/tilepage/tileText.cpp"
#include "../../../universal/source/tilepage/pageNews.cpp"
#include <cstdio>
#include <deque>
#include <random>
#include <string>
#include <vector>
using std::string; using std::u16string; using std::vector;
static const char *test = "";
#define CHECK(c, ...) do { if (!(c)) { printf("FAILED %s line %d: %s | ", test, __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); exit(1); } } while (0)
static std::mt19937 dice(11);
static int roll(int n) { return int(dice() % u32(n)); }
// ---- memory that may run out
static int refuse = 0;
static bool none() { return refuse && !--refuse; }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return none() ? nullptr : ::operator new(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return none() ? nullptr : ::operator new[](n); }
// ---- the lower screen
static TileTable *up = nullptr; static int at = 0; static std::deque<TileEvent> told;
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
bool TilePage::turning() { return false; }
void TilePage::again(int) { CHECK(up); }
bool TileHost::pageOpen(TileTable &t, int, int line, int dir) { CHECK(up || dir); up = &t; at = line; return true; }
TileEvent TileHost::pagePass() { CHECK(up); if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); if (e.did == TileDid::Step) at = e.line; return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { CHECK(up); up = nullptr; }
// its drawing: tile_text_page_test
bool TileTextPage::opens(const TileLook &, int) { return true; }
bool TileTextPage::work() { return false; }
void TileTextPage::leaves() {}
void TileTextPage::closes() {}
bool TileTextPage::whole(int) const { return true; }
static string heard; void TileHost::sound(TileDid d) { heard += "-sb.<>B?p"[int(d)]; }
static void tell(TileDid d, int line = 0) { TileEvent e; e.did = d; e.line = line; told.push_back(e); CHECK(TilePages::pass() || d == TileDid::Back); }
// ---- letters: as wide as the menu's narrow ones are (graphics/font/ds.nftr), the theme's own two dots more
static const u8 widths[] = {3,3,5,8,6,8,7,2,4,4,8,6,3,6,2,4,6,3,6,6,7,6,6,6,6,6,2,3,4,6,4,8,8,6,6,6,6,5,5,6,6,4,5,6,5,6,6,6,6,6,6,5,6,6,6,6,6,6,5,4,4,4,5,6,4,6,6,6,6,6,5,6,6,2,4,5,3,8,6,6,6,6,5,5,5,6,6,6,6,6,6,5,3,5,10};
static u32 measured = 0; static int fat = 0;                   // fat: that much wider, every letter
static int wide(std::u16string_view t, bool thin) {
	int w = 0;
	for (size_t i = 0; i < t.size(); ++i) {
		const char16_t c = t[i]; ++measured;
		if (c >= 0xD800 && c < 0xDC00) { CHECK(i + 1 < t.size() && t[i + 1] >= 0xDC00 && t[i + 1] < 0xE000, "half a letter measured"); w += 13; ++i; continue; }
		CHECK(c < 0xDC00 || c >= 0xE000, "half a letter measured"); CHECK(c >= ' ');
		w += (c < 127 ? widths[c - 32] : 10) + (thin ? 0 : 2) + fat;
	}
	return w;
}
static TileLook look() { TileLook l = {}; l.high = 26; l.step = 30; l.mid = 51; l.top = 42; l.shown = 4; l.col = 3; l.cols = 26; l.pad = 13; return l; }
static string narrow(const u16string &t) { string o; for (char16_t c : t) o += c < 127 ? char(c) : '?'; return o; }
static bool lay(TileText &t, const string &s, bool heads = true) { return t.take(s.data(), u32(s.size()), heads ? u"Porchlight " : nullptr) && t.lay(look(), wide); }
static string shape(const TileText &t) { string o; for (int i = 0; i < t.rows(); ++i) o += string(1, "#-+"[t.row(i).kind]) + std::to_string(t.row(i).y) + " " + narrow(t.words(i)) + "\n"; return o; }
// ---- the plain way: letters one by one
typedef vector<std::u32string> Split;
struct Plain { char kind; std::u32string words; };
static std::u32string wider(const u16string &t) { std::u32string o; for (size_t i = 0; i < t.size(); ++i) if (t[i] >= 0xD800 && t[i] < 0xDC00) { o += char32_t(0x10000 + ((t[i] - 0xD800) << 10) + (t[i + 1] - 0xDC00)); ++i; } else o += t[i]; return o; }
static int wide32(const std::u32string &t) { u16string o; for (char32_t c : t) if (c > 0xFFFF) { o += char16_t(0xD800 + ((c - 0x10000) >> 10)); o += char16_t(0xDC00 + ((c - 0x10000) & 0x3FF)); } else o += char16_t(c); return wide(o, true); }
static vector<Plain> plainly(const vector<std::pair<bool, Split>> &all, int room) {      // lines of the text: a version or not, its words
	vector<Plain> o;
	for (const auto &l : all) {
		if (l.first) { o.push_back({'#', U"Porchlight " + l.second[0]}); continue; }
		bool first = true; std::u32string now; const auto out = [&] { if (!now.empty()) o.push_back({first ? '-' : '+', now}); if (!now.empty()) first = false; now.clear(); };
		for (std::u32string w : l.second) {
			if (!now.empty() && wide32(now + U" " + w) <= room) { now += U" " + w; continue; }
			out();
			while (wide32(w) > room) { size_t n = 1; while (n < w.size() && wide32(w.substr(0, n + 1)) <= room) ++n; now = w.substr(0, n); out(); w = w.substr(n); }
			now = w;
		}
		out();
	}
	return o;
}
static string utf8(char32_t c) { string o; if (c < 0x80) o += char(c); else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); } else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); } return o; }

static void sizes(const TileText &t) {                         // what is true of every text that has been laid
	const TileLook l = look(); int y = 0, r = 0;
	for (int i = 0; i < t.tiles(); ++i) {
		CHECK(t.tile(i).y == y); y += TileText::Head; for (; r < t.rows() && (i + 1 == t.tiles() || t.row(r).y < t.tile(i + 1).y); ++r) { CHECK(t.row(r).y == y); y += TileText::Line; }
		y += TileText::Foot; if (i + 1 < t.tiles()) CHECK(t.tile(i).y + t.tile(i).high == y); y += l.step - l.high;
	}
	CHECK(r == t.rows()); y -= l.step - l.high; const TileText::Tile &e = t.tile(t.tiles() - 1); const int full = 3 * l.step + l.high, over = y - full, end = t.rest(t.rests() - 1);
	CHECK(t.rest(0) == 0);
	if (over <= 0) { CHECK(t.rests() == 1 && e.y + e.high == y); return; }
	CHECK(end >= over && end < over + 40 && e.y + e.high == full + end, "over %d, end %d, high %d", over, end, e.high);      // the last tile ends where a list's fourth one does
	for (int i = 1; i < t.rests(); ++i) {
		const int s = t.rest(i); CHECK(s > t.rest(i - 1) && s - t.rest(i - 1) < 40); bool good = false;
		for (int k = 0; k < t.tiles() && !good; ++k) good = t.tile(k).y == s;
		for (int k = 0; k < t.rows() && !good; ++k) good = l.mid + t.row(k).y - s == l.top + (t.row(k).kind == TileText::Version ? 4 : 0);
		CHECK(good, "%d rests on nothing", s);
	}
	for (int k = 0; k < 40; ++k) { const int at = roll(y + 60) - 20, i = t.rowAt(at); CHECK((i == t.rows() || t.row(i).y + TileText::Line > at) && (!i || t.row(i - 1).y + TileText::Line <= at)); }
}
static const char *const newsLong = "# 0.3 2026-12-12\nBoxes on the top screen keep up when you scroll fast.\nChange themes without restarting.\nEach game now has one page for its saves, manual, and cheats.\nSee which games are in a folder before you open it.\n"
	"Popular cheats have simpler names, like \"Only you get items\" in Mario Kart DS.\nSwitching games is faster.\nHome works in homebrew too.\nIf a game won't start, the menu tells you why.\nFixed a crash with the \"Freeze Time\" cheat in New Super Mario Bros.\n"
	"Fixed a bug where games couldn't find their saves after \"Reset settings\".\n# 0.2 2026-11-28\nPress POWER during a game to pause it and open Home.\nPick a game to see a short preview on the top screen.\nPress Y on a game to flip its case over and read the manual.\n"
	"Drop a game onto another game to make a folder.\nHide or delete games in the menu.\nUse Porchlight Setup on your computer to add box art and previews.\n";
static void drawn() {                                          // NUI-M/upright/news/news.py layout(): the same lines on the same dots
	test = "as it was drawn"; TileText t; CHECK(lay(t, newsLong)); sizes(t);
	const string want = "#9 Porchlight 0.3\n-22 Boxes on the top screen keep up\n+35 when you scroll fast.\n-48 Change themes without restarting.\n-61 Each game now has one page for its\n+74 saves, manual, and cheats.\n-87 See which games are in a folder\n+100 before you open it.\n"
		"-113 Popular cheats have simpler\n+126 names, like \"Only you get items\" in\n+139 Mario Kart DS.\n-152 Switching games is faster.\n-165 Home works in homebrew too.\n-178 If a game won't start, the menu\n+191 tells you why.\n-204 Fixed a crash with the \"Freeze\n+217 Time\" cheat in New Super Mario\n+230 Bros.\n"
		"-243 Fixed a bug where games couldn't\n+256 find their saves after \"Reset\n+269 settings\".\n#310 Porchlight 0.2\n-323 Press POWER during a game to\n+336 pause it and open Home.\n-349 Pick a game to see a short preview\n+362 on the top screen.\n-375 Press Y on a game to flip its case\n+388 over and read the manual.\n"
		"-401 Drop a game onto another game to\n+414 make a folder.\n-427 Hide or delete games in the menu.\n-440 Use Porchlight Setup on your\n+453 computer to add box art and\n+466 previews.\n";
	CHECK(shape(t) == want, "\n%s", shape(t).c_str());
	const vector<int> rests = {0, 14, 31, 44, 57, 70, 83, 96, 109, 122, 135, 148, 161, 174, 187, 200, 213, 226, 239, 252, 265, 278, 301, 315, 332, 345, 358, 371, 384};
	CHECK(t.rests() == int(rests.size())); for (int i = 0; i < t.rests(); ++i) CHECK(t.rest(i) == rests[i]);
	CHECK(t.tiles() == 2 && t.tile(0).high == 297 && t.tile(1).y == 301 && t.tile(1).high == 199 && !t.thin());
	test = "three lines"; CHECK(lay(t, "# 0.3 2026-12-12\nChange themes without restarting.\nHome works in homebrew too.\nSwitching games is faster.\n")); sizes(t); CHECK(t.rests() == 1 && t.tiles() == 1 && t.tile(0).high == 76 && t.rows() == 4);
	test = "people read Beta 5, the files are called Beta-5"; CHECK(lay(t, "# Beta-5 2027-01-20\nUp-to-date by itself.\n")); CHECK(shape(t).rfind("#", 0) == 0 && shape(t).find("Porchlight Beta 5\n") != string::npos && shape(t).find("Up-to-date by itself.") != string::npos, "%s", shape(t).c_str());
	CHECK(Words::called("Beta-5\nnext line") == "Beta 5" && Words::of("0.3") == u"0.3");
	test = "one version, the box says which"; CHECK(lay(t, "# 0.3 2026-12-12\nA\nB\n", false)); sizes(t); CHECK(shape(t) == "-9 A\n-22 B\n" && t.tiles() == 1 && t.tile(0).high == 50);
}
static void broken() {
	TileText t; string s;
	test = "nothing to read"; for (const char *n : {"", "\n", "# 0.3 2026-12-12\n", "# 0.3\n \r\n\n", "# 0.3\n# 0.2\n"}) CHECK(!lay(t, n) && !t.rows() && !t.tiles() && !t.rests());
	CHECK(!TileText().lay(look(), wide));
	test = "prose: about a game"; { TileText p; const auto prose = [&](const string &w) { return p.take(w.data(), u32(w.size()), nullptr, true) && p.lay(look(), wide); };
	CHECK(prose("One.\n\n# Two\nThree") && shape(p) == "+9 One.\n+22 # Two\n+35 Three\n" && p.tiles() == 1 && p.indent() == 0); s.clear(); for (int i = 0; i < 400; ++i) s += "i "; CHECK(prose(s)); int most = 0;
	for (int i = 0; i < p.rows(); ++i) { const int w = wide(p.words(i), true); CHECK(w <= 182 && p.row(i).kind == TileText::More); most = std::max(most, w); } CHECK(most > 182 - TileText::Indent && p.rests() > 1);
	CHECK(!prose("") && !prose(" \n\n") && !p.rows()); CHECK(lay(p, "One\n") && shape(p) == "-9 One\n" && p.indent() == TileText::Indent); }
	test = "loose ends"; CHECK(lay(t, "Before any version\r\n\n   # 0.3 is no version here\n#0.2 neither\n# 0.1\nlast  one\twithout an end")); CHECK(shape(t) == "-9 Before any version\n-22 # 0.3 is no version here\n-35 #0.2 neither\n#76 Porchlight 0.1\n-89 last  one without an end\n", "\n%s", shape(t).c_str()); sizes(t);
	test = "a word longer than the tile"; s = "# 1\nSee " + string(100, 'w') + " there\n"; CHECK(lay(t, s)); sizes(t);
	CHECK(shape(t) == "#9 Porchlight 1\n-22 See\n+35 " + string(29, 'w') + "\n+48 " + string(29, 'w') + "\n+61 " + string(29, 'w') + "\n+74 " + string(13, 'w') + " there\n", "\n%s", shape(t).c_str());
	test = "no blank at all, and letters of two halves"; s.clear(); for (int i = 0; i < 400; ++i) s += utf8(0x1F600 + i % 60); CHECK(lay(t, s)); sizes(t); for (int i = 0; i < t.rows(); ++i) CHECK(t.words(i).size() == (i + 1 < t.rows() ? 26u : 2u * (400 % 13 ? 400 % 13 : 13)));
	test = "a letter wider than the tile"; fat = 300; CHECK(lay(t, "ab c\n")); CHECK(shape(t) == "-9 a\n+22 b\n+35 c\n"); fat = 0;
	test = "letters without any width"; { struct Flat { static int wide(std::u16string_view, bool) { return 0; } }; s = string(30000, 'x') + " " + string(3000, 'y'); for (int i = 0; i < 2000; ++i) s += " z"; CHECK(t.take(s.data(), u32(s.size()), nullptr) && t.lay(look(), Flat::wide)); string all; for (int i = 0; i < t.rows(); ++i) { CHECK(t.row(i).bytes <= 1024); all += narrow(t.words(i)); } string want; for (char c : s) if (c != ' ') want += c; string got; for (char c : all) if (c != ' ') got += c; CHECK(got == want); }
	test = "a number no tile has room for"; CHECK(lay(t, "# " + string(60, '8') + "\nA\n# 1\nB\n")); CHECK(t.thin() && wide(t.words(0), true) <= 182 && wide(t.words(0) + u"8", true) > 182 && narrow(t.words(2)) == "Porchlight 1"); CHECK(lay(t, "# 20268888888888\nA\n") && t.thin() && narrow(t.words(0)) == "Porchlight 20268888888888");
	test = "too long to be kept"; s.assign(0x10000, 'a'); CHECK(!lay(t, s)); s.pop_back(); CHECK(lay(t, s)); sizes(t);
	test = "bytes that are no letters"; for (int n = 0; n < 4000; ++n) { s = roll(2) ? "# 0.3 2026-12-12\n" : ""; for (int i = roll(400); i > 0; --i) s += roll(3) ? char(roll(256)) : " \n#a"[roll(4)]; if (lay(t, s, roll(2))) { sizes(t); for (int i = 0; i < t.rows(); ++i) { CHECK(t.row(i).at + t.row(i).bytes <= s.size()); CHECK(wide(t.words(i), true) <= 182 + 12); } } }
}
static void anyText() {
	test = "any text"; TileText t;
	for (int n = 0; n < 1500; ++n) {
		vector<std::pair<bool, Split>> all; string s; const int kind = roll(4);
		for (int l = 1 + roll(kind ? 12 : 60); l > 0; --l) {
			if (all.empty() || !roll(5)) { all.push_back({true, {U"0." + std::u32string(1, U'0' + roll(10))}}); s += "# 0." + string(1, char(all.back().second[0][2])) + " 2026-12-12\n"; }
			Split w; for (int k = 1 + roll(16); k > 0; --k) { std::u32string o; for (int c = 1 + roll(roll(12) ? 9 : 90); c > 0; --c) o += kind == 2 && !roll(3) ? char32_t(0x3041 + roll(80)) : kind == 3 && !roll(5) ? char32_t(0x1F600 + roll(60)) : char32_t(U'a' + roll(26)); w.push_back(o); }
			all.push_back({false, w}); for (size_t k = 0; k < w.size(); ++k) { if (k) s += ' '; for (char32_t c : w[k]) s += utf8(c); } s += '\n';
		}
		CHECK(lay(t, s)); sizes(t); const vector<Plain> want = plainly(all, 175); CHECK(int(want.size()) == t.rows(), "%d lines, not %d", t.rows(), int(want.size()));
		for (int i = 0; i < t.rows(); ++i) CHECK("#-+"[t.row(i).kind] == want[i].kind && wider(t.words(i)) == want[i].words, "text %d, line %d", n, i);
	}
}
// ---- how it moves
static int seen(TileTextWay &w, unsigned pad, string *said = nullptr) { const TileDid d = w.keys(pad); if (said && d != TileDid::Nothing) *said += "-sb"[int(d)]; const int was = w.down(); const bool moved = w.tick(); CHECK(moved == (w.down() != was)); return w.down() - was; }
static int settle(TileTextWay &w, string *said = nullptr) { int n = 0; while (!w.stands()) { seen(w, 0, said); CHECK(++n < 4000, "it never comes to rest"); } return n; }
static bool atRest(const TileText &t, int down) { for (int i = 0; i < t.rests(); ++i) if (t.rest(i) == down) return true; return false; }
static void moves() {
	TileText t; TileTextWay w; string said;
	test = "what fits does not move"; CHECK(lay(t, "# 0.3\nA\nB\n")); w.open(t); for (int i = 0; i < 3000; ++i) { w.pen(i % 90 > 40, 60 + i % 100, true); CHECK(!seen(w, unsigned(roll(4096)), &said) && !w.down()); } w.pen(false, 0, false); CHECK(said.empty() && w.stands());
	test = "a line a press"; CHECK(lay(t, newsLong)); const int last = t.rests() - 1, end = t.rest(last); w.open(t); said.clear(); seen(w, KEY_DOWN, &said); CHECK(said.empty() && w.down() <= 1); settle(w); w.open(t); seen(w, 0);      // held since before it was opened: no press
	for (int i = 1; i <= last; ++i) { said.clear(); for (int k = 0; k < 4; ++k) seen(w, KEY_DOWN, &said); const int n = settle(w, &said) + 4; CHECK(w.down() == t.rest(i) && said == "s" && n >= 6 && n <= 16, "%d refreshes, at %d", n, w.down()); }
	said.clear(); seen(w, KEY_DOWN, &said); int most = 0, n = 0; while (!w.stands()) { seen(w, 0, &said); most = std::max(most, w.down() - end); ++n; } CHECK(said == "b" && most == 4 && n == 8 && w.down() == end, "%s %d %d", said.c_str(), most, n);
	for (int i = last - 1; i >= 0; --i) { seen(w, KEY_UP); settle(w); CHECK(w.down() == t.rest(i)); } seen(w, KEY_UP); CHECK(w.down() == -2); settle(w); CHECK(!w.down());
	test = "held"; seen(w, 0); said.clear(); int fast = 0, still = 0; n = 0; bool arrived = false;
	for (; n < 600 && !arrived; ++n) { const int by = seen(w, KEY_DOWN, &said); fast = std::max(fast, by); if (n > 12 && !by) ++still; arrived = w.down() == end; }
	CHECK(arrived && said == "s" && fast == 2 && still < 4 && n > 180 && n < 260, "%d refreshes, %d a refresh, stood %d, %s", n, fast, still, said.c_str()); for (int i = 0; i < 200; ++i) seen(w, KEY_DOWN, &said); CHECK(said == "sb" && w.down() == end && w.stands());      // one bump, however long it is held
	test = "let go in the middle"; for (int i = 0; i < 300; ++i) { w.open(t); seen(w, 0); const int hold = 1 + roll(220); for (int k = 0; k < hold; ++k) seen(w, KEY_DOWN); const int was = w.down(); settle(w); CHECK(atRest(t, w.down()) && w.down() >= was - 1 && w.down() - was <= 32, "%d to %d", was, w.down()); }
	test = "a page"; w.open(t); seen(w, 0); said.clear(); seen(w, KEY_R, &said); n = settle(w); CHECK(w.down() == 109 && n < 32, "at %d, %d refreshes", w.down(), n); seen(w, KEY_R); settle(w); CHECK(w.down() == 213); seen(w, KEY_L); settle(w); CHECK(w.down() == 109); for (int i = 0; i < 3; ++i) { seen(w, KEY_R, &said); settle(w); } CHECK(w.down() == end && said == "ssss"); seen(w, KEY_R, &said); settle(w); CHECK(said == "ssssb" && w.down() == end); seen(w, KEY_L | KEY_R, &said); CHECK(said == "ssssb");
	test = "a page, and back at once"; w.open(t); seen(w, 0); for (int i = 0; i < 12; ++i) seen(w, i ? 0 : KEY_R); { const int was = w.down(); int far = was; seen(w, KEY_L); while (!w.stands()) { seen(w, 0); far = std::max(far, w.down()); } CHECK(!w.down() && far - was <= 24, "%d to %d", was, far); }
	test = "the pen"; w.open(t); seen(w, 0); int y = 150; for (int i = 0; i < 40; ++i, y -= 2) { w.pen(true, y, true); seen(w, i % 2 ? KEY_DOWN : 0); } CHECK(std::abs(w.down() - (150 - y - 4)) <= 4, "%d for %d", w.down(), 150 - y); const int left = w.down(); w.pen(false, 0, false); settle(w); CHECK(atRest(t, w.down()) && w.down() > left && w.down() < left + 40);
	w.open(t); seen(w, 0); for (int i = 0; i < 60; ++i) { w.pen(true, 60 + i, true); seen(w, 0); CHECK(w.down() <= 0 && w.down() >= -4); } CHECK(w.down() == -4); w.pen(false, 0, false); settle(w); CHECK(!w.down());
	w.open(t); seen(w, 0); for (int i = 0; i < 30; ++i) { w.pen(true, 30 + i, false); CHECK(!seen(w, 0)); } w.pen(false, 0, false); w.pen(true, 100, true); seen(w, 0); for (int py : {97, 103, 98}) { w.pen(true, py, true); seen(w, 0); CHECK(!w.down()); } w.pen(false, 0, false); settle(w); CHECK(!w.down());      // from the title box, and a tap
	test = "anything at all"; for (int k = 0; k < 400; ++k) {
		w.open(t); unsigned pad = 0; bool pen = false; int py = 0, was = 0;
		for (int i = 0; i < 400; ++i) { if (!roll(9)) pad = unsigned(roll(4096)) & (roll(2) ? KEY_DOWN | KEY_UP | KEY_L | KEY_R : KEY_DOWN); if (!roll(25)) { pen = !pen; py = roll(192); } if (pen) py = std::clamp(py + roll(25) - 12, 0, 191); w.pen(pen, py, py > 42); const TileTextWay kept = w; seen(w, pad); CHECK(w.down() >= -8 && w.down() <= end + 8 && std::abs(w.down() - was) <= 53, "from %d to %d", was, w.down()); if (!roll(6)) w = kept; was = w.down(); }
		w.pen(false, 0, false); settle(w); CHECK(atRest(t, w.down()));
	}
}
// ---- the pages, on files
static string folder;
static string textOf(TileTable &s) { CHECK(s.own() && s.own()->kind == TileSelf::Text); TileText &t = static_cast<TileTextSheet &>(s).read; return t.lay(look(), wide) ? shape(t) : ""; }
static void put(const string &path, const string &s) { FILE *f = fopen(path.c_str(), "wb"); CHECK(f && fwrite(s.data(), 1, s.size(), f) == s.size() && !fclose(f)); }
static string past(const vector<std::pair<string, uint32_t>> &v, const string &news = "Fixed a crash.\nHome is faster.\n") {      // versions.bin, as tools/whatsnew.py makes it
	string table, text; const uint32_t at = uint32_t(16 + 32 * v.size());
	for (const auto &o : v) { char d[24]; snprintf(d, sizeof d, " %04u-%02u-%02u\n", o.second / 10000 % 10000, o.second / 100 % 100, o.second % 100); const string t = "# " + o.first + d + news; History::Version r = {}; memcpy(r.name, o.first.data(), std::min<size_t>(o.first.size(), 15)); r.date = o.second; r.at = at + uint32_t(text.size()); r.bytes = uint32_t(t.size()); uint8_t sum[32]; Sha256::of(t.data(), r.bytes, sum); memcpy(&r.sum, sum, 4); table.append(reinterpret_cast<const char *>(&r), 32); text += t; }
	History::Top h = {{'P', 'V', 'H', '1'}, uint32_t(v.size()), at, at + uint32_t(text.size())}; return string(reinterpret_cast<const char *>(&h), 16) + table + text;
}
static void pages() {
	const string file = folder + "/whatsnew.bin", all = folder + "/versions.bin"; const string five = "# 0.6 2027-03-01\nSix\n# 0.5 2027-02-01\nFive\n# 0.4 2027-01-01\nFour\n# 0.3 2026-12-12\nThree\n# 0.2 2026-11-28\nTwo\n";
	const auto write = [&](const string &s) { CHECK(WhatsNew::write(file.c_str(), reinterpret_cast<const uint8_t *>(s.data()), uint32_t(s.size()))); };
	test = "What's new: none"; CHECK(!sheetNews(file, "0.2", "0.3")); put(file, ""); CHECK(!sheetNews(file, "0.2", "0.3"));
	test = "What's new"; write(five); { auto p = sheetNews(file, "0.2", "0.6"); CHECK(p && p->title == u"What's new" && p->name.empty() && p->back == u"Back" && !p->second && p->icon == -1 && !p->lines()); CHECK(textOf(*p) == "#9 Porchlight 0.6\n-22 Six\n#63 Porchlight 0.5\n-76 Five\n#117 Porchlight 0.4\n-130 Four\n#171 Porchlight 0.3\n-184 Three\n", "\n%s", textOf(*p).c_str()); sizes(static_cast<TileTextSheet &>(*p).read); }
	CHECK(textOf(*sheetNews(file, "0.5", "0.6")) == "#9 Porchlight 0.6\n-22 Six\n"); CHECK(!sheetNews(file, "0.6", "0.6")); CHECK(!sheetNews(file, "0.2", "0.7")); CHECK(textOf(*sheetNews(file, "0.1", "0.6")).find("Porchlight 0.2\n") != string::npos);
	CHECK(textOf(*sheetNews(file, "0.3", "")) == "#9 Porchlight 0.3\n-22 Three\n#63 Porchlight 0.2\n-76 Two\n"); CHECK(!sheetNews(file, "0.7", ""));      // nothing offered: the one that runs
	test = "What's new: damaged"; { string s(32768, 0); FILE *f = fopen(file.c_str(), "rb"); CHECK(fread(&s[0], 1, s.size(), f) == s.size()); fclose(f); for (size_t i = 0; i < 64 + five.size(); ++i) { if (i >= 40 && i < 64) continue; string d = s; d[i] ^= 4; put(file, d); CHECK(!sheetNews(file, "0.2", "0.6"), "byte %d", int(i)); } }
	test = "Version history"; CHECK(!sheetHistory(all, "0.3")); put(all, past({{"0.3", 20261212}, {"0.2", 20261128}, {"0.1", 20261301}, {"0.0.9", 0}}));
	{ auto p = sheetHistory(all, "0.2"); CHECK(p && p->title == u"Version history" && p->back == u"Back" && !p->second && p->name.empty() && p->lines() == 4); const auto l = [&](int i) { TileLine t; p->line(i, t); CHECK(t.does == u"Open" && t.say.empty() && !t.pale && !t.turns); return narrow(t.word) + "|" + narrow(t.value) + (t.on ? "|on" : ""); }; CHECK(l(0) == "0.3|Dec 12, 2026" && l(1) == "0.2|Installed|on" && l(2) == "0.1|" && l(3) == "0.0.9|"); }
	test = "one version, and back"; CHECK(TilePages::open(sheetHistory(all, "0.2"))); TileTable *const list = up; tell(TileDid::Step, 1); tell(TileDid::Press, 1); CHECK(up != list && up->title == u"0.2" && up->name == u"Nov 28, 2026" && up->second && up->back == u"Back" && !up->lines() && textOf(*up) == "-9 Fixed a crash.\n-22 Home is faster.\n");
	heard.clear(); tell(TileDid::Press); CHECK(heard == "b"); tell(TileDid::Back); CHECK(up == list && at == 1);
	test = "one version is damaged"; { string d = past({{"0.3", 20261212}, {"0.2", 20261128}}); d[d.size() - 3] ^= 1; put(all, d); } tell(TileDid::Press, 1); CHECK(up != list && up->title == u"0.2" && up->name == u"This page is damaged" && !up->lines() && !up->own() && up->back == u"Back"); tell(TileDid::Back); CHECK(up == list && at == 1);
	test = "no memory for it"; for (int k = 1; k < 9; ++k) { put(all, past({{"0.3", 20261212}, {"0.2", 20261128}})); refuse = k; tell(TileDid::Press, 0); const bool out = !refuse; refuse = 0; CHECK(up == list ? out : up->title == u"0.3"); if (up != list) tell(TileDid::Back); CHECK(up == list); } TilePages::drop();
	{ TileText t; for (int k = 1; k < 5; ++k) { refuse = k; const bool ok = lay(t, newsLong); CHECK(ok == (k == 5 || refuse), "%d", k); refuse = 0; if (!ok) CHECK(!t.rows() && !t.tiles() && !t.rests()); } write(five); for (int k = 1; k < 6; ++k) { refuse = k; const bool there = !!sheetNews(file, "0.2", "0.6"); CHECK(there == !!refuse); refuse = 0; } for (int k = 1; k < 5; ++k) { refuse = k; const bool there = !!sheetHistory(all, "0.2"); CHECK(there == !!refuse); refuse = 0; } }
	test = "512 versions"; { vector<std::pair<string, uint32_t>> v; for (int i = 512; i > 0; --i) v.push_back({std::to_string(i / 100) + "." + std::to_string(i % 100), uint32_t(20000000 + (i / 20) * 10000 + 100 * (1 + i % 12) + 1 + i % 28)}); put(all, past(v)); auto p = sheetHistory(all, "0.1"); CHECK(p && p->lines() == 512); TileLine t; p->line(511, t); CHECK(t.word == u"0.1" && t.on); for (int i = 0; i < 512; i += 73) { auto g = p->press(i); CHECK(g.way == TileGo::Open && g.page && g.page->title == Words::of(v[i].first.c_str()) && textOf(*g.page).size()); }
		v.push_back({"0.0", 20000101}); put(all, past(v)); CHECK(!sheetHistory(all, "0.1")); }
	test = "a damaged history"; { const string d = past({{"0.3", 20261212}, {"0.2", 20261128}, {"0.1", 20261101}}); for (size_t cut = 0; cut <= d.size(); ++cut) for (int bit : {0, 1, 128}) { string e = d.substr(0, bit ? d.size() : cut); if (bit && cut < d.size()) e[cut] ^= char(bit); put(all, e); auto p = sheetHistory(all, "0.2"); if (!p) continue; CHECK(p->lines() > 0 && p->lines() <= 3); for (int i = 0; i < p->lines(); ++i) { TileLine t; p->line(i, t); auto g = p->press(i); CHECK(g.way == TileGo::Open && g.page); if (g.page->name != u"This page is damaged") CHECK(textOf(*g.page) == "-9 Fixed a crash.\n-22 Home is faster.\n"); } } }
	test = "the longest there can be"; { string s = "# 0.3 2026-12-12\n"; while (s.size() < 8000) s += "Every piece of news here is as long as a piece may be, which is one hundred and fifty signs, and the next one has just the same words as this one had.\n"; measured = 0; TileText t; CHECK(lay(t, s)); sizes(t); printf("8 KB: %d lines, %u letters measured, %d dots, %d places\n", t.rows(), measured, t.rest(t.rests() - 1), t.rests()); }
}
int main(int, char **a) { folder = a[1]; drawn(); broken(); anyText(); moves(); pages(); printf("ok\n"); }
