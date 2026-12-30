#pragma once
// Where every mark in the top-screen pager goes, across and down.
//
// Pure arithmetic on measured ink boxes: no engine, no globals, no allocation.
// That is deliberate - the host proof compiles this same header and checks the
// numbers it returns against the mock, so what ships and what was reviewed are
// one file rather than two that have to be kept in step by hand.
//
// The boxes and bands handed in are measured on the pixels the strip actually
// lays down - the system font's, or the theme font's for a word the system
// font does not carry - so what is measured is what is drawn. See
// pagerMeasure() in ThemeTextures.cpp. The keyline drawn around
// each element is a 1px dilation generated at stamp time and is deliberately
// NOT part of any box or band here.
//
// ACROSS
//   * each side is [keycap sprite (the skin's own, where the skin puts it)]
//     [the skin's ShoulderL/RTextX inset][chevron][gap][word];
//   * both sides are laid out from their own screen edge inwards with the same
//     inset and the same gap, so the clear space either side of the page label
//     is equal whatever the words measure;
//   * the page label is centred on its VISIBLE INK at x=128, not on its advance
//     box, so it lines up with the centred titles below it;
//   * the words are drawn only if the two translations measure within 3px of
//     ink of each other. Nothing is ever scaled or squashed to make them match.
//
// DOWN - one optical axis for the whole strip
//   The keycap is the anchor, because the skin positions that art and the skin
//   owns it: ShoulderL/RTextY says only WHETHER the menu draws the words, never
//   where. The axis is the vertical centre of the keycap MARK - the disc or
//   letter inside the plate, not the plate - averaged over the two sides so a
//   skin that hangs its two keycaps at different heights still gets one axis.
//   Chevrons, words and the page label are then placed so their own optical
//   centre lands on it.
//
//   "Optical centre" is not the ink box. A word's ink box includes descenders,
//   so centring "Page 1 / 3" on its box pushes the digits visibly high - which
//   is exactly what the old strip did. The band that matters runs from the top
//   ink row down to the BASELINE, and the baseline is found from the string
//   itself with no font tables and no per-theme number: it is the last row
//   still carrying at least half as much ink as the busiest row. Descenders are
//   a few columns wide and fall below that line; x-height, cap and digit rows
//   do not. Measured over every shipped translation of both pager words, plus
//   "Page N / M" at every digit width, that rule returns the same band centre
//   for all of them, so they share one baseline.
//
//   Everything below is in HALF-PIXELS (suffix 2) so a band of even height and
//   a mark of odd height can be compared without rounding either away.

// ----------------------------------------------------------- the DSi strip --
// On the DSi theme the menu now owns every pixel of this strip: the L and R
// marks are the authored tabs the rest of the menu uses, and no skin artwork is
// read or drawn. That removed the chevrons - the owner looked at "< Prev ...
// Next >" beside an L and an R mark and said the arrows were redundant, and
// that a chevron next to a shoulder mark looked wrong - and with them the
// strip's last dependence on a skin shipping the right pair of pictures.
//
// The tab sits where every skin measured already put its keycap plate, x 2..14,
// so the strip keeps its footprint. The word follows one mark-to-word gap
// later, the same gap the bottom bar puts between a mark and its word, in the
// same font.
#define NAV_PAGER_EDGE  2    // tab ink in from the screen edge
#define NAV_PAGER_TAB_W 13   // the authored L / R tab, navButtonMarks.h

#include "pagerChevron.h"
#include "navControlBar.h"

#define PAGER_SCREEN_W 256

struct PagerInkBox {
	int x, y, w, h;
};

// One text element's optical band, in rows relative to its glyph box.
struct PagerBand {
	int top;        // first inked row
	int baseline;   // last row carrying >= half the ink of the busiest row
};

struct PagerPlan {
	bool words;        // both words drawn, or the mark alone on both sides
	int sideWidth;     // mark (+ gap + word) in visible-ink pixels
	int chevronLX;     // ink left edge of the left mark (tab, or legacy chevron)
	int chevronRX;     // ink left edge of the right mark
	int chevronY;      // top row of the mark artwork
	int wordLX;        // ink left edge of "Prev"
	int wordRX;        // ink left edge of "Next"
	int wordY;         // glyph-box top row for both words
	int labelY;        // glyph-box top row for "Page N / M"
	int labelSpace;    // clear width between the two side blocks
	int labelInkX;     // where the page label's ink starts
	bool labelFits;
	int axis2;         // the optical axis, in half-pixels from the top of the screen
};

// ---------------------------------------------------------------- across ---
// How far in from its own screen edge each side block starts. Taking the larger
// of the skin's two anchors, rather than each side's own, is what squares the
// sides up: a skin that authored 18 / 238 is unchanged, and a skin that
// authored them unevenly is mirrored instead of inherited crooked.
static inline int pagerInsetFrom(int shoulderLTextX, int shoulderRTextX) {
	const int right = PAGER_SCREEN_W - shoulderRTextX;
	return shoulderLTextX > right ? shoulderLTextX : right;
}

// Where a word starts on the strip the menu owns: past the tab and its gap.
static inline int pagerOwnedInset(int markWordGap) {
	return NAV_PAGER_EDGE + NAV_PAGER_TAB_W + markWordGap;
}

static inline bool pagerWordsMatch(int prevInkW, int nextInkW) {
	const int diff = prevInkW - nextInkW;
	return prevInkW > 0 && nextInkW > 0 && (diff < 0 ? -diff : diff) <= 3;
}

static inline int pagerSideWidth(int prevInkW, int nextInkW) {
	if (!pagerWordsMatch(prevInkW, nextInkW))
		return PAGER_CHEVRON_W;
	const int wide = prevInkW > nextInkW ? prevInkW : nextInkW;
	return PAGER_CHEVRON_W + PAGER_CHEVRON_WORD_GAP + wide;
}

// The same, for the strip the menu owns: an authored tab and its own gap.
static inline int pagerOwnedSideWidth(int prevInkW, int nextInkW, int markWordGap) {
	if (!pagerWordsMatch(prevInkW, nextInkW))
		return NAV_PAGER_TAB_W;
	const int wide = prevInkW > nextInkW ? prevInkW : nextInkW;
	return NAV_PAGER_TAB_W + markWordGap + wide;
}

// The clear half-width the page label has to live in. 4px of breathing room
// either side of it, mirroring the 4px the old code left against the shoulder
// graphics.
static inline int pagerLabelHalf(int inset, int sideWidth) {
	return PAGER_SCREEN_W / 2 - (inset + sideWidth) - 4;
}

// ------------------------------------------------------------------ down ---
// markTop / markBottom are the keycap MARK's first and last inked rows INSIDE
// its sprite; renderY is where the skin puts that sprite. Half-pixels, so an
// 11-row mark lands on a .5 and a 10-row band lands on a whole number, and the
// two can still be compared exactly.
static inline int pagerMarkAxis2(int renderY, int markTop, int markBottom) {
	return 2 * renderY + markTop + markBottom + 1;
}

// One axis for the strip. Averaging is only ever visible on a skin that hangs
// its two keycaps at different heights; when they match - which is every skin
// seen - this is exactly the keycap centre.
static inline int pagerAxis2(int axisL2, int axisR2) {
	const int sum = axisL2 + axisR2;
	return sum >= 0 ? sum / 2 : -((-sum + 1) / 2);
}

static inline int pagerFloorHalf(int v) {
	return v >= 0 ? v / 2 : -((-v + 1) / 2);
}

// The glyph-box top row that puts a text element's band centre on the axis.
// A band of even height cannot sit exactly on a half-pixel axis, so this lands
// within half a pixel and always on the high side: a word's ink mass sits below
// its cap line, so text set half a pixel high reads level with a filled disc,
// while text set half a pixel low reads as sagging.
static inline int pagerTextY(int axis2, PagerBand band) {
	return pagerFloorHalf(axis2 - band.top - band.baseline - 1);
}

static inline int pagerChevronY(int axis2) {
	return pagerFloorHalf(axis2 - PAGER_CHEVRON_H);
}

// ------------------------------------------------------------------ plan ---
// prev / next / label are the ink boxes of the three strings as printed at x=0;
// prevBand / nextBand / labelBand are their optical bands; labelAdvance is the
// advance width of "Page N / M" (the figure the fits test uses, so this never
// disagrees with pageCounterFits()).
static inline PagerPlan pagerPlan(int inset, int axis2,
                                  PagerInkBox prev, PagerBand prevBand,
                                  PagerInkBox next, PagerBand nextBand,
                                  PagerInkBox label, PagerBand labelBand,
                                  int labelAdvance) {
	PagerPlan p;
	p.axis2 = axis2;
	p.words = pagerWordsMatch(prev.w, next.w);
	p.sideWidth = pagerSideWidth(prev.w, next.w);

	p.chevronLX = inset;
	p.chevronRX = PAGER_SCREEN_W - inset - PAGER_CHEVRON_W;
	p.chevronY = pagerChevronY(axis2);

	p.wordLX = inset + PAGER_CHEVRON_W + PAGER_CHEVRON_WORD_GAP;
	p.wordRX = PAGER_SCREEN_W - inset - PAGER_CHEVRON_W - PAGER_CHEVRON_WORD_GAP - next.w;
	// Both words share one baseline. They are the same font at the same size, so
	// their bands agree; taking the left one keeps that true by construction
	// even if a translation's own ink happened to measure a row differently.
	(void)nextBand;
	p.wordY = pagerTextY(axis2, prevBand);

	p.labelY = pagerTextY(axis2, labelBand);

	const int half = pagerLabelHalf(inset, p.sideWidth);
	p.labelSpace = 2 * half;
	p.labelFits = half > 0 && labelAdvance <= p.labelSpace;
	p.labelInkX = (PAGER_SCREEN_W - label.w) / 2;
	return p;
}

// ------------------------------------------------- plan, the DSi strip ------
// The strip the menu owns. Two differences from the legacy plan above, and only
// two: the mark is the authored tab rather than a chevron, and the three text
// elements are placed from the FONT rather than from their own ink.
//
// `textY` is the glyph-box top row that puts this font's capitals on the bar
// axis (navControlBar.h). That is rule 1 of the alignment spec, and it is what
// makes one baseline hold for every string this strip can be asked to draw: an
// ink-measured baseline moves when a translation has no capital in it, or a
// deeper descender, and it cannot agree with the hint strip - which is the same
// 20 rows on the same screen - unless both are measured the same way. For every
// string shipped today the two rules return the same row, which the host proof
// checks rather than assumes.
static inline PagerPlan pagerOwnedPlan(int markWordGap, int textY,
                                       PagerInkBox prev, PagerInkBox next,
                                       PagerInkBox label, int labelAdvance) {
	PagerPlan p;
	p.axis2 = 2 * NAV_BAR_AXIS + 1;
	p.words = pagerWordsMatch(prev.w, next.w);
	p.sideWidth = pagerOwnedSideWidth(prev.w, next.w, markWordGap);

	p.chevronLX = NAV_PAGER_EDGE;
	p.chevronRX = PAGER_SCREEN_W - NAV_PAGER_EDGE - NAV_PAGER_TAB_W;
	p.chevronY = textY;           // the tab is printed as a glyph; print() centres it

	const int inset = pagerOwnedInset(markWordGap);
	p.wordLX = inset;
	p.wordRX = PAGER_SCREEN_W - inset - next.w;
	p.wordY = textY;
	p.labelY = textY;

	const int half = pagerLabelHalf(NAV_PAGER_EDGE, p.sideWidth);
	p.labelSpace = 2 * half;
	p.labelFits = half > 0 && labelAdvance <= p.labelSpace;
	p.labelInkX = (PAGER_SCREEN_W - label.w) / 2;
	return p;
}
