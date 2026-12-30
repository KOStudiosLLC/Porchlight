/*
 * home_hw.h - the hardware session's plain arithmetic (interface 2.5, section
 * 6c): no register, no memory access, so tools/home_abi_test.c runs exactly
 * this code on the host (with planted faults).
 */
#ifndef HOME_HW_H
#define HOME_HW_H
#include <stdint.h>
#include "homeGuestAbi.h"

#define HSV_HW_FADE_STEPS 6u

/* The brightness word at step i of HSV_HW_FADE_STEPS between the game's own
 * word (i = 0, returned as it is) and full black (the last step). A picture
 * the game had whitened goes back to plain in the first half and to black in
 * the second; one it had darkened goes on from its own level. */
static inline uint16_t hsvHwBright(uint32_t game, uint32_t i)
{
    const uint32_t mode = (game >> 14) & 3u;
    uint32_t f = game & 0x1Fu;
    if (f > 16u) f = 16u;
    if (!i) return (uint16_t)game;
    if (mode == 1u && f) {
        const uint32_t half = HSV_HW_FADE_STEPS / 2u;
        if (i <= half) return (uint16_t)(0x4000u | (f * (half - i) / half));
        return (uint16_t)(0x8000u | (16u * (i - half) / (HSV_HW_FADE_STEPS - half)));
    }
    if (mode != 2u) f = 0;
    return (uint16_t)(0x8000u | (f + (16u - f) * i / HSV_HW_FADE_STEPS));
}

/* 2.7 (section 6e): the brightness word at step i of HSV_HW_WHITE_STEPS between the game's own word (i = 0,
 * returned as it is) and full white (the last step): quick at first, never darker from one step to the next. */
#define HSV_HW_WHITE_STEPS 4u
#define HSV_HW_WHITE       0x4010u
static inline uint16_t hsvHwWhite(uint32_t game, uint32_t i)
{
    static const uint8_t part[HSV_HW_WHITE_STEPS + 1u] = { 0, 6, 11, 14, 16 };
    const uint32_t mode = (game >> 14) & 3u;
    int32_t f = (int32_t)(game & 0x1Fu);
    if (f > 16) f = 16;
    if (!i) return (uint16_t)game;
    const int32_t from = mode == 1u ? f : mode == 2u ? -f : 0;
    const int32_t light = from + (16 - from) * part[i] / 16;
    return (uint16_t)(light < 0 ? 0x8000u | (uint32_t)-light : 0x4000u | (uint32_t)light);
}

/* 2.7 (section 6e): the photo on its way to the resting card. One step of p (Q12) towards `to` from either side, and the pose at p: the two
 * attribute words of the twelve entries that change, and the zoom table's first and last word. */
static inline uint32_t hsvHwShrinkTo(uint32_t p, uint32_t to)
{
    const uint32_t left = p < to ? to - p : p - to, part = (9u * left + 19u) / 20u, step = part > 64u ? part : 64u;
    if (to == HGA_PHOTO_WAITS && p < to) return hgaShrink(p, to);
    return left <= 64u ? to : p < to ? p + step : p - step;
}
typedef struct HsvHwPose { uint16_t word[12][2], zoomX, zoomY; } HsvHwPose;
static inline void hsvHwPose(HsvHwPose *o, uint32_t shrink, uint32_t group)
{
    const int32_t p = (int32_t)shrink;
    const int32_t x0 = (p + 32) >> 6, x1 = 256 - x0, y0 = (5 * p + 256) >> 9, y1 = 192 - ((7 * p + 256) >> 9);
    int32_t w = 2 * ((x1 - x0 + 4) / 8), h = 2 * ((y1 - y0 + 3) / 6);
    if (w > 64) w = 64;
    if (h > 64) h = 64;
    const int32_t left = (x0 + x1) / 2 - 2 * w, top = (y0 + y1) / 2 - 3 * h / 2;
    for (int32_t b = 0; b < 12; ++b) {
        const int32_t x = left + (b & 3) * w + w / 2 - 32, at = top + (b >> 2) * h, y = at + h / 2 - 32;
        o->word[b][0] = (uint16_t)(at >= 192 ? 0x0200 : (y & 255) | 0x0D00);
        o->word[b][1] = (uint16_t)((x & 511) | 0xC000 | (int32_t)(group << 9));
    }
    o->zoomX = (uint16_t)(16384 / w);
    o->zoomY = (uint16_t)(16384 / h);
}

/* The nine video blocks in the order they are put aside: the low byte of each
 * block's mapping word (0x040002xx) and its size in KiB. Plainly mapped they
 * follow one another from 0x06800000 in this order. */
#define HSV_HW_BANKS 9u
static const struct { uint8_t reg; uint8_t pad; uint16_t kib; } hsvHwBank[HSV_HW_BANKS] = {
    { 0x40, 0, 128 }, { 0x41, 0, 128 }, { 0x42, 0, 128 }, { 0x43, 0, 128 }, { 0x44, 0, 64 },
    { 0x45, 0, 16 }, { 0x46, 0, 16 }, { 0x48, 0, 32 }, { 0x49, 0, 16 },
};
#endif
