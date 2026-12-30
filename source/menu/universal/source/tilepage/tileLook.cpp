// A theme's material for the wide tiles (tileLook.h). The rule, as tried on 60 themes (lanes/NUI-M/upright/rule, tilelook/rule2.py is the same dot for dot):
// 1 title box: one run of lines goes, where the line before it and the line after it fit best; 30 calm ones stay for two lines of words.
// 2 tile and frame: the same lines go out of both, in one run or two; then both go on with columns of their own middle.
// 3 letters: the theme's own colour if it is clear on the tile, else plain white or black; the tile and they together take 15 colours at most.
// 4 where the shorter box would uncover something on the wallpaper: today's whole box and three tiles.
// Whatever is decided is decided in whole numbers, so that a desk and the console say the same; only how clear a colour is needs more.
#ifdef WIDE_TILES
#include "tileLook.h"
#include "tileLookOwn.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <new>
#ifdef __arm__
#define LOOK_ARM __attribute__((target("arm"), optimize("O2"), noinline))
#else
#define LOOK_ARM
#endif
namespace {
constexpr int Bar = TilePage::Bar, W = 208, X = 24, Word = 15, Calm = 30, Out = 8, Most = 316, Field = 104, GW = 264, GH = 158;
constexpr u8 lut[32] = {0, 8, 16, 24, 32, 40, 48, 56, 65, 73, 81, 89, 97, 105, 113, 121, 130, 138, 146, 154, 162, 170, 178, 186, 195, 203, 211, 219, 227, 235, 243, 251};
inline int part(u16 c, int k) { return c >> (5 * k) & 31; }
inline bool boxAt(const TileKept &k, int y, int x) { const int f = y < TileKept::Rows ? k.rowFrom[y] : 255; return f < TileKept::Rows && (k.outline[f][x >> 5] >> (x & 31) & 1); }
inline int near(u16 a, u16 b) { const int x = part(a, 0) - part(b, 0), y = part(a, 1) - part(b, 1), z = part(a, 2) - part(b, 2); return 2 * x * x + 4 * y * y + z * z; }
inline int dist(u16 a, u16 b) { int d = 0; for (int k = 0; k < 3; ++k) d += std::abs(lut[part(a, k)] - lut[part(b, k)]); return d; }

struct Colour { int v[3]; };                                               // in halves of 0 .. 255: a middle value can lie between two
inline Colour of(u16 c) { return {{2 * lut[part(c, 0)], 2 * lut[part(c, 1)], 2 * lut[part(c, 2)]}}; }

void ground(const TileKept &k, u16 *to) {                                  // the wallpaper as it stands behind the short box
	for (int y = 0; y < k.wallRows; ++y) for (int x = 0; x < 256; ++x) to[y * 256 + x] = to[y * 256 + k.wallFrom];
	if (k.paper) for (int y = k.paperFrom - 1; y > k.boxEnd - 12; --y) memcpy(to + y * 256, to + (y + k.paper) * 256, 512);
}
struct __attribute__((may_alias)) Eight { u32 w[8]; };                    // moved in one go
typedef u32 __attribute__((may_alias)) Two; typedef u16 __attribute__((may_alias)) One;
// One line of the box, 256 dots, beside it the wallpaper (paper, which may be `is` itself). o: where the box is; box: its line in today's picture; dark: what its black dots become, where the theme has it so
LOOK_ARM void boxLine(const TileKept &k, const u32 *o, const Eight *paper, const u16 *box_, u16 dark, Eight *is) {
	static const u32 mask[4] = {0, 0xFFFF, 0xFFFF0000, 0xFFFFFFFF}; const Eight *box = reinterpret_cast<const Eight *>(box_); u32 seen = 0x7FFF7FFF, made = seen;      // two dots, and what they became: the next two are mostly the same
	for (int i = 0; i < 8; ++i, is += 2, paper += 2, box += 2) {
		const u32 m = o[i]; Two *const q = reinterpret_cast<Two *>(is);
		if (m == 0xFFFFFFFF) is[0] = box[0], is[1] = box[1];
		else {
			is[0] = paper[0]; is[1] = paper[1]; if (!m) continue;
			const Two *const c = reinterpret_cast<const Two *>(box); for (int n = 0; n < 16; ++n) if (const u32 g = mask[m >> (2 * n) & 3]) q[n] = (q[n] & ~g) | (c[n] & g);
		}
		if (k.darkRow) for (int n = 0; n < 16; ++n) {                      // dark is a dot whose three parts are all below 9
			const u32 v = q[n], in = mask[m >> (2 * n) & 3]; if (v == seen && in == 0xFFFFFFFF) { q[n] = made; continue; }
			const u32 h = v & 0x42104210; if (h & 0xFFFF && h >> 16) continue;      // both have a part of 16 or more
			const u32 a = ((v & 0x7C1F7C1F) + 0x5C175C17) & 0x80208020, b = ((v & 0x03E003E0) + 0x02E002E0) & 0x04000400, light = (a >> 5 | a >> 15 | b >> 10) & 0x00010001;
			const u32 g = (light ^ 0x00010001) * 0xFFFF & in; q[n] = (v & ~g) | (dark * 0x00010001u & g); if (in == 0xFFFFFFFF) seen = v, made = q[n];
		}
	}
}
// to: the wallpaper; box: the first lines of the picture with today's box
void shortBox(const TileKept &k, u16 *to, const u16 *box) {
	for (int y = 0; y < TileKept::Rows; ++y) if (const int f = k.rowFrom[y]; f < TileKept::Rows) { Eight *const line = reinterpret_cast<Eight *>(to + y * 256); boxLine(k, k.outline[f], line, box + f * 256, k.darkRow ? box[(k.darkRow + (y & 1)) * 256 + k.darkFrom] : 0, line); }
}
// The pointer painted on the box: each half of the edge goes on with the column beside it, along the straight line between them. was: the wallpaper alone, shutLow lines of it from line 0
template <class Was> void shut(const TileKept &k, u16 *to, Was was) {
	const int a = k.shutFrom, z = k.shutTo, ea = k.shutLeft, ez = k.shutRight;
	for (int x = a + 1; x < z; ++x) {
		const int n = 2 * ((ez - ea) * (x - a) + ea * (z - a)), d = 2 * (z - a); int e = n / d; const int rest = n % d; if (rest > z - a || (rest == z - a && (e & 1))) ++e;
		const int c = x - a <= z - x ? a : z, ec = c == a ? ea : ez;
		for (int y = std::min(ea, ez) - 8; y <= e; ++y) if (y >= 0 && y - e + ec >= 0) to[y * 256 + x] = to[(y - e + ec) * 256 + c];
		for (int y = e + 1; y <= k.shutLow; ++y) to[y * 256 + x] = was(y, x);
	}
}

struct Lab { double l, a, b; };
struct Room {
	u16 wall[256 * 192], box[256 * 192];
	union { u8 grid[GH * GW]; u32 apart[Field * Field]; } u;               // the box's outline; how far two lines of tile and frame are apart
	u8 t[Field][64], f[Field][64];                                         // tile and frame in one field, as they lie on each other today
	u8 tile[32][256], ring[40][256];                                       // both made wide
	u8 none[2048];                                                         // a theme without a tile
	int seen[192][8];                                                      // how rough the wallpaper is, line by line in eight strips
	int step[2][16][16];                                                   // how far two colours of the tile, of the frame are apart, in halves; clear against drawn counts as well
	struct { double wall, tile; Lab lab; } far[120];
	alignas(8) u8 maker[4096];
};

// ------------------------------------------------------------------ how clear
double light(const Colour &c, double toe) {                                // toe: the two formulas differ there
	static const double share[2][3] = {{.2126, .7152, .0722}, {.2126729, .7151522, .0721750}}; double y = 0;
	for (int k = 0; k < 3; ++k) { const double v = c.v[k] / 510.; y += share[toe == 0][k] * (toe == 0 ? pow(v, 2.4) : v <= toe ? v / 12.92 : pow((v + .055) / 1.055, 2.4)); }
	return y;
}
double contrast(const Colour &a, const Colour &b) { const double x = light(a, .03928), y = light(b, .03928); return (std::max(x, y) + .05) / (std::min(x, y) + .05); }
double clear(const Colour &letter, const Colour &ground) {                 // APCA, 0 .. 106; 60 is easy to read
	const auto y = [](const Colour &c) { const double v = light(c, 0); return v < .022 ? v + pow(.022 - v, 1.414) : v; };
	const double t = y(letter), b = y(ground), s = (b > t ? pow(b, .56) - pow(t, .57) : pow(b, .65) - pow(t, .62)) * 1.14;
	return std::abs(s) < .1 ? 0 : 100 * (std::abs(s) - .027);
}
Lab lab(const Colour &c) {
	double r[3]; for (int k = 0; k < 3; ++k) { const double v = c.v[k] / 510.; r[k] = v <= .04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4); }
	const auto f = [](double x) { return x > .008856 ? cbrt(x) : 7.787 * x + 16 / 116.; };
	const double x = f((r[0] * .4124 + r[1] * .3576 + r[2] * .1805) / .9505), y = f(r[0] * .2126 + r[1] * .7152 + r[2] * .0722), z = f((r[0] * .0193 + r[1] * .1192 + r[2] * .9505) / 1.089);
	return {116 * y - 16, 500 * (x - y), 200 * (y - z)};
}
double apart(const Lab &a, const Lab &b) { return sqrt((a.l - b.l) * (a.l - b.l) + (a.a - b.a) * (a.a - b.a) + (a.b - b.b) * (a.b - b.b)); }

// ------------------------------------------------------------------ colours counted
template <int N> struct Count {                                            // in the order they are first met; a colour beyond N is rare and left out
	u16 c[N]; u32 n[N]; int many = 0; u32 all = 0; int last = 0;
	void add(u16 v) {
		v &= 0x7FFF; ++all;
		if (last < many && c[last] == v) { ++n[last]; return; }
		for (int i = 0; i < many; ++i) if (c[i] == v) { ++n[i]; last = i; return; }
		if (many < N) { c[many] = v; n[many] = 1; last = many++; }
	}
	int top() const { int b = 0; for (int i = 1; i < many; ++i) if (n[i] > n[b]) b = i; return b; }
	template <class F> void most(int perHundred, F f) const {              // those with so large a share, else the commonest
		bool any = false; for (int i = 0; i < many; ++i) if (u64(n[i]) * 100 >= u64(all) * perHundred) { f(c[i]); any = true; }
		if (!any && many) f(c[top()]);
	}
};
struct Middle {                                                            // the middle value of each part
	u32 n[3][32] = {}, all = 0;
	void add(u16 c) { ++all; for (int k = 0; k < 3; ++k) ++n[k][part(c, k)]; }
	Colour is() const {
		Colour o = {};
		for (int k = 0; k < 3 && all; ++k) for (const u32 want : {(all - 1) / 2, all / 2}) { u32 sum = 0; int i = 0; while ((sum += n[k][i]) <= want) ++i; o.v[k] += lut[i]; }
		return o;
	}
};

struct Maker {
	TileTheme th; TileKept &o; Room &r;
	bool framed = false, has = false, full = false, small = false, closed = false, open = false, plate = false, line = false, dim = false, seamBad = false;
	int tileTop = 0, y0 = 0, y1 = 80, calmA = 0, calmB = 0, d = 0, seamY = 0, end = 0, TOP = 0, MID = 0, TH = 0, STEP = 0, n = 4;
	int at = 0, rows[64], high = 0, word = 0, ringRows[80], ringHigh = 0, up = 0;
	int x0 = 0, x1 = 0, more = 0, s = 31, p = 1, tout = 0, fout = 0, shortBy = 0, pad = 13, tileWide = 0, ringWide = 0;
	u16 tc[16], fc[16], ringColour = 0; Colour face, ink, on; bool hasOn = false; Colour inks[4]; int inkCount = 0; Colour under[16]; int underCount = 0;

	Maker(const TileTheme &theme, TileKept &to, Room &room) : th(theme), o(to), r(room) {
		if (!th.tile || !th.tileColours) { memset(r.none, 0, sizeof r.none); th.tile = r.none; }
		for (int i = 0; i < 16; ++i) { tc[i] = theme.tileColours ? theme.tileColours[i] & 0x7FFF : 0; fc[i] = theme.frameColours ? theme.frameColours[i] & 0x7FFF : 0; }
		inks[inkCount++] = of(theme.inks[0] >= 0 ? theme.inks[0] & 0x7FFF : 0x2108);
		for (int i = 1; i < 4; ++i) if (theme.inks[i] >= 0) inks[inkCount++] = of(theme.inks[i] & 0x7FFF);
	}
	static int dot(const u8 *p, int wide, int x, int y) { return p[(y * wide + x) >> 1] >> (x & 1 ? 4 : 0) & 15; }
	bool frameAt(int x, int y) const { return th.frame && y >= 0 && y < th.frameHigh && y < 80 && dot(th.frame, 32, x < 32 ? x : 63 - x, y); }

	Colour pick(const Colour *on, int many) const {                        // the theme's own letters if they are clear on all of these, else white or black
		const auto worst = [&](const Colour &c) { double w = 1e9; for (int i = 0; i < many; ++i) w = std::min(w, clear(c, on[i])); return w; };
		int b = 0; double w = worst(inks[0]);
		for (int i = 1; i < inkCount; ++i) if (const double v = worst(inks[i]); v > w) { w = v; b = i; }
		if (w >= 60) return inks[b];
		const Colour black = {{0, 0, 0}}, white = {{510, 510, 510}}; return worst(white) > worst(black) ? white : black;
	}

	// -------------------------------------------------------------- 1 the title box
	u8 &g(int y, int x) { return r.u.grid[(y + 4) * GW + x + 4]; }
	bool stopped = false;
	bool halt() { return stopped || (stopped = th.stop && th.stop()); }     // whoever asks leaves; all() goes no further then
	LOOK_ARM void closing() {                                              // bit 0 -> bit 1: 5 x 5 dots wider, then 5 x 5 narrower
		u8 *const a = r.u.grid;
		for (int y = 0; y < GH; ++y) { if (!(y & 15) && halt()) return; for (int x = 0; x < GW; ++x) if (a[y * GW + x] & 1) for (int i = std::max(0, x - 2); i <= std::min(GW - 1, x + 2); ++i) a[y * GW + i] |= 4; }
		for (int x = 0; x < GW; ++x) { if (!(x & 31) && halt()) return; for (int y = 0; y < GH; ++y) if (a[y * GW + x] & 4) for (int i = std::max(0, y - 2); i <= std::min(GH - 1, y + 2); ++i) a[i * GW + x] |= 8; }
		const auto inside = [&](int i, int step, int left, int right, u8 bit) { if (left < 2 || right < 2) return false; for (int k = -2; k <= 2; ++k) if (!(a[i + k * step] & bit)) return false; return true; };
		for (int y = 0; y < GH; ++y) { if (!(y & 15) && halt()) return; for (int x = 0; x < GW; ++x) if (inside(y * GW + x, 1, x, GW - 1 - x, 8)) a[y * GW + x] |= 16; }
		for (int y = 0; y < GH; ++y) { if (!(y & 15) && halt()) return; for (int x = 0; x < GW; ++x) if (inside(y * GW + x, GW, y, GH - 1 - y, 16)) a[y * GW + x] |= 2; }
		for (int i = 0; i < GH * GW; ++i) a[i] &= 3;
	}
	template <class May> LOOK_ARM void flood(int seedY, u8 bit, May may) { // from the dots of a line that have the bit already, over all that may
		u8 *const a = r.u.grid; int lo = seedY, hi = seedY;
		const auto row = [&](int y) {
			u8 *const q = a + y * GW; bool any = false;
			const auto take = [&](int x) { if (!(q[x] & bit) && may(q[x]) && ((x && q[x - 1] & bit) || (x < GW - 1 && q[x + 1] & bit) || (y && q[x - GW] & bit) || (y < GH - 1 && q[x + GW] & bit))) { q[x] |= bit; any = true; } };
			for (int x = 0; x < GW; ++x) take(x);
			for (int x = GW - 1; x >= 0; --x) take(x);
			return any;
		};
		for (bool again = true; again && !halt();) {
			again = false;
			for (int y = lo; y <= hi || (y < GH && y == hi + 1); ++y) if (!(y & 15) && halt()) return; else if (row(y)) { again = true; hi = std::max(hi, y); }
			for (int y = hi; y >= lo || (y >= 0 && y == lo - 1); --y) if (!(y & 15) && halt()) return; else if (row(y)) { again = true; lo = std::min(lo, y); }
		}
	}
	LOOK_ARM int lineApart(const u16 *a, const u16 *b, int from, int to) { int s = 0; for (int x = from; x < to; ++x) if (a[x] != b[x]) s += dist(a[x], b[x]); return s; }
	void box(bool own) {
		u8 *const a = r.u.grid; memset(a, 0, GH * GW);
		for (int y = 0; y < 150; ++y) if (!(y & 31) && halt()) return; else for (int x = 0; x < 256; ++x) g(y, x) = r.box[y * 256 + x] != r.wall[y * 256 + x];
		closing(); if (halt()) return;
		// the box is the largest piece in lines 20 to 69
		int best = 0, bestFirst = 0;
		for (int y = 20; y < 70; ++y) for (int x = 0; x < 256; ++x) if ((g(y, x) & 6) == 2) {
			if (halt()) return;
			g(y, x) |= 4; flood(y + 4, 4, [](u8 v) { return (v & 6) == 2; }); if (halt()) return;
			int many = 0, first = GH * GW;                                 // bit 2: met; bit 3: this piece; bit 4: the best one
			for (int i = 0; i < GH * GW; ++i) if ((a[i] & 4) && !(a[i] & 32)) { a[i] |= 32 | 8; if (first == GH * GW) first = i; const int yy = i / GW - 4; many += yy >= 20 && yy < 70 && i % GW >= 4 && i % GW < 260; }
			const bool better = many > best || (many == best && first < bestFirst);
			for (int i = 0; i < GH * GW; ++i) if (a[i] & 8) a[i] = better ? (a[i] & ~8) | 16 : a[i] & ~8; else if (better) a[i] &= ~16;
			if (better) best = many, bestFirst = first;
		}
		for (int i = 0; i < GH * GW; ++i) a[i] = (a[i] & 1) && (a[i] & 16);
		tileTop = 0; while (tileTop < 63) { bool any = false; for (int x = 0; x < 64; ++x) any |= dot(th.tile, 64, x, tileTop) != 0; if (any) break; ++tileTop; }
		int lo = -1, hi = -1;
		for (int y = 0; y < 150; ++y) { int many = 0; for (int x = 0; x < 256; ++x) many += g(y, x); if (many > 8) { if (lo < 0) lo = y; hi = y; } }
		has = lo >= 0; y0 = has ? lo : 0; y1 = has ? std::min(hi, th.tileY + tileTop - 1) : 80;     // it ends where today's tiles begin
		if (!own && has && (y1 - y0 < 30 || y1 >= TileKept::Rows)) has = false, y0 = 0, y1 = 80, memset(a, 0, GH * GW);      // no title box, or none of use: the words stand on the wallpaper
		closing(); if (halt()) return;
		for (int i = 0; i < GH * GW; ++i) a[i] = a[i] & 2 ? 1 : 0;
		for (int x = 0; x < GW; ++x) a[x] |= 2;                            // from the rim, which is empty: what cannot be reached is inside
		flood(0, 2, [](u8 v) { return !(v & 1); }); if (halt()) return;
		for (int i = 0; i < GH * GW; ++i) a[i] = !(a[i] & 2);
		// the calm lines: how much a line differs from the four above it (lined paper repeats itself, and is calm)
		int from = 0; calmA = calmB = 0;
		for (int y = 1; y <= y1 + 1; ++y) {
			if (!(y & 7) && halt()) return;
			int e = 1 << 30; if (y <= y1) for (int k = 1; k < 5 && y - k >= 0; ++k) e = std::min(e, lineApart(r.box + y * 256, r.box + (y - k) * 256, 40, 216));
			if (e > 14 * 528) { if (y - from > calmB - calmA) calmA = from, calmB = y; from = y; }
		}
		d = 0; seamY = 0; seamBad = false; const int want = std::min(y1 - 46, calmB - calmA - Calm);
		if (want > 0) {
			int cost = 1 << 30, off = 0;
			for (int y = calmA + 1; y < calmB - want; ++y) {
				if (!(y & 7) && halt()) return;
				const int c = lineApart(r.box + (y - 1) * 256, r.box + (y + want - 1) * 256, 0, 256) + lineApart(r.box + y * 256, r.box + (y + want) * 256, 0, 256), f = std::abs(2 * y + want - calmA - calmB);
				if (c < cost || (c == cost && f < off)) cost = c, off = f, seamY = y;
			}
			d = want; seamBad = cost > 6 * 1536;
		}
		end = y1 - d;
		// the outline has to survive what comes next
		memset(o.outline, 0, sizeof o.outline);
		boxHigh = std::min<int>(TileKept::Rows, (own ? hi : y1) + 1);
		for (int y = 0; y < boxHigh; ++y) for (int x = 0; x < 256; ++x) if (g(y, x)) o.outline[y][x >> 5] |= 1u << (x & 31);
	}
	int boxHigh = 0;
	LOOK_ARM bool uncovered() {                                            // is the wallpaper, where it would be uncovered, rougher than anywhere below, in four of eight strips?
		const int a = std::max(8, end + 1), b = y1 + 1, many = b - a; if (many < 4) return false;
		for (int y = a; y < Bar; ++y) for (int c = 0; c < 8; ++c) {
			if (!c && !(y & 15) && halt()) return false;
			int s = 0; const u16 *const q = r.wall + y * 256;
			for (int x = c * 32; x < std::min(255, c * 32 + 32); ++x) if (q[x] != q[x + 1]) { int m = 0; for (int k = 0; k < 3; ++k) m = std::max(m, std::abs(lut[part(q[x], k)] - lut[part(q[x + 1], k)])); if (m >= 20) s += m; }
			r.seen[y][c] = s;
		}
		int bad = 0;
		for (int c = 0; c < 8; ++c) {
			const int wide = c == 7 ? 31 : 32; int here = 0, all = 0, most = 0; for (int y = a; y < b; ++y) here += r.seen[y][c];
			for (int y = b; y < Bar; ++y) all += r.seen[y][c];
			if (b < Bar - many) { int s = 0; for (int y = b; y < b + many; ++y) s += r.seen[y][c]; most = s; for (int y = b + 1; y < Bar - many; ++y) { s += r.seen[y + many - 1][c] - r.seen[y - 1][c]; most = std::max(most, s); } }
			else most = all * many / std::max(1, Bar - b);
			bad += 4 * here > 5 * most + 6 * many * wide;
		}
		return bad >= 4;
	}

	// -------------------------------------------------------------- 2 tile and frame: the same lines, the same columns
	LOOK_ARM void lines() {                                                // how far any two lines are apart, tile and frame together; clear against drawn counts as well
		auto &a = r.step;
		for (int w = 0; w < 2; ++w) for (int i = 0; i < 16; ++i) for (int j = 0; j < 16; ++j) {
			const u16 *const c = w ? fc : tc; int s = 0;
			for (int k = 0; k < 3; ++k) s += std::abs((i ? lut[part(c[i], k)] : 0) - (j ? lut[part(c[j], k)] : 0));
			a[w][i][j] = 2 * s + (!i != !j ? 255 : 0);
		}
		for (int y = 0; y < Field; ++y) for (int q = 0; q <= y; ++q) {
			if (!q && !(y & 7) && halt()) return;
			int s = 0; for (int x = 0; x < 64; ++x) s += a[0][r.t[y][x]][r.t[q][x]];
			if (framed) for (int x = 0; x < 32; ++x) s += 2 * a[1][r.f[y][x]][r.f[q][x]];
			r.u.apart[y * Field + q] = r.u.apart[q * Field + y] = s;
		}
	}
	int seam(int i, int j) const { return j > i + 1 ? int(r.u.apart[i * Field + j - 1] + r.u.apart[(i + 1) * Field + j]) : 0; }
	int across(const u8 (*q)[64], const u16 *c, int y, int k) const {      // the four middle columns together, in halves
		int s = 0; for (int x = 30; x < 34; ++x) if (const int i = q[y][x]) s += k < 3 ? 2 * lut[part(c[i], k)] : 255; return s;
	}
	int middle[Field][4]; bool bars[Field];
	// how calm the 15 lines from z on are, in 1/14400; -1: the frame goes through them
	LOOK_ARM int restless(const int *q) const {
		int all = 0;
		for (int i = 0; i < Word; ++i) if (bars[q[i]]) return -1;
		for (int k = 0; k < 4; ++k) { int s = 0; for (int i = 0; i < Word; ++i) s += middle[q[i]][k]; for (int i = 0; i < Word; ++i) all += std::abs(Word * middle[q[i]][k] - s); }
		return all;
	}
	bool tile() {
		memset(r.t, 0, sizeof r.t); memset(r.f, 0, sizeof r.f); at = framed ? th.tileY - th.frameY + 12 : 16;
		for (int y = 0; y < 64; ++y) if (at + y >= 0 && at + y < Field) for (int x = 0; x < 64; ++x) r.t[at + y][x] = dot(th.tile, 64, x, y);
		if (framed) for (int y = 0; y < std::min<int>(80, th.frameHigh); ++y) for (int x = 0; x < 64; ++x) r.f[12 + y][x] = dot(th.frame, 32, x < 32 ? x : 63 - x, y);
		lines();
		int t0 = -1, t1 = -1, f0 = -1, f1 = -1; bool own[Field];
		for (int y = 0; y < Field; ++y) {
			bool a = false, b = false; for (int x = 0; x < 64; ++x) a |= r.t[y][x] != 0, b |= r.f[y][x] != 0;
			if (a) { if (t0 < 0) t0 = y; t1 = y; }
			if (b) { if (f0 < 0) f0 = y; f1 = y; }
			own[y] = b; bars[y] = r.f[y][30] || r.f[y][31];
			for (int k = 0; k < 4; ++k) middle[y][k] = across(r.t, tc, y, k) + across(r.f, fc, y, k);
		}
		if (t0 < 0 || t1 - t0 < Word + 1) return false;
		int ownAll = 0; for (int y = 0; y < Field; ++y) { own[y] = own[y] && y >= t0 && y <= t1; ownAll += own[y]; }
		if (ownAll > TH) { memset(own, 0, sizeof own); ownAll = 0; }        // a frame of a few lines (corners, hands) must keep them
		bool above = false, below = false; for (int y = 0; y < Field; ++y) if (bars[y]) { above |= y < at + 12; below |= y >= at + 44; }
		closed = above && below;
		const int cut = t1 - t0 + 1 - TH, unit = framed ? 225 : 450;       // costs in 1/460800
		if (cut <= 0) { high = t1 - t0 + 1; for (int i = 0; i < high; ++i) rows[i] = t0 + i; word = (TH - Word) / 2; }
		else {
			int best = -1, bA = 0, bL = 0, bB = 0, bM = 0, r_[64];
			const auto without = [&](int a, int l1, int b, int l2, int *to) { int n = 0; for (int y = t0; y <= t1; ++y) if (!(y >= a && y < a + l1) && !(l2 && y >= b && y < b + l2)) to[n++] = y; };
			for (int l1 = cut; l1 >= cut / 2; --l1) for (int l2 = cut - l1, a = t0 + 2; a < t1 - l1 - 1; ++a) {
				if (a == t0 + 2 && halt()) return false;
				const int c1 = seam(a - 1, a + l1) * unit; if (best >= 0 && c1 >= best) continue;
				const auto tryIt = [&](int b) {
					int c = c1 + (l2 ? seam(b - 1, b + l2) * unit + 184320 : 0); if (best >= 0 && c >= best) return;
					without(a, l1, b, l2, r_); int k = -1, kz = 0;
					for (int z = std::max(0, TH / 2 - Word / 2 - 4); z < TH - Word; ++z) if (const int e = restless(r_ + z); e >= 0) { const int v = e * 32 + 34560 * std::abs(2 * z + Word - TH); if (k < 0 || v < k) k = v, kz = z; }
					if (k < 0) return;
					int have = 0; for (int i = 0; i < TH; ++i) have += own[r_[i]];
					c += k + 691200 * (ownAll - have); if (best < 0 || c < best) best = c, bA = a, bL = l1, bB = b, bM = l2, word = kz;
				};
				if (!l2) tryIt(0);
				else { for (int b = t0 + 2; b < a - l2 - 1; ++b) tryIt(b); for (int b = a + l1 + 2; b < t1 - l2 - 1; ++b) tryIt(b); }
			}
			if (best < 0) return false;
			without(bA, bL, bB, bM, rows); high = TH;
		}
		ringHigh = up = 0;
		if (framed) {                                                      // the frame's lines: the tile's, and what it has above and below, at most 6 and 8
			int above_[Field], under_[Field], nA = 0, nU = 0; bool bar = false;
			for (int y = f0; y < t0; ++y) above_[nA++] = y;
			for (int y = t1 + 1; y <= f1; ++y) { under_[nU++] = y; bar |= bars[y]; }
			const auto squeeze = [&](int *q, int many, int most, int lo, int hi) {
				const int k = many - most; if (k <= 0) return many;
				const auto v = [&](int i) { return i == 0 ? lo : i == many + 1 ? hi : q[i - 1]; };
				int c = 1 << 30, b = 0; for (int i = 0; i <= many - k; ++i) if (const int e = seam(v(i), v(i + k + 1)); e < c) c = e, b = i;
				for (int i = b; i + k < many; ++i) q[i] = q[i + k];
				return most;
			};
			up = squeeze(above_, nA, 6, std::max(0, f0 - 1), rows[0]); const int down = squeeze(under_, nU, bar ? std::max(3, STEP - TH) : 6, rows[high - 1], std::min(103, f1 + 1));
			for (int i = 0; i < up; ++i) ringRows[ringHigh++] = above_[i];
			for (int i = 0; i < high; ++i) ringRows[ringHigh++] = rows[i];
			for (int i = 0; i < down; ++i) ringRows[ringHigh++] = under_[i];
		}
		return columns();
	}
	LOOK_ARM bool columns() {
		x0 = 64; x1 = -1; int empty = 0; bool ringThrough = false;
		for (int i = 0; i < high; ++i) for (int x = 0; x < 64; ++x) if (r.t[rows[i]][x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
		more = W - (x1 - x0 + 1); if (more > W - 40) return false;
		int reachT = -1, reachF = -1;
		for (int i = word; i < word + Word && i < high; ++i) {
			const int y = rows[i];
			for (int x = 30; x < 34; ++x) { empty += !r.t[y][x]; ringThrough |= r.f[y][x] != 0; }
			for (int x = x0; x < 31; ++x) { if (r.t[y][x]) reachT = std::max(reachT, x - x0); if (r.f[y][x]) reachF = std::max(reachF, x - x0); }
		}
		const auto reach = [&](int last) { return last < 0 ? 0 : std::min(x0 < X ? X - x0 : 0, std::max(0, last - 10)); };
		open = empty > 2 * Word; tout = open ? reach(reachT) : 0; fout = framed && !ringThrough ? reach(reachF) : 0; if (framed) fout = std::max(fout, tout);
		shortBy = 0; s = 31; p = 1;
		if (open) { shortBy = std::max(0, tout - Out); tout = std::min(tout, Out); fout = std::max(fout - shortBy, tout); }
		fout = std::min(fout, (192 - more) / 2);
		if (!open) {
			// which piece of the middle is repeated: 1 to 16 columns, so that small tiles repeat too. One is enough where it is plain, more where it has a pattern
			const auto &a = r.step;
			const int many = high + (framed ? ringHigh : 0);
			const auto c2 = [&](int x, int y) { int q = 0; for (int i = 0; i < high; ++i) q += a[0][r.t[rows[i]][x]][r.t[rows[i]][y]]; if (framed) for (int i = 0; i < ringHigh; ++i) q += a[1][r.f[ringRows[i]][x]][r.f[ringRows[i]][y]]; return q; };
			s64 v = 0; for (int i = word; i < word + Word && i < high; ++i) for (int x = 16; x < 47; ++x) v += a[0][r.t[rows[i]][x]][r.t[rows[i]][x + 1]];
			s64 best = -1;
			for (int q = 1; q <= 16; q *= 2) for (int f = 15; f < 49 - q; ++f) {
				if (!(f & 7) && halt()) return false;
				const s64 c = s64(c2(f, std::min(63, f + q)) + c2(f + (more + q - 1) % q, f + q - 1)) * 99200 + v * (32 - q) * 16 * many, gap = best - c, slack = s64(many) * 15872;
				if (best < 0 || gap * 10000 > slack || (std::abs(gap) * 10000 < slack && q == p && std::abs(f - 31) < std::abs(s - 31))) best = c, s = f, p = q;
			}
		}
		tileWide = 64 + more + 2 * tout; memset(r.tile, 0, sizeof r.tile); memset(r.ring, 0, sizeof r.ring); ringWide = framed ? 64 + more + 2 * fout : 0;
		for (int i = 0; i < high; ++i) for (int x = 0; x < tileWide; ++x) { const int k = tileWide - 64 + p; r.tile[i][x] = r.t[rows[i]][x < s ? x : x < s + k ? s + (x - s) % p : x - k + p]; }
		if (framed) for (int i = 0; i < ringHigh; ++i) for (int x = 0; x < ringWide; ++x) { const int k = ringWide - 64 + 1; r.ring[i][x] = r.f[ringRows[i]][x < 31 ? x : x < 31 + k ? 31 : x - k + 1]; }
		return true;
	}
	void bare() {                                                          // no tile, or a scrap: small plates in the colours of the theme's title box
		Middle m; for (int y = calmA + 2; y < std::max(calmA + 3, calmB - 2); ++y) for (int x = 40; x < 216; ++x) m.add(r.box[y * 256 + x]);
		const Colour f = m.is(), i = pick(&f, 1); tc[1] = between(i, f, false, 0); tc[2] = between(i, f, false, 3);
		framed = open = closed = false; high = TH; word = (TH - Word) / 2; x0 = 0; x1 = 63; more = W - 64; tout = fout = shortBy = 0; tileWide = W; ringWide = ringHigh = up = 0; s = 31; p = 1;
		memset(r.tile, 0, sizeof r.tile); memset(r.ring, 0, sizeof r.ring);
		for (int y = 0; y < high; ++y) for (int x = 0; x < W; ++x) { const int e = std::min({x, W - 1 - x, 99}), v = std::min(y, high - 1 - y); if (e + v > 1) r.tile[y][x] = e < 1 || v < 1 || e + v < 3 ? 2 : 1; }
	}

	// -------------------------------------------------------------- 3 the colours
	void colours() {
		hasOn = plate = line = dim = false; const int a = x0 + tout + 20, b = x1 + more + tout - 20;
		Middle m; Count<16> c;
		if (open) { for (int y = 60; y < 160; ++y) for (int x = 30; x < 226; ++x) m.add(r.wall[y * 256 + x]); face = m.is(); under[0] = face; underCount = 1; }
		else {
			for (int i = word; i < word + Word && i < high; ++i) for (int x = a; x < b; ++x) if (const int v = r.tile[i][x]) { m.add(tc[v]); c.add(tc[v]); }
			face = m.is(); u32 off = 0;
			for (int i = 0; i < c.many; ++i) { const Colour q = of(c.c[i]); for (int k = 0; k < 3; ++k) off += c.n[i] * std::abs(q.v[k] - face.v[k]); }
			if (off > 150 * m.all) {                                       // a picture on the tile and no place for words: a plain plate in its commonest colour
				plate = true; Count<16> all; for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) if (const int v = dot(th.tile, 64, x, y)) all.add(tc[v]);
				const u16 k = all.c[all.top()]; int v = 1; while (v < 15 && tc[v] != k) ++v;
				face = of(k); memset(r.tile, 0, sizeof r.tile); tileWide = x1 + more + 1; for (int i = 0; i < high; ++i) memset(r.tile[i] + x0, v, tileWide - x0);
				under[0] = face; underCount = 1;
			} else { underCount = 0; c.most(12, [&](u16 v) { under[underCount++] = of(v); }); if (!underCount) { under[0] = face; underCount = 1; } }
		}
		pad = 13;                                                          // where the words begin: 3 dots inside the tile's own face
		if (!open && !plate) {
			const auto calm = [&](int x) { int n = 0; for (int i = word; i < word + Word && i < high; ++i) { const int v = r.tile[i][x]; int q = 0; if (v) { const Colour e = of(tc[v]); for (int k = 0; k < 3; ++k) q += std::abs(e.v[k] - face.v[k]); } n += q < 120; } return n > 9; };
			int e = x0 + 30; while (e > x0 && calm(e - 1)) --e;
			pad = std::min(20, std::max(13, e - x0 + 3));
		}
		pad += shortBy; ink = pick(under, underCount);
		if (framed) {
			Count<16> all; for (int y = 0; y < std::min<int>(80, th.frameHigh); ++y) for (int x = 0; x < 64; ++x) if (frameAt(x, y)) all.add(fc[dot(th.frame, 32, x < 32 ? x : 63 - x, y)]);
			bool gone[16] = {};
			for (int i = 0; i < all.many && !hasOn; ++i) {                 // from the commonest on: a strong colour that can be told from the tile
				int t = -1; for (int k = 0; k < all.many; ++k) if (!gone[k] && (t < 0 || all.n[k] > all.n[t])) t = k;
				gone[t] = true; const Colour q = of(all.c[t]); const int hi = std::max({q.v[0], q.v[1], q.v[2]}), lo = std::min({q.v[0], q.v[1], q.v[2]});
				if (hi - lo > 180 && u64(all.n[t]) * 25 >= all.all && contrast(q, face) >= 3) on = q, hasOn = true;
			}
			u32 far = 0; bool used[16] = {}, away[16]; for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) used[dot(th.tile, 64, x, y)] = true;
			for (int i = 1; i < 16; ++i) { int q = 1 << 30; for (int k = 1; k < 16; ++k) if (used[k]) q = std::min(q, dist(tc[k], fc[i])); away[i] = q > 90; }
			for (int i = 0; i < ringHigh; ++i) for (int x = 0; x < ringWide; ++x) if (const int v = r.ring[i][x]) far += away[v];
			if (!closed && far < 60) (open ? dim : line) = true;           // the frame looks like the tile: the others step back
		} else (open ? dim : line) = true;
		if (line) around();
		if (open) backed();
		Middle mb; for (int y = calmA + 2; y < std::max(calmA + 3, calmB - 2); ++y) for (int x = 40; x < 216; ++x) mb.add(r.box[y * 256 + x]);
		const Colour bf = mb.is(); boxFace = bf; boxInk = contrast(inks[0], bf) >= 4.5 ? inks[0] : pick(&bf, 1);
	}
	Colour boxFace, boxInk;
	void backed() {                                                        // a tile that is only its ornaments: its words stand on the wallpaper. Where that has places as light as they are, the tile gets a ground from its left edge to its right one
		const auto bright = [](const Colour &c) { return (54 * c.v[0] + 183 * c.v[1] + 19 * c.v[2]) / 512; };
		const int word_ = bright(ink); u32 all = 0, lost = 0;
		for (int y = MID; y < Bar; ++y) for (int x = X + pad - 2; x < X + W - pad + 2; ++x) ++all, lost += std::abs(bright(of(r.wall[y * 256 + x])) - word_) < 100;
		if (lost * 200 <= all) return;
		bool used[16] = {}; int left[32], right[32], some = -1;
		for (int i = 0; i < high; ++i) {
			left[i] = right[i] = -1; for (int x = 0; x < tileWide; ++x) if (r.tile[i][x]) { used[r.tile[i][x]] = true; if (left[i] < 0) left[i] = x; right[i] = x; }
			if (left[i] >= 0 && right[i] - left[i] > tileWide / 2) some = i; else left[i] = -1;
		}
		int v = 15; while (v && used[v]) --v;
		if (!v || some < 0) return;
		for (int i = 0; i < high; ++i) if (left[i] < 0) { int n = some; for (int k = 0; k < high; ++k) if (left[k] >= 0 && r.tile[k][left[k]] && std::abs(k - i) < std::abs(n - i)) n = k; right[i] = -1 - n; }
		tc[v] = 0; for (int k = 0; k < 3; ++k) tc[v] |= u16(face.v[k] >> 4) << (5 * k);
		for (int i = 0; i < high; ++i) { const int n = left[i] < 0 ? -1 - right[i] : i; for (int x = left[n]; x <= right[n]; ++x) if (!r.tile[i][x]) r.tile[i][x] = v; }
		o.back = v;
	}
	void around() {                                                        // no frame in the theme: a plain line of 3 dots round the tile, in its colour that stands out most from the wallpaper and from the tile's rim
		const int w = tileWide + 6, h = high + 6; u8 *const a = r.u.grid; memset(a, 0, GH * GW);
		for (int i = 0; i < high; ++i) for (int x = 0; x < tileWide; ++x) a[(i + 3) * GW + x + 3] = r.tile[i][x] != 0;
		for (int x = 0; x < GW; ++x) a[x] |= 2;
		flood(0, 2, [](u8 v) { return !(v & 1); }); if (halt()) return;
		const auto in = [&](int y, int x) { return y >= 0 && y < h && x >= 0 && x < w && !(a[y * GW + x] & 2); };
		Count<16> rim; memset(r.ring, 0, sizeof r.ring); ringHigh = h; ringWide = w;
		for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
			if (in(y, x)) { bool edge = false; for (int j = -1; j < 2; ++j) for (int i = -1; i < 2; ++i) edge |= !in(y + j, x + i); if (const int v = edge && y >= 3 && x >= 3 && y < h - 3 && x < w - 3 ? r.tile[y - 3][x - 3] : 0) rim.add(tc[v]); continue; }
			bool near = false; for (int j = -3; j < 4 && !near; ++j) for (int i = -3; i < 4 && !near; ++i) near = in(y + j, x + i);
			r.ring[y][x] = near;
		}
		u16 own[120]; int many = 0; const auto take = [&](u16 v) { for (int i = 0; i < many; ++i) if (own[i] == v) return; if (many < 120) own[many++] = v; };
		{ Count<16> c; for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) if (const int v = dot(th.tile, 64, x, y)) c.add(tc[v]); c.most(2, take); }
		auto *const big = reinterpret_cast<Count<1024> *>(r.u.grid);
		static_assert(sizeof(Count<1024>) < sizeof r.u.grid);
		*big = Count<1024>(); for (int y = y0; y <= y1; ++y) for (int x = 0; x < 256; ++x) big->add(r.box[y * 256 + x]);
		big->most(1, take);
		*big = Count<1024>(); for (int y = Bar; y < 192; ++y) for (int x = 0; x < 256; ++x) big->add(r.wall[y * 256 + x]);
		big->most(1, take);
		for (int i = 0; i < inkCount; ++i) { u16 v = 0; for (int k = 0; k < 3; ++k) v |= u16(inks[i].v[k] >> 4) << (5 * k); take(v); }
		std::sort(own, own + many, [](u16 a, u16 b) { for (int k = 0; k < 3; ++k) if (part(a, k) != part(b, k)) return part(a, k) < part(b, k); return false; });
		*big = Count<1024>(); for (int i = 0, x = X - 3, y = MID; y < Bar; ++i) { if (i % 7 == 0) big->add(r.wall[y * 256 + x]); if (++x == X + W + 3) x = X - 3, ++y; }
		Lab rims[16]; int nr = 0; rim.most(25, [&](u16 v) { rims[nr++] = lab(of(v)); });
		auto &m = r.far;
		for (int i = 0; i < many; ++i) { m[i] = {0, 1e9, lab(of(own[i]))}; for (int k = 0; k < nr; ++k) m[i].tile = std::min(m[i].tile, apart(m[i].lab, rims[k])); }
		for (int k = 0; k < big->many && !((k & 15) == 15 && halt()); ++k) { const Lab q = lab(of(big->c[k])); for (int i = 0; i < many; ++i) m[i].wall += apart(m[i].lab, q) * big->n[k] / big->all; }
		int b = 0; for (int i = 1; i < many; ++i) { const double u = rint(std::min(m[i].wall, m[i].tile)), v = rint(std::min(m[b].wall, m[b].tile)); if (u > v || (u == v && m[i].wall >= m[b].wall)) b = i; }
		ringColour = own[b]; up = 3; fout = 3;
	}
	// a colour between ground and letters, n sixths of the way; grounds in hundredths
	static u16 between(const Colour &c, const Colour &g, bool darker, int n) {
		u16 out = 0;
		for (int k = 0; k < 3; ++k) { const int b = g.v[k] * (darker ? 21 : 50), v = 6 * b + n * (c.v[k] * 50 - b); out |= u16(std::clamp((v + 300) / 600, 0, 255) >> 3) << (5 * k); }
		return out;
	}
	// The colour of a value that is on: the frame's own if it is as clear on the tile as the words have to be; else lighter or darker in its own hue, as little as it takes to stand 4.5 to 1 and 50 (clear()) against every ground
	// of the tile, beside the frame and in it. One formula is not enough: pure red on black has 5.1 to 1 and cannot be read in thin letters. Where the hue does not reach that, the word's colour
	void value() {
		const auto reads = [&](const Colour &c, bool moved) {
			double far = 1e9, w = 1e9;
			for (int i = 0; i < underCount * (dim ? 2 : 1); ++i) { const Colour g = i < underCount ? under[i] : of(between(under[i - underCount], under[i - underCount], true, 0)); w = std::min(w, clear(c, g)); far = std::min(far, contrast(c, g)); }
			return moved ? w >= 50 && far >= 4.5 : w >= 60;
		};
		if (!hasOn || reads(on, false)) return;
		const bool up = light(on, .03928) > light(face, .03928);
		for (int side = 0; side < 2; ++side) {
			const auto by = [&](int n) { Colour c; for (int k = 0; k < 3; ++k) c.v[k] = on.v[k] + ((up != bool(side) ? 510 : 0) - on.v[k]) * n / 32; return of(between(c, c, false, 6)); };      // as the screen has it
			int good = 32, not_ = 0; if (!reads(by(good), true)) continue;
			while (good - not_ > 1) { const int n = (good + not_) / 2; (reads(by(n), true) ? good : not_) = n; }
			if (good < 32) { on = by(good); return; }                      // 32 is white or black
		}
		hasOn = false;
	}
	void fit() {                                                           // the tile's colours and the letters': at most 15. The cheapest goes into its nearest until they are
		enum { For = 1000000000 }; struct One { u16 c[2]; int w, to; } e[24]; int many = 0, of_[16]; for (int &v : of_) v = -1;
		const auto darker = [&](u16 c) { u16 v = 0; for (int k = 0; k < 3; ++k) v |= u16((lut[part(c, k)] * 42 + 50) / 100 >> 3) << (5 * k); return v; };
		for (int i = 0; i < high; ++i) for (int x = 0; x < tileWide; ++x) if (const int v = r.tile[i][x]) {
			if (of_[v] < 0) { int k = 0; while (k < many && e[k].c[1] != tc[v]) ++k; if (k == many) e[many++] = {{dim ? darker(tc[v]) : tc[v], tc[v]}, 0, -1}; of_[v] = k; }
			++e[of_[v]].w;
		}
		const int first = many; const Colour &v = hasOn ? on : ink;
		const auto add = [&](const Colour &c, int n, int w) { e[many++] = {{between(c, face, dim, n), between(c, face, false, n)}, w, -1}; };
		add(ink, 2, 200); add(ink, 4, 200); add(ink, 6, For); add(v, 2, 40); add(v, 6, For); add(ink, 3, For);
		const auto root = [&](int a) { while (e[a].to >= 0) a = e[a].to; return a; };
		const auto into = [&](int a, int b) { e[a].to = b; e[b].w = std::min<s64>(For, s64(e[a].w) + e[b].w); };
		int left = many;
		for (int a = 0; a < many; ++a) for (int b = 0; b < a; ++b) if (e[a].to < 0 && e[b].to < 0 && e[a].c[0] == e[b].c[0] && e[a].c[1] == e[b].c[1]) { into(a, b); --left; }
		for (; left > 15; --left) {
			s64 best = -1; int x = 0, y = 0;
			for (int a = 0; a < many; ++a) if (e[a].to < 0 && e[a].w < For) for (int b = 0; b < many; ++b) if (b != a && e[b].to < 0) {
				const s64 q = s64(near(e[a].c[0], e[b].c[0]) + near(e[a].c[1], e[b].c[1])) * e[a].w; if (best < 0 || q < best) best = q, x = a, y = b;
			}
			into(x, y);
		}
		int number[24], next = 0; memset(o.layer, 0, sizeof o.layer); memset(o.chosen, 0, sizeof o.chosen);
		for (int a = 0; a < many; ++a) if (e[a].to < 0) { number[a] = ++next; o.layer[next] = e[a].c[0]; o.chosen[next] = e[a].c[1]; }
		const auto num = [&](int a) { return u8(number[root(a)]); };
		const u8 l[6] = {num(first), num(first + 1), num(first + 2), num(first + 3), num(first + 4), num(first + 5)};
		const u8 inks_[4][4] = {{0, l[0], l[1], l[2]}, {0, l[0], l[1], l[2]}, {0, l[3], l[4], l[4]}, {0, 0, l[5], l[5]}}; memcpy(o.ink, inks_, sizeof inks_);
		for (int i = 0; i < high; ++i) for (int x = 0; x < tileWide; ++x) if (const int t = r.tile[i][x]) r.tile[i][x] = num(of_[t]);
	}
	int smallTiles() {                                                     // how many different small tiles the page will need (tilePage.cpp, material())
		u32 (*const seen)[8] = reinterpret_cast<u32 (*)[8]>(r.u.grid); int used = 1, cycle = 1; memset(seen[0], 0, 32); while (cycle * STEP & 7) ++cycle;
		const auto at = [&](int y, int c) { return y < 0 || y >= high ? 0u : o.tile[y * o.cols + c]; };
		const auto put = [&](const u32 *t) { int i = 0; while (i < used && memcmp(seen[i], t, 32)) ++i; if (i == used && used < int(sizeof r.u.grid / 32)) memcpy(seen[used++], t, 32); };
		for (int k = 0; k < cycle && !halt(); ++k) for (int p = k * STEP & 7, rows = (p + high + 7) >> 3, c = 0; c < o.cols; ++c) {
			u32 t[8]; for (int j = 0; j < rows; ++j) { for (int l = 0; l < 8; ++l) t[l] = at(j * 8 + l - p, c); put(t); }
			for (int l = 0; l < 8; ++l) { const int y = (rows - 1) * 8 + l - p; t[l] = at(y, c) | at(y - STEP, c); }
			put(t);
		}
		return used;
	}
	void pack() {
		o.col = (X - tout) >> 3; o.cols = ((X + W + tout + 7) >> 3) - o.col; memset(o.tile, 0, sizeof o.tile); memset(o.frame, 0, sizeof o.frame);
		for (int i = 0; i < high; ++i) for (int x = 0; x < tileWide; ++x) if (const u32 v = r.tile[i][x]) { const int at = X - x0 - tout + x - o.col * 8; if (at >= 0 && at < o.cols * 8) o.tile[i * o.cols + (at >> 3)] |= v << ((at & 7) * 4); }
		int many = smallTiles(); if (many > Most && (STEP & 1)) { STEP = STEP - 1 > high ? STEP - 1 : STEP + 1; many = smallTiles(); }
		o.small = many;
		memset(o.ring, 0, sizeof o.ring); u8 number[16] = {}; int next = 0; const int left = X - x0 - fout; o.frameX = std::max(0, left & ~7); o.frameUp = up;
		for (int i = 0; i < std::min(40, ringHigh); ++i) for (int x = 0; x < ringWide; ++x) if (const int v = r.ring[i][x]) {
			const int at = left + x - o.frameX; if (left + x < 0 || left + x > 255 || at < 0 || at > 255) continue;
			if (!number[v]) { const u16 c = line ? ringColour : fc[v]; int k = 1; while (k <= next && o.ring[k] != c) ++k; if (k > next) o.ring[next = k] = c; number[v] = k; }
			o.frame[i * 32 + (at >> 3)] |= u32(number[v]) << ((at & 7) * 4);
		}
	}
	bool hollow() const {                                                  // the theme's own small letters are drawn hollow or faint: not even their strongest dots are clear
		const u64 many = u64(th.letterDots[1]) + th.letterDots[2] + th.letterDots[3]; if (!many) return false;
		struct { double v; u64 n; } e[3];
		for (int i = 0; i < 3; ++i) { e[i] = {1e9, th.letterDots[i + 1]}; for (int k = 0; k < underCount; ++k) e[i].v = std::min(e[i].v, clear(of(between(ink, under[k], false, 2 * (i + 1))), under[k])); }
		std::sort(e, e + 3, [](const auto &a, const auto &b) { return a.v < b.v; });
		const auto nth = [&](u64 i) { for (const auto &x : e) { if (i < x.n) return x.v; i -= x.n; } return e[2].v; };
		const double at = .9 * double(many - 1); const u64 i = u64(at); const double lo = nth(i), hi = nth(std::min(i + 1, many - 1)); return lo + (hi - lo) * (at - double(i)) < 60;
	}
	bool handMade() const {                                                // Persona 5, by its tile: every dot and its colour
		u32 h = 2166136261u; const auto put = [&](u8 v) { h = (h ^ v) * 16777619u; };
		for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { const int v = dot(th.tile, 64, x, y); const u16 c = v ? tc[v] : 0x8000; put(c); put(c >> 8); }
		return h == TileOwn::mark;
	}
	void hand() {                                                          // black strips cut with scissors, and the white rim of its cards. The box gives lines out of its whole middle, so that a crooked side stays one line
		TH = high = 26; STEP = 30; MID = 51; TOP = 47; n = 4; d = 36; end = 41; full = small = false; word = 4; pad = 13; x0 = 0; x1 = 63; more = W - 64; tout = 0; fout = 7; up = 8;
		const auto draw = [](const u8 *run, u32 bytes, u8 (*to)[256], int wide) { int at = 0; for (u32 i = 0; i < bytes; i += 2) for (int k = 0; k < run[i]; ++k, ++at) to[at / wide][at % wide] = run[i + 1]; return at / wide; };
		memset(r.tile, 0, sizeof r.tile); memset(r.ring, 0, sizeof r.ring); tileWide = W; ringWide = 222; draw(TileOwn::tile, sizeof TileOwn::tile, r.tile, W); ringHigh = draw(TileOwn::ring, sizeof TileOwn::ring, r.ring, 222);
		tc[1] = 0; memcpy(fc, TileOwn::ringColours, sizeof TileOwn::ringColours); face = under[0] = of(0); underCount = 1; ink = boxInk = of(0x7FFF); on = of(0x001F); hasOn = true; line = dim = plate = open = false;
		Middle m; for (int y = calmA + 2; y < std::max(calmA + 3, calmB - 2); ++y) for (int x = 40; x < 216; ++x) m.add(r.box[y * 256 + x]);
		boxFace = m.is();
	}
	int rowOf(int y, bool own) const {
		if (own) return y <= 14 ? y : y >= 26 ? y + 36 : 14 + 4 * (y - 14);     // the painted pointer reaches further down
		if (y > end) return 255;
		return d && y >= seamY ? y + d : y;
	}
	void make(bool whole) {
		framed = beside > 30;
		full = whole; if (full) { d = 0; end = y1; } TOP = end + 1; MID = full ? std::max(end + 5, std::min(99, th.tileY + tileTop)) : end + 4; const int k = full ? 2 : 3;
		TH = std::min(26, (Bar - MID - 4 * k) / (k + 1)); STEP = std::min(30, (Bar - 1 - MID - TH) / k); n = k + 1; small = TH < 20; if (small) TH = 20, STEP = std::max(21, STEP);
		TOP = std::max(TOP, MID - STEP + TH);                              // the line before the first is not seen at rest
		pieces = tile(); if (!pieces && !stopped) bare();
	}
	int beside = 0;
	void all() {
		th.lower(1, r.wall); th.lower(2, r.box); for (int i = 0; i < 256 * 192; ++i) { r.wall[i] &= 0x7FFF; r.box[i] &= 0x7FFF; }
		const int off = th.tileY - th.frameY;                              // a frame stands beside the tile; an arrow under it, or nothing at all, is none
		if (th.frame && th.frameY > -80 && th.frameY < 150) for (int y = std::max(0, off); y < off + 64; ++y) for (int x = 0; x < 16; ++x) beside += frameAt(x, y);
		const bool own = handMade(); box(own); if (halt()) return;
		const int dWas = d, endWas = end;
		if (own) hand();
		else for (int p = 1; p <= 8 && !o.paper; ++p) {                    // lined paper: whatever stands behind the box, the paper can go on there
			bool same = true; for (int i = (y1 + 1) * 256; i < (Bar - 2 - p) * 256 && same; ++i) same = r.wall[i] == r.wall[i + p * 256];
			if (same) o.paper = p, o.paperFrom = y1 + 1;
		}
		if (!own) { if ((!o.paper && uncovered()) || seamBad) small = true; else make(false); if (halt()) return; if (small) make(true); else d = dWas, end = endWas; if (full) o.paper = o.paperFrom = 0; }
		if (halt()) return;
		if (!own) colours();
		if (halt()) return;
		value(); fit(); pack(); if (halt()) return;
		o.high = high; o.step = STEP; o.mid = MID; o.top = TOP; o.shown = n; o.pad = X + pad - o.col * 8; o.centre = word + Word / 2; o.flags = (hollow() ? TileKept::Thin : 0) | (full ? TileKept::Full : 0) | (dim ? TileKept::Darker : 0) | (plate ? TileKept::Plate : 0) | (own ? TileKept::Own : 0);
		o.boxEnd = end; o.up = d; o.lineFirst = calmA; o.lineRows = calmB - calmA - d; if (o.lineRows < 28) o.lineFirst = y0, o.lineRows = y1 - y0 - d;
		if (own) o.wallRows = 100, o.wallFrom = 20, o.darkRow = 10, o.darkFrom = 60, o.lineFirst = 6, o.lineRows = 28;      // its box is slanted: here it is free from column 15 to 220
		const auto plain = [](const Colour &c) { u16 v = 0; for (int k = 0; k < 3; ++k) v |= u16(c.v[k] >> 4) << (5 * k); return v; }; o.boxInk = plain(boxInk); o.boxFace = plain(boxFace);
		for (int y = 0; y < TileKept::Rows; ++y) { const int from = rowOf(y, own); o.rowFrom[y] = from < boxHigh ? from : 255; }
		grows(own); pointer();
	}
	bool pieces = false;                                                   // tile and frame at rest are lines and columns of the key
	void grows(bool own) {
		if (o.back) o.back = o.tile[o.centre * o.cols + o.cols / 2] & 15;      // its colour may have become another number on the way
		if (own) {                                                         // the key is the theme's, what it becomes is drawn (ownGrown)
			int first = 80, last = 0; for (int y = 0; y < std::min<int>(80, th.frameHigh); ++y) for (int x = 0; x < 32; ++x) if (frameAt(x, y)) first = std::min(first, y), last = y;
			for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) if (const int v = y + th.tileY - th.frameY; v >= 0 && dot(th.tile, 64, x, y)) first = std::min(first, v), last = std::max(last, v);
			o.keyFirst = 12 + first; o.keyLast = 12 + last; o.keyTile = 12 + th.tileY - th.frameY; o.split = 31; o.period = 1; o.tileLeft = o.frameLeft = 17; o.tileMore = o.frameMore = 158; o.keyLine = first + th.frameY; o.frameRows = 37; o.grows = last < 92 && th.frameY >= 0; return;
		}
		if (!framed || !pieces || plate || line || ringHigh > 40 || at < 0 || at > Field - 64 || th.frameHigh > 80) return;      // the last three: more than the field shows of the key
		int first = Field, last = -1; for (int y = 0; y < Field; ++y) { bool any = false; for (int x = 0; x < 64; ++x) any |= r.t[y][x] || r.f[y][x]; if (any) first = std::min(first, y), last = y; }
		const int line_ = first - 12 + th.frameY; if (last < 0 || line_ < 0 || line_ > 191) return;
		o.keyFirst = first; o.keyLast = last; o.keyTile = at; o.split = s; o.period = p; o.tileLeft = X - x0 - tout; o.tileMore = more + 2 * tout; o.frameLeft = X - x0 - fout; o.frameMore = more + 2 * fout; o.keyLine = line_; o.frameRows = ringHigh;
		for (int i = 0; i < ringHigh; ++i) o.rowOf[i] = ringRows[i];
		o.grows = 1;
	}
	void calm() {                                                          // from the middle on both sides up to the first edge that is at least half as high as the calm lines: what stands on the box, and a light spot of the wallpaper, are none
		o.lineLeft = 0; o.lineRight = 255; if (o.flags & TileKept::Own) { o.lineLeft = 15; o.lineRight = 221; return; }
		const auto edge = [&](int x) { int n = 0; for (int y = o.lineFirst; y < std::min<int>(TileKept::Rows, o.lineFirst + o.lineRows); ++y) n += dist(r.wall[y * 256 + x], r.wall[y * 256 + x + 1]) > 60; return n * 2 >= o.lineRows; };
		for (int x = 99; x >= 0 && !o.lineLeft; --x) if (edge(x)) o.lineLeft = x + 1;
		for (int x = 156; x < 255; ++x) if (edge(x)) { o.lineRight = x + 1; break; }
		if (o.lineRight - o.lineLeft < 176) o.lineLeft = 0, o.lineRight = 255;      // no room for words between them: they are none
	}
	void pointer() {                                                       // the pointer comes off the box and is a picture of its own: it belongs to the first place and goes away with the frame
		int low[256], deep = -1; const auto edge = [&](int x) { for (int y = TileKept::Rows - 1; y >= 0; --y) if (boxAt(o, y, x)) return y; return -1; };
		for (int x = 0; x < 256; ++x) deep = std::max(deep, low[x] = edge(x));
		const int l = 100, q = 156; int first = 0, last = 0;
		for (int x = 108; x < 149; ++x) if (low[x] * 112 > 2 * (low[l] * (q - x) + low[q] * (x - l)) + 168) { if (!first) first = x; last = x; }
		u16 *const was = reinterpret_cast<u16 *>(r.u.grid); constexpr int From = 64, Wide = 128;     // the wallpaper's middle; then the short box as it is
		static_assert(96 * Wide * 2 <= sizeof r.u.grid);
		if (first && low[l] >= 0 && low[q] >= 0) {
			const auto mid = [&](int x) { int v[7]; for (int i = 0; i < 7; ++i) v[i] = low[x + i]; std::sort(v, v + 7, [](int a, int b) { return a < b; }); return v[3]; };      // an order of its own: a loaded part of Home may not share the library's copy (themeLookHome.cpp)
			o.shutFrom = std::max(l, first - 10); o.shutTo = std::min(q, last + 10); o.shutLeft = mid(o.shutFrom - 6); o.shutRight = mid(o.shutTo); o.shutLow = std::min(95, deep + 1);
		}
		ground(o, r.wall); for (int y = 0; y < 96; ++y) memcpy(was + y * Wide, r.wall + y * 256 + From, Wide * 2);
		shortBox(o, r.wall, r.box);
		u16 *const old = r.box; memcpy(old, r.wall, 128 * 512);            // with the painted one, then with the theme's own little picture over it
		if (o.shutTo) shut(o, r.wall, [&](int y, int x) { return was[y * Wide + x - From]; });
		calm();
		u8 *const on = reinterpret_cast<u8 *>(r.box + 128 * 256); memset(on, 0, 128 * 256); int x0_ = 256, x1_ = -1, y0_ = 128, y1_ = -1;
		for (int y = 0; y < 128; ++y) for (int x = 0; x < 256; ++x) on[y * 256 + x] = old[y * 256 + x] != r.wall[y * 256 + x];
		if (th.tip) for (int y = 0; y < th.tipHigh; ++y) for (int x = 0; x < th.tipWide; ++x) if (const int v = dot(th.tip, th.tipStride, x, y)) {
			const int yy = th.tipY - o.up + y, xx = th.tipX + x; if (yy >= 0 && yy < 128 && xx >= 0 && xx < 256) old[yy * 256 + xx] = th.tipColours[v] & 0x7FFF, on[yy * 256 + xx] = 1;
		}
		auto &c = *reinterpret_cast<Count<256> *>(r.u.grid); c = Count<256>();
		for (int y = 0; y < 128; ++y) for (int x = 0; x < 256; ++x) if (on[y * 256 + x]) { x0_ = std::min(x0_, x); x1_ = std::max(x1_, x); y0_ = std::min(y0_, y); y1_ = std::max(y1_, y); c.add(old[y * 256 + x]); }
		if (x1_ < 0 || !has) return;
		if (o.flags & TileKept::Own) {                                     // its tip is on the frame of the row, not on the box
			o.tipX = TileOwn::tipX; o.tipY = TileOwn::tipY; o.tipHigh = TileOwn::tipHigh; memcpy(o.tipColours, TileOwn::tipColours, 32); int at = 0;
			for (u32 i = 0; i < sizeof TileOwn::tip; i += 2) for (int k = 0; k < TileOwn::tip[i]; ++k, ++at) { const int x = at % TileOwn::tipWide; o.tip[at / TileOwn::tipWide * 8 + (x >> 3)] |= u32(TileOwn::tip[i + 1]) << ((x & 7) * 4); }
			return;
		}
		o.tipX = x0_; o.tipY = y0_; o.tipHigh = std::min(32, y1_ - y0_ + 1);
		int left = c.many; u8 to[256]; for (int i = 0; i < c.many; ++i) to[i] = i;
		for (; left > 15; --left) {                                        // the cheapest colour into its nearest
			if (halt()) return;
			s64 best = -1; int a_ = 0, b_ = 0; for (int a = 0; a < c.many; ++a) if (to[a] == a) for (int b = 0; b < c.many; ++b) if (b != a && to[b] == b) if (const s64 e = s64(c.n[a]) * near(c.c[a], c.c[b]); best < 0 || e < best) best = e, a_ = a, b_ = b;
			to[a_] = b_; c.n[b_] += c.n[a_];
		}
		u8 number[256]; for (int i = 0, n = 0; i < c.many; ++i) if (to[i] == i) o.tipColours[number[i] = ++n] = c.c[i];
		for (int y = 0; y < o.tipHigh; ++y) for (int x = 0; x < 64 && x0_ + x < 256; ++x) if (const int at = (y0_ + y) * 256 + x0_ + x; on[at]) {
			int b = 0; while (b < c.many - 1 && c.c[b] != old[at]) ++b;
			while (to[b] != b) b = to[b];
			o.tip[y * 8 + (x >> 3)] |= u32(number[b]) << ((x & 7) * 4);
		}
	}
};
struct Sum { u32 a = 1, b = 0; void add(const void *data, u32 bytes) { const u32 *p = static_cast<const u32 *>(data); u32 x = a, y = b; for (u32 i = bytes / 4; i; --i) y += x += *p++; a = x; b = y; } u32 is() const { return a ^ (b << 7 | b >> 25); } };
u32 sumOf(const TileKept &k) { Sum s; s.add(&k.sum + 1, sizeof k - 16); return s.is(); }
} // namespace

bool tileLookMake(const TileTheme &theme, TileKept &to, void *room) {
	static_assert(sizeof(Room) <= TileRoom && !(sizeof(TileKept) & 3));
	static_assert(sizeof(Maker) <= sizeof(Room::maker));
	memset(&to, 0, sizeof to); Room &r = *static_cast<Room *>(room);
	if (!theme.lower) return false;
	Maker *const m = new (r.maker) Maker(theme, to, r); m->all(); if (m->stopped) return false;
	to.mark = TileKept::Mark; to.version = TileKept::Version; to.bytes = sizeof to; to.sum = sumOf(to); return true;
}
bool tileLookGood(const void *data, u32 bytes) {
	if (!data || bytes < sizeof(TileKept)) return false;
	const TileKept &k = *static_cast<const TileKept *>(data); return k.mark == TileKept::Mark && k.version == TileKept::Version && k.bytes == sizeof k && k.sum == sumOf(k);
}
void tileLookOf(const TileKept &k, TileLook &l) {
	l.high = k.high; l.step = k.step; l.mid = k.mid; l.top = k.top; l.shown = k.shown; l.col = k.col; l.cols = k.cols; l.pad = k.pad; l.centre = k.centre; l.frameX = k.frameX; l.frameUp = k.frameUp;
	l.tile = k.tile; l.frame = k.frame; memcpy(l.ink, k.ink, sizeof l.ink);
}
namespace {
// Persona 5: the white rim of its cards on their black, its corners on the way from the key's to the frame's. Softened with 4 x 4 parts of a dot, as upright/wide.py draws it
inline u32 spread(u32 four, u32 base) { u32 n = (four | four << 8) & 0x00FF00FF; n = (n | n << 4) & 0x0F0F0F0F; return n | (((n + 0x0F0F0F0F) >> 4) & 0x01010101) * base; }      // 4 dots of 4 bits; base goes to those that are not clear
inline u32 over(u32 v, u32 under) { if (!v) return under; const u32 h = (v + 0x7F7F7F7F) & 0x80808080; return v | (under & ~(h | (h - (h >> 7)))); }      // 4 dots over 4 others
inline void lineOut(Eight *&to, const u32 *line) { for (int i = 0; i < 64; i += 8) *to++ = *reinterpret_cast<const Eight *>(line + i); }
LOOK_ARM void ownGrown(int part, int high, int wide, u8 *to) {
	static const s16 corner[3][2][6][2] = {      // in tenths of a dot: black, white, the hole
		{{{100, 40}, {350, 54}, {570, 70}, {540, 540}, {300, 520}, {70, 510}}, {{0, 20}, {700, 4}, {2210, 26}, {2190, 340}, {1400, 326}, {10, 364}}},
		{{{110, 120}, {300, 100}, {490, 80}, {520, 460}, {330, 480}, {140, 500}}, {{45, 64}, {840, 44}, {2170, 70}, {2135, 310}, {1390, 296}, {70, 330}}},
		{{{160, 130}, {320, 130}, {480, 130}, {480, 450}, {320, 450}, {160, 450}}, {{95, 110}, {840, 96}, {2120, 114}, {2095, 264}, {1390, 256}, {115, 280}}}};
	const int left = 128 - wide / 2; int px[3][7], py[3][7], slope[3][6];      // in 256ths of a dot
	for (int which = 0; which < 3; ++which) {
		for (int i = 0; i < 7; ++i) { const s16 *const a = corner[which][0][i % 6], *const b = corner[which][1][i % 6]; px[which][i] = (a[0] * 158 + (b[0] - a[0]) * part) * 256 / 1580; py[which][i] = (a[1] * 158 + (b[1] - a[1]) * part) * 256 / 1580; }
		for (int i = 0; i < 6; ++i) slope[which][i] = py[which][i + 1] == py[which][i] ? 0 : (px[which][i + 1] - px[which][i]) * 4096 / (py[which][i + 1] - py[which][i]);
	}
	u8 turns[80] = {}; for (int which = 0; which < 3; ++which) for (int i = 0; i < 6; ++i) if (const int y = (py[which][i] + 159) >> 8; y >= 0 && y < high) turns[y] |= 1 << which;      // lines with a corner in them, or between the one above and them
	int side[3][6], sides[3]; bool look[3] = {true, true, true}; Eight *to_ = reinterpret_cast<Eight *>(to);
	for (int y = 0; y < high; ++y) {
		u32 line[64] = {}; u8 *const q = reinterpret_cast<u8 *>(line) + left; const int at0 = y * 256 - 96;
		const auto lay = [&](int x, int z, int v) { while (x < z && (left + x) & 3) q[x++] = v; for (; x + 4 <= z; x += 4) line[(left + x) >> 2] = v * 0x01010101u; while (x < z) q[x++] = v; };
		for (int which = 0; which < 3; ++which) {
			const int *const X = px[which], *const Y = py[which], *const S = slope[which]; int lo[4], hi[4], l0 = 9999, l1 = 0, h0 = 9999, h1 = 0;       // where it begins and ends in each quarter of the line, in quarters of a dot
			const auto across = [&](int i, int at) { return X[i] + (at - Y[i]) * S[i] / 4096; }; const bool turn = turns[y] >> which & 1;
			if (!turn && look[which]) { sides[which] = 0; for (int i = 0; i < 6; ++i) if ((Y[i] <= at0) != (Y[i + 1] <= at0)) side[which][sides[which]++] = i; }      // the same ones up to the next corner
			look[which] = turn; if (!turn && sides[which] < 2) continue;
			for (int j = 0; j < 4; ++j) {
				const int at = at0 + j * 64; int a = 1 << 20, b = -1;
				if (turn) { for (int i = 0; i < 6; ++i) if ((Y[i] <= at) != (Y[i + 1] <= at)) { const int x = across(i, at); a = std::min(a, x); b = std::max(b, x); } }
				else for (int i = 0; i < sides[which]; ++i) { const int x = across(side[which][i], at); a = std::min(a, x); b = std::max(b, x); }
				if (b < 0) lo[j] = hi[j] = 0; else { lo[j] = std::max(0, (a + 128 + 32) >> 6); hi[j] = std::min(4 * wide, (b + 128 + 32) >> 6); }
				l0 = std::min(l0, lo[j]); l1 = std::max(l1, lo[j]); h0 = std::min(h0, hi[j]); h1 = std::max(h1, hi[j]);
			}
			const auto dots = [&](int x, int z, int n) { if (which == 1) { if (n > 3) lay(x, z, 33 + (n * 6 + 16) / 32); } else if (which ? n > 8 : n >= 8) lay(x, z, 33); };
			const auto soft = [&](int x, int z) {                          // where it is only in part: dots alike in one go
				while (x < z) {
					int n = 0, e = z; for (int j = 0; j < 4; ++j) {
						n += std::max(0, std::min(hi[j], 4 * x + 4) - std::max(lo[j], 4 * x));
						for (const int v : {lo[j], hi[j]}) if (const int c = (v + 3) >> 2, d = v >> 2; d > x) e = std::min(e, d); else if (c > x) e = std::min(e, c);
					}
					dots(x, e, n); x = e;
				}
			};
			const int from = l0 >> 2, end = (h1 + 3) >> 2, in = (l1 + 3) >> 2, out = h0 >> 2;
			if (in >= out) { soft(from, end); continue; }
			if (in - from > 3) soft(from, in); else for (int x = from; x < in; ++x) { int n = 0; for (int j = 0; j < 4; ++j) n += std::clamp(4 * x + 4 - lo[j], 0, 4); dots(x, x + 1, n); }
			lay(in, out, which == 1 ? 32 + 4 : 32 + 1);
			if (end - out > 3) soft(out, end); else for (int x = out; x < end; ++x) { int n = 0; for (int j = 0; j < 4; ++j) n += std::clamp(hi[j] - 4 * x, 0, 4); dots(x, x + 1, n); }
		}
		lineOut(to_, line);
	}
}
} // namespace
LOOK_ARM bool tileLookGrown(const TileTheme &th, const TileKept &k, int step, u8 *to, int &wide, int &high) {
	static const u8 out[10] = {0, 32, 60, 82, 100, 116, 128, 146, 158, 14}, up[10] = {0, 9, 17, 23, 29, 33, 37, 41, 43, 4};      // 64 x 80, 96 x 71, 124 x 63, 146 x 57, 164 x 51, 180 x 47, 192 x 43, 210 x 39, 222 x 37 and 78 x 76
	if (!k.grows || !th.tile || !th.frame || step < 0 || step > 9) return false;
	if (step == 8) {
		high = k.frameRows; wide = 64 + k.frameMore; Eight *q = reinterpret_cast<Eight *>(to);
		for (int y = 0; y < high; ++y) {
			u32 line[64] = {}; const int t = y - k.frameUp;
			if (t >= 0 && t < k.high) for (int c = 0; c < k.cols; ++c) { const u32 v = k.tile[t * k.cols + c]; u32 *const at = line + (k.col + c) * 2; at[0] = spread(v & 0xFFFF, 0x10); at[1] = spread(v >> 16, 0x10); }
			for (int c = 0; c < 32 - (k.frameX >> 3); ++c) if (const u32 v = k.frame[y * 32 + c]) { u32 *const at = line + ((k.frameX >> 3) + c) * 2; at[0] = over(spread(v & 0xFFFF, 0x20), at[0]); at[1] = over(spread(v >> 16, 0x20), at[1]); }
			lineOut(q, line);
		}
		return true;
	}
	const auto part = [&](int all) { return (all * out[step] + 79) / 158; };
	const int left = 96 - part(96 - k.frameLeft), mine = 96 - part(96 - k.tileLeft), more = part(k.tileMore), round = part(k.frameMore), s = k.split, p = k.period;
	wide = 64 + round; if (step && k.flags & TileKept::Own) { high = 80 - up[step]; ownGrown(out[step], high, wide, to); return true; }
	// Line by line, 4 dots at once: the tile and the frame each on a line of their own, then one over the other. What lies on the stack is quick to write, `to` is written once.
	typedef u32 Line[65]; Line tile = {}, whole = {}; const u32 *stands = whole; int y = 0, next = k.flags & TileKept::Own ? k.frameRows : 0; Eight *q = reinterpret_cast<Eight *>(to);      // Persona 5's key: all its lines, its frame is none of them
	const auto lay = [](u32 *line, int x, const u32 *from, int n) {        // n words of dots from column x on, over what is there
		line += x >> 2; const int by = (x & 3) * 8; for (; n; --n, ++line) if (const u32 v = *from++) { line[0] = over(v << by, line[0]); if (by) line[1] = over(v >> (32 - by), line[1]); }
	};
	const auto fill = [](u32 *line, int x, int n, u32 v) {                 // instead of what is there
		if (n <= 0 || !v) return;
		v *= 0x01010101; line += x >> 2; x &= 3; const auto some = [&](u32 mask) { *line = (*line & ~mask) | (v & mask); };
		if (x + n <= 4) { some((0xFFFFFFFF >> (32 - 8 * n)) << (8 * x)); return; }
		if (x) { some(0xFFFFFFFF << (8 * x)); ++line; n -= 4 - x; }
		for (; n >= 4; n -= 4) *line++ = v;
		if (n) some(0xFFFFFFFF >> (32 - 8 * n));
	};
	const int w0 = std::min(left, mine) >> 2, w1 = std::min(64, (std::max(left + 64 + round, mine + 64 + more) + 3) >> 2);      // the words anything stands in
	const u8 *was[2] = {}; int wasUnder = -1; u32 rim[8], mirror[8]; bool any = false;               // what the line above was made from: much in a key is the same for many lines, and is not made again
	const auto row = [&](int f) {                                          // one line of the key, made as wide
		const int t = f - k.keyTile, u = f - 12; const u8 *const from = t >= 0 && t < 64 ? th.tile + t * 32 : nullptr, *const ring = u >= 0 && u < th.frameHigh ? th.frame + u * 16 : nullptr;
		const int ground = step && k.back && t >= 0 ? std::clamp((f == k.rowOf[std::min(next, k.frameRows - 1)] ? next : next - 1) - k.frameUp, 0, k.high - 1) : -1;      // the ground as the nearest line above has it at rest
		const bool sameTile = y && !from == !was[0] && (!from || !memcmp(from, was[0], 32)), sameRing = y && !ring == !was[1] && (!ring || !memcmp(ring, was[1], 16)), sameUnder = ground == wasUnder;
		was[0] = from; was[1] = ring; wasUnder = ground; ++y;
		if (sameTile && sameRing && sameUnder) { lineOut(q, stands); return; }
		if (!sameTile || !sameUnder) {
			for (int i = w0; i <= w1; ++i) tile[i] = 0;
			if (ground >= 0) {                                             // as far from both edges as there
				const u32 *const at = k.tile + ground * k.cols; int a = 0, z = k.cols * 8 - 1;
				while (a < z && !(at[a >> 3] >> ((a & 7) * 4) & 15)) a += a & 7 || at[a >> 3] ? 1 : 8;
				while (z > a && !(at[z >> 3] >> ((z & 7) * 4) & 15)) z -= (z & 7) != 7 || at[z >> 3] ? 1 : 8;
				a = std::min(a, k.cols * 8 - 1); z = std::max(z, a);
				a += k.col * 8 - k.tileLeft; z = k.tileLeft + 64 + k.tileMore - k.col * 8 - z; fill(tile, mine + a, 64 + more - z - a + 1, 16 + k.back);
			}
			if (from) {
				u32 dots[16]; for (int i = 0; i < 16; ++i) { const u32 v = from[2 * i] | from[2 * i + 1] << 8; dots[i] = v ? spread(v, 0x50) : 0; }
				if (!more) lay(tile, mine, dots, 16);
				else {
					const u8 *const d = reinterpret_cast<const u8 *>(dots); const int e = s + p, first = e >> 2; bool plain = true; for (int c = 1; c < p; ++c) plain &= d[s + c] == d[s];
					if (plain) fill(tile, mine + s, more + p, d[s]);
					else {                                                 // the first ones dot by dot, then whole words from a few periods before
						const int again = p & 1 ? 4 * p : p & 2 ? 2 * p : p, end = mine + s + more + p; u8 *const w = reinterpret_cast<u8 *>(tile); int x = mine + s, c = 0; bool full = true; for (int i = 0; i < p; ++i) full &= d[s + i] != 0;
						for (const int by = full ? std::min(end, ((x + 3) & ~3) + again) : end; x < end && (x < by || x & 3); ++x, c = c + 1 == p ? 0 : c + 1) if (d[s + c]) w[x] = d[s + c];
						for (; x + 4 <= end; x += 4) tile[x >> 2] = tile[(x - again) >> 2];
						for (; x < end; ++x) w[x] = w[x - again];
					}
					u32 last[16]; if (e < 64) { for (int i = first; i < 16; ++i) last[i] = dots[i]; last[first] &= 0xFFFFFFFF << (8 * (e & 3)); }
					if (s & 3) dots[s >> 2] &= 0xFFFFFFFF >> (32 - 8 * (s & 3));
					lay(tile, mine, dots, (s + 3) >> 2); if (e < 64) lay(tile, mine + more + first * 4, last + first, 16 - first);
				}
			}
		}
		if (!sameRing) {
			any = false; if (ring) for (int i = 0; i < 8; ++i) {
				u32 v = ring[2 * i] | ring[2 * i + 1] << 8; if (!v) { rim[i] = mirror[7 - i] = 0; continue; }
				any = true; rim[i] = v = spread(v, 0x60); v = (v >> 8 & 0x00FF00FF) | (v & 0x00FF00FF) << 8; mirror[7 - i] = v >> 16 | v << 16;
			}
		}
		stands = tile; if (any) { stands = whole; for (int i = w0; i < w1; ++i) whole[i] = tile[i]; lay(whole, left, rim, 8); fill(whole, left + 32, round, rim[7] >> 24); lay(whole, left + 32 + round, mirror, 8); }
		lineOut(q, stands);
	};
	for (int f = k.keyFirst; f <= k.keyLast;) {                            // the lines that are left out at rest go little by little, each stretch from its first one on
		if (next < k.frameRows && k.rowOf[next] == f) { row(f++); ++next; continue; }
		const int end = next < k.frameRows ? k.rowOf[next] : k.keyLast + 1; for (f += step ? ((end - f) * up[step] + 21) / 43 : 0; f < end; ++f) row(f);
	}
	high = y; return true;
}
LOOK_ARM bool tileLookEdge(const TileKept &k, const u16 *row, const u16 *page, int end, u16 *to, u32 (&other)[6], int was) {
	memset(other, 0, sizeof other); const int wide = tileLookWide(k); if (!k.up || end < k.boxEnd || end > wide) return false;
	int cut = 0; while (cut < TileKept::Rows && k.rowFrom[cut] == cut) ++cut;
	const bool own = k.flags & TileKept::Own;
	// What stands in line y while the box ends at e: the row's picture, the page's, or a line of today's box with the wallpaper beside it
	enum : int { Row = -1, Page = -2 };
	const auto what = [&](int e, int y) {
		const int gone = wide - e; if (e == wide) return int(Row); if (e == k.boxEnd) return int(Page);
		if (y > e) return y > wide + (Bar - wide) * gone / k.up ? int(Row) : int(Page);      // below the box the two may differ as well (its picture may be another one, not only a box on the wallpaper): that goes over from above to below
		return y < cut && !own ? int(Row) : own ? y <= 14 ? y : y >= 62 - gone ? y + gone : 14 + (y - 14) * 48 / (48 - gone) : y + gone;                 // the lines above the cut are the row's to the end
	};
	const bool known = was >= k.boxEnd && was <= wide;
	for (int y = 0; y < Bar; ++y) {
		const int from = what(end, y); if (known && what(was, y) == from) continue;      // it stands there already
		Eight is[16]; const Eight *is_ = is; const Eight *const paper = reinterpret_cast<const Eight *>((from == Row ? row : page) + y * 256);
		if (from < 0) is_ = paper;
		else {
			boxLine(k, k.outline[from], paper, row + from * 256, k.darkRow ? row[(k.darkRow + (y & 1)) * 256 + k.darkFrom] : 0, is);
		}
		Eight *const at = reinterpret_cast<Eight *>(to + y * 256); int n = 0; for (; n < 16; ++n) { const u32 *const a = at[n].w, *const b = is_[n].w; if ((a[0] ^ b[0]) | (a[1] ^ b[1]) | (a[2] ^ b[2]) | (a[3] ^ b[3]) | (a[4] ^ b[4]) | (a[5] ^ b[5]) | (a[6] ^ b[6]) | (a[7] ^ b[7])) break; }
		if (n < 16) { for (; n < 16; ++n) at[n] = is_[n]; other[y >> 5] |= 1u << (y & 31); }
	}
	return true;
}
void tileLookBox(const TileTheme &t, const TileKept &k, u16 *to, u16 *room) {
	t.lower(2, to); memcpy(room, to, TileKept::Rows * 512); t.lower(1, to); ground(k, to);
	if (!k.shutTo) { shortBox(k, to, room); return; }
	u16 *const was = room + TileKept::Rows * 256; const int wide = std::min(64, k.shutTo - k.shutFrom + 1);
	for (int y = 0; y < 96; ++y) for (int x = 0; x < wide; ++x) was[y * 64 + x] = to[y * 256 + k.shutFrom + x];
	shortBox(k, to, room); shut(k, to, [&](int y, int x) { return was[y * 64 + x - k.shutFrom]; });
}
u16 *tileLookPicture(void *room, int which) { Room &r = *static_cast<Room *>(room); return which == 1 ? r.wall : r.box; }
u32 tileLookSum(const TileLookHead &h, const TileKept &k, const u16 *screen) { Sum s; s.add(&h.sum + 1, sizeof h - 16); s.add(&k, sizeof k); s.add(screen, 256 * 192 * 2); return s.is(); }
bool tileLookFileGood(const void *data, u32 bytes) {
	static_assert(sizeof(TileLookFile) == TileLookBytes);
	if (!data || bytes < TileLookBytes) return false;
	const TileLookFile &f = *static_cast<const TileLookFile *>(data);
	return f.head.mark == TileLookHead::Mark && f.head.version == TileKept::Version && f.head.bytes == TileLookBytes && tileLookGood(&f.kept, sizeof f.kept) && f.head.sum == tileLookSum(f.head, f.kept, f.screen);
}
#endif
