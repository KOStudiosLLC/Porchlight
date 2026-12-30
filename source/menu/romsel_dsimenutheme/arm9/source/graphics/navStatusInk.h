#pragma once
#include <stdint.h>

// The words of the top bar (date, time, name) on any theme's picture.
//
//   0. What could be read before this rule stays exactly as it was.
//   1. What the theme brings is drawn as it was made, as long as it can be read.
//      Some themes bring letters that carry their own ground: figures on a plate,
//      or with a line all round. Such letters are laid down whole: half of the
//      plate let the picture through behind the figures.
//   2. Ink that cannot be read on its own ground keeps its colour and moves
//      toward light or dark, only as far as reading needs.
//   3. Where no ink holds (artwork with light and dark in it), the ink that
//      holds best gets a line of one dot around it, dark round light ink and
//      light round dark ink. Date and time are one word here: never two inks.
//
// "Can be read" is a contrast of 4.5 to 1 between the ink and nineteen in twenty
// dots of the ground really under the word. Integers only; decided once for a
// theme's picture (a few hundred dots), never per picture shown.

#ifndef NAV_STATUS_INK
#define NAV_STATUS_INK 1            // 0: clock, name and button line as before this file
#endif
#define NAV_STATUS_CONTRAST 45      // tenths

typedef struct {
	uint16_t level[4];              // the colour of each level of the letters
	uint8_t alpha[4];               // and how much of it is laid down, 0..255
	uint16_t line;                  // the line around the ink
	uint8_t outline;                // 1: draw it
	uint8_t moved;                  // 1: not the theme's own colour any more
	uint8_t whole;                  // 1: letters with their own ground, laid down whole
	int worst;                      // tenths: ink against the ground (without the line)
} NavStatusInk;

// Light of one channel, 0..10000 (sRGB).
static inline unsigned nav_ink_lin(unsigned c) {
	static const uint16_t L[32] = {0, 24, 52, 91, 152, 222, 307, 409, 545, 685, 844, 1022, 1248, 1470, 1714, 1981, 2307, 2623,
		2961, 3325, 3763, 4179, 4621, 5089, 5647, 6172, 6724, 7305, 7991, 8632, 9301, 10000};
	return L[c & 31];
}
static inline unsigned nav_ink_light(uint16_t c) {
	return (213 * nav_ink_lin(c) + 715 * nav_ink_lin(c >> 5) + 72 * nav_ink_lin(c >> 10)) / 1000;
}
static inline int nav_ink_contrast(unsigned a, unsigned b) {
	return a > b ? (int)((a + 500) * 10 / (b + 500)) : (int)((b + 500) * 10 / (a + 500));
}

// The ground under one word: its darkest and lightest tone, a dot in twenty left out at either end.
typedef struct { uint16_t bin[33]; int n; } NavInkGround;
static inline void nav_ink_ground_add(NavInkGround *g, uint16_t c) {
	const unsigned v = nav_ink_light(c);
	unsigned lo = 0, hi = 32;       // the tone whose light is the nearest from below
	while (hi - lo > 1) { const unsigned m = (lo + hi) / 2; if (nav_ink_lin(m) <= v) lo = m; else hi = m; }
	++g->bin[lo]; ++g->n;
}
static inline void nav_ink_ground_ends(const NavInkGround *g, unsigned *dark, unsigned *light) {
	const int skip = g->n / 20;
	int i = 0, k = 31, a = 0, b = 0;
	while (i < 31 && (a += g->bin[i]) <= skip) ++i;
	while (k > 0 && (b += g->bin[k]) <= skip) --k;
	*dark = nav_ink_lin((unsigned)i); *light = nav_ink_lin((unsigned)k);
}
// The ink against both ends; between them it is lost somewhere.
static inline int nav_ink_worst(unsigned ink, unsigned dark, unsigned light) {
	if (ink > dark && ink < light) return 10;
	const int a = nav_ink_contrast(ink, dark), b = nav_ink_contrast(ink, light);
	return a < b ? a : b;
}
static inline uint16_t nav_ink_toward(uint16_t c, unsigned to, unsigned step) {     // step of 16
	uint16_t out = 0;
	for (unsigned s = 0; s <= 10; s += 5) {
		const int v = (c >> s) & 31;
		out |= (uint16_t)((unsigned)(v + ((int)to - v) * (int)step / 16) << s);
	}
	return out;
}

// Letters that carry their own ground: one level of the font closed in by another, on all sides.
// m: a line of the font's levels (0..3 in the low bits, 0 = nothing), stride dots a row.
// Gives the two levels (inner, outer), or 0 when the font has no such ground (soft edges, a shadow to one side).
static inline int nav_ink_closed(const uint8_t *m, int stride, int w, int h, int *inner, int *outer) {
	for (int in = 1; in < 4; ++in) {
		int other[4] = {0, 0, 0, 0}, n = 0;
		for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
			if ((m[y * stride + x] & 3) != in) continue;
			for (int k = 0; k < 4; ++k) {
				const int a = x + (k == 0) - (k == 1), b = y + (k == 2) - (k == 3);
				const int v = a < 0 || b < 0 || a >= w || b >= h ? 0 : m[b * stride + a] & 3;
				if (v != in) { ++other[v]; ++n; }
			}
		}
		for (int out = 1; out < 4; ++out)
			if (n && out != in && other[out] * 20 >= n * 19) { *inner = in; *outer = out; return 1; }
	}
	return 0;
}

// palette: the theme's four levels. inner, outer: nav_ink_closed's, or 0. solid: the letters have no soft edge (UsernameEdgeAlpha 0).
// own: the letters are the theme's own; what they have beside the figures (a shadow, an edge) stays as it was made.
static inline NavStatusInk nav_status_ink(const uint16_t *palette, int inner, int outer, int solid, int own, const NavInkGround *ground) {
	NavStatusInk k;
	unsigned dark, light;
	nav_ink_ground_ends(ground, &dark, &light);
	for (int i = 0; i < 4; ++i) k.level[i] = palette[i] & 0x7FFF;
	k.alpha[0] = 0; k.alpha[1] = solid ? 255 : 128; k.alpha[2] = k.alpha[3] = solid ? 255 : 224;
	k.line = 0; k.outline = 0; k.moved = 0; k.whole = 0;
	const unsigned ink = nav_ink_light(k.level[3]);
	k.worst = nav_ink_worst(ink, dark, light);
	if (inner && outer) {
		// Figures on a plate: the plate at half, as it always was, dims the picture under them, and light or dark
		// figures on that are read as well as on the whole plate and lie in the picture instead of on it.
		if (inner == 3 && !solid) {
			const uint16_t two[3] = {k.level[3], (uint16_t)(30 | 30 << 5 | 31 << 10), (uint16_t)(3 | 4 << 5 | 5 << 10)};
			const unsigned plate = nav_ink_light(k.level[outer]);
			unsigned a = 0, b = 0, p = 0;
			while (a < 31 && nav_ink_lin(a) < dark) ++a;
			while (b < 31 && nav_ink_lin(b) < light) ++b;
			while (p < 31 && nav_ink_lin(p) < plate) ++p;
			for (int i = 0; i < 3; ++i) {
				const int c = nav_ink_worst(nav_ink_light(two[i]), nav_ink_lin((a + p) / 2), nav_ink_lin((b + p) / 2));
				if (c >= NAV_STATUS_CONTRAST) { k.moved = i > 0; k.level[3] = two[i]; k.worst = c; return k; }
			}
		}
		const int own = nav_ink_contrast(nav_ink_light(k.level[inner]), nav_ink_light(k.level[outer]));
		if (own >= NAV_STATUS_CONTRAST) { k.alpha[1] = k.alpha[2] = k.alpha[3] = 255; k.worst = own; k.whole = 1; return k; }
	}
	if (k.worst >= NAV_STATUS_CONTRAST) return k;
	const int up = nav_ink_worst(10000, dark, light), down = nav_ink_worst(0, dark, light);
	// The way the ink already leans, if it gets there; else the other; else the better of the two.
	const int leansUp = ink * 2 > dark + light;
	const int toLight = up >= NAV_STATUS_CONTRAST && down >= NAV_STATUS_CONTRAST ? leansUp : up >= down;
	uint16_t c = k.level[3];
	for (unsigned step = 1; step <= 16; ++step) {
		c = nav_ink_toward(k.level[3], toLight ? 31 : 0, step);
		k.worst = nav_ink_worst(nav_ink_light(c), dark, light);
		if (k.worst >= NAV_STATUS_CONTRAST) break;
	}
	k.outline = k.worst < NAV_STATUS_CONTRAST;
	k.line = toLight ? 0 : 0x7FFF;
	k.moved = 1;
	k.level[3] = c; k.alpha[3] = 255;
	if (own) return k;
	k.level[1] = k.level[2] = c;    // the soft edge is less of the same ink
	k.alpha[1] = 104; k.alpha[2] = 184;
	return k;
}

// One ink on one ground, moved only when it is under `keep` (tenths), and then until it reaches NAV_STATUS_CONTRAST.
static inline uint16_t nav_ink_for(uint16_t ink, const NavInkGround *ground, int keep) {
	unsigned dark, light;
	nav_ink_ground_ends(ground, &dark, &light);
	const unsigned own = nav_ink_light(ink);
	if (ground->n <= 0 || nav_ink_worst(own, dark, light) >= keep) return ink & 0x7FFF;
	const int up = nav_ink_worst(10000, dark, light), down = nav_ink_worst(0, dark, light);
	const int toLight = up >= NAV_STATUS_CONTRAST && down >= NAV_STATUS_CONTRAST ? own * 2 > dark + light : up >= down;
	uint16_t c = ink;
	for (unsigned step = 1; step <= 16; ++step) {
		c = nav_ink_toward(ink, toLight ? 31 : 0, step);
		if (nav_ink_worst(nav_ink_light(c), dark, light) >= NAV_STATUS_CONTRAST) break;
	}
	return c;
}

// One dot of a word: x, y in the word's own box (one dot more on every side when k->outline). Most dots of a word's box are empty:
// nav_status_empty tells the loop that this one stays as it is.
static inline int nav_status_empty(const NavStatusInk *k, const uint8_t *m, int stride, int x, int y) { return !k->outline && !(m[y * stride + x] & 3); }
static inline uint16_t nav_status_mix(uint16_t a, uint16_t b, unsigned alpha) {
	if (alpha >= 255) return a & 0x7FFF;
	// A dot of the bar is drawn in the pictures in which a held arrow needs every moment: no division (it is a call here).
	// n * 32897 >> 23 is n / 255 for every n that can come up.
	const unsigned rest = 255 - alpha;
	const unsigned r = ((a & 31) * alpha + (b & 31) * rest + 127) * 32897u >> 23;
	const unsigned g = ((a >> 5 & 31) * alpha + (b >> 5 & 31) * rest + 127) * 32897u >> 23;
	const unsigned l = ((a >> 10 & 31) * alpha + (b >> 10 & 31) * rest + 127) * 32897u >> 23;
	return (uint16_t)(r | g << 5 | l << 10);
}
static inline uint16_t nav_status_dot(const NavStatusInk *k, const uint8_t *m, int stride, int w, int h, int x, int y, uint16_t ground) {
	const int in = x >= 0 && y >= 0 && x < w && y < h, v = in ? m[y * stride + x] & 3 : 0;
	if (k->outline && v < 2) {
		int beside = 0, corner = 0;
		for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
			const int a = x + i, b = y + j;
			if ((!i && !j) || a < 0 || b < 0 || a >= w || b >= h || (m[b * stride + a] & 3) < 2) continue;
			if (i && j) corner = 1; else beside = 1;
		}
		if (beside) ground = nav_status_mix(k->line, ground, 176);      // soft, and softer round the corners
		else if (corner) ground = nav_status_mix(k->line, ground, 80);
	}
	return v ? nav_status_mix(k->level[v], ground, k->alpha[v]) : ground;
}
