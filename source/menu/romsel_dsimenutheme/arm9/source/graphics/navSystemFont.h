#pragma once

#include <stddef.h>
#include <stdint.h>

#include "navButtonMarks.h"
#include "navSystemFontData.h"

// The menu's system font: the face every control bar prints its words in.
//
// The owner, 2026-09-22, about the footer's "Menu", "Details" and "Recent":
// the weight jumped from letter to letter and inside a letter (the T of Recent
// darker than the rest), and on an emulator scaled up it was plain to see.
// Those words were the theme's anti-aliased font pushed through a threshold
// (the old fontCrisp.h). A threshold cannot give an even stroke: where the
// anti-aliaser split a stem across two columns it came out two pixels wide,
// and its neighbour came out one.
//
// So the control text is not thresholded any more. It is drawn from a font
// made for one ink level at this size - tools/system-font/glyphs.txt, drawn by
// hand for this project, every stroke one pixel wide, the same way the SELECT
// keycap and the button marks beside it are drawn - and put on the screen
// exactly as drawn. The tables are generated into navSystemFontData.h.
//
// It comes in two weights on one grid: the regular, and a bold for a theme
// whose own lettering is bold (Persona 5), every stem two pixels
// (tools/system-font/glyphs-bold.txt). Same capitals, x-height, baseline and
// accent rows, the same characters; a bold letter is a column wider. A bar
// prints in the weight of the face it is drawn in (FontGraphic::controlWeight):
// the theme's own for the footer and the page strip, the menu's regular
// compact face for the case's strips. It carries Latin, Cyrillic and Greek.
//
// A string the font cannot draw whole - Arabic, Hebrew, Chinese, Japanese,
// Korean, Vietnamese's stacked accents, a letter it does not carry - is not
// drawn half in one font and half in another: FontGraphic prints the whole
// string in the theme's own font, anti-aliased, the way the theme drew it,
// against the real background.
//
// This header is the shipped code AND the code the host tests run: the glyph
// lint, the bar layout test and the before/after renders all compile it, so
// what they measure is what the console draws.
//
// Plain integer C++, no allocation, no libnds. Strings are UTF-16 code units,
// as FontGraphic holds them.

// Vertical frame. Rows are counted from the BASELINE, the row the capitals
// stand on. The capitals are NAV_SYSFONT_CAP rows, so their middle row - the
// row a control bar hangs everything on - is this many rows above it.
#define NAV_SYSFONT_CAP_CENTRE ((NAV_SYSFONT_CAP - 1) / 2)

// The two weights, as the tables index them.
#define NAV_SYSFONT_REGULAR 0
#define NAV_SYSFONT_BOLD    1

struct NavSysGlyph {
	int w, h;       // the ink box; the tables are tight, so both edges carry ink
	int top;        // the box's first row, relative to the baseline
	int advance;    // pen movement before the stem rule: width + tracking, or a space
	bool stemLeft, stemRight;   // that edge is a straight stem (n h l u H M ...)
	int bits;       // the box's first pixel in navSysFontBits, in bits
};

// Index of `code` in the tables, or -1 when the font does not carry it.
static inline int navSysFontIndex(char16_t code) {
	int lo = 0, hi = NAV_SYSFONT_COUNT - 1;
	while (lo <= hi) {
		const int mid = (lo + hi) >> 1;
		const uint16_t c = navSysFontCode[mid];
		if (c == (uint16_t)code)
			return mid;
		if (c < (uint16_t)code)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return -1;
}

static inline NavSysGlyph navSysFontGlyph(int index, int weight) {
	weight = weight == NAV_SYSFONT_BOLD ? NAV_SYSFONT_BOLD : NAV_SYSFONT_REGULAR;
	const uint16_t m = navSysFontMetric[weight][index];
	NavSysGlyph g;
	g.w = m & 15;
	g.h = (m >> 4) & 15;
	g.top = (int)((m >> 8) & 15) - NAV_SYSFONT_TOP_BIAS;
	g.advance = g.w ? g.w + NAV_SYSFONT_TRACKING : NAV_SYSFONT_SPACE;
	g.stemLeft = (m >> 12) & 1;
	g.stemRight = (m >> 13) & 1;
	g.bits = navSysFontOffset[weight][index];
	return g;
}

// One pixel of a glyph's box, (0,0) its top left.
static inline int navSysFontInk(const NavSysGlyph &g, int x, int y) {
	const int i = g.bits + y * g.w + x;
	return (navSysFontBits[i >> 3] >> (i & 7)) & 1;
}

// Can the whole string be drawn in the system font? The authored button marks
// and line breaks are part of every control string and always can. Both
// weights carry the same characters, so the answer is the same in either.
static inline bool navSysFontCovers(const char16_t *s, size_t n) {
	for (size_t i = 0; i < n; ++i) {
		if (s[i] == u'\n' || navMarkIndex((uint16_t)s[i]) >= 0)
			continue;
		if (navSysFontIndex(s[i]) < 0)
			return false;
	}
	return true;
}

// Pen movement of one character, as navSysTextDraw() moves it. `next` is the
// character after it, 0 at the end: an L tab binds to an R tab after it, and
// two straight stems side by side (n|u, i|l, H|i) get one more clear column
// than anything else, so "nu" does not crowd while "oo" does not drift apart.
static inline int navSysCharAdvance(char16_t c, char16_t next, int weight) {
	const int mark = navMarkIndex((uint16_t)c);
	if (mark >= 0)
		return navMarkAdvance(mark, (uint16_t)next);
	const int index = navSysFontIndex(c);
	if (index < 0)
		return 0;
	const NavSysGlyph g = navSysFontGlyph(index, weight);
	if (g.stemRight && next) {
		const int n = navSysFontIndex(next);
		if (n >= 0 && navSysFontGlyph(n, weight).stemLeft)
			return g.advance + 1;
	}
	return g.advance;
}

// The advance box of a line: what an alignment centres. Line breaks add nothing.
static inline int navSysTextWidth(const char16_t *s, size_t n, int weight) {
	int x = 0;
	for (size_t i = 0; i < n; ++i) {
		if (s[i] == u'\n')
			continue;
		x += navSysCharAdvance(s[i], i + 1 < n ? s[i + 1] : 0, weight);
	}
	return x;
}

// The VISIBLE extent - first inked column to last - and where that ink starts
// relative to the pen. What the control bars lay themselves out on. Exact, and
// with no rasterising: every glyph box is tight, and so is every mark.
static inline int navSysTextInk(const char16_t *s, size_t n, int *leftOut, int weight) {
	int x = 0, left = -1, right = 0;
	for (size_t i = 0; i < n; ++i) {
		if (s[i] == u'\n')
			continue;
		const char16_t next = i + 1 < n ? s[i + 1] : 0;
		const int mark = navMarkIndex((uint16_t)s[i]);
		const int w = mark >= 0 ? navMarks[mark].w
		            : navSysFontIndex(s[i]) >= 0 ? navSysFontGlyph(navSysFontIndex(s[i]), weight).w : 0;
		if (w > 0) {
			if (left < 0)
				left = x;
			right = x + w;
		}
		x += navSysCharAdvance(s[i], next, weight);
	}
	if (leftOut)
		*leftOut = left < 0 ? 0 : left;
	return left < 0 ? 0 : right - left;
}

// One line into an 8-bit buffer (FontGraphic::textBuf is 256 x 192): every
// glyph pixel as `ink`, and the enclosed face of a hollow mark as `face` where
// `face` is not 0. `baseline` is the row the capitals stand on; a mark's own
// centre row goes on the capitals' centre row, as it does in every bar.
// Clipped to the buffer a pixel at a time. Line breaks are the caller's. The
// marks are the same in both weights; the letters are `weight`'s.
static inline void navSysTextDraw(uint8_t *buf, int bufW, int bufH, int x, int baseline,
                                  const char16_t *s, size_t n, uint8_t ink, uint8_t face, int weight) {
	const int capCentre = baseline - NAV_SYSFONT_CAP_CENTRE;
	for (size_t i = 0; i < n; ++i) {
		if (s[i] == u'\n')
			continue;
		const char16_t next = i + 1 < n ? s[i + 1] : 0;
		const int mark = navMarkIndex((uint16_t)s[i]);
		if (mark >= 0) {
			const int w = navMarks[mark].w, h = navMarks[mark].h;
			const int top = capCentre - (h - 1) / 2;
			for (int row = 0; row < h; ++row) {
				const int py = top + row;
				if (py < 0 || py >= bufH)
					continue;
				for (int col = 0; col < w; ++col) {
					const int px = x + col;
					if (px < 0 || px >= bufW)
						continue;
					if (navMarkInkAt(mark, col, row))
						buf[py * bufW + px] = ink;
					else if (face && navMarkFaceAt(mark, col, row))
						buf[py * bufW + px] = face;
				}
			}
		} else {
			const int index = navSysFontIndex(s[i]);
			if (index >= 0) {
				const NavSysGlyph g = navSysFontGlyph(index, weight);
				for (int row = 0; row < g.h; ++row) {
					const int py = baseline + g.top + row;
					if (py < 0 || py >= bufH)
						continue;
					for (int col = 0; col < g.w; ++col) {
						const int px = x + col;
						if (px >= 0 && px < bufW && navSysFontInk(g, col, row))
							buf[py * bufW + px] = ink;
					}
				}
			}
		}
		x += navSysCharAdvance(s[i], next, weight);
	}
}
