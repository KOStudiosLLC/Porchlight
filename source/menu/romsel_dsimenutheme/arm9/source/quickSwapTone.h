// QUICK SWAP: a picture asleep, awake or on its way between the two (lanes/SWAP/choice: tools/lower.py asleep). One look at the picture says how
// light it is; then every dot is its own colour times one number, plus what its lightness has in a table. Waking only changes that number.
// A picture with little contrast stays as light or as dark as it is.
#pragma once
#include <stdint.h>
#include <string.h>
#include <memory>
#include <new>

namespace QuickSwap {

#ifndef QS_STAYS_AS
#define QS_STAYS_AS(name)          // Home: part of the program that stays (quickSwapPage.cpp)
#endif
#ifndef QS_ARM
#define QS_ARM
#endif

struct ClipTable { uint8_t t[96]; constexpr ClipTable() : t() { for (int i = 0; i < 96; ++i) t[i] = i < 32 ? 0 : i > 63 ? 31 : i - 32; } };
inline constexpr ClipTable Clip;

class Tone {
    static constexpr int Steps = 32;                       // of waking
    int lo = 0, range = 255; bool dark = false;            // of 255
    int made = -1, own = 32 * 32;                          // the table's waking; a dot's own part, of 1024
    int16_t add[64][3];                                    // for a lightness of 63: red, green, blue, of 31 * 1024
    static int light(unsigned c) { return ((c & 31) * 77 + (c >> 5 & 31) * 151 + (c >> 10 & 31) * 28) * 255 / (31 * 256); }
public:
    bool known = false;
    QS_STAYS_AS("look") void look(const uint16_t *p, int n, bool darkTheme) {
        int a = 255, b = 0; for (int i = 0; i < n; i += 3) { const int l = light(p[i]); if (l < a) a = l; if (l > b) b = l; }
        dark = darkTheme; range = b - a; lo = a; made = -1; known = true;
        constexpr int Least = 89;                          // .35 of 255
        if (range < Least) lo -= (Least - range) * lo / (255 - range);
        if (range < Least) range = Least;
    }
    // Is it a picture at all? In 64 x 48 squares: the most common colour, and how many are more than 4 steps from it in any part (choice/flat.py).
    QS_STAYS_AS("tells") static bool tells(const uint16_t *p, int w, int h) {
        const std::unique_ptr<uint8_t[]> held(new (std::nothrow) uint8_t[4096]()); uint8_t *const many = held.get(); if (!many) return true; unsigned best = 0; int most = 0;
        const int dx = w / 64, dy = h / 48;
        for (int y = 0; y < h; y += dy) for (int x = 0; x < w; x += dx) {      // (the colours in steps of two: a smooth picture has no two alike)
            const unsigned c = p[y * w + x] & 0x7FFF, k = (c >> 1 & 15) | (c >> 6 & 15) << 4 | (c >> 11 & 15) << 8;
            if (many[k] < 255 && ++many[k] > most) { most = many[k]; best = c; }
        }
        int off = 0;
        auto far = [](int a, int b) { return (a > b ? a - b : b - a) > 4; };
        for (int y = 0; y < h; y += dy) for (int x = 0; x < w; x += dx) { const unsigned c = p[y * w + x]; off += far(c & 31, best & 31) || far(c >> 5 & 31, best >> 5 & 31) || far(c >> 10 & 31, best >> 10 & 31); }
        return off * 100 >= 4 * 64 * 48;
    }
    void table(int awake) {                                // 0 .. 32
        if (made == awake) return;
        made = awake;
        static constexpr int Tint[2][2][3] = {{{74, 104, 150}, {240, 249, 253}}, {{20, 22, 30}, {188, 196, 208}}};
        constexpr int K = 348;                             // .34 of 1024
        const int s = Steps - awake, k = K * 1178 / 1024;  // its own colour a little stronger: 1.15
        own = (1024 * awake + k * s) / Steps;
        for (int i = 0; i < 64; ++i) {
            const int l = i * 255 / 63; int v = (l - lo) * 1024 / range; v = v < 0 ? 0 : v > 1024 ? 1024 : v;
            int q[3], ql = 0; static constexpr int W[3] = {77, 151, 28};
            for (int c = 0; c < 3; ++c) { q[c] = Tint[dark][0][c] * 1024 + (Tint[dark][1][c] - Tint[dark][0][c]) * v; ql += (q[c] >> 8) * W[c]; }      // of 255 * 1024
            for (int c = 0; c < 3; ++c) { const int t = (q[c] / 1024 * (1024 - K) + ql / 1024 * K - l * k) * s / Steps; add[i][c] = int16_t(t * 31 / 255 + 512); }
        }
    }
    QS_ARM void run(const uint16_t *from, uint16_t *to, int n) const {
        const uint8_t *const clip = Clip.t + 32;
        const int k = own; unsigned last = 0x10000; uint16_t out = 0;
        for (int i = 0; i < n; ++i) {
            const unsigned c = from[i];
            if (c != last) {
                last = c; const int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31; const int16_t *const a = add[(r * 77 + g * 151 + b * 28) * 131 >> 14];
                out = 0x8000 | clip[(r * k + a[0]) >> 10] | clip[(g * k + a[1]) >> 10] << 5 | clip[(b * k + a[2]) >> 10] << 10;
            }
            to[i] = out;
        }
    }
};

}
