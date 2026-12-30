#pragma once
#include <algorithm>
#include <cstdint>

// The light the object stands in. The artwork behind it is the theme's own,
// pixel for pixel.
//
// This used to also defocus the wallpaper: a five-tap cross blur with taps at
// +-2 px, weighted `edge/8` (the wallpaper replaced OUTRIGHT by the blur at the
// centre of the screen, >=50% over 38% of the stage), and on top of that up to
// 31% of the mean of the stage's four corner pixels. Measured on a real capture
// it destroyed 45% of the local detail in the middle of the screen on
// high-contrast art and laid a grey oval over flat art; it read as a smudge
// rather than as depth, and the mean object-to-background contrast went DOWN,
// not up. Both terms are gone. What is left is the part that was actually
// asked for - a broad light pool, a ground pool and a gentle edge falloff -
// and it needs no neighbour and no foreign colour, so nothing can smear and
// nothing can drift. Evidence:
// ds/rig-responsive/top-screen-matte-20260918/README.md.
//
// Still prepared once per presentation; steady animation only copies cached
// pixels.
namespace GameCaseBackdrop {
constexpr int Width = 256, Height = 152;
inline uint16_t pixel(int x, int y, uint16_t centre, int field) {
    // Feather into the unchanged status/control bands. No visible rectangular
    // vignette edge and no horizon line cutting through the theme illustration.
    const int radius = (x-128)*(x-128)*4 + (y-76)*(y-76)*12;
    const int edge = x == 0 || x == 255 || y == 0 || y == 151 ? 0 : std::max(0, 65536-radius) / 256;
    if (!edge) return centre;
    const int dx = x - 112, dy = y - 45;
    const int glow = std::max(0, 8192 - dx*dx/2 - dy*dy);
    const int ground = std::max(0, 4096 - (x-128)*(x-128)/2 - (y-137)*(y-137)*16);
    const int falloff = std::min(4096, (x-128)*(x-128)/2 + (y-72)*(y-72));
    const int light = (glow * 5 + ground * 4 - falloff * 4) * edge / 8192;
    // Complementary rounding uses the theme's existing de-band fields. The
    // artwork itself retains its original sharp texture.
    constexpr int dither[2][2] = {{0, 2}, {3, 1}};
    const int rounding = field ? 224 - dither[y & 1][x & 1] * 64 : 32 + dither[y & 1][x & 1] * 64;
    const int amount = (std::abs(light) + rounding) / 256;
    if (!amount) return centre;
    // Separated RGB lanes process all three channels with each multiply.
    constexpr uint32_t mask = 0x03E07C1F;
    constexpr uint32_t unit = 0x00200401;
    const uint32_t original = (centre | uint32_t(centre) << 16) & mask;
    const uint32_t lit = ((original * (32-amount) + (light > 0 ? mask * amount : 0) + unit * 16) >> 5) & mask;
    return 0x8000 | lit | (lit >> 16);
}
}
