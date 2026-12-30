#pragma once
// The front of a drawn box: the program's icon laid in beads, one for each of its points, on a pegged board in the box's own colour, seen from
// straight above, the title standing at the foot. It fills the 128 x 128 of the face itself: a texel is 115/128 as high as it is wide. No file is
// read for it. The model is tools/beads/front_model.py: the same icon and title must give the same bytes (tools/host-tests/nav_beads_test.py).
#include "navBeadPrint.h"

namespace NavBeads {
// The light on one bead and on one peg, for the sizes a bead may have: n/d texels wide, m/e high; it repeats after n x m texels. The front takes one of
// the first three, the card's label one of the last two (navBeadInside.h); nothing has the fourth any more.
// bead: 128 is the colour itself; shine: of white; peg: 128 is the board itself; white: laid on the board. Made by tools/beads/front_light.py.
struct BeadSize { uint8_t n, d, m, e; uint16_t at; };
constexpr BeadSize BeadSizes[6] = {{7, 2, 4, 1, 0}, {13, 4, 11, 3, 28}, {3, 1, 10, 3, 171}, {14, 3, 5, 1, 201}, {13, 4, 8, 3, 271}, {3, 1, 5, 2, 375}};
struct BeadLight { uint8_t bead, shine, peg, white; };
constexpr BeadLight BeadLights[390] = {
	// 7/2 x 4/1
	{104, 14, 128, 0}, {143, 16, 128, 0}, {125, 0, 128, 0}, {68, 0, 128, 0}, {140, 29, 128, 0}, {139, 1, 128, 0}, {87, 0, 128, 0}, {139, 14, 128, 0}, {81, 16, 115, 26}, {118, 0, 122, 10}, {133, 0, 128, 0}, {108, 29, 123, 10}, {90, 1, 115, 26}, {122, 0, 127, 0}, {131, 0, 128, 0}, {100, 0, 114, 26}, {130, 0, 114, 10}, {119, 0, 128, 0}, {117, 0, 123, 10}, {110, 0, 111, 26}, {117, 0, 122, 0}, {82, 0, 128, 0}, {119, 0, 127, 0}, {99, 0, 124, 0}, {58, 0, 128, 0}, {109, 0, 128, 0}, {116, 0, 124, 0}, {70, 0, 127, 0},
	// 13/4 x 11/3
	{109, 20, 128, 0}, {141, 13, 128, 0}, {113, 0, 128, 0}, {86, 6, 128, 0}, {141, 26, 128, 0}, {127, 0, 128, 0}, {75, 1, 128, 0}, {139, 32, 128, 0}, {135, 0, 128, 0}, {75, 0, 128, 0}, {131, 30, 128, 0}, {139, 3, 128, 0}, {92, 0, 128, 0}, {137, 11, 128, 0}, {73, 7, 112, 33}, {124, 0, 123, 7}, {134, 4, 128, 0}, {84, 15, 116, 24}, {112, 0, 119, 15}, {133, 0, 128, 0}, {100, 18, 120, 15}, {96, 0, 115, 24}, {130, 0, 128, 0}, {118, 17, 125, 7}, {78, 1, 112, 33}, {124, 0, 126, 0}, {126, 0, 128, 0}, {113, 0, 116, 19}, {127, 0, 119, 3}, {114, 0, 128, 0}, {116, 0, 120, 14}, {129, 0, 115, 8}, {109, 0, 128, 0}, {121, 0, 124, 8}, {125, 0, 113, 14}, {107, 0, 125, 0}, {127, 0, 127, 3}, {119, 0, 113, 19}, {111, 0, 122, 0}, {74, 0, 128, 0}, {131, 0, 128, 0}, {83, 0, 127, 0}, {57, 0, 128, 0}, {128, 0, 128, 0}, {102, 0, 127, 0}, {49, 0, 128, 0}, {115, 0, 128, 0}, {119, 0, 127, 0}, {52, 0, 128, 0}, {95, 0, 128, 0}, {128, 0, 127, 0}, {65, 0, 128, 0}, {131, 29, 128, 0}, {118, 19, 125, 6}, {125, 0, 128, 0}, {115, 9, 128, 0}, {122, 40, 126, 4}, {128, 0, 127, 2}, {104, 1, 128, 0}, {132, 47, 127, 2}, {123, 0, 126, 4}, {102, 0, 128, 0}, {139, 45, 128, 0}, {119, 4, 125, 6}, {111, 0, 128, 0}, {134, 1, 128, 0}, {63, 1, 108, 39}, {127, 0, 120, 9}, {132, 0, 128, 0}, {78, 2, 113, 29}, {111, 0, 114, 19}, {131, 0, 128, 0}, {96, 2, 118, 19}, {92, 0, 111, 29}, {129, 0, 126, 0}, {116, 2, 123, 9}, {71, 0, 108, 39}, {125, 0, 124, 0}, {111, 0, 128, 0}, {132, 0, 122, 6}, {113, 0, 121, 0}, {95, 0, 128, 0}, {129, 0, 124, 4}, {126, 0, 119, 2}, {85, 0, 128, 0}, {128, 0, 127, 2}, {132, 0, 118, 4}, {85, 0, 126, 0}, {123, 0, 128, 0}, {134, 0, 119, 6}, {95, 0, 124, 0}, {84, 5, 128, 0}, {133, 3, 128, 0}, {92, 0, 128, 0}, {64, 1, 128, 0}, {132, 6, 128, 0}, {110, 0, 128, 0}, {53, 0, 128, 0}, {125, 8, 128, 0}, {123, 0, 128, 0}, {58, 0, 128, 0}, {107, 7, 128, 0}, {130, 1, 128, 0}, {73, 0, 128, 0}, {137, 26, 128, 0}, {94, 17, 118, 19}, {126, 0, 126, 3}, {130, 8, 128, 0}, {101, 35, 121, 14}, {118, 0, 124, 8}, {127, 1, 128, 0}, {113, 42, 124, 8}, {108, 0, 121, 14}, {120, 0, 128, 0}, {129, 40, 127, 3}, {98, 3, 118, 19}, {119, 0, 128, 0}, {132, 0, 128, 0}, {89, 0, 111, 33}, {130, 0, 118, 7}, {126, 0, 128, 0}, {97, 0, 115, 24}, {123, 0, 113, 15}, {123, 0, 128, 0}, {108, 0, 120, 15}, {111, 0, 111, 24}, {122, 0, 125, 0}, {121, 0, 125, 7}, {96, 0, 110, 33}, {122, 0, 122, 0}, {87, 0, 128, 0}, {121, 0, 126, 0}, {91, 0, 125, 0}, {71, 0, 128, 0}, {119, 0, 127, 0}, {104, 0, 123, 0}, {63, 0, 128, 0}, {113, 0, 128, 0}, {114, 0, 123, 0}, {63, 0, 127, 0}, {103, 0, 128, 0}, {119, 0, 124, 0}, {75, 0, 126, 0},
	// 3/1 x 10/3
	{114, 25, 128, 0}, {137, 9, 128, 0}, {98, 0, 128, 0}, {133, 7, 127, 2}, {68, 3, 109, 37}, {127, 0, 125, 2}, {116, 0, 128, 0}, {129, 0, 119, 10}, {102, 0, 123, 0}, {90, 7, 128, 0}, {131, 3, 128, 0}, {78, 0, 128, 0}, {135, 25, 127, 1}, {88, 9, 116, 24}, {122, 0, 127, 1}, {128, 0, 127, 1}, {106, 0, 113, 24}, {118, 0, 121, 1}, {81, 0, 128, 0}, {131, 0, 127, 0}, {71, 0, 127, 0}, {132, 31, 128, 0}, {112, 11, 123, 10}, {114, 0, 128, 0}, {132, 0, 127, 2}, {79, 0, 109, 37}, {126, 0, 122, 2}, {93, 0, 128, 0}, {123, 0, 124, 0}, {80, 0, 125, 0},
	// 14/3 x 5/1
	{80, 3, 128, 0}, {148, 20, 128, 0}, {145, 0, 128, 0}, {118, 0, 128, 0}, {52, 0, 128, 0}, {112, 11, 128, 0}, {150, 12, 128, 0}, {142, 0, 128, 0}, {93, 0, 128, 0}, {56, 0, 128, 0}, {138, 19, 128, 0}, {147, 4, 128, 0}, {134, 0, 128, 0}, {68, 0, 128, 0}, {144, 10, 128, 0}, {114, 65, 125, 5}, {99, 1, 119, 18}, {128, 0, 128, 1}, {116, 0, 128, 0}, {142, 36, 128, 0}, {102, 40, 122, 12}, {111, 0, 122, 12}, {127, 0, 128, 0}, {128, 1, 128, 0}, {127, 63, 128, 1}, {95, 12, 119, 18}, {123, 0, 125, 5}, {114, 0, 128, 0}, {141, 0, 128, 0}, {90, 1, 117, 23}, {56, 0, 108, 41}, {134, 0, 118, 9}, {130, 0, 128, 0}, {128, 1, 128, 0}, {69, 1, 110, 36}, {83, 0, 109, 36}, {130, 0, 123, 0}, {133, 0, 128, 0}, {113, 1, 123, 9}, {56, 0, 108, 41}, {110, 0, 112, 23}, {119, 0, 126, 0}, {125, 0, 128, 0}, {127, 0, 125, 5}, {128, 0, 113, 18}, {132, 0, 116, 1}, {96, 0, 128, 0}, {130, 0, 128, 0}, {124, 0, 121, 12}, {137, 0, 113, 12}, {118, 0, 121, 0}, {106, 0, 128, 0}, {128, 0, 128, 1}, {123, 0, 116, 18}, {139, 0, 115, 5}, {100, 0, 125, 0}, {65, 0, 128, 0}, {110, 0, 128, 0}, {114, 0, 126, 0}, {86, 0, 126, 0}, {48, 0, 128, 0}, {83, 0, 128, 0}, {115, 0, 128, 0}, {109, 0, 125, 0}, {69, 0, 127, 0}, {51, 0, 128, 0}, {100, 0, 128, 0}, {116, 0, 127, 0}, {100, 0, 125, 0}, {56, 0, 128, 0},
	// 13/4 x 8/3
	{118, 22, 128, 0}, {128, 14, 125, 5}, {117, 0, 128, 0}, {100, 7, 128, 0}, {130, 29, 126, 4}, {126, 0, 127, 2}, {91, 1, 128, 0}, {132, 35, 127, 2}, {128, 0, 126, 4}, {90, 0, 128, 0}, {130, 33, 128, 0}, {127, 3, 125, 5}, {100, 0, 128, 0}, {132, 1, 128, 0}, {86, 0, 111, 32}, {128, 0, 119, 7}, {127, 0, 128, 0}, {95, 1, 115, 24}, {120, 0, 114, 15}, {124, 0, 128, 0}, {107, 1, 120, 15}, {108, 0, 112, 24}, {123, 0, 126, 0}, {120, 1, 125, 7}, {93, 0, 110, 32}, {121, 0, 123, 0}, {84, 1, 128, 0}, {133, 0, 127, 0}, {92, 0, 126, 0}, {65, 0, 128, 0}, {131, 1, 128, 0}, {110, 0, 125, 0}, {55, 0, 128, 0}, {122, 1, 128, 0}, {123, 0, 125, 0}, {58, 0, 128, 0}, {105, 1, 128, 0}, {130, 0, 126, 0}, {73, 0, 127, 0}, {134, 22, 128, 0}, {95, 14, 119, 19}, {125, 0, 126, 3}, {125, 7, 128, 0}, {103, 29, 121, 14}, {119, 0, 123, 8}, {120, 1, 128, 0}, {115, 35, 124, 8}, {109, 0, 121, 14}, {115, 0, 128, 0}, {129, 33, 126, 3}, {99, 3, 119, 19}, {117, 0, 127, 0}, {122, 0, 128, 0}, {109, 0, 116, 19}, {123, 0, 119, 3}, {110, 0, 128, 0}, {113, 0, 120, 14}, {125, 0, 116, 8}, {104, 0, 128, 0}, {118, 0, 124, 8}, {121, 0, 114, 14}, {103, 0, 126, 0}, {123, 0, 126, 3}, {114, 0, 114, 19}, {108, 0, 123, 0}, {92, 11, 128, 0}, {130, 7, 128, 0}, {98, 0, 128, 0}, {73, 3, 128, 0}, {130, 15, 128, 0}, {113, 0, 128, 0}, {62, 0, 128, 0}, {125, 18, 128, 0}, {122, 0, 128, 0}, {64, 0, 128, 0}, {113, 17, 128, 0}, {128, 1, 128, 0}, {79, 0, 128, 0}, {136, 11, 128, 0}, {74, 7, 112, 32}, {126, 0, 122, 7}, {133, 4, 128, 0}, {86, 15, 116, 24}, {113, 0, 118, 15}, {131, 0, 128, 0}, {101, 18, 120, 15}, {98, 0, 114, 24}, {128, 0, 127, 0}, {120, 17, 125, 7}, {80, 1, 112, 32}, {124, 0, 125, 0}, {99, 0, 128, 0}, {124, 0, 123, 5}, {102, 0, 123, 0}, {85, 0, 128, 0}, {121, 0, 125, 4}, {115, 0, 121, 2}, {77, 0, 128, 0}, {117, 0, 127, 2}, {121, 0, 120, 4}, {77, 0, 127, 0}, {111, 0, 128, 0}, {124, 0, 121, 5}, {86, 0, 125, 0},
	// 3/1 x 5/2
	{120, 24, 128, 0}, {124, 8, 124, 7}, {104, 0, 128, 0}, {128, 0, 127, 2}, {95, 0, 112, 28}, {121, 0, 122, 2}, {91, 5, 128, 0}, {131, 2, 127, 0}, {79, 0, 128, 0}, {134, 19, 127, 2}, {81, 6, 114, 28}, {124, 0, 125, 2}, {102, 0, 128, 0}, {122, 0, 121, 7}, {90, 0, 124, 0},
};

// Towards the foot the board sinks into a deep tone of its own colour, and the title stands on that, straight, as large as it may be. Its letters
// are in `print`, which nothing else may use while rows are drawn.
struct FrontTitle {
	static constexpr int Last = 58, Up = 2 * 110 - Last;   // the last baseline's row in the mask; how far the mask's top lies below the picture's, in mask pixels
	const Print &print; const Color deep, dark; int fade;   // in 1/256 of a picture pixel
	FrontTitle(Print &p, std::u16string_view title, Rgb own) : print(p), deep(deepOf(own)), dark{deep.r >> 1, deep.g >> 1, deep.b >> 1} {
		p.clear();
		const auto l = p.fit(title, 224, Largest, 20, 18);
		const int step = l.size * 136, first = Last - (step * (l.n - 1) >> 7);
		for (int i = 0; i < l.n; ++i) p.line(l.line[i], l.size, (MaskW << 7) - (p.length(l.line[i], l.size) >> 1), first + (step * i >> 7));
		fade = ((Up + first) << 7) - l.size * 91 - 6 * 256;   // it begins 6 above the capitals
	}
	int sunk(int y) const { const int t = within(((2 * y + 1) * 115 - fade) / 7, 0, 256); return t * t * (768 - 2 * t) >> 16; }
	int clear() const { return (fade + 7 * 128) / 230; }   // so many rows of the face are more board than title
	// How much of each texel of a row the letters cover, 0-256.
	void ink(int y, int low, int left, uint16_t *out) const {
		const int at = y * 115 - Up * 64 - low * 64, j = at >> 6, f = at & 63, part[3] = {64 - f, std::min(64, 51 + f), std::max(0, f - 13)};
		uint16_t sum[MaskW] = {};
		for (int k = 0; k < 3; ++k) if (part[k] && (unsigned)(j + k) < (unsigned)MaskH) { const uint8_t *m = print.mask + (j + k) * MaskW; for (int i = 0; i < MaskW; ++i) sum[i] += m[i] * part[k]; }
		for (int x = 0; x < 128; ++x) {
			const int i = 2 * x - 10 - left; uint32_t t = 0;
			if ((unsigned)i < (unsigned)MaskW) t += sum[i];
			if ((unsigned)(i + 1) < (unsigned)MaskW) t += sum[i + 1];
			t = t * 285 >> 16; out[x] = t + (t >> 7);
		}
	}
};

// How far an icon reaches: its first and last row and column.
struct Reach {
	int r0 = 31, r1 = 0, c0 = 31, c1 = 0;
	explicit Reach(const uint16_t *icon) { for (int k = 0; k < 1024; ++k) if (icon[k] & 0x8000) { r0 = std::min(r0, k >> 5); r1 = std::max(r1, k >> 5); c0 = std::min(c0, k & 31); c1 = std::max(c1, k & 31); } }
	int rows() const { return r1 - r0 + 1; }
	int columns() const { return c1 - c0 + 1; }
};
struct Place { const BeadSize &size; int left, top; };   // the texel of the icon's first point

// An icon laid in beads, one for each of its points, on a pegged board of the colour `own`.
struct Laid {
	const Picture &light; const uint16_t *icon; const BeadSize size; const int left, top;
	uint16_t lit[32], board[3];
	struct Column { int8_t bead; uint8_t part, phase; } column[128];
	Laid(const Picture &tables, const uint16_t *i, Rgb own, Place p) : light(tables), icon(i), size(p.size), left(p.left), top(p.top) {
		for (int k = 0; k < 32; ++k) lit[k] = (light.up[k] * 243 >> 8) + 10;
		board[0] = light.up[own.r >> 3]; board[1] = light.up[own.g >> 3]; board[2] = light.up[own.b >> 3];
		for (int x = 0; x < 128; ++x) {
			const int u = x - left, b = floored(u * size.d, size.n);
			column[x] = {(int8_t)b, (uint8_t)std::max(0, (u + 1) * size.d - (b + 1) * size.n), (uint8_t)(u - floored(u, size.n) * size.n)};
		}
	}
	static int floored(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }
	// to(x, colour) for the first `wide` texels of a row.
	template <class To> void row(int y, int wide, To to) const {
		const int v = y - top, j = floored(v * size.e, size.m), low = std::max(0, (v + 1) * size.e - (j + 1) * size.m), all = size.d * size.e, inv = (65536 + all - 1) / all;
		const BeadLight *const phases = BeadLights + size.at + (v - floored(v, size.m) * size.m) * size.n;
		static constexpr uint8_t Cast[3][3] = {{2, 2, 45}, {3, 4, 50}, {5, 6, 58}};   // the beads' shadow, to the lower right
		static constexpr uint16_t None[32] = {};
		const auto beads = [&](int row) { return (unsigned)row < 32u ? icon + row * 32 : None; };
		const uint16_t *const two[2] = {beads(j), beads(j + 1)}, *const above[3] = {beads(floored((v - 2) * size.e, size.m)), beads(floored((v - 4) * size.e, size.m)), beads(floored((v - 6) * size.e, size.m))};
		for (int x = 0; x < wide; ++x) {
			const Column &col = column[x]; const BeadLight &l = phases[col.phase];
			uint32_t r = 0, g = 0, b = 0; int lies = 0;
			for (int q = 0; q < 2; ++q) if (const int high = q ? low : size.e - low) for (int p = 0; p < 2; ++p) {
				const int w = high * (p ? col.part : size.d - col.part), i = col.bead + p;
				if (!w || (unsigned)i >= 32u || !(two[q][i] & 0x8000)) continue;
				const uint16_t k = two[q][i]; lies += w; r += lit[red(k)] * w; g += lit[green(k)] * w; b += lit[blue(k)] * w;
			}
			r = r * inv >> 16; g = g * inv >> 16; b = b * inv >> 16;
			const int bare = (all - lies) * inv >> 8, add = ((3286 + 5 * (r + g + b)) * l.shine >> 13) * (256 - bare) >> 8;
			r = r * l.bead >> 7; g = g * l.bead >> 7; b = b * l.bead >> 7;
			if (bare) {
				int day = 282 - ((x + y) * 57 >> 8);   // from the upper left
				for (int k = 0; k < 3; ++k) if (x >= Cast[k][0]) { const int i = column[x - Cast[k][0]].bead; if ((unsigned)i < 32u && above[k][i] & 0x8000) day = day * Cast[k][2] >> 6; }
				const auto bored = [&](int own) { int q = (own * day >> 8) * l.peg >> 7; q += std::max(0, 1023 - q) * l.white >> 8; return q * bare >> 8; };
				r += bored(board[0]); g += bored(board[1]); b += bored(board[2]);
			}
			const auto tone = [&](uint32_t q) { return (int)light.down[std::min<uint32_t>(1023, q + add)]; };
			to(x, Color{tone(r), tone(g), tone(b)});
		}
	}
};

struct Front {
	static constexpr int Top = 4;   // texels above the icon: one row of pegs
	const FrontTitle title; const Laid laid;
	Front(Print &p, const Picture &tables, const uint16_t *icon, std::u16string_view said, Rgb own) : title(p, said, own), laid(tables, icon, own, place(icon, title.clear() - Top)) {}
	static Place place(const uint16_t *icon, int room) {
		const Reach has(icon); int k = 0;
		while (k < 2 && has.rows() - room * BeadSizes[k].e / BeadSizes[k].m > 4) ++k;   // the largest that keeps all but four of its rows above the title
		const BeadSize &size = BeadSizes[k];
		return {size, ((128 - has.columns() * size.n / size.d) >> 1) - has.c0 * size.n / size.d, Top + std::max(0, (room - has.rows() * size.m / size.e) >> 1) - has.r0 * size.m / size.e};
	}
	void row(int y, uint16_t *out) const {
		const int a = title.sunk(y);
		if (!a) { laid.row(y, 128, [&](int x, Color c) { out[x] = pixel(c, x, y); }); return; }
		uint16_t ink[128], shade[128];
		title.ink(y, 2, 1, shade); title.ink(y, 0, 0, ink);
		const auto told = [&](int x, Color c) {
			if (shade[x]) c = mix(c, title.dark, shade[x] * 190 >> 8);
			if (ink[x]) c = mix(c, Cream, ink[x]);
			out[x] = pixel(c, x, y);
		};
		if (a < 256) laid.row(y, 128, [&](int x, Color c) { told(x, mix(c, title.deep, a)); });
		else for (int x = 0; x < 128; ++x) told(x, title.deep);
	}
};
}
