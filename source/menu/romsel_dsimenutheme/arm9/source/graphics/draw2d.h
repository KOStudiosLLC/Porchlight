// The bottom screen's drawing, without the 3D chip.
//
// The menu's main engine draws the bottom screen. It used to be mode 5 with the
// 3D chip: a 16-bit bitmap underneath (BG3), every moving piece as a textured
// quad through gl2d (BG0), and an 8-bit bitmap of text on top (BG2). Both
// bitmap layers are of the rotation type, and a game's 3D scene cannot be put
// back once the chip has drawn something else, so none of that can be used
// while a game is held. This file is the one drawing interface the menu uses
// instead; the same pictures come out of sprites and plain tile layers:
//
//   base picture   12 bitmap sprites of 64x64 (priority 3), dimmed through
//                  their own blend value against a black backdrop
//   pieces         256-colour sprites on the extended sprite palettes, cut on
//                  demand from a copy of each 16-colour texture
//   dialog panel   one plain 16-colour tile layer with vertical scroll (BG1)
//   text           one plain 256-colour tile layer (BG2), two pages
//
// Nothing here writes a rotation, scale or reference-point word of the main
// engine (0x04000020-0x0400003F), and the 3D blocks are never switched on.
//
// A scene (d2Begin .. d2End) is built in the VBlank handler and reaches the
// screen at the next VBlank (d2VBlank), as the 3D chip's swap did. Texture and
// palette changes reach the screen on the frame they did with the chip.
//
// The painted Home guest build (HG_PAINTED) keeps its own software drawing: there every name below
// is the matching gl2d call (see the end of this file).
#pragma once
#include <nds.h>
#include <gl2d.h>   // glImage and GL_FLIP_* only; no gl2d function is called from the menu

#ifndef HG_PAINTED   // the cold-start menu and the hardware guest (stage 1b) draw with this file

// ---- textures: 16 colours, colour 0 clear (the only kind the menu draws)
// Same arguments as gl2d's glLoadTileSet; type must be GL_RGB16. Returns the texture's number (0: none left).
int  d2LoadTileSet(glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                   int sizeX, int sizeY, int param, int paletteLength, const u16 *palette, const u8 *texture);
// The same, for pixels the caller keeps unchanged until d2DeleteTexture: no copy is made. The menu's free
// memory is a few hundred KiB; a theme's pictures stay loaded for its whole life, so they are drawn from there.
int  d2LoadTileSetKept(glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                       int sizeX, int sizeY, int param, int paletteLength, const u16 *palette, const u8 *texture);
int  d2GenTexture();                                        // an empty texture number
void d2TexImage(int id, int width, int height, const u8 *data);   // pixels (4 bits each), copied (into spare video memory)
void d2TexSource(int id, int width, int height, const u8 *data);  // pixels the caller keeps; call again when they change
void d2TexPalette(int id, int count, const u16 *palette);          // colours
// A piece as it is now, a dot a byte (width x height of them), and its 16 colours: for a sprite that somebody else moves.
bool d2PieceDots(const glImage *image, int flip, u8 *dots, u16 *colours);
// A change shows on the frame the 3D chip showed it: made in lines 192..214, the next picture; otherwise the one after.
void d2DeleteTexture(int *id);
void d2PanelPrepare(int id);                                // this 256-wide texture is the dialog panel's
const u8 *d2PanelFootDots();                                // (quick swap) those 24 rows
void d2PanelFoot(const u8 *rows, int count);                // before it: up to 24 rows (256 wide, 4 bits a dot) that hang on below the panel's 192

// ---- a scene
void d2Begin();
void d2Color(u16 rgb15);                                    // tints the sprites that follow (white: as stored)
void d2Sprite(int x, int y, int flip, const glImage *image);
// From the menu's own loop: the pieces of an image that is about to be drawn for the first time, whole and at its place, are cut now and not
// in the blank that shows it. Only a help: without room to spare nothing is done, and what is not drawn within AheadScenes scenes is let go.
// It uses free memory at once, in the middle of a picture: while something that was just deleted may still be on the screen it does nothing.
void d2Ahead(const glImage *image);
void d2Box(int x1, int y1, int x2, int y2, u16 rgb15);      // filled, corners included; then the tint is white again
void d2Panel(const glImage *firstTile, int y);              // the 256x192 dialog panel with its top at line y
// The back of the folder one stands in (navInFolder.h): on a layer of its own, behind every piece and before the picture; it takes no sprite.
// place 0: the row's; 1: that of a folder that is on its way out while another comes in. which: whose colours. x, y: how far it stands from its place.
// To be asked for in every scene. d2BackMade: the dots, once (a number of 0-15 a dot, 256 x 80 of them); false: too many different tiles.
void d2Back(int place, int which, int x, int y);
bool d2BackMade(int (*dot)(int x, int y));
void d2BackColours(int which, const u16 *colours);
void d2End();                                               // the scene is complete; it shows from the next VBlank

// ---- the hardware
void d2VideoBanks();          // before the sprite users' own set-up: memory blocks, mode
void d2VideoLayers();         // after it: layers, sprite modes, the base picture's sprites
// Whose picture a texture holds. An icon slot's texture serves one tile after another; a sprite drawn for
// one tile must never be on screen while the texture still holds (or already holds) another tile's dots.
// d2TexOwner names the tile whose dots the next d2TexSource of that texture brings: the name takes effect
// in the same step as the dots. d2Expect names the tile the following d2Sprite calls draw (0: no check).
// A sprite whose texture's owner is not the one it expects is hidden for as long as that lasts.
// D2OwnerStandIn: a picture that may stand in for any tile (the theme's "?", an empty slot): shown whatever is expected.
constexpr u32 D2OwnerStandIn = 1;
void d2TexOwner(int id, u32 owner);
void d2Expect(u32 owner);
// In the VBlank handler, after texture changes queued for it: they belong to the picture now on screen, as
// an upload before the 3D chip's line 215 did, however late in the blank this handler got to them.
void d2TexApplyNow();
void d2Last();                // last thing in it, with or without a scene, at any line: clears old pieces when d2Ahead() found no room
bool d2VBlank();              // first thing in the VBlank handler: shows the scene closed by the last d2End; false: too late in the frame, nothing changed
#if defined(HOME_GUEST_HW) || QUICK_SWAP      // (in the menu only the page of the paused games uses them)
// The whole bottom picture dy dots lower (0 .. 192: out of sight), the plain colour above it. In the vertical
// blank, after everything else has written its sprites. True: the screen is as asked.
bool d2Slide(int dy);
extern u16 d2StrokePlain;     // that colour, and the one around the photo on the top screen
void d2StrokePlainIs(u16 colour);
// The photo of a game whose main picture is on this screen (draw2d.cpp, "the photo on this screen").
void d2PhotoBegin(bool here); // the image's first moment: the loader left a photo on this screen, or not
void d2Photo(int p, int dy);
void d2PhotoCopy();
#if QUICK_SWAP
// The choice between the open games (quickSwapPage.cpp): its page lies on this screen in the ground's place. In the vertical blank before d2Slide(homeDy).
bool d2LeafFree();
void d2LeafOpen(const u16 *rows);                    // 256 x 192, main memory: third by third as Home's page goes
void d2LeafBelow(const u16 *rows);                   // from now on the page goes down off this picture
void d2LeafPose(int homeDy, int dy, int level);
void d2LeafFly(int i, int order, int x, int y, int w, int h);      // card i of two on its way between the screens; order 0 lies over 1
u16 *d2LeafFlyAt(int i, int x, int y);               // its dots, 128 x 64
void d2LeafCopy();
u16 *d2LeafAt(int x, int y);
u16 *d2BelowAt(int x, int y);
void d2LeafOver();
void d2LeafEnd();
// One picture into another in its place (draw2d.cpp, "one picture goes over into another"):
constexpr int D2CrossSteps = 12;                     // a refresh each; in every one of them the rows from step & 1 on, every second
bool d2LeafStands();                                 // something stands on the page's sprites, whole
void d2LeafFill(const u16 *rows);                    // while it is not seen (level 0): another picture there
void d2LeafIs(const u16 *rows);                      // it is this page from now on, however much of it is there
void d2LeafPlain();                                  // the plain colour, as such a picture
void d2CrossStep(const u16 *to, int step);           // to: 256 x 192 in main memory; null: Home's page (between d2PageBegin and d2PageEnd), else the plain colour
void d2CrossBetween(const u16 *one, const u16 *other);      // these two (null: any)
void d2CrossDots(u16 *at, const u16 *to, int step);  // the same for 64 dots anywhere
bool d2CrossHome();                                  // (in the blank) Home's page itself
void d2CrossLeaves(u16 *to);                                // and back: its picture stands, it is below the edge
#endif
bool d2PhotoStands();
void d2StoreAside();          // the menu with quick swap, main thread, once the porch has gone and before the first key: the store moves into block H
bool d2StoreAsMenu();         // after a Close (the first thread): the store of block H lies where the menu has it, block H is free
// The end of a visit by Close or Switch: both screens as they stand melt into a plain colour each. The picture under it
// must stand still from d2Melt(1) on. d2MeltReady: the memory for it is there (never given back: Home ends).
bool d2MeltReady(u16 upper, u16 lower);
void d2Melt(int gone);        // in a vertical blank, 1..16; at 16 no layer is on and the colours are all there is
void d2BaseHome(u16 *rows);   // the page's own picture in main memory
void d2AsideKeep();
#if QUICK_SWAP
void d2HopKeep();
#endif
void d2AsideBack(int photo);  // topPhotoCase() of the visit that begins
void d2BaseAgain();
// The page at once (interface 2.9): its picture, by the loader's hand, gives way to the page itself. In the first moment of a vertical blank.
void d2PageOver();
void d2SlideHush();           // in the vertical blank before the owners write: a page out of sight is not shown until d2Slide
void d2SlideBegin();          // a visit whose page starts out of sight, before the first layer is on
#endif
u16 d2BaseLeading();          // the leading colour (15-bit) of the page's own picture: Home's strokes are over it
// The picture of Home's page for the next visit, D2PageRows rows at a time, by the first thread. d2PageBegin waits for a blank and takes the tables:
// 1 done, 0 something is on its way (again at another blank), -1 never. d2PageDots: rows first.., 512 bytes each; sum goes on over them.
constexpr int D2PageRows = 16;
int d2PageBegin();
const u16 *d2PageDots(int first, u32 &sum);
void d2PageLay(u16 *to, int first);                 // the same rows, only the dots, where the caller wants them
void d2PageEnd();
void d2Backdrop();            // (re)asserts the backdrop colour after the layer palette was loaded
void d2BaseFadeTo(u16 rgb15);  // what the base picture dims towards: black, or white with an inverting colour table
void d2LegacySpritesHide();   // the effect, footer and SELECT sprites off (the launch hand-over)

// ---- the base picture (256x192, 15-bit colour with the opaque bit)
#ifdef START_PICTURE
void d2BaseWaits(u16 *rows);  // while the scene of the start is on, the page's picture is in main memory only, here
void d2BaseStand();           // and from there into its block, once the scene is gone
#endif
void d2BaseWrite(const u16 *src);
void d2BaseRead(u16 *dst);
u32 d2BaseStamp();            // another number after every write to the base picture: while it is the same, what was read from it holds
u16 *d2BaseRowsAt();          // the base picture's twelve blocks for one who writes them himself, in the vertical blank (manualReading.h); none: they are lent just now
void d2BasePixel(int x, int y, u16 colour);
int d2BaseDim(int level);    // 0 = as stored .. 16 = black, gives back what it was; what REG_BLDY did for BG3

// ---- the text layer (256x192, one palette index a dot; two pages)
constexpr int D2TextPageA = 0, D2TextPageB = 1;
// Copies a 256-wide picture into a page; rows outside [top, bottom) and columns outside [left, right) are cleared.
void d2TextBlit(int page, const u8 *src, int top = 0, int bottom = 192, int left = 0, int right = 256);
void d2TextRows(int page, const u8 *src, int rows, int first = 0);   // the first rows alone, or so many from `first` on, which is where src begins (src word aligned); the rest of the page stays
// The words a sheet slides over: a copy of the shown page on a layer of its own, behind the sheet and in front of the picture.
bool d2UnderTake(const u8 *page = nullptr);   // makes the copy, out of sight; false: too many words for its place (or no such layer here). page: of these 256 x 192 dots, not of the shown page
void d2UnderShow(bool on);
void d2UnderErase(int line, int lines);   // Home: these lines of the words are no more, seen or not
void *d2TextTiles(int page, int first = 0, int end = 192, const u8 *ink = nullptr);  // its first tile in VRAM, for one who writes these rows (all of each, if `ink` says which are not empty)
void d2TextShow(int page);    // the page the layer shows
int  d2TextShown();
void d2TextScroll(int lines); // the text moves up by this many lines (0..192)
void d2TextPlot(int page, int x, int y, u8 index);
#ifndef HOME_GUEST
// ---- the whole screen as a still picture, while everything it is made of changes beneath: another theme
bool d2StillTake();           // main thread, no panel up: two refreshes, then the screen shows the picture it showed. False: it does not
void d2StillGo();             // in a vertical blank: what has been drawn since then is the screen again
bool d2StillStands();
void d2StillEnd();            // main thread, afterwards: words and panel back in their places
void d2StillVBlank();         // the handler's part
#endif

#ifdef WIDE_TILES
// ---- the page of wide tiles (tilePageMenu.h): the panel's layer and some sprite memory lent to it
void d2LayerTake();                               // main thread, no panel in the last two scenes. From then on tilePageBlank() writes it, in the blank that shows a scene
void d2LayerBack();                               // and the panel is there again
void d2LayerScroll(int right, int lines);         // the layer's column and line in the screen's first corner; from tilePageBlank()
inline u32 *d2LayerTiles() { return reinterpret_cast<u32 *>(0x06004000); }   // 768 of 32 bytes
inline u16 *d2LayerMap() { return reinterpret_cast<u16 *>(0x06001000); }     // 32 x 32, and as many again to the right
constexpr int D2LayerInks = 14 * 16;              // its colours in the layers' palette
int  d2RoomTake(int units, int *left);            // 128-byte units of sprite memory, one after the other; -1: none. left: how many are free
void d2RoomBack(int first, int units);
inline u32 *d2RoomAt(int unit) { return reinterpret_cast<u32 *>(0x06400000 + unit * 128); }
constexpr int D2OwnPalette = 15;                  // an extended sprite palette for these alone
void d2OwnColours(const u16 *colours);            // 256 of them, at the next blank (they stay the caller's until then); null: given back
void d2Over();                                    // what follows in the scene is before the layer
void d2OwnSprite(int x, int y, int w, int h, int unit);
#ifndef HOME_GUEST
void d2OwnPart(int x, int y, int w, int h, int unit, int flip, bool fades);      // the same before all layers, turned over (1: left and right, 2: up and down); fades: mixed with the layer behind it (REG_BLDALPHA)
#endif
void d2OwnPicture(int x, int y, int unit);        // 64 x 64 dots of 15 bits, bit 15 where there is one: 64 units from an even one on
// A scene of the row, written down piece by piece as it is drawn, to be drawn again somewhere else while a page takes its place. Nothing is held: a picture
// that is gone meanwhile is missing.
struct D2Row {
	static constexpr int Most = 64, Beside = 40;  // so many dots beside the screen a piece still counts: it comes past, a tile's picture with its tile
	struct Piece { u32 expect; s16 x, y, u, v, w, h; u16 owner, colour; u8 sub, flip; bool over; } is[Most];
	struct Back { s16 x, y; u16 tint; s8 which; } back[2] = {{0, 0, 0x7FFF, -1}, {0, 0, 0x7FFF, -1}};
	volatile int n = 0; volatile bool whole = false, there = false;   // whole: it has room for all of them, and there is no sheet over them. there: written down (it is waited for, and its memory was somebody else's before)
};
bool d2BaseLines(const u16 *picture, const u32 (&which)[6]);      // these lines alone of the base picture (a bit each), of 192 lines of 256 dots; in the vertical blank. false: its memory is lent
int  d2BaseDimNow();
void d2OwnTake();                                 // d2OwnColours() comes soon: no scene from the next one on uses that palette
void d2RowTake(D2Row *to);                        // the next scene that is built; null: no more
void d2RowPiece(const D2Row::Piece &, int right, int down);      // in a scene, so many dots from its place
void d2RowBack(const D2Row &, int right);         // the folder's back behind it
#endif
// ---- counts, for the trace log and the tests
constexpr int D2BackTop = 94;  // the screen's line of its first row
struct D2Stats {
    u32 scenes, shown, late;        // scenes closed, shown, VBlanks answered too late to show one
    u16 objects, objectsPeak;       // sprites of the last scene, and the most in one scene
    u16 underPeak, overPeak;        // most sprites under and over the panel
    u16 cells, cellUnits, cellUnitsPeak;   // cut pieces held, and their memory in 128-byte units
    u32 cellsBuilt, cellSweeps, cellsAhead, aheadNoRoom;   // ahead: cut by d2Ahead(); no room: left to the blank
    u32 dropped;                    // pieces not drawn: no sprite, memory or palette left (must stay 0)
    u32 paletteWrites, paletteOutsideBlank;
    u16 panelTiles;                 // different tiles of the dialog panel (0: panel drawn as sprites)
    u16 textureBytesK;              // copies of texture pixels held in main memory, KiB (0 while the spare video memory lasts)
    u16 storeUnits;                 // 512-byte units of spare video memory holding copies, of 126
    u32 ownerHidden;                // sprite-frames hidden: the texture held another tile's dots
    u32 ownerWrong;                 // sprite-frames SHOWN with another tile's dots (must stay 0; counted in the D2_OWNER_CONTROL test build)
    u32 appliedLater;               // times the new pictures came too late in a blank and waited for the next
};
extern volatile D2Stats d2Stats;

#else // HG_PAINTED: the painted guest's software gl2d draws; only the scene and texture names exist there

#include "common/homeGuestFixed.h"
static inline int d2LoadTileSet(glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                                int sizeX, int sizeY, int param, int paletteLength, const u16 *palette, const u8 *texture) {
    return glLoadTileSet(sprite, tileW, tileH, bmpW, bmpH, type, sizeX, sizeY, param, paletteLength, palette, texture);
}
static inline int d2LoadTileSetKept(glImage *sprite, int tileW, int tileH, int bmpW, int bmpH, GL_TEXTURE_TYPE_ENUM type,
                                    int sizeX, int sizeY, int param, int paletteLength, const u16 *palette, const u8 *texture) {
    return glLoadTileSet(sprite, tileW, tileH, bmpW, bmpH, type, sizeX, sizeY, param, paletteLength, palette, texture);
}
static inline void d2DeleteTexture(int *id) { glDeleteTextures(1, id); }
static inline void d2PanelPrepare(int) {}
static inline void d2PanelFoot(const u8 *, int) {}
static inline void d2Begin() { glBegin2D(); }
static inline void d2Color(u16 c) { glColor(c); }
static inline void d2Sprite(int x, int y, int flip, const glImage *image) { glSprite(x, y, flip, image); }
static inline void d2Box(int x1, int y1, int x2, int y2, u16 c) { glBoxFilled(x1, y1, x2, y2, c); }
static inline void d2End() { glEnd2D(); }
static inline void d2Last() {}
static inline void d2TexOwner(int, u32) {}
static inline void d2Expect(u32) {}
static inline void d2TexApplyNow() {}

#endif
