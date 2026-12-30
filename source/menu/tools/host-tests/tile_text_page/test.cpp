// A text to read, drawn (tileTextPage.cpp), in the page of wide tiles (tilePage.cpp), with the stand-ins of tile_page/test.cpp. The text is drawn here a second time in the
// plainest way, dot by dot, and every refresh is compared with that: at rest, on the move, and while a list and the text go past each other. The blank comes at
// any moment of the main loop's work.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <random>
#include <string>
#include <vector>
static int refuse = 0;                                     // the so-manyth memory that is asked for is not there
static bool none_() { return refuse && !--refuse; }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return none_() ? nullptr : ::operator new(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return none_() ? nullptr : ::operator new[](n); }
#define private public
#define main(...) listsMain(__VA_ARGS__)
#include "../tile_page/test.cpp"
#undef main
#undef private
typedef std::vector<u8> Dots;
static TileTextSheet *text = nullptr;                      // the page that stands, or comes: null, it is `made`
static struct { Dots before; std::vector<std::pair<int, Dots>> seen; int dir = 0; } go_;       // the turn: what stood, and each refresh of it with how far it has gone
static int poorSeen = 0, lessSeen = 0; static u32 waitsMost = 0;
static Dots whole(const TileTextSheet &p, bool letters) {  // the text from 64 lines above its first tile to 300 below its last one
	const TileText &t = p.read; const auto &end = t.tile(t.tiles() - 1); const int high = end.y + end.high + 364; Dots o(high * 256);
	for (int i = 0; i < t.tiles(); ++i) for (int y = 0; y < t.tile(i).high; ++y) for (int x = 0; x < 208; ++x) {
		const int foot = theme.high - 1 - theme.centre, left = t.tile(i).high - 1 - y; o[(64 + t.tile(i).y + y) * 256 + 24 + x] = u8(tileDot(x, y <= theme.centre ? y : left < foot ? theme.high - 1 - left : theme.centre));
	}
	if (letters) for (int i = 0; i < t.rows(); ++i) {
		const auto &r = t.row(i); const bool head = r.kind == TileText::Version, thin = !head || t.thin(); int x = 24 + theme.pad + (head ? 0 : TileText::Indent); const int y0 = 64 + r.y + TileText::Base - 10;
		if (r.kind == TileText::First) for (int y = 0; y < 2; ++y) for (int q = 0; q < 2; ++q) o[(64 + r.y + 5 + y) * 256 + 24 + theme.pad + q] = theme.ink[0][3];
		for (char16_t c : t.words(i)) { for (int y = 0; y < 11; ++y) for (int q = 0; q < letterWide(c, thin); ++q) if (const int v = letterDot(c, thin, q, y); v && x + q < 232) o[(y0 + y) * 256 + x + q] = theme.ink[0][v]; x += letterWide(c, thin); }
	}
	return o;
}
static Dots full, bare;
static Dots seenAt(const Dots &all, int down) {            // what the screen shows of it
	Dots o(192 * 256); for (int y = theme.top; y < Bar; ++y) if (const int q = 64 + y - theme.mid + down; q >= 0 && (q + 1) * 256 <= int(all.size())) std::copy_n(all.begin() + q * 256, 256, o.begin() + y * 256); return o;
}
static bool poor() { bool o = false; for (int r = 0; r < 32; ++r) o |= text->page.kept && text->page.kept->strips[r].row != TileTextPage::None && text->page.kept->strips[r].poor; return o; }
static void look_() {
	const Dots got = layerNow();
	if (h->mv.on) { if (h->mv.at < 1) CHECK(got == go_.before, "what goes does not stand until it begins"); else go_.seen.push_back({h->mv.shift, got}); return; }
	if (!text) return;
	CHECK(last.frameY >= 192 && last.pointer >= 192 && last.wordY >= 192, "a text has a frame");
	const Dots want = seenAt(full, shownS), plain_ = seenAt(bare, shownS); const bool less = poor(); poorSeen += less;
	{ int bad = 0, lo = 999, hi = -1; for (int i = 0; i < 192 * 256; ++i) if (got[i] != want[i] && !(less && got[i] == plain_[i])) { ++bad; lo = std::min(lo, i / 256); hi = std::max(hi, i / 256); }
		if (bad) { printf("%d dots differ, lines %d to %d; page first %d, lift %d, origin %d, map %d..%d, tiles %d, ends %d over %d dir %d, free %d\n", bad, lo, hi, text->page.first, lift, origin, mapLo, mapHi, text->read.tiles(), int(h->mv.ends), int(h->mv.over), h->mv.dir, poolFree);
			int a, b; text->page.window(shownS, a, b); for (int r = a; r <= b; ++r) { const auto &t = text->page.kept->strips[r & 31]; const auto *const m = text->page.row(r); int same = 0; for (int c = 0; c < theme.cols && m; ++c) same += vMap[(r & 31) * 32 + ((theme.col + origin + c) & 31) + ((theme.col + origin + c) & 32) * 32] == m[c]; printf("row %d: strip %d own %x poor %d used %u of %u, on the layer %d of %d\n", r, t.row, t.own, t.poor, u32(t.used), u32(text->page.now), same, theme.cols); } } }
	for (int i = 0; i < 192 * 256; ++i) CHECK(got[i] == want[i] || (less && got[i] == plain_[i]), "at %d dots the layer at %d, %d shows %d, not %d", shownS, i % 256, i / 256, got[i], want[i]);
}
static void made_(TileTextSheet &p, const std::string &s, bool heads = true) { CHECK(p.read.take(s.data(), u32(s.size()), heads ? u"Porchlight " : nullptr), "no memory"); p.title = u"What's new"; p.back = u"Back"; p.second = !heads; }
static void standsNow(TileTextSheet *p) { text = p; if (p) { full = whole(*p, true); bare = whole(*p, false); } }
static void rounds(int n) { for (int i = 0; i < n; ++i) round_(); }
static void begin(const char *name) { test = name; gone = nullptr; made = nullptr; others = look_; boxHeld = false; vRight = 0; told.clear(); refresh = 0; pad = 0; since = 0; stoodMost = stoodSince = 0; for (u32 &t : vTiles) t = dice(); for (vu16 &v : vMap) v = 0; chance = false; gapMost = 0; live = false; }
static void opened(TileTextSheet &p) { CHECK(open(p, theme), "no memory"); standsNow(&p); live = true; show(); rounds(4); }
static u32 textTakes() { u32 n = 0; if (text && text->page.kept) { for (auto &s : text->page.kept->strips) n += __builtin_popcount(s.own); for (auto &s : text->page.kept->past) n += __builtin_popcount(s.own); n += __builtin_popcount(text->page.kept->plain.own); } return n; }
static void counted() {                                    // every small tile belongs to somebody
	u32 own = textTakes(); for (Slot &s : h->slots) if (s.own) for (auto &r : s.map) for (u16 m : r) own += (m & 1023) >= poolFirst;
	if (h->cutsTwo) own += 2 * theme.cols;
	if (h->joined) own += std::min(Joins, (Bar - theme.top) / theme.step + 2) * theme.cols;
	CHECK(own == tilesTaken() && int(own) + poolFree == Tiles - poolFirst, "%u small tiles have an owner, %u are taken, %d are free", own, tilesTaken(), poolFree);
}
static void rest(int most = 400) { int n = 0; while (!text->page.way.stands() && n++ < most) round_(); CHECK(text->page.way.stands(), "it never comes to rest: %d dots", shownS); round_(); }
// from the page that stands to another; nothing is looked at twice: each refresh of it is what stood, so far to one side, and what comes, the same way behind it
static void turnTo(TileTable &t, TileTextSheet *p, int line, int dir, bool ok = true) {
	go_.before = layerNow(); go_.seen.clear(); go_.dir = dir; TileTextSheet *const was = text; text = nullptr;
	const bool did = turn(t, line, dir); CHECK(did == ok, "turn() says %d", did); if (!did) { text = was; return; }
	if (p) standsNow(p);
	if (!p) made = static_cast<Made *>(&t);
	const int real = h->mv.dir; int n = 0; while (turning() || h->mv.over) { round_(); CHECK(++n < 80, "the turn does not end: refresh %d, written %d", int(h->mv.at), int(h->mv.have)); }
	const bool less = p && poor(); lessSeen += less; if (!p) while (!stands()) round_();
	const Dots after = layerNow(); if (real) CHECK(go_.seen.size() >= 10, "only %d refreshes of it", int(go_.seen.size())); else CHECK(go_.seen.empty(), "at once, and yet a movement");
	for (size_t f = 0; f < go_.seen.size() && (was || p); ++f) for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {      // (from list to list: tile_page_test)
		const int by = go_.seen[f].first, a = x + by, b = a - real * 304, got = go_.seen[f].second[y * 256 + x], one = a >= 0 && a < 256 ? go_.before[y * 256 + a] : 0, two = b >= 0 && b < 256 ? after[y * 256 + b] : 0;
		if (real < 0 && a >= 232 - 24 && a < 232) continue;     // the edge that has left on one side and is taken away
		if (real > 0 && a >= 24 && a < 48) continue;
		CHECK(got == (one ? one : two) || (!two && !one && !got) || (f == 0 && real > 0 && !got && !one), "refresh %d of the turn (%d, %d dots): the layer at %d, %d shows %d, not %d or %d", int(f) + 1, real, by, x, y, got, one, two);
	}
	rounds(4); for (int k = 0; less && poor(); ++k) { round_(); CHECK(k < 24, "letters are still missing, %d small tiles are free", poolFree); }
	counted();
}
static const char *const pieces[] = {"The menu starts sooner.", "Fixed a bug where the menu music started over when you closed a game.", "Search works in longer lists.", "Box art looks sharper.", "Fixed pages that were hard to read on the smaller DSi, and a few more words so that this one goes on for four lines or so in the narrow letters.", "Previews start sooner."};
static std::string some(int versions, int each, int seed) { std::string s; std::mt19937 d(seed); for (int v = versions; v; --v) { s += "# 0." + std::to_string(v) + " 2026-12-12\n"; for (int i = 1 + int(d() % u32(each)); i; --i) s += std::string(pieces[d() % 6]) + "\n"; } return s; }

static void walks() {
	TileTextSheet p; made_(p, some(6, 6, 3)); begin("line by line"); opened(p); const TileText &t = p.read; CHECK(t.rests() > 12, "too short a text");
	CHECK(shownBox.one == p.title && shownBox.back == p.back && shownBox.does.empty() && shownBox.count.empty() && !shownBox.upper, "the box");
	for (int i = 1; i < t.rests(); ++i) { press(KEY_DOWN); rest(); CHECK(shownS == t.rest(i), "line %d: %d dots", i, shownS); counted(); }
	told.clear(); press(KEY_DOWN); CHECK(countOf(TileDid::Bump) == 1, "no bump at the end"); rest(); CHECK(shownS == t.rest(t.rests() - 1), "the bump leaves it at %d", shownS);
	for (int i = t.rests() - 2; i >= 0; --i) { press(KEY_UP); rest(); CHECK(shownS == t.rest(i), "back, line %d: %d dots", i, shownS); }
	CHECK(stoodMost == 0, "it stood for %u refreshes", stoodMost); told.clear(); press(KEY_UP); CHECK(countOf(TileDid::Bump) == 1, "no bump at the beginning"); rest();
	pad = KEY_DOWN; int n = 0; while (shownS != t.rest(t.rests() - 1)) { round_(); CHECK(++n < 4000, "held, it does not arrive"); } for (int i = 0; i < 30; ++i) round_(); pad = 0; rest(); CHECK(stoodMost == 0, "held it stood for %u refreshes", stoodMost);
	pad = KEY_UP; rounds(90); pad = KEY_DOWN; rounds(50); pad = KEY_UP; rounds(300); pad = 0; rest(); CHECK(stoodMost <= 1, "turning round it stood for %u refreshes", stoodMost);
	const u32 before = tileCount.waits[0]; while (shownS != t.rest(t.rests() - 1)) { press(KEY_R); rest(); } while (shownS) { press(KEY_L); rest(); } waitsMost = std::max(waitsMost, stoodMost); CHECK(stoodMost <= 6, "a page stood for %u refreshes (%u in all)", stoodMost, tileCount.waits[0] - before);
	pad = KEY_TOUCH; penX = 100; for (int y = 160; y >= 60; y -= 4) { penY = y; round_(); } rounds(8); CHECK(std::abs(shownS - 96) <= 8, "with the pen's 100 it went %d", shownS); pad = 0; rest();
	told.clear(); pad = KEY_TOUCH; penX = 200; penY = 180; rounds(3); pad = 0; rounds(2); CHECK(countOf(TileDid::Pen) == 1 && told[0].x == 200 && told[0].y == 180, "a tap on the bar"); rest();
	told.clear(); press(KEY_A); press(KEY_LEFT); press(KEY_RIGHT); CHECK(told.empty(), "a key that does nothing here is told"); press(KEY_X); CHECK(countOf(TileDid::Key) == 1 && told[0].keys == KEY_X, "X");
	told.clear(); press(KEY_B); rounds(2); CHECK(countOf(TileDid::Back) == 1, "B, %d times", countOf(TileDid::Back)); const int at = shownS; rounds(5); CHECK(shownS == at, "after B it goes on");
	press(KEY_DOWN); rest(); CHECK(shownS != at, "nobody took it away, and it does not move any more"); press(KEY_B); rounds(1); press(KEY_B); rounds(2); CHECK(countOf(TileDid::Back) == 3, "B again, %d times", countOf(TileDid::Back)); stop(); text = nullptr;
}
static void shapes() {                                     // short ones, one without a heading, a heading too wide, many versions
	for (int k = 0; k < 6; ++k) {
		TileTextSheet p; made_(p, k == 0 ? "# 0.1\nOne.\n" : k == 1 ? "Just this one line.\n" : k == 2 ? "# 0.123456789012345678901 beta\nOne.\nTwo.\n" : k == 3 ? some(80, 3, 5) : k == 4 ? "Wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww.\n" : some(1, 6, 9), k != 1 && k != 4); if (k == 1) p.name = u"Dec 12, 2026", p.second = true;
		begin("shapes"); opened(p); if (k == 1) CHECK(shownBox.two == p.name && shownBox.upper, "the date"); told.clear(); press(KEY_DOWN); rest(); if (p.read.rests() == 1) CHECK(told.empty() && !shownS, "what fits moves");
		pad = KEY_R; for (int i = 0; i < 40; ++i) { round_(); if (i % 8 == 7) pad ^= KEY_R; } pad = 0; rest(); counted(); stop(); text = nullptr;
	}
}
static void turnsBoth() {
	Made list(12), few(4), none(0), heavy(12); heavy.longOne = true; heavy.second = true; TileTextSheet p, q; made_(p, some(7, 6, 4)); made_(q, some(1, 3, 2), false);
	begin("from a list to the text and back"); made = &list; others = look_; CHECK(open(list, theme, 3), "no memory"); live = true; show(); rounds(4);
	turnTo(p, &p, 0, 1); CHECK(shownBox.one == p.title && shownBox.does.empty(), "the box says '%s'", plain(shownBox.one).c_str()); turnTo(list, nullptr, 3, -1); CHECK(line() == 3 && shownBox.count.size(), "back");
	const int every = theme.step & -theme.step;
	for (int i = 0; i < 40; ++i) {                             // from any line, back at any moment
		turnTo(p, &p, 0, 1); pad = i % 3 == 0 ? KEY_DOWN : 0; rounds(i * 3); if (i % 3 == 1) { press(KEY_R); rounds(i % 7); } if (i % 3 == 2) { pad = KEY_TOUCH; penX = 99; for (int y = 0; y < 5 + i; ++y) { penY = 160 - y * 2; round_(); } }
		told.clear(); pad = KEY_B; int n = 0; while (!countOf(TileDid::Back)) { round_(); CHECK(++n < 4, "B is not told"); } pad = 0; CHECK(shownS % every == 0, "it stops at %d", shownS);
		if (i < 16) for (int k = 1; k < 5; ++k) { refuse = k; turnTo(q, &q, 0, 1, false); refuse = 0; rounds(5); counted(); } if (i % 5 == 4) { turnTo(few, nullptr, i % 4, -1); turnTo(q, &q, 0, 1); turnTo(few, nullptr, 0, -1); turnTo(list, nullptr, i % 12, 1); } else turnTo(list, nullptr, i % 12, -1);
		CHECK(h->mv.dir != 0, "it did not slide");
	}
	turnTo(p, &p, 0, 0); turnTo(p, &p, 0, 1); turnTo(few, nullptr, 2, 0); turnTo(none, nullptr, 0, 1); turnTo(q, &q, 0, 1); turnTo(none, nullptr, 0, -1); turnTo(few, nullptr, 1, 1);
	turnTo(p, &p, 0, 1); made_(q, some(3, 3, 8)); turnTo(q, &q, 0, 1); turnTo(p, &p, 0, -1); turnTo(heavy, nullptr, 2, 1); poorSeen = 0; turnTo(p, &p, 0, 1); rounds(10); CHECK(!poor(), "letters are missing for good");
	pad = KEY_DOWN; go_.before = layerNow(); turnTo(list, nullptr, 0, -1); pad = 0; rounds(3); stop(); text = nullptr;
	begin("a key while the text comes"); made = &list; CHECK(open(list, theme, 0), "no memory"); live = true; show(); rounds(4); pad = 0; text = nullptr;
	{ const auto was = others; others = [] {}; CHECK(turn(p, 0, 1), "turn"); rounds(4); press(KEY_DOWN, 2); int n = 0; while (turning() || h->mv.over) { round_(); CHECK(++n < 60, "it does not end"); } standsNow(&p); others = was; rounds(3); rest(); CHECK(shownS == p.read.rest(1), "the key is lost: %d", shownS); }
	stop(); text = nullptr;
}
static void pressedMeanwhile() {                           // a key while the text is being opened: the list behind it must not go on, for the text lies beside the place where it stood
	begin("pressed while it opens"); Made b(80); TileTextSheet p; made_(p, some(4, 5, 3)); made = &b; others = nullptr; CHECK(open(b, theme), "no memory"); b.narrow = thin; live = true; show(); for (int i = 0; i < 4; ++i) round_();
	press(KEY_DOWN); settleDown();
	for (int g = 1; g <= 40; ++g) {
		others = [] {}; const int at = line(); chance = true; gapMost = g; pad = KEY_DOWN; CHECK(turn(p, 0, 1), "it does not turn"); CHECK(h->mv.sel == at, "the list went on to line %d", h->mv.sel); standsNow(&p);
		for (int n = 0; turning() || h->mv.over; ++n) { round_(); CHECK(n < 4000, "the turn does not end"); }
		others = look_; pad = 0; chance = false; gapMost = 0; rounds(6); rest(); counted();
		others = [] {}; CHECK(turn(b, at, -1), "it does not turn back"); made = &b; text = nullptr; while (turning() || h->mv.over) round_(); b.drawn.clear(); b.narrow = thin; others = nullptr; for (int i = 0; i < 4; ++i) round_(); told.clear();
	}
	stop();
}
static void wildText(int seed) {
	dice.seed(seed); Made a(12), b(80), c(0), d(5); b.longOne = seed & 1; TileTextSheet p, q, r; made_(p, some(9, 6, seed)); made_(q, some(2, 4, seed + 1)); made_(r, some(1, 2, seed + 2), false); Made *const lists[] = {&a, &b, &c, &d}; TileTextSheet *const texts[] = {&p, &q, &r};
	char name[60]; snprintf(name, sizeof name, "anything, %d", seed); begin(name); opened(p); chance = true; boxBusy = true;
	for (int i = 0; i < 120; ++i) {
		for (int k = roll(60); k; --k) {
			gapMost = 1 + roll(40); if (!roll(7)) { const unsigned all[] = {0, 0, KEY_UP, KEY_DOWN, KEY_DOWN, KEY_L, KEY_R, KEY_A, KEY_B, KEY_X, KEY_TOUCH, KEY_TOUCH, KEY_TOUCH | KEY_DOWN, KEY_UP | KEY_R}; pad = all[roll(14)]; penX = roll(256); penY = roll(192); }
			if (pad & KEY_TOUCH) penY = std::clamp(penY + roll(61) - 30, 0, 191);
			if (!roll(30)) for (int j = roll(20); j; --j) interrupt();
			round_(1); told.clear();
		}
		if (turning()) continue;
		const auto was = others; if (roll(2)) { TileTextSheet *const to = texts[roll(3)]; if (to == text) continue; others = [] {}; CHECK(turn(*to, 0, roll(3) - 1), "turn"); standsNow(to); }
		else { Made *const to = lists[roll(4)]; if (!text && to == made) continue; others = [] {}; CHECK(turn(*to, to->n ? roll(to->n) : 0, roll(3) - 1), "turn"); made = to; text = nullptr; }
		int n = 0; while (turning() || h->mv.over) { gapMost = 1 + roll(40); round_(1); CHECK(++n < 4000, "the turn does not end: refresh %d, written %d; %s, %d lines, on %d, places %d to %d, %d small tiles free, at %d", int(h->mv.at), int(h->mv.have), self ? "a text" : "a list", count, int(h->mv.on), int(seenLo), int(seenHi), poolFree, shownS); } others = was;
	}
	pad = 0; chance = false; boxBusy = false; gapMost = 0; rounds(300); counted(); stop(); text = nullptr;
}
int main(int n, char **v) {
	if (n > 1) { dress(26, 30, 49, 42, 4); pressedMeanwhile(); for (int s = atoi(v[1]); s <= atoi(v[2]); ++s) wildText(s); return 0; }      // these alone
	const int looks[][5] = {{26, 30, 49, 42, 4}, {22, 25, 95, 91, 3}, {23, 27, 62, 57, 4}, {24, 28, 88, 84, 3}, {25, 29, 85, 81, 3}, {26, 30, 51, 47, 4}};
	const char *const only = std::getenv("LOOK");             // one theme alone
	u32 least = 999; for (const auto &l : looks) { if (only && &l != looks + atoi(only)) continue; printf("tiles of %d under a box of %d\n", l[0], l[3]); fflush(stdout); dress(l[0], l[1], l[2], l[3], l[4]); walks(); shapes(); turnsBoth(); pressedMeanwhile(); for (int s = 1; s <= 6; ++s) wildText(s); least = std::min(least, u32(tileCount.poolLeast)); }
	printf("ok; a page of it stood for %u refreshes at the most; %u of %u small tiles free at the least, in %d turns some letters came later\n", waitsMost, least, u32(tileCount.pool), lessSeen);
}
