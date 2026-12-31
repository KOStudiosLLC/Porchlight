/*
 * hudPillArt.h - the level pill's pixels: one design, every program.
 *
 * The pill the menu has shown since v59e26 (ThemeTextures.cpp's composeVolumeHud)
 * and the pill the Settings app shows (lane/settings-hud, HUD-SYSTEM-SPEC.md
 * plan step 11, DECISIONS row 118: pills behave identically everywhere) are the
 * SAME code: the rounded body, the rim, the speaker / brightness glyph, the
 * waves and the sub-pixel fill live here and nowhere else. A platform hands in
 * its own colours (its material, its ink, its accent) and gets identical
 * pixels for identical inputs - the host test settings_hud_test.py compares
 * the menu's frames and the Settings app's frame by frame, pixel by pixel.
 *
 * The picture is one 32x64 16-bit bitmap: the body is the 22x62 rounded rect
 * at (5,1), radius 10, exactly where navHudPlace.h / hudPillPlace.h place it.
 * Bit 15 of a pixel is the sprite's opaque flag; clear pixels are transparent.
 *
 * compose takes:
 *   fillQ8  the fill's live height on the VOLUME scale, value x 256 (hudCore.h's
 *           lane fill, the spring already stepped - compose never glides by
 *           itself). A brightness lane is scaled by the CALLER the menu's way:
 *           fill * 31 / 4 (ThemeTextures::drawVolumeHud);
 *   max     the fillPx256 divisor (HUD_VOLUME_MAX = 31 on both platforms, so
 *           the track fills identically for identical fillQ8);
 *   mute    draw the muted speaker (volume lane at level 0);
 *   kind    HUD_LEVEL_VOLUME or HUD_LEVEL_BRIGHTNESS: the glyph;
 *   ripple  0 none, else a phase 1..12 of the current step's ripple;
 *   dir     +1 the wave steps outward, -1 inward;
 *   bg      the material's colour (RGB15, bit 15 clear);
 *   ink     the glyph / rim / track ink (RGB15, bit 15 as you like it);
 *   accent  the fill's colour;
 *   alphaOn blend against the material (the menu's themes that use alpha
 *           blending, and Settings always) or keep the flat colour (the menu's
 *           themes that do not - themealphablend's own rule).
 */
#ifndef HUD_PILL_ART_H
#define HUD_PILL_ART_H

#include <cstdint>
#include <cstring>
#include "common/hudCore.h"

namespace hudPill {

constexpr int W = 32, H = 64;              // the sprite's bitmap
constexpr int BodyX = 5, BodyY = 1, BodyW = 22, BodyH = 62, BodyR = 10;

/* The speaker on a 13x8 grid (v59e26's art, unchanged), its muted form, and
 * the sun the status bar lane shipped for the brightness pill (91c5b8291):
 * the centre disc with a ray to each end and each diagonal, the same hand-cut
 * style on the same 13 px grid. These are the approved brightness pixels —
 * the menu's and the Settings app's pill draws exactly this. */
static const char *const kVolIcon[8] = {
    "....#.....3..",
    "...##...2..3.",
    "#####.1..2..3",
    "#####..1.2..3",
    "#####..1.2..3",
    "#####.1..2..3",
    "...##...2..3.",
    "....#.....3..",
};
static const char *const kVolMute[8] = {
    "....#........",
    "...##........",
    "#####..x...x.",
    "#####...x.x..",
    "#####....x...",
    "#####...x.x..",
    "...##..x...x.",
    "....#........",
};
static const char *const kSunIcon[8] = {
    "......#......",
    "...#.....#...",
    ".....###.....",
    "..#.#####.#..",
    "....#####....",
    ".....###.....",
    "...#.....#...",
    "......#......",
};

/* The menu's own alphablend (graphics/color.cpp), RGB15 channels, alpha 0..255. */
[[gnu::noinline]] inline uint16_t blend(uint16_t fg, uint16_t bg, int alpha) {   // (few dots of a picture need it, and Home has no room to have it five times)
    auto clamp255 = [](int v) { return v < 255 ? v : 255; };
    int out_r = (fg & 31) * alpha + (bg & 31) * (255 - alpha);
    int out_g = (((fg >> 5) & 31) * alpha + ((bg >> 5) & 31) * (255 - alpha));
    int out_b = (((fg >> 10) & 31) * alpha + ((bg >> 10) & 31) * (255 - alpha));
    out_r = clamp255((out_r + 1 + (out_r >> 8)) >> 8);
    out_g = clamp255((out_g + 1 + (out_g >> 8)) >> 8);
    out_b = clamp255((out_b + 1 + (out_b >> 8)) >> 8);
    return (uint16_t)(0x8000 | (out_b << 10) | (out_g << 5) | out_r);
}
/* themealphablend's rule: themes that do not alpha-blend keep the foreground. */
inline uint16_t blendIf(bool alphaOn, uint16_t fg, uint16_t bg, int alpha) {
    return alphaOn ? blend(fg, bg, alpha) : fg;
}

/* The six colours a pill is made of. Worked out here and nowhere else: whoever draws it over a running game gets them ready (home_close.h HOME_LEVELS_KEY). */
struct Look { uint16_t body, rim, trough, ink, fill, high; };
[[gnu::noinline, gnu::cold]] inline Look look(uint16_t bg, uint16_t ink, uint16_t accent, bool alphaOn = true) {
    return {uint16_t(bg | 0x8000), uint16_t(blendIf(alphaOn, ink, bg, 70) | 0x8000), uint16_t(blendIf(alphaOn, ink, bg, 36) | 0x8000), uint16_t(ink | 0x8000),
            uint16_t(accent | 0x8000), uint16_t(blendIf(alphaOn, 0x7FFF, accent, 90) | 0x8000)};
}
/* A theme's colour as the level on this body: as it is where it stands out, or a little lighter on a dark body and darker on a light one, still the same hue. One that
 * needs more than that would come out as a dull mixture (a red on Persona 5's red bar): then the level is of the ink, as the sign below it. */
[[gnu::noinline, gnu::cold]] inline uint16_t fillOn(uint16_t accent, uint16_t body, uint16_t ink) {
    const uint16_t far = hudIsDark(body) ? 0x7FFF : 0;
    for (int w = 0; w <= 72; w += 24) { const uint16_t c = hudMix(accent & 0x7FFF, far, w); if (hudContrast(c, body) >= HUD_CONTRAST_FLOOR) return c; }
    return ink & 0x7FFF;
}

/* Compose one frame of the pill into f (W x H uint16s). Identical inputs and
 * identical alphaOn give byte-identical output on every platform. */
inline void compose(uint16_t *f, int fillQ8, bool mute, int kind, int ripple, int dir, const Look &is, bool alphaOn, int max) {
    const uint16_t body = is.body, rim = is.rim, trough = is.trough, ink = is.ink, accent = is.fill, fillHi = is.high;
    std::memset(f, 0, sizeof(uint16_t) * W * H);
    auto at = [&](int x, int y) -> uint16_t & { return f[y * W + x]; };
    // A rounded rectangle as a mask; the rim is the inside pixels with an outside 4-neighbour.
    auto inRound = [](int x, int y, int x0, int y0, int w, int h, int r) {
        if (x < x0 || x >= x0 + w || y < y0 || y >= y0 + h) return false;
        const int lx = x - x0, ly = y - y0;
        const int cx = lx < r ? r : lx >= w - r ? w - r - 1 : lx, cy = ly < r ? r : ly >= h - r ? h - r - 1 : ly;
        return (lx - cx) * (lx - cx) + (ly - cy) * (ly - cy) <= r * r;
    };
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        if (!inRound(x, y, BodyX, BodyY, BodyW, BodyH, BodyR)) continue;
        const bool edge = !inRound(x - 1, y, BodyX, BodyY, BodyW, BodyH, BodyR) ||
                          !inRound(x + 1, y, BodyX, BodyY, BodyW, BodyH, BodyR) ||
                          !inRound(x, y - 1, BodyX, BodyY, BodyW, BodyH, BodyR) ||
                          !inRound(x, y + 1, BodyX, BodyY, BodyW, BodyH, BodyR);
        at(x, y) = edge ? rim : body;
    }
    // The glyph at the foot.
    constexpr int IX = BodyX + (BodyW - 13) / 2, IY = BodyY + BodyH - 6 - 8;
    // Which wave is lit, and how strongly: a ripple steps outward (or inward) one
    // wave every 4 frames and fades as it goes.
    const int lit = ripple <= 0 ? 0 : dir > 0 ? 1 + (ripple - 1) / 4 : 3 - (ripple - 1) / 4;
    const int waveAlpha = ripple <= 0 ? 0 : 255 - (ripple - 1) * 16;
    const char *const *art = kind == HUD_LEVEL_BRIGHTNESS ? kSunIcon
                             : mute ? kVolMute : kVolIcon;
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 13; ++x) {
        const char c = art[y][x];
        if (c == '#' || c == 'x') at(IX + x, IY + y) = ink;
        else if (c >= '1' && c <= '3' && !mute && c - '0' == lit)
            at(IX + x, IY + y) = blendIf(alphaOn, accent, body, waveAlpha) | 0x8000;
    }
    // The track, and the level filling it from the bottom at sub-pixel height: the
    // row the level has only partly reached is blended by how far into it it is,
    // so a step - barely more than a pixel - glides instead of jumping.
    constexpr int TX = BodyX + 6, TY = BodyY + 6, TW = 10, TR = 5;
    const int TH = IY - 5 - TY;
    const int fillPx256 = (TH * fillQ8) / (max > 0 ? max : HUD_VOLUME_MAX);   // fillQ8: value x 256
    const int fullRows = fillPx256 >> 8, frac = fillPx256 & 255;
    for (int y = TY; y < TY + TH; ++y) for (int x = TX; x < TX + TW; ++x) {
        if (!inRound(x, y, TX, TY, TW, TH, TR)) continue;
        const int fromBottom = TY + TH - 1 - y;
        const bool hi = x == TX + 1 || !inRound(x - 1, y, TX, TY, TW, TH, TR);
        const uint16_t solid = hi ? fillHi : (uint16_t)(accent | 0x8000);
        if (fromBottom < fullRows) at(x, y) = solid;
        else if (fromBottom == fullRows && frac) at(x, y) = blendIf(alphaOn, solid, trough, frac) | 0x8000;
        else at(x, y) = trough;
    }
}
/* The same from the three colours it is worked out of. */
inline void compose(uint16_t *f, int fillQ8, bool mute, int kind, int ripple, int dir,
                    uint16_t bg, uint16_t ink, uint16_t accent, bool alphaOn, int max) {
    compose(f, fillQ8, mute, kind, ripple, dir, look(bg, ink, accent, alphaOn), alphaOn, max);
}

}  // namespace hudPill

#endif /* HUD_PILL_ART_H */
