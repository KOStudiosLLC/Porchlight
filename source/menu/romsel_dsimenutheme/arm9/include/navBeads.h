#pragma once
// The back of the box of a program without any art: a close-up of its own icon laid in beads, seen by a camera, on coloured paper.
// (The front is navBeadFront.h's.) The light, the shape of every bead and the paper's shadow come from one prepared map
// (nitro:/graphics/beads/map.bin); the icon's colours are put in here, in whole numbers, one row at a time. The model is the designer's beads.py: the same icon and
// title must give the same 128 x 115 pixels, byte for byte (tools/host-tests/nav_beads_test.py).
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string_view>

namespace NavBeads {
constexpr int Width = 128, Height = 115, None = 2047;
constexpr uint32_t CellBytes = 12, MapBytes = 1104 + Width * Height * (CellBytes + 2);
struct Rgb { uint8_t r, g, b; };
constexpr Rgb Papers[9] = {{240, 104, 88}, {84, 196, 168}, {248, 186, 66}, {86, 160, 232}, {158, 130, 224}, {244, 136, 170}, {28, 142, 156}, {240, 226, 198}, {52, 66, 124}};
constexpr uint8_t Spread[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

inline uint32_t crc(std::string_view text, uint32_t c = 0) {
	static constexpr uint32_t Half[16] = {0, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
		0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
	c = ~c;
	for (const char k : text) { c ^= (uint8_t)k; c = c >> 4 ^ Half[c & 15]; c = c >> 4 ^ Half[c & 15]; }
	return ~c;
}
inline int red(uint16_t c) { return c & 31; }
inline int green(uint16_t c) { return c >> 5 & 31; }
inline int blue(uint16_t c) { return c >> 10 & 31; }

// icon: 32 x 32, 15 bits, the top bit set where there is a bead.
// The paper: one of the four of the nine that lie farthest from the icon's rim and colours, settled by the title.
inline Rgb paperFor(const uint16_t *icon, uint32_t title) {
	int off[9];
	// An icon has fifteen colours, and white where it had holes: how often each is there, and at the rim. (Dot by dot for each paper it took milliseconds.)
	struct { uint16_t c, all, rim; } seen[24]; int kinds = 0, last = 0, rims = 0, every = 0;
	const auto count = [&](int i) {
		const uint16_t c = icon[i]; const int x = i & 31, y = i >> 5;
		if (!kinds || seen[last].c != c) { for (last = 0; last < kinds && seen[last].c != c; ++last) {} if (last == kinds) { if (kinds == 24) { last = 0; return false; } seen[kinds++] = {c, 0, 0}; } }
		++seen[last].all; ++every;
		if (x == 0 || x == 31 || y == 0 || y == 31 || !(icon[i - 1] & icon[i + 1] & icon[i - 32] & icon[i + 32] & 0x8000)) { ++seen[last].rim; ++rims; }
		return true;
	};
	for (int i = 0; i < 1024; ++i) if (icon[i] & 0x8000) count(i);
	for (int k = 0; k < 9; ++k) {
		const Rgb p = Papers[k]; uint32_t rim = 0, all = 0;
		for (int i = 0; i < kinds; ++i) {
			const uint16_t c = seen[i].c;
			const int r = p.r - red(c) * 8, g = p.g - green(c) * 8, b = p.b - blue(c) * 8;
			int far = 2 * r * r + 4 * g * g + 3 * b * b;
			far = (far < 90000 ? far : 90000) >> 6;
			all += far * seen[i].all; rim += far * seen[i].rim;
		}
		off[k] = 2 * rim / (rims ? rims : 1) + all / (every ? every : 1);
	}
	int pick = 0;
	for (int n = title % 4; n >= 0; --n) {
		pick = 0;
		for (int k = 1; k < 9; ++k) if (off[k] > off[pick]) pick = k;
		if (n) off[pick] = -1;
	}
	return Papers[pick];
}
// The back is a close-up of the liveliest 12 x 10 beads: how far the icon moves under the camera. room: CloseUpRoom bytes, on a word.
constexpr int CloseUpRoom = 2048 + 32 * 21 * 8;
inline void closeUp(const uint16_t *icon, uint8_t *room, int &mx, int &my) {
	uint8_t *kind = room, *edge = room + 1024;
	uint16_t seen[32]; int kinds = 0;
	for (int i = 0; i < 1024; ++i) {
		const uint16_t c = icon[i];
		kind[i] = edge[i] = 0;
		if (!(c & 0x8000)) continue;
		const uint16_t coarse = red(c) / 3 | (green(c) / 3) << 4 | (blue(c) / 3) << 8;
		int k = 0;
		while (k < kinds && seen[k] != coarse) ++k;
		if (k == kinds && kinds < 31) seen[kinds++] = coarse;
		kind[i] = 1 + (k < 30 ? k : 30);
		for (const int next : {(i & 31) < 31 ? i + 1 : -1, i < 992 ? i + 32 : -1}) {
			if (next < 0 || !(icon[next] & 0x8000)) continue;
			const uint16_t q = icon[next]; int d = abs(red(c) - red(q));
			if (abs(green(c) - green(q)) > d) d = abs(green(c) - green(q));
			if (abs(blue(c) - blue(q)) > d) d = abs(blue(c) - blue(q));
			edge[i] += d < 20 ? d : 20;
		}
	}
	// Twelve beads side by side from every place of every row first, then ten rows of them.
	struct Twelve { uint32_t colours; uint16_t beads, lively; } *const twelve = reinterpret_cast<Twelve *>(room + 2048);
	for (int y = 0; y < 32; ++y) for (int wx = 0; wx < 21; ++wx) {
		Twelve t{0, 0, 0};
		for (int i = y * 32 + wx, end = i + 12; i < end; ++i) if (kind[i]) { ++t.beads; t.lively += edge[i]; t.colours |= 1u << kind[i]; }
		twelve[y * 21 + wx] = t;
	}
	int best = 0; bool any = false;
	for (int wy = 0; wy < 23; ++wy) for (int wx = 0; wx < 21; ++wx) {
		int beads = 0, lively = 0; uint32_t colours = 0;
		for (int y = wy; y < wy + 10; ++y) { const Twelve &t = twelve[y * 21 + wx]; beads += t.beads; lively += t.lively; colours |= t.colours; }
		const int different = __builtin_popcount(colours);
		const int score = lively * 4 + 240 * (different < 8 ? different : 8) - (120 - beads) * 44 - 20 * (abs(wx - 10) + abs(wy - 8));
		if (!any || score > best) { any = true; best = score; mx = wx - 10; my = wy - 11; }
	}
}
// The back's beads: all in the paper's colour, only lighter and darker.
inline void oneColour(const uint16_t *icon, Rgb p, uint16_t *out) {
	int lo = 1 << 20, hi = 0;
	const auto grey = [](uint16_t c) { return red(c) * 77 + green(c) * 151 + blue(c) * 28; };
	for (int i = 0; i < 1024; ++i) if (icon[i] & 0x8000) { const int v = grey(icon[i]); if (v < lo) lo = v; if (v > hi) hi = v; }
	const int wide = hi > lo ? hi - lo : 1;
	for (int i = 0; i < 1024; ++i) {
		if (!(icon[i] & 0x8000)) { out[i] = 0; continue; }
		const int v = (grey(icon[i]) - lo) * 255 / wide, k = 150 + (v < 158 ? v : 158) * 106 / 158, w = v > 158 ? v - 158 : 0;
		const auto tone = [&](int q) { const int t = (q * k >> 8) + (255 - q) * w / 170; return (t < 255 ? t : 255) >> 3; };
		out[i] = 0x8000 | tone(p.r) | tone(p.g) << 5 | tone(p.b) << 10;
	}
}

struct Cell { uint16_t bead[3]; uint8_t part[3], shine, light, none; };
static_assert(sizeof(Cell) == CellBytes, "the map's layout");
inline uint32_t cellsAt(int y) { return 1104 + y * Width * CellBytes; }
inline uint32_t placesAt(int y) { return 1104 + Width * Height * CellBytes + y * Width * 2; }

struct Picture {
	uint16_t up[32];         // the light of a 5-bit colour, 0-1023
	uint8_t down[1024];      // and back, 0-255
	uint16_t icon[1024];   // what is laid: oneColour() of the icon
	uint16_t paper[3];       // the paper's light
	int mx = 0, my = 0;
	// The map's first 1,104 bytes.
	bool head(const uint8_t *map) {
		const uint8_t want[10] = {'B', 'E', 'A', 'D', 2, 0, Width, Height, 32, 8};
		if (memcmp(map, want, sizeof(want))) return false;
		memcpy(up, map + 16, sizeof(up)); memcpy(down, map + 80, sizeof(down));
		return true;
	}
	void onPaper(Rgb p) { paper[0] = up[p.r >> 3]; paper[1] = up[p.g >> 3]; paper[2] = up[p.b >> 3]; }
	uint16_t at(int x, int y) const { x += mx; y += my; return (unsigned)x < 32 && (unsigned)y < 32 ? icon[y * 32 + x] : 0; }
	bool here(int x, int y) const { return at(x >> 2, y >> 2) & 0x8000; }
	void row(const Cell *cell, const uint8_t *place, int y, uint16_t *out) const {
		for (int x = 0; x < Width; ++x, ++cell, place += 2) {
			uint32_t r = 0, g = 0, b = 0, lies = 0;
			int bare = 255;
			for (int n = 0; n < 3; ++n) {
				const int k = cell->bead[n] & 2047, q = cell->bead[n] >> 11;
				if (k == None) continue;
				const uint16_t c = at(k & 31, k >> 5);
				if (!(c & 0x8000)) continue;
				r += up[red(c)] * q; g += up[green(c)] * q; b += up[blue(c)] * q; bare -= cell->part[n]; lies += cell->part[n];
			}
			uint32_t light = 0;
			if (bare > 0) {   // paper is seen: the holes of the beads are dark, and the beads throw a shadow to the lower right
				const int px = place[0] - 64, py = place[1] - 64;
				light = cell->light;
				if (here(px, py)) light >>= 3;
				else if (here(px - 1, py - 1) || here(px - 3, py - 3)) light = light * 17 >> 5;
				else if (here(px - 4, py - 4)) light = light * 24 >> 5;
				light *= bare;
			}
			const uint32_t shine = (cell->shine * lies >> 8) << 2;
			const int n = Spread[(y & 3) * 4 + (x & 3)];
			const auto tone = [&](uint32_t sum, uint32_t own) {
				const uint32_t v = ((sum * 33 >> 5) >> 5) + shine + light * own / 40800u;
				const uint32_t t = (down[v < 1023 ? v : 1023] * 496u / 255u + n) >> 4;
				return t < 31 ? t : 31u;
			};
			out[x] = 0x8000 | tone(r, paper[0]) | tone(g, paper[1]) << 5 | tone(b, paper[2]) << 10;
		}
	}
};
}
