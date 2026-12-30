#pragma once
// The game case drawn as stiff convex bodies, straight onto the stage over what is behind it: every pixel written about once, no
// depth plane, no coverage plane, edges by area. Rounded shell, satin plastic, white paper under a clear film that answers
// the one light (stageLight.h). Set-up in float for now; every loop that runs per pixel is integer.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include "caseSine.h"
#ifdef __arm__
#define CASE_BODY_HOT __attribute__((target("arm"), noinline))   // not in the ITCM: it has 1.7 KB left, Home has none, and it is worth 1 to 2 % (24 Dec 2026)
#else
#define CASE_BODY_HOT
#endif
#ifdef __arm__
#define CASE_BODY_ARM __attribute__((target("arm")))
#else
#define CASE_BODY_ARM
#endif
namespace CaseBody {
constexpr int SW = 256, SH = 192; inline int top = 0, bottom = SH;   // the rows that may be drawn on
 constexpr uint32_t Lanes = 0x03E07C1F;
struct V3 { float x, y, z; };
struct P2 { float x, y; };
struct I2 { int x, y; };   // on the screen, 1/256 dots
inline I2 q8(P2 p) { return {int(p.x * 256), int(p.y * 256)}; }
// Not inlined, here and below: these run a few hundred times a picture, and every float step is a call of its own anyway.
__attribute__((noinline)) inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
__attribute__((noinline)) inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
__attribute__((noinline)) inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 unit(V3 a) { return a * (1.f / sqrtf(dot(a, a))); }
constexpr V3 ToLight{.688f, -.229f, -.688f};   // against stageLight.h's travel
struct Pose { float yaw = 0, tilt = 0, roll = 0, scale = 1, x = 0, y = -8, z = 0, presence = 1; };   // radians; x, y in dots on the screen
struct Rot { V3 r[3]; __attribute__((noinline)) V3 operator()(V3 v) const { return {dot(r[0], v), dot(r[1], v), dot(r[2], v)}; } };
inline Rot rotation(const Pose &p) {
    const float cy = cosine(p.yaw), sy = sine(p.yaw), ct = cosine(p.tilt), st = sine(p.tilt), cr = cosine(p.roll), sr = sine(p.roll);
    const V3 a{cy, 0, sy}, z{-sy, 0, cy}, b = V3{0, ct, 0} + z * -st, c = V3{0, st, 0} + z * ct;
    return {{a * cr + b * -sr, a * sr + b * cr, c}};
}
constexpr float Eye = 1536;
struct View { Rot r; Pose p; float X0 = 128, Y0 = 100;
    P2 at(V3 v) const { const V3 c = r(v); const float k = p.scale * Eye / (Eye + c.z + p.z); return {X0 + p.x + c.x * k, Y0 + p.y + c.y * k}; }
    float q(V3 v) const { return 1.f / (Eye + r(v).z + p.z); } };
inline uint16_t rgb(int r, int g, int b) { return uint16_t(0x8000 | r | g << 5 | b << 10); }
inline uint16_t mix(uint16_t back, uint16_t c, int a) {   // a of 32
    const uint32_t f = (c | uint32_t(c) << 16) & Lanes, b = (back | uint32_t(back) << 16) & Lanes, m = ((f * uint32_t(a) + b * uint32_t(32 - a)) >> 5) & Lanes; return uint16_t(0x8000 | m | m >> 16); }
__attribute__((noinline)) inline uint16_t lit(V3 base, float k) { auto f = [&](float c) { return std::clamp(int(c * k + .5f), 0, 31); }; return rgb(f(base.x), f(base.y), f(base.z)); }
// ------------------------------------------------------------ a convex shape's rows, four lines a dot, in 1/64 dots
struct Rows { int y0 = 0, y1 = 0; int16_t l[SH * 4], r[SH * 4]; };
inline Rows ownRows, *rows = &ownRows;   // one at a time
#ifndef CASE_BODY_PHASE
#define CASE_BODY_PHASE(n) ((void)0)
#endif
// Reads the line of the cache that is about to be written: else it goes out in single words and halves.
inline __attribute__((always_inline)) void ahead(const void *p) {
#ifdef __arm__
    asm volatile("" : : "r"(*static_cast<const volatile uint32_t *>(p)));
#endif
}
inline const volatile bool *given = nullptr;   // when it turns true the picture under way is given up: from then on nothing has a shape (caseAhead.h)
CASE_BODY_HOT inline bool shape(const I2 *p, int n) {
    if (given && *given) return false;
    int X[64], Y[64], lo = 1 << 30, hi = -(1 << 30); int64_t area = 0;
    for (int i = 0; i < n; ++i) { X[i] = p[i].x; Y[i] = p[i].y; lo = std::min(lo, Y[i]); hi = std::max(hi, Y[i]); }
    for (int i = 0; i < n; ++i) { const int j = i + 1 == n ? 0 : i + 1; area += int64_t(X[i]) * Y[j] - int64_t(Y[i]) * X[j]; }
    if (area <= 0) return false;
    // lines at 1/8, 3/8, 5/8, 7/8 of every dot: line k at k*64+32
    const int s0 = std::max(top * 4, (lo - 32 + 63) >> 6), s1 = std::min(bottom * 4, (hi - 32 + 63) >> 6); if (s0 >= s1) return false;
    rows->y0 = s0 >> 2; rows->y1 = (s1 + 3) >> 2;
    for (int k = rows->y0 * 4, e = rows->y1 * 4;; k += 16) { const int at = std::min(k, e - 2); ahead(rows->l + at); ahead(rows->r + at); if (k >= e) break; }
    for (int k = rows->y0 * 4; k < s0; ++k) { rows->l[k] = 32000; rows->r[k] = -32000; } for (int k = s1; k < rows->y1 * 4; ++k) { rows->l[k] = 32000; rows->r[k] = -32000; }
    for (int i = 0; i < n; ++i) {
        int a = i, b = i + 1 == n ? 0 : i + 1; const bool right = Y[b] > Y[a]; if (!right) std::swap(a, b);
        const int e0 = std::max(s0, (Y[a] - 32 + 63) >> 6), e1 = std::min(s1, (Y[b] - 32 + 63) >> 6); if (e0 >= e1) continue;
        const int dy = Y[b] - Y[a], slope = (std::clamp(X[b] - X[a], -(1 << 17) + 1, (1 << 17) - 1) << 13) / dy >> 1;   // 1/4096 dots across for a dot down: one division
        int32_t x = X[a] * 16 + int((int64_t(slope) * (e0 * 64 + 32 - Y[a])) >> 8); const int32_t d = slope >> 2; int16_t *t = right ? rows->r : rows->l;
        const int32_t z = x + d * (e1 - e0 - 1); if ((x | z) >= 0 && x < SW * 4096 && z < SW * 4096) { int16_t *p = t + e0, *const q = t + e1; for (; p < q; x += d) *p++ = int16_t(x >> 6); continue; }   // wholly on the screen
        for (int k = e0; k < e1; ++k, x += d) { int v = x >> 6; if (unsigned(v) > unsigned(SW * 64)) v = v < 0 ? 0 : SW * 64; t[k] = int16_t(v); }
    }
    return true;
}
inline bool shape(const P2 *p, int n) { I2 q[64]; for (int i = 0; i < n; ++i) q[i] = q8(p[i]); return shape(q, n); }
// Where the paper will cover everything: nothing is painted there twice.
struct Hole { int y0 = 0, y1 = 0; int16_t a[SH], b[SH]; };
inline Hole ownHole, *hole = &ownHole; inline const Hole *veil = nullptr; inline bool veiled = false;   // veil: what a later piece (the lid) will cover for certain: a texture painted before it leaves those dots out
// One row: solid from `in` to `out`, part dots either side through edge(x, coverage of 32).
template <class Edge, class Run> inline void row(int y, Edge edge, Run run) {
    const int16_t *l = rows->l + y * 4, *r = rows->r + y * 4;
    int lo = std::min({l[0], l[1], l[2], l[3]}), hi = std::max({r[0], r[1], r[2], r[3]}); if (lo >= hi) return;
    const int in = (std::max({l[0], l[1], l[2], l[3]}) + 63) >> 6, out = std::min({r[0], r[1], r[2], r[3]}) >> 6;
    auto part = [&](int a, int b) { for (int x = a; x < b; ++x) { int c = 0; for (int s = 0; s < 4; ++s) { const int w = std::min<int>(r[s], x * 64 + 64) - std::max<int>(l[s], x * 64); if (w > 0) c += w; } c = (c + 4) >> 3; if (c) edge(x, c); } };
    const int first = lo >> 6, last = std::min(SW, (hi + 63) >> 6);
    if (in < out) {
        if (first + 1 == in) { const int c = (in * 256 - (l[0] + l[1] + l[2] + l[3]) + 4) >> 3; if (c) edge(first, c); } else part(first, in);
        run(in, out);
        if (out + 1 == last) { const int c = (r[0] + r[1] + r[2] + r[3] - out * 256 + 4) >> 3; if (c) edge(out, c); } else part(out, last);
    } else part(first, last);
}
CASE_BODY_ARM inline void run(uint16_t *d, int a, int b, uint16_t c) {
    if (a < b && (a & 1)) d[a++] = c; uint32_t *w = (uint32_t *)(d + a); const uint32_t cc = c | uint32_t(c) << 16; for (int n = (b - a) >> 1; n > 0; --n) *w++ = cc; if (a < b && ((b - a) & 1)) d[b - 1] = c; }
CASE_BODY_ARM inline void runAround(uint16_t *d, int y, int a, int b, uint16_t c) {
    if (y >= hole->y0 && y < hole->y1 && hole->a[y] < b && hole->b[y] > a && hole->a[y] < hole->b[y]) { run(d, a, hole->a[y], c); run(d, hole->b[y], b, c); } else run(d, a, b, c); }
template <class P> CASE_BODY_ARM __attribute__((noinline)) inline void fill(uint16_t *s, const P *p, int n, uint16_t c) {
    if (!shape(p, n)) return;
    for (int y = rows->y0; y < rows->y1; ++y) { uint16_t *d = s + y * SW; row(y, [&](int x, int a) { d[x] = mix(d[x], c, a); }, [&](int a, int b) { runAround(d, y, a, b, c); }); }
}
// A finished row goes out in whole lines of the cache: read first, so that sixteen dots leave as one burst.
CASE_BODY_ARM inline void flush(uint16_t *d, const uint16_t *line, int a, int b) {
    if (a < b && (a & 1)) { d[a] = line[a]; ++a; } uint32_t *w = (uint32_t *)(d + a); const uint32_t *f = (const uint32_t *)(line + a); int n = (b - a) >> 1;
#ifdef __arm__
    while (n > 0 && (uintptr_t(w) & 31)) { *w++ = *f++; --n; }
    for (; n >= 8; n -= 8) { asm volatile("ldr r3, [%0]\n ldmia %1!, {r3-r6}\n stmia %0!, {r3-r6}\n ldmia %1!, {r3-r6}\n stmia %0!, {r3-r6}" : "+r"(w), "+r"(f) : : "r3", "r4", "r5", "r6", "memory"); }
#endif
    while (n-- > 0) *w++ = *f++; if (a < b && ((b - a) & 1)) d[b - 1] = line[b - 1];
}
// ------------------------------------------------------------ the film's answer to the light
// s runs along what the film mirrors; the table is the room: a broad soft window, a thin second one.
struct Film { uint8_t t[256]; Film() {
    auto step = [](float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); };
    for (int i = 0; i < 256; ++i) { const float s = (i - 64) / 128.f;
        float g = .24f * step(.58f, .605f, s) * (1 - step(.66f, .92f, s)) + .13f * step(.49f, .505f, s) * (1 - step(.53f, .545f, s));
        t[i] = uint8_t(std::min(255.f, g * 31 * 8)); } } };
inline const Film film;
struct Look { float bulge = .13f, wave = .022f, gloss = 1; };
inline Look look; inline float dim = 1; inline bool quick = false;   // quick: the case is moving fast, its paper is read a dot at a time
inline const uint8_t Bayer[4][4] = {{0, 4, 1, 5}, {6, 2, 7, 3}, {1, 5, 0, 4}, {7, 3, 6, 2}};
struct Art { const uint16_t *front, *back, *spine; const uint32_t *lanes; unsigned made = 0; const uint16_t *flat = nullptr; };   // made: another number when the dots at the same place are others. flat: the front is plain paper, a tint a row round the icon's place
struct Planes { int z, zX, zY, u, uX, uY, v, vX, vY, uMax, vMax, tw, shade, g, gX, gY, wave, g0, g1; const uint16_t *tex; const uint32_t *rec; const uint8_t *film; const uint32_t *share, *lanes; int flip, swap; const uint32_t *shares; int frac, knot; bool quick; int k0, k1; const uint16_t *flat; bool uRuns, vRuns; };   // uRuns, vRuns: a row of the screen goes along it (both, where the piece lies aslant)
// how the film lies: a slow wave down the sleeve, 64 steps, -128..128
inline constexpr int8_t Wave[64] = {85, 92, 98, 102, 104, 104, 102, 98, 92, 85, 76, 66, 56, 46, 36, 27, 19, 12, 7, 3, 1, -1, -2, -3, -5, -8, -12, -18, -25, -34, -43, -53, -63, -72, -80, -87, -92, -95, -96, -95, -92, -87, -81, -74, -66, -58, -50, -43, -36, -30, -24, -19, -13, -7, 0, 8, 17, 27, 38, 49, 60, 70, 78, 82};
// The four texels' shares, ready for the face: 16 places across, 8 down, four bytes each, together `shade` of 32 - so the
// light on the paper costs nothing a dot. The film's reflection is added on top, as a reflection is, and stops at white.
CASE_BODY_ARM inline uint32_t spread(uint16_t c) { return (c | uint32_t(c) << 16) & Lanes; }
// uv: v in the upper half, u in the lower, 1/512 texel each, stepped by one addition.
template <int Log> CASE_BODY_ARM __attribute__((always_inline)) inline uint32_t sample(const uint32_t *lanes, const uint16_t *tex, uint32_t uv, uint32_t k, uint32_t M) {
    const uint32_t at = ((uv >> 25) << Log) + ((uv >> 9) & 127); uint32_t m;
    if (lanes) { const uint32_t *t = lanes + at; m = t[0] * (k & 255); m += t[1] * ((k >> 8) & 255); m += t[1 << Log] * ((k >> 16) & 255); m += t[(1 << Log) + 1] * (k >> 24); }
    else { const uint16_t *t = tex + at; const auto w = [&](uint32_t c) __attribute__((always_inline)) { return (c | c << 16) & M; }; m = w(t[0]) * (k & 255); m += w(t[1]) * ((k >> 8) & 255); m += w(t[1 << Log]) * ((k >> 16) & 255); m += w(t[(1 << Log) + 1]) * (k >> 24); }
    return M & (m >> 5);
}
template <int Log, bool Wide> CASE_BODY_ARM inline uint16_t *plain(uint16_t *out, int n, uint32_t uv, uint32_t duv, const uint32_t *share, uintptr_t swap, const Planes &p) {
    const uint32_t *const lanes = Wide ? p.lanes : nullptr; const uint16_t *const tex = Wide ? nullptr : p.tex; const uint32_t M = Lanes; if (Wide && !lanes) __builtin_unreachable(); if (!Wide && !tex) __builtin_unreachable();
    const auto one = [&]() __attribute__((always_inline)) { const uint32_t k = share[((uv >> 18) & 0x70) | ((uv >> 5) & 15)], m = sample<Log>(lanes, tex, uv, k, M); *out++ = uint16_t(0x8000u | m | m >> 16); uv += duv; share = (const uint32_t *)(uintptr_t(share) ^ swap); };
    while (n-- > 0) one(); return out;
}
#ifdef __arm__
// The same loop for the cover, by hand: two dots a turn, every value in a register. n is even and not 0.
CASE_BODY_ARM __attribute__((always_inline)) inline uint16_t *plainArm(uint16_t *out, int n, uint32_t uv, uint32_t duv, const uint32_t *shareA, const uint32_t *shareB, const uint32_t *lanes) {
    uint32_t k, a, t, m, w; const uint32_t M = Lanes, MV = 0xFE00;
#define OC_DOT(SHARE) \
        "and %[a], %[MV], %[uv], lsr #16\n mov %[w], %[uv], lsl #16\n mov %[k], %[uv], lsr #18\n mov %[w], %[w], lsr #25\n and %[k], %[k], #0x70\n add %[a], %[a], %[w], lsl #2\n mov %[w], %[uv], lsl #23\n orr %[k], %[k], %[w], lsr #28\n" \
        "ldr %[t], [%[a], %[lanes]]!\n ldr %[k], [" SHARE ", %[k], lsl #2]\n add %[uv], %[uv], %[duv]\n and %[w], %[k], #255\n mul %[m], %[t], %[w]\n ldr %[t], [%[a], #4]\n mov %[w], %[k], lsr #8\n and %[w], %[w], #255\n mla %[m], %[t], %[w], %[m]\n" \
        "ldr %[t], [%[a], #512]\n mov %[w], %[k], lsr #16\n and %[w], %[w], #255\n mla %[m], %[t], %[w], %[m]\n ldr %[t], [%[a], #516]\n mov %[w], %[k], lsr #24\n mla %[m], %[t], %[w], %[m]\n" \
        "and %[m], %[M], %[m], lsr #5\n orr %[m], %[m], %[m], lsr #16\n orr %[m], %[m], #0x8000\n strh %[m], [%[out]], #2\n"
    asm volatile("1:\n" OC_DOT("%[sa]") OC_DOT("%[sb]") "subs %[n], %[n], #2\n bne 1b\n"
        : [out] "+r"(out), [n] "+r"(n), [uv] "+r"(uv), [k] "=&r"(k), [a] "=&r"(a), [t] "=&r"(t), [m] "=&r"(m), [w] "=&r"(w)
        : [duv] "r"(duv), [sa] "r"(shareA), [sb] "r"(shareB), [lanes] "r"(lanes), [M] "r"(M), [MV] "r"(MV) : "cc", "memory");
#undef OC_DOT
    return out;
}
CASE_BODY_HOT __attribute__((optimize("omit-frame-pointer"))) inline uint16_t *plainWide(uint16_t *out, int n, uint32_t uv, uint32_t duv, const uint32_t *shareA, const uint32_t *shareB, const uint32_t *lanes) { return plainArm(out, n, uv, duv, shareA, shareB, lanes); }
#endif
#ifdef __arm__
// And for a picture that has no such lanes (all but the cover in the menu): the 16-bit texels taken apart as they come.
CASE_BODY_HOT __attribute__((optimize("omit-frame-pointer"))) inline uint16_t *plainNarrow(uint16_t *out, int n, uint32_t uv, uint32_t duv, const uint32_t *shareA, const uint32_t *shareB, const uint16_t *tex) {
    uint32_t k, a, t, m, w; const uint32_t M = Lanes, MV = 0x7F00;
#define OC_TWO "orr %[t], %[t], %[t], lsl #16\n and %[t], %[t], %[M]\n"
#define OC_DOT(SHARE) \
        "and %[a], %[MV], %[uv], lsr #17\n mov %[w], %[uv], lsr #8\n and %[w], %[w], #0xFE\n add %[a], %[a], %[w]\n mov %[k], %[uv], lsr #18\n mov %[w], %[uv], lsl #23\n and %[k], %[k], #0x70\n ldrh %[t], [%[a], %[tex]]!\n orr %[k], %[k], %[w], lsr #28\n" \
        "ldr %[k], [" SHARE ", %[k], lsl #2]\n add %[uv], %[uv], %[duv]\n " OC_TWO "and %[w], %[k], #255\n mul %[m], %[t], %[w]\n ldrh %[t], [%[a], #2]\n mov %[w], %[k], lsr #8\n and %[w], %[w], #255\n " OC_TWO "mla %[m], %[t], %[w], %[m]\n" \
        "add %[a], %[a], #256\n ldrh %[t], [%[a]]\n mov %[w], %[k], lsr #16\n and %[w], %[w], #255\n " OC_TWO "mla %[m], %[t], %[w], %[m]\n ldrh %[t], [%[a], #2]\n mov %[w], %[k], lsr #24\n " OC_TWO "mla %[m], %[t], %[w], %[m]\n" \
        "and %[m], %[M], %[m], lsr #5\n orr %[m], %[m], %[m], lsr #16\n orr %[m], %[m], #0x8000\n strh %[m], [%[out]], #2\n"
    asm volatile("1:\n" OC_DOT("%[sa]") OC_DOT("%[sb]") "subs %[n], %[n], #2\n bne 1b\n"
        : [out] "+r"(out), [n] "+r"(n), [uv] "+r"(uv), [k] "=&r"(k), [a] "=&r"(a), [t] "=&r"(t), [m] "=&r"(m), [w] "=&r"(w)
        : [duv] "r"(duv), [sa] "r"(shareA), [sb] "r"(shareB), [tex] "r"(tex), [M] "r"(M), [MV] "r"(MV) : "cc", "memory");
#undef OC_DOT
#undef OC_TWO
    return out;
}
#endif
// The cover while the case is on its way: the nearest texel with the light on it. Needs the 16-bit cover only.
CASE_BODY_HOT __attribute__((optimize("omit-frame-pointer"))) inline uint16_t *nearest(uint16_t *out, int n, uint32_t uv, uint32_t duv, const uint16_t *tex, uint32_t kA, uint32_t kB) {
    uv += 256u << 16 | 256u;
#ifdef __arm__
    if (n & 1) { uint32_t m = spread(tex[(uv >> 25) << 7 | ((uv >> 9) & 127)]) * kA >> 5 & Lanes; *out++ = uint16_t(0x8000u | m | m >> 16); uv += duv; std::swap(kA, kB); --n; } if (!n) return out;
    uint32_t a, t, m; const uint32_t M = Lanes, MV = 0x7F00;
#define OC_DOT(K) "and %[a], %[MV], %[uv], lsr #17\n add %[a], %[a], %[tex]\n mov %[t], %[uv], lsr #8\n and %[t], %[t], #0xFE\n ldrh %[t], [%[a], %[t]]\n add %[uv], %[uv], %[duv]\n orr %[t], %[t], %[t], lsl #16\n and %[t], %[t], %[M]\n mul %[m], %[t], " K "\n and %[m], %[M], %[m], lsr #5\n orr %[m], %[m], %[m], lsr #16\n orr %[m], %[m], #0x8000\n strh %[m], [%[out]], #2\n"
    asm volatile("1:\n" OC_DOT("%[ka]") OC_DOT("%[kb]") "subs %[n], %[n], #2\n bne 1b\n"
        : [out] "+r"(out), [n] "+r"(n), [uv] "+r"(uv), [a] "=&r"(a), [t] "=&r"(t), [m] "=&r"(m) : [duv] "r"(duv), [tex] "r"(tex), [ka] "r"(kA), [kb] "r"(kB), [M] "r"(M), [MV] "r"(MV) : "cc", "memory");
#undef OC_DOT
#else
    while (n-- > 0) { uint32_t m = spread(tex[(uv >> 25) << 7 | ((uv >> 9) & 127)]) * kA >> 5 & Lanes; *out++ = uint16_t(0x8000u | m | m >> 16); uv += duv; std::swap(kA, kB); }
#endif
    return out;
}
// The film over what is painted: added, as a reflection is, and it stops at white. Two dots share a step of the light.
CASE_BODY_ARM inline void shine(uint16_t *out, int x, int n, const uint8_t *fl, int g, int gX, const uint8_t *bay) {
    const uint32_t M = Lanes, H = 0x04008020u; do { const uint32_t q = uint32_t(fl[unsigned(g) >> 16] + bay[x & 3]) >> 3; if (q) { uint32_t m = *out; m = ((m | m << 16) & M) + (q | q << 10 | q << 21); const uint32_t over = m & H; m = (m | (over - (over >> 5))) & M; *out = uint16_t(0x8000u | m | m >> 16); } ++out; ++x; g += gX; } while (--n > 0);
}
struct Texel { int u, v; };
constexpr int Rim = 8192;   // an eighth of a texel: between two exact points up to 64 steps each round down by less than 1/512, and one below 0 would read the far corner
inline constexpr struct InverseTable { uint32_t t[65]; constexpr InverseTable() : t() { for (int i = 1; i < 65; ++i) t[i] = uint32_t((65536 + i - 1) / i); } constexpr uint32_t operator[](int i) const { return t[i]; } } Inverse{};
// Free: the place as it is, though it lies beside the face, in what the row goes along. What a stretch is stepped by must be the true way: held to the face, an end one dot past the edge
// pressed the whole stretch together, by up to a texel, in just those rows whose edge had reached another dot: a sway sent that down the right side.
template <bool Free = false> CASE_BODY_ARM inline Texel texel(const Planes &p, uint32_t z, int U, int V) {
    z = z < (1u << 21) ? (1u << 21) : z >= (1u << 23) ? (1u << 23) - 1 : z; const uint32_t *t = p.rec + ((z >> 14) - 128); const int32_t m = int32_t(t[0] - (((t[0] - t[1]) * (z & 0x3FFF)) >> 14)); int u = int((int64_t(U) * m) >> 29), v = int((int64_t(V) * m) >> 29);
    if (!(Free && p.uRuns) && unsigned(u - Rim) > unsigned(p.uMax - Rim)) u = u < Rim ? Rim : p.uMax; if (!(Free && p.vRuns) && unsigned(v - Rim) > unsigned(p.vMax - Rim)) v = v < Rim ? Rim : p.vMax; return {u, v}; }
// PLAIN PAPER is one tint a row but for the icon in its middle, and four equal texels blended are that one again: such a stretch is
// laid down without looking anything up, dot for dot the same. (A row that runs has a new cover to draw at every step.)
constexpr int IconFrom = 32, IconTo = 96;   // casePlain.h
CASE_BODY_ARM inline int oneTint(const Planes &p, Texel a, Texel b) {   // all texels read between the two: their colour, or -1
    const int v0 = (std::min(a.v, b.v) - Rim) >> 16, v1 = std::min(127, ((std::max(a.v, b.v) + Rim) >> 16) + 1); if (p.flat[v0] != p.flat[v1]) return -1;
    return v1 < IconFrom || v0 >= IconTo || ((std::max(a.u, b.u) + Rim) >> 16) + 1 < IconFrom || (std::min(a.u, b.u) - Rim) >> 16 >= IconTo ? p.flat[v0] : -1; }
CASE_BODY_ARM __attribute__((noinline)) inline uint16_t *tinted(uint16_t *out, int n, const Planes &p, int x, int c) {
    const uint32_t w = spread(uint16_t(c)), A = w * uint32_t(p.k0) >> 5 & Lanes, B = w * uint32_t(p.k1) >> 5 & Lanes; uint32_t a = 0x8000u | uint16_t(A | A >> 16), b = 0x8000u | uint16_t(B | B >> 16); if ((x + p.flip) & 1) std::swap(a, b);
    if (n > 0 && uintptr_t(out) & 2) { *out++ = uint16_t(a); std::swap(a, b); --n; } const uint32_t two = a | b << 16;
    for (; n >= 2; n -= 2, out += 2) memcpy(__builtin_assume_aligned(out, 4), &two, 4); if (n > 0) *out++ = uint16_t(a); return out; }
template <int Log, bool Wide> CASE_BODY_ARM __attribute__((always_inline)) inline void walk(uint16_t *out, const Planes &p, int y, int x0, int x1, int z, int U, int V, int g) {
    const uint8_t *bay = Bayer[y & 3]; int k = x0, zz = z + p.zX * x0, uu = U + p.uX * x0, vv = V + p.vX * x0; Texel a = texel(p, uint32_t(zz), uu, vv); const uintptr_t swap = uintptr_t(p.swap); const int zX = p.zX, uX = p.uX, vX = p.vX;
    const int N = 1 << p.knot; constexpr bool Paper = Log == 7 && !Wide;
    // The film's light over the row, once it is laid: cut where it always is, however the paper under it was cut (at an edge, a dot at a time). A piece with an end off the light's table gets none.
    uint16_t *const row = out; const auto lights = [&] { if (!p.film) return; uint16_t *o = row; for (int k = x0; k < x1;) { const int n = std::min(x1, (k & -N) + N) - k, ga = g + p.gX * k, gb = ga + p.gX * (n - 1), lo = std::min(ga, gb) >> 16, hi = std::max(ga, gb) >> 16;
        if (hi >= p.g0 && lo < p.g1 && lo >= 0 && hi < 256) shine(o, k, n, p.film, ga, p.gX, bay); k += n; o += n; } };
    if (Paper && p.flat) if (const int c = oneTint(p, a, texel(p, uint32_t(zz + zX * (x1 - x0)), uu + uX * (x1 - x0), vv + vX * (x1 - x0))); c >= 0) {   // the whole row
        tinted(out, x1 - x0, p, x0, c); lights(); return; }
    const auto beside = [&](int u, int v) { return unsigned(u - Rim) > unsigned(p.uMax - Rim) || unsigned(v - Rim) > unsigned(p.vMax - Rim); }; const Texel first = texel<true>(p, uint32_t(zz), uu, vv); bool alone = beside(first.u, first.v);   // alone: a dot beside the face, at an edge: it takes the face's last texel and says nothing of the others
    while (k < x1) {
        int e = alone ? k + 1 : std::min(x1, (k & -N) + N), n = e - k; if (n == N) { zz += zX << p.knot; uu += uX << p.knot; vv += vX << p.knot; } else { zz += zX * n; uu += uX * n; vv += vX * n; } Texel b = texel<true>(p, uint32_t(zz), uu, vv);
        int du, dv; if (n == N) { du = (b.u - a.u) >> p.knot; dv = (b.v - a.v) >> p.knot; } else { const int i = Inverse[n]; du = int((int64_t(b.u - a.u) * i) >> 16); dv = int((int64_t(b.v - a.v) * i) >> 16); }
        alone = false; if (beside(b.u, b.v)) { for (; n > 1 && beside(a.u + du * (n - 1), a.v + dv * (n - 1)); --n, --e) { zz -= zX; uu -= uX; vv -= vX; } b = texel(p, uint32_t(zz), uu, vv); alone = e < x1; }
        if (Paper && p.flat) if (const int c = oneTint(p, a, b); c >= 0) { out = tinted(out, n, p, k, c); k = e; a = b; continue; }
        const uint32_t uv = (uint32_t(a.v >> 7) << 16) + uint32_t(a.u >> 7), duv = (uint32_t(dv >> 7) << 16) + uint32_t(du >> 7); const uint32_t *share = (swap && ((k + p.flip) & 1)) ? p.share + 128 : p.share;
        if (p.quick) { const bool o = (k + p.flip) & 1; out = nearest(out, n, uv, duv, p.tex, uint32_t(o ? p.k1 : p.k0), uint32_t(o ? p.k0 : p.k1)); k = e; a = b; continue; }
#ifdef __arm__
        if (Log == 7) { const uint32_t *other = (const uint32_t *)(uintptr_t(share) ^ swap); uint32_t q = uv; int left = n; if (left & 1) { out = plain<Log, Wide>(out, 1, q, duv, share, swap, p); q += duv; std::swap(share, other); --left; } if (left) out = Wide ? plainWide(out, left, q, duv, share, other, p.lanes) : plainNarrow(out, left, q, duv, share, other, p.tex); } else
#endif
        out = plain<Log, Wide>(out, n, uv, duv, share, swap, p);
        k = e; a = b;
    }
    lights();
}
CASE_BODY_HOT inline void spanWide(uint16_t *out, const Planes &p, int y, int x0, int x1, int z, int U, int V, int g) { walk<7, true>(out, p, y, x0, x1, z, U, V, g); }
CASE_BODY_HOT inline void spanTex(uint16_t *out, const Planes &p, int y, int x0, int x1, int z, int U, int V, int g) { walk<7, false>(out, p, y, x0, x1, z, U, V, g); }
template <int Log> CASE_BODY_ARM __attribute__((noinline)) inline void spanSmall(uint16_t *out, const Planes &p, int y, int x0, int x1, int z, int U, int V, int g) { walk<Log, false>(out, p, y, x0, x1, z, U, V, g); }
CASE_BODY_ARM inline void span(uint16_t *out, const Planes &p, int y, int x0, int x1, int z, int U, int V, int g) {
    if (p.lanes || p.quick) spanWide(out, p, y, x0, x1, z, U, V, g); else if (p.tw == 128) spanTex(out, p, y, x0, x1, z, U, V, g); else if (p.tw == 32) spanSmall<5>(out, p, y, x0, x1, z, U, V, g); else if (p.tw == 16) spanSmall<4>(out, p, y, x0, x1, z, U, V, g); else if (p.tw == 8) spanSmall<3>(out, p, y, x0, x1, z, U, V, g); else spanSmall<2>(out, p, y, x0, x1, z, U, V, g); }
CASE_BODY_ARM __attribute__((noinline)) inline void paint(uint16_t *s, Planes &p) {
    alignas(4) uint16_t line[SW];
    int z = p.z, U = p.u, V = p.v, G = p.g;
    for (int y = rows->y0; y < rows->y1; ++y, z += p.zY, U += p.uY, V += p.vY, G += p.gY) { uint16_t *d = s + y * SW; const int g = G + (p.wave >> 7) * Wave[(y >> 1) & 63]; { const int o = y & 1, f = p.frac; const bool even = f > (o ? 2 : 0), odd = f > (o ? 1 : 3); p.share = p.shares + (even && odd ? 128 : 0); p.swap = even != odd ? 512 : 0; p.flip = odd ? 0 : 1; { const int low = p.shade >> 2, near0 = std::min(32, low + (even && odd)), near1 = std::min(32, low + (even || odd)); p.k0 = near0; p.k1 = near1; } }
        const int16_t *l = rows->l + y * 4, *e = rows->r + y * 4; const int x0 = std::min({l[0], l[1], l[2], l[3]}) >> 6, x1 = std::min(SW, (std::max({e[0], e[1], e[2], e[3]}) + 63) >> 6); if (x0 >= x1) continue;
        if (veiled && y >= veil->y0 && y < veil->y1 && veil->a[y] < veil->b[y] && veil->a[y] < x1 && veil->b[y] > x0) { const int va = veil->a[y], vb = veil->b[y]; if (x0 < va) span(line + x0, p, y, x0, va, z, U, V, g); if (vb < x1) span(line + vb, p, y, vb, x1, z, U, V, g);
            row(y, [&](int x, int a) { if (x < va || x >= vb) d[x] = mix(d[x], line[x], a); }, [&](int a, int b) { flush(d, line, a, std::min(b, va)); flush(d, line, std::max(a, vb), b); }); continue; }
        span(line + x0, p, y, x0, x1, z, U, V, g); row(y, [&](int x, int a) { d[x] = mix(d[x], line[x], a); }, [&](int a, int b) { flush(d, line, a, b); }); }
}
// Planes run far outside the face, so they count round 32 bits as a clock does; on the face itself they are exact.
inline int wrap(float v) { return int(uint32_t(int64_t(v))); }
// A flat textured face of the case: o + u*du + v*dv for u, v in 0..1; normal n (already turned).
inline float lightGoes = 0;   // so far the case is turned aside on its way in or out: its light goes along, as on the menu's layer, where it is a finished picture. (Else it came in grey, and in its last step was white with the gloss across it.)
alignas(1024) inline uint32_t shares[256]; inline uint8_t shines[256];   // the face's light in a dot's four texels, and the film's over it: one face at a time
struct Surface { V3 o, du, dv; const uint16_t *tex; int tw, th; const uint32_t *lanes = nullptr; const uint16_t *flat = nullptr; };
template <class Pt> inline void face(uint16_t *s, const View &w, const Surface &f, const Pt *outline, int n, bool filmed) {
    if (!shape(outline, n)) return;
    const V3 a = f.o, b = f.o + f.du, c = f.o + f.dv; const P2 pa = w.at(a), pb = w.at(b), pc = w.at(c); const float qa = w.q(a) * 4096, qb = w.q(b) * 4096, qc = w.q(c) * 4096;
    const float bx = pb.x - pa.x, by = pb.y - pa.y, cx = pc.x - pa.x, cy = pc.y - pa.y, area = bx * cy - by * cx; if (fabsf(area) < .5f) return;
    const float ia = 1 / area; auto plane = [&](float va, float vb, float vc, float &X, float &Y) { X = ((vb - va) * cy - (vc - va) * by) * ia; Y = (bx * (vc - va) - cx * (vb - va)) * ia; };
    float qX, qY, uX, uY, vX, vY; plane(qa, qb, qc, qX, qY); plane(0, qb * (f.tw - 1), 0, uX, uY); plane(0, 0, qc * (f.th - 1), vX, vY);
    const V3 nn = unit(w.r(unit(V3{f.du.y * f.dv.z - f.du.z * f.dv.y, f.du.z * f.dv.x - f.du.x * f.dv.z, f.du.x * f.dv.y - f.du.y * f.dv.x}))) * -1.f;
    const V3 nl = lightGoes ? V3{nn.x * cosine(lightGoes) - nn.z * sine(lightGoes), nn.y, nn.x * sine(lightGoes) + nn.z * cosine(lightGoes)} : nn;
    const float diff = std::max(0.f, dot(nl, ToLight)); const float graze = 1 - fabsf(nl.z);
    const int shade = std::clamp(int(std::min(1.f, .86f + .30f * diff) * 128 * dim + .5f), 16, 128); const int veil = int(graze * graze * graze * 40 * look.gloss);
    // share of a dot that falls in the next texel (gameCaseRaster.h's area blend), the face's light in it
    uint32_t *const share = shares; { const float iq = 1 / qa, fu = std::max(.05f, (fabsf(uX) + fabsf(uY)) * iq), fv = std::max(.05f, (fabsf(vX) + fabsf(vY)) * iq); int U[16], V[8]; for (int i = 0; i < 16; ++i) U[i] = std::clamp(int(16.5f + 32 * ((i + .5f) / 16 - .5f) / fu), 0, 32); for (int i = 0; i < 8; ++i) V[i] = std::clamp(int(16.5f + 32 * ((i + .5f) / 8 - .5f) / fv), 0, 32);
        for (int k = 0; k < 2; ++k) for (int j = 0; j < 8; ++j) for (int i = 0; i < 16; ++i) { const int L = std::min(32, (shade >> 2) + k), d = (U[i] * V[j] * L + 512) >> 10; int c = ((V[j] * L + 16) >> 5) - d, b = ((U[i] * L + 16) >> 5) - d, a = L - b - c - d; if (a < 0) { (b > c ? b : c) += a; a = 0; }   // (rounded, they came to one more than the light: a row a step too bright)
            share[k * 128 + j * 16 + i] = uint32_t(std::max(0, a)) | uint32_t(std::max(0, b)) << 8 | uint32_t(std::max(0, c)) << 16 | uint32_t(d) << 24; } }
    // z = 2^32 / camera, U = u*z/2^8.., V: planes over the screen (gameCaseRaster.h's exactTexel reads them)
    static uint32_t rec[386]; if (!rec[0]) for (int i = 128; i <= 512; ++i) rec[i - 128] = uint32_t(((uint64_t(1) << 32) / uint64_t(i) + 1) >> 1);
    constexpr float ZK = 4294967296.f / 4096, TK = 16777216.f / 4096;   // qa is 4096/camera; z = 2^32/camera, U = u(1/256 texel) * 2^24/camera
    const float ox = .5f - pa.x, oy = rows->y0 + .5f - pa.y; Planes P; P.zX = wrap(qX * ZK); P.zY = wrap(qY * ZK); P.z = wrap((qa + qX * ox + qY * oy) * ZK);
    P.uX = wrap(uX * TK * 256); P.uY = wrap(uY * TK * 256); P.u = wrap((uX * ox + uY * oy) * TK * 256); P.vX = wrap(vX * TK * 256); P.vY = wrap(vY * TK * 256); P.v = wrap((vX * ox + vY * oy) * TK * 256); P.rec = rec;
    P.uMax = ((f.tw - 1) << 16) - 1; P.vMax = ((f.th - 1) << 16) - 1; P.tex = f.tex; P.tw = f.tw; P.shade = shade; P.shares = share; P.frac = shade & 3; P.lanes = f.lanes; P.quick = quick && f.tw == 128; P.flat = f.flat; P.uRuns = fabsf(uX) * 8 > fabsf(vX); P.vRuns = fabsf(vX) * 8 > fabsf(uX); P.film = nullptr; { const float bend = fabsf(qX) / qa; P.knot = 6; while (P.knot > 2 && float(1 << (2 * P.knot)) * bend > (P.quick ? 2.4f : .25f)) --P.knot; }
    const float mid = 2 * nl.x * -nl.z * .9f - 2 * nl.y * -nl.z * .55f, rx = 1 / (64 * w.p.scale), ry = 1 / (57 * w.p.scale), ux = std::max(.12f, fabsf(nn.z));
    const float sX = 2 * look.bulge * rx / ux * .9f, sY = -2 * look.bulge * ry * .55f; const P2 mc = w.at(f.o + f.du * .5f + f.dv * .5f);
    uint8_t *const shine = shines; if (filmed && look.gloss > 0) { P.film = shine; P.g0 = 256; P.g1 = 0; for (int i = 0; i < 256; ++i) { shine[i] = uint8_t(std::min(24 * 8, int(film.t[i] * look.gloss) + veil)); if (shine[i]) { P.g0 = std::min(P.g0, i); P.g1 = i + 1; } } }
    P.gX = int(sX * 128 * 65536); P.gY = int(sY * 128 * 65536); P.g = int((mid + (.5f - mc.x) * sX + (rows->y0 + .5f - mc.y) * sY) * 128 * 65536) + (64 << 16); P.wave = int(look.wave * 128 * 65536);
    paint(s, P);
}
// ------------------------------------------------------------ the shell
constexpr int Arc = 4, Outline = 4 * (Arc + 1);
// The shell's outline, clockwise as seen from the front: rounder at the opening side, nearly square at the spine.
inline void outlineAt(P2 (&o)[Outline], float inset, float rOpen = 5.f, float rSpine = 2.f) {
    const float cx[4] = {64, 64, -64, -64}, cy[4] = {-57, 57, 57, -57}, sx[4] = {1, 1, -1, -1}, sy[4] = {-1, 1, 1, -1}; int k = 0;
    for (int c = 0; c < 4; ++c) { const float R = c < 2 ? rOpen : rSpine, r = std::max(.4f, R - inset), ox = cx[c] - sx[c] * (inset + r), oy = cy[c] - sy[c] * (inset + r);
        for (int i = 0; i <= Arc; ++i) { const float a = (-90 + 90 * c + 90.f * i / Arc) * float(M_PI) / 180; o[k++] = {ox + r * cosine(a), oy + r * sine(a)}; } }
}
struct Edge { uint16_t *at; uint16_t back; uint8_t cover; }; typedef struct Edge SoftDot;   // (Edge is a number further down)
inline Edge edgesOwn[4096], *edges = edgesOwn;   // whoever draws beside the menu's own thread brings a list of their own (caseAhead.h)
inline const uint16_t *edgeArt = nullptr;   // the opening side, 16 x 128 (bake/out/tray.h)
constexpr V3 Shell{8.5f, 8.5f, 9.2f};
struct Gleam { float t[33]; Gleam() { for (int i = 0; i < 33; ++i) t[i] = powf(i / 32.f, 14); } }; inline const Gleam gleam;
constexpr float Ambient = .38f;   // what the room gives a wall that the light does not reach; the outer edges get more (solid), or they would melt into a black ground
__attribute__((noinline)) inline float satin(V3 n) { const float d = std::max(0.f, dot(n, ToLight)); constexpr V3 h{.37440f, -.12463f, -.91875f}; const float k = std::min(31.99f, std::max(0.f, dot(n, h)) * 32); const int i = int(k); return Ambient + .75f * d + gleam.t[i] + (gleam.t[i + 1] - gleam.t[i]) * (k - i); }
// The shell's corners once and for all, 1/64 of a unit, with the way each wall looks (Q14).
struct Body { int16_t rx[Outline], ry[Outline], sx[Outline], sy[Outline], px[Outline], py[Outline]; float nx[Outline], ny[Outline]; bool flat[Outline]; Body() {
    P2 a[Outline], b[Outline], c[Outline]; outlineAt(a, 0); outlineAt(b, .9f); outlineAt(c, 1.9f, 3.0f, 2.6f);
    for (int i = 0; i < Outline; ++i) { const int j = (i + 1) % Outline; const float ex = a[j].x - a[i].x, ey = a[j].y - a[i].y, el = sqrtf(ex * ex + ey * ey); rx[i] = int16_t(a[i].x * 64); ry[i] = int16_t(a[i].y * 64); sx[i] = int16_t(b[i].x * 64); sy[i] = int16_t(b[i].y * 64); px[i] = int16_t(c[i].x * 64); py[i] = int16_t(c[i].y * 64); nx[i] = ey / el; ny[i] = -ex / el; flat[i] = el > 10; } } };
inline const Body body;
// The turn as whole numbers (Q14) and the way to the screen: one division a corner.
struct Lens { int m[3][3], X, Y, cam, k; explicit Lens(const View &w) { for (int i = 0; i < 3; ++i) { m[i][0] = int(w.r.r[i].x * 16384); m[i][1] = int(w.r.r[i].y * 16384); m[i][2] = int(w.r.r[i].z * 16384); } X = int((w.X0 + w.p.x) * 256); Y = int((w.Y0 + w.p.y) * 256); cam = int((Eye + w.p.z) * 256); k = int(w.p.scale * Eye * 256); }
    Lens(const View &w, V3 o, V3 x, V3 z) : Lens(w) { const V3 a = w.r(x), b = w.r(z), c = w.r(o); const float *A = &a.x, *B = &b.x; for (int i = 0; i < 3; ++i) { m[i][0] = int(A[i] * 16384); m[i][2] = int(B[i] * 16384); } ox = int(c.x * 1048576); oy = int(c.y * 1048576); oz = int(c.z * 1048576); }
    int ox = 0, oy = 0, oz = 0; struct Mid { int x, y, z; };
    __attribute__((noinline)) Mid flat(int x, int y) const { return {ox + m[0][0] * x + m[0][1] * y, oy + m[1][0] * x + m[1][1] * y, oz + m[2][0] * x + m[2][1] * y}; }
    __attribute__((noinline)) I2 at(const Mid &a, int z) const { const int cx = (a.x + m[0][2] * z) >> 12, cy = (a.y + m[1][2] * z) >> 12, cz = (a.z + m[2][2] * z) >> 12; const int q = int((uint32_t(k) << 12) / uint32_t((cam + cz) >> 2)); return {X + int((int64_t(cx) * q) >> 14), Y + int((int64_t(cy) * q) >> 14)}; } };
CASE_BODY_ARM inline bool turned(I2 a, I2 b, I2 c) { return int64_t(b.x - a.x) * (c.y - a.y) - int64_t(b.y - a.y) * (c.x - a.x) > 0; }
constexpr float Edge = 1.12f;   // no outer edge is darker than this: seen on black, still dark on white
inline Hole *plateOf = nullptr;   // when set: where the next piece's plate lies, a run a row (open2.h, OpenKept)
inline float shaded = 1, brightest = 9;   // how much light reaches the piece being drawn; how bright its edges may get
// One stiff convex piece: its nearest ring, its rim and its far ring, clockwise as seen; what will be painted on it (`on`) is left out.
// rx, ry: the piece's own axes as turned; nx, ny: how each wall looks in them; pn: how the plate looks.
// What is painted on a face, told by address: one body of code for every solid instead of one for each (18 KB less). Called once a face.
struct Painter { const void *what; void (*how)(const void *, const I2 *); template <class T> Painter(const T &t) : what(&t), how([](const void *w, const I2 *on) { (*static_cast<const T *>(w))(on); }) {} void operator()(const I2 *on) const { how(what, on); } };
// Where a body stands, a run a row, outermost dots included: what stageUnder.h casts its shadow from.
struct Standing { static constexpr int Max = 3; int count = 0; struct One { int y0, y1; int16_t x0[SH], x1[SH]; } one[Max];
    void add() { if (count == Max) return; One &o = one[count++]; o.y0 = rows->y0; o.y1 = rows->y1; for (int y = rows->y0; y < rows->y1; ++y) { const int16_t *l = rows->l + y * 4, *r = rows->r + y * 4; const int a = std::min({l[0], l[1], l[2], l[3]}), b = std::max({r[0], r[1], r[2], r[3]}); o.x0[y] = int16_t(a < b ? std::max(0, a >> 6) : SW); o.x1[y] = int16_t(a < b ? std::min(SW, (b + 63) >> 6) : 0); } } };
// THE OPEN CASE'S OUTLINES ARE WORKED OUT ONCE A PICTURE. They are asked for twice: all three before the shadow, and each again when its
// piece is drawn. What the first asking found lies in the far end of the edge list, which no piece fills (at most some 1,500 dots).
struct Known { bool stands, sees, plain, wall[Outline], soft[Outline]; I2 ring[4][Outline]; Hole hole; Rows rows; };   // (never copied: a write that misses the cache goes out word by word, and the copies cost what they saved)
constexpr int EdgesMost = int(sizeof edgesOwn / sizeof edgesOwn[0]), KnownWide = int((sizeof(Known) * 3 + sizeof edgesOwn[0] - 1) / sizeof edgesOwn[0]); static_assert(EdgesMost - KnownWide >= 2048 && alignof(Known) <= alignof(struct Edge));
inline int edgesMost = EdgesMost, edgesRoom = EdgesMost;       // how long the list is, and how much of it a piece may fill
inline Known *known(int i) { return reinterpret_cast<Known *>(edges + edgesMost - KnownWide) + i; }
inline Known *knowing = nullptr;                               // the piece at hand, while the open case is drawn
inline void (*below)() = nullptr;   // called once, when the first body's outline is known and before its first dot
// THE MAIN STACK IS SMALL AND ENDS IN THE INTERRUPT TABLE, and painting a face goes deepest of all. So whatever needs room only for a
// moment is a function of its own, and its room is free again before anything is painted: the outline, the walls with their rings.
// Which walls and which soft edges face us; from that the outline of the whole (left in `rows`), without a search.
// Its corners (1 KB) lie in the edge list's memory: that is empty until the outline is known.
__attribute__((noinline)) inline bool around(bool *wall, bool *soft, const I2 *plate, const I2 *pf, const I2 *pb, bool bevel) {
    constexpr int O = Outline; static_assert(sizeof(edgesOwn) >= sizeof(I2[O * 6]) && alignof(struct Edge) >= alignof(I2)); I2 *const h = new (static_cast<void *>(edges)) I2[O * 6]; int hn = 0;
    auto edge = [&](int i) { return wall[i] ? 2 : soft[i] ? 1 : 0; }; auto ring = [&](int k, int i) { return k == 2 ? pb[i] : k == 1 ? pf[i] : plate[i]; };
    for (int i = 0; i < O; ++i) { const int j = i + 1 == O ? 0 : i + 1; wall[i] = turned(pf[j], pf[i], pb[i]); soft[i] = bevel && turned(plate[j], plate[i], pf[i]); }
    int before = edge(O - 1); for (int i = 0; i < O; ++i) { const int e = edge(i); if (e != before) { const int d = e > before ? 1 : -1; for (int k = before; k != e; k += d) h[hn++] = ring(k, i); } h[hn++] = ring(e, i); before = e; }
    return shape(h, hn);
}
// The body and its walls. How many edge dots wait to be mixed (paintedOn), or -1: there is nothing to paint on.
__attribute__((noinline)) inline int solid(uint16_t *s, Standing *m, const I2 *plate, const I2 *pf, const I2 *pb, const I2 *on, bool bevel, const float *nx, const float *ny, V3 Rx, V3 Ry, V3 pn, float ground, bool front) {
    constexpr int O = Outline; Known *const k = knowing; const bool again = k && !m; bool wall_[O], soft_[O], *const wall = k ? k->wall : wall_, *const soft = k ? k->soft : soft_;
    if (again) { if (!k->stands) return -1; hole = &k->hole; rows = &k->rows; }
    else {
    if (!m || plateOf || k) { if (k) hole = &k->hole; hole->y0 = hole->y1 = 0; if (shape(on, O)) { hole->y0 = rows->y0; hole->y1 = rows->y1; for (int y = rows->y0; y < rows->y1; ++y) { hole->a[y] = hole->b[y] = 0; row(y, [&](int, int) {}, [&](int a, int b) { hole->a[y] = int16_t(a); hole->b[y] = int16_t(b); }); } }
        if (plateOf) { *plateOf = *hole; plateOf = nullptr; } hole = &ownHole; }
    if (k) rows = &k->rows;
    const bool stands = around(wall, soft, plate, pf, pb, bevel); if (k) k->stands = stands;
    if (!stands) { rows = &ownRows; hole->y0 = hole->y1 = 0; return -1; }
    }
    if (m) { m->add(); rows = &ownRows; return -1; }                          // only asked where it will stand
    if (below) { auto *const f = below; below = nullptr; f(); }   // the outline is in `rows`, the paper in `hole`
    int ne = 0; const uint16_t dark = lit(Shell, ground * shaded);
    for (int y = rows->y0; y < rows->y1; ++y) { uint16_t *d = s + y * SW; row(y, [&](int x, int a) { if (ne < edgesRoom) { ahead(edges + ne); edges[ne++] = {d + x, d[x], uint8_t(a)}; } d[x] = dark; }, [&](int a, int b) { runAround(d, y, a, b, dark); }); }
    rows = &ownRows;
    for (int i = 0, by; i < O; i += by) { by = quick && i % (Arc + 1) < Arc - 1 && i + 2 < O && wall[i] == wall[i + 1] && soft[i] == soft[i + 1] ? 2 : 1;   // (on its way a round corner is drawn in two steps instead of four)
        if (!wall[i] && !soft[i]) continue; const int j = i + by == O ? 0 : i + by, o = front ? i : (2 * O - 2 - i) % O; const V3 nn = Rx * nx[o] + Ry * ny[o];
        if (wall[i]) { const I2 q[4] = {pf[j], pf[i], pb[i], pb[j]}; fill(s, q, 4, lit(Shell, std::max(Edge, std::min(brightest, satin(nn)) * shaded))); }
        if (soft[i]) { const I2 q[4] = {plate[j], plate[i], pf[i], pf[j]}; fill(s, q, 4, lit(Shell, std::max(Edge * 1.25f, std::min(brightest * 1.3f, satin((nn + pn) * .70711f) * 1.15f) * shaded))); } }
    hole = &ownHole; return ne;
}
inline void paintedOn(const I2 *on, int ne, const Painter &paintOn) {
    if (ne < 0) return;
    hole->y0 = hole->y1 = 0; paintOn(on);
    for (int i = 0; i < ne; ++i) *edges[i].at = mix(edges[i].back, *edges[i].at, edges[i].cover);
}
// Draws the closed case over `s`.
inline void closed(uint16_t *s, const Pose &p, const Art &art) {
    if (p.scale <= .01f || p.presence <= 0) return;
    const View w{rotation(p), p}; const Lens L(w); I2 pf[Outline], pb[Outline], plate[Outline], paper[Outline];
    bool front; { const auto a = L.flat(-4096, -3648), b = L.flat(4096, -3648), c = L.flat(4096, 3648); front = turned(L.at(a, -448), L.at(b, -448), L.at(c, -448)); }
    const int z = front ? -448 : 448, zs = front ? -390 : 390; const float zf = z / 64.f;
    for (int i = 0; i < Outline; ++i) { const int o = front ? i : Outline - 1 - i; const auto a = L.flat(body.rx[o], body.ry[o]); pf[i] = L.at(a, zs); pb[i] = L.at(a, -zs); plate[i] = L.at(L.flat(body.sx[o], body.sy[o]), z); paper[i] = L.at(L.flat(body.px[o], body.py[o]), z); }
    const V3 Rx{w.r.r[0].x, w.r.r[1].x, w.r.r[2].x}, Ry{w.r.r[0].y, w.r.r[1].y, w.r.r[2].y}, Rz{w.r.r[0].z, w.r.r[1].z, w.r.r[2].z}, pn = Rz * (front ? -1.f : 1.f);
    paintedOn(paper, solid(s, nullptr, plate, pf, pb, paper, true, body.nx, body.ny, Rx, Ry, pn, satin(pn) * .62f, front), [&](const I2 *) {
        { const float X = 62.6f, Y = 55.6f; const Surface f = front ? Surface{{-X, -Y, zf}, {2 * X, 0, 0}, {0, 2 * Y, 0}, art.front, 128, 128, art.lanes, art.flat} : Surface{{X, -Y, zf}, {-2 * X, 0, 0}, {0, 2 * Y, 0}, art.back, 128, 128, art.lanes ? art.lanes + 128 * 128 : nullptr};
            if (f.tex) face(s, w, f, paper, Outline, true); else fill(s, paper, Outline, lit(Shell, satin(pn) * .62f)); }
        // spine (x = -64) and opening side (x = 64)
        for (int side = -1; side <= 1; side += 2) { const uint16_t *t = side < 0 ? art.spine : edgeArt; if (!t) continue; const int zi = side < 0 ? 378 : 410, yi = side < 0 ? 3526 : 3328; const auto up = L.flat(4096 * side, -yi), dn = L.flat(4096 * side, yi); const int za = side < 0 ? zi : -zi;
            const I2 o[4] = {L.at(up, za), L.at(up, -za), L.at(dn, -za), L.at(dn, za)}; if (!turned(o[0], o[1], o[2])) continue;
            const float wide = float(std::abs(o[1].x - o[0].x) + std::abs(o[1].y - o[0].y)) / 256; static uint16_t slim[2][8 * 128]; int tw = 16; if (wide < .6f) continue;
            if (wide < 9) { static const uint16_t *made = nullptr; static unsigned which = 0; const uint16_t *from = t; if (made != t || which != art.made) for (int k = 0; k < 2; ++k) { const int n = 8 >> k; for (int i = 0; i < n * 128; ++i) slim[k][i] = mix(from[i * 2], from[i * 2 + 1], 16); from = slim[k]; } made = t; which = art.made; const int k = wide < 4.5f ? 1 : 0; tw = 8 >> k; t = slim[k]; }
            dim = std::clamp(wide / 4, .35f, 1.f); const float x = 64.f * side, zc = za / 64.f, yc = yi / 64.f; const Surface f{{x, -yc, zc}, {0, 0, -2 * zc}, {0, 2 * yc, 0}, t, tw, 128}; face(s, w, f, o, 4, side < 0); dim = 1; } });
}
}
