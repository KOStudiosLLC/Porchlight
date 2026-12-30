#pragma once

#include <array>
#include "fontTileBlocks.h"
#include "../keptRoom.h"
#include <map>
#include <nds.h>
#include <string>
#include <string_view>
#include <vector>

#define tileCacheCount 128

enum class Alignment {
	left,
	center,
	right,
};
enum class FontPalette {
	regular = 0,
	disabled = 1,
	titlebox = 2,
	dialog = 3,
	overlay = 4,
	name = 5,
	dateTime = 6,
	// 7, 8, 9 and 10 belong to gameOverview.cpp, which programs BG_PALETTE
	// entries 28..43 for the case interior and restores them afterwards.
	// The same dialog also programs 48..69 for the two contents pictures,
	// which are drawn in the objects' own colours rather than the theme's,
	// and restores those too.  Nothing else in this menu writes above 47.
	// 11 is the bottom bar's own: its four entries (44..47) are written from
	// the bar's own colour every time the background loads, so the footer
	// reads on a skin whose theme.ini never considered it.  See navFooterInk.h.
	navFooter = 11,
};

// textBuf holds a palette index per pixel: 4 * palette + level, level 1..3.
// On the TOP screen a hollow mark's enclosed interior - its FACE - is written
// too (navButtonMarks.h, the SELECT keycap), so the strips there can paint it
// in their keyline colour. A face carries this bit, which no glyph level can
// set, so a compositor can tell it from the faint level of anti-aliased text.
// The top screen's text buffer is never copied to VRAM as it stands; every
// reader of it composites, and the two that meet faces test this bit.
#define NAV_TEXT_FACE 0x80

struct NavArabicMarkGlyph;

class FontGraphic {
	friend struct ThemePackAccess;   // the prepared theme (themePackIo.cpp) reads and fills the tables below
public:
	// Room for one letter read from the card, the largest there is: 24 x 24 dots at two bits. A smaller buffer does not compile.
	static constexpr u32 LetterBytes = 24 * 24 / 4;
	using Letter = u8[LetterBytes];

private:
	static std::map<char16_t, std::array<char16_t, 3>> arabicPresentationForms;

	static bool isArabic(char16_t c);
	static bool isStrongRTL(char16_t c);
	static bool isWeak(char16_t c);
	static bool isNumber(char16_t c);

	const NavArabicMarkGlyph *arabicMarkGlyph(std::u16string_view text, size_t base, char16_t mark) const;

	FILE* file = nullptr;
	bool useTileCache = false;
	u8 tileOffset = 0;
	u8 tileWidth = 0, tileHeight = 0;
	u16 tileSize = 0;
	int tileAmount = 0;
	u16 questionMark = 0;
	u16 indexCache[tileCacheCount] = {0xFFFF};
	bool cacheAllocated[tileCacheCount] = {false};
	u8 nextCachePos = 0xFF;
	bool cacheKept[tileCacheCount] = {false};   // keep(): never given to another letter
	u8 cacheSlot(u16 index);                    // the letter's place in the cache, read from the card if it is not there
	u8 *fontTiles = nullptr;
	FontTilePieces pieces;                      // a big font without the tile cache: fontTiles is its pool
	u8 *fontWidths = nullptr;
	u16 *fontMap = nullptr;
	u16 *packed = nullptr;                      // the prepared theme's block that holds them (and the tiles, without the tile cache)
	// The row through the middle of this font's capitals, inside the tile.
	// 0 until measured; see capCentreRow().
	u8 capCentre = 0;
	// Whether this font's lettering is bold: -1 until measured; see stemsBold().
	s8 bold = -1;

	u16 getCharIndex(char16_t c);

	// One glyph's packed tile, reading it off the card first on the tile-cache
	// path.
	const u8 *tileFor(u16 index, Letter &scratch);
	bool read(FILE *file, bool must, bool tablesOnly);

	// One authored button mark into textBuf.  See navButtonMarks.h.
	void drawMark(int index, int x, int y, bool top, int palette, int scale = 8);

	// One glyph into textBuf, anti-aliased exactly as the font draws it.
	void blitGlyph(const u8 *tile, u8 *dst, int glyphY, int palette, int scale = 8);

	// Control text the system font can draw whole (navSystemFont.h), placed
	// on this font's own frame: `y` is this font's glyph-box top, so the
	// capitals land on the row this font's capitals would.
	void printControl(int x, int y, bool top, std::u16string_view text, Alignment align, FontPalette palette);

	// v14 emulator diagnostic only: log and suppress the known null-width abort.
	bool diagnosticFontWidthsReady(const char* caller) const;

public:
	static char16_t arabicForm(char16_t current, char16_t prev, char16_t next);
	// The pages themselves. What the VBlank handler reads or writes is pageBuf; everything that draws goes through textBuf, which
	// points there - or, for the bottom screen, to a page being drawn ahead (navTextAhead below) that nobody is shown.
	static u8 KEPT(pageBuf)[2][256 * 192];
	static u8 *textBuf[2];
	static bool ahead() { return textBuf[0] != pageBuf[0]; }
	// Set by every write into textBuf[screen] (here, and fontTextTouched() for
	// code that writes the buffer itself); cleared by updateText() once the
	// bottom buffer is on screen, so an idle pass need not copy 48 KB again.
	static bool textTouched[2];
#ifdef HOME_GUEST_HW
	// Settings and the manual as pages of Home: button marks are the font's own letters there, and a letter has room when
	// its width has, as in those programs (settings/arm9/source/graphics/FontGraphic.cpp).
	static bool plain;
#else
	static constexpr bool plain = false;
#endif

	static std::u16string utf8to16(std::string_view text);

	// must: a font the menu cannot do without; a refused request ends the menu then. Else whole() is false and the font is empty.
	FontGraphic(const char* path, const bool set_useTileCache, const bool must = true);
	bool whole() const { return fontTiles && fontWidths && fontMap; }
#ifndef HOME_GUEST
	explicit FontGraphic(FILE *there);           // what a theme's copy keeps of a font, out of an open file that stays the caller's (themeMake.cpp)
#endif

	~FontGraphic(void);

	// These letters' pictures are read now rather than as they are drawn: the ones a screen without a card must still
	// be able to print (fontHandler.cpp).
	void hold(const std::u16string &text);
	// The same for a font with the letter cache (Home): this one letter is read and stays in it.
	void keep(char16_t c) { if (useTileCache && file) cacheKept[cacheSlot(getCharIndex(c))] = true; }

	u8 height(void) { return tileHeight; }
	// Required row pitch for marked text; unmarked strings keep the native pitch.
	int lineHeight(std::u16string_view text) const;
	int lineHeight(std::string_view text) const { return lineHeight(utf8to16(text)); }
	// Sheet fitting uses eighths, never below 6/8. Keep the source glyphs when
	// the compact face lacks a script; replacing letters with '?' is not fitting.
	static int scaled(int pixels, int scale) { return (pixels * scale + 7) / 8; }
	// Whole-run coverage before a measured UI chooses a face. Uses the same
	// authored marks, Arabic forms and lam-alef ligature as print().
	bool covers(std::u16string_view text, bool control = false);
	// The rows a control string printed at y = 0 can reach: this font's own
	// tile, or further down where the system font's descenders hang below it.
	// What a caller clears and scans when it measures control text in a
	// scratch buffer.
	int controlHeight(void);
	u8 width(void) { return tileWidth + 1; }

	// One letter as this font draws it, for a painter of its own (gameCaseDrawn.cpp). False: this font has no such letter.
	struct Glyph {
		const u8 *tile = nullptr; int w = 0, h = 0, left = 0, advance = 0;
		int level(int x, int y) const {   // 0-3
			if (x < 0 || y < 0 || x >= w || y >= h) return 0;
			const int n = y * w + x;
			return tile[n >> 2] >> ((3 - (n & 3)) * 2) & 3;
		}
	};
	bool glyph(char16_t c, Letter &scratch, Glyph &out);   // scratch: in use as long as `out`

	// The row through the middle of this font's capitals, inside the glyph
	// tile.  Every control bar places its words at 181 - capCentreRow() and
	// its marks on that same centre, so one axis serves every font the menu
	// can load.  Measured once from this font's own H.
	u8 capCentreRow(void);
	// Letters drawn with an outline of their own: the level of the letter and the one of the line round it (navStatusInk.h). False: not such letters.
	bool closedLevels(int &inner, int &outer);

	// Is this font's lettering bold - does a stem carry two whole pixels of
	// ink across?  Measured once.
	bool stemsBold(void);

	// The system font's weight for this face's control text, NAV_SYSFONT_REGULAR
	// or NAV_SYSFONT_BOLD (navSystemFont.h): bold where this face's own
	// lettering is.  So a theme whose font is bold (Persona 5) gets the bold on
	// the bars drawn in its face - the footer and the page strip - while the
	// case's strips, drawn in the menu's own compact face, stay regular.
	int controlWeight(void);

	// `control` is the control-text path: the footer, the hint strips and the
	// page strip.  Such a string is drawn in the system font whenever that
	// font carries every character of it (navSystemFont.h), and in this font,
	// anti-aliased, when it does not; every measurement below follows the
	// same choice, so a bar is laid out on exactly what it draws. Sheets also
	// use it when this face lacks a script carried by the system font.
	int calcWidth(std::string_view text, bool control = false) { return calcWidth(utf8to16(text), control); }
	int calcWidth(std::u16string_view text, bool control = false);

	// The VISIBLE width - first inked column to last - as against calcWidth()'s
	// advance box, with where that ink starts relative to the print position.
	// What a control bar lays itself out on.
	int calcInkWidth(std::string_view text, int *left = nullptr, bool control = false) { return calcInkWidth(utf8to16(text), left, control); }
	int calcInkWidth(std::u16string_view text, int *left = nullptr, bool control = false);

	void print(int x, int y, bool top, int value, Alignment align, FontPalette palette, bool rtl = false, bool control = false) { print(x, y, top, std::to_string(value), align, palette, rtl, control); }
	void print(int x, int y, bool top, std::string_view text, Alignment align, FontPalette palette, bool rtl = false, bool control = false) { print(x, y, top, utf8to16(text), align, palette, rtl, control); }
	void print(int x, int y, bool top, std::u16string_view text, Alignment align, FontPalette palette, bool rtl = false, bool control = false, int scale = 8);
};
