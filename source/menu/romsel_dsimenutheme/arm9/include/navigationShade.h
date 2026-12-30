#pragma once
#include <stdint.h>

static const uint8_t nav_shade_bayer[16] = {0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};

// One channel (0-31) kept at keep/255, rounded up past its dither threshold.
static inline unsigned nav_shade_channel(unsigned channel, unsigned keep, unsigned threshold) {
    const unsigned product = channel * keep;
    // product / 255 by multiplication (exact for every product below 65536;
    // the ARM9 has no divider and a library division per channel per pixel
    // was a visible share of the menu's start-up)
    unsigned shaded = (product * 0x8081u) >> 23;
    if (product - shaded * 255u > threshold && shaded < channel) ++shaded;
    return shaded;
}

// Ordered rounding softens RGB555 bands without brightening source colours.
static inline uint16_t nav_shadow_pixel(uint16_t pixel, uint8_t opacity, unsigned x, unsigned y) {
    const unsigned threshold = nav_shade_bayer[(y&3)*4+(x&3)]*16+8;
    uint16_t out = pixel & 0x8000;
    for (unsigned shift = 0; shift <= 10; shift += 5)
        out |= (uint16_t)(nav_shade_channel((pixel >> shift) & 31, 255u - opacity, threshold) << shift);
    return out;
}

// One row of pixels at one opacity: exactly nav_shadow_pixel's pixels, from a
// 32-entry table per dither column (the row's four thresholds) instead of three
// multiplications per pixel. The top border's 70 shaded rows took 1.3 frames of
// Home's start-up with the per-pixel form (EMULATOR profile, home-stage3).
// x0 is the row's first x (the dither column follows x & 3).
static inline void nav_shadow_row(uint16_t *row, unsigned n, uint8_t opacity, unsigned x0, unsigned y) {
    uint8_t table[4][32];
    for (unsigned c = 0; c < 4; ++c) {
        const unsigned threshold = nav_shade_bayer[(y&3)*4+c]*16+8;
        for (unsigned channel = 0; channel < 32; ++channel)
            table[c][channel] = (uint8_t)nav_shade_channel(channel, 255u - opacity, threshold);
    }
    for (unsigned i = 0; i < n; ++i) {
        const uint8_t *t = table[(x0 + i) & 3];
        const unsigned p = row[i];
        row[i] = (uint16_t)((p & 0x8000u) | t[p & 31u] | ((unsigned)t[(p >> 5) & 31u] << 5) | ((unsigned)t[(p >> 10) & 31u] << 10));
    }
}

// Measure the fixed theme once. A quiet footer needs only a little depth;
// high-contrast artwork needs more separation. Percentiles ignore small accents.
static inline unsigned nav_footer_opacity(const uint16_t *pixels) {
    unsigned histogram[32] = {0}, sum = 0, low = 0, high = 31;
    for (unsigned i = 146*256; i < 192*256; ++i) {
        const unsigned p = pixels[i];
        ++histogram[((3*(p&31)+6*((p>>5)&31)+((p>>10)&31)) * 205u) >> 11];   // / 10, exact up to 310
    }
    for (unsigned i = 0; i < 32; ++i) {
        sum += histogram[i];
        if (sum <= 46*256/10) low = i+1;
        if (sum > 46*256*9/10) { high = i; break; }
    }
    const unsigned spread = high-low;
    const unsigned opacity = 72+(spread > 8 ? (spread-8)*6 : 0);
    return opacity < 200 ? opacity : 200;
}
