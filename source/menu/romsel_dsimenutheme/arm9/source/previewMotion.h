#pragma once
#include "graphics/clipOnto.h"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace PreviewMotion {
constexpr unsigned IntroFrames = 12, ExitFrames = 9;
// Ease-out quadratic on the display clock. Each image is blended from the
// original endpoints, so a slow frame never changes the curve or its duration.
inline unsigned amount(unsigned age, unsigned duration) {
    const unsigned remaining = duration - std::min(age, duration);
    return 32 - (32 * remaining * remaining + duration * duration / 2) / (duration * duration);
}
constexpr uint32_t Channels = 0x03E07C1F;
inline uint32_t expand(uint16_t pixel) {
    return (pixel | (uint32_t(pixel) << 16)) & Channels;
}
#if defined(__arm__)
__attribute__((target("arm"), always_inline))
#endif
inline uint32_t mixChannels(uint32_t from, uint32_t to, unsigned amount) {
    // Unsigned modular arithmetic is identical to the two-product blend.
    // Keep the channels separated through all four interpolation steps.
    uint32_t weighted;
#if defined(__arm__)
    // ARM9 multiply timing depends on Rs. Keep the small 0..32 weight there.
    asm("mla %0, %1, %2, %3" : "=&r"(weighted)
        : "r"(to - from), "r"(amount), "r"(from << 5));
#else
    weighted = (from << 5) + (to - from) * amount;
#endif
    return (weighted >> 5) & Channels;
}
inline uint16_t pack(uint32_t pixel) {
    return 0x8000 | pixel | (pixel >> 16);
}
inline uint16_t mix(uint16_t from, uint16_t to, unsigned amount) {
    return pack(mixChannels(expand(from), expand(to), amount));
}

// A whole picture evenly into the stage, no change of size: two dots a word, one multiplication a dot. Some 12 ms on a console
// where compose() takes 40.
#if defined(__arm__)
__attribute__((target("arm"), noinline))
#endif
inline void fade(uint16_t *out, const uint16_t *stage, const uint16_t *picture, unsigned strength) {
    typedef uint32_t __attribute__((may_alias)) Two;
    Two *o = reinterpret_cast<Two *>(out);
    const Two *s = reinterpret_cast<const Two *>(stage), *p = reinterpret_cast<const Two *>(picture);
    for (int i = 0; i < 256 * 192 / 2; ++i) {
        const uint32_t a = s[i], b = p[i];
        const uint32_t low = mixChannels((a << 16 | (a & 0xFFFF)) & Channels, (b << 16 | (b & 0xFFFF)) & Channels, strength);
        const uint32_t high = mixChannels((a >> 16 | (a & 0xFFFF0000)) & Channels, (b >> 16 | (b & 0xFFFF0000)) & Channels, strength);
        o[i] = ((low | low >> 16) & 0xFFFF) | (high | high >> 16) << 16 | 0x80008000;
    }
}

// THE SAME WAY IN WITHOUT A LAYER, for Home: dot for dot what the second engine shows in the menu (graphics/clipFade.cpp, show() and put()):
// the nearest dot of two rows of three, sixteenths, the stage outside. One look-up and one multiplication a dot, so that every
// refresh can have its step; compose() reads four dots for each and fits in every fourth. `room`: 256 bytes.
#if defined(__arm__)
__attribute__((target("arm"), noinline))
#endif
inline void arriveRow(uint16_t *out, const uint16_t *stage, const uint16_t *row, const uint8_t *from, int x, int end, unsigned amount) {
    typedef uint32_t __attribute__((may_alias)) Two;
    if (x & 1) { out[x] = mix(stage[x], row[from[x]], amount); ++x; }
    for (; x + 1 < end; x += 2) {
        const uint32_t a = *reinterpret_cast<const Two *>(stage + x), p = row[from[x]], q = row[from[x + 1]];
        const uint32_t low = mixChannels((a << 16 | (a & 0xFFFF)) & Channels, (p | p << 16) & Channels, amount);
        const uint32_t high = mixChannels((a >> 16 | (a & 0xFFFF0000)) & Channels, (q | q << 16) & Channels, amount);
        *reinterpret_cast<Two *>(out + x) = ((low | low >> 16) & 0xFFFF) | (high | high >> 16) << 16 | 0x80008000;
    }
    if (x < end) out[x] = mix(stage[x], row[from[x]], amount);
}
inline void arrive(uint16_t *out, const uint16_t *stage, const uint16_t *picture, unsigned of32, uint8_t *room) {
    if (of32 >= 32) { std::copy(picture, picture + 256 * 192, out); return; }
    const int scale = 3840 + int(of32) * 8, pa = 256 * 4096 / scale, pd = 170 * 4096 / scale;
    const int x0 = 128 * 256 - 128 * pa, y0 = 64 * 256 - 96 * pd;
    const int left = x0 < 0 ? (-x0 + pa - 1) / pa : 0, top = y0 < 0 ? (-y0 + pd - 1) / pd : 0;
    for (int x = left; x < 256 - left; ++x) room[x] = uint8_t((x0 + x * pa) >> 8);
    const unsigned amount = (of32 + 1) / 2 * 2;
    for (int y = 0; y < 192; ++y, out += 256, stage += 256) {
        if (y < top || y >= 192 - top) { std::copy(stage, stage + 256, out); continue; }
        std::copy(stage, stage + left, out);
        arriveRow(out, stage, picture + ((3 * ((y0 + y * pd) >> 8) + 1) >> 1) * 256, room, left, 256 - left, amount);
        std::copy(stage + 256 - left, stage + 256, out + 256 - left);
    }
}

// The heart of it, two dots at a time: a word of the stage gives red and blue of the first dot with green of the second, and turned round the
// other three, so that two look-ups and two multiplications make both. `end`: of the stage's words; f: where the first dot is taken from, 1/256.
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
inline void layerPairs(uint32_t *out, const uint32_t __attribute__((may_alias)) *stage, const uint32_t __attribute__((may_alias)) *end, const uint8_t *row, const uint32_t *table, int f, int pa, unsigned its, uint32_t M) {
    const auto pair = [&](int i) __attribute__((always_inline)) {
        uint32_t two = stage[i], a = row[f >> 8]; f += pa;
        uint32_t b = row[f >> 8]; f += pa;
        a = table[a];
        const uint32_t first = two & M;
        b = table[b];
        two = (two >> 16 | two << 16) & M;
        const uint32_t greens = (a ^ b) >> 21;
        a = first * its + (a ^ greens << 21); b = two * its + (b ^ greens << 21);
        a = a >> 5 & M; b = b >> 5 & M;
        out[i] = a | (b >> 16 | b << 16) | 0x8000u | 0x80000000u;
    };
    for (; end - stage >= 4; stage += 4, out += 4) { pair(0); pair(1); pair(2); pair(3); }
    for (; stage != end; ++stage, ++out) pair(0);
}

// The same where nothing of the stage is seen through it: two look-ups a word.
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
inline void solidPairs(uint32_t *out, const uint32_t *end, const uint8_t *row, const uint16_t *colours, int f, int pa) {
    const auto pair = [&](int i) __attribute__((always_inline)) {
        const uint32_t a = row[f >> 8]; f += pa;
        const uint32_t b = row[f >> 8]; f += pa;
        out[i] = colours[a] | uint32_t(colours[b]) << 16 | 0x80008000u;
    };
    for (; end - out >= 4; out += 4) { pair(0); pair(1); pair(2); pair(3); }
    for (; out != end; ++out) pair(0);
}

// AND STRAIGHT INTO HOME'S SPRITES, a clip on its way in or out, in rows y0 to y1. from(r): row r of the 128 the menu's layer has, one byte a dot, 0 at
// the top; `table`: room for 256 words; put(x, y, dots): 64 dots of row y are made. (The sprites' memory takes eight words in a go in the time of two
// alone: written word by word it was two fifths of the whole.) A dot is a look-up, and one multiplication of the stage's.
// `at` (ClipOnto::At or the like): the part of the screen the picture has, and which of its dots lies where. Outside it, and where `mine` (of 32) is
// nothing, the stage. x0 to x1, sixty-fours: no more of a row is made.
template <class From, class Lies, class Put>
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
void placed(const uint16_t *stage, From from, const uint16_t *colours, const Lies &at, unsigned mine, uint32_t *table, int y0, int y1, int x0, int x1, Put put) {
    typedef uint32_t __attribute__((may_alias)) Two;
    const int pa = at.pa, pd = at.pd, fx = at.x, fy = at.y;
    const unsigned its = 32 - mine;
    uint32_t M = 0xFC1F83E0u;       // turned over here: Home's image check takes the mask itself for an address (graphics/topSprites.cpp)
#if defined(__arm__)
    asm("mvn %0, %0" : "+r"(M));
#else
    M = ~M;
#endif
    static uint32_t piece[32] __attribute__((aligned(32)));      // (four lines that stay in the cache; one processor, one handler)
    if (its) for (int i = 0; i < 256; ++i) table[i] = ((colours[i] | uint32_t(colours[i]) << 16) & M) * mine;
    for (int y = y0; y < y1; ++y) {
        const bool in = mine && y >= at.top && y < at.bottom;
        const int left = in ? at.left : 256, right = in ? at.right : 256;
        const uint8_t *const row = from(in ? (fy + y * pd) >> 8 : 0);
        const auto dot = [&](int x, uint32_t c) -> uint32_t {
            if (x < left || x >= right) return c | 0x8000;
            if (!its) return colours[row[(fx + x * pa) >> 8]] | 0x8000;
            const uint32_t m = (((c | c << 16) & M) * its + table[row[(fx + x * pa) >> 8]]) >> 5 & M;
            return ((m | m >> 16) & 0xFFFF) | 0x8000;
        };
        // In words: the stage to `first`, a word with an edge in it, its own to `last`, the other edge, and the stage again.
        const int first = left & ~1, a = std::min(256, (left + 1) & ~1), last = std::max(a, right & ~1);
        for (int part = x0; part < x1; part += 64) {
            const Two *s = reinterpret_cast<const Two *>(stage + y * 256 + part);
            uint32_t *o = piece;
            int x = part; const int over = part + 64;
            for (const int end = std::min(over, first); x < end; x += 2) *o++ = *s++ | 0x80008000u;
            for (const int end = std::min(over, a); x < end; x += 2, ++s) *o++ = dot(x, *s & 0xFFFF) | dot(x + 1, *s >> 16) << 16;
            if (const int end = std::min(over, last); x < end) {
                const int words = (end - x) / 2;
                if (its) layerPairs(o, s, s + words, row, table, fx + x * pa, pa, its, M); else solidPairs(o, o + words, row, colours, fx + x * pa, pa);
                o += words; s += words; x = end;
            }
            for (const int end = std::min(over, (right + 1) & ~1); x < end; x += 2, ++s) *o++ = dot(x, *s & 0xFFFF) | dot(x + 1, *s >> 16) << 16;
            for (; x < over; x += 2) *o++ = *s++ | 0x80008000u;
            put(part, y, static_cast<const uint32_t *>(piece));
        }
    }
}
using LayerLies = ClipOnto::At;

// A BOX THAT STANDS BECOMES ITS CLIP, in Home (the menu has a layer for it, graphics/topBox.cpp): it comes to the player out of the stage's own dots, `age` of Steps,
// until its front is as wide as the clip's picture on it; and a light goes over that front, behind which is the clip. `all`: the stage around it as well (on its way back).
struct Grows {
    static constexpr int Steps = 10, Lit = 24, Side = 128;                 // Side: how far the light goes in that time (topBox.cpp's layer)
    static constexpr uint16_t Near[Steps + 1] = {0, 500, 1290, 2040, 2650, 3130, 3500, 3770, 3950, 4055, 4096};
    uint8_t left[192], right[192], a[192], b[192];                         // of the screen's rows: the box, and its front
    int y0, y1, top, bottom, x, y, wide;                                   // their rows; the middle of the front and its width, in sixteenths
};
template <class From, class Put>
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
void grown(const uint16_t *stage, From from, const uint16_t *colours, const Grows &g, int age, int picture, bool all, Put put) {
    static uint16_t line[256] __attribute__((aligned(32)));
    const int to = Grows::Near[age], s = 4096 + ((picture * 16 << 12) / g.wide - 4096) * to / 4096, back = (4096 << 16) / s;       // back: dots of the stage a dot of the screen, Q16
    const int cx = g.x + (128 * 16 - g.x) * to / 4096, cy = g.y + (96 * 16 - g.y) * to / 4096, rows = g.bottom - g.top;
    const int light = (Grows::Side + Grows::Lit + rows / 2) * (age - 1) / (Grows::Steps - 2);
    const int first = std::max(0, (cy + (g.y0 * 16 - g.y) * s / 4096) >> 4), last = std::min(192, ((cy + (g.y1 * 16 - g.y) * s / 4096) >> 4) + 1);
    for (int y = all ? 0 : first; y < (all ? 192 : last); ++y) {
        const int Y = (g.y * 4096 + (y * 16 + 8 - cy) * (back >> 4)) >> 16; int x0 = 0, x1 = 0;
        if (Y >= g.y0 && Y < g.y1 && g.left[Y] < g.right[Y]) { x0 = std::max(0, (cx + (g.left[Y] * 16 - g.x) * s / 4096 + 15) >> 4); x1 = std::min(256, (cx + (g.right[Y] * 16 - g.x) * s / 4096 + 15) >> 4); }
        if (x0 >= x1 && !all) continue;
        const int part = all ? 0 : x0 & ~63, end = all ? 256 : (x1 + 63) & ~63;
        memcpy(line + part, stage + y * 256 + part, (end - part) * 2);
        const uint16_t *const own = stage + std::clamp(Y, 0, 191) * 256;
        int X = g.x * 4096 + (x0 * 16 + 8 - cx) * (back >> 4), x = x0;
        if (x0 < x1 && Y >= g.top && Y < g.bottom && g.a[Y] < g.b[Y]) {
            const int in = Y - g.top, edge = std::min<int>(g.b[Y], g.a[Y] + light - in / 2);
            for (; x < x1 && X >> 16 < g.a[Y]; ++x, X += back) line[x] = own[X >> 16] | 0x8000;
            const auto *const clip = from(in * 128 / rows); const int step = (picture << 16) / (g.b[Y] - g.a[Y]);
            int at = (256 - picture) / 2 * 65536 + ((X - g.a[Y] * 65536) >> 8) * (step >> 8);
            for (const int each = (back >> 8) * (step >> 8); x < x1 && X >> 16 < edge; ++x, X += back, at += each) {
                uint32_t c = colours[clip[std::min(at >> 16, 255)]];
                if (const int d = g.a[Y] + light - in / 2 - (X >> 16); d < Grows::Lit) { const int k = std::min(d, Grows::Lit - d) / 2; for (int i = 0; i < 15; i += 5) { const int v = c >> i & 31; c += ((31 - v) * k >> 4) << i; } }
                line[x] = c | 0x8000;
            }
        }
        for (; x < x1; ++x, X += back) line[x] = own[std::min(X >> 16, 255)] | 0x8000;
        for (int p = part; p < end; p += 64) put(p, y, reinterpret_cast<const uint32_t *>(line + p));
    }
}
inline LayerLies layerLies(unsigned of32) {
    const int scale = 3840 + int(of32) * 8, pa = 256 * 4096 / scale, pd = 170 * 4096 / scale, fx = 128 * 256 - 128 * pa, fy = 64 * 256 - 96 * pd;
    const int left = fx < 0 ? (-fx + pa - 1) / pa : 0, top = fy < 0 ? (-fy + pd - 1) / pd : 0;
    return {left, 256 - left, top, 192 - top, pa, pd, fx, fy};
}
template <class From, class Put>
void layer(const uint16_t *stage, From from, const uint16_t *colours, unsigned of32, uint32_t *table, int y0, int y1, Put put) {
    placed(stage, from, colours, layerLies(of32), (of32 + 1) / 2 * 2, table, y0, y1, 0, 256, put);
}

// TWO PICTURES OF THE STAGE, one over into the other: `of` of 32 of the first. A word is two dots.
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
inline void meltWords(uint32_t *out, const uint32_t __attribute__((may_alias)) *first, const uint32_t __attribute__((may_alias)) *second, int words, unsigned of, uint32_t M) {
    const unsigned its = 32 - of;
    for (; words; --words) {
        const uint32_t a = *first++, b = *second++;
        if (a == b) { *out++ = b | 0x80008000u; continue; }
        const uint32_t low = ((a & M) * of + (b & M) * its) >> 5 & M, c = a >> 16 | a << 16, d = b >> 16 | b << 16;
        uint32_t high = ((c & M) * of + (d & M) * its) >> 5 & M;
        *out++ = low | (high >> 16 | high << 16) | 0x80008000u;
    }
}

// Fractional source coordinates keep the subtle depth motion smooth instead
// of stepping whole source pixels. The caller retains the 1KB column map.
struct Axis { int16_t pixel; uint8_t fraction, coverage; };
#if defined(__arm__)
extern Axis columns[256];
extern uint32_t filtered[2][256];
#endif
inline Axis axis(int pixel, int size, int scale) {
    int q = ((2 * pixel - (size - 1)) * 65536) / scale + (size - 1) * 16;
    const int end = (size - 1) * 32;
    const int coverage = std::max(0, std::min(32, std::min((q + 16) * 2, (end + 16 - q) * 2)));
    q = std::max(0, std::min(q, end));
    return {int16_t(q >> 5), uint8_t(q & 31), uint8_t(coverage)};
}
// Almost every pixel is inside the image, where edge coverage is constant.
// Keep that span independent of the edge loop: no per-pixel bounds, coverage
// multiply, or column-map traffic, and enough ARM registers for both blends.
#if defined(__arm__)
__attribute__((target("arm"), section(".itcm"), noinline))
#endif
inline void blendRow(uint16_t *out, const uint16_t *background,
                     const uint32_t *upper, const uint32_t *lower,
                     int count, unsigned fraction, unsigned opacity) {
    for (int x = 0; x < count; ++x) {
        const uint32_t color = mixChannels(expand(background[x]),
            mixChannels(upper[x], lower[x], fraction), opacity);
        out[x] = color | (color >> 16) | 0x8000;
    }
}
// This loop must use ARM instructions too: marking only its caller does not
// carry that target into this separately emitted inline function. Thumb's
// register spills made a single transition frame take several VBlanks.
#if defined(__arm__)
__attribute__((target("arm"), section(".itcm"), noinline))
#endif
inline void compose(uint16_t *out, const uint16_t *background, const uint16_t *picture,
                    unsigned progress, bool entering, Axis *columns) {
    constexpr int Width = 256, Height = 192;
    const unsigned opacity = entering ? std::min(32u, progress) : 32 - std::min(32u, progress);
    if (!opacity) { std::copy(background, background + Width * Height, out); return; }
    if (opacity == 32) { std::copy(picture, picture + Width * Height, out); return; }
    // 93.75% -> 100%, uniformly in both axes, around the screen centre.
    const int scale = 3840 + int(opacity) * 8;
    for (int x = 0; x < Width; ++x) columns[x] = axis(x, Width, scale);
    int first = 0, last = Width;
    while (first < last && columns[first].coverage != 32) ++first;
    while (last > first && columns[last - 1].coverage != 32) --last;
    // Adjacent output rows usually share a source row. Retain its horizontal
    // interpolation in 2KB of static scratch, instead of doing that work twice.
    // Presentation is main-thread-only; no allocations or full-frame cache.
#if !defined(__arm__)
    static uint32_t filtered[2][Width];
#endif
    int cached[2] = {-1, -1};
    for (int y = 0; y < Height; ++y) {
        const Axis row = axis(y, Height, scale);
        if (!row.coverage) {
            std::copy(background + y * Width, background + (y + 1) * Width, out + y * Width);
            continue;
        }
        const int nextRow = std::min(int(row.pixel) + 1, Height - 1);
        for (int sourceY = row.pixel; sourceY <= nextRow; ++sourceY) {
            const int bank = sourceY & 1;
            if (cached[bank] == sourceY) continue;
            const uint16_t *source = picture + sourceY * Width;
            for (int x = 0; x < Width; ++x) {
                const Axis col = columns[x];
                const int next = std::min(int(col.pixel) + 1, Width - 1);
                filtered[bank][x] = mixChannels(expand(source[col.pixel]), expand(source[next]), col.fraction);
            }
            cached[bank] = sourceY;
        }
        const uint32_t *upper = filtered[row.pixel & 1];
        const uint32_t *lower = filtered[nextRow & 1];
        int middleStart = row.coverage == 32 ? first : Width;
        int middleEnd = row.coverage == 32 ? last : Width;
        if (middleStart < middleEnd) blendRow(out + y * Width + first,
            background + y * Width + first, upper + first, lower + first,
            last - first, row.fraction, opacity);
        for (int x = 0; x < Width; ++x) {
            if (x == middleStart) { x = middleEnd; if (x == Width) break; }
            const Axis col = columns[x];
            const unsigned alpha = (opacity * std::min(col.coverage, row.coverage) + 16) >> 5;
            const int at = y * Width + x;
            if (!alpha) { out[at] = background[at]; continue; }
            out[at] = pack(mixChannels(expand(background[at]), mixChannels(upper[x], lower[x], row.fraction), alpha));
        }
    }
}
}
