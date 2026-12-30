#pragma once

// Where everything in a control bar goes, across and down.
//
// Like pagerLayout.h, this header is the shipped rule AND the rule the host
// proof runs: the proof compiles this same file, so the numbers in the log and
// the pixels on the console come out of one source rather than two that have to
// be kept in step by hand.
//
// ---------------------------------------------------------------- DOWN ------
// The menu has three control bars - the bottom bar, the top-screen hint strip
// and the top-screen page strip - and each of them is the same 20-row band,
// rows 172..191. Until now each placed its contents its own way, and the three
// disagreed: the bottom bar by font metrics, the hint strip by re-centring each
// group on its own ink box, the page strip on the theme keycap's disc. So a
// mark sat half a pixel below its word in one bar, a whole pixel below it in
// another, and the page strip hung a pixel and a half below both.
//
// One axis instead: row 181, in every bar, on both screens.
//
// Why 181 and not the band's own middle, 181.5: capitals are 9 rows in every
// font the menu loads, and 20 - 9 = 11 spare rows, which will not split evenly.
// Descenders hang below the baseline and nothing hangs above the cap line, so
// the spare row goes underneath - 5 clear rows above the capitals, 6 below. It
// is also where the bottom bar's words already are, so the bar the owner looks
// at most does not move.
//
// A word is placed from its font's cap-height centre (FontGraphic::capCentreRow)
// and never from its own ink, so a label with a descender or a round capital
// keeps the same baseline as one without. A mark is an odd number of rows tall
// and its centre row is that same row (navButtonMarks.h, navMarkTop).
//
// --------------------------------------------------------------- ACROSS -----
// A bar is a row of GROUPS, each a mark and the word it belongs to. Inside a
// group the mark-to-word gap is one word space of that word's own font, ink to
// ink. Between groups the gap is the same for every group, and it is always
// wider than the mark-to-word gap, so a mark plainly belongs to the word on its
// right rather than floating between two words.
//
// The two outer margins are FIXED rather than shared out with the gaps. That is
// the one place this departs from the arithmetic phase 1 sketched, and it is
// deliberate: the bottom bar re-measures itself for every selection, so a
// margin computed from the labels moved the SELECT key 1 to 3 pixels sideways
// as the cursor crossed from a game to a folder to the Back tile - x = 29, 30,
// 31, 28 in the four states measured. A key that moves when you move the cursor
// is a worse defect than a gap that is a pixel off, and the rule the spec
// states - inner gaps all equal, outer margins equal to each other - is met
// either way. So the margin is pinned and the slack goes into the inner gaps,
// which is where the content actually changes.

#include <stdint.h>

#define NAV_BAR_TOP     172
#define NAV_BAR_BOTTOM  191
#define NAV_BAR_AXIS    181   // the one row every bar hangs on

// SELECT is 9 rows and its pixels are not ours to change, so it is placed, not
// centred: top 177 puts its centre row on the axis in every bar.
#define NAV_BAR_SELECT_Y 177
#define NAV_SELECT_W     27
#define NAV_SELECT_H      9

// A group gap must be at least this, so a mark is never as close to the word on
// its left as to its own word. Twice the widest mark-to-word gap.
#define NAV_GROUP_GAP_MIN 8

// The bottom bar's own span: 218 px of usable width starting at x = 19, the
// clear space between the two page-arrow corners.
#define NAV_FOOTER_X 19
#define NAV_FOOTER_W 218
// Pinned outer margin, ink to bar edge. 10 is what the game list - the state
// the menu is in almost all the time - already measured, so that bar does not
// move at all and the other states come to it.
#define NAV_FOOTER_MARGIN 10

// The hint strip's span: 240 px from x = 8. The margin is the preferred one:
// with the system font's words the case's four groups need more of the strip,
// and the margin gives way (navGroupMargin) so the groups keep their 8 px.
#define NAV_HINT_X 8
#define NAV_HINT_W 240
#define NAV_HINT_MARGIN 8

// The glyph-box top row that puts this font's capitals on the axis.
static inline int navBarTextY(int capCentreRow) {
	return NAV_BAR_AXIS - capCentreRow;
}

// Mark to its word, ink to ink: one word space of that word's font. The space
// glyph's advance plus the one pixel of side bearing that always sits between
// two pieces of ink. Control words are the system font (navSystemFont.h), whose
// space is 4, so this is 5 px in every bar - what the bottom bar has always had.
static inline int navMarkWordGap(int spaceAdvance) {
	return spaceAdvance + 1;
}

// The outer margin actually used. The preferred one is pinned, so the SELECT
// key does not move as the cursor changes what the bar says - but a theme with
// a wide font can want more room than the bar has, and then a generous margin is
// paid for out of the gap that groups a mark with its word. So the margin gives
// way first, and it gives way by the WIDEST thing this bar can ever be asked to
// say rather than by what it says right now: computed per state it would move
// again, which is the defect it exists to fix. Measured on Persona's font, whose
// labels are the widest of the three skins installed, this hands back three
// pixels of margin and buys back the group gap.
static inline int navGroupMargin(int width, int preferred, int widestInk, int groups) {
	if (groups < 2)
		return preferred;
	const int room = (width - widestInk - NAV_GROUP_GAP_MIN * (groups - 1)) / 2;
	if (room < 0)
		return 0;
	return room < preferred ? room : preferred;
}

// Inner gap between groups: the slack left after the fixed margins, shared
// equally. `groups` is how many groups are on the bar.
static inline int navGroupGap(int width, int margin, int sumInk, int groups) {
	if (groups < 2)
		return 0;
	const int slack = width - 2 * margin - sumInk;
	return slack < 0 ? 0 : slack / (groups - 1);
}
