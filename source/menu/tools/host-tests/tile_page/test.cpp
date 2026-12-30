// The page of wide tiles, alone: no menu, no console. What each refresh shows, read back from the small tiles, the map and the frame's picture, is compared dot
// by dot with a picture drawn here in the plainest way. The vertical blank comes at random moments in the middle of the main loop's work.
#define WIDE_TILES
#define TILE_COUNTS
#include "../../../universal/source/tilepage/tilePage.cpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <memory>
#include <random>
#include <vector>
using namespace TilePage;
#define CHECK(c, ...) do { if (!(c)) { printf("FAILED %s line %d, refresh %u: ", test, __LINE__, refresh); printf(__VA_ARGS__); printf("\n"); exit(1); } } while (0)
static const char *test = ""; static u32 refresh = 0;
static std::mt19937 dice(7);
static int roll(int n) { return int(dice() % u32(n)); }
// ---- the console
alignas(4) static u32 vTiles[768 * 8]; static vu16 vMap[2048]; alignas(4) static u32 vRoom[3][2560]; static int vRight, vDown, inkMix; static bool noRoom = false; static u32 clockNow = 0;
static const TileLook &theme_();
static int masked = 0; static bool chance = false; static int gapMost = 0, since = 0;
static void interrupt();
static void (*watch)() = nullptr;                             // another test looks each time something may be drawn
static void maybe() { if (watch) watch(); clockNow += 900; if (chance && !masked && ++since > gapMost) { since = 0; interrupt(); } }
int enterCriticalSection() { return masked++; }
void leaveCriticalSection(int was) { masked = was; }
static int letterWide(char16_t c, bool thin) { return c == u' ' ? 3 : c == u'.' ? 2 : (thin ? 4 : 6) + c % 3; }
static int letterDot(char16_t c, bool thin, int x, int y) { if (c == u' ' || x == letterWide(c, thin) - 1) return 0; const int v = (c * 7 + x * 5 + y * 3) % (thin ? 2 : 4); return thin ? v * 3 : v; }
static std::string plain(const std::u16string &s) { return std::string(s.begin(), s.end()); }
static TileBox shownBox, heldBox; static int boxes = 0; static bool boxBusy = false, boxHeld = false;
u32 *TileHost::tiles() { return vTiles; }
vu16 *TileHost::map() { return vMap; }
u16 TileHost::colours() { return 14 << 12; }
u32 *TileHost::room(int n) { return n == 2 && noRoom ? nullptr : vRoom[n]; }
void TileHost::scroll(int r, int d) { vRight = r; vDown = d; }
int TileHost::wide(std::u16string_view t, bool thin) { maybe(); int w = 0; for (char16_t c : t) w += letterWide(c, thin); return w; }
void TileHost::letters(u8 *rows, int x, int centre, std::u16string_view t, bool thin, int group) {
	maybe();
	for (char16_t c : t) { for (int y = 0; y < 11; ++y) for (int i = 0; i < letterWide(c, thin); ++i) if (const int v = letterDot(c, thin, i, y)) { const int r = centre - 5 + y; if (r >= 0 && r < 24 && x + i < 256) rows[r * 256 + x + i] = 4 * group + v; } x += letterWide(c, thin); maybe(); }
}
bool TileHost::box(const TileBox &b, bool waits) { maybe(); if (boxHeld || (boxBusy && roll(3))) return false; if (waits) { heldBox = b; asm volatile("" ::: "memory"); boxHeld = true; } else shownBox = b; ++boxes; return true; }
int TileHost::rowTop(int at) { return theme_().top + 28 - 2 * at; }
void TileHost::boxGo() { if (boxHeld) { shownBox = heldBox; boxHeld = false; } }
static struct { bool room = false, made = false, named = false, landed = false; int dir = 0, at = 0, gone = 0, moves = 0; TileBox from, to; TileOver over; } boxWay; static bool noBox = false;
bool TileHost::boxRoom(bool take) { if (!take) { CHECK(boxWay.room, "given back twice"); boxWay = {}; return true; } CHECK(!boxWay.room, "taken twice"); if (noBox) return false; boxWay.room = true; return true; }
void TileHost::boxTurn(const TileBox &from, const TileBox &to, int dir, bool named) { maybe(); CHECK(boxWay.room && !boxWay.made && dir, "the words of both boxes"); CHECK(from.one == shownBox.one && from.two == shownBox.two && from.does == shownBox.does, "it goes out of a box that is not there"); boxWay.from = from; boxWay.to = to; boxWay.dir = dir; boxWay.named = named; maybe(); boxWay.made = true; }
void TileHost::boxMove(int at, int gone, bool landed, const TileOver &over) { boxWay.over = over; CHECK(boxWay.made, "it moves and is not written"); CHECK(at == boxWay.at + 1 || (at == boxWay.at && gone == boxWay.gone), "refresh %d after %d", at, boxWay.at);      /* again: it waits for a line */ boxWay.at = at; boxWay.gone = gone; boxWay.landed = landed; ++boxWay.moves; if (gone == 304) shownBox = boxWay.to; }
int TileHost::feet(bool) { return theme_().centre + 5; }
void TileHost::title(const TileBox &b, bool, u8 *rows, int &x, int &feet) {      // wider letters than the tile's
	int w = 0; for (char16_t c : b.one) w += letterWide(c, false) + 1;
	x = std::max(4, 148 - w / 2); feet = b.upper ? 15 : 24; maybe();
	if (rows) { int at = x; for (char16_t c : b.one) { for (int y = 0; y < 13; ++y) for (int i = 0; i < letterWide(c, false); ++i) if (const int v = letterDot(c, false, i, y); v && at + i < 256) rows[(39 - 12 + y) * 256 + at + i] = 4 + v; at += letterWide(c, false) + 1; maybe(); } }
}
void TileHost::wordInk(int mix) { inkMix = mix; }
static constexpr int TwoRoom = 190; static std::set<int> leaves; static int passing = 0; static std::vector<int> passed;      // where the second line stands; everywhere it stood
int TileHost::more() { leaves.clear(); passing = 0; return std::max(0, wide(boxHeld ? heldBox.two : shownBox.two, true) - TwoRoom); }
bool TileHost::moreWork(int x, int way) { maybe(); for (int k : {x >> 8, (x + TwoRoom - 1) >> 8, way > 0 ? ((x + TwoRoom - 1) >> 8) + 1 : (x >> 8) - 1}) if (!leaves.count(k)) { leaves.insert(k); maybe(); return true; } return false; }
bool TileHost::moreReady(int x) { return leaves.count(x >> 8) && leaves.count((x + TwoRoom - 1) >> 8); }
void TileHost::moreShow(int x) { CHECK(moreReady(x) && x > 0, "the second line goes past at %d, and is not written there", x); passing = x; passed.push_back(x); }
u32 TileHost::ticks() { return clockNow; }
// ---- a theme: a tile with a crooked edge and a pattern, its middle repeated every 16 dots as in every theme's, a frame with a hole
static std::vector<u32> tileArt, frameArt; static TileLook theme; static const TileLook &theme_() { return theme; }
static int Left() { return theme.col * 8; }                // the tile's first dot, how wide it is, and where it begins in the frame's picture
static int Wide() { return theme.cols * 8; }
static int In() { return Left() - theme.frameX; }
static int tileDot(int x, int y) { const int w = theme.cols * 8; if (x < 0 || x >= w || y < 0 || y >= theme.high) return 0; if (x >= w - 24) x -= w - 64; else if (x >= 24) x = 24 + (x - 24) % 16; const int e = (x / 9) % 3; if (y < e || y >= theme.high - e || x < 2 || x >= 62) return 0; return 1 + (x / 16 + y) % 9; }
static int frameDot(int x, int y) { const int fx = x - In(), fy = y - theme.frameUp, w = theme.cols * 8; if (x < 2 || x >= 254 || y < 1 || y >= theme.frameUp + theme.high + 5) return 0; if (fx >= 3 && fx < w - 3 && fy >= 3 && fy < theme.high - 3) return 0; return 1 + (x + y) % 11; }
static void dress(int high, int step, int mid, int top, int shown, int col = 3) {      // its words are at the same place whatever column it begins in
	theme = {}; theme.high = high; theme.step = step; theme.mid = mid; theme.top = top; theme.shown = shown; theme.col = col; theme.cols = 32 - 2 * col; theme.pad = 37 - 8 * col; theme.centre = high / 2 - 1; theme.frameX = 16; theme.frameUp = 8;
	const u8 ink[4][4] = {{0, 11, 12, 13}, {0, 11, 12, 13}, {0, 0, 14, 14}, {0, 0, 15, 15}}; memcpy(theme.ink, ink, 16);
	tileArt.assign(high * theme.cols, 0); frameArt.assign(40 * 32, 0);
	for (int y = 0; y < high; ++y) for (int x = 0; x < Wide(); ++x) tileArt[y * theme.cols + x / 8] |= u32(tileDot(x, y)) << (x % 8 * 4);
	for (int y = 0; y < 40; ++y) for (int x = 0; x < 256; ++x) frameArt[y * 32 + x / 8] |= u32(frameDot(x, y)) << (x % 8 * 4);
	theme.tile = tileArt.data(); theme.frame = frameArt.data();
}
// ---- a table
struct Made : TileTable {
	int n; std::u16string note; bool longOne = false, narrow = false; std::map<int, int> changed; int asked = 0; std::map<std::pair<int, int>, std::vector<u8>> drawn;
	explicit Made(int c) : n(c) { title = u"Swap Item"; back = u"Back"; }
	int lines() override { return n; }
	void line(int i, TileLine &t) override {
		++asked; static const char16_t *const a[] = {u"Lamp", u"Red Kite", u"Paper Boat", u"Glass", u"Tin Drum To Silver"};
		t.word = std::u16string(a[i % 5]) + u" " + number(i); if (longOne && i % 6 == 2) t.word += u" with a name that is far too long for any tile";
		const int c = i + (changed.count(i) ? changed[i] : 0);
		if (i % 4 == 0) { t.value = c % 2 ? u"On" : u"Off"; t.on = c % 2; t.does = t.on ? u"Turn off" : u"Turn on"; }
		if (i % 4 == 1) { t.value = u"133 MHz"; t.turns = true; t.does = u"Change"; }
		if (i % 4 == 2) { t.pale = true; t.value = u"DS"; t.say = u"Can't be changed"; }
		if (!note.empty()) t.say = i % 2 ? note : u"short";
		if (i % 8 == 3) { t.word = u"A"; t.value = u"B"; t.arrow = true; t.on = i % 16 == 3; }
	}
};
static Made *made, *gone = nullptr; static bool wasThin;          // gone: the page before, until another page has come
static Made &standing() { return gone && table == gone ? *gone : *made; }
static std::vector<u8> lineRowsPlain(int line, Made &m, bool one, bool two) {      // 24 rows of 256: group and strength; its word, its value
	TileLine t; m.line(line, t); const bool wasThin = m.narrow;
	const auto wideOf = [](std::u16string_view s, bool th) { int w = 0; for (char16_t c : s) w += letterWide(c, th); return w; };
	std::vector<u8> rows(24 * 256); int vw = t.value.empty() ? 0 : wideOf(t.value, true); const int room = Wide() - 2 * theme.pad - (vw ? vw + 10 + (t.turns ? 4 : 0) : 0);
	std::u16string w = t.word;
	if (wideOf(w, wasThin) > room) { do w.pop_back(); while (wideOf(w, wasThin) + wideOf(u"...", wasThin) + 2 > room); while (w.back() == u' ') w.pop_back(); w += u"..."; }
	const auto draw = [&](std::u16string_view s, int x, bool th, int g) { for (char16_t c : s) { for (int y = 0; y < 11; ++y) for (int i = 0; i < letterWide(c, th); ++i) if (const int v = letterDot(c, th, i, y)) rows[(theme.centre - 5 + y) * 256 + x + i] = 4 * g + v; x += letterWide(c, th); } };
	if (one) draw(w, Left() + theme.pad, wasThin, t.pale ? 3 : 0);
	if (vw && two) draw(t.value, Left() + Wide() - theme.pad - vw, true, t.pale ? 3 : t.on ? 2 : 1);
	if (t.arrow && two) { static const char *const shape[8] = {"............##....", ".............##...", "..............##..", "##################", "##################", "..............##..", ".............##...", "............##...."};
		for (int y = 0; y < 8; ++y) for (int x = 0; x < 18; ++x) if (shape[y][x] == '#') rows[(theme.centre - 4 + y) * 256 + Left() + Wide() / 2 - 9 + x] = t.on ? 4 * 2 + 3 : 4 + 2; }
	return rows;
}
static std::vector<u8> bareDots(int line, Made &m) {         // the same tile without its word
	const std::vector<u8> rows = lineRowsPlain(line, m, false, true); std::vector<u8> o(Wide() * theme.high);
	for (int y = 0; y < theme.high; ++y) for (int x = 0; x < Wide(); ++x) { int v = tileDot(x, y); if (y < 24) if (const int l = rows[y * 256 + Left() + x]) if (const int k = theme.ink[l >> 2][l & 3]) v = k; o[y * Wide() + x] = v; }
	return o;
}
static const std::vector<u8> &lineDots(int line, Made &m = standing()) {              // Wide() x high, the tile's own colours
	auto &o = m.drawn[{line, m.changed.count(line) ? m.changed[line] : 0}]; if (!o.empty()) return o;
	const std::vector<u8> rows = lineRowsPlain(line, m, true, true);
	o.resize(Wide() * theme.high);
	for (int y = 0; y < theme.high; ++y) for (int x = 0; x < Wide(); ++x) { int v = tileDot(x, y); if (y < 24) if (const int l = rows[y * 256 + Left() + x]) if (const int k = theme.ink[l >> 2][l & 3]) v = k; o[y * Wide() + x] = v; }
	return o;
}
// ---- the screen
static std::vector<u8> layerNow() {
	std::vector<u8> o(192 * 256); u8 wide[33 * 8]; const int fine = vRight & 7;
	for (int y = 0; y < 192; ++y) {                              // a small tile at a time: this runs several times a refresh
		const int l = (y + vDown) & 255;
		for (int k = 0; k < 33; ++k) { const int c = ((vRight >> 3) + k) & 63; const u32 e = vMap[(l >> 3) * 32 + (c & 31) + (c & 32) * 32]; u32 v = vTiles[(e & 1023) * 8 + ((e & 2048 ? ~l : l) & 7)]; for (int x = 0; x < 8; ++x, v >>= 4) wide[k * 8 + (e & 1024 ? 7 - x : x)] = v & 15; }
		memcpy(&o[y * 256], wide + fine, 256);
	}
	return o;
}
static std::vector<u8> layerSeen; static TileScene last; static u32 stoodSince = 0, stoodMost = 0;
static unsigned pad = 0; static int penX = 0, penY = 0; static bool live = false; static std::vector<TileEvent> told;
static int jumpOf = 0;                                       // dots the picture moved
static void refreshCheck() {
	const std::vector<u8> got = layerNow();
	std::vector<u8> want(192 * 256); const int dip = last.frameY + theme.frameUp - theme.mid - last.pointer;
	for (int k = strip.first(); k < strip.end(); ++k) { if (dip && strip.lineOf(k) == sel) continue; const int top = theme.mid + k * theme.step - shownS; if (top + theme.high <= theme.top || top >= Bar) continue;
		const auto &d = lineDots(strip.lineOf(k)); for (int y = 0; y < theme.high; ++y) if (top + y >= theme.top && top + y < Bar) memcpy(&want[(top + y) * 256 + Left()], &d[y * Wide()], Wide()); }
	if (got != want) for (int i = 0; i < 192 * 256; ++i) if (got[i] != want[i]) {
		bool pending = false; for (int k = seenLo; k <= seenHi; ++k) { const Slot *s = slotOf(strip.lineOf(k)); pending |= s && s->stale; }
		if (pending) break;                                       // its words have changed and are not written yet: the old ones stand
		CHECK(false, "the layer at %d, %d shows %d, not %d (places %d to %d, line %d chosen; strip %d %d %d, at %d dots, map %d to %d, changed %d, nudge %d)", i % 256, i / 256, got[i], want[i], int(seenLo), int(seenHi), int(sel), strip.seam, strip.low, strip.high, shownS, mapLo, mapHi, last.changed, nudgeAt); }
	layerSeen = got;
	// the frame's tile is the line it is nearest to, whole, with the ring over it
	const int lay = std::min(way.x, layEnd()), near = std::clamp(over(lay + (way.x - lay + slip) + Whole / 2, Whole), strip.first(), strip.end() - 1), line = strip.lineOf(near);
	const Slot *s = slotOf(line); CHECK(s, "the frame's line %d is not written", line);
	if (!s->stale) { const auto &d = lineDots(line); TileLine t; standing().line(line, t);
		for (int y = 0; y < 40; ++y) for (int x = 0; x < 256; ++x) {
			const u32 *b = vRoom[last.frameRoom]; const int c = x / 8; const u32 *p = y < 32 ? b + (c >> 3) * 512 + ((y >> 3) * 8 + (c & 7)) * 16 + (y & 7) * 2 : b + 2048 + (c >> 2) * 64 + (c & 3) * 16 + (y & 7) * 2;
			const int v = p[(x & 7) >> 2] >> ((x & 3) * 8) & 255, tx = x - In(), ty = y - 8; int w = frameDot(x, y); w = w ? 32 + w : tx >= 0 && tx < Wide() && ty >= 0 && ty < theme.high && d[ty * Wide() + tx] ? 16 + d[ty * Wide() + tx] : 0;
			if (t.turns) { int vw = 0; for (char16_t q : t.value) vw += letterWide(q, true); const int r = In() + Wide() - theme.pad, l = r - vw, ay = y - (8 + theme.centre - 3); for (int i = 0; i < 4; ++i) if (ay >= i && ay < 7 - i && (x == l - 4 - i || x == r - 1 + 4 + i)) w = 16 + theme.ink[1][3]; }
			CHECK(v == w, "the frame's picture at %d, %d is %d, not %d (line %d)", x, y, v, w, line); } }
	const int low = std::min(standing().n, int(theme.shown)) - 1;
	CHECK(last.pointer >= 0 && last.pointer <= low * theme.step + 1, "the frame stands at %d", last.frameY); CHECK(last.frameX == 0 && last.wordY >= 192, "something of the page before is still there");
	CHECK(!dip || (dip == 2 && resting()), "the pointer %d, the frame at %d", last.pointer, last.frameY);
	CHECK(seenHi - seenLo + 1 <= Slots - 2, "%d lines at once", seenHi - seenLo + 1);
}
// ---- one page goes, the other comes: every refresh against the rule, in plain numbers
static int away(int span, int f, int n) { const double q = double(n - std::clamp(f, 0, n)) / n; const int d = int(std::floor(std::abs(span) * q * q * q + 0.5)); return span < 0 ? span + d : span - d; }
static struct { int s = 0, sel = 0; Strip strip; std::vector<u8> layer; int turns = 0, waits = 0, longest = 0; } old_;
static bool sharedRow(int tileTop, int line) { return (tileTop - theme.step + theme.high - 1) >> 3 == line >> 3 || (tileTop + theme.step) >> 3 == line >> 3; }      // on the layer
static void turnCheck() {
	const int t = h->mv.at, dir = h->mv.dir; const bool deeper = dir > 0, stays = gone->n && made->n;
	const std::vector<u8> got = layerSeen = layerNow();
	if (t < 1) { CHECK(got == old_.layer, "the page that goes does not stand until it begins"); return; }
	CHECK(dir, "at once, and yet a movement");
	const int b = away(304, deeper ? t - 1 : t, 10), hubLine = deeper ? old_.sel : int(sel), guestLine = deeper ? int(sel) : old_.sel;
	Made &hub = deeper ? *gone : *made, &guest = deeper ? *made : *gone; const std::vector<u8> alone = stays ? bareDots(hubLine, hub) : std::vector<u8>();
	std::vector<u8> want(192 * 256), bare(192 * 256);
	const auto page = [&](Made &m, const Strip &st, int lines, int s, int x0) {
		for (int k = st.first(); k < lines - st.high; ++k) { const int top = theme.mid + k * theme.step - s, line = st.lineOf(k); if (top + theme.high <= theme.top || top >= Bar) continue;
			const auto &d = stays && &m == &hub && line == hubLine ? alone : lineDots(line, m); for (int y = 0; y < theme.high; ++y) if (top + y >= theme.top && top + y < Bar) for (int x = 0; x < Wide(); ++x) if (const int at = x0 + Left() + x; at >= 0 && at < 256) { const int i = (top + y) * 256 + at; want[i] = d[y * Wide() + x]; bare[i] = sharedRow(top + vDown, top + y + vDown) ? tileDot(x, y) : 99; } }
	};
	page(*gone, old_.strip, gone->n, old_.s, -dir * b);
	if (!deeper || t >= 2) page(*made, strip, made->n, shownS, dir * (304 - b));
	int wrong = 0, wx[2] = {256, -1}, wy[2] = {192, -1}; for (int i = 0; i < 192 * 256; ++i) if (got[i] != want[i] && got[i] != bare[i]) { ++wrong; wx[0] = std::min(wx[0], i % 256); wx[1] = std::max(wx[1], i % 256); wy[0] = std::min(wy[0], i / 256); wy[1] = std::max(wy[1], i / 256); }
	CHECK(!wrong, "refresh %d of turn %d (%d), from line %d of %d to %d of %d: the layer is wrong in %d dots, %d..%d, %d..%d, the first is %d, not %d; places %d to %d, map %d to %d, right %d, down %d", t, old_.turns, dir, old_.sel, gone->n, int(sel), made->n, wrong, wx[0], wx[1], wy[0], wy[1], got[wy[0] * 256 + wx[0]], want[wy[0] * 256 + wx[0]], int(seenLo), int(seenHi), mapLo, mapHi, vRight, vDown);
	// both title boxes and both bars go the same way, by as many dots
	CHECK(boxWay.at == t && boxWay.gone == b && boxWay.dir == dir, "refresh %d of the turn (%d): the box's words are %d on their way in %d, not %d", t, dir, boxWay.gone, boxWay.at, b); CHECK(boxWay.to.one == made->title, "to '%s'", plain(boxWay.to.one).c_str());
	if (!stays) { CHECK(last.wordY >= 192, "a word is on its way"); if (made->n) CHECK(last.frameX == dir * (304 - b) && last.frameY == theme.mid + h->mv.to - theme.frameUp, "the frame comes at %d, %d", last.frameX, last.frameY); else CHECK(last.frameX == -dir * b, "the frame goes at %d", last.frameX); return; }
	const int from = (old_.sel - old_.s / theme.step) * theme.step, to = (sel - shownS / theme.step) * theme.step, down = from + away(to - from, t, deeper ? 6 : 9);
	CHECK(last.frameY == theme.mid + down - theme.frameUp && last.frameX == 0 && last.pointer == down, "refresh %d: the frame stands at %d, not at %d", t, last.frameY, theme.mid + down - theme.frameUp);
	// in the frame: the two tiles as they pass under it, and never one more edge
	const auto &over = lineDots(guestLine, guest); const int hx = deeper ? -b : b - 304, hy = (deeper ? from : to) - down, gx = hx + 304, gy = (deeper ? to : from) - down;
	// on the way back the word comes down on its tile while that still goes: the value comes out from behind it
	int plain = 0, word_[4] = {256, 0, 32, 0}; if (last.wordY < 192) {
		std::vector<u8> rows = lineRowsPlain(hubLine, hub, true, false); int first = 23 - theme.centre - 5; TileLine l; hub.line(hubLine, l);
		if (deeper && l.word == made->title) { rows.assign(64 * 256, 0); int a, c; TileBox bx; bx.one = made->title; TileHost::title(bx, false, rows.data(), a, c); first = -16; }
		for (int i = 0; i < int(rows.size()); ++i) if (const int y = first + i / 256; rows[i] && y >= 0 && y < 32) { word_[0] = std::min(word_[0], i % 256); word_[1] = std::max(word_[1], i % 256 + 1); word_[2] = std::min(word_[2], y); word_[3] = std::max(word_[3], y + 1); }
		const TileOver &o = boxWay.over; CHECK(word_[1] <= word_[0] || (o.left == last.wordX + word_[0] - 3 && o.right == last.wordX + word_[1] + 3 && o.top == last.wordY + word_[2] - 1 && o.bottom == last.wordY + word_[3] + 1), "refresh %d of the turn (%d): the word covers %d..%d, %d..%d, not %d..%d, %d..%d", t, dir, o.left, o.right, o.top, o.bottom, last.wordX + word_[0] - 3, last.wordX + word_[1] + 3, last.wordY + word_[2] - 1, last.wordY + word_[3] + 1);
		if (!deeper && word_[1] > word_[0] && last.wordY + word_[3] + 1 > theme.mid + to && last.wordY + word_[2] - 1 < theme.mid + to + theme.high) plain = last.wordX + word_[1] + 3 - Left() + 304 - b;
	} else CHECK(boxWay.over.right <= boxWay.over.left, "no word covers anything");
	for (int y = 0; y < 40; ++y) for (int x = 0; x < 256; ++x) {
		const u32 *r = vRoom[last.frameRoom]; const int c = x / 8; const u32 *p = y < 32 ? r + (c >> 3) * 512 + ((y >> 3) * 8 + (c & 7)) * 16 + (y & 7) * 2 : r + 2048 + (c >> 2) * 64 + (c & 3) * 16 + (y & 7) * 2;
		const int v = p[(x & 7) >> 2] >> ((x & 3) * 8) & 255, tx = x - In(), ty = y - 8; int w = 0;
		const auto tile = [&](const std::vector<u8> &d, int by, int low, int plain = 0) { const int ax = tx - by, ay = ty - low; if (ax >= 0 && ax < Wide() && ay >= 0 && ay < theme.high) if (const int v = ax < plain ? tileDot(ax, ay) : d[ay * Wide() + ax]) w = 16 + v; };
		if (tx >= 0 && tx < Wide() && ty >= 0 && ty < theme.high) { tile(deeper && ((t < 2 && from == to) || t >= 8) ? lineDots(hubLine, hub) : alone, hx, hy, plain); tile(over, gx, gy); }
		if (const int f = frameDot(x, y)) w = 32 + f;
		CHECK(v == w, "refresh %d of the turn (%d): the frame's picture at %d, %d is %d, not %d", t, dir, x, y, v, w);
	}
	// the word is somewhere at every moment: on its way, or in the title box, or behind its edge
	TileLine h; hub.line(hubLine, h); const bool named = h.word == (deeper ? *made : *gone).title, flies = !deeper || (t >= (from == to ? 2 : 1) && t < 8);      // with the frame, when that leaves its line
	CHECK(flies == (last.wordY < 192) && boxWay.landed == (deeper && t >= 8), "refresh %d of the turn (%d): the word is%s on its way", t, dir, flies ? " not" : ""); CHECK(boxWay.named == named, "named");
	if (flies) {
		const auto word = lineRowsPlain(hubLine, hub, true, false); int dots = 0, high = 99; for (int y = 0; y < 32; ++y) for (int x = 0; x < 256; ++x) { const int c = x / 8, v = vRoom[2][(c >> 3) * 512 + ((y >> 3) * 8 + (c & 7)) * 16 + (y & 7) * 2 + ((x & 7) >> 2)] >> ((x & 3) * 8) & 255; if (v) { CHECK(v > 64 && v < 68, "colour %d", v); ++dots; high = std::min(high, last.wordY + y); } }
		int all = 0; if (named && deeper) { std::vector<u8> rows(64 * 256); int a, c; TileBox bx; bx.one = made->title; TileHost::title(bx, false, rows.data(), a, c); for (u8 v : rows) all += v != 0; } else for (u8 v : word) all += v != 0;
		const int n = std::max(0, 4 - t), f = theme.mid + (deeper ? from : to) + theme.centre + 5, box = named ? ((deeper ? *made : *gone).second ? 15 : 24) : theme.top - 5, feet = deeper ? f + away(box - f, from == to ? t - 1 : t, 7) : std::min(f + (box - f) * n * n / 16, theme.mid + down + theme.centre + 5);
		CHECK(last.wordY + 23 == feet, "refresh %d of the turn (%d): the word stands on line %d, not %d", t, dir, last.wordY + 23, feet);
		if (named) CHECK(dots == all, "%d dots of %d", dots, all); else { CHECK(high >= theme.top, "the word shines through the title box"); if (feet - 10 >= theme.top) CHECK(dots == all, "%d dots of %d", dots, all); }
	}
}
// ---- out of the row and back: the page as it stands, only so many dots further to the right
static int rowWas = 0, rowSteps = 0;
static void edgeCheck() {
	const int t = last.at, b = away(304, t, 14), row = h->edge.dir < 0 ? 304 - b : b;
	CHECK(last.row == row && last.changed, "refresh %d of the way: the row stands %d dots to the left, not %d", t, last.row, row);
	CHECK(h->edge.dir <= 0 || rowSteps || t == 1, "the way in begins with refresh %d: the row stood long enough before", t);
	const std::vector<u8> got = layerSeen = layerNow(); std::vector<u8> want(192 * 256); const int x0 = Left() + 304 - row, from = row < 304 ? TileHost::rowTop(t) : theme.top;
	for (int k = strip.first(); k < strip.end(); ++k) { const int top = theme.mid + k * theme.step - shownS; if (top + theme.high <= from || top >= Bar || (row < 304 && strip.lineOf(k) == sel)) continue;      // the pressed key is that one
		const auto &d = lineDots(strip.lineOf(k)); for (int y = 0; y < theme.high; ++y) if (top + y >= from && top + y < Bar && x0 < 256) memcpy(&want[(top + y) * 256 + x0], &d[y * Wide()], std::min(Wide(), 256 - x0)); }
	for (int i = 0; i < 192 * 256; ++i) CHECK(got[i] == want[i], "refresh %d of the way: the layer at %d, %d shows %d, not %d", t, i % 256, i / 256, got[i], want[i]);
	CHECK(last.wordY >= 192 && last.frameX == 0, "the frame is not at its place"); rowSteps += t > 0; rowWas = row;
}
static std::vector<u32> roomSeen, wordSeen; static void (*others)() = nullptr;      // tile_text_page/test.cpp: another kind of page looks at its refreshes itself
static void interrupt() {
	if (!live) return;
	const int was = masked; masked = 1; ++refresh;
	const u32 waits = tileCount.waits[0] + tileCount.waits[1] + tileCount.waits[2];
	keys(pad, penX, penY);
	const int before = shownS; const bool cut = strip.cut(); TileScene o;
	if (scene(o)) {
		last = o; if (o.changed) blank();
		const bool onWay = !h->mv.on && last.row < 304;       // the row is still to be seen, the page beside it or not at all yet
		if (!others && (onWay || (!h->mv.on && last.at))) edgeCheck();
		if (others) { others(); layerSeen = layerNow(); } else if (onWay) {} else if (h->mv.on) { turnCheck(); ++old_.waits; } else if (standing().n) refreshCheck(); else { CHECK(o.frameY >= 192 && o.wordY >= 192, "a message has a frame"); layerSeen = layerNow(); }
		roomSeen.assign(vRoom[o.frameRoom], vRoom[o.frameRoom] + 2560); wordSeen.assign(vRoom[2], vRoom[2] + (o.wordY < 192 ? 2048 : 0));
		if (!cut || strip.cut()) jumpOf = shownS - before;
	}
	if (gone && table == gone && !h->mv.on) { old_.s = shownS; old_.sel = sel; old_.strip = strip; old_.layer = layerSeen; }     // it went on moving until the very last moment
	stoodSince = tileCount.waits[0] + tileCount.waits[1] + tileCount.waits[2] != waits ? stoodSince + 1 : 0; stoodMost = std::max(stoodMost, stoodSince);
	clockNow += 9000; masked = was;
}
static u32 tilesTaken() { u32 n = 0; for (u32 w : h->taken) n += __builtin_popcount(w); return n; }
static void round_(int passes = 1) {                              // one refresh, and the main loop's pass after it
	if (gapMost == 0) interrupt();
	for (int i = 0; i < passes; ++i) {
		TileEvent e; while ((e = pass()).did != TileDid::Nothing) told.push_back(e);
		if (live && layerNow() != layerSeen) CHECK(false, "the main loop has written into a picture that stands");
		if (live && (!std::equal(roomSeen.begin(), roomSeen.end(), vRoom[last.frameRoom]) || !std::equal(wordSeen.begin(), wordSeen.end(), vRoom[2]))) CHECK(false, "the main loop has written into the frame's picture or the word's");
	}
	if (gapMost && !chance) interrupt(); else if (chance) maybe();
	if (h && !others) { u32 own = 0; const auto held = [&](const Slot &s) { if (s.own) for (auto &r : s.map) for (u16 m : r) own += (m & 1023) >= poolFirst; }; for (const Slot &s : h->slots) held(s); if (h->mv.l) held(h->mv.l->bare); if (h->cutsTwo) own += 2 * theme.cols; if (h->joined) own += std::min(Joins, (Bar - theme.top) / theme.step + 2) * theme.cols; CHECK(own == tilesTaken() && int(own) + poolFree == Tiles - poolFirst, "small tiles lost: %u held, %u taken, %d free", own, tilesTaken(), poolFree); }
}
static bool fromRow = false;
static void start(const char *name, Made &m, int first = 0) {
	test = name; made = &m; gone = nullptr; m.drawn.clear(); boxHeld = false; vRight = 0; told.clear(); refresh = 0; boxes = 0; stoodMost = stoodSince = 0; pad = 0; since = 0; tileCount = {};
	for (u32 &t : vTiles) t = dice(); for (vu16 &v : vMap) v = 0;
	chance = false; gapMost = 0; live = false;
	CHECK(open(m, theme, first), "no memory"); CHECK(Tiles - poolFirst >= 400, "only %d small tiles are left for words", Tiles - poolFirst); m.narrow = wasThin = thin; live = true; show(fromRow);
	for (int i = 0; i < 4; ++i) round_();
}
static void stop() { live = false; close(); CHECK(!isOpen(), "still open"); }
static void press(unsigned k, int rounds = 2) { pad = k; for (int i = 0; i < rounds; ++i) round_(); pad = 0; }
static void settleDown() { int n = 0; while (!stands() && n++ < 400) round_(); CHECK(stands(), "it never comes to rest: line %d, at %d of %d, speed %d, slip %d, held %d, stood %u, places %d to %d, way %d", int(sel), way.x, strip.placeOf(sel) * Whole, way.v, slip, int(held), stoodSince, int(seenLo), int(seenHi), int(dirn)); for (int i = 0; i < 4; ++i) round_(); }
static int countOf(TileDid d) { int n = 0; for (auto &e : told) n += e.did == d; return n; }

static void walk(int n) {                                          // one page of n lines, from end to end by single steps
	Made m(n); char name[40]; snprintf(name, sizeof name, "%d lines, step by step", n); start(name, m);
	CHECK(plain(shownBox.count) == (n > 4 ? "1 / " + std::to_string(n) : ""), "the place says '%s'", plain(shownBox.count).c_str());
	const int far = std::min(n, 40);
	for (int i = 1; i < far; ++i) { press(KEY_DOWN); settleDown(); CHECK(line() == i, "line %d instead of %d", line(), i); }
	const int rest = std::max(0, n - theme.shown);
	if (far == n) { CHECK(last.pointer == (n - 1 - rest) * theme.step, "the frame stands %d below the first place", last.pointer);
		told.clear(); press(KEY_DOWN); settleDown(); CHECK(line() == n - 1 && countOf(TileDid::Bump) == 1 && countOf(TileDid::Step) == 0, "the end is not the end"); }
	for (int i = far - 2; i >= 0; --i) { press(KEY_UP); settleDown(); CHECK(line() == i, "back: line %d instead of %d", line(), i); }
	CHECK(last.pointer == 0, "the frame has not come back"); told.clear(); press(KEY_UP); settleDown(); CHECK(countOf(TileDid::Bump) == 1, "no bump at the beginning");
	CHECK(stoodMost == 0, "it stood for %u refreshes", stoodMost); stop();
}
static void hold(int n) {
	Made m(n); char name[40]; snprintf(name, sizeof name, "%d lines, held", n); start(name, m);
	std::vector<int> v; pad = KEY_DOWN; const u32 from = refresh; int most = 0;
	while (line() < std::min(n - 1, 500)) { round_(); v.push_back(jumpOf); most = std::max(most, std::abs(jumpOf)); CHECK(refresh - from < 4000, "it does not arrive"); }
	const u32 took = refresh - from; int uneven = 0; for (size_t i = 110; i + 20 < v.size(); ++i) uneven += std::abs(v[i] - theme.step / 3) > 1;
	CHECK(stoodMost == 0, "it stood for %u refreshes", stoodMost); CHECK(uneven == 0, "%d refreshes out of step", uneven); CHECK(most <= theme.step / 3 + 2, "%d dots in one refresh", most);
	told.clear(); for (int i = 0; i < 60; ++i) round_(); if (n <= 501) CHECK(countOf(TileDid::Bump) == 1, "%d bumps while the key is still held", countOf(TileDid::Bump));
	pad = 0; settleDown();
	pad = KEY_UP; for (int i = 0; i < 100; ++i) round_(); pad = KEY_DOWN; for (int i = 0; i < 120; ++i) round_(); pad = KEY_UP; for (int i = 0; i < 90; ++i) round_(); pad = 0; settleDown();
	CHECK(stoodMost == 0, "turning round it stood for %u refreshes", stoodMost);
	printf("  %4d lines held: %u refreshes to line %d; ahead at least %u; small tiles free at least %u of %u\n", n, took, std::min(n, 501), u32(tileCount.aheadLeast[TileTwenty]), u32(tileCount.poolLeast), u32(tileCount.pool)); stop();
}
static void leaps(int n) {
	Made m(n); char name[40]; snprintf(name, sizeof name, "%d lines, L and R", n); start(name, m);
	const int by = std::max<int>(theme.shown, n / 10); int at = 0, dotsMost = 0;
	while (at < n - 1) { const u32 r0 = refresh; int way_ = 0; pad = KEY_R; round_(); way_ += std::abs(jumpOf); pad = 0; while (!stands() || strip.cut()) { round_(); way_ += std::abs(jumpOf); } at = std::min(n - 1, at + by); CHECK(line() == at, "R: line %d instead of %d", line(), at); CHECK(refresh - r0 < 60, "%u refreshes", refresh - r0); dotsMost = std::max(dotsMost, way_); for (int i = 0; i < 3; ++i) round_(); }
	told.clear(); press(KEY_R); settleDown(); CHECK(countOf(TileDid::Bump) == 1, "no bump at the end");
	while (at > 0) { press(KEY_L); settleDown(); at = std::max(0, at - by); CHECK(line() == at, "L: line %d instead of %d", line(), at); }
	press(KEY_R, 1); round_(); press(KEY_R, 1); for (int i = 0; i < 3; ++i) round_(); press(KEY_L, 1); settleDown(); settleDown(); CHECK(!strip.cut(), "the seam is still there");
	CHECK(dotsMost <= 14 * theme.step, "a jump went through %d dots", dotsMost); CHECK(stoodMost <= 3, "a jump stood for %u refreshes", stoodMost); stop();
}
static void pens() {
	Made m(80); start("the pen", m);
	const auto touch = [](int x, int y, int n = 3) { pad = KEY_TOUCH; penX = x; penY = y; for (int i = 0; i < n; ++i) round_(); }; const auto off = [] { pad = 0; settleDown(); };
	touch(100, theme.mid + 2 * theme.step + 9); off(); CHECK(line() == 2 && countOf(TileDid::Press) == 0, "a tap on the third tile: line %d", line());
	touch(100, theme.mid + 9); off(); CHECK(line() == 2 && countOf(TileDid::Press) == 1, "a tap on the tile in the frame does not press it");
	told.clear(); touch(200, 180); off(); CHECK(countOf(TileDid::Pen) == 1 && told[0].x == 200 && told[0].y == 180, "a tap on the bar"); told.clear(); touch(5, 100); off(); CHECK(countOf(TileDid::Pen) == 1, "a tap beside the tiles");
	const int y0 = shownS; pad = KEY_TOUCH; penX = 90; for (int y = 160; y >= 70; y -= 3) { penY = y; round_(); } for (int i = 0; i < 6; ++i) round_();
	CHECK(std::abs(shownS - y0 - 87) <= 3, "the list went %d dots with the pen's 90", shownS - y0); off(); CHECK(line() == 5, "after the drag: line %d", line());
	pad = KEY_TOUCH; for (int y = 60; y <= 165; y += 15) { penY = y; round_(); } off(); CHECK(line() < 2, "thrown back: line %d", line());
	pad = KEY_TOUCH; for (int y = 60; y <= 165; y += 5) { penY = y; round_(); } CHECK(shownS >= -Bump && shownS < 0, "at the beginning it gives %d dots", shownS); off(); CHECK(line() == 0 && shownS == 0, "it does not come back");
	go(79); settleDown(); CHECK(line() == 79 && last.pointer == 3 * theme.step, "go"); told.clear();
	go(3); round_(); go(60); settleDown(); settleDown(); CHECK(line() == 60, "a second go() in the middle of the first: line %d", line()); go(79); settleDown();
	touch(100, theme.mid + theme.step + 9); off(); CHECK(line() == 77, "a tap at the list's end: line %d", line());
	pad = KEY_TOUCH; for (int y = 70; y <= 130; y += 4) { penY = y; round_(); } for (int i = 0; i < 20; ++i) round_(); CHECK(last.pointer == 0, "the frame does not go back to its place under the pen: %d", last.pointer); off(); CHECK(line() < 76, "line %d", line());
	stop();
}
static void words() {
	Made m(80); m.longOne = true; m.name = u"Mario Kart DS"; start("words", m); CHECK(wasThin, "a name too long, and not the narrow letters");
	CHECK(plain(shownBox.two) == "Mario Kart DS" && plain(shownBox.does) == "Turn on" && !shownBox.turns, "at first: '%s', '%s'", plain(shownBox.two).c_str(), plain(shownBox.does).c_str());
	press(KEY_DOWN); settleDown(); CHECK(shownBox.turns && plain(shownBox.does) == "Change", "a line with several values"); CHECK(shownBox.widest == widest + u" / 80" && plain(shownBox.count) == "2 / 80", "the place");
	press(KEY_DOWN); settleDown(); CHECK(plain(shownBox.two).find("far too long for any tile") != std::string::npos, "the whole name is not in the box: '%s'", plain(shownBox.two).c_str()); CHECK(shownBox.does.empty(), "a line that cannot be used names A");
	press(KEY_DOWN, 1); round_(); CHECK(plain(shownBox.two) == "Mario Kart DS", "the page's own second line does not come back at once: '%s'", plain(shownBox.two).c_str()); settleDown(); CHECK(plain(shownBox.two) == "Mario Kart DS", "'%s'", plain(shownBox.two).c_str());
	const int before = boxes; pad = KEY_DOWN; for (int i = 0; i < 90; ++i) { round_(); if (held > 24) CHECK(plain(shownBox.two) == "Mario Kart DS", "while the key is held: '%s'", plain(shownBox.two).c_str()); } const int steps = line() - 3; pad = 0; CHECK(boxes - before <= steps + 1, "%d boxes for %d steps", boxes - before, steps); settleDown();
	go(8); settleDown(); told.clear(); press(KEY_A); CHECK(countOf(TileDid::Press) == 1, "A"); m.changed[8] = 1; again(8); for (int i = 0; i < 6; ++i) round_(); CHECK(plain(shownBox.does) == "Turn off", "after A the bar says '%s'", plain(shownBox.does).c_str());
	told.clear(); pad = KEY_RIGHT; for (int i = 0; i < 40; ++i) round_(); pad = 0; round_(); CHECK(countOf(TileDid::More) == 5, "%d of RIGHT", countOf(TileDid::More)); press(KEY_LEFT); CHECK(countOf(TileDid::Less) == 1, "LEFT"); press(KEY_X); CHECK(countOf(TileDid::Key) == 1 && told.back().keys == KEY_X, "X"); press(KEY_B); CHECK(countOf(TileDid::Back) == 1, "B");
	stop();
	Made q(4); q.second = false; start("no second line", q); CHECK(!shownBox.upper && shownBox.count.empty() && shownBox.two.empty(), "the box"); press(KEY_DOWN); press(KEY_DOWN); settleDown(); CHECK(shownBox.two.empty(), "a second line where none comes"); stop();
}
static void wild(int n, int seed) {                                // anything at any time, the blank in the middle of the work, a main loop that is held up
	dice.seed(seed); Made m(n); m.longOne = seed & 1; char name[60]; snprintf(name, sizeof name, "%d lines, wild %d", n, seed); start(name, m, roll(n)); chance = true; boxBusy = true;
	for (int i = 0; i < 2500; ++i) {
		gapMost = 1 + roll(40);
		if (!roll(9)) { const unsigned all[] = {0, 0, KEY_UP, KEY_DOWN, KEY_DOWN, KEY_UP, KEY_L, KEY_R, KEY_LEFT, KEY_A, KEY_TOUCH, KEY_TOUCH, KEY_UP | KEY_A, KEY_DOWN | KEY_R, KEY_TOUCH | KEY_DOWN}; pad = all[roll(15)]; penX = roll(256); penY = roll(192); }
		if (pad & KEY_TOUCH) penY = std::clamp(penY + roll(31) - 15, 0, 191);
		if (!roll(30)) { const int l = std::clamp(line() + roll(9) - 4, 0, n - 1); const int irq = enterCriticalSection(); m.changed[l] = (m.changed.count(l) ? m.changed[l] : 0) + 1; again(l); leaveCriticalSection(irq); }
		if (!roll(200)) go(roll(n));
		if (!roll(40)) for (int k = roll(12); k; --k) interrupt();
		round_(1); told.clear();
	}
	pad = 0; chance = false; gapMost = 0; for (int i = 0; i < 300; ++i) round_(); if (!stands()) for (Slot &q : h->slots) printf("  slot: line %d, place %d, last seen %u of %u, stale %d, %d small tiles free\n", int(q.line), strip.placeOf(q.line), u32(q.used), u32(now), q.stale, poolFree); CHECK(stands(), "it never comes to rest: line %d, at %d of %d, speed %d, slip %d, held %d, stood %u, places %d to %d, way %d, strip %d %d %d, waits %d %d %d", int(sel), way.x, strip.placeOf(sel) * Whole, way.v, slip, int(held), stoodSince, int(seenLo), int(seenHi), int(dirn), strip.seam, strip.low, strip.high, jumpWaits, goWaits, stepsWait); for (int k = seenLo; k <= seenHi; ++k) CHECK(!slotOf(k)->stale, "line %d was never written again", k);
	boxBusy = false; stop();
}
static void message() {                                      // a page without lines: the box and the bar, nothing else, whatever is pressed
	Made m(0); m.name = u"You can stop now and finish later."; start("no lines", m);
	for (int i = 0; i < 400; ++i) { pad = i % 9 < 4 ? 1u << roll(13) : 0; penX = roll(256); penY = roll(192); round_(); if (i % 50 == 7) go(roll(9)); if (i % 60 == 9) again(); }
	pad = 0; for (int i = 0; i < 5; ++i) round_();
	CHECK(last.frameY >= 192 && last.pointer >= 192, "the frame is to be seen at %d", last.frameY); CHECK(stands() && line() == 0, "it does not stand");
	CHECK(shownBox.two == m.name && shownBox.count.empty() && shownBox.does.empty() && shownBox.one == m.title, "the box is wrong");
	for (const TileEvent &e : told) CHECK(e.did == TileDid::Back || e.did == TileDid::Key, "it told %d", int(e.did));
	for (u8 v : layerNow()) CHECK(!v, "something lies on the layer");
	stop();
}
static void numbers() {                                      // the widest number there will be, found without asking for each
	for (int n : {5, 9, 10, 11, 13, 80, 99, 100, 111, 211, 999, 1000, 1111, 1800}) {
		Made m(n); start("numbers", m); int most = 0; for (int i = 1; i <= n; ++i) most = std::max(most, TileHost::wide(number(i), true));
		CHECK(TileHost::wide(widest, true) == most, "of %d the widest is %d, not %d", n, most, TileHost::wide(widest, true)); CHECK(shownBox.widest == widest + u" / " + number(n), "not told");
		stop();
	}
	Made m(12); m.counted = false; start("not counted", m); CHECK(shownBox.count.empty() && shownBox.widest.empty(), "a count that is not wanted"); stop();
}
static void longNotes() {                                    // a second line that is too long: after a second it goes past, waits, comes back, and stands
	for (int letters : {50, 70, 400}) {
		Made m(12); m.note = std::u16string(letters, u'k'); start("a long second line", m); const int over = TileHost::wide(m.note, true) - TwoRoom; CHECK(over > 0, "it is not too long");
		passed.clear(); for (int i = 0; i < 200; ++i) round_(); CHECK(passed.empty(), "a short one goes past");
		press(KEY_DOWN); settleDown(); CHECK(shownBox.two == m.note, "the note is not there"); passed.clear(); boxes = 0;
		for (int i = 0; i < 50; ++i) round_(); CHECK(passed.empty(), "it does not wait a second");
		int n = 0; while (passed.empty() || passed.back() != over) { round_(); CHECK(++n < 3 * over + 60, "it does not come to its end: %d of %d", passing, over); }
		for (size_t i = 0; i < passed.size(); ++i) CHECK(passed[i] == int(i) + 1, "not dot by dot"); CHECK(boxes == 0, "the box was written meanwhile");
		n = 0; const size_t there = passed.size(); while (passed.size() == there) { round_(); ++n; } CHECK(n > 55 && n < 70, "it waits %d refreshes at its end", n);
		n = 0; while (!boxes) { round_(); CHECK(++n < over + 40, "it does not come back"); } for (size_t i = there; i < passed.size(); ++i) CHECK(passed[i] < passed[i - 1] && passed[i - 1] - passed[i] <= 8, "a leap on the way back");
		CHECK(boxes == 1 && passed.back() <= 1, "from %d it jumps back", passed.back()); passed.clear(); for (int i = 0; i < 400; ++i) round_(); CHECK(passed.empty() && boxes == 1, "it does not stand afterwards");
		for (unsigned key : {KEY_LEFT, KEY_UP, KEY_A, KEY_X, KEY_TOUCH}) {      // a key ends it at once
			if (line() != 1) { press(KEY_DOWN); settleDown(); } else press(KEY_R, 1), settleDown(), press(KEY_L, 1), settleDown(); if (line() != 1) { go(1); settleDown(); }
			passed.clear(); n = 0; while (passed.size() < 20) { round_(); CHECK(++n < 200, "it does not begin again after a key"); }
			passed.clear(); boxes = 0; penX = 5; penY = 5; press(key, 1); CHECK(passed.empty(), "key %x: it goes on", key); for (int i = 0; i < 30; ++i) round_(); CHECK(passed.empty() && boxes >= 1, "key %x: the box is not written anew", key); settleDown();
		}
		stop();
	}
	Made m(0); m.name = std::u16string(80, u'n'); start("a long message", m); passed.clear(); for (int i = 0; i < 900; ++i) round_(); CHECK(!passed.empty() && boxes == 2, "a message does not go past (%d)", boxes); stop();
	Made c(12); c.longOne = true; c.note = u"Hold L"; start("name and note", c, 2); CHECK(shownBox.two == u"short" || shownBox.two.ends_with(u" - short"), "the whole name and the note"); TileLine t; c.line(2, t); CHECK(shownBox.two == t.word + u" - short", "'%s'", plain(shownBox.two).c_str()); stop();
}
// ---- pages out of pages
static void leave(Made &next, int line, int dir) {
	gone = made; old_.s = shownS; old_.sel = sel; old_.strip = strip; old_.layer = layerNow(); old_.waits = 0; ++old_.turns; made = &next; next.drawn.clear();
	next.narrow = next.n > 200; for (int i = 0; i < next.n && !next.narrow; ++i) { TileLine t; next.line(i, t); int w = 0, v = 0; for (char16_t c : t.word) w += letterWide(c, false); for (char16_t c : t.value) v += letterWide(c, true); next.narrow = w > Wide() - 2 * theme.pad - (v ? v + 10 + (t.turns ? 4 : 0) : 0); }
	CHECK(turn(next, line, dir), "it does not turn"); CHECK(thin == next.narrow, "other letters");
}
static void arrive(bool rests = true) { int n = 0; while (turning() || h->mv.over) { round_(); CHECK(++n < 60, "the turn does not end: refresh %d, written %d", int(h->mv.at), int(h->mv.have)); } old_.longest = std::max(old_.longest, old_.waits); for (int i = 0; i < 4; ++i) round_(); CHECK(stands() || !rests, "it does not stand"); }
static void rows() {                                               // in out of the row, on through the list, and back, from every kind of page
	for (int n : {0, 1, 4, 12, 80}) {
		Made m(n); char name[40]; snprintf(name, sizeof name, "%d lines, from the row", n); const int first = n > 5 ? 5 : 0; test = name; fromRow = true; rowWas = rowSteps = 0; start(name, m, first); fromRow = false;
		CHECK(turning() && !stands(), "it does not come from the row"); press(KEY_DOWN, 2); for (int i = 0; i < 16; ++i) round_(); CHECK(!h->edge.on() && last.row == 304, "it does not arrive"); CHECK(rowSteps == 14, "%d refreshes", rowSteps);
		settleDown(); CHECK(line() == std::min(first + 1, std::max(0, n - 1)), "the key pressed on the way is lost: line %d", line());
		pad = KEY_DOWN; round_(); pad = 0; if (n > 6) CHECK(!leave(), "it goes back while the list moves"); settleDown();
		if (n > 1) { Made to(3); leave(to, 0, 1); round_(); CHECK(!turning() || !leave(), "it goes back in the middle of a turn"); arrive(); gone = nullptr;
			rowSteps = 0; CHECK(leave(), "no way back"); CHECK(!leave() && !turn(m, 0, 1), "twice"); for (int i = 0; i < 20; ++i) round_(); CHECK(hasLeft() && last.row == 0 && !rowWas, "it has not left"); rowWas = 0; stop(); continue; }
		rowSteps = 0; CHECK(leave(), "no way back"); for (int i = 0; i < 20; ++i) round_(); CHECK(hasLeft() && last.row == 0, "it has not left"); rowWas = 0; stop();
	}
	made = nullptr;
}
static void turns() {
	Made list(12), few(4), many(80), one(1), none(0), long_(1800); many.longOne = true; old_.turns = old_.longest = 0;
	few.second = false; none.name = u"One moment"; start("from page to page", list, 3);
	const auto titled = [](Made &m, Made &by, int line) { TileLine t; by.line(line, t); m.title = t.word; };
	titled(few, list, 3); leave(few, 0, 1); arrive(); CHECK(shownBox.one == few.title && line() == 0, "the box says '%s'", plain(shownBox.one).c_str());
	leave(list, 3, -1); arrive(); CHECK(shownBox.one == list.title && line() == 3 && plain(shownBox.count) == "4 / 12", "back");
	for (int i = 0; i < 8; ++i) press(KEY_DOWN), settleDown(); CHECK(line() == 11 && last.pointer == (theme.shown - 1) * theme.step, "the end");
	titled(many, list, 11); leave(many, 40, 1); arrive(); leave(list, 11, -1); arrive(); leave(many, 79, 1); arrive(); leave(few, 2, 1); arrive(); leave(one, 0, 1); arrive(); leave(few, 3, -1); arrive(); leave(many, 78, -1); arrive();
	many.title = u"Something else"; leave(list, 9, -1); arrive(); leave(long_, 1799, 1); arrive(); leave(list, 0, -1); arrive();      // whose title is no line's word
	leave(none, 0, 1); arrive(); leave(few, 1, 1); arrive(); leave(none, 0, -1); arrive(); CHECK(shownBox.one == none.title, "a message"); leave(one, 0, 0); arrive(); leave(none, 0, 0); arrive(); leave(list, 5, -1); arrive();
	list.n = 7; list.drawn.clear(); leave(list, 5, 0); arrive(); CHECK(line() == 5 && plain(shownBox.count) == "6 / 7", "the same page with fewer lines");
	noRoom = true; leave(few, 0, 1); arrive(); noRoom = false; noBox = true; leave(list, 2, 1); arrive(); noBox = false; leave(few, 0, 1); arrive();
	press(KEY_DOWN, 1); told.clear(); press(KEY_A, 1); CHECK(countOf(TileDid::Press) == 0, "A is told while the list still moves"); settleDown(); CHECK(countOf(TileDid::Press) == 1 && line() == 1, "A is not told");
	leave(many, 40, 1); arrive(); leave(long_, 900, 1); arrive(); leave(many, 41, 0); arrive(); leave(long_, 901, 0); arrive(); leave(list, 5, -1); arrive();      // both in the middle of a list: the most lines that are ever to be seen together
	leave(many, 0, 1); for (int i = 0; i < 6; ++i) round_(); press(KEY_DOWN, 2); arrive(false); settleDown(); CHECK(line() == 1, "a key in the middle of the turn is lost: line %d", line());
	printf("  %d turns, %d refreshes at most\n", old_.turns, old_.longest); CHECK(old_.longest <= 15, "that long"); stop(); gone = nullptr;
}
static void wildTurns(int seed) {
	dice.seed(seed); const int sizes[] = {0, 1, 2, 4, 5, 12, 80, 300}; std::vector<std::unique_ptr<Made>> all; for (int i = 0; i < 6; ++i) { all.push_back(std::make_unique<Made>(i ? sizes[roll(8)] : 12)); all.back()->longOne = !roll(3); all.back()->second = roll(4); }
	char name[60]; snprintf(name, sizeof name, "turns, wild %d", seed); start(name, *all[0]); chance = true; boxBusy = true;
	for (int i = 0; i < 160; ++i) {
		for (int k = roll(30); k; --k) {
			gapMost = 1 + roll(40);
			if (!roll(5)) { const unsigned keys_[] = {0, 0, KEY_UP, KEY_DOWN, KEY_DOWN, KEY_L, KEY_R, KEY_A, KEY_B, KEY_TOUCH}; pad = keys_[roll(10)]; penX = roll(256); penY = roll(192); }
			if (!roll(12) && !turning() && made->n) { const int l = roll(made->n); const int irq = enterCriticalSection(); made->changed[l] = (made->changed.count(l) ? made->changed[l] : 0) + 1; again(l); leaveCriticalSection(irq); }
			if (!roll(30)) for (int j = roll(20); j; --j) interrupt();
			round_(1); told.clear();
		}
		pad = roll(3) ? 0 : pad; if (roll(3)) for (int k = 0; k < 40; ++k) { gapMost = 1 + roll(40); round_(1); }
		if (turning()) continue;
		Made *to; do to = all[roll(6)].get(); while (to == made);
		const int was = sel; bool stale = false; for (Slot &s : h->slots) stale |= s.stale; if (stale) continue;
		if (made->n && to->n && roll(2)) { TileLine t; made->line(was, t); to->title = t.word; } else to->title = u"Another title";
		leave(*to, to->n ? roll(to->n) : 0, roll(5) ? roll(2) * 2 - 1 : 0); CHECK(dice() || true, "");
	}
	pad = 0; chance = false; gapMost = 0; for (int i = 0; i < 300; ++i) round_(); CHECK(stands() && !turning(), "it never comes to rest: %d lines, line %d; the turn %d %d, refresh %d, written %d, over %d; at %d of %d, speed %d, slip %d, held %d, pen %d %d, cut %d, waits %d %d %d, nudge %d %d, wants %d",
		int(count), int(sel), int(h->mv.on), h->mv.dir, int(h->mv.at), int(h->mv.have), int(h->mv.over), way.x, strip.placeOf(sel) * Whole, way.v, slip, int(held), h->pen.down, h->pen.drags, strip.cut(), int(stepsWait), int(goWaits), int(jumpWaits), int(nudgeAt), int(nudgeAsked), int(wants)); CHECK(shownBox.one == made->title, "the box says '%s'", plain(shownBox.one).c_str());
	boxBusy = false; stop(); gone = nullptr;
}
int main(int argc, char **) {                                  // with an argument: the short round, for memory that is not empty
	const int looks[][6] = {{26, 30, 49, 42, 4, 3}, {22, 25, 95, 91, 3, 3}, {23, 27, 62, 57, 4, 3}, {24, 28, 88, 84, 3, 3}, {25, 29, 85, 81, 3, 3}, {20, 21, 99, 97, 3, 3}, {22, 25, 95, 91, 3, 2}};      // the last: a wider tile (Hollow Knight), of which more is seen again when the layer goes round
	int seed = 0;                                              // no seed twice: other dice for every theme's sizes
	for (const auto &l : looks) {
		const auto from = std::chrono::steady_clock::now();
		dress(l[0], l[1], l[2], l[3], l[4], l[5]); printf("tiles of %d, a step of %d, from column %d\n", l[0], l[1], l[5]);
		if (argc > 1) { walk(12); turns(); wildTurns(seed + 1); wild(80, seed + 1); seed += 3; continue; }
		for (int n : {1, 2, 4, 12, 1800}) { walk(n); }
		for (int n : {12, 80, 1800}) { hold(n); leaps(n); }
		if (l[1] == 30) { message(); numbers(); longNotes(); pens(); words(); }
		rows();
		turns(); for (int s = 1; s <= 3; ++s) wildTurns(seed + s);
		for (int n : {1, 2, 4, 12, 80, 1800}) for (int s = 1; s <= 2; ++s) wild(n, seed + s);
		seed += 3; printf("  %d s\n", int(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - from).count())); fflush(stdout);
	}
	printf("ok\n");
	return 0;
}
