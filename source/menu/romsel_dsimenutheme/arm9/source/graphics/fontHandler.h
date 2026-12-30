#pragma once

#include "FontGraphic.h"

void fontInit(bool live = false);   // live: another theme in the running menu; what is the same for both stays
class ThemeFilenames;
std::string fontToCopy(ThemeFilenames &theme, bool large);   // that theme's font: into the copy that is being made (""), or the file it has to be read from
bool fontsStay();   // the theme that is set has the letters that are loaded
void fontsLetGo();
void fontColours();                     // of the theme that is set, for both screens; a live fontInit() leaves them to the caller
void fontFilesLook();                   // which files the theme's letters are (tfn()): asked again, not remembered
void fontFileBytes(u32 &small, u32 &large);   // what fontInit() will ask for in one piece each (large 0: the same one)
bool fontKeepLetter(const std::string &text, size_t i);   // Home: letter i of the text stays in the large font's cache; false: the text has no letter i
extern FontGraphic *compactFont;   // ds.nftr, whole and there from the start: also the reading face of Details
void fontHoldText(const std::string *const *strings, size_t count);   // a big font's letters come from the card as they are drawn: these now
// The same for a theme that comes in the running menu: the plain letters now, the rest a piece at a time while fontHoldOwes().
void fontHoldFirst(const std::string *const *strings, size_t count);
bool fontHoldOwes();
void fontHoldStep();
void esrbDescFontInit(bool dsFont);
void esrbDescFontDeinit();

void updateText(bool top, bool copyToScreen = true);
void fitDialogText();
bool sheetRowsNeedMoreRoom(int top, int bottom);
bool sheetTextFits(std::string_view message, int width, int height);
std::u16string sheetFooterText(std::string_view message);
// Code that writes FontGraphic::textBuf itself (not through a print or the
// text queue) says so, so the next updateText() puts it on screen.
// Runs `draw` (prints and updateText(false, false)) on a page nobody is shown and hands that page back, good until the next call;
// null without the room for it. `sheet`: laid out as a dialog's page is. The page on screen, its queue apart, is not touched.
const unsigned char *navTextAhead(void (*draw)(), bool sheet = false);
bool navTextAheadSheet();
inline void fontTextTouched(bool top) { FontGraphic::textTouched[top] = true; }
void updateTextImg(u16* img, bool top);
void clearText(bool top);
void clearText();
void dropQueuedText(bool top);

// `control` is the control-text path - the footer, the hint strips.  Such a
// string is drawn in the system font (navSystemFont.h) when that font carries
// all of it, and anti-aliased in this font when it does not.  Left false
// everywhere else, so titles and body text are drawn exactly as before.
void printSmall(bool top, int x, int y, std::string_view message, Alignment align = Alignment::left, FontPalette palette = FontPalette::regular, bool control = false);
void printSmall(bool top, int x, int y, std::u16string_view message, Alignment align = Alignment::left, FontPalette palette = FontPalette::regular, bool control = false);
void printLarge(bool top, int x, int y, std::string_view message, Alignment align = Alignment::left, FontPalette palette = FontPalette::regular);
void printLarge(bool top, int x, int y, std::u16string_view message, Alignment align = Alignment::left, FontPalette palette = FontPalette::regular);

int calcSmallFontWidth(std::string_view text);
int calcSmallFontWidth(std::u16string_view text);
int calcLargeFontWidth(std::string_view text);
int calcLargeFontWidth(std::u16string_view text);

// Ink widths - first inked column to last - as against the advance box above,
// of CONTROL text: measured on whichever font will draw it (see printSmall).
// The control bars lay themselves out on these; see navControlBar.h.
int calcSmallFontInk(std::string_view text, int *left = nullptr);
int calcSmallFontInk(std::u16string_view text, int *left = nullptr);
int calcCompactFontInk(std::string_view text, int *left = nullptr);
int calcCompactFontInk(std::u16string_view text, int *left = nullptr);

// The glyph-box top row that puts each control face's capitals on the bar axis,
// and the mark-to-word gap in each: one word space of the control text, ink to
// ink.  One axis, row 181, in every bar.
int smallFontCapCentre(void);
int compactFontCapCentre(void);
int smallFontBarY(void);
int compactFontBarY(void);
int smallFontMarkGap(void);
int compactFontMarkGap(void);

int calcSmallFontHeight(std::string_view text);
int calcSmallFontHeight(std::u16string_view text);
int calcLargeFontHeight(std::string_view text);
int calcLargeFontHeight(std::u16string_view text);

u8 smallFontHeight(void);
u8 largeFontHeight(void);
bool themeLettersClosed(int &inner, int &outer);   // both of the theme's faces have letters with an outline of their own, the same levels
int largeFontCapTop(void);
void printCompact(bool top, int x, int y, std::u16string_view text, Alignment align = Alignment::left, FontPalette palette = FontPalette::regular, bool control = false);
void printCompact(bool top, int x, int y, std::string_view text, Alignment align = Alignment::left, FontPalette palette = FontPalette::regular, bool control = false);
int calcCompactFontWidth(std::u16string_view text);
bool compactFontCovers(std::u16string_view text);   // false: kanji, Hangul...: only the full faces write those
int calcCompactSheetFontWidth(std::u16string_view text);
int compactFontHeight();
int compactSheetFontHeight();
void printSheetBody(bool top, int x, int y, int bottom, std::u16string_view message, unsigned age);
void printSheetBody(bool top, int x, int y, int bottom, std::string_view message, unsigned age);

// Small outlined SELECT key, drawn with the same palette as adjacent hints.
void printSelectButton(bool top, int x, int y, FontPalette palette);
#include "navSheetText.h"
