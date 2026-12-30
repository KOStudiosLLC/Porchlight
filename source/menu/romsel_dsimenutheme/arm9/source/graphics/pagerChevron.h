#pragma once
// The top-screen pager's chevron, drawn rather than typed.
//
// It has to be drawn. U+2039 / U+203A are absent from the embedded
// small.nftr entirely, and in the fonts that do carry them neither the
// guillemets nor '<' / '>' are an exact mirror of their partner - checked
// glyph bitmap against reversed glyph bitmap on small.nftr, on the SD
// "Default" pack and on Persona's small-dsi.nftr. A typed chevron therefore
// could not make the two sides identical, which is the whole point of this
// mark. Nothing here is ever scaled: the right-hand chevron is this same
// artwork read column-reversed, so the two sides are identical by
// construction.
//
// Levels are the font's own 0..3 anti-alias levels, so the same blend weights
// that draw the words draw this.

#define PAGER_CHEVRON_W 4
#define PAGER_CHEVRON_H 7

static const unsigned char pagerChevron[PAGER_CHEVRON_H][PAGER_CHEVRON_W] = {
	{0, 0, 2, 3},
	{0, 2, 3, 3},
	{2, 3, 3, 0},
	{3, 3, 0, 0},
	{2, 3, 3, 0},
	{0, 2, 3, 3},
	{0, 0, 2, 3},
};

// Gaps, in visible-ink pixels. The keycap-to-chevron distance is the theme's
// own ShoulderL/RTextX inset, not ours.
#define PAGER_CHEVRON_WORD_GAP 4

// A dead side is the same ink as a live one, closer to the backdrop. Never a
// second hue: the theme art's blue-for-live / pink-for-dead split is exactly
// what this replaces.
#define PAGER_DISABLED_CONTRAST 128 /* of 255 */
