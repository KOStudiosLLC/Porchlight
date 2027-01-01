// One page of wide tiles (tilePage.h).
#ifdef WIDE_TILES
#include "tileTextPage.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>
#ifdef __arm__
#include <nds/interrupts.h>
#include <nds/input.h>
#define TILE_ARM __attribute__((target("arm"), optimize("O2"), noinline))
#define TILE_IN __attribute__((target("arm"), optimize("O2"), always_inline)) inline
#else
#include "tilePageHost.h"
#define TILE_ARM
#define TILE_IN inline
#endif
#ifdef TILE_COUNTS
TileCount tileCount;
#define COUNT(x) x
#else
#define COUNT(x)
#endif
namespace {
using TilePage::Bar;
constexpr int Unit = 58, One = 256, Whole = Unit * One;    // the row's own measure from tile to tile, whatever the step is here: the same movement
constexpr int Written = -2, Slots = 12, RowsMost = 5, ColsMost = 28, Joins = 8, Bump = 4;
inline int over(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }      // rounded down

// ------------------------------------------------------------------ what moves (vertical blank)
struct Way {                                               // the row's pass (navRowPass.h), upright, and held at two speeds
	static constexpr int Start = 2284, Turn = 4568, Fast = 5254, RunStart = 768, Jump = 5 * Whole, Give = 24 * One;
	int x = 0, v = 0, wide = One, sent = 0; bool counting = false;
	static u32 root(u32 n) {
		u32 r = 0, b = 1u << 30;
		while (b > n) b >>= 2;
		for (; b; b >>= 2) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; }
		return r;
	}
	void at(int k) { x = sent = k * Whole; v = 0; wide = One; counting = false; }
	bool tick(int to, bool run, int per) {
		const int left = to - x, far = std::abs(left);
		if (!left && !v) { counting = false; wide = One; return false; }
		if (to != sent) { sent = to; wide = std::max(One, std::abs(v) * One / Fast); }
		if (!run && far > Jump) wide = std::max(wide, far / (Jump / One));
		const int side = left < 0 ? -1 : 1, Run = Whole / per + 1;
		if (run && !counting && std::abs(x - over(x + Whole / 2, Whole) * Whole) < Whole / 7) counting = true;
		int want = std::min<int>(far, root(u32(std::min(far, 400 * One)) * 1050u));
		if (wide > One && !run) want = std::min(far, int(root(u32(std::min(int(s64(far) * One / wide), 400 * One)) * 1050u) * wide >> 8));
		if (run) want = far >= Give ? Run : std::max(One, int(far / (Give / 256) * Run >> 8));
		want = std::min(want, run ? Fast : Fast * wide >> 8) * side;
		const bool faster = (want >= 0) == (v >= 0) && std::abs(want) > std::abs(v);
		const int most = (faster || !v ? (run ? RunStart : Start) : Turn) * (run ? One : wide) >> 8;
		v += std::clamp(want - v, -most, most);
		x += v;
		if ((to - x) * side <= 0 || (std::abs(to - x) < 128 && std::abs(v) < 700)) { x = to; v = 0; }
		return true;
	}
};
enum : u8 { Shut, Ready, On };
volatile u8 stage = Shut;
TileTable *table = nullptr;
TileSelf *self = nullptr;                                  // the page draws itself
TileLook look;
int count = 0, cycle = 4;                                  // lines; after so many lines the small tiles lie the same way again
volatile u32 now = 0;                                      // refreshes
volatile int sel = 0, dirn = 1;
Way way;
// The tiles stand on a strip. It is the list, but for a long jump: there the lines between are left out, and what is above the seam and what is below it are
// counted differently until the jump is over. So a jump through a thousand lines passes no more than a dozen.
struct Strip {
	int seam = 0, low = 0, high = 0;                       // the place where the count changes; a place's line is place + low above it, + high from it on
	int lineOf(int k) const { return k + (k < seam ? low : high); }
	int placeOf(int line) const { const int k = line - high; return k >= seam ? k : line - low; }
	bool cut() const { return low || high; }
	int first() const { return -low; }
	int end() const { return count - high; }
	int end(int lines) const { return lines - high; }
} strip;
int jumpWaits = 0, goWaits = -1, stepsWait = 0;            // what has come in the middle of one
int slip = 0;                                              // the frame stands so much further down than the list's end asks for: the pen has moved the list under it
u8 nudgeAt = 0; s8 nudgeWay = 0, nudgeAsked = 0; bool nudged = false;
constexpr u8 nudges[] = {2, 4, 4, 4, 3, 2, 1, 1};
unsigned padWas = 0; volatile int held = 0; int next = 0, per = 6, sideHeld = 0;
struct Pen { bool down = false, drags = false; int x = 0, y = 0, from = 0, at = 0, last[4] = {}; u8 n = 0; };
volatile int seenLo = 0, seenHi = 0;                       // the places in the last scene
int shownS = 0, mapLo = 0, mapHi = -1; bool built = false;
int lift = 0, origin = 0;                                  // where the page lies on the layer: so many lines of its own further down, so many columns further right
u8 cutAt = 0, sunk = 0; bool dipped = false;               // which small tiles its cut rows have; the pressed line stands two dots lower for so many refreshes yet; it does in the last scene
TileDid wants = TileDid::Nothing;                          // a key that is told when the list has come to rest
unsigned wantsKeys = 0, early = 0;                         // and the button; what was pressed while one page went and the other came
u32 seenStamps = 0;
#ifdef TILE_COUNTS
u32 &mode = tileCount.mode;
#endif

struct Slot {
	volatile int line = -1;                                // whose words these are, from the moment they can be shown; Written: they are on their way
	volatile u32 used = 0; u32 stamp = 0;                  // the last refresh it was seen in; which writing this is
	bool own = false, cut = false; volatile bool stale = false;
	bool above = false, below = false;                     // letters reach into the small tiles its first row shares with the line before it, its last one with the next
	s16 from = 0, to = 0;                                  // the value's first and last column on the screen, for the points
	u8 group = 1, phase = 0;                               // where its first row lies among eight
	volatile bool old = false;                             // of the page that is leaving
	TileLine what;
	u16 map[RowsMost][ColsMost] = {};                      // empty from the start: empty() gives back every small tile it finds here, in the columns no tile has as well
};
// From one page to another. Both stand on the layer, Apart columns from each other, and go past together; the pressed line stays behind in the frame, and its
// word goes up into the title box, or comes down from there ("DSi new interface D", NUI-D/upright/up.py). What the next refresh needs and is not written yet, it waits for.
constexpr int Apart = 38, Round = Apart + 32 - 64, Span = Apart * 8, Last = 12, Feet = 39, FlightTop = 16;     // Round: so many columns come round at the end of the way; the word's rows: 48, of which the picture has the last 32
enum : u8 { HaveLines = 1, HaveHub = 2, HaveWord = 4, HaveBare = 8, HaveWords = 16 };
struct View { Strip strip; int count = 0, lift = 0, origin = 0, s = 0, except = -1, bareLine = -1; const Slot *bare = nullptr; bool old = false, joins = false; u8 cut = 0, top = 0, side = 0; };      // a page as it lies on the layer; count: its lines; except: a line that is not on it, the frame has it; bare, bareLine: that line, and how it is seen while its word is on its way
struct Letters { alignas(4) u8 word[24 * 256], value[24 * 256], flight[64 * 256]; Slot bare; };      // bare: the pressed line without its word
struct Turn {
	volatile bool on = false, ends = false, over = false, holds = false;  // it is going on; the last scene of it waits for its blank; the main loop has to clear away; what comes is being opened, and what stands does not move
	volatile int at = -1; volatile u8 have = 0;            // the refresh of it that is shown; what is written
	int dir = 0, from = 0, to = 0, sel = 0, shift = 0;     // the frame's dots below the first place, before and after; the old page's line; how far the layer has gone
	bool stays = false, named = false, thin = false, oldLaid = false, newLaid = false, trimmed = false;
	View was; int lo = 0, hi = -1;                         // the old page, and the map's rows it has
	TileLine line; TileBox box;                            // its pressed line, its title box
	int boxX = 0, boxFeet = 0, tileFeet = 0, own = 0;      // where the word stands in the box; its feet's row in the tile; the picture's column it begins at
	TileOver ink;                                          // the dots of its picture that are letters
	int hide = 0, hidden = 0;                              // rows of its picture behind the box's edge: in this scene, and in the picture
	Letters *l = nullptr;
};

// A second line that is too long for the title box: once the list has rested on its line for a second it goes past, waits at its end and comes back, once. Any key ends it.
struct Run {
	static constexpr int Rest = 60, Far = 240, Home = 8;   // refreshes; so many dots more than fit: twice as fast; the most dots a refresh on the way back
	volatile int over = 0; volatile s8 way = 0;            // so many dots do not fit; where to
	int x = 0, seen = 0, rest = 0, speed = 0; bool done = false, ended = false; volatile bool redo = false;      // redo: the box is due as it was, with three points
	void stop() { if (x) redo = true; ended = true; x = rest = speed = 0; way = 0; done = false; }
};
struct Edge {                                              // from the row into the page, and back
	static constexpr int Last = TileScene::Refreshes;
	volatile s8 dir = 0; u8 top = 0; volatile int at = -1, row = TileScene::Gone; volatile bool gone = false;      // row: TileScene's, for the blank
#ifndef HOME_GUEST
	bool still = false;                                    // the page stands in its place from the beginning (TilePage::unfolds())
#endif
	bool on() const { return dir; }
};
struct Held {                                              // everything a page needs while it is open: Home has no room for what lies there all the time
	alignas(4) u8 scratch[24 * 256];                       // where a line's words are drawn
	Slot slots[Slots];
	u16 bare[8][RowsMost][ColsMost], joint[8][ColsMost];   // the empty tile, by where its first row lies among eight; the row two tiles share
	u32 taken[TilePage::Tiles / 32], later[TilePage::Tiles / 32] = {};     // later: given back while another page comes, and still seen
	u16 cuts[2][2 * ColsMost];                             // the rows cut at the title box and at the bar; the second ones while two pages are to be seen
	bool cutsTwo = false;
	u16 joins[Joins][ColsMost];                            // where tiles stand so close that letters reach into a shared row: small tiles to put both together in
	volatile bool joined = false;
	TileEvent queue[8];
	Pen pen;
	TileBox boxed;                                         // the words that stand in the title box and the bar
	TileScene stood;                                       // the page at rest, before the turn
	Turn mv;
	Run run;
	Edge edge;
} *h = nullptr;
int poolFirst = 0, poolFree = 0; u32 stamps = 0;
u32 roomStamp[2]; u8 roomShown = 0;
bool thin = false;
volatile u8 qHead = 0, qTail = 0;


inline int phaseOf(int line) { return ((line + lift) * look.step) & 7; }
inline Slot *slotOf(int line, bool old = false) { for (Slot &s : h->slots) if (s.line == line && s.old == old) return &s; return nullptr; }
inline int layEnd() { return std::max(strip.first(), strip.end() - look.shown) * Whole; }
inline int dots(int x) { const int k = over(x, Whole); return k * look.step + (((x - k * Whole) * look.step / Unit + 128) >> 8); }
void window(int s, int &lo, int &hi) {                     // the places seen while the strip stands s dots up
	lo = std::max(strip.first(), over(s + look.top - look.mid - look.high, look.step) + 1);
	hi = std::min(strip.end() - 1, over(s + Bar - 1 - look.mid, look.step));
}
void say(const TileEvent &e) {
	const u8 n = (qHead + 1) & 7; COUNT(++tileCount.events);
	if (n == qTail) { COUNT(++tileCount.eventsLost); return; }
	h->queue[qHead] = e; qHead = n;
}
void bump(int d) { if (count) nudgeAsked = d; TileEvent e; e.did = TileDid::Bump; e.line = d; say(e); }
void stepTo(int line, int d) {
	sel = line; dirn = d; nudged = false; COUNT(++tileCount.steps[mode]);
	TileEvent e; e.did = TileDid::Step; e.line = line; say(e);
}
void step(int d, bool fresh) {
	const int to = sel + d;
	if (to < 0 || to >= count) { if (fresh || !nudged) bump(d); nudged = true; return; }
	if (strip.cut()) {                                     // in the middle of a jump: not so near the seam that lines from its other side would be seen at rest
		const int k = strip.placeOf(to), lay = std::min(k, std::max(strip.first(), strip.end() - look.shown));
		if (strip.lineOf(k) != to || (strip.high ? lay <= strip.seam : lay + look.shown >= strip.seam)) { stepsWait += d; return; }
	}
	stepTo(to, d);
}
void leap(int to) {                                        // to any line; far ones by way of a seam. No jump may be under way
	const int d = to > sel ? 1 : -1;
	const int first = std::min(to, std::max(0, count - look.shown));                // the line at the first place, once it is there
	const auto rest = [](int a) { return ((a % cycle) + cycle) % cycle; };
	if (std::abs(to - sel) > 8) {
		if (d > 0) { const int at = seenHi + 1, by = first - at - 1 - rest(first - at - 1); if (by > 0) { strip.seam = at; strip.low = 0; strip.high = by; } }
		else { const int at = seenLo, place = at - 1 - look.shown - rest(at - 1 - look.shown - first); if (place > first) { strip.seam = at; strip.low = first - place; strip.high = 0; } }
	}
	stepTo(to, d);
}
void jump(int d) {                                         // L and R: a tenth of the list, at least what is seen of it
	if (strip.cut() || h->pen.drags) { jumpWaits = d; return; }
	const int to = std::clamp(sel + d * std::max<int>(look.shown, count / 10), 0, count - 1);
	if (to == sel) { bump(d); return; }
	COUNT(++tileCount.jumps);
	leap(to);
}
void settle() {                                            // the jump is over: the strip is the list again
	const int by = strip.lineOf(strip.placeOf(sel)) - strip.placeOf(sel);
	strip = Strip();
	way.at(sel);                                           // (mapLo, mapHi stay: they say which rows of the map are written)
	seenLo = seenLo + by; seenHi = seenHi + by;
}

// ------------------------------------------------------------------ the frame with its own tile: one picture of 256 x 40, 256 colours
TILE_IN u32 *pictureAt(u32 *base, int c, int y) {
	return y < 32 ? base + (c >> 3) * 512 + ((y >> 3) * 8 + (c & 7)) * 16 + (y & 7) * 2 : base + 2048 + (c >> 2) * 64 + (c & 3) * 16 + (y & 7) * 2;
}
TILE_IN u32 wideDots(u32 x, u32 run) {                     // four dots of 4 bits to four bytes, of this run of 16 colours
	x = (x | x << 8) & 0x00FF00FFu; x = (x | x << 4) & 0x0F0F0F0Fu;
	return x | ((x + 0x0F0F0F0Fu) & 0x10101010u) * run;
}
TILE_IN void put(u32 *to, u32 tile, u32 ring) {
	u32 m = ring | ring >> 1; m |= m >> 2; m &= 0x11111111u; tile &= ~(m * 15);     // the ring lies over it
	to[0] = wideDots(tile & 0xFFFF, 1) | wideDots(ring & 0xFFFF, 2); to[1] = wideDots(tile >> 16, 1) | wideDots(ring >> 16, 2);
}
TILE_ARM void pictureRing(u32 *base) { for (int y = 0; y < 40; ++y) for (int c = 0; c < 32; ++c) put(pictureAt(base, c, y), 0, look.frame[y * 32 + c]); }
void pictureDot(u32 *base, int x, int y, u8 colour) {      // video memory takes no single bytes
	vu16 *const p = reinterpret_cast<vu16 *>(pictureAt(base, x >> 3, y)) + ((x & 7) >> 1);
	*p = x & 1 ? (*p & 0x00FF) | colour << 8 : (*p & 0xFF00) | colour;
}
u8 roomOthers = 0;                                         // these two pictures have been another page's (TileSelfMenu): their ring has to be drawn again first
void ringAgain(u32 *base) { for (int r = 0; r < 2 && roomOthers; ++r) if (roomOthers >> r & 1 && base == TileHost::room(r)) { roomOthers &= ~(1 << r); pictureRing(base); } }
#ifdef TILE_FILLS
// So much of the tile is filled: its colours 1 .. 15 become the host's 113 .. 127, the same tile in the frame's colour, and the letters on it 129 .. 131.
TILE_ARM void pictureFill(u32 *base, const Slot &s) {
	const int in = look.col - (look.frameX >> 3), dots = look.cols * 8 * s.what.part / 100, first = look.centre - 9, last = look.centre + 9; const u8 *const ink = look.ink[s.group == 1 ? 0 : s.group];
	for (int y = 0; y < look.high; ++y) for (int x = 0; x < dots; x += 4) {
		u32 *const p = pictureAt(base, in + (x >> 3), y + look.frameUp) + (x >> 2 & 1); const u32 v = *p, all = dots - x >= 4 ? ~0u : (1u << (dots - x) * 8) - 1;
		const u32 tile = v & ~(v >> 1) & 0x10101010u & all; u32 o = v + tile * 6;        // the ring's colours have the next bit as well
		if (tile && y >= first && y <= last && x >= look.pad - 4) for (int i = 0; i < 32; i += 8) if (tile >> i & 16) for (int k = 1; k < 4; ++k) if ((v >> i & 15) == ink[k]) { o = (o & ~(255u << i)) | u32(128 + k) << i; break; }
		if (o != v) *p = o;
	}
}
#else
inline void pictureFill(u32 *, const Slot &) {}
#endif
TILE_ARM void pictureLine(u32 *base, const Slot &s) {
	if (roomOthers) ringAgain(base);
	COUNT(const u32 t0 = TileHost::ticks());
	const u32 *const tiles = TileHost::tiles(); const int p = s.phase, in = look.col - (look.frameX >> 3);
	for (int y = 0; y < look.high; ++y) {
		const u16 *const map = s.map[(y + p) >> 3]; const int l = (y + p) & 7, row = y + look.frameUp; const u32 *const ring = look.frame + row * 32 + in;
		for (int c = 0; c < look.cols; ++c) put(pictureAt(base, c + in, row), tiles[(map[c] & 1023) * 8 + l], ring[c]);
	}
	if (s.what.part <= 100) pictureFill(base, s);
	if (s.what.turns && !s.what.pale) {
		const u8 ink = 16 + look.ink[s.group][3]; const int top = look.frameUp + look.centre - 3, a = s.from - look.frameX - 4, b = s.to - look.frameX + 4;
		for (int i = 0; i < 4; ++i) for (int y = i; y < 7 - i; ++y) { pictureDot(base, a - i, top + y, ink); pictureDot(base, b + i, top + y, ink); }
	}
	COUNT(const u32 t = TileHost::ticks() - t0; ++tileCount.pictures; tileCount.picTicks += t; if (t > tileCount.picMost) tileCount.picMost = t);
}

// ------------------------------------------------------------------ words, ahead (main loop)
int poolTake() {
	for (unsigned w = 0; w < sizeof h->taken / 4; ++w) if (~h->taken[w]) {
		const int i = w * 32 + __builtin_ctz(~h->taken[w]);
		if (poolFirst + i >= TilePage::Tiles) break;
		h->taken[w] |= 1u << (i & 31); --poolFree; COUNT(if (u32(poolFree) < tileCount.poolLeast) tileCount.poolLeast = poolFree); return poolFirst + i;
	}
	return -1;
}
void empty(Slot &s) {                                      // its small tiles are given back. Nobody may be seeing them any more
	s.line = -1; s.stale = false; s.old = false;
	if (s.own) for (auto &row : s.map) for (u16 &m : row) if (const int id = (m & 1023) - poolFirst; id >= 0) { h->taken[id >> 5] &= ~(1u << (id & 31)); ++poolFree; m = 0; }
	s.own = false;
}
// The slot that is needed least: nobody's, or the one furthest from what is seen, further than `than`. full: one that has small tiles to give back.
Slot *spare(int than, bool full = false) {
	const int irq = enterCriticalSection();
	Slot *best = nullptr; int far = than;
	for (Slot &s : h->slots) {
		if (s.line == Written || s.old || (full && !s.own) || (now - s.used <= 2 && s.used)) continue;
		int d = 1 << 21;                                    // further than any line
		if (s.line >= 0) { const int k = strip.placeOf(s.line); d = strip.lineOf(k) != s.line ? 1 << 20 : k < seenLo ? seenLo - k : k > seenHi ? k - seenHi : 0; if (dirn > 0 ? k < seenLo : k > seenHi) d += 2; }
		if (d > far) { far = d; best = &s; }
	}
	if (best) best->line = -1;
	leaveCriticalSection(irq);
	if (best) empty(*best);
	return best;
}
TILE_ARM u32 inked(u32 m, u32 a, u32 b) {                  // the letters' dots over the tile's
	for (int i = 0; i < 8; ++i) { const u32 v = (i < 4 ? a >> (i * 8) : b >> (i * 8 - 32)) & 15; if (const u32 ink = v ? look.ink[v >> 2][v & 3] : 0) m = (m & ~(15u << (i * 4))) | ink << (i * 4); }
	return m;
}
bool joinsTake() {                                         // once, by the first line that needs them
	if (h->joined) return true;
	const int sets = std::min(Joins, (Bar - look.top) / look.step + 2);
	if (poolFree < sets * look.cols + 64) return false;
	for (int i = 0; i < Joins; ++i) for (int c = 0; c < look.cols; ++c) h->joins[i][c] = i < sets ? poolTake() : h->joins[i - sets][c];
	asm volatile("" ::: "memory"); h->joined = true;
	return true;
}
TILE_ARM bool lineTiles(Slot &s, int p) {               // out of the scratch rows into small tiles; false: none left
	u32 *const tiles = TileHost::tiles(); const int rows = (p + look.high + 7) >> 3; const u16 colours = TileHost::colours();      // p: where its first row lies among eight
	const bool shares = p > look.step - look.high, shared = (p + look.step) >> 3 < rows;     // its first row, its last one
	s.own = true; s.above = s.below = false; s.phase = p;
	for (int r = 0; r < RowsMost; ++r) for (int c = 0; c < look.cols; ++c) {
		s.map[r][c] = h->bare[p][r][c];
		if (r >= rows) continue;
		u32 t[8]; bool any = false;
		for (int l = 0; l < 8; ++l) {
			const int y = r * 8 + l - p;
			if (y < 0 || y >= look.high) { t[l] = 0; continue; }
			u32 m = look.tile[y * look.cols + c];
			if (y < 24) { const u32 *const w = reinterpret_cast<const u32 *>(h->scratch + y * 256 + (look.col + c) * 8); if (w[0] | w[1]) { m = inked(m, w[0], w[1]); any = true; } }
			t[l] = m;
		}
		if (!any) continue;
		if (!r && shares) s.above = true;
		if (r == rows - 1 && shared) s.below = true;
		const int id = poolTake();
		if (id < 0) return false;
		for (int l = 0; l < 8; ++l) tiles[id * 8 + l] = t[l];
		s.map[r][c] = u16(id) | colours;
	}
	if (s.above || s.below) { [[maybe_unused]] const bool room = joinsTake(); COUNT(tileCount.poolOut += !room); }     // no room: the tips of these letters are missing
	return true;
}
int roomFor(const TileLine &l) { return look.cols * 8 - 2 * look.pad - (l.value.empty() ? 0 : TileHost::wide(l.value, true) + 10 + (l.turns ? 4 : 0)); }
// A line's words into 24 rows of 256 dots, its value into others or into the same.
struct Drawn { bool cut; int from, to; };                  // the word was shortened; the value's first and last column on the screen
Drawn lineRows(const TileLine &l, bool thin, u8 *words, u8 *values) {
	const int left = look.col * 8 + look.pad, right = (look.col + look.cols) * 8 - look.pad + l.valueShift, room = roomFor(l), group = l.pale ? 3 : l.on ? 2 : 1;
	Drawn d = {TileHost::wide(l.word, thin) > room, right, right};
	std::u16string_view word = l.word; std::u16string shorter;
	if (d.cut) {                                           // whole letters, then three points
		const int points = TileHost::wide(u"...", thin) + 2; int n = 0, most = word.size();
		while (n < most) { const int m = (n + most + 1) / 2; if (TileHost::wide(word.substr(0, m), thin) + points > room) most = m - 1; else n = m; }
		while (n && word[n - 1] == u' ') --n;
		if (n && word[n - 1] >= 0xD800 && word[n - 1] < 0xDC00) --n;
		shorter = std::u16string(word.substr(0, n)) + u"..."; word = shorter;
	}
	TileHost::letters(words, left, look.centre, word, thin, l.pale ? 3 : 0);
	if (!l.value.empty()) { const int w = TileHost::wide(l.value, true); d.from = right - w; d.to = right - 1; TileHost::letters(values, right - w, look.centre, l.value, true, group); }
	if (l.arrow) {                                         // in the middle of the tile, 18 x 8, as strong as a grey value or in the value's colour
		const u8 ink = 4 * group + (group == 1 ? 2 : 3); u8 *const a = values + (look.centre - 4) * 256 + (look.col + look.cols / 2) * 8 - 9;
		for (int y = 0; y < 8; ++y) { const int tip = 12 + (y < 4 ? y : 7 - y); a[y * 256 + tip] = a[y * 256 + tip + 1] = ink; }
		for (int y = 3; y < 5; ++y) for (int x = 0; x < 18; ++x) a[y * 256 + x] = ink;
	}
	return d;
}
bool lineMake(int line, int than) {
	Slot *const s = spare(than);
	if (!s) return false;
	COUNT(const u32 t0 = TileHost::ticks());
	s->line = Written; s->what = TileLine(); table->line(line, s->what);
	memset(h->scratch, 0, sizeof h->scratch);
	s->group = s->what.pale ? 3 : s->what.on ? 2 : 1;
	{ const Drawn d = lineRows(s->what, thin, h->scratch, h->scratch); s->cut = d.cut; s->from = d.from; s->to = d.to; }
	while (!lineTiles(*s, phaseOf(line))) {                         // no small tiles left: another line gives its own back, and at the very last this one goes without words
		COUNT(++tileCount.poolOut);
		empty(*s); s->line = Written;
		if (spare(than, true)) continue;
		memset(h->scratch, 0, sizeof h->scratch);
	}
	asm volatile("" ::: "memory");
	const int irq = enterCriticalSection();
	if (Slot *old = slotOf(line)) old->line = -1;          // written again: from here on this one
	s->stamp = ++stamps; s->used = 0; s->line = line;
	leaveCriticalSection(irq);
	COUNT(const u32 t = TileHost::ticks() - t0; ++tileCount.lines[mode]; tileCount.lineTicks[mode] += t; if (t > tileCount.lineMost[mode]) tileCount.lineMost[mode] = t);
	return true;
}
// The title box and the bar. While a key is held only the count runs; the second line and A's word come once the list stands.
bool boxFresh = true;
std::u16string number(int n) { char16_t t[12]; int i = 12; do t[--i] = u'0' + n % 10; while (n /= 10); return std::u16string(t + i, 12 - i); }
std::u16string widest;                                     // the widest of the numbers 1 .. count, so that nothing beside it ever moves
void widestFind() {
	int wide[10], most = 0; for (int i = 0; i < 10; ++i) { const char16_t c = u'0' + i; wide[i] = TileHost::wide({&c, 1}, true); if (wide[i] > wide[most]) most = i; }
	const std::u16string n = number(count); const auto all = [&](const std::u16string &t) { int w = 0; for (char16_t c : t) w += wide[c - u'0']; return w; };
	widest = n;
	const auto with = [&](std::u16string t, size_t size) { t.append(size - t.size(), char16_t(u'0' + most)); if (all(t) > all(widest)) widest = t; };
	for (size_t p = 0; p < n.size(); ++p) for (char16_t c = p || n.size() == 1 ? u'0' : u'1'; c < n[p]; ++c) with(n.substr(0, p) + c, n.size());
	if (n.size() > 1) for (char16_t c = u'1'; c <= u'9'; ++c) with(std::u16string(1, c), n.size() - 1);      // one digit less, and wider all the same
}
TileBox boxOf() {                                          // the first line, which stays as long as the page
	TileBox b; b.one = table->title; b.back = table->back; b.upper = table->second;
	if (count > 4 && table->counted) { b.count = number(sel + 1) + u" / " + number(count); b.widest = widest + u" / " + number(count); }
	return b;
}
bool runs() { return held >= 18 && !nudged; }              // held, and the list goes on: at its end it stands, whatever is held
bool calm();
bool resting() { return !h->mv.on && !h->edge.on() && calm(); }
TileBox boxNow(const Slot *s, bool run, bool still) {      // s: the chosen line's, none: a message
	TileBox b = boxOf();
	if (table->second) {
		std::u16string own = !s ? table->name : s->what.say;
		if (s && s->cut) own = own.empty() || own == u" " ? s->what.word : s->what.word + u" - " + own;      // the whole name, for the tile has only its beginning
		const std::u16string &second = own.empty() ? table->name : own;
		if (still || second == h->boxed.two) b.two = second; else if (run || second == table->name || h->boxed.two == table->name) b.two = table->name;      // the list still moves: a reason waits until it stands, the page's own line does not
	}
	b.does = run || !s ? h->boxed.does : s->what.does; b.turns = run || !s ? h->boxed.turns : s->what.turns && !s->what.pale; b.fresh = boxFresh;
	if (self) self->box(b);
	return b;
}
bool boxMake() {
	const bool run = runs();
	const Slot *const s = slotOf(sel);
	if (count && !run && !s) return false;
	TileBox b = boxNow(s, run, resting() || h->mv.on);
	if (!boxFresh && !h->run.redo && b.one == h->boxed.one && b.count == h->boxed.count && b.two == h->boxed.two && b.does == h->boxed.does && b.back == h->boxed.back && b.turns == h->boxed.turns && b.pale == h->boxed.pale) return false;
	COUNT(const u32 t0 = TileHost::ticks());
	Run past; { const int irq = enterCriticalSection(); past = h->run; h->run = Run(); leaveCriticalSection(irq); }      // what goes past is written anew now
	if (!TileHost::box(b, h->mv.on)) { const int irq = enterCriticalSection(); const bool ended = h->run.ended; h->run = past; if (ended) h->run.stop(); leaveCriticalSection(irq); return false; }
	past.done &= b.two == h->boxed.two; h->boxed = std::move(b); boxFresh = false;
	{ const int more = TileHost::more(), irq = enterCriticalSection(); h->run.done = past.done; h->run.over = more; leaveCriticalSection(irq); }
	COUNT(const u32 t = TileHost::ticks() - t0; ++tileCount.boxes[mode]; tileCount.boxTicks[mode] += t; if (t > tileCount.boxMost[mode]) tileCount.boxMost[mode] = t);
	return true;
}
// One piece of work, the most pressing one. false: there is none.
bool work() {
	if (self) return self->work() || boxMake();
	const int irq = enterCriticalSection();
	const int lo = seenLo, hi = seenHi, d = dirn, first = strip.first(), end = strip.end(); const Strip st = strip;
	leaveCriticalSection(irq);
	const auto lacks = [&](int k) { if (k < first || k >= end) return false; const Slot *const s = slotOf(st.lineOf(k)); return !s || s->stale; };
	for (int k = lo; k <= hi; ++k) if (lacks(k) && lineMake(st.lineOf(k), 0)) return true;
	const int ahead = Slots - 1 - (hi - lo + 1);
	const auto reach = [&](int n) { return d > 0 ? hi + n : lo - n; };
	if (ahead > 0 && lacks(reach(1)) && lineMake(st.lineOf(reach(1)), 1)) return true;
	if (boxMake()) return true;
	for (int n = 2; n <= ahead; ++n) if (lacks(reach(n)) && lineMake(st.lineOf(reach(n)), n)) return true;
	return h->run.way && TileHost::moreWork(h->run.x, h->run.way);
}
void material() {
	// Put together in main memory and copied over: to look for each one among those already there would read the picture memory thousands of times.
	u32 *const shown = TileHost::tiles(), *const near = reinterpret_cast<u32 *>(h->scratch); constexpr int Near = sizeof h->scratch / 32;
	const u16 colours = TileHost::colours(); int used = 1; u32 *tiles = near;
	const auto same = [&](const u32 *t) {
		if (used == Near && tiles == near) { for (int i = 0; i < Near * 8; ++i) shown[i] = near[i]; tiles = shown; }      // more than there is room for: the rest there
		int i = 0; for (; i < used; ++i) { int l = 0; while (l < 8 && tiles[i * 8 + l] == t[l]) ++l; if (l == 8) break; }
		if (i == used) { for (int l = 0; l < 8; ++l) tiles[i * 8 + l] = t[l]; ++used; }
		return u16(i | colours);
	};
	const auto at = [](int y, int c) { return y < 0 || y >= look.high ? 0u : look.tile[y * look.cols + c]; };
	for (int l = 0; l < 8; ++l) tiles[l] = 0;
	memset(h->bare, 0, sizeof h->bare); memset(h->joint, 0, sizeof h->joint);
	for (int k = 0; k < cycle; ++k) for (int p = phaseOf(k), rows = (p + look.high + 7) >> 3, c = 0; c < look.cols; ++c) {
		u32 t[8];
		for (int r = 0; r < rows; ++r) { for (int l = 0; l < 8; ++l) t[l] = at(r * 8 + l - p, c); h->bare[p][r][c] = same(t); }
		for (int l = 0; l < 8; ++l) { const int y = (rows - 1) * 8 + l - p; t[l] = at(y, c) | at(y - look.step, c); }
		h->joint[p][c] = same(t);
	}
	if (tiles == near) for (int i = 0; i < used * 8; ++i) shown[i] = near[i];
	for (int c = 0; c < 2 * look.cols; ++c) h->cuts[0][c] = used + c;
	poolFirst = used + 2 * look.cols; poolFree = TilePage::Tiles - poolFirst; memset(h->taken, 0, sizeof h->taken);
	COUNT(tileCount.material = used; tileCount.pool = tileCount.poolLeast = poolFree);
}
void fit() {
	COUNT(const u32 t1 = TileHost::ticks());
	thin = count > 200;                                    // asking for all of them would take too long, and one of so many is too wide anyway
	for (int i = 0; i < count && !thin; ++i) { TileLine a; table->line(i, a); thin = TileHost::wide(a.word, false) > roomFor(a); }     // one is too wide: all of them in the narrow letters
	COUNT(tileCount.fitTicks = TileHost::ticks() - t1; tileCount.thin = thin);
}

// ------------------------------------------------------------------ from one page to another
int ease(int span, int f, int n) {                         // of n refreshes f are over: slower and slower towards the end (navMotion.h, distance())
	const int q = n - std::clamp(f, 0, n), m = n * n * n, d = (std::abs(span) * q * q * q + m / 2) / m;
	return span < 0 ? span + d : span - d;
}
bool calm() { return !runs() && !way.v && way.x == strip.placeOf(sel) * Whole && !slip && !h->pen.down && !strip.cut() && !stepsWait && goWaits < 0 && !jumpWaits && !nudgeAt && !nudgeAsked; }
View viewNow() { View v; v.strip = strip; v.count = count; v.lift = lift; v.origin = origin; v.s = shownS; v.except = dipped ? int(sel) : -1; v.joins = h->joined; v.cut = cutAt; v.top = look.top; v.side = self ? self->side : 0; return v; }
// What is seen in the frame meanwhile: what passes under it, in the colours a tile has there. Two tiles, each so many dots further right and rows lower than one that rests in it; over them the ring.
// plain: so many of its dots from the left are the tile alone, without letters.
struct Passes { const Slot *tile; int x, y, plain = 0; };
TILE_ARM void pictureMix(u32 *base, const Passes (&two)[2]) {
	if (roomOthers) ringAgain(base);
	COUNT(const u32 t0 = TileHost::ticks());
	const u32 *const tiles = TileHost::tiles(); const int in = look.col - (look.frameX >> 3), cols = look.cols;
	for (int y = 0; y < look.high; ++y) {
		const int row = y + look.frameUp; const u32 *const ring = look.frame + row * 32 + in; u32 line[ColsMost] = {};
		for (const Passes &p : two) {
			const int g = y - p.y, q = p.x >> 3, r = (p.x & 7) * 4; if (!p.tile || g < 0 || g >= look.high || q >= cols || q < -cols) continue;
			const u16 *const map = p.tile->map[(g + p.tile->phase) >> 3]; const int l = (g + p.tile->phase) & 7;
			const auto at = [&](int c) -> u32 {
				if (c < 0 || c >= cols) return 0;
				const u32 v = tiles[(map[c] & 1023) * 8 + l]; const int n = p.plain - c * 8; if (n <= 0) return v;
				const u32 mine = look.tile[g * cols + c], left = n >= 8 ? ~0u : (1u << (4 * n)) - 1; return (mine & left) | (v & ~left);
			};
			const int from = std::max(0, q), to = std::min(cols, cols + q + 1); u32 before = r ? at(from - q - 1) : 0;
			for (int c = from; c < to; ++c) { const u32 a = at(c - q); line[c] |= r ? a << r | before >> (32 - r) : a; before = a; }
		}
		for (int c = 0; c < cols; ++c) put(pictureAt(base, c + in, row), line[c], ring[c]);
	}
	COUNT(const u32 t = TileHost::ticks() - t0; if (t > tileCount.mixMost) tileCount.mixMost = t);
}
TILE_ARM void flightRows(int from, int to, bool seen) {    // of the picture of the word on its way: drawn, or empty
	u32 *const base = TileHost::room(2);
	u32 strengths = 0xC0C0C0C0; asm("" : "+r"(strengths)); strengths >>= 6;      // as a constant in the code it looks like an address no program inside a waiting game may use
	for (int y = from; y < to; ++y) {
		const u32 *const w = reinterpret_cast<const u32 *>(h->mv.l->flight + (FlightTop + y) * 256);
		for (int c = 0; c < 32; ++c) { volatile u32 *const p = pictureAt(base, c, y); for (int i = 0; i < 2; ++i) { const u32 v = seen ? w[c * 2 + i] & strengths : 0; p[i] = v | ((v | v >> 1) & 0x01010101u) << 6; } }
	}
}
void turnHub() {                                           // the pressed line's word and value, each alone
	const bool deeper = h->mv.dir > 0; const TileLine &l = deeper ? h->mv.line : slotOf(sel)->what;
	memset(h->mv.l->word, 0, sizeof h->mv.l->word); memset(h->mv.l->value, 0, sizeof h->mv.l->value);
	lineRows(l, deeper ? h->mv.thin : thin, h->mv.l->word, h->mv.l->value);
	h->mv.tileFeet = TileHost::feet(deeper ? h->mv.thin : thin);
	h->mv.named = l.word == (deeper ? table->title : h->mv.box.one);
	int x; TileHost::title(deeper ? boxOf() : h->mv.box, !deeper, nullptr, x, h->mv.boxFeet); h->mv.boxX = x;
}
void turnWord() {                                          // its picture: in the letters it will have where it goes
	memset(h->mv.l->flight, 0, sizeof h->mv.l->flight); h->mv.own = look.col * 8 + look.pad;
	if (h->mv.dir > 0 && h->mv.named) { TileHost::title(boxOf(), false, h->mv.l->flight, h->mv.own, h->mv.boxFeet); h->mv.boxX = h->mv.own; }
	else memcpy(h->mv.l->flight + (Feet - h->mv.tileFeet) * 256, h->mv.l->word, std::min(24, 48 - Feet + h->mv.tileFeet) * 256);
	flightRows(0, 32, true); h->mv.hidden = 0;
	TileOver &o = h->mv.ink = TileOver{256, 0, 32, 0};
	for (int y = 0; y < 32; ++y) for (int x = 0; x < 256; ++x) if (h->mv.l->flight[(FlightTop + y) * 256 + x]) { o.left = std::min(o.left, x); o.right = std::max(o.right, x + 1); o.top = std::min(o.top, y); o.bottom = y + 1; }
}
void turnBare() {                                          // the pressed line's tile with its value alone, which goes and comes with its page
	const bool deeper = h->mv.dir > 0; const Slot &whole = deeper ? *slotOf(h->mv.sel, true) : *slotOf(sel); Slot &s = h->mv.l->bare;
	s.what = whole.what; s.what.word.clear(); s.group = whole.group; s.old = true; s.line = Written;
	memset(h->scratch, 0, sizeof h->scratch); lineRows(s.what, deeper ? h->mv.thin : thin, h->scratch, h->scratch);
	if (!lineTiles(s, whole.phase)) { empty(s); memset(h->scratch, 0, sizeof h->scratch); lineTiles(s, whole.phase); }
}
bool turnWork() {                                          // one piece. The main loop's
	const u8 have = h->mv.have; const auto done = [](u8 what) { asm volatile("" ::: "memory"); h->mv.have = h->mv.have | what; return true; };
	const auto lineOf = [](int line) { return slotOf(line) || lineMake(line, 0); };      // (one piece each)
	if (h->mv.dir) {
		if (h->mv.stays && !(have & HaveHub)) { if (h->mv.dir < 0 && !slotOf(sel)) return lineMake(sel, 0); turnHub(); return done(HaveHub); }
		if (h->mv.stays && !(have & HaveWord)) { turnWord(); return done(HaveWord); }
		if (h->mv.stays && !(have & HaveBare)) { turnBare(); return done(HaveBare); }
		if (!(have & HaveWords)) {                         // the words of both title boxes and both bars
			if (count && !slotOf(sel)) return lineOf(sel);
			h->boxed = boxNow(count ? slotOf(sel) : nullptr, false, true);
			TileHost::boxTurn(h->mv.box, h->boxed, h->mv.dir, h->mv.stays && h->mv.named); return done(HaveWords);
		}
	}
	if (!(have & HaveLines)) {
		if (self && !self->ready()) return self->work();
		if (count) for (int k = seenLo; k <= seenHi; ++k) if (!slotOf(k)) return lineMake(k, 0);
		return done(HaveLines);
	}
	if (!(have & HaveWords)) return boxMake() && done(HaveWords);
	return self && h->mv.dir && self->comes();
}
void turnOver() {                                          // it has gone: what the old page had is given back
	h->mv.over = false;
	for (Slot &s : h->slots) if (s.old) empty(s);
	for (unsigned w = 0; w < sizeof h->later / 4; ++w) if (const u32 b = h->later[w]) { h->later[w] = 0; h->taken[w] &= ~b; poolFree += __builtin_popcount(b); }
	if (h->mv.l) { empty(h->mv.l->bare); TileHost::boxRoom(false); }
	delete h->mv.l; h->mv.l = nullptr; h->mv.line = TileLine(); h->mv.box = TileBox();
}
void runScene(TileScene &out) {
	Run &r = h->run;
	if (!r.over || r.done) return;
	if (!calm()) { r.stop(); return; }
	if (!r.way) { if (++r.rest < Run::Rest) return; r.way = 1; r.rest = 0; }
	if (r.way > 0 && r.x == r.over) { if (++r.rest < Run::Rest) return; r.way = -1; }
	int by = r.over > Run::Far ? 1 : now & 1;
	if (r.way < 0) { r.speed = std::min(r.speed + 1, Run::Home); by = std::min(r.speed, (r.x + 7) / 8); }
	const int x = std::clamp(r.x + r.way * by, 0, int(r.over));
	if (x == r.x || !TileHost::moreReady(x)) return;
	r.x = x; out.changed = true;
	if (!x) { r.way = 0; r.done = true; r.redo = true; }
}
// The scene of one refresh. false: it is over, the new page stands as any other.
bool turnScene(TileScene &out) {
	const bool deeper = h->mv.dir > 0; const u8 have = h->mv.have; int t = h->mv.at + 1;
	const u8 needs = !h->mv.dir ? HaveLines | HaveWords : t < 1 ? 0 : HaveWords | (h->mv.stays ? HaveHub | HaveWord | HaveBare : 0) | (t >= (deeper && h->mv.stays ? 2 : 1) ? HaveLines : 0);
	const bool dips = sunk; if (sunk) sunk = sunk - 1;
	if ((have & needs) != needs) { --t; COUNT(++tileCount.turnWaits); }
	else if (!h->mv.dir || t >= Last) { if (!h->mv.dir) TileHost::boxGo(); h->mv.at = t; h->mv.on = false; h->mv.ends = true; built = false; dipped = false; roomStamp[roomShown] = 0; return false; }
	h->mv.at = t;
	out = h->stood; out.changed = true; out.frameRoom = roomShown;
	if (t < 1) { if (h->stood.frameY < 192) out.frameY += dips ? 2 : 0; return true; }
	const int b = ease(Span, deeper ? t - 1 : t, 10);
	h->mv.shift = h->mv.dir * b;
	if (h->mv.stays) {                                     // the tiles pass under the frame, which goes to its new place; the pressed one without its word
		const int down = h->mv.from + ease(h->mv.to - h->mv.from, t, deeper ? 6 : 9), r = roomShown ^ 1, off = h->mv.from == h->mv.to ? t - 1 : t; const bool rides = !deeper || (off >= 1 && t < 8);      // the word: into the title box, on the same dots, or behind its edge; it leaves its tile with the longest step, for from then on it has the title's letters, and together with the frame when that goes to another place. Back it rests on its tile until the page stands
		const Slot *const bare = &h->mv.l->bare; TileOver over;
		if (rides) {
			const int tile = look.mid + (deeper ? h->mv.from : h->mv.to) + h->mv.tileFeet, left = look.col * 8 + look.pad, box = h->mv.named ? h->mv.boxFeet : look.top - 5, n = std::max(0, 4 - t);
			const int feet = deeper ? tile + ease(box - tile, off, 7) : std::min(tile + (box - tile) * n * n / 16, look.mid + down + h->mv.tileFeet);      // back it goes down in the frame, not ahead of it
			const int x = !h->mv.named ? left : deeper ? left + ease(h->mv.boxX - left, off, 7) : h->mv.boxX + ease(left - h->mv.boxX, t, 3);
			TileHost::wordInk(!h->mv.named ? 0 : deeper ? std::min(8, off * 2) : std::max(0, 8 - 2 * t));
			out.wordX = x - h->mv.own; out.wordY = feet - (Feet - FlightTop);
			h->mv.hide = h->mv.named ? 0 : std::clamp(look.top - out.wordY, 0, 32);
			if (const TileOver &o = h->mv.ink; o.right > o.left) over = TileOver{out.wordX + o.left - 3, out.wordX + o.right + 3, out.wordY + o.top - 1, out.wordY + o.bottom + 1};
		}
		const int home = look.mid + h->mv.to, plain = !deeper && over.bottom > home && over.top < home + look.high ? std::clamp(over.right - look.col * 8 + Span - b, 0, look.cols * 8) : 0;      // the word comes down on its tile while that still goes: the value comes out from behind it
		const Passes two[2] = {{deeper && rides ? bare : slotOf(h->mv.sel, true), -h->mv.shift, h->mv.from - down}, {deeper ? slotOf(sel) : bare, h->mv.dir * (Span - b), h->mv.to - down, plain}};
		pictureMix(TileHost::room(r), two);
		roomStamp[r] = 0; roomShown = r; out.frameRoom = r;
		out.frameY = look.mid + down - look.frameUp; out.pointer = down;
		TileHost::boxMove(t, b, deeper && t >= 8, over);
		return true;
	}
	TileHost::boxMove(t, b, false, TileOver());
	if (count) {                                           // out of a page without lines: the frame comes with its page
		const Slot *const mine = slotOf(sel);
		if (mine->stamp != roomStamp[roomShown]) { const int r = roomShown ^ 1; pictureLine(TileHost::room(r), *mine); roomStamp[r] = mine->stamp; roomShown = r; }
		out.frameRoom = roomShown; out.frameX = h->mv.dir * (Span - b); out.frameY = look.mid + h->mv.to - look.frameUp; out.pointer = t >= 6 ? h->mv.to : 192;
	} else { out.frameX = h->stood.frameX - h->mv.dir * b; out.pointer = 192; } // into one: it goes with the old one
	return true;
}
// The way from the row and back, one refresh further: the page itself stands as always, only further to the right. false: it stands alone.
bool edgeScene(TileScene &out) {
	Edge &e = h->edge; if (!e.dir) return false;
	const int t = std::min(e.at + 1, Edge::Last), b = ease(TileScene::Gone, t, Edge::Last), row = e.dir > 0 ? b : TileScene::Gone - b;
	e.at = t; e.row = row; out.at = t; out.row = row; e.top = TileHost::rowTop(t);
	if (t == Edge::Last) { if (e.dir > 0) e.dir = 0; else e.gone = true; }
	return true;
}
} // namespace

// ------------------------------------------------------------------ a page that draws itself: the vertical blank's half, by name
#ifdef HOME_GUEST                                          // a waiting game's interrupt calls nothing through a pointer: by name, and there are two such pages, the keyboard and the large cover
#include "pages/coverPage.h"
#include "pages/writePage.h"
#define OF_COVER(to, call) to static_cast<CoverPage *>(self)->CoverPage::call
#define OF_MENU(to, call) to static_cast<WritePage *>(self)->WritePage::call
#else
#define OF_MENU(to, call) to static_cast<TileSelfMenu *>(self)->call
#define OF_COVER OF_MENU
#endif
namespace {
TileEvent selfKeys(unsigned pad, unsigned fresh, int x, int y) { switch (self->kind) { case TileSelf::Text: return static_cast<TileTextPage *>(self)->keys(pad, fresh, x, y); case TileSelf::Menu: OF_MENU(return, keys(pad, fresh, x, y)); case TileSelf::Cover: OF_COVER(return, keys(pad, fresh, x, y)); } return {}; }
const u16 *selfRow(int r) { switch (self->kind) { case TileSelf::Text: return static_cast<TileTextPage *>(self)->row(r); case TileSelf::Menu: OF_MENU(return, row(r)); case TileSelf::Cover: break; } return nullptr; }
bool selfScene(TileScene &out) {
	if (!self) return false;
	bool moved = false;
	switch (self->kind) { case TileSelf::Text: moved = static_cast<TileTextPage *>(self)->scene(); shownS = static_cast<TileTextPage *>(self)->down(); break;
	case TileSelf::Menu: OF_MENU(moved =, scene(out)); OF_MENU(shownS =, down()); break;
	case TileSelf::Cover: OF_COVER(moved =, scene(out)); shownS = 0; break; }
	return moved;
}
int liftFor(int line) {                                    // a list whose first line comes beside this line of the layer, which goes round after 256; -1: none lies there
	for (int n = 0; n < 256; ++n) if (((n * look.step - line) & 255) == 0) return n;
	return -1;
}
} // namespace
int TilePage::take() { return h ? poolTake() : -1; }
int TilePage::left() { return poolFree; }
u8 *TilePage::scratch() { return h->scratch; }
void TilePage::give(int id) {
	if (!h || (id -= poolFirst) < 0) return;
	if (h->mv.on || h->mv.ends) h->later[id >> 5] |= 1u << (id & 31); else { h->taken[id >> 5] &= ~(1u << (id & 31)); ++poolFree; }
}

// ------------------------------------------------------------------ main loop
bool TilePage::isOpen() { return stage != Shut; }
int TilePage::line() { return sel; }
int TilePage::frameRoom() { return roomShown; }
bool TilePage::stands() { return h && resting() && !boxFresh; }      // and its box is written as it stands
bool TilePage::turning() { return h && (h->mv.on || h->mv.ends || h->edge.on()); }
void TilePage::chosen(u8 *words, u8 *values) {
	memset(words, 0, 24 * 256); memset(values, 0, 24 * 256);
	if (const Slot *const s = h && count ? slotOf(sel) : nullptr) lineRows(s->what, thin, words, values);
}
bool TilePage::hasLeft() { return !h || h->edge.gone; }
#ifndef HOME_GUEST
bool TilePage::unfolds(int &top, int &high) {
	if (stage != Ready || !self || self->kind != TileSelf::Text) return false;
	static_cast<TileTextPage *>(self)->firstTile(top, high); if (top >= Bar || high <= 0) return false;
	h->edge.still = true; roomOthers = 3; return true;      // the frame's pictures are lent meanwhile
}
#endif
bool TilePage::leave() {
	if (stage != On || h->mv.on || h->mv.ends || h->edge.on() || !calm()) return false;
	if (h->mv.over) turnOver();
	const int irq = enterCriticalSection(); h->run.stop(); h->edge.at = -1; h->edge.dir = -1;
#ifndef HOME_GUEST
	h->edge.still = false;
#endif
	leaveCriticalSection(irq);
	return true;
}
bool TilePage::open(TileTable &t, const TileLook &l, int first) {
	COUNT(tileCount = TileCount(); const u32 t0 = TileHost::ticks());
	if (stage != Shut || !(h = new (std::nothrow) Held)) return false;
	table = &t; look = l; count = std::max(0, t.lines()); cycle = 1; while ((cycle * look.step) & 7) ++cycle;
	sel = std::clamp(first, 0, std::max(0, count - 1)); dirn = 1; strip = Strip(); way = Way(); way.at(sel); slip = 0; jumpWaits = 0; goWaits = -1; stepsWait = 0; nudgeAt = 0; nudgeAsked = 0; nudged = false;
	held = 0; sideHeld = 0; padWas = ~0u; h->pen = Pen(); qHead = 0; qTail = 0; roomStamp[0] = roomStamp[1] = 0; roomShown = 0; mapLo = 0; mapHi = -1; built = false; seenStamps = 0;
	boxFresh = true; lift = origin = 0; cutAt = sunk = 0; dipped = false; wants = TileDid::Nothing; early = 0;
	COUNT(mode = TileRest; for (int i = 0; i < TileModes; ++i) tileCount.aheadLeast[i] = 99);
	material();
	if ((self = t.own()) && !self->opens(look, 0)) { self = nullptr; delete h; h = nullptr; return false; }
	fit();
	roomOthers = 0; for (int i = 0; i < 2; ++i) pictureRing(TileHost::room(i));
	if (self && self->kind >= TileSelf::Menu) roomOthers = 3;
	int lo, hi; shownS = dots(std::min(way.x, layEnd())); window(shownS, lo, hi); seenLo = lo; seenHi = hi;
	stage = Ready;
	for (int k = lo; k <= hi && !self; ++k) lineMake(k, 0);
	while (self && !self->ready() && self->work()) {}
	widestFind(); boxMake();
	COUNT(tileCount.openTicks = TileHost::ticks() - t0);
	return true;
}
bool TilePage::turn(TileTable &t, int first, int dir) {
	if (stage != On || h->mv.on || h->mv.ends || h->edge.on()) return false;
	COUNT(const u32 t0 = TileHost::ticks());
	if (h->mv.over) turnOver();
	if (self && self == t.own()) return true;              // it stands already
	h->mv.holds = true;                                    // to open a page takes its time, and it comes to lie beside this one: from here on this one does not move
	const int lines = std::max(0, t.lines()), had = count;
	if (!calm() || (!had && !lines) || !TileHost::room(2)) dir = 0;
	if (dir && !h->cutsTwo) {                              // small tiles for a second page's cut rows
		if (poolFree < 2 * look.cols + 64) dir = 0; else { for (int c = 0; c < 2 * look.cols; ++c) h->cuts[1][c] = poolTake(); h->cutsTwo = true; }
	}
	TileSelf *const past = self, *const next = t.own(); int beside = 0;
	if (dir && past && (beside = liftFor(lift * look.step + shownS)) < 0) dir = 0;
	if (dir && !((h->mv.l = new (std::nothrow) Letters) && TileHost::boxRoom(true))) { delete h->mv.l; h->mv.l = nullptr; dir = 0; }
	if (past) past->leaves();
	if (next && !next->opens(look, dir ? (had ? std::min(int(sel), std::max(0, had - look.shown)) + lift : beside) * look.step : 0)) { if (h->mv.l) TileHost::boxRoom(false); delete h->mv.l; h->mv.l = nullptr; h->mv.holds = false; return false; }
	if (const Slot *const s = had ? slotOf(sel) : nullptr) h->mv.line = s->what;
	h->mv.dir = dir; h->mv.sel = sel; h->mv.thin = thin; h->mv.stays = dir && had && lines; h->mv.from = had ? h->stood.pointer : 0; h->mv.box = h->boxed; h->mv.at = -1; h->mv.have = 0; h->mv.shift = 0;
	h->mv.named = h->mv.oldLaid = h->mv.newLaid = h->mv.trimmed = false; h->mv.hide = h->mv.hidden = 0; h->mv.lo = mapLo; h->mv.hi = mapHi;
	const int irq = enterCriticalSection();                // from here on the page that stood is a picture
	h->mv.was = viewNow(); h->mv.was.old = true;
	for (Slot &s : h->slots) if (s.line >= 0) { const int k = strip.placeOf(s.line); if (k >= seenLo && k <= seenHi && strip.lineOf(k) == s.line) { s.old = true; s.stale = false; } else s.line = -1; }
	if (past) roomShown = h->stood.frameRoom;
	h->mv.on = true; h->mv.holds = false; self = next;
	leaveCriticalSection(irq);
	for (Slot &s : h->slots) if (s.line == -1) empty(s);
	if (past) past->closes();
	if (next && next->kind >= TileSelf::Menu) { roomOthers = 3; roomStamp[0] = roomStamp[1] = 0; }
	const int lay = had ? std::min(int(sel), std::max(0, had - look.shown)) + lift : past ? beside : lift;
	table = &t; count = lines; sel = std::clamp(first, 0, std::max(0, count - 1)); dirn = 1; strip = Strip(); way = Way(); way.at(sel);
	slip = 0; jumpWaits = 0; goWaits = -1; stepsWait = 0; nudgeAt = 0; nudgeAsked = 0; nudged = false; held = 0; sideHeld = 0; h->pen = Pen(); wants = TileDid::Nothing; early = 0; qTail = qHead; seenStamps = 0;
	const int now = std::min(int(sel), std::max(0, count - look.shown));
	if (dir) { lift = lay - now; origin += dir * Apart; cutAt ^= 1; mapLo = 0; mapHi = -1; }      // so many lines higher or lower that one scroll is right for both
	else lift = 0;
	h->mv.to = count ? (sel - now) * look.step : 0;
	int lo, hi; shownS = dots(std::min(way.x, layEnd())); window(shownS, lo, hi); seenLo = lo; seenHi = hi;
	h->boxed = TileBox(); boxFresh = true; { const int irq = enterCriticalSection(); h->run = Run(); leaveCriticalSection(irq); }
	fit(); widestFind();
	for (int i = 0; i < 6 && !((h->mv.have & HaveLines) && (h->mv.have & HaveWords)) && turnWork(); ++i) {}
	COUNT(++tileCount.turns; const u32 took = TileHost::ticks() - t0; if (took > tileCount.turnMost) tileCount.turnMost = took);
	return true;
}
void TilePage::show(bool fromRow, unsigned keys) { if (stage == Ready) { h->edge.dir = fromRow; h->edge.at = fromRow ? 0 : -1; early = keys; stage = On; } }      // the row has stood as it is long enough: the first scene is the first step
TileEvent TilePage::pass(u32 most) {
	TileEvent e;
	if (stage != On) return e;
	const u32 from = TileHost::ticks();
	if (h->mv.over) turnOver();
	for (int n = 0; n < 5 && (h->mv.on ? turnWork() : work()); ++n) if (TileHost::ticks() - from > most) break;
	if (qTail != qHead) { e = h->queue[qTail]; qTail = (qTail + 1) & 7; }
	return e;
}
void TilePage::again(int line) { if (h) for (Slot &s : h->slots) if (s.line >= 0 && !s.old && (line < 0 || s.line == line)) s.stale = true; }
void TilePage::go(int line) {
	if (!count) return;
	const int irq = enterCriticalSection();
	line = std::clamp(line, 0, count - 1);
	if (strip.cut() || h->pen.drags) goWaits = line; else if (line != sel) leap(line);
	leaveCriticalSection(irq);
}
void TilePage::close() { const int irq = enterCriticalSection(); stage = Shut; leaveCriticalSection(irq); if (self) self->closes(); self = nullptr; if (h) delete h->mv.l; delete h; h = nullptr; table = nullptr; }

// ------------------------------------------------------------------ vertical blank
unsigned TilePage::keys(unsigned pad, int penX, int penY) {
	if (stage == Shut) return pad;
	if (h->mv.on || h->mv.ends || h->mv.holds || h->edge.on()) { if (const unsigned now = pad & ~padWas & ~KEY_TOUCH) early = now; padWas = pad; return 0; }     // while one page goes: the last key counts afterwards
	pad |= early; padWas &= ~early; early = 0;
	const unsigned down = pad & ~padWas; padWas = pad;
	if (stage != On) return 0;
	if (down) h->run.stop();
	if (self) { if (const TileEvent e = selfKeys(pad, down, penX, penY); e.did != TileDid::Nothing) say(e); return 0; }
	const auto tell = [](TileDid did, unsigned k = 0) { TileEvent e; e.did = did; e.line = sel; e.keys = k; say(e); };
	const auto deliver = [&] {                             // A, B and the others are told when the list has come to rest: what they open begins from there
		if (wants == TileDid::Nothing || !calm()) return;
		if (wants == TileDid::Press) if (const Slot *const s = slotOf(sel); s && !s->what.pale && !s->what.does.empty()) sunk = 4;
		tell(wants, wantsKeys); wants = TileDid::Nothing;
	};
	if (const unsigned other = down & (KEY_X | KEY_Y | KEY_START | KEY_SELECT)) { wants = TileDid::Key; wantsKeys = other; }
	if (count && (down & KEY_A)) { wants = TileDid::Press; wantsKeys = 0; }
	if (down & KEY_B) { wants = TileDid::Back; wantsKeys = 0; }
	if (!count) { deliver(); return 0; }                   // a message: nothing to walk through
	const bool waits = wants != TileDid::Nothing;
	if (waits) { held = 0; sideHeld = -1; }
	else if (table->jumps && (down & (KEY_L | KEY_R))) jump(down & KEY_R ? 1 : -1);
	const int up = h->pen.drags || waits ? 0 : (pad & KEY_DOWN ? 1 : 0) - (pad & KEY_UP ? 1 : 0);      // the pen has the list
	if (waits) {}
	else if (down & (KEY_UP | KEY_DOWN)) { held = 0; next = 18; per = 6; COUNT(mode = TileRest); if (up) step(up, true); }
	else if (up) {                                         // ten a second for the first second, then twenty
		held = held + 1;
		if (held == next && std::abs(strip.placeOf(sel) * Whole - way.x) > 3 * Whole) ++next;     // the list has been held up: the key does not run away from it
		else if (held == next) { per = held < 18 + 60 ? 6 : 3; next += per; COUNT(mode = per == 6 ? TileTen : TileTwenty); step(up, false); }
	} else held = 0;
	const int side = waits ? 0 : (pad & KEY_RIGHT ? 1 : 0) - (pad & KEY_LEFT ? 1 : 0);
	if (down & (KEY_LEFT | KEY_RIGHT)) sideHeld = 0;
	else if (side) { if (++sideHeld == 24) sideHeld = 18; } else sideHeld = -1;
	if (side && (sideHeld == 0 || sideHeld == 18)) tell(side > 0 ? TileDid::More : TileDid::Less);

	if ((pad & KEY_TOUCH) && (h->pen.down || (down & KEY_TOUCH))) {
		if (!h->pen.down) { h->pen.down = true; h->pen.drags = false; h->pen.x = penX; h->pen.from = h->pen.y = penY; h->pen.n = 0; for (int &v : h->pen.last) v = 0; }
		else {
			if (!h->pen.drags && std::abs(penY - h->pen.from) > 3 && h->pen.from >= look.top && h->pen.from < Bar && !strip.cut() && count > 1) {
				h->pen.drags = true; h->pen.from = penY;
				const int lay = std::min(way.x, layEnd()); slip += way.x - lay; way.x = h->pen.at = lay; way.v = 0; COUNT(++tileCount.drags);
			}
			h->pen.last[h->pen.n++ & 3] = penY - h->pen.y; h->pen.x = penX; h->pen.y = penY;
		}
	} else if (h->pen.down) {
		h->pen.down = false;
		if (h->pen.drags) {                                   // let go: it runs on a little and comes to rest on a line
			const int speed = -(h->pen.last[0] + h->pen.last[1] + h->pen.last[2] + h->pen.last[3]) * Whole / look.step / 4, end = layEnd() / Whole;
			const int to = std::clamp(over(way.x + speed * 8 + Whole / 2, Whole), 0, end);
			if (to != sel) stepTo(to, to > sel ? 1 : -1);
			way.v = std::clamp(speed, -Way::Fast, Way::Fast); way.sent = to * Whole; way.wide = One;
		} else {
			const int lay = dots(std::min(way.x, layEnd())), y = h->pen.from - look.mid + lay, k = over(y, look.step), line = strip.lineOf(k);
			const bool on = h->pen.from >= look.top && h->pen.from < Bar && y - k * look.step < look.high && k >= strip.first() && k < strip.end() && h->pen.x >= look.col * 8 && h->pen.x < (look.col + look.cols) * 8;
			if (!on) { TileEvent e; e.did = TileDid::Pen; e.line = sel; e.x = h->pen.x; e.y = h->pen.from; say(e); }
			else if (line == sel) { wants = TileDid::Press; wantsKeys = 0; }
			else if (strip.cut()) goWaits = line;
			else stepTo(line, line > sel ? 1 : -1);
		}
		h->pen.drags = false;
	}
	deliver();
	return 0;
}
int TilePage::beside(bool goes) { const Turn &m = h->mv; return !m.on ? goes ? Away : 0 : goes ? -m.shift : m.dir ? m.dir * Span - m.shift : Span; }
bool TilePage::scene(TileScene &out) {
	now = now + 1;
	if (stage != On) return false;
	COUNT(const u32 t0 = TileHost::ticks(); static u32 last = 0;
		{ const u32 past = built && last ? (t0 - last + 280095) / 560190 : 1; ++tileCount.refreshes[mode]; if (past > 1) tileCount.missed[mode] += past - 1; last = t0; })
	if (h->mv.on && turnScene(out)) return true;
	if (h->mv.holds && !h->mv.on && built) { out = h->stood; out.changed = false; return true; }
	out.frameX = 0; out.wordY = 192; out.row = TileScene::Gone; out.at = 0;
	const bool way_ = edgeScene(out);
	if (!count) { out.frameY = 192; out.frameRoom = 0; out.pointer = 192; out.changed = selfScene(out) || !built; h->stood = out; built = true; out.changed |= way_; if (!way_) runScene(out); return true; }
	const bool run = runs();
	if (h->pen.drags) stepsWait = 0;
	else if (!strip.cut()) {
		if (stepsWait) { const int d = stepsWait > 0 ? 1 : -1; stepsWait -= d; step(d, true); }
		else if (const int d = jumpWaits, g = goWaits; d || g >= 0) { jumpWaits = 0; goWaits = -1; if (d) jump(d); else if (g != sel) leap(g); }
	}
	const Way kept = way; const int slipWas = slip; const u8 nudgeWas = nudgeAt; const s8 nudgeWayWas = nudgeWay, asked = nudgeAsked;
	const auto place = [&](int &s, int &lo, int &hi, bool &whole) {
		s = dots(std::min(way.x, layEnd())) + (nudgeAt ? nudges[nudgeAt - 1] * nudgeWay : 0); window(s, lo, hi);
		whole = true; for (int k = lo; k <= hi; ++k) whole &= slotOf(strip.lineOf(k)) != nullptr;
	};
	bool moved = true, whole, landed = false; int s, lo, hi;
	if (h->pen.drags) {                                       // the list hangs on the pen, and gives a little at its ends
		const int to = h->pen.at + (h->pen.from - h->pen.y) * Whole / look.step, end = layEnd(), give = Bump * Whole / look.step;
		way.x = to < 0 ? std::max(to / 4, -give) : to > end ? end + std::min((to - end) / 4, give) : to; way.v = 0;
		way.x = std::clamp(way.x, kept.x - 2 * Whole, kept.x + 2 * Whole);     // not further than lines are written
		moved = way.x != kept.x;
		if (const int near = std::clamp(over(way.x + Whole / 2, Whole), 0, end / Whole); near != sel) stepTo(near, near > sel ? 1 : -1);
	} else moved = way.tick(strip.placeOf(sel) * Whole, run, per);
	if (slip) { slip -= slip / 4 + (slip > 0 ? 1 : -1) * std::min(std::abs(slip), 2 * One); if (std::abs(slip) < One) slip = 0; moved = true; }
	if (asked) { nudgeAt = 1; nudgeWay = asked; nudgeAsked = 0; moved = true; }
	else if (nudgeAt) { if (wants != TileDid::Nothing) nudgeAt = std::max<u8>(nudgeAt, 4); if (++nudgeAt > sizeof nudges) nudgeAt = 0; moved = true; }
	place(s, lo, hi, whole);
	if (!whole && built) {                                 // it stands until the line is there
		COUNT(static u32 stood = 0; ++tileCount.waits[mode]; if (now != stood + 1) ++tileCount.waitsBegun[mode]; stood = now);
		dirn = lo < seenLo ? -1 : hi > seenHi ? 1 : dirn;
		way = kept; slip = slipWas; nudgeAt = nudgeWas; nudgeWay = nudgeWayWas; nudgeAsked = asked; moved = false; place(s, lo, hi, whole);
	}
	const bool dips = sunk && calm(); sunk = dips ? sunk - 1 : 0;      // a line that goes on does not sink
	if (moved) {
		COUNT(++tileCount.moved[mode]; { u32 n = 0; for (int k = dirn > 0 ? hi + 1 : lo - 1; n < 9 && k >= strip.first() && k < strip.end() && slotOf(strip.lineOf(k)); k += dirn) ++n; if ((dirn > 0 ? hi + 1 < strip.end() : lo > strip.first()) && n < tileCount.aheadLeast[mode]) tileCount.aheadLeast[mode] = n; });
	} else if (strip.cut() && !way.v && way.x == strip.placeOf(sel) * Whole) {
		const int by = strip.lineOf(strip.placeOf(sel)) - strip.placeOf(sel);
		settle(); lo += by; hi += by; s += by * look.step; landed = true;      // the same picture, elsewhere on the layer
	}
	COUNT(else if (!held && !way.v) mode = TileRest);
	u32 stampsNow = 0;
	for (int k = lo; k <= hi; ++k) if (Slot *const t = slotOf(strip.lineOf(k))) { t->used = now; stampsNow = stampsNow * 31 + t->stamp; }
	// The frame: at the first place, and below it once the list stands at its end. Its tile shows the line it is nearest to.
	const int lay = std::min(way.x, layEnd()), below = way.x - lay + slip, near = std::clamp(over(lay + below + Whole / 2, Whole), strip.first(), strip.end() - 1);
	Slot *const mine = slotOf(strip.lineOf(near)); bool other = false;
	if (mine && mine->stamp != roomStamp[roomShown]) {
		const int r = roomShown ^ 1;
		if (roomStamp[r] != mine->stamp) { pictureLine(TileHost::room(r), *mine); roomStamp[r] = mine->stamp; }
		roomShown = r; other = true;
	}
	if (mine) mine->used = now;
	out.changed = !built || moved || landed || s != shownS || other || stampsNow != seenStamps || dips != dipped;
	out.frameY = look.mid + dots(below) - look.frameUp; out.frameRoom = roomShown; out.pointer = dots(below);
	h->stood = out; if (dips) out.frameY += 2; dipped = dips;
	seenStamps = stampsNow; shownS = s; seenLo = lo; seenHi = hi; built = true;
	if (way_) out.changed = true; else runScene(out);
	COUNT(const u32 t = TileHost::ticks() - t0; tileCount.sceneTicks[mode] += t; if (t > tileCount.sceneMost[mode]) tileCount.sceneMost[mode] = t);
	return true;
}
namespace {
// A column of the layer, which is 64 wide: two maps of 32 x 32 side by side. (volatile: else the loops become memset() and memcpy(), whose uneven ends are bytes, and
// video memory takes no bytes)
TILE_IN vu16 &cell(vu16 *map, int r, int c) { return map[(r & 31) * 32 + (c & 31) + (c & 32) * 32]; }
TILE_ARM void rowsClear(int origin, int from, int to, int first = 0, int cols = look.cols) {
	vu16 *const map = TileHost::map(); const int col = look.col + origin;
	for (int r = from; r <= to; ++r) for (int c = first; c < first + cols; ++c) cell(map, r, col + c) = 0;
}
TILE_ARM void rowsLay(const View &v, int &mapLo, int &mapHi) {     // mapLo .. mapHi: the rows it has, before and after
	const int down = v.s + v.lift * look.step - look.mid, lo = (v.top + down) >> 3, hi = (Bar - 1 + down) >> 3, cols = look.cols, step = look.step, col = look.col + v.origin; const u16 colours = TileHost::colours();
	vu16 *const map = TileHost::map(); u32 *const tiles = TileHost::tiles();
	for (int r = mapLo; r <= mapHi; ++r) if (((r - lo) & 31) > hi - lo) rowsClear(v.origin, r, r);
	int joins = 0, k = over(lo * 8, step);                            // the tile this row belongs to, or the last one before it, counted from the layer's first line
	const auto lineAt = [&](int p) -> const Slot * { p -= v.lift; if (p < v.strip.first() || p >= v.strip.end(v.count)) return nullptr; const int line = v.strip.lineOf(p); return line == v.except ? nullptr : line == v.bareLine ? v.bare : slotOf(line, v.old); };
	for (int r = lo; r <= hi; ++r) {
		while ((k + 1) * step <= r * 8) ++k;
		const bool ends = r * 8 < k * step + look.high, begins = (k + 1) * step < r * 8 + 8;
		const Slot *const up = ends ? lineAt(k) : nullptr, *const next = begins ? lineAt(k + 1) : nullptr;
		const u16 *const a = up ? up->map[r - ((k * step) >> 3)] : nullptr, *const b = next ? next->map[0] : nullptr;
		const u16 *const from = a && b ? h->joint[(k * step) & 7] : a ? a : b;
		const int above = r == lo ? (v.top + down) & 7 : 0, below = r == hi ? 7 - ((Bar + down - 1) & 7) : 0;
		if (!from) for (int c = 0; c < cols; ++c) cell(map, r, col + c) = 0;
		else if (a && b && (up->below || next->above) && v.joins) {       // letters in the row two tiles share
			const u16 *const ids = h->joins[joins++ % Joins];
			for (int c = 0; c < cols; ++c) {
				const u32 *const one = tiles + (a[c] & 1023) * 8, *const two = tiles + (b[c] & 1023) * 8; u32 *const dst = tiles + ids[c] * 8;
				for (int l = 0; l < 8; ++l) dst[l] = l < above || l >= 8 - below ? 0 : one[l] | two[l];
				cell(map, r, col + c) = ids[c] | colours;
			}
		} else if (!above && !below) for (int c = 0; c < cols; ++c) cell(map, r, col + c) = from[c];
		else {                                             // the rows cut at the title box and at the bar
			const u16 *const ids = h->cuts[v.cut] + (above ? 0 : cols);
			for (int c = 0; c < cols; ++c) {
				const u32 *src = tiles + (from[c] & 1023) * 8; u32 *dst = tiles + ids[c] * 8;
				for (int l = 0; l < 8; ++l) dst[l] = l < above || l >= 8 - below ? 0 : src[l];
				cell(map, r, col + c) = u16(ids[c]) | colours;
			}
		}
	}
	mapLo = lo; mapHi = hi;
}
TILE_ARM void selfLay(const View &v, int &mapLo, int &mapHi) {     // the same for a page that draws itself
	const int down = v.s + v.lift * look.step - look.mid, lo = (v.top + down) >> 3, hi = (Bar - 1 + down) >> 3, cols = look.cols, col = look.col + v.origin; const u16 colours = TileHost::colours();
	vu16 *const map = TileHost::map(); u32 *const tiles = TileHost::tiles();
	const int side = v.side;
	for (int r = mapLo; r <= mapHi; ++r) if (((r - lo) & 31) > hi - lo) rowsClear(v.origin, r, r, -side, cols + 2 * side);
	for (int r = lo; r <= hi; ++r) {
		const u16 *const from = selfRow(r), *const ids = h->cuts[v.cut] + (r == lo ? 0 : cols);
		const int above = r == lo ? (v.top + down) & 7 : 0, below = r == hi ? 7 - ((Bar + down - 1) & 7) : 0;
		if (!from) rowsClear(v.origin, r, r, -side, cols + 2 * side);
		else if (side || (!above && !below)) for (int c = -side; c < cols + side; ++c) cell(map, r, col + c) = from[c + side];
		else for (int c = 0; c < cols; ++c) {
			const u32 *src = tiles + (from[c] & 1023) * 8; u32 *dst = tiles + ids[c] * 8;
			for (int l = 0; l < 8; ++l) dst[l] = l < above || l >= 8 - below ? 0 : src[l];
			cell(map, r, col + c) = u16(ids[c]) | colours;
		}
	}
	mapLo = lo; mapHi = hi;
}
} // namespace
void TilePage::blank() {
	if (stage != On || !built) return;
	COUNT(const u32 t0 = TileHost::ticks());
	View v = viewNow(); const int down = shownS + lift * look.step - look.mid;
	if (h->mv.on) {
		const int t = h->mv.at, deeper = h->mv.dir > 0;
		if (t >= 1) {
			if (!h->mv.oldLaid) {                             // the pressed line's word is on its way now, and the letters of shared rows are the new page's
				if (h->mv.was.count && h->mv.hi >= h->mv.lo) { h->mv.was.except = -1; if (deeper && h->mv.stays) { h->mv.was.bareLine = h->mv.sel; h->mv.was.bare = &h->mv.l->bare; } h->mv.was.joins = false; rowsLay(h->mv.was, h->mv.lo, h->mv.hi); }
				h->mv.oldLaid = true;
			}
			if (!h->mv.trimmed && std::abs(h->mv.shift) >= Round * 8) {      // the layer is 512 wide and goes round: what has left on one side would come in again on the other, or lie where a wider page begins
				const int side = h->mv.was.side, first = deeper ? -side : std::min<int>(look.cols, 32 - Round - look.col), last = deeper ? Round - look.col : look.cols + side;
				rowsClear(h->mv.was.origin, h->mv.lo, h->mv.hi, first, last - first); h->mv.trimmed = true;
			}
			if (!h->mv.newLaid && (h->mv.have & HaveLines) && t >= (deeper ? 2 : 1)) { if (count) { v.except = -1; if (!deeper && h->mv.stays) { v.bareLine = sel; v.bare = &h->mv.l->bare; } rowsLay(v, mapLo, mapHi); } else if (self) selfLay(v, mapLo, mapHi); h->mv.newLaid = true; }
			TileHost::scroll(h->mv.was.origin * 8 + h->mv.shift, h->mv.was.s + h->mv.was.lift * look.step - look.mid);
			if (h->mv.hide != h->mv.hidden) { if (h->mv.hide > h->mv.hidden) flightRows(h->mv.hidden, h->mv.hide, false); else flightRows(h->mv.hide, h->mv.hidden, true); h->mv.hidden = h->mv.hide; }
		}
	} else {
		if (h->edge.row < TileScene::Gone) { v.except = sel; v.top = h->edge.top; }      // the pressed key is this line's tile
		if (h->mv.ends && (h->mv.dir || h->mv.was.side)) rowsClear(h->mv.was.origin, h->mv.lo, h->mv.hi, -h->mv.was.side, look.cols + 2 * h->mv.was.side);
		if (count) rowsLay(v, mapLo, mapHi); else if (self) selfLay(v, mapLo, mapHi); else { rowsClear(origin, mapLo, mapHi); mapLo = 0; mapHi = -1; }
#ifndef HOME_GUEST
		if (h->edge.still) TileHost::scroll(origin * 8, down); else
#endif
		TileHost::scroll(origin * 8 - std::min(TileScene::Gone - h->edge.row, 512 - (look.col + look.cols + v.side) * 8), down);      // the layer goes round: further out its last columns would come in on the left
		if (h->mv.ends) { h->mv.ends = false; h->mv.over = true; }
		if (h->run.x != h->run.seen) { if (h->run.x) TileHost::moreShow(h->run.x); h->run.seen = h->run.x; }
	}
	COUNT(const u32 t = TileHost::ticks() - t0; tileCount.blankTicks[mode] += t; if (t > tileCount.blankMost[mode]) tileCount.blankMost[mode] = t);
}
#endif
