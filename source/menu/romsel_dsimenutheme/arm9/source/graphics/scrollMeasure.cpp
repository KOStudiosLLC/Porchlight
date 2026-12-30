#ifdef HOME_GUEST_HW
#include "gameCaseInteriorRaster.h"   // before nds.h: both have an rgb
#include <nds.h>
#include <calico/arm/common.h>
#include "hgScrollPattern.h"
#include "homeGuestRuntime.h"
#include "scrollMeasure.h"

namespace {
// In block E (main layer memory from 0x06000000): 128 tile shapes, then each layer's 64 x 64 map.
constexpr uintptr_t Tiles = 0x06000000, Maps = 0x06004000, PatternBytes = 0x8000;
constexpr int MapBase[2] = {8, 12};
constexpr uintptr_t Captured = 0x06820000;      // block B seen as plain memory
constexpr uintptr_t SmallAt = 0x18000, SmallBytes = 0x8000;   // its last 32 KiB: 64 rows of a capture
constexpr u16 LayerWord[2] = {
    0 | (1 << 7) | (MapBase[0] << 8) | (3 << 14),      // in front; 256 colours; tiles at 0; 512 x 512 dots
    1 | (1 << 7) | (MapBase[1] << 8) | (3 << 14),
};

void pattern(const u8 ring[64]) {
    for (unsigned layer = 0; layer < 2; ++layer) {
        const u8 base = layer * 128;
        for (unsigned v = 0; v < HG_SP_TILES; ++v) {
            volatile u8 *tile = reinterpret_cast<volatile u8 *>(Tiles + (layer * HG_SP_TILES + v) * 64);
            // 8-bit stores to video memory do nothing on this hardware: two dots a store
            volatile u16 *pair = reinterpret_cast<volatile u16 *>(tile);
            const u16 body = base + 1 + v, corner = base + 1 + HG_SP_CORNER;
            pair[0] = corner | body << 8;
            for (unsigned i = 1; i < 32; ++i) pair[i] = body | body << 8;
        }
        for (unsigned v = 0; v <= HG_SP_CORNER; ++v) BG_PALETTE[base + 1 + v] = hgSpColour(layer, v);
        volatile u16 *map = reinterpret_cast<volatile u16 *>(Tiles + MapBase[layer] * 0x800);
        for (unsigned ty = 0; ty < 64; ++ty)
            for (unsigned tx = 0; tx < 64; ++tx)
                map[((ty >> 5) * 2 + (tx >> 5)) * 1024 + (ty & 31) * 32 + (tx & 31)] = layer * HG_SP_TILES + ring[tx] * 8 + ring[ty];
    }
}

// One capture of the main engine into block B, and the four words read from it. why[]: 0 or HG_HW_WHY_* a layer.
// small: 64 rows only, into the block's last 32 KiB (a kept Home's later visits: the rest of the block is its picture).
bool capture(const u8 ring[64], u16 out[4], u32 *frames, unsigned why[2], u32 *detail, bool small = false) {
    REG_DISPCAPCNT = small ? DCAP_ENABLE | DCAP_BANK(1) | (3u << 18) | DCAP_SIZE(1) | DCAP_A(16)
                           : DCAP_ENABLE | DCAP_BANK(1) | DCAP_SIZE(3) | DCAP_A(16);   // the engine's own picture, 256 x 192
    // Taken over the next whole frame; the word's top bit falls when it is done. Three frames at most.
    bool below = REG_VCOUNT >= 192;
    u32 passed = 0;
    while (REG_DISPCAPCNT & DCAP_ENABLE) {
        const bool now = REG_VCOUNT >= 192;
        if (now && !below && ++passed > 3) break;
        below = now;
    }
    *frames += passed;
    const bool taken = !(REG_DISPCAPCNT & DCAP_ENABLE);
    REG_DISPCAPCNT = 0;
    why[0] = why[1] = taken ? 0 : HG_HW_WHY_NO_CAPTURE;
    *detail = 0;
    if (!taken) return false;
    const u16 *cap = reinterpret_cast<const u16 *>(small ? Captured + SmallAt : Captured);
    const unsigned rows = small ? 64 : 192;
    unsigned x1 = 0, y1 = 0, x2 = 0, y2 = 0;
    if (!hgSpDecodeRows(cap, ring, 0, &x1, &y1, rows)) why[0] = HG_HW_WHY_NOT_PATTERN;
    if (!hgSpDecodeRows(cap, ring, 1, &x2, &y2, rows)) why[1] = HG_HW_WHY_NOT_PATTERN;
    if (why[0] || why[1]) { *detail = cap[0]; return false; }
    out[0] = x1; out[1] = y1; out[2] = x2; out[3] = y2;
    return true;
}
}  // namespace

void d2MeasureScroll() {
    {   // Interface 2.6: the loader read the game's four words at the tap and hands them over.
        const HomeGuestBoot *boot = hgBoot();
        if (boot && (boot->flags & HGA_BOOT_SCROLL)) { hgHwScrollMeasured(boot->gameScroll, 0, 0, 0, 0); return; }
    }
    hgHwLeaveHold(true);    // a close asked now is taken when everything below is back as it was
    u8 ring[64];
    hgSpRing(ring);
    u16 colours[256];
    for (int i = 0; i < 256; ++i) colours[i] = BG_PALETTE[i];
    const u32 display = REG_DISPCNT;
    const u8 blockB = VRAM_B_CR;

    REG_MASTER_BRIGHT = hgHwHeldWord();         // full black or white (it is already: said again, the pattern must never show)
    VRAM_B_CR = VRAM_ENABLE;                    // plain memory: where a capture can land
    pattern(ring);
    REG_BG1CNT = LayerWord[0];
    REG_BG2CNT = LayerWord[1];
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG1 | BLEND_DST_BG2;   // layer 1 added onto layer 2, both whole
    REG_BLDALPHA = 16 | 16 << 8;
    REG_DISPCNT = MODE_0_2D | DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE;

    u16 words[4] = {0, 0, 0, 0};
    u32 frames = 0;
    unsigned why[2] = {0, 0};
    u32 detail = 0;
#ifdef HG_TEST_SCROLL_PLANT
    // Test images only: values planted in the four words must all come back. The last ones stay,
    // as "the game's", for the reading below and the write back at the return.
    {
        volatile u16 *const hidden = reinterpret_cast<volatile u16 *>(0x04000014);
        u32 seed = 0x5c2011e5, tries = 0, back = 0;
        for (; tries < HG_TEST_SCROLL_PLANT; ++tries) {
            u16 planted[4], read[4] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
            for (int i = 0; i < 4; ++i) {
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                planted[i] = tries < 4 ? (tries & 1 ? 511 : 0) ^ (tries & 2 ? 7 * i : 0) : seed & 511;
                hidden[i] = planted[i];
            }
            u32 unused = 0;
            const bool ok = capture(ring, read, &unused, why, &detail);
            if (ok && read[0] == planted[0] && read[1] == planted[1] && read[2] == planted[2] && read[3] == planted[3]) ++back;
            else if (!hgHwScrollTest[2]) { hgHwScrollTest[2] = 1 + tries; for (int i = 0; i < 4; ++i) { hgHwScrollTest[3 + i] = planted[i]; hgHwScrollTest[7 + i] = read[i]; } }
        }
        hgHwScrollTest[0] = tries; hgHwScrollTest[1] = back;
    }
#endif
    capture(ring, words, &frames, why, &detail);

    REG_DISPCNT = display;
    REG_BLDCNT = 0;
    REG_BLDALPHA = 0;
    REG_BG1CNT = 0;
    REG_BG2CNT = 0;
    armFillMem32(reinterpret_cast<void *>(Tiles), 0, PatternBytes);
    (void)Maps;
    for (int i = 0; i < 256; ++i) BG_PALETTE[i] = colours[i];
    VRAM_B_CR = blockB;
    hgHwScrollMeasured(words, why[0], why[1], detail, frames);
    hgHwLeaveHold(false);
}

// The same reading at a later visit of a kept Home (interface 2.6): the game ran in between, so its four
// words may be others now. Home's own picture is in all its video memory this time: the pattern's 32 KiB of
// block E and the capture's 32 KiB at the end of block B are kept in main memory meanwhile and put back, and
// the capture is 64 rows. Both screens are full black throughout. The block-mapping words are Home's again
// before this is called (d2VideoAgain).
void d2MeasureScrollAgain() {
    {   // Interface 2.6: the loader read the game's four words at the tap and hands them over.
        const HomeGuestBoot *boot = hgBoot();
        if (boot && (boot->flags & HGA_BOOT_SCROLL)) { hgHwScrollMeasured(boot->gameScroll, 0, 0, 0, 0); return; }
    }
    // Kept in the drawings' shared room: Home was put aside between two of them (menuHomeAside), and every drawing sets
    // what it reads there. Never while homeEnding's painter runs, a thread that draws there too: its question's sheet is up
    // then, and a tap ends Home instead of putting it aside.
    static_assert(PatternBytes + SmallBytes <= GameCaseInteriorRaster::DrawingRoom);
    u8 *const kept = GameCaseInteriorRaster::drawingRoom();
    hgHwLeaveHold(true);
    u8 ring[64];
    hgSpRing(ring);
    u16 colours[256];
    for (int i = 0; i < 256; ++i) colours[i] = BG_PALETTE[i];
    const u32 display = REG_DISPCNT;
    const u16 layer1 = REG_BG1CNT, layer2 = REG_BG2CNT, blend = REG_BLDCNT, alpha = REG_BLDALPHA;

    REG_MASTER_BRIGHT = hgHwHeldWord();
    REG_DISPCNT = MODE_0_2D;
    armCopyMem32(kept, reinterpret_cast<const void *>(Tiles), PatternBytes);
    VRAM_B_CR = VRAM_ENABLE;
    armCopyMem32(kept + PatternBytes, reinterpret_cast<const void *>(Captured + SmallAt), SmallBytes);
    pattern(ring);
    REG_BG1CNT = LayerWord[0];
    REG_BG2CNT = LayerWord[1];
    REG_BLDCNT = BLEND_ALPHA | BLEND_SRC_BG1 | BLEND_DST_BG2;
    REG_BLDALPHA = 16 | 16 << 8;
    REG_DISPCNT = MODE_0_2D | DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE;

    u16 words[4] = {0, 0, 0, 0};
    u32 frames = 0;
    unsigned why[2] = {0, 0};
    u32 detail = 0;
    capture(ring, words, &frames, why, &detail, true);

    REG_DISPCNT = MODE_0_2D;
    armCopyMem32(reinterpret_cast<void *>(Tiles), kept, PatternBytes);
    armCopyMem32(reinterpret_cast<void *>(Captured + SmallAt), kept + PatternBytes, SmallBytes);
    for (int i = 0; i < 256; ++i) BG_PALETTE[i] = colours[i];
    vramSetBankB(VRAM_B_MAIN_SPRITE_0x06420000);
    REG_BG1CNT = layer1;
    REG_BG2CNT = layer2;
    REG_BLDCNT = blend;
    REG_BLDALPHA = alpha;
    REG_DISPCNT = display;
    hgHwScrollMeasured(words, why[0], why[1], detail, frames);
    hgHwLeaveHold(false);
}
#endif
