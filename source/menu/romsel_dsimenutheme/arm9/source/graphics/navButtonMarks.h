#pragma once

#include <stdint.h>

// GENERATED - do not hand-edit. Source of truth:
//   ds/rig-responsive/button-marks-20260919/src/families.py, family "Keycap" (Set 1 Outline).
//   Regenerate with the packet's tools/gen_marks.py.
//
// The menu's button marks, drawn from authored pixels instead of thresholded out
// of whatever font the theme happens to load. One family everywhere a mark is
// printed - the bottom bar, both top-screen strips, and every inline string -
// because FontGraphic::print() draws these for the private-use code points the
// menu already uses for marks (U+E000..U+E006, U+E079..U+E07E), so a call site
// does not have to know this file exists.
//
// SIZES (notes/alignment-spec.md R6). Capitals are 9 rows in every font the menu
// loads, so a flat-topped mark is 9 rows - exactly the capitals, exactly SELECT.
// A ring or a plus 9 rows tall READS shorter than a 9-row H beside it, because
// its top and bottom are a short run rather than a full edge; the font itself
// corrects for that by drawing O and S a row taller than H. So round marks are
// 11 rows: the capitals plus one row of overshoot above and below. Every height
// is odd, so every mark owns a centre row, and that row is the axis.
//
// FACES (R13). The top screen paints a 1px keyline beside all ink. A hollow mark
// wider than that 1px moat would be left with backdrop-coloured specks in its
// middle, so its enclosed interior is carried here as a second mask and painted
// in the keyline colour. Computed by flood fill from outside the mark, not by
// hand. The bottom bar has no keyline and is never given a face.
//
// Rows are bitmasks, bit x = column x from the LEFT.

#define NAV_MARK_COUNT 13
#define NAV_MARK_ROWS  139

// The 3px that binds an L tab to an R tab printed straight after it, so the pair
// reads as one control (spec R8: 13 + 3 + 13 = 29). Wider than this and "L R Zoom"
// reads as three separate things instead of one pair and its word.
#define NAV_MARK_LR_KERN 3

typedef struct {
	uint16_t code;   // the private-use code point this mark is printed as
	uint8_t  w, h;   // ink width and height; the advance IS the ink width
	uint8_t  row;    // first row of this mark inside navMarkInk / navMarkFace
} NavMark;

static const NavMark navMarks[NAV_MARK_COUNT] = {
	{0xE000, 11, 11,   0},  // A
	{0xE001, 11, 11,  11},  // B
	{0xE002, 11, 11,  22},  // X
	{0xE003, 11, 11,  33},  // Y
	{0xE004, 13,  9,  44},  // L
	{0xE005, 13,  9,  53},  // R
	{0xE006, 11, 11,  62},  // DPAD
	{0xE079, 11, 11,  73},  // UP
	{0xE07A, 11, 11,  84},  // DOWN
	{0xE07B, 11, 11,  95},  // LEFT
	{0xE07C, 11, 11, 106},  // RIGHT
	{0xE07D, 11, 11, 117},  // UD
	{0xE07E, 11, 11, 128},  // LR
};

static const uint16_t navMarkInk[NAV_MARK_ROWS] = {
	0x00F8, 0x0104, 0x0202, 0x0471, 0x0489, 0x04F9, 0x0489, 0x0489, 0x0202, 0x0104, 0x00F8,
	0x00F8, 0x0104, 0x0202, 0x0479, 0x0489, 0x0479, 0x0489, 0x0479, 0x0202, 0x0104, 0x00F8,
	0x00F8, 0x0104, 0x0202, 0x0489, 0x0451, 0x0421, 0x0451, 0x0489, 0x0202, 0x0104, 0x00F8,
	0x00F8, 0x0104, 0x0202, 0x0489, 0x0451, 0x0421, 0x0421, 0x0421, 0x0202, 0x0104, 0x00F8,
	0x0FF0, 0x100C, 0x1022, 0x1021, 0x1021, 0x1021, 0x11E1, 0x1002, 0x0FFC, 0x01FE, 0x0601,
	0x08F1, 0x1111, 0x10F1, 0x1091, 0x1111, 0x0801, 0x07FE, 0x0070, 0x0088, 0x0088, 0x038E,
	0x0401, 0x0401, 0x0401, 0x038E, 0x0088, 0x0088, 0x0070, 0x0070, 0x00F8, 0x00F8, 0x038E,
	0x0401, 0x0401, 0x0401, 0x038E, 0x0088, 0x0088, 0x0070, 0x0070, 0x0088, 0x0088, 0x038E,
	0x0401, 0x0401, 0x0401, 0x038E, 0x00F8, 0x00F8, 0x0070, 0x0070, 0x0088, 0x0088, 0x038E,
	0x0407, 0x0407, 0x0407, 0x038E, 0x0088, 0x0088, 0x0070, 0x0070, 0x0088, 0x0088, 0x038E,
	0x0701, 0x0701, 0x0701, 0x038E, 0x0088, 0x0088, 0x0070, 0x0070, 0x00F8, 0x00F8, 0x038E,
	0x0401, 0x0401, 0x0401, 0x038E, 0x00F8, 0x00F8, 0x0070, 0x0070, 0x0088, 0x0088, 0x038E,
	0x0707, 0x0707, 0x0707, 0x038E, 0x0088, 0x0088, 0x0070,
};

static const uint16_t navMarkFace[NAV_MARK_ROWS] = {
	0x0000, 0x00F8, 0x01FC, 0x038E, 0x0376, 0x0306, 0x0376, 0x0376, 0x01FC, 0x00F8, 0x0000,
	0x0000, 0x00F8, 0x01FC, 0x0386, 0x0376, 0x0386, 0x0376, 0x0386, 0x01FC, 0x00F8, 0x0000,
	0x0000, 0x00F8, 0x01FC, 0x0376, 0x03AE, 0x03DE, 0x03AE, 0x0376, 0x01FC, 0x00F8, 0x0000,
	0x0000, 0x00F8, 0x01FC, 0x0376, 0x03AE, 0x03DE, 0x03DE, 0x03DE, 0x01FC, 0x00F8, 0x0000,
	0x0000, 0x0FF0, 0x0FDC, 0x0FDE, 0x0FDE, 0x0FDE, 0x0E1E, 0x0FFC, 0x0000, 0x0000, 0x01FE,
	0x070E, 0x0EEE, 0x0F0E, 0x0F6E, 0x0EEE, 0x07FE, 0x0000, 0x0000, 0x0070, 0x0070, 0x0070,
	0x03FE, 0x03FE, 0x03FE, 0x0070, 0x0070, 0x0070, 0x0000, 0x0000, 0x0000, 0x0000, 0x0070,
	0x03FE, 0x03FE, 0x03FE, 0x0070, 0x0070, 0x0070, 0x0000, 0x0000, 0x0070, 0x0070, 0x0070,
	0x03FE, 0x03FE, 0x03FE, 0x0070, 0x0000, 0x0000, 0x0000, 0x0000, 0x0070, 0x0070, 0x0070,
	0x03F8, 0x03F8, 0x03F8, 0x0070, 0x0070, 0x0070, 0x0000, 0x0000, 0x0070, 0x0070, 0x0070,
	0x00FE, 0x00FE, 0x00FE, 0x0070, 0x0070, 0x0070, 0x0000, 0x0000, 0x0000, 0x0000, 0x0070,
	0x03FE, 0x03FE, 0x03FE, 0x0070, 0x0000, 0x0000, 0x0000, 0x0000, 0x0070, 0x0070, 0x0070,
	0x00F8, 0x00F8, 0x00F8, 0x0070, 0x0070, 0x0070, 0x0000,
};

// -1 when this character is not a mark.
static inline int navMarkIndex(uint16_t code) {
	if (code < 0xE000 || code > 0xE07E) return -1;
	for (int i = 0; i < NAV_MARK_COUNT; ++i)
		if (navMarks[i].code == code) return i;
	return -1;
}

// The advance of one mark, including the kern that binds an L tab to an R tab
// printed straight after it. `next` is the following character, 0 at end of string.
static inline int navMarkAdvance(int index, uint16_t next) {
	int w = navMarks[index].w;
	if (navMarks[index].code == 0xE004 && next == 0xE005) w += NAV_MARK_LR_KERN;
	return w;
}

static inline int navMarkInkAt(int index, int x, int y) {
	return (navMarkInk[navMarks[index].row + y] >> x) & 1;
}

static inline int navMarkFaceAt(int index, int x, int y) {
	return (navMarkFace[navMarks[index].row + y] >> x) & 1;
}

// Where this mark's top row goes, given the glyph-box top a string was printed at
// and that font's cap-height centre row inside its tile. The mark's own centre row
// lands on the words' cap-height centre row: spec R2 and R4, mark centre minus cap
// centre = 0.0, in every bar and in every inline string.
static inline int navMarkTop(int index, int glyphY, int capCentreRow) {
	return glyphY + capCentreRow - (navMarks[index].h - 1) / 2;
}

