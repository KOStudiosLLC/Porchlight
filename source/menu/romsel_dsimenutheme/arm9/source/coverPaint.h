#pragma once
// A cover on the upper screen. The view is taken to whole dots of the screen, so a cover that is only moved is the picture that is
// there already, some dots further on: that much is moved, and only the strips that come in are read from the scan. Painted whole
// it takes longer than a refresh, and a pen or a cross that moves it would get a new picture in every second one only.
#include "gameCoverView.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace CoverPaint {
constexpr int W = 256, H = 192;
constexpr uint16_t Beside = 3 | 3 << 5 | 3 << 10 | 0x8000;
struct Place {
    int scale = 0, left = 0, top = 0;                             // left, top: the view's corner in dots of the screen, at this scale
    static Place of(const GameCover::View &v) {                   // never beyond the picture's far edge: rounded down
        return {v.scale, int(int64_t(v.x - v.halfWidth()) * v.scale >> 16), int(int64_t(v.y - v.halfHeight()) * v.scale >> 16)};
    }
};
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2")))
#endif
inline void part(const uint16_t *scan, int width, int height, const Place &p, uint16_t *out, int x0, int x1, int y0, int y1) {
    static int16_t columns[W];                                    // off the main stack; only the main loop paints
    for (int x = x0; x < x1; ++x) { const int s = int(int64_t(p.left + x) * 65536 / p.scale >> 8); columns[x] = s >= 0 && s < width ? s : -1; }
    for (int y = y0; y < y1; ++y) {
        const int s = int(int64_t(p.top + y) * 65536 / p.scale >> 8); uint16_t *const to = out + y * W;
        if (s < 0 || s >= height) { std::fill(to + x0, to + x1, Beside); continue; }
        const uint16_t *const row = scan + s * width;
        for (int x = x0; x < x1; ++x) to[x] = columns[x] >= 0 ? row[columns[x]] : Beside;
    }
}
#if defined(HOME_GUEST) && !defined(COVER_SLIDES)              // Home has this in two loaded pieces: short where the place is full
// The picture that is there, dx and dy dots further on (what stood at x + dx stands at x).
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2")))
#endif
static inline void shift(uint16_t *out, int dx, int dy) {
    const int n = W - std::abs(dx), rows = H - std::abs(dy), to = dx < 0 ? -dx : 0, from = dx > 0 ? dx : 0;
    for (int i = 0; i < rows; ++i) {
        const int y = dy >= 0 ? i : H - 1 - i; uint16_t *a = out + y * W + to; const uint16_t *b = out + (y + dy) * W + from;
        if (dy || dx > 0) { int k = n; for (; k >= 4; k -= 4, a += 4, b += 4) { const uint16_t p = b[0], q = b[1], r = b[2], s = b[3]; a[0] = p; a[1] = q; a[2] = r; a[3] = s; } for (; k; --k) *a++ = *b++; }
        else { a += n; b += n; int k = n; for (; k >= 4; k -= 4) { a -= 4; b -= 4; const uint16_t p = b[3], q = b[2], r = b[1], s = b[0]; a[3] = p; a[2] = q; a[1] = r; a[0] = s; } for (; k; --k) *--a = *--b; }
    }
}
#else
typedef uint32_t __attribute__((may_alias)) Two;
// By words, forwards or backwards as the two lie: half the time of dots, and beside the reading of a scan every bit of it counts. Where the two are not on the same half of a word, a word
// is put together out of two. (static: Home has two loaded pieces with this, never both at once)
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2")))
#endif
static inline void slide(uint16_t *a, const uint16_t *b, int n) {      // n dots to a from b, which may overlap
    if (a < b) {
        if (n && reinterpret_cast<uintptr_t>(a) & 2) *a++ = *b++, --n;
        Two *to = reinterpret_cast<Two *>(a);
        if (!(reinterpret_cast<uintptr_t>(b) & 2)) {
            const Two *from = reinterpret_cast<const Two *>(b);
            for (; n >= 8; n -= 8, to += 4, from += 4) { const uint32_t p = from[0], q = from[1], r = from[2], s = from[3]; to[0] = p; to[1] = q; to[2] = r; to[3] = s; }
            for (; n >= 2; n -= 2) *to++ = *from++;
            b = reinterpret_cast<const uint16_t *>(from);
        } else if (n >= 2) {
            const Two *from = reinterpret_cast<const Two *>(b - 1); uint32_t have = *from++;
            for (; n >= 4; n -= 4, to += 2, from += 2) { const uint32_t p = from[0], q = from[1]; to[0] = have >> 16 | p << 16; to[1] = p >> 16 | q << 16; have = q; b += 4; }
            for (; n >= 2; n -= 2) { const uint32_t p = *from++; *to++ = have >> 16 | p << 16; have = p; b += 2; }
        }
        if (n) *reinterpret_cast<uint16_t *>(to) = *b;
    } else {
        a += n; b += n;
        if (n && reinterpret_cast<uintptr_t>(a) & 2) *--a = *--b, --n;
        Two *to = reinterpret_cast<Two *>(a);
        if (!(reinterpret_cast<uintptr_t>(b) & 2)) {
            const Two *from = reinterpret_cast<const Two *>(b);
            for (; n >= 8; n -= 8) { to -= 4; from -= 4; const uint32_t p = from[3], q = from[2], r = from[1], s = from[0]; to[3] = p; to[2] = q; to[1] = r; to[0] = s; }
            for (; n >= 2; n -= 2) *--to = *--from;
            b = reinterpret_cast<const uint16_t *>(from);
        } else if (n >= 2) {
            const Two *from = reinterpret_cast<const Two *>(b - 1); uint32_t have = *from;      // its lower half is the last dot
            for (; n >= 2; n -= 2) { const uint32_t p = *--from; *--to = p >> 16 | have << 16; have = p; b -= 2; }
        }
        if (n) *(reinterpret_cast<uint16_t *>(to) - 1) = *(b - 1);
    }
}
// The picture that is there, dx and dy dots further on (what stood at x + dx stands at x).
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2")))
#endif
static inline void shift(uint16_t *out, int dx, int dy) {
    const int n = W - std::abs(dx), rows = H - std::abs(dy), to = dx < 0 ? -dx : 0, from = dx > 0 ? dx : 0;
    for (int i = 0; i < rows; ++i) { const int y = dy >= 0 ? i : H - 1 - i; slide(out + y * W + to, out + (y + dy) * W + from, n); }
}
#endif
// `was`: what `out` holds of this same scan (scale 0: something else). It holds `p` afterwards. draw(x0, x1, y0, y1): that part of it anew.
template <class Draw> inline void paint(const Draw &draw, const Place &p, uint16_t *out, Place &was) {
    const int dx = p.left - was.left, dy = p.top - was.top; const bool kept = was.scale == p.scale && std::abs(dx) < W && std::abs(dy) < H; was = p;
    if (!kept) { draw(0, W, 0, H); return; }
    if (!dx && !dy) return;
    shift(out, dx, dy);
    const int y0 = dy < 0 ? -dy : 0, y1 = dy > 0 ? H - dy : H;
    if (dy) draw(0, W, dy > 0 ? y1 : 0, dy > 0 ? H : y0);
    if (dx) draw(dx > 0 ? W - dx : 0, dx > 0 ? W : -dx, y0, y1);
}
inline void paint(const uint16_t *scan, int width, int height, const Place &p, uint16_t *out, Place &was) {
    paint([&](int x0, int x1, int y0, int y1) { part(scan, width, height, p, out, x0, x1, y0, y1); }, p, out, was);
}
}
