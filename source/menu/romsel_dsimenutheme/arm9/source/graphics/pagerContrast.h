#pragma once

#include <stdint.h>

// The pager's ink and its keyline, DECIDED from the backdrop rather than listed
// per skin.  Like pagerLayout.h, this header is the shipped rule and the proof
// runs it: host-pager-proof/pager_proof.cpp includes this file, so the numbers
// in the log and the pixels on the console come out of one source.
//
// WHY THIS EXISTS AT ALL.  Two things went wrong on the console that no host
// proof before v57q could see.
//
//   1. ONE INK FOR THE WHOLE STRIP.  navigationBackdropLight is the mean over
//      the whole 20-row band, and drawShoulders() picked one ink from it.  On
//      the stock white skin - what a fresh install shows - that band averages
//      125, so the ink is WHITE; but the keycap plates at both ends are white
//      too, so "Prev" and "Next" were drawn white on white and simply were not
//      there, while "Page 1 / 3" sat white on the dark centre band and was
//      fine.  A single number cannot describe a bar that is light at the ends
//      and dark in the middle.  So the ink is decided three times - the left
//      mark and word, the label, the right mark and word - each from the
//      backdrop under itself.  The RULE is unchanged and not restated: light
//      >= PAGER_LUMA_MID takes the dark ink, below it the light one, exactly
//      as loadTopBorderBuffer() has always done.  Only the pixels it is asked
//      about are narrower.  Left and right normally agree, which is what keeps
//      the two sides a mirror of each other.
//
//   2. THE KEYLINE EVERYWHERE.  V54's 1px opposite-shade outline is right over
//      artwork and wrong over a flat bar: on a pastel theme the
//      near-white line floods the counters of a, e, g and P and lightens the
//      words, and over Persona's artwork it is the only reason the number reads
//      at all.  So it is measured for, per cluster, from two numbers:
//
//      busy  the mean absolute difference between HORIZONTALLY adjacent
//            backdrop pixels, and only horizontally.  A line of type is a
//            horizontal object.  It survives a backdrop that changes from row
//            to row, because every glyph crosses the same bands and the word
//            still reads as a word; it is broken up by a backdrop that changes
//            along its length, which puts each letter on a different tone.
//            Measured: the stock white label lies on horizontal bands - busy
//            across 5, down 18 - and reads cleanly bare, while Persona's lies
//            on artwork that changes across the word - busy across 12 - and
//            does not.
//
//      poor  how much of that backdrop, per thousand, comes within
//            PAGER_CONTRAST_FLOOR of the chosen ink: the fraction where the ink
//            would simply disappear.  Relaxing Space's page label crosses the
//            skin's own pale bar - 230 per thousand - and bare white digits
//            vanish into it.
//
//      Either one asks for the outline.  Neither means the ink is safe bare.
//
// WHAT IS MEASURED.  The restored backdrop as it stands the instant before the
// first stamp - after loadTopBorderBuffer()'s band restore and after the keycap
// sprites are down - inside each mark's own INK box.  Not the 1px-wider stamp
// rect: that ring carries keyline only, and on Frutiger Aero and Sky it laps
// onto the keycap sprite's dark edge and reports a contrast failure that is
// under no ink at all.
//
// The keyline is still generated at stamp time from the glyph mask and is still
// never written into textBuf[1], so it still cannot reach pagerInkBox() or
// pagerInkBand() and no measured position moves.  See pagerLayout.h.

#define PAGER_LUMA_MID        155   // loadTopBorderBuffer()'s own midpoint
#define PAGER_BUSY_THRESHOLD    8   // mean |luma(x) - luma(x+1)| along a row
#define PAGER_CONTRAST_FLOOR  120   // luma gap at which the ink stops reading
#define PAGER_POOR_PERMILLE    20   // how much of the backdrop may be that close

// RGB555 without BIT(15); the same three colours V54 and V53b use.
#define PAGER_RGB15(r, g, b) ((uint16_t)((r) | ((g) << 5) | ((b) << 10)))
#define PAGER_INK_DARK       PAGER_RGB15(3, 4, 5)
#define PAGER_INK_LIGHT      PAGER_RGB15(30, 30, 31)
#define PAGER_KEYLINE_DARK   PAGER_RGB15(1, 1, 2)

// The menu's own lightness measure: 3R+6G+B on the 5-bit channels, 0..310 - the
// expression loadTopBorderBuffer() sums for navigationBackdropLight and
// statusBackdropLight, and pagerMarkRows() uses to find the keycap mark.
static inline int nav_pager_luma(uint16_t c) {
	return 3 * (c & 31) + 6 * ((c >> 5) & 31) + ((c >> 10) & 31);
}

#define PAGER_INK_DARK_LUMA   (3 * 3 + 6 * 4 + 5)          /* 38  */
#define PAGER_INK_LIGHT_LUMA  (3 * 30 + 6 * 30 + 31)       /* 301 */

typedef struct {
	int n, sum, lo, hi, edge, pairs, low, high;
} PagerScan;

static inline PagerScan pager_scan_new(void) {
	PagerScan s = {0, 0, 1 << 30, -1, 0, 0, 0, 0};
	return s;
}

// One box of backdrop into the running scan.  Which side of each ink every pixel
// falls on is counted here, so the whole thing is a single pass: the ink itself
// is not known until the mean is.
static inline void pager_scan_box(const uint16_t *dst, int stride, int clipW, int clipH,
                                  int x0, int y0, int w, int h, PagerScan *s) {
	int y, x, ax0, ay0, ax1, ay1;
	if (w <= 0 || h <= 0) return;
	ax0 = x0 < 0 ? 0 : x0;
	ay0 = y0 < 0 ? 0 : y0;
	ax1 = (x0 + w) > clipW ? clipW : (x0 + w);
	ay1 = (y0 + h) > clipH ? clipH : (y0 + h);
	for (y = ay0; y < ay1; ++y) {
		int prev = -1;
		for (x = ax0; x < ax1; ++x) {
			const int v = nav_pager_luma(dst[y * stride + x]);
			++s->n;
			s->sum += v;
			if (v < s->lo) s->lo = v;
			if (v > s->hi) s->hi = v;
			if (v < PAGER_INK_DARK_LUMA + PAGER_CONTRAST_FLOOR) ++s->low;
			if (v > PAGER_INK_LIGHT_LUMA - PAGER_CONTRAST_FLOOR) ++s->high;
			if (prev >= 0) {
				s->edge += (v > prev) ? (v - prev) : (prev - v);
				++s->pairs;
			}
			prev = v;
		}
	}
}

typedef struct {
	uint16_t ink, keyline;
	int outline, light, busy, poor;
} PagerVerdict;

// The control ink and its keyline for one backdrop lightness.  The keyline's
// colour comes from the BACKDROP and never from the ink: its whole job is to be
// the opposite of whatever the glyph has to survive.  blitControlText() calls
// these with navigationBackdropLight - the whole band - exactly as before.
static inline uint16_t nav_control_ink(int light) {
	return (uint16_t)((light >= PAGER_LUMA_MID ? PAGER_INK_DARK : PAGER_INK_LIGHT) | 0x8000);
}

static inline uint16_t nav_control_keyline(int light) {
	return (uint16_t)((light >= PAGER_LUMA_MID ? PAGER_INK_LIGHT : PAGER_KEYLINE_DARK) | 0x8000);
}

// One cluster's verdict.  An empty scan - nothing of this cluster is on screen -
// falls back to the whole band's lightness and draws no outline.
static inline PagerVerdict pager_decide(const PagerScan *s, int fallbackLight) {
	PagerVerdict v;
	v.light = s->n > 0 ? s->sum / s->n : fallbackLight;
	v.ink = nav_control_ink(v.light);
	v.keyline = nav_control_keyline(v.light);
	v.busy = 0;
	v.poor = 0;
	v.outline = 0;
	if (s->n <= 0) return v;
	if (s->pairs) v.busy = s->edge / s->pairs;
	v.poor = 1000 * (v.light >= PAGER_LUMA_MID ? s->low : s->high) / s->n;
	v.outline = (v.busy >= PAGER_BUSY_THRESHOLD || v.poor >= PAGER_POOR_PERMILLE);
	return v;
}
