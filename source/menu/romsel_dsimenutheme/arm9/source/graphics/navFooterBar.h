#pragma once

#include "navFooterInk.h"

// The bar under the footer's words: the theme's own.
//
// Themes carry the old scroll bar's dots in their bottom backgrounds: forty,
// two by two, five apart, always at the same place, for every one was drawn
// over the stock picture. Words can not stand on them. They used to be hidden
// under a flat plate in the colour of the bar's first row, which looks pasted
// on wherever a bar is shaded, striped or framed. So only the dots go, each
// into the bar beside it, and the bar stays as its author drew it. A bar
// without the dots is not touched.
//
// The plate is kept for a bar the words would not be readable on.
#define NAV_BAR_LEFT  19                 // the columns and rows the words can use
#define NAV_BAR_RIGHT 237
#define NAV_BAR_ROW   173                // the bar's first clean row: the plate's colour
#define NAV_BAR_DOTS  40
#define NAV_BAR_DOT_X 30
#define NAV_BAR_DOT_Y 181

static inline int nav_bar_dotted(const uint16_t *px) {
	int darker = 0, lighter = 0;
	for (int k = 0; k < NAV_BAR_DOTS; ++k) {
		int down = 0, up = 0;
		for (int y = NAV_BAR_DOT_Y; y < NAV_BAR_DOT_Y + 2; ++y) {
			const uint16_t *p = px + y * 256 + NAV_BAR_DOT_X + 5 * k;
			const int l = nav_ink_luma601(p[-1]), r = nav_ink_luma601(p[2]);
			for (int i = 0; i < 2; ++i) {
				const int d = nav_ink_luma601(p[i]);
				down += d < l && d < r;
				up += d > l && d > r;
			}
		}
		darker += down == 4;
		lighter += up == 4;
	}
	return darker >= NAV_BAR_DOTS - 4 || lighter >= NAV_BAR_DOTS - 4;
}

static inline int nav_bar_reads(uint16_t ink, int lo, int hi) {
	const int v = nav_ink_luma601(ink);
	return v - hi >= NAV_FOOTER_CONTRAST_FLOOR || lo - v >= NAV_FOOTER_CONTRAST_FLOOR;
}

// px: the whole 256 x 192 background. Returns the bar's mean colour; *ink is what the words are written in.
// held: *ink is what they are written in on this theme's bar at rest, and it stays as long as it can be read,
// or the words of a red bar went from light to dark when a tile was picked up.
static inline uint16_t nav_footer_bar(uint16_t *px, uint16_t themeInk, int held, uint16_t *ink) {
	if (nav_bar_dotted(px))
		for (int y = NAV_BAR_DOT_Y; y < NAV_BAR_DOT_Y + 2; ++y)
			for (int k = 0; k < NAV_BAR_DOTS; ++k) {
				uint16_t *p = px + y * 256 + NAV_BAR_DOT_X + 5 * k;
				p[0] = p[-1];
				p[1] = p[2];
			}
	// the last row can be a frame's: no word reaches it
	unsigned r = 0, g = 0, b = 0;
	const unsigned n = (191 - NAV_BAR_ROW - 1) * (NAV_BAR_RIGHT - NAV_BAR_LEFT);
	int lo = 255, hi = 0;
	for (int y = NAV_BAR_ROW + 1; y < 191; ++y)
		for (int x = NAV_BAR_LEFT; x < NAV_BAR_RIGHT; ++x) {
			const uint16_t c = px[y * 256 + x];
			const int l = nav_ink_luma601(c);
			if (l < lo) lo = l;
			if (l > hi) hi = l;
			r += c & 31; g += (c >> 5) & 31; b += (c >> 10) & 31;
		}
	const uint16_t mean = (uint16_t)((r / n) | ((g / n) << 5) | ((b / n) << 10));
	if (held && nav_bar_reads(*ink, lo, hi)) return mean;
	*ink = nav_bar_ink(themeInk, mean);
	if (nav_bar_reads(*ink, lo, hi)) return mean;
	// not readable: the plate, in the colours of the bar's first row
	r = g = b = 0;
	for (int x = NAV_BAR_LEFT; x < NAV_BAR_RIGHT; ++x) {
		const uint16_t c = px[NAV_BAR_ROW * 256 + x];
		for (int y = NAV_BAR_ROW + 1; y < 192; ++y) px[y * 256 + x] = c;
		r += c & 31; g += (c >> 5) & 31; b += (c >> 10) & 31;
	}
	const unsigned w = NAV_BAR_RIGHT - NAV_BAR_LEFT;
	const uint16_t plate = (uint16_t)((r / w) | ((g / w) << 5) | ((b / w) << 10));
	*ink = nav_bar_ink(themeInk, plate);
	return plate;
}
