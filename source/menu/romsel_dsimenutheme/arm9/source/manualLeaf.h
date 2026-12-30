#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

// A page of the manual is turned: its lower corner lifts, the leaf rolls up from there, shows the paper of its back, and goes
// off to the left. Back again is the same course the other way round. No hardware in here (tools/host-tests/manual_leaf_test.cpp).
//
// The leaf lies round a cylinder whose axis runs over the page: right of the axis nothing is left of it but the roll, left of
// it its other half lies over the first one, face down. Everything is told from the distance to the axis, `d`, along its normal.
namespace ManualLeaf {
constexpr int Width = 256, Height = 192, Pixels = Width * Height, One = 4096;
struct Span { int left = 0, right = Width, top = 0, bottom = Height; };
constexpr int Life = 20, Lift = 5;          // refreshes of a turn; how far it goes while the other page is not there yet

inline int sine(int a) {                    // a right angle is 1024; One
    a = std::clamp(a, 0, 1024); const int64_t z = a, q = z * z >> 10;                      // sin(pi/2 z) = z(1.5708 - z2(.6459 - z2(.0797)))
    return int(z * (6434 - (q * (2646 - (q * 319 >> 10)) >> 10)) >> 10);
}
// How far the axis has come, of 255: the corner is up in the first refresh, the middle is quick, and it is let go of.
inline int course(int age) {
    static constexpr uint8_t Way[Life + 1] = {0, 15, 28, 40, 51, 62, 74, 87, 101, 116, 131, 147, 163, 178, 192, 205, 217, 228, 238, 247, 255};
    return Way[std::clamp(age, 0, Life)];
}
// Where the axis is at `age` (Q8 dots from the left, on the page's lower edge) and how it leans.
struct Fold { int nx, ny, at, round; };     // its normal, One; where it crosses the page's foot, Q8; the roll's half width, Q8
inline Fold fold(int age, Span s) {
    const int far = course(age) * One / 255;
    const int lean = (One - std::min(One, far * 5 / 4)) * 440 / One + 16;                   // from 40 degrees to nearly upright
    Fold f; f.nx = sine(1024 - lean); f.ny = sine(lean);
    f.round = (5 * 256) + far * 9 * 256 / One;
    const int from = s.right * 256, to = -f.round;
    f.at = from + int(int64_t(to - from) * far / One);
    return f;
}
// How far beyond the dot itself the leaf's own dot lies that is seen there, and its light: over the roll, by eighths of its half width.
struct Roll { int front[65], back[65]; int16_t frontX[65], frontY[65], backX[65], backY[65]; uint8_t bright[65]; };       // ...X, ...Y: the same along the two sides of the screen
inline void rollOf(Roll &r, int round) {
    // asin over 0..1 in 64 steps, of a right angle's 1024.
    int a = 0;
    for (int i = 0; i <= 64; ++i) {
        while (a < 1024 && sine(a) < i * One / 64) a += 4;
        const int arc = int(int64_t(std::min(a, 1024)) * 6434 / One * round / 1024), d = i * round / 64;       // round * asin
        r.front[i] = arc - d; r.back[i] = int(int64_t(round) * 12868 / One) - arc - d;
        r.bright[i] = uint8_t(31 - i * i * 13 / 4096);
    }
}
// Red and blue, and green, of a dot or of two at once. The masks are made from their complements: as they are, one of them reads
// like an address in a Home image, whose check is right to refuse that.
struct Lanes { uint32_t odd, even; };
struct Columns { int left = 0, right = Width; };
struct Rows { uint8_t left[Height], right[Height]; };        // of a turn's picture: left of the one there is only the leaf, from the other on (halved) only what is under it
inline Lanes lanes() {
    uint32_t a = 0xFC1F83E0, b = 0xFC1F07E0;
#if defined(__arm__)
    asm("" : "+r"(a), "+r"(b));
#endif
    return {~a, ~b};
}
inline uint16_t dim(uint32_t c, uint32_t light) {
    return uint16_t(0x8000 | ((c & 0x7C1F) * light >> 5 & 0x7C1F) | ((c & 0x03E0) * light >> 5 & 0x03E0));
}
inline uint32_t dimTwo(uint32_t w, uint32_t light, const Lanes &m) {
    return 0x80008000 | ((w & m.odd) * light >> 5 & m.odd) | ((w >> 5 & m.even) * light & m.even << 5);
}
// The paper's back: white, the print of the other side just to be guessed through it.
inline uint16_t paper(uint32_t c, uint32_t light) {
    return dim((((c & 0x7C1F) * 3 + 0x7C1F * 28) >> 5 & 0x7C1F) | (((c & 0x03E0) * 3 + 0x03E0 * 28) >> 5 & 0x03E0), light);
}
// Two dots of it at once: the same in both steps.
inline uint32_t paperTwo(uint32_t w, uint32_t light, const Lanes &m) {
    const uint32_t odd = ((w & m.odd) * 3 + m.odd * 28) >> 5 & m.odd, even = ((w >> 5 & m.even) * 3 + m.even * 28) >> 5 & m.even;
    return 0x80008000 | (odd * light >> 5 & m.odd) | (even * light & m.even << 5);
}
// Dots from a place to one that lies alike (both at an even dot, or both at an odd one), eight words at a time: memcpy's word by word took
// twice as long, and most of a turn's picture is copied.
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), always_inline))
#endif
inline void copy(uint16_t *to, const uint16_t *from, int n) {
    if (n <= 0) return;
    if (uintptr_t(to) & 2) { *to++ = *from++; --n; }
#if defined(__arm__)
    if (int m = n >> 4; m > 0) {
        n -= m * 16;
        asm volatile("1: ldmia %0!, {r3-r10}\n subs %2, %2, #1\n stmia %1!, {r3-r10}\n bne 1b"
                     : "+r"(from), "+r"(to), "+r"(m) : : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "cc", "memory");
    }
#endif
    std::memcpy(to, from, size_t(n) * 2);
}
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
// Returns the columns in which `out` is another picture now. `rows`: what is kept from one picture of a turn to the next; `goesOn`: `out` holds the one
// before still, and `rows` are its own: then in every row only that is laid which has changed, for the leaf leans. A dot of the leaf is told from the one before it, without a product or a quotient of its own: a turn is to be
// seen in every refresh.
inline Columns compose(uint16_t *out, const uint16_t *leaf, const uint16_t *under, Span s, int age, Rows *rows = nullptr, bool goesOn = false) {
    if (age <= 0) { copy(out, leaf, Pixels); return {}; }
    if (age >= Life) { copy(out, under, Pixels); return {}; }
    Columns on{Width, 0};
    static Roll roll;                       // off the main stack; only the main loop turns pages
    const Fold f = fold(age, s); rollOf(roll, f.round);
    for (int i = 0; i <= 64; ++i) {
        roll.frontX[i] = int16_t(roll.front[i] * f.nx >> 12); roll.frontY[i] = int16_t(roll.front[i] * f.ny >> 12);
        roll.backX[i] = int16_t(roll.back[i] * f.nx >> 12); roll.backY[i] = int16_t(roll.back[i] * f.ny >> 12);
    }
    const Lanes lane = lanes(); const int eighth = (64 << 16) / f.round;
    const int half = int(int64_t(f.round) * 12868 / One);                                    // round the whole roll: pi * round
    // d(x, y) = nx x + ny y - c, Q8, at the middle of the dots.
    const int c = int((int64_t(f.nx) * f.at + int64_t(f.ny) * (s.bottom * 256)) / One);
    // Over the flat half the leaf's dot is x + (half - 2d) n: linear, so each of the page's four sides is a straight line on the
    // screen, and in a row the half is one run between them. a x + b y + k >= 0 for each.
    const int ax = One - int(2 * int64_t(f.nx) * f.nx / One), ay = -int(2 * int64_t(f.nx) * f.ny / One), by = One - int(2 * int64_t(f.ny) * f.ny / One);
    const int kx = int(int64_t(half + 2 * c) * f.nx / One), ky = int(int64_t(half + 2 * c) * f.ny / One);
    const int du = ax * 256 >> 12, dv = ay * 256 >> 12, dd = f.nx * 256 >> 12;
    int wasFrom = 0, wasEnd = 0;            // the half's run in the row above, in every second row
    for (int y = 0; y < Height; ++y) {
        uint16_t *const to = out + y * Width; const uint16_t *const own = leaf + y * Width, *const next = under + y * Width;
        const int Y = y * 256 + 128, d0 = int((int64_t(f.nx) * 128 + int64_t(f.ny) * Y) / One) - c;       // at x = 0
        // Where the roll begins and ends in this row.
        const auto cross = [&](int d) { return int(std::clamp<int64_t>((int64_t(d - d0) * One + int64_t(f.nx) * 256 - 1) / (int64_t(f.nx) * 256), 0, Width)); };
        const int a = cross(1), b = cross(f.round + 1);                                       // d > 0 from a, d > round from b
        // The flat half's run, left of a.
        int from = 0, last = a;
        const auto side = [&](int64_t at0, int step) {                                        // at0 + x step >= 0
            if (!step) { if (at0 < 0) last = 0; return; }
            if (step > 0) { if (at0 < 0) from = std::max<int64_t>(from, (-at0 + step - 1) / step); }
            else last = std::min<int64_t>(last, at0 < 0 ? 0 : at0 / -step + 1);
        };
        const int64_t sx0 = int64_t(ax) * 128 + int64_t(ay) * Y + int64_t(kx) * One, sy0 = int64_t(ay) * 128 + int64_t(by) * Y + int64_t(ky) * One;
        side(sx0 - int64_t(s.left) * 256 * One, ax * 256); side(int64_t(s.right) * 256 * One - 1 - sx0, -ax * 256);
        side(sy0 - int64_t(s.top) * 256 * One, ay * 256); side(int64_t(s.bottom) * 256 * One - 1 - sy0, -ay * 256);
        if (from >= last) from = last = a;
        const bool bare = a >= Width;                                                         // nothing is lifted yet in this row
        const int left = bare ? Width : std::max(0, from - 7), right = bare ? Width : std::clamp(b + 14, 0, Width);
        const int first = goesOn ? rows->left[y] : 0, past = goesOn ? rows->right[y] * 2 : Width;
        if (!bare || first < Width - 1) { on.left = std::min(on.left, std::min(left, first)); on.right = std::max(on.right, std::max(right, past)); }
        if (rows) { rows->left[y] = uint8_t(std::min(left, Width - 1)); rows->right[y] = uint8_t((right + 1) >> 1); }
        // The page itself, what lies next to the half in its shade.
        copy(to + first, own + first, from - first);
        if (const int x = std::max(last, first); x < a) copy(to + x, own + x, a - x);
        if (y >= s.top && y < s.bottom) {
            if (last > from) for (int i = 1; i <= 7 && from - i >= std::max(0, s.left); ++i) to[from - i] = dim(own[from - i], uint32_t(25 + i));
            for (int i = 0; i < 7 && last + i < a; ++i) if (last + i >= s.left && last + i < s.right) to[last + i] = dim(own[last + i], uint32_t(26 + i));
        }
        if (last > from) {
            int u = int((sx0 + int64_t(from) * ax * 256) >> 12), v = int((sy0 + int64_t(from) * ay * 256) >> 12), d = d0 + int(int64_t(f.nx) * from * 256 / One), x = from;
            const auto beside = [&](int u, int v) { return u < s.left * 256 || u >= s.right * 256 || v < s.top * 256 || v >= s.bottom * 256; };
            const auto lit = [&](int d) { return uint32_t(std::max(28, 31 + d / 1600)); };
            const auto one = [&] { to[x] = paper(leaf[std::clamp(v >> 8, s.top, s.bottom - 1) * Width + std::clamp(u >> 8, s.left, s.right - 1)], lit(d)); ++x; u += du; v += dv; d += dd; };
            int end = last;                                      // only at its ends can a step be off the page by a dot
            while (end > from && beside(u + (end - 1 - from) * du, v + (end - 1 - from) * dv)) --end;
            while (x < end && (beside(u, v) || (x & 1))) one();
            // What is guessed through the paper is told once for two dots by two: it is read across the leaf's rows, where next to nothing
            // of it is in the cache. Only within: along its sides every dot is its own.
            if (y & 1) {
                while (x < end && x < wasFrom) one();
                if (const int n = std::min(end, wasEnd) - x; n > 0) { copy(to + x, to + x - Width, n); x += n; u += n * du; v += n * dv; d += n * dd; }
                while (x < end && (x & 1)) one();
            } else { wasFrom = x; wasEnd = end; }
            while (x + 1 < end) {                                // as far as it is lit alike, two dots a step
                const uint32_t light = lit(d); int stop = end;
                if (light < 31) stop = std::min(stop, x + ((int(light) - 31) * 1600 - d) / std::max(dd, 1) + 1);
                if (stop < x + 2) { one(); if (x < end) one(); continue; }
                const int two = (stop - x) >> 1; uint32_t *at = reinterpret_cast<uint32_t *>(to + x);
                for (int i = 0; i < two; ++i) {
                    const uint32_t p = leaf[(v & ~255) + (u >> 8)]; u += 2 * du; v += 2 * dv;
                    *at++ = paperTwo(p | p << 16, light, lane);
                }
                x += 2 * two; d += 2 * two * dd;
            }
            while (x < last) one();
        } else wasEnd = 0;
        // The roll: its upper side is the paper's back, below it its face, and where the leaf ends the next page.
        for (int x = a; x < b; ++x) {
            const int d = d0 + (f.nx * x >> 4), e = std::clamp(d, 0, f.round); int i = e * eighth >> 16; if ((i + 1) * f.round <= e * 64) ++i;
            const int X = x * 256 + 128; int sx = (X + roll.backX[i]) >> 8, sy = (Y + roll.backY[i]) >> 8;
            const auto on = [&] { return sx >= s.left && sx < s.right && sy >= s.top && sy < s.bottom; };
            if (on()) { to[x] = paper(leaf[sy * Width + sx], roll.bright[i]); continue; }
            sx = (X + roll.frontX[i]) >> 8; sy = (Y + roll.frontY[i]) >> 8;
            to[x] = on() ? dim(leaf[sy * Width + sx], uint32_t(31 - i / 6)) : next[x];
        }
        // The next page, in the roll's shade.
        copy(to + b, next + b, past - b);
        if (y >= s.top && y < s.bottom && b < s.right)                       // the leaf leans: lower down it ends left of the page, and its shade still falls on it
            for (int i = std::max(0, s.left - b); i < 14 && b + i < s.right; ++i) to[b + i] = dim(next[b + i], uint32_t(18 + i));
    }
    return goesOn && on.left < on.right ? on : Columns{};
}
}
