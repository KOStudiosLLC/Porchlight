// What a page of wide tiles (tilePage.h) needs from a theme: tile, frame, short title box and the letters' colours, worked out of the theme's own pictures.
// It knows no menu, no theme by name and no card. tileLookMake() is the work, once for each theme; TileKept is flat and can lie on the card as it is.
#pragma once
#include "tilePage.h"

struct TileTheme {
	void (*lower)(int which, u16 *to);      // the lower screen's whole picture, 256 x 192: 1 without the title box, 2 with it
	const u8 *tile, *frame, *tip;           // 4 bits a dot, the left one low: 64 x 64; the frame's left half, 32 x frameHigh; the box's pointer, tipStride dots a line
	const u16 *tileColours, *frameColours, *tipColours;      // 16 each, 0 is clear; the user's colour already in them
	s16 frameHigh, tileY, frameY;           // TitleboxRenderY and StartBorderRenderY
	s16 tipStride, tipWide, tipHigh, tipX, tipY;             // BubbleTipSpriteW and H, BubbleTipRenderX and Y
	s32 inks[4];                            // FontPalette4, FontPaletteTitlebox4, FontPaletteOverlay4, FontPaletteDialog4; -1: the theme has none
	u32 letterDots[4];                      // of the theme's small letters: how many dots of each strength 1 .. 3 (ABCDEHLMNRSTabcdehlmnorstu)
	bool (*stop)();                         // null, or asked again and again: true, and tileLookMake() comes back at once with false
};
struct TileKept {
	enum : u32 { Mark = 0x4B4C4954, Version = 5 };                       // "TILK"; whoever changes the rule counts the version up: what lies on a card is made anew
	enum : u8 { Thin = 1, Full = 2, Darker = 4, Own = 8, Plate = 16 };   // the theme's letters cannot be read on its tile; today's box and three tiles; the tiles beside the frame are darker; drawn by hand; a plain tile
	enum { Rows = 96 };
	u32 mark, version, bytes, sum;          // sum: of everything after it
	u8 high, step, mid, top, shown, col, cols, pad, centre, frameX, frameUp, flags;
	u8 boxEnd, lineFirst, lineRows, up;     // the box's last line; the calm lines in it for its words; so many lines higher its lower edge and its pointer stand
	u8 wallRows, wallFrom;                  // so many lines of the wallpaper go on with one dot of theirs, at x = wallFrom
	u8 darkRow, darkFrom;                   // not 0: the box's black dots keep their two colours by turns, from this line and the next one, at x = darkFrom
	u8 shutFrom, shutTo, shutLeft, shutRight, shutLow, tipX, tipY, tipHigh;   // the box's lower edge without the pointer painted on it: between these columns, from this line to that one; and the pointer, a picture of its own
	u16 small;                              // how many small tiles the tile takes
	u8 paper, paperFrom;                    // not 0: the wallpaper below line paperFrom repeats every so many lines, and the lines the shorter box uncovers go on with it (letters that stood behind the box are gone)
	u8 ink[4][4];
	u16 layer[16], chosen[16], ring[16];    // the colours of the tiles, of the tile in the frame, of the frame
	u16 boxInk, boxFace;                    // the box's words, and what they stand on
	u16 tipColours[16];
	u8 rowFrom[Rows];                       // for each line of the box: which line of today's it shows
	u8 grows, keyFirst, keyLast, keyTile, split, period, tileLeft, tileMore, frameLeft, frameMore, keyLine, frameRows;       // how the row's key becomes this frame (tileLookGrown); 0: it does not. Its first and last line, and the tile's first one, in a field where the frame's picture begins at 12; the tile's columns that repeat; where tile and frame begin at rest, and by how much they are wider then; the key's first line on the screen; the frame's lines at rest
	u8 back;                                // not 0: the tile's colour that is only the ground behind its words (an open tile): the key gets it as soon as it moves
	u8 lineLeft, lineRight;                 // the calm columns of those calm lines: the first one, and the first one behind them again
	u8 rowOf[41];                           // the frame's lines, 40 at most: which one of that field each is (41 keep the lower screen in the file on 8 bytes)
	u32 outline[Rows][8];                   // where the box is, a bit a dot
	u32 tile[26 * 28], frame[40 * 32], tip[32 * 8];          // the pointer: 64 x 32
};
constexpr u32 TileRoom = 288 * 1024;                                     // what tileLookMake() needs while it works, on 4 bytes
bool tileLookMake(const TileTheme &, TileKept &to, void *room);          // false only without a screen or a tile. No usable title box: the words stand on the wallpaper. No usable tile: plates in the box's colours
bool tileLookGood(const void *data, u32 bytes);                          // a TileKept as this program knows it, whole
// The row's key on its way to the frame of a page: tile and frame in one picture, 256 columns, the screen's (its middle is column 128). Step 0 is the key as it stands in the row, 8 the frame at rest, 1 .. 7 between them, 9 is
// for the way back only, before the key. 8 bits a dot: 16 + the tile's colour, 32 + the frame's at rest, and before that 80 + theme.tileColours, 96 + theme.frameColours, which are the row's own (Persona 5's frame, 1 .. 7 and 9: 32 + too). At most 104 lines. false: no movement here (no frame round the tile, or it is drawn by hand)
bool tileLookGrown(const TileTheme &, const TileKept &, int step, u8 *to, int &wide, int &high);
// The box's lower edge on its way. end: the last line it has, from tileLookWide(), today's, up to boxEnd, and back. row, page: the two lower screens it goes between, today's and the one of tileLookBox(), 170 lines of each; to: the one on the screen, which is
// brought to `end`; other: a bit for each of its lines that is another one now; was: the `end` the step before brought it to (tileLookWide(): the row's picture, boxEnd: the page's), so that only lines are touched that can
// be other ones; -1: not known, every line is compared. All pictures on 4 bytes. false: no movement here (the page has today's box)
bool tileLookEdge(const TileKept &, const u16 *row, const u16 *page, int end, u16 *to, u32 (&other)[6], int was = -1);
inline int tileLookWide(const TileKept &k) { return k.boxEnd + k.up; }
void tileLookOf(const TileKept &, TileLook &);                           // points into the kept one
void tileLookBox(const TileTheme &, const TileKept &, u16 *to, u16 *room);   // the lower screen with the short box, without words and pointer; room: TileBoxRoom dots
// ---- the file sd:/_nds/TWiLightMenu/extras/look.bin: the look of the theme the menu showed last, for programs that know no themes.
// The head, the kept piece, and the lower screen as such a page has it: short title box, no words, no pointer, the theme's bar; ready for a 16-bit picture.
struct TileLookHead {
	enum : u32 { Mark = 0x4B4F4F4C };       // "LOOK"
	u32 mark, version, bytes, sum;          // version: TileKept::Version; bytes: of the whole file; sum: of everything after it
	u32 key[2];                             // the menu's: what it was made from
	char theme[64];                         // the theme's folder
};
constexpr u32 TileLookBytes = sizeof(TileLookHead) + sizeof(TileKept) + 256 * 192 * 2;
struct TileLookFile { TileLookHead head; TileKept kept; u16 screen[256 * 192]; };      // as it is read into memory, on 4 bytes
bool tileLookFileGood(const void *data, u32 bytes);                      // whole, and of a version this program knows
u32 tileLookSum(const TileLookHead &, const TileKept &, const u16 *screen);
u16 *tileLookPicture(void *room, int which);                             // where tileLookMake() has the two pictures: lower() may find them there. Afterwards 1 is the screen of the file, without bit 15
constexpr u32 TileBoxRoom = TileKept::Rows * (256 + 64);
