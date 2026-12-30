// The top screen's picture in a hardware Home visit (stage 1b, "no hidden word").
//
// Outside a visit the top screen is one 16-bit bitmap layer of the second
// engine. That layer is of the rotation type: showing it means writing its six
// rotation words, which cannot be read back, so nobody could put a held game's
// values back from anything but a guess. In a hardware visit the same picture
// is twelve 64x64 bitmap sprites instead, as the bottom's base picture is
// (draw2d.h): no layer of the second engine is on, and Home writes none of
// that engine's scroll, rotation, window-edge, mosaic or blend-level words.
//
//   block D   the second engine's sprite memory: the marks' 16 KiB as before
//             (navSpriteBudget.h), then the picture's twelve blocks of 8 KiB
//   block C   takes D's place under the bottom screen's tile layers (draw2d.cpp)
//   sprites   places 116..127, priority 3, fully opaque: under every mark
//
// The picture keeps its form everywhere else: 256x192, 15-bit colour with the
// opaque bit, 512 bytes a row in the callers' own copies. These calls move rows
// between such a copy and the blocks.
#pragma once
#ifdef HOME_GUEST_HW
#include <nds.h>

constexpr uintptr_t TopBlocks = 0x06604000;      // after the marks' 16 KiB
constexpr int TopFirstOam = 116, TopOams = 12;
constexpr int TopFirstTile = 0x4000 / 128, TopTileStep = 0x2000 / 128;   // 128-byte units

// THE HELD COPY (interface 2.6, the photo): while the held game's photo stands in the blocks, and while a
// kept Home is put aside, the picture lives in a copy in Home's own memory (the blocks' layout) and every
// call below works on that copy. topSpritesRelease() writes it into the blocks (in a vertical blank).
extern uintptr_t topBase;                                 // TopBlocks, or the held copy
extern volatile bool topSpritesHeldFlag;
inline bool topSpritesHeld() { return topSpritesHeldFlag; }
bool topPhotoStands();                                    // this visit was called with the photo on the top screen
int topPhotoCase();                                       // 0: called without a photo, 1: with it on the top screen, 2: on the bottom
// The photo at pose p as 4 x 3 pieces of w x h dots, for a photo that starts on the top screen; one from the bottom
// screen stands topPhotoDrop(p) lines lower on the top, and 192 - that higher on the bottom.
inline void topPhotoBox(int p, int &left, int &top, int &w, int &h) {
    const int x0 = (p + 32) >> 6, x1 = 256 - x0, y0 = (5 * p + 256) >> 9, y1 = 192 - ((7 * p + 256) >> 9);   // hc_card_rect
    w = 2 * ((x1 - x0 + 4) / 8); h = 2 * ((y1 - y0 + 3) / 6);
    if (w > 64) w = 64;
    if (h > 64) h = 64;
    left = (x0 + x1) / 2 - 2 * w; top = (y0 + y1) / 2 - 3 * h / 2;
}
inline int topPhotoDrop(int p) { return 192 - ((192 * p + 2048) >> 12); }
#if QUICK_SWAP
void topSpritesKeep(const u16 *rows);     // (quick swap) Home's own picture, rows 20 .. 191 of these, waits in the held copy while the choice has the screen
void topSpritesBehind(u16 *rows);
void topSpritesKept(u16 *rows);           // it is the held picture again, and these rows are
void gameCasePausePaint(bool paused);
void topMarksGone();
void topWhole(const u16 *dots);                      // (in the blank) 256 x 192 dots at once
#endif
#if QUICK_SWAP
void topSpritesStay();                   // what was drawn on the screen itself while the picture was held stays there, and drawing is direct again (homeGuest/homeWayBack.h)
#endif
void topSpritesHold();                                    // the blocks into the held copy; drawing goes on there
#if QUICK_SWAP
void topSpritesRelease(int of16 = 16);                                 // the held copy into the blocks; drawing is direct again      // of16: so much of it over the plain colour
#else
void topSpritesRelease();                                 // the held copy into the blocks; drawing is direct again
#endif
const u16 *topHeldPhoto();                                // the held game's picture, 256x192, for its card (navHeldCard.h)
bool topHeldPhotoFine();                                  // that is its fine form already: each dot with its right and lower neighbours
bool topHeldPhotoStep(int rows);                          // some more rows of its fine form; true when that is now whole
void topSpritesDevelopTick();  // advance paper opacity independently of the lower screen
void topSpritesDevelop(int step, int of);                 // the held copy comes up around the resting card out of the plain colour: step 0 .. of-1, then topSpritesRelease
void topSpritesPose(int p, int lift = 0);                               // the twelve sprites as the card at pose p (motion_model.h: 0 full size, 4096 the card at rest)
void topSpritesPhoto(const u16 *rows);                    // the photo's plain rows into the blocks, every other entry hidden (the twelve are the caller's: topSpritesPose)
void topSpritesSetup();                                   // after the marks' own set-up: the twelve sprites, no layer, no blend
void topSpritesAssert();                                  // writes the twelve sprite entries again (cheap)
void topPut(const u16 *src, int y0, int rows, int x0 = 0, int x1 = 256);   // rows y0.. from a picture's rows (src is row y0); columns x0..x1, whole eights
void topHeldRow(u16 *to, int y, int a = 0, int b = 256);                         // a row of Home's own picture out of the held copy
void topShownRow(int y, const u16 *from, int a = 0, int b = 256);                // a row onto the screen, whatever is drawn elsewhere
void topRow(const u16 *dots, int y, int x0, int x1);       // one row's dots x0..x1, both even, into the shown picture (in a blank)
void topRowToo(u16 *to, const u16 *dots, int y, int x0, int x1);   // ... and into `to`, a picture in memory, with it
// In a blank: everything below the bar (rows 20 to 191) lies `down` rows lower, -8 to 8, its first and last row drawn out to fill the gap; 0: as it is.
// The twelve sprites are moved, the bar stays by four of its own in the 16 KiB after the picture (a preview clip's and the light's: neither may be there).
void topStageLies(int down);
void topGet(u16 *dst, int y0, int rows);                  // the other way

// The preview clip (gamePreview.cpp): its frames are 256x192, one byte a dot, row after row. In a hardware
// visit a frame is shown on the SAME twelve places, as 64x64 tile sprites of 256 colours from the second
// engine's extended sprite palette (block I; the marks are 16-colour sprites and keep the standard palette).
// A page is twelve slots of 4 KiB in block D:
//   page 1 (the clip's first frame goes here)   places 0..7 where the still's blocks 8..11 were,
//                                               places 8..11 in the 16 KiB after the still (free otherwise)
//   page 0                                      twelve slots where the still's blocks 0..5 were
// So places 8..11 of page 1 can be written while the still is on screen; the rest of the take-over is one
// vertical blank (topClipWrite of places 0..7, then topClipShow). Giving back is a whole-picture topPut and
// topClipOff in one blank.
void topClipWrite(int page, const u8 *frame, int firstPlace, int endPlace);   // re-tiles rows into slots
void topClipRead(int page, u8 *frame);                                        // a page back as rows
void topClipRow(int page, int y, u32 *row);                                   // one row of it, 256 bytes
void topClipRows(int page, int first, u32 *const to[8]);                      // eight, from a multiple of eight; null: not that one
int topClipShown();                               // the page that stands there
inline volatile u32 *topRow(int x, int y) { return reinterpret_cast<volatile u32 *>(topBase + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128); }
void topClipPalette(const u16 *colours);          // in a blank: the 256 colours; colour 0 also as the backdrop
void topClipShow(int page);                       // in a blank: the twelve places show this page
void topClipOff(u16 backdrop);                    // in a blank: the twelve places are the still again
void topSpritesFade(int of16);                    // in a blank: the still over the backdrop's colour, 1..16 (16: opaque, as it rests)
inline void topPixel(int at, u16 colour) {                // at = y * 256 + x
    const int x = at & 255, y = at >> 8;
    if (y < 0 || y > 191) return;
    *reinterpret_cast<volatile u16 *>(topBase + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128 + (x & 63) * 2) = colour;
}
#endif
