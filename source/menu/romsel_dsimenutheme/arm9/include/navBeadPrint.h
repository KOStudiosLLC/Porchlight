#pragma once
// What is printed on a bead box: the letters of its title, the spine, and the game card's face. The model is
// tools/beads/box_model.py, step for step; both must give the same bytes (tools/host-tests/nav_beads_test.py).
// Lengths are in 1/256 of a picture pixel unless their name says otherwise. The title is first drawn into a mask at two
// pixels to one.
#include "navBeads.h"
#include <algorithm>
#include <string>

namespace NavBeads {
constexpr int Em = 28, LetterW = 32, LetterH = 38, LetterBase = 30, LetterBytes = LetterW * LetterH / 4, MaskW = 236, MaskH = 68, TitleMost = 64;
constexpr int Largest = 31, LargestW = LetterW * Largest / Em + 6, LargestH = LetterH * Largest / Em + 4;   // the largest size a title may have, and one letter of it in the mask
// A face with letters of 28 pixels: 32 x 38, two bits a pixel, column 2 the pen, row 30 the baseline.
struct Letters {
	virtual ~Letters() {}
	virtual int advance(char16_t c) = 0;                   // in quarters of a pixel; below 0: it has no such letter
	virtual bool load(char16_t c, uint8_t *letter) = 0;    // LetterBytes
	virtual void arrange(std::u16string &) {}              // one line, as its letters stand from left to right
};
struct Color { int r, g, b; };
constexpr Color Cream{252, 248, 238};
// Each paper's deep tone (Papers), for the title to stand on.
constexpr Rgb Deep[9] = {{132, 24, 48}, {6, 90, 98}, {190, 66, 22}, {24, 58, 152}, {72, 40, 144}, {160, 30, 98}, {6, 60, 92}, {178, 62, 36}, {20, 22, 68}};
inline Color deepOf(Rgb own) { int k = 0; while (k < 8 && (Papers[k].r != own.r || Papers[k].g != own.g)) ++k; return {Deep[k].r, Deep[k].g, Deep[k].b}; }
inline int within(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline Color wide(uint16_t p) { const auto w = [](int c) { return (c * 527 + 23) >> 6; }; return {w(red(p)), w(green(p)), w(blue(p))}; }
inline Color mix(Color a, Color b, int t) { return {a.r + ((b.r - a.r) * t >> 8), a.g + ((b.g - a.g) * t >> 8), a.b + ((b.b - a.b) * t >> 8)}; }
inline uint16_t pixel(Color c, int x, int y) {
	const int n = Spread[(y & 3) * 4 + (x & 3)];
	const auto q = [n](int v) { return std::min(31, (v * 496 / 255 + n) >> 4); };
	return 0x8000 | q(c.r) | q(c.g) << 5 | q(c.b) << 10;
}
inline int root(uint32_t v) {
	uint32_t r = 0, b = 1u << 30;
	while (b > v) b >>= 2;
	for (; b; b >>= 2) if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1;
	return r;
}
// How far a point lies outside a rounded rectangle w x h that begins at 0,0; inside: below zero.
inline int away(int u, int v, int w, int h, int r) {
	const int x = abs(u - (w >> 1)) - ((w >> 1) - r), y = abs(v - (h >> 1)) - ((h >> 1) - r);
	return (x > 0 && y > 0 ? root(x * x + y * y) : std::max(x, y)) - r;
}
inline int cover(int d) { return within(128 - d, 0, 256); }
struct Print {
	Letters &face;
	alignas(4) uint8_t mask[MaskW * MaskH];
	explicit Print(Letters &f) : face(f) { clear(); }
	void clear() { memset(mask, 0, sizeof(mask)); }
	int length(std::u16string_view t, int size) const { int n = 0; for (const char16_t c : t) n += face.advance(c); return n * size * 16 / 7; }   // 1/256 of a mask pixel
	// Where a second line may begin: after a space, between two letters of a script without spaces; anywhere if there is no such place.
	template <class Each> static void breaks(std::u16string_view t, Each each) {
		const auto solid = [](char16_t c) { return c >= 0x3000 && c < 0xFF00; };
		const int n = t.size(); bool any = false;
		for (int i = 1; i < n; ++i) {
			if (t[i] == u' ') { if (i < n - 1) { any = true; each(i, i + 1); } }
			else if (solid(t[i - 1]) && solid(t[i])) { any = true; each(i, i); }
		}
		if (!any) for (int i = 1; i < n; ++i) each(i, i);
	}
	struct Lines { int size, n; std::u16string line[3]; };
	// room: mask pixels. two: the largest size two lines may have, 0: one line only. A longer title takes three, one size below `least`: that much the mask holds.
	Lines fit(std::u16string_view t, int room, int most, int two, int least) const {
		const int space = room * 256, all = t.size();
		int upTo[TitleMost + 1] = {};   // the advances before each letter, asked for once
		for (int i = 0; i < all && i < TitleMost; ++i) upTo[i + 1] = upTo[i] + face.advance(t[i]);
		const auto length = [&](int from, int to, int size) { return (upTo[to] - upTo[from]) * size * 16 / 7; };
		for (int size = most; size >= least; --size) {
			if (length(0, all, size) <= space) return {size, 1, {std::u16string(t), {}}};
			if (size > two || all < 2) continue;
			int p = 0, q = 0, best = 0;
			breaks(t, [&](int a, int b) {   // a break inside a word of a script without spaces costs extra
				const int w = std::max(length(0, a, size), length(b, all, size)), cost = w + (a == b ? space / 8 : 0);
				if (w <= space && (!p || cost < best)) { best = cost; p = a; q = b; }
			});
			if (p) return {size, 2, {std::u16string(t.substr(0, p)), std::u16string(t.substr(q))}};
		}
		if (two) {
			--least;
			uint8_t end[TitleMost], next[TitleMost]; int n = 0, best = 0, first = 0, second = 0;   // the evenest three; a break inside a word of a script without spaces costs extra
			breaks(t, [&](int a, int b) { if (n < TitleMost) { end[n] = a; next[n++] = b; } });
			for (int i = 0; i < n && length(0, end[i], least) <= space; ++i) for (int j = i + 1; j < n; ++j) {
				if (end[j] <= next[i]) continue;
				const int one = length(0, end[i], least), two = length(next[i], end[j], least), three = length(next[j], all, least);
				if (std::max(two, three) > space) continue;
				const auto square = [](int w) { return (w >> 6) * (w >> 6); };
				const int uneven = square(one) + square(two) + square(three) + ((end[i] == next[i]) + (end[j] == next[j])) * 131072;
				if (!best || uneven < best) { best = uneven; first = i; second = j; }
			}
			if (best) return {least, 3, {std::u16string(t.substr(0, end[first])), std::u16string(t.substr(next[first], end[second] - next[first])), std::u16string(t.substr(next[second]))}};
		}
		Lines out{least, 1, {}};   // too long: fill, then cut
		std::u16string_view rest = t;
		for (int from = 0; two && out.n < 3; ++out.n) {
			int p = 0, q = 0;
			breaks(t, [&](int a, int b) { if (a > from && length(from, a, least) <= space) { p = a; q = b; } });
			if (!p) break;
			out.line[out.n - 1] = t.substr(from, p - from); from = q; rest = t.substr(from);
		}
		while (!rest.empty() && this->length(std::u16string(rest) + u"...", least) > space) rest.remove_suffix(1);
		while (!rest.empty() && rest.back() == u' ') rest.remove_suffix(1);
		out.line[out.n - 1] = std::u16string(rest) + u"...";
		return out;
	}
	// x: where the line begins, 1/256 of a mask pixel; base: the row of its baseline.
	void line(std::u16string_view t, int size, int x, int base) {
		uint8_t letter[LetterBytes], across[LetterH + 1][LargestW]; int8_t col[LargestW * 3], row[LargestH * 3];
		const int k = 1536 * size, y0 = std::max(0, base - LetterBase * size / Em - 1), y1 = std::min(MaskH, base + (LetterH - LetterBase) * size / Em + 2);
		for (int my = y0; my < y1; ++my) for (int j = 0; j < 3; ++j) {
			const int v = ((my - base) * 6 + 2 * j + 1) * Em + LetterBase * 6 * size;
			row[(my - y0) * 3 + j] = v < 0 || v >= LetterH * 6 * size ? LetterH : v / (6 * size);
		}
		memset(across[LetterH], 0, sizeof(across[LetterH]));   // outside the letter
		int pen = 0;
		std::u16string stands(t); face.arrange(stands);
		for (const char16_t c : stands) {
			const int at = x + pen * size * 16 / 7;
			pen += face.advance(c);
			if (c == u' ' || !face.load(c, letter)) continue;
			const int x0 = std::max(0, (at >> 8) - 3), x1 = std::min(MaskW, (at >> 8) + LetterW * size / Em + 2);
			for (int mx = x0; mx < x1; ++mx) for (int i = 0; i < 3; ++i) {
				const int u = ((mx * 6 + 2 * i + 1) * 256 - 6 * at) * Em + 2 * k;
				col[(mx - x0) * 3 + i] = u < 0 || u >= LetterW * k ? LetterW : u / k;
			}
			// Nine places of the letter to a mask pixel: three side by side for each of its rows first, then three rows.
			const int wide = x1 - x0;
			for (int v = 0; v < LetterH; ++v) {
				uint8_t level[LetterW + 1]; const uint8_t *from = letter + v * (LetterW / 4); int any = 0;
				for (int i = 0; i < LetterW / 4; ++i) { const int four = from[i]; any |= four; level[i * 4] = four >> 6; level[i * 4 + 1] = four >> 4 & 3; level[i * 4 + 2] = four >> 2 & 3; level[i * 4 + 3] = four & 3; }
				level[LetterW] = 0;
				if (!any) { memset(across[v], 0, sizeof(across[v])); continue; }
				for (int i = 0; i < wide; ++i) across[v][i] = level[(int)col[i * 3]] + level[(int)col[i * 3 + 1]] + level[(int)col[i * 3 + 2]];
			}
			for (int my = y0; my < y1; ++my) {
				const int8_t *r = row + (my - y0) * 3; const uint8_t *a = across[(int)r[0]], *b = across[(int)r[1]], *c = across[(int)r[2]]; uint8_t *to = mask + my * MaskW + x0;
				for (int i = 0; i < wide; ++i) if (const int got = a[i] + b[i] + c[i]) to[i] = std::min(255, to[i] + got * 255 / 27);
			}
		}
	}
	// How much ink lies on one picture pixel, 0-256: the mask's four whose first is x, y.
	int four(int x, int y) const {
		int t = 0;
		for (const int j : {y, y + 1}) if ((unsigned)j < (unsigned)MaskH) for (const int i : {x, x + 1}) if ((unsigned)i < (unsigned)MaskW) t += mask[j * MaskW + i];
		t >>= 2;
		return t + (t >> 7);
	}
};

// The icon of a program that has none (or one of a single colour): the first letters of its title in beads, on a rounded
// square, in one of seven pairs of colours. Two words: one letter of each; one word: its first two, or one of a script
// without small letters. Uses the mask.
inline bool plainIcon(const uint16_t *icon) {
	int first = -1;
	for (int i = 0; i < 1024; ++i) if (icon[i] & 0x8000) { if (first < 0) first = icon[i]; else if (first != icon[i]) return false; }
	return true;
}
// What an icon leaves open on all sides becomes white: icons are drawn for a light tile, and paper in a face or in
// letters looks like a hole. What is open to the edge stays open; in a figure cut out of the tile (half of the edge is open)
// also what reaches the outside through a corner only: the gap between Rayman's hair and nose, not the inside of a badge.
inline void fillHoles(uint16_t *icon) {
	uint32_t open[32], out[32];
	for (int y = 0; y < 32; ++y) {
		open[y] = 0;
		for (int x = 0; x < 32; ++x) if (!(icon[y * 32 + x] & 0x8000)) open[y] |= 1u << x;
		out[y] = open[y] & (y == 0 || y == 31 ? ~0u : 0x80000001u);
	}
	int edge = __builtin_popcount(open[0]) + __builtin_popcount(open[31]);
	for (int y = 1; y < 31; ++y) edge += __builtin_popcount(open[y] & 0x80000001u);
	const auto reach = [&](uint32_t row) { return edge >= 62 ? row | row << 1 | row >> 1 : row; };
	for (bool more = true; more;) {
		more = false;
		for (int k = 0; k < 64; ++k) {   // down, then up
			const int y = k < 32 ? k : 63 - k;
			uint32_t was = out[y], now = was | ((y ? reach(out[y - 1]) : 0) & open[y]) | ((y < 31 ? reach(out[y + 1]) : 0) & open[y]);
			for (uint32_t next; (next = now | ((now << 1 | now >> 1) & open[y])) != now;) now = next;
			if (now != was) { out[y] = now; more = true; }
		}
	}
	for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) if ((open[y] & ~out[y]) >> x & 1) icon[y * 32 + x] = 0xFFFF;
}
// The first letters of its first two words, or of its one word the first two. They may be letters the title does not hold: "x" gives "X".
inline std::u16string initials(std::u16string_view title) {
	const auto small = [](char16_t c) { return c >= u'A' && c <= u'Z' ? char16_t(c + 32) : c; };
	const auto large = [](char16_t c) { return c >= u'a' && c <= u'z' ? char16_t(c - 32) : c; };
	const auto gap = [](char16_t c) { return c == u' ' || c == u'-' || c == u'_'; };
	std::u16string said; char16_t second = 0; bool begin = true; int word = 0;
	for (const char16_t c : title) {
		if (gap(c)) { begin = true; continue; }
		if (begin) { ++word; if (word <= 2) said += large(c); begin = false; }
		else if (word == 1 && said.size() == 1 && !second) second = c;
	}
	if (word == 1 && second && said[0] < 128) said += small(second);
	return said;
}
inline void letterIcon(Print &p, std::u16string_view title, uint32_t seed, uint16_t *icon) {
	static constexpr Rgb Pairs[7][2] = {{{246, 196, 64}, {60, 62, 130}}, {{250, 246, 236}, {226, 84, 76}}, {{40, 48, 96}, {250, 196, 80}}, {{250, 246, 236}, {40, 150, 140}},
		{{255, 214, 98}, {150, 84, 190}}, {{250, 246, 236}, {60, 120, 214}}, {{60, 44, 70}, {250, 150, 170}}};
	const Rgb ink = Pairs[seed % 7][0], ground = Pairs[seed % 7][1];
	const std::u16string said = initials(title);
	int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
	for (int size = Em; size >= 8; --size) {
		p.clear(); p.line(said, size, 40 * 256, 40);
		x0 = MaskW; y0 = MaskH; x1 = y1 = -1;
		for (int y = 0; y < MaskH; ++y) for (int x = 0; x < MaskW; ++x) if (p.mask[y * MaskW + x] > 120) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
		if (x1 - x0 < 24 && y1 - y0 < 22) break;
	}
	const int left = 16 - ((x1 - x0 + 1) >> 1), top = 16 - ((y1 - y0 + 1) >> 1);
	const auto letter = [&](int x, int y) { x += x0 - left; y += y0 - top; return x >= x0 && x <= x1 && y >= y0 && y <= y1 && p.mask[y * MaskW + x] > 120; };
	const auto bead = [](int r, int g, int b) { return uint16_t(0x8000 | r >> 3 | (g >> 3) << 5 | (b >> 3) << 10); };
	for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
		const int dx = abs(2 * x - 31), dy = abs(2 * y - 31), ax = std::max(0, dx - 19), ay = std::max(0, dy - 19), q = ax * ax + ay * ay;
		icon[y * 32 + x] = letter(x, y) || (q <= 153 && (q >= 97 || dx > 29 || dy > 29)) ? bead(ink.r, ink.g, ink.b) : q > 153 ? 0
			: letter(x - 1, y - 1) ? bead(ground.r * 141 >> 8, ground.g * 141 >> 8, ground.b * 141 >> 8) : bead(ground.r, ground.g, ground.b);
	}
}

// 115 rows -> the 128 of a case's face: row y of it, out of the picture rows tallFrom(y) and the one after (the last: itself).
inline void tallRow(int y, const uint16_t *a, const uint16_t *b, uint16_t *out) {
	const int at = std::max(0, (2 * y + 1) * 115 - 128), f = at & 255;
	for (int x = 0; x < 128; ++x) {
		const int n = Spread[(y & 3) * 4 + (x & 3)];
		const auto q = [&](int k) { return ((((a[x] >> k & 31) * (256 - f) + (b[x] >> k & 31) * f) >> 4) + n) >> 4; };
		out[x] = 0x8000 | q(0) | q(5) << 5 | q(10) << 10;
	}
}
inline int tallFrom(int y) { return std::max(0, (2 * y + 1) * 115 - 128) >> 8; }   // the first of the two picture rows

// The spine, 16 x 128, read from the top down: the box's own colour behind the icon, sinking into its deep tone, the title on that.
struct Spine {
	const Print &print; const uint16_t *icon; const Color own, deep, dark;
	Spine(Print &p, const uint16_t *i, std::u16string_view title, Rgb paper) : print(p), icon(i), own{paper.r, paper.g, paper.b}, deep(deepOf(paper)), dark{deep.r >> 1, deep.g >> 1, deep.b >> 1} {
		p.clear();
		const auto l = p.fit(title, 206, 24, 0, 18);
		p.line(l.line[0], l.size, 6 * 256, (2048 + l.size * 45 + 64) >> 7);
	}
	void row(int y, uint16_t *out) const {
		const int u = y * 256 + 128, t = within((u - 8 * 256) / 14, 0, 256);
		const Color ground = mix(own, deep, t * t * (768 - 2 * t) >> 16);
		for (int x = 0; x < 16; ++x) {
			const int v = (15 - x) * 256 + 128;
			Color c = ground;
			if (y < 17) for (const bool low : {true, false}) {   // the icon, 13 x 13, its shadow half a pixel off
				int hit = 0; Color add{0, 0, 0};
				for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
					const int a = u - 448 - (low ? 128 : 0) + i * 64 - 96, b = v - 384 - (low ? 128 : 0) + j * 64 - 96;
					if (a < 0 || b < 0 || a >= 3328 || b >= 3328) continue;
					const uint16_t k = icon[b * 32 / 3328 * 32 + a * 32 / 3328];
					if (!(k & 0x8000)) continue;
					const Color q = wide(k); ++hit; add = {add.r + q.r, add.g + q.g, add.b + q.b};
				}
				if (hit) c = low ? mix(c, {0, 0, 0}, hit * 8) : mix(c, {add.r / hit, add.g / hit, add.b / hit}, hit * 16);
			}
			else if (y >= 18) {
				const int mx = 2 * (y - 18), my = 2 * (15 - x);
				if (const int k = print.four(mx - 1, my - 1)) c = mix(c, dark, k * 190 >> 8);
				if (const int k = print.four(mx, my)) c = mix(c, Cream, k);
			}
			out[x] = pixel(c, x, y);
		}
	}
};
}
