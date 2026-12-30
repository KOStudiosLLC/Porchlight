#pragma once
// HOW A START ENDS, LINE BY LINE: the light out of the slot at the click, then the game's colour out of it over both screens. The words for the
// engines' windows and their lightness, as a channel writes them at each line's end. The menu (launchCard.cpp) and Home (homeGuest/homeCircle.cpp).
#include <algorithm>
#include <nds.h>
#include <calico/arm/common.h>
#include <calico/arm/cache.h>
namespace LaunchFlood {
constexpr int Rows = 192, Gap = 44;                    // Gap: dots between the screens (LaunchTile::Between)
constexpr int root(int n) { int r = 0; for (int b = 256; b; b >>= 1) if ((r + b) * (r + b) <= n) r += b; return r; }
// Each line of each engine: what the two windows are there. Inside the first there is no layer, so the engine shows its first
// colour; the second is the rim, a little lighter. A line that lies in it whole has no layer anywhere: a window has no right edge at 256.
__attribute__((target("arm"), optimize("O2"))) inline void circle(u32 (*to)[Rows][3], int r, int only = -1, bool layer = false) {   // only: that engine, else both. layer: inside of it the second layer (launchCard.cpp, coverSet)
    constexpr int Rim = 7;
    constexpr u32 All = 0x1F, Lit = 0x3F;
    for (int i = 0; i < Rows; ++i) {
        const int far = Gap / 2 + i, inner = r * r - far * far, outer = (r + Rim) * (r + Rim) - far * far;
        const int a = inner > 0 ? std::min(128, root(inner)) : 0, b = outer > 0 ? std::min(128, root(outer)) : 0;
        u32 h = 0, how;
        if (a >= 128) how = 0;
        else {
            h = a ? (128 - a) << 8 | (128 + a) : 0;
            if (b >= 128) how = Lit << 16;                                          // the rim goes past both sides: all that is not the colour
            else { if (b) h |= u32((128 - b) << 8 | (128 + b)) << 16; how = All << 16; }
            how |= Lit << 8;
        }
        const u32 v = Rows | Rows << 16;
        u32 *const up = to[1][Rows - 1 - i], *const low = to[0][i];                // the second engine is above
        if (only) { up[0] = h; up[1] = v; up[2] = !layer ? how : a >= 128 ? 0x040404 : (how & ~0x040404u) | 4; }
        if (only != 1) { low[0] = h; low[1] = v; low[2] = how; }
    }
    armDCacheFlush(to, 2 * Rows * 3 * 4);
}
// The light in the slot when it clicks: a line's lightness from its distance to the hinge
__attribute__((target("arm"), optimize("O2"))) inline void hingeLines(u32 (*to)[Rows], const u8 *fall, int at) {
    static constexpr u8 Amount[] = {240, 187, 146, 113, 88, 69, 54, 42, 32, 25};    // of 16 x 16: 15 e^(-at/4)
    static constexpr u16 Step[] = {256, 2304, 1280, 3328};                          // sixteen steps are bands on a dark theme: mixed line by line
    for (int i = 0; i < Rows; ++i) to[0][i] = to[1][Rows - 1 - i] = (Amount[at] * fall[i] + Step[i & 3]) >> 12;
    armDCacheFlush(to, 2 * Rows * 4);
}
// How it falls off, line by line from the hinge.
inline void fallOff(u8 *fall) { for (int i = 0, f = 255 * 256; i < Rows; ++i, f = f * 246 / 256) fall[i] = f >> 8; }
}
