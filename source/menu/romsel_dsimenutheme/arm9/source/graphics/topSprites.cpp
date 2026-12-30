#ifdef HOME_GUEST_HW
#include "topSprites.h"
#include <algorithm>
#include "memoryFirst.h"
#include "draw2d.h"
#include <calico/arm/common.h>

// Rows are 512 bytes at word-aligned addresses on both sides, so each 128-byte piece goes with
// the eight-words-a-go copy (in fast memory), as the layer's own commits did.

#if HG_SAYS_ABI_MINOR >= 6
#include "homeGuestRuntime.h"
static u8 heldCopy[TopOams * 0x2000] __attribute__((aligned(4)));
static void developOver();
static volatile int developing;
#define HELD_BASE reinterpret_cast<uintptr_t>(heldCopy)
bool topPhotoStands() {
    const HomeGuestBoot *b = hgBoot();
    return b && (b->flags & HGA_BOOT_PHOTO) && !(b->gameFrameBank & 1u);
}
int topPhotoCase() {
    const HomeGuestBoot *b = hgBoot();
    return b && (b->flags & HGA_BOOT_PHOTO) ? 1 + (b->gameFrameBank & 1u) : 0;
}
#else
#define HELD_BASE TopBlocks
bool topPhotoStands() { return false; }
int topPhotoCase() { return 0; }
#endif
void homeTopBackdropKept(u16 colour);   // homeGuest/menuHome.cpp
uintptr_t topBase = TopBlocks;
volatile bool topSpritesHeldFlag;
#if QUICK_SWAP
static bool keepsHome;      // the held copy has Home's picture already (topSpritesKeep): what stands on the screen is the choice's
#else
static constexpr bool keepsHome = false;
#endif

#if HG_SAYS_ABI_MINOR >= 6
// THE HELD GAME'S PICTURE for its card (navHeldCard.h). While the photo stands, or stands again, that is the
// photo's own rows: at half size every second dot of them, as the sprites show it. Once Home has the screen the
// held copy is free, and the picture is made there from the rows, each dot with its right and lower neighbours:
// any half-size view of it is then a clean one, moving or not.
static int fineRows;
bool topHeldPhotoFine() { return fineRows >= 192; }
const u16 *topHeldPhoto() { return fineRows >= 192 ? reinterpret_cast<const u16 *>(heldCopy) : hgKeepRows; }
__attribute__((target("arm"), optimize("O2"))) bool topHeldPhotoStep(int rows) {
    if (topSpritesHeldFlag || keepsHome || developing || fineRows >= 192) return false;      // keepsHome: Home's wallpaper lies there, and its rows would come up with stripes of the game in them
    u32 M = 0xFC1F83E0u;       // red, green, blue apart in one word; turned over here, as the image check takes the mask for an address
    asm("mvn %0, %0" : "+r"(M));
    for (; rows > 0 && fineRows < 192; --rows, ++fineRows) {
        const u16 *a = hgKeepRows + fineRows * 256, *b = fineRows < 191 ? a + 256 : a;
        u16 *d = reinterpret_cast<u16 *>(heldCopy) + fineRows * 256;
        u32 s = ((a[0] | a[0] << 16) & M) + ((b[0] | b[0] << 16) & M);
        for (int x = 0; x < 256; ++x) {
            const int r = x < 255 ? x + 1 : x;
            const u32 t = ((a[r] | a[r] << 16) & M) + ((b[r] | b[r] << 16) & M), m = ((s + t + 0x00400802u) >> 2) & M;
            d[x] = (u16)(0x8000u | m | m >> 16);
            s = t;
        }
    }
    return fineRows >= 192;    // whole now
}
#endif

static void entries() {
    volatile u16 *const oam = OAM_SUB;
    for (int b = 0; b < TopOams; ++b) {
        volatile u16 *o = oam + (TopFirstOam + b) * 4;
        o[0] = ((b >> 2) * 64) | ATTR0_BMP;
        o[1] = ((b & 3) * 64) | ATTR1_SIZE_64;
        o[2] = (TopFirstTile + b * TopTileStep) | ATTR2_PRIORITY(3) | (15 << 12);
    }
}
// THE STROKE (motion_model.h, MO_HOME_SNAP): the twelve sprites drawn smaller about the card's middle, one
// zoom table (number 31: its words are the fourth words of sprites 124..127, the picture's own). Each piece
// is w dots wide and h high, both even (the sizes the emulator run showed to meet without a gap), so the
// card is within 4 dots of homeCard.h's rectangle on the way and exactly it at rest (128 x 96).
// A photo from the bottom screen comes up across the hinge: the same poses, lower by what is left of the way.
void topSpritesPose(int p, int lift) {
    const bool below = topPhotoCase() == 2;
    if (p <= 0 && !below) { entries(); return; }
    if (p < 0) p = 0;
    int left, top, w, h;
    topPhotoBox(p, left, top, w, h);
    if (below) top += topPhotoDrop(p);
    top -= lift;
    volatile u16 *const oam = OAM_SUB;
    // (Should the beam be there all the same, the pieces overlap for a row: smaller ones are moved together first, and larger ones apart. Never a gap.)
    const auto zoom = [&] { oam[31 * 16 + 3] = 16384 / w; oam[31 * 16 + 7] = 0; oam[31 * 16 + 11] = 0; oam[31 * 16 + 15] = 16384 / h; };
    const bool grows = 16384 / w < oam[31 * 16 + 3]; if (grows) zoom();
    for (int b = 0; b < TopOams; ++b) {
        volatile u16 *o = oam + (TopFirstOam + b) * 4;
        const int x = left + (b & 3) * w + w / 2 - 32, at = top + (b >> 2) * h, y = at + h / 2 - 32;
        o[0] = at >= 192 ? 0x0200 : (y & 255) | ATTR0_ROTSCALE | ATTR0_BMP;
        o[1] = (x & 511) | ATTR1_SIZE_64 | ATTR1_ROTDATA(31);
        o[2] = (TopFirstTile + b * TopTileStep) | ATTR2_PRIORITY(3) | (15 << 12);
    }
    if (!grows) zoom();
}
void topSpritesHold() {
#if HG_SAYS_ABI_MINOR >= 6
    if (topSpritesHeldFlag) return;
    fineRows = 0;
    if (!keepsHome) armCopyMem32(heldCopy, reinterpret_cast<const void *>(TopBlocks), sizeof(heldCopy));
    topBase = HELD_BASE;
    topSpritesHeldFlag = true;
#endif
}
#if QUICK_SWAP
// While the choice has the screen, Home's own picture lies in the held copy, which nobody needs then: rows 20 .. 191 in, and all of it back.
void topSpritesKeep(const u16 *rows) { developing = fineRows = 0; const auto was = topBase; topBase = HELD_BASE; topPut(rows + 20 * 256, 20, 172); topBase = was; keepsHome = true; }
// Home's own again, but out of sight: what is drawn from here on goes into the held copy, until topSpritesRelease.
void topSpritesBehind(u16 *rows) { topSpritesKept(rows); topBase = HELD_BASE; topSpritesHeldFlag = true; topPut(rows, 0, 20); }
void topSpritesKept(u16 *rows) {
    if (!keepsHome) return;
    keepsHome = false;
    for (int y = 20; y < 192; ++y) for (int bx = 0; bx < 4; ++bx) armCopyMem32(rows + y * 256 + bx * 64, heldCopy + ((y >> 6) * 4 + bx) * 0x2000 + (y & 63) * 128, 128);
    fineRows = 0; topBase = HELD_BASE; topSpritesHeldFlag = true;
    topPut(rows, 0, 20);
}
// The clock's rows are Home's in any case.
void topSpritesStay() {
    if (!topSpritesHeldFlag) return;
    developOver(); entries();
    for (int y = 0; y < 20; ++y) for (int bx = 0; bx < 4; ++bx) armCopyMem32(reinterpret_cast<void *>(TopBlocks + bx * 0x2000 + y * 128), heldCopy + bx * 0x2000 + y * 128, 128);
    topBase = TopBlocks; topSpritesHeldFlag = false;
}
// The camera drives in (quickSwapZoom.h): the marks go.
void topMarksGone() { volatile u16 *const oam = OAM_SUB; for (int i = 0; i < TopFirstOam; ++i) oam[i * 4] = 0x0200; }
#endif
#if QUICK_SWAP
void topSpritesRelease(int of16) {
#else
void topSpritesRelease() {
#endif
#if HG_SAYS_ABI_MINOR >= 6
    if (!topSpritesHeldFlag) return;
    developOver();
    entries();                         // first: the copy takes longer than the blank and runs ahead of the beam
#if QUICK_SWAP
    if (of16 < 16) topSpritesFade(of16);
#endif
    armCopyMem32(reinterpret_cast<void *>(TopBlocks), heldCopy, sizeof(heldCopy));
    topBase = TopBlocks;
    topSpritesHeldFlag = false;
#endif
}
#if HG_SAYS_ABI_MINOR >= 6
// THE TOP PICTURE COMES UP AROUND THE CARD. The photo has come to rest over the plain colour; Home's own picture,
// the same card in it at the same dots, is whole in the held copy. Step 0 takes the photo's place with it, the picture
// still almost all plain colour; from step to step more of it (then topSpritesRelease). The sprites do that: a bitmap
// sprite brings the amount in which it lies over the backdrop, so a step is a few words in a blank and the picture has no
// edge in it, however slow the memory is (worked out dot for dot the beam overtook every step at a console's pace: the
// first showed the picture above and the bare colour below). Only the card may not be seen through: its pieces are solid,
// and where such a piece reaches out over the card's upper and lower edge a sprite of the picture lies on it. (These two
// strips had the amount worked out in their dots: up to a step of 31 darker than the picture beside them, a faint square.)
// The card itself goes over from the photo's every second dot, as the sprites showed it, to the card's own softer
// picture (heldDot, navObjectMotion.h) on the same steps: that change came all at once some frames after the page stood.
static u16 *blockRow(uintptr_t base, int y) { return reinterpret_cast<u16 *>(base + (y >> 6) * 4 * 0x2000 + (y & 63) * 128); }
constexpr int HalfOam = TopFirstOam - 4;                              // the halves under the card's upper and lower edge (free otherwise: the marks end at 31)
constexpr int CardLeft = 64, CardTop = 40, CardRight = 192, CardBottom = 136;     // the card at rest (homeCard.h)
constexpr int EdgeOam = HalfOam - 4;                                  // the picture over the card's pieces, up to its edges; before them, so above them
static void developEntries(int of16) {
    volatile u16 *const oam = OAM_SUB;
    const u16 through = ATTR2_PRIORITY(3) | (of16 - 1) << 12, solid = ATTR2_PRIORITY(3) | 15 << 12;
    for (int b = 0; b < TopOams; ++b) {
        const int col = b & 3, row = b >> 2, tile = TopFirstTile + b * TopTileStep;
        volatile u16 *o = oam + (TopFirstOam + b) * 4;
        o[1] = (col * 64) | ATTR1_SIZE_64;
        if (col == 0 || col == 3 || row == 1) { o[0] = (row * 64) | ATTR0_BMP; o[2] = tile | (row == 1 && col && col != 3 ? solid : through); continue; }
        volatile u16 *h = oam + (HalfOam + (row & 2) + col - 1) * 4;   // 64 x 32 each: rows 0-31 and 32-63 of the block
        o[0] = (row * 64) | ATTR0_BMP | ATTR0_WIDE; h[0] = (row * 64 + 32) | ATTR0_BMP | ATTR0_WIDE; h[1] = o[1];
        o[2] = tile | (row ? solid : through); h[2] = (tile + 32) | (row ? through : solid);
        volatile u16 *e = oam + (EdgeOam + (row & 2) + col - 1) * 4;   // rows 8-39 of the block: to the card's upper edge, from its lower one
        static_assert(CardTop == 8 + 32 && CardBottom == 128 + 8, "a sprite of the picture ends at the card's edge");
        e[0] = (row * 64 + 8) | ATTR0_BMP | ATTR0_WIDE; e[1] = o[1]; e[2] = (tile + 8) | through;
    }
    REG_BLDCNT_SUB = BLEND_DST_BACKDROP;
}
__attribute__((target("arm"), optimize("O2"))) void topSpritesDevelop(int step, int of) {
    if (!topSpritesHeldFlag) return;
    // Row composition below can take two refreshes. Only the centre needs
    // a new mix of pixels. Let the hardware fade the paper every refresh.
    if (!step) { developing = 2; developEntries(2); }
    u32 M = 0xFC1F83E0u;       // as in topHeldPhotoStep
    asm("mvn %0, %0" : "+r"(M));
    const u32 kc = step * 32 / of;
    for (int y = 0; y < 192; ++y) {
        const bool card = y >= CardTop && y < CardBottom;
        if (step && !card) continue;
        const u16 *from = blockRow(HELD_BASE, y); u16 *to = blockRow(TopBlocks, y);
        for (int bx = 0; bx < 4; ++bx, from += 0x1000, to += 0x1000) {
            if (!card || bx * 64 < CardLeft || bx * 64 >= CardRight) { if (!step) armCopyMem32(to, from, 128); continue; }
            const u16 *c = hgKeepRows + (y - CardTop) * 2 * 256 + (bx * 64 - CardLeft) * 2;
            if (!step) {      // two dots a write: at a console's speed one at a time let the beam catch up (rows 133-142 showed the photo)
                const u32 *w = reinterpret_cast<const u32 *>(c); u32 *d = reinterpret_cast<u32 *>(to);
                for (int i = 0; i < 8; ++i, w += 8, d += 4) {
                    const u32 a = (w[0] & 0xFFFF) | w[1] << 16, b = (w[2] & 0xFFFF) | w[3] << 16, e = (w[4] & 0xFFFF) | w[5] << 16, f = (w[6] & 0xFFFF) | w[7] << 16;
                    d[0] = a | 0x80008000u; d[1] = b | 0x80008000u; d[2] = e | 0x80008000u; d[3] = f | 0x80008000u;
                }
                continue;
            }
            for (int i = 0; i < 64; ++i, c += 2) {
                const u32 a = (*c | *c << 16) & M, b = (from[i] | from[i] << 16) & M, m = (a * (32 - kc) + b * kc) >> 5 & M;
                to[i] = 0x8000 | (u16)(m | m >> 16);
            }
        }
    }
}
void topSpritesDevelopTick() {
    const int was = developing;
    if (was && was < 16 && topSpritesHeldFlag) {
        developing = was + 2;
        developEntries(was + 2);
    }
}
static void developOver() {
    developing = 0;
    for (int i = 0; i < 8; ++i) OAM_SUB[(EdgeOam + i) * 4] = 0x0200;
    REG_BLDCNT_SUB = 0;
}
#endif
void topSpritesPhoto(const u16 *rows) {
    developing = 0;
    volatile u16 *const oam = OAM_SUB;
    for (int i = 0; i < TopFirstOam; ++i) oam[i * 4] = 0x0200;
    REG_BLDCNT_SUB = 0;
    for (int y = 0; y < 192; ++y, rows += 256) {
        const uintptr_t at = TopBlocks + (y >> 6) * 4 * 0x2000 + (y & 63) * 128;
        for (int bx = 0; bx < 4; ++bx) armCopyMem32(reinterpret_cast<void *>(at + bx * 0x2000), rows + bx * 64, 128);
    }
}

static void topRest() {
    volatile u16 *const oam = OAM_SUB;
    for (int b = 0; b < TopOams; ++b) {
        volatile u16 *o = oam + (TopFirstOam + b) * 4;
        o[0] = ((b >> 2) * 64) | ATTR0_BMP;
        o[1] = ((b & 3) * 64) | ATTR1_SIZE_64;
        o[2] = (TopFirstTile + b * TopTileStep) | ATTR2_PRIORITY(3) | (15 << 12);
    }
}
void topSpritesAssert() { if (!topSpritesHeldFlag) topRest(); }   // the photo's entries are not Home's to write
#if QUICK_SWAP
// The camera out of Home (homeGuest/homeWayBack.cpp): a row of Home's own picture, which lies in the held copy; and one onto the screen, whatever is drawn elsewhere meanwhile.
void topHeldRow(u16 *to, int y, int a, int b) { for (int e; a < b; a = e) e = std::min((a | 63) + 1, b), armCopyMem32(to + a, heldCopy + ((y >> 6) * 4 + (a >> 6)) * 0x2000 + (y & 63) * 128 + (a & 63) * 2, (e - a) * 2); }
void topShownRow(int y, const u16 *from, int a, int b) { for (int e; a < b; a = e) e = std::min((a | 63) + 1, b), armCopyMem32(reinterpret_cast<void *>(TopBlocks + ((y >> 6) * 4 + (a >> 6)) * 0x2000 + (y & 63) * 128 + (a & 63) * 2), from + a, (e - a) * 2); }
// THE WHOLE PICTURE IN ONE GO, in the blank in which the camera has arrived: its true size and its own dots, never the one without the other. From the top down, so it
// stays ahead of the beam even if it is still at it when that sets out.
__attribute__((target("arm"), optimize("O2"))) void topWhole(const u16 *dots) {
    const MemoryFirst first;
    for (int y = 0; y < 192; ++y, dots += 256) for (int bx = 0; bx < 4; ++bx) armCopyMem32(reinterpret_cast<void *>(TopBlocks + ((y >> 6) * 4 + bx) * 0x2000 + (y & 63) * 128), dots + bx * 64, 128);
}
#endif

void topSpritesSetup() {
#if HG_SAYS_ABI_MINOR >= 6
    if (const int photo = topPhotoCase()) {   // the photo stands, or will: the picture is built in the held copy
        topBase = HELD_BASE;
        topSpritesHeldFlag = true;
        armFillMem32(reinterpret_cast<void *>(topBase), 0, TopOams * 0x2000);
        REG_BLDCNT_SUB = 0;
        // The photo's rows, for the way back (emulator: the first return showed the plain colour and then black).
        hgKeepRowsFrom(photo == 1 ? TopBlocks : 0x06428000);   // hgStartup.c, the photo plans
        if (photo == 2) {                     // it comes up from the bottom screen: ready in the blocks, below the edge
            topSpritesPose(0);
            topSpritesPhoto(hgKeepRows);
            REG_DISPCNT_SUB |= DISPLAY_SPR_ACTIVE;
        }
        return;
    }
#endif
    // Nothing of the picture yet: clear dots (no opaque bit) show the backdrop, as an empty layer did.
    armFillMem32(reinterpret_cast<void *>(TopBlocks), 0, TopOams * 0x2000);
    REG_BLDCNT_SUB = 0;      // no effect of the held game's on these sprites (a readable word)
    topSpritesAssert();
    REG_DISPCNT_SUB |= DISPLAY_SPR_ACTIVE;
}

namespace {
typedef u32 __attribute__((may_alias)) word;
constexpr uintptr_t ObjBase = 0x06600000;
// Byte offset of a place's slot in a page (topSprites.h).
constexpr u32 clipSlot(int page, int place) {
    return page ? (place < 8 ? 0x14000u + place * 0x1000u : 0x1C000u + (place - 8) * 0x1000u)
                : 0x4000u + place * 0x1000u;
}
bool clipShown;
int clipPage;
}
int topClipShown() { return clipPage; }
__attribute__((target("arm"), optimize("O2"))) void topClipRow(int page, int y, u32 *row) {
    for (int bx = 0; bx < 4; ++bx) {
        const volatile word *s = reinterpret_cast<const volatile word *>(ObjBase + clipSlot(page, (y >> 6) * 4 + bx) + ((y & 63) >> 3) * 512 + (y & 7) * 8);
        for (int tx = 0; tx < 8; ++tx, s += 16) { *row++ = s[0]; *row++ = s[1]; }
    }
}

// Eight rows at once, from row `first` (a multiple of eight), those with a place in `to`: a row of tiles comes out of the sprites' memory in one
// go. Word by word every one waits for the bus: 4.5 ms for two rows of three, more than a quarter of a refresh.
__attribute__((target("arm"), optimize("O2"))) void topClipRows(int page, int first, u32 *const to[8]) {
    u32 strip[128];
    for (int bx = 0; bx < 4; ++bx) {
        armCopyMem32(strip, reinterpret_cast<const void *>(ObjBase + clipSlot(page, (first >> 6) * 4 + bx) + ((first & 63) >> 3) * 512), sizeof(strip));
        for (int r = 0; r < 8; ++r) if (to[r]) {
            const u32 *s = strip + r * 2; u32 *d = to[r] + bx * 16;
            for (int tx = 0; tx < 8; ++tx, s += 16, d += 2) { d[0] = s[0]; d[1] = s[1]; }
        }
    }
}

// 6,144 moves of eight bytes for a whole frame: a tile sprite is 8x8 tiles of 8x8 dots, tile after tile. Put together here and sent a row of
// tiles at a time, for the same reason.
__attribute__((target("arm"), optimize("O2"))) void topClipWrite(int page, const u8 *frame, int firstPlace, int endPlace) {
    for (int b = firstPlace; b < endPlace; ++b) {
        const uintptr_t at = ObjBase + clipSlot(page, b);
        const u8 *const corner = frame + (b >> 2) * 64 * 256 + (b & 3) * 64;
        u32 strip[128];
        for (int ty = 0; ty < 8; ++ty) {
            const word *s = reinterpret_cast<const word *>(corner + ty * 8 * 256);
            for (int r = 0; r < 8; ++r, s += 64 - 16)
                for (u32 *d = strip + r * 2, *const end = d + 128; d < end; d += 16, s += 2) { d[0] = s[0]; d[1] = s[1]; }
            armCopyMem32(reinterpret_cast<void *>(at + ty * 512), strip, sizeof(strip));
        }
    }
}

__attribute__((target("arm"), optimize("O2"))) void topClipRead(int page, u8 *frame) {
    for (int b = 0; b < TopOams; ++b) {
        const volatile word *s = reinterpret_cast<const volatile word *>(ObjBase + clipSlot(page, b));
        u8 *const corner = frame + (b >> 2) * 64 * 256 + (b & 3) * 64;
        for (int ty = 0; ty < 8; ++ty)
            for (int tx = 0; tx < 8; ++tx) {
                word *d = reinterpret_cast<word *>(corner + ty * 8 * 256 + tx * 8);
                for (int r = 0; r < 8; ++r, s += 2, d += 64) { d[0] = s[0]; d[1] = s[1]; }
            }
    }
}

void topClipPalette(const u16 *colours) {
    // Block I is the extended sprite palette only while the display reads it; it is written as plain memory.
    VRAM_I_CR = VRAM_ENABLE | VRAM_I_LCD;
    armCopyMem32(reinterpret_cast<void *>(0x068A0000), colours, 512);
    VRAM_I_CR = VRAM_ENABLE | VRAM_I_SUB_SPRITE_EXT_PALETTE;
    // Colour 0 of a sprite is clear: what shows there is the backdrop, as under the clip's layer.
    BG_PALETTE_SUB[0] = colours[0];
}

void topClipShow(int page) {
    clipPage = page;
    volatile u16 *const oam = OAM_SUB;
    for (int b = 0; b < TopOams; ++b) {
        volatile u16 *o = oam + (TopFirstOam + b) * 4;
        o[0] = ((b >> 2) * 64) | ATTR0_COLOR_256;
        o[1] = ((b & 3) * 64) | ATTR1_SIZE_64;
        o[2] = (clipSlot(page, b) / 128) | ATTR2_PRIORITY(3);     // palette 0 of the extended set
    }
    if (!clipShown) { REG_DISPCNT_SUB |= DISPLAY_SPR_EXT_PALETTE; clipShown = true; }
}

void topClipOff(u16 backdrop) {
    if (!clipShown) return;
    clipShown = false;
    topSpritesAssert();
    REG_DISPCNT_SUB &= ~DISPLAY_SPR_EXT_PALETTE;
    if (topSpritesHeldFlag) homeTopBackdropKept(backdrop);   // the game's photo stands there now, over the plain colour
    else BG_PALETTE_SUB[0] = backdrop;
    VRAM_I_CR = VRAM_ENABLE | VRAM_I_LCD;             // as the visit keeps it (navHudLayer.cpp): plain memory
}

void topSpritesFade(int of16) {
    volatile u16 *const oam = OAM_SUB;
    for (int b = 0; b < TopOams; ++b) oam[(TopFirstOam + b) * 4 + 2] = (TopFirstTile + b * TopTileStep) | ATTR2_PRIORITY(3) | (of16 - 1) << 12;
    REG_BLDCNT_SUB = of16 < 16 ? BLEND_DST_BACKDROP : 0;   // a bitmap sprite brings its own amount, and asks only what lies under it
}

void topPut(const u16 *src, int y0, int rows, int x0, int x1) {
    if (y0 < 0) { src -= y0 * 256; rows += y0; y0 = 0; }
    if (y0 + rows > 192) rows = 192 - y0;
    for (int y = y0; y < y0 + rows; ++y, src += 256) {
        const uintptr_t row = topBase + (y >> 6) * 4 * 0x2000 + (y & 63) * 128;
        for (int bx = x0 >> 6; bx * 64 < x1; ++bx) {
            const int a = bx * 64 < x0 ? x0 & 63 : 0, b = bx * 64 + 64 > x1 ? x1 & 63 : 64;
            armCopyMem32(reinterpret_cast<void *>(row + bx * 0x2000 + a * 2), src + bx * 64 + a, (b - a) * 2);
        }
    }
}

void topRow(const u16 *dots, int y, int x0, int x1) {
    const uintptr_t row = topBase + (y >> 6) * 4 * 0x2000 + (y & 63) * 128;
    while (x0 < x1) { const int end = std::min((x0 | 63) + 1, x1); armCopyMem32(reinterpret_cast<void *>(row + (x0 >> 6) * 0x2000 + (x0 & 63) * 2), dots, (end - x0) * 2); dots += end - x0; x0 = end; }
}

// The same, and into a picture in memory with it: read once, written twice.
__attribute__((target("arm"), noinline, optimize("O2"))) void topRowToo(u16 *to, const u16 *dots, int y, int x0, int x1) {
    const uintptr_t row = topBase + (y >> 6) * 4 * 0x2000 + (y & 63) * 128;
    while (x0 < x1) {
        const int end = std::min((x0 | 63) + 1, x1); u16 *shown = reinterpret_cast<u16 *>(row + (x0 >> 6) * 0x2000 + (x0 & 63) * 2); int n = end - x0; x0 = end;
        for (; n >= 16; n -= 16) asm volatile("ldmia %0!, {r3-r8, r10, r12}\n\tstmia %1!, {r3-r8, r10, r12}\n\tstmia %2!, {r3-r8, r10, r12}" : "+r"(dots), "+r"(to), "+r"(shown) : : "r3", "r4", "r5", "r6", "r7", "r8", "r10", "r12", "memory");
        for (; n > 0; n -= 2) { const u32 two = *reinterpret_cast<const u32 *>(dots); *reinterpret_cast<u32 *>(to) = two; *reinterpret_cast<volatile u32 *>(shown) = two; dots += 2; to += 2; shown += 2; }
    }
}

// Of two sprites of one priority the one with the lower number lies above: the bar 108..111, the lowest four pieces 112..115 over what
// stands still below them (124..127, which fills the last rows while all lies higher).
void topStageLies(int down) {
    constexpr int Bar = 20, BarOam = TopFirstOam - 8; constexpr uintptr_t Kept = TopBlocks + TopOams * 0x2000; static int lies;
    if (topSpritesHeldFlag || (!down && !lies)) return;
    volatile u16 *const oam = OAM_SUB;
    if (!down) { for (int i = BarOam; i < TopFirstOam; ++i) oam[i * 4] = 0x0200; topSpritesAssert(); lies = 0; return; }
    for (int c = 0; c < 4; ++c) {
        const uintptr_t from = TopBlocks + c * 0x2000, to = Kept + c * 0x1000;                                    // 64 x 32: the bar, the stage's first row as often as it is wanted, and nothing
        if (!lies) { armCopyMem32(reinterpret_cast<void *>(to), reinterpret_cast<const void *>(from), Bar * 128); armFillMem32(reinterpret_cast<void *>(to + Bar * 128), 0, (32 - Bar) * 128); }
        if (down != lies) for (int y = 0; y < 8; ++y) { if (y < down) armCopyMem32(reinterpret_cast<void *>(to + (Bar + y) * 128), reinterpret_cast<const void *>(from + Bar * 128), 128); else armFillMem32(reinterpret_cast<void *>(to + (Bar + y) * 128), 0, 128); }
        volatile u16 *o = oam + (BarOam + c) * 4; o[0] = ATTR0_BMP | ATTR0_WIDE; o[1] = (c * 64) | ATTR1_SIZE_64; o[2] = ((to - 0x06600000) / 128) | ATTR2_PRIORITY(3) | (15 << 12);
        o = oam + (BarOam + 4 + c) * 4; o[0] = ((128 + down) & 255) | ATTR0_BMP; o[1] = (c * 64) | ATTR1_SIZE_64; o[2] = (TopFirstTile + (8 + c) * TopTileStep) | ATTR2_PRIORITY(3) | (15 << 12);
        for (int r = 0; r < 2; ++r) oam[(TopFirstOam + r * 4 + c) * 4] = ((r * 64 + down) & 255) | ATTR0_BMP;
    }
    lies = down;
}

void topGet(u16 *dst, int y0, int rows) {
    if (y0 < 0) { dst -= y0 * 256; rows += y0; y0 = 0; }
    if (y0 + rows > 192) rows = 192 - y0;
    for (int y = y0; y < y0 + rows; ++y, dst += 256) {
        const uintptr_t row = topBase + (y >> 6) * 4 * 0x2000 + (y & 63) * 128;
        for (int bx = 0; bx < 4; ++bx) armCopyMem32(dst + bx * 64, reinterpret_cast<const void *>(row + bx * 0x2000), 128);
    }
}
#endif
