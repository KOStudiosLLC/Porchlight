#pragma once
#include "manualLeaf.h"
#include <cmath>

// The booklet in the hand comes up to be read, and goes back: its cover grows into the first page, dot for dot in the page's
// place at the end, while the open case behind it goes into the shade. No hardware in here (tools/host-tests/manual_flight_test.cpp).
namespace ManualFlight {
using ManualLeaf::Width; using ManualLeaf::Height; using ManualLeaf::Span; using ManualLeaf::dim;
constexpr int Face = 128;                      // the cover's picture is Face by Face, whatever the paper's shape
constexpr int Life = 13;                       // refreshes from the hand to the page
constexpr int Shade = 12;                      // of 32: what lies behind a page that is read
struct Quad { float x[4], y[4]; };             // upper left, upper right, lower right, lower left, in dots
struct Part { float u0 = 0, v0 = 0, u1 = 1, v1 = 1; };   // where the page lies, the cover being 0..1

// How far it has come at `age`, 0..1: off at once, and it settles.
inline float way(int age) {
    static constexpr uint8_t Way[Life + 1] = {0, 21, 50, 84, 118, 149, 176, 199, 217, 231, 241, 248, 253, 255};
    return Way[std::clamp(age, 0, Life)] / 255.f;
}
// Where the whole cover is when its page part lies on the page's place.
inline Quad coverAt(const Span &page, const Part &part) {
    const float kx = (page.right - page.left) / (part.u1 - part.u0), ky = (page.bottom - page.top) / (part.v1 - part.v0);
    const float l = page.left - part.u0 * kx, t = page.top - part.v0 * ky;
    return {{l, l + kx, l + kx, l}, {t, t, t + ky, t + ky}};
}
// The cover was made from the page by one tool or another: whole, with margins, or trimmed. Where the page lies in it is seen by
// laying one over the other and moving the four edges for as long as it gets better: 16 by 16 dots first and then 32 by 32, one
// edge at a time (step(), a thousandth of a second or two), while the booklet is in the hand.
class Finder {
    static constexpr int Most = 32;
    int16_t face[Most * Most][3]; const uint16_t *cover, *picture; int stride; Span s;
    int dots, whole, best, size, edge; bool moved; float q[4];                   // the cover's edges in the page: left, right, upper, lower
    static constexpr float Steps[] = {.08f, .04f, .02f, .01f, .005f, .0025f};
#if defined(__arm__)
    __attribute__((target("arm"), optimize("O2"), noinline))
#endif
    int cost(const float (&q)[4]) const {
        const int W = s.right - s.left, H = s.bottom - s.top; int at[Most], sum = 0;
        const int x0 = int(q[0] * W * 65536), dx = int((q[1] - q[0]) * W * 65536 / dots), y0 = int(q[2] * H * 65536), dy = int((q[3] - q[2]) * H * 65536 / dots);
        for (int i = 0; i < dots; ++i) at[i] = (x0 + dx / 2 + i * dx + 32768) >> 16;     // the four dots round that place
        for (int j = 0; j < dots; ++j) {
            const int y = (y0 + dy / 2 + j * dy + 32768) >> 16; const auto *f = face[j * dots];
            if (y < 1 || y >= H) { sum += 80 * dots; continue; }
            const uint16_t *const row = picture + (s.top + y) * stride + s.left;
            for (int i = 0; i < dots; ++i, f += 3) {
                if (at[i] < 1 || at[i] >= W) { sum += 80; continue; }
                const uint16_t *const p = row + at[i]; const uint32_t a = p[0], b = p[-1], c = p[-stride], d = p[-stride - 1];
                sum += std::abs(int((a & 31) + (b & 31) + (c & 31) + (d & 31)) - f[0]) + std::abs(int((a >> 5 & 31) + (b >> 5 & 31) + (c >> 5 & 31) + (d >> 5 & 31)) - f[1])
                     + std::abs(int((a >> 10 & 31) + (b >> 10 & 31) + (c >> 10 & 31) + (d >> 10 & 31)) - f[2]);
            }
        }
        return sum;
    }
    void look(int n) {
        dots = n; const int of = Face / n;
        for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
            const uint16_t *const p = cover + (j * of + of / 2) * Face + i * of + of / 2; int c[3] = {};
            for (const int at : {0, -1, -Face, -Face - 1}) { c[0] += p[at] & 31; c[1] += p[at] >> 5 & 31; c[2] += p[at] >> 10 & 31; }
            for (int k = 0; k < 3; ++k) face[j * n + i][k] = int16_t(c[k]);
        }
        const float all[4] = {0, 1, 0, 1}; whole = cost(all); best = cost(q);
    }
    void tryEdge(int k) {                                      // a step out and a step in
        for (const float d : {-Steps[size], Steps[size]}) {
            float c[4] = {q[0], q[1], q[2], q[3]}; c[k] += d;
            if (c[0] < -.1f || c[1] > 1.1f || c[2] < -.1f || c[3] > 1.1f || c[1] - c[0] < .5f || c[3] - c[2] < .5f) continue;
            if (const int e = cost(c); e < best) { best = e; std::copy(c, c + 4, q); moved = true; }
        }
    }
public:
    void begin(const uint16_t *coverPicture, const uint16_t *page, int wide, const Span &span) {   // the page as a picture, however small, `wide` dots a row
        cover = coverPicture; picture = page; stride = wide; s = span; q[0] = q[2] = 0; q[1] = q[3] = 1; size = edge = 0; moved = false;
        look(16);
    }
    void coverAt(const uint16_t *coverPicture) { cover = coverPicture; }     // it may have moved in memory since the last step
    bool step() {                                              // one edge; false: it is found
        if (size > 5) return false;
        tryEdge(edge);
        if (++edge < 4) return true;
        if (!moved && ++size == 3) look(32);                   // nothing got better: smaller steps, and from the third on more places
        edge = 0; moved = false; return size <= 5;
    }
    Part part() const {
        if (best * 4 > whole * 3) return {};                   // hardly better than laid on whole: it is whole
        const float w = q[1] - q[0], h = q[3] - q[2];          // the page seen from the cover, where this is the cover seen from the page
        return {-q[0] / w, -q[2] / h, (1 - q[0]) / w, (1 - q[2]) / h};
    }
};

// The cover's square to the screen, and back.
struct Map {
    float a, b, c, d, e, f, g, h;              // x = (a u + b v + c) / (g u + h v + 1)
    float A, B, C, D, E, F, G, H, I;           // u = (A x + B y + C) / (G x + H y + I)
    explicit Map(const Quad &q) {
        const float x1 = q.x[1] - q.x[2], y1 = q.y[1] - q.y[2], x2 = q.x[3] - q.x[2], y2 = q.y[3] - q.y[2];
        const float sx = q.x[0] - q.x[1] + q.x[2] - q.x[3], sy = q.y[0] - q.y[1] + q.y[2] - q.y[3], den = x1 * y2 - x2 * y1;
        g = (sx * y2 - x2 * sy) / den; h = (x1 * sy - sx * y1) / den;
        a = q.x[1] - q.x[0] + g * q.x[1]; b = q.x[3] - q.x[0] + h * q.x[3]; c = q.x[0];
        d = q.y[1] - q.y[0] + g * q.y[1]; e = q.y[3] - q.y[0] + h * q.y[3]; f = q.y[0];
        A = e - f * h; B = c * h - b; C = b * f - c * e; D = f * g - d; E = a - c * g; F = c * d - a * f;
        G = d * h - e * g; H = b * g - a * h; I = a * e - b * d;
    }
    Quad of(float u0, float v0, float u1, float v1) const {
        Quad q; const float us[4] = {u0, u1, u1, u0}, vs[4] = {v0, v0, v1, v1};
        for (int i = 0; i < 4; ++i) { const float w = 1 / (g * us[i] + h * vs[i] + 1); q.x[i] = (a * us[i] + b * vs[i] + c) * w; q.y[i] = (d * us[i] + e * vs[i] + f) * w; }
        return q;
    }
};
// Where a row's middle crosses the four sides, in 256ths of a dot.
struct Edges { int from[Height], to[Height]; int first = Height, last = -1;
    explicit Edges(const Quad &q) {
        for (int y = 0; y < Height; ++y) { from[y] = Width * 256; to[y] = 0; }
        for (int i = 0; i < 4; ++i) {
            int a = i, b = (i + 1) & 3; if (q.y[a] > q.y[b]) std::swap(a, b);
            const int y0 = std::max(0, int(std::ceil(q.y[a] - .5f))), y1 = std::min(Height, int(std::ceil(q.y[b] - .5f)));
            if (y0 >= y1) continue;
            const float k = (q.x[b] - q.x[a]) / (q.y[b] - q.y[a]);
            int x = int(std::lround((q.x[a] + (y0 + .5f - q.y[a]) * k) * 4096)); const int step = int(std::lround(k * 4096));
            for (int y = y0; y < y1; ++y, x += step) { const int at = std::clamp(x >> 4, 0, Width * 256); from[y] = std::min(from[y], at); to[y] = std::max(to[y], at); }
            first = std::min(first, y0); last = std::max(last, y1 - 1);
        }
    }
    bool has(int y) const { return from[y] < to[y]; }
};
inline uint16_t mix(uint32_t a, uint32_t b, int of32) {        // a, and of32 of b
    const uint32_t keep = 32 - of32;
    return uint16_t(0x8000 | (((a & 0x7C1F) * keep + (b & 0x7C1F) * of32) >> 5 & 0x7C1F) | (((a & 0x03E0) * keep + (b & 0x03E0) * of32) >> 5 & 0x03E0));
}
// The soft shadow of what lies before the case: it falls a little downwards, `Fall` rows, and is `Soft` dots wide to either side
// of the edge that throws it. `l`, `r`: each row's part of the screen that is covered, r <= l: none.
struct Shadow {
    static constexpr int Fall = 9, Soft = 9, Deep = 15;        // Deep of 32 is taken away where it is whole
    int16_t l[Height], r[Height]; int first = Height, last = -1;
    static int ramp(int d) {                                   // d dots inside the edge: 0..32
        static constexpr uint8_t Ramp[2 * Soft + 1] = {0, 0, 1, 2, 4, 7, 10, 13, 15, 17, 19, 22, 25, 28, 30, 31, 32, 32, 32};
        return Ramp[std::clamp(d + Soft, 0, 2 * Soft)];
    }
    void begin() { first = Height; last = -1; }
    void row(int y, int from, int to) { l[y] = int16_t(from); r[y] = int16_t(to); if (from < to) { first = std::min(first, y); last = std::max(last, y); } }
    void lay(uint16_t *to, int y) const {                      // all rows are told by now; what is covered is left alone
        const int at = y - Fall, deep = std::min(ramp(at - first), ramp(last - at)) * Deep;
        if (last < 0 || !deep) return;
        const int from = std::clamp(at, first, last), sl = l[from], sr = r[from], cl = l[y], cr = r[y];
        for (int x = std::max(0, sl - Soft); x < std::min(Width, sr + Soft); ++x) {
            if (x >= cl && x < cr) { x = cr - 1; continue; }
            const int k = deep * std::min(ramp(x - sl), ramp(sr - 1 - x)) >> 10;
            if (k) to[x] = dim(to[x], 32 - k);
        }
    }
};
struct Picture {
    const uint16_t *bare;                      // the case without the booklet, as it stands
    int light = 32;                            // of 32: how much of it is left
    Quad cover, far;                           // the side that is seen, and the other cover behind it (the booklet's thickness)
    const uint16_t *face;                      // Face by Face
    const uint16_t *page = nullptr; Span at; Part part; int over = 0;   // the page as it will be read, and how much of it is seen, of 32
    float trim = 0;                            // 0..1: how far the cover is cut to the page's part
};
#if defined(__arm__)
__attribute__((target("arm"), optimize("O2"), noinline))
#endif
inline void compose(uint16_t *out, const Picture &p) {
    const Map map(p.cover);
    const float t = p.trim;
    const Quad seen = map.of(t * std::max(0.f, p.part.u0), t * std::max(0.f, p.part.v0), 1 - t * (1 - std::min(1.f, p.part.u1)), 1 - t * (1 - std::min(1.f, p.part.v1)));
    static Edges face(seen), back(seen), page(seen);           // off the main stack
    // The page has more paper than a trimmed cover: that grows out from under it, as solid as it is.
    const float o = p.page ? p.over / 32.f : 0; const auto grown = [o](float from, float to) { return from + (to - from) * o; };
    face = Edges(seen); back = Edges(p.far);
    page = Edges(o ? map.of(grown(std::max(0.f, p.part.u0), p.part.u0), grown(std::max(0.f, p.part.v0), p.part.v0), grown(std::min(1.f, p.part.u1), p.part.u1), grown(std::min(1.f, p.part.v1), p.part.v1)) : Quad{});
    static Shadow shadow; shadow.begin();
    for (int y = 0; y < Height; ++y) {
        int l = Width * 256, r = 0;
        for (const Edges *const e : {&face, &back, &page}) if (e->has(y)) { l = std::min(l, e->from[y]); r = std::max(r, e->to[y]); }
        shadow.row(y, l < r ? l >> 8 : Width, l < r ? (r + 255) >> 8 : 0);
    }
    const ManualLeaf::Lanes lanes = ManualLeaf::lanes(); const int bright = p.trim < .5f ? 0x0421 : 0;   // in the hand its white is a touch less, as the case draws it
    const float kx = (p.at.right - p.at.left) / (p.part.u1 - p.part.u0), ky = (p.at.bottom - p.at.top) / (p.part.v1 - p.part.v0);
    const bool straight = std::fabs(map.G) * Width < .002f * std::fabs(map.I);
    for (int y = 0; y < Height; ++y) {
        uint16_t *const to = out + y * Width; const uint16_t *const bare = p.bare + y * Width;
        // What of the case is seen, two dots at a time, and the shadow on it.
        const int l = shadow.l[y], r = shadow.r[y];
        const auto lay = [&](int from, int stop) {
            from &= ~1; stop = (stop + 1) & ~1;
            if (p.light >= 32) { if (from < stop) std::memcpy(to + from, bare + from, size_t(stop - from) * 2); return; }
            uint32_t *d = reinterpret_cast<uint32_t *>(to + from); const uint32_t *q = reinterpret_cast<const uint32_t *>(bare + from), light = uint32_t(p.light);
            for (int n = (stop - from) / 2; n > 0; --n) *d++ = ManualLeaf::dimTwo(*q++, light, lanes);
        };
        if (l < r) { lay(0, std::min(l + 1, Width)); lay(std::max(0, r - 1), Width); } else lay(0, Width);
        shadow.lay(to, y);
        // The paper's edge.
        if (back.has(y)) for (int x = back.from[y] >> 8; x < (back.to[y] + 128) >> 8; ++x) to[x] = 0x8000 | 24 | 24 << 5 | 23 << 10;
        const float Y = y + .5f, U = map.B * Y + map.C, V = map.E * Y + map.F, W = map.H * Y + map.I;
        const auto run = [&](const Edges &e, float ku, float cu, float kv, float cv, int limitU0, int limitU1, int limitV0, int limitV1, const auto &some, const auto &dots) {
            const int from = e.from[y], end = e.to[y]; int x = from >> 8; const int stop = std::min((end + 255) >> 8, Width);
            const auto at = [&](int x, int &u, int &v) {
                const float X = x + .5f, w = 65536.f / (map.G * X + W);
                u = std::clamp(int(((map.A * X + U) * ku) * w + cu * 65536.f), limitU0, limitU1); v = std::clamp(int(((map.D * X + V) * kv) * w + cv * 65536.f), limitV0, limitV1);
            };
            const auto part = [&](int X) { const int whole = std::min(X * 256 + 256 - from, end - X * 256); return whole >= 248 ? 32 : std::max(0, whole) >> 3; };   // of the dot, at the sides
            int u, v; at(x, u, v);
            while (x < stop) {
                const int n = straight ? stop - x : std::min(32, stop - x); int u1, v1; at(x + n, u1, v1);
                const int du = (u1 - u) / n, dv = (v1 - v) / n;
                int i = 0, m = n;
                for (; i < m && x + i < (from >> 8) + 2; ++i) some(x + i, u + i * du, v + i * dv, part(x + i));
                for (; m > i && x + m > stop - 2; --m) some(x + m - 1, u + (m - 1) * du, v + (m - 1) * dv, part(x + m - 1));
                if (i < m) dots(to + x + i, u + i * du, v + i * dv, du, dv, m - i, x + i);
                x += n; u = u1; v = v1;
            }
        };
        const bool covered = p.over == 32 && page.has(y) && page.from[y] <= face.from[y] + 255 && page.to[y] >= face.to[y] - 255;
        if (face.has(y) && !covered) {
            // The middle of two places a good half of a dot apart: soft enough for its being drawn larger than it is.
            constexpr int Off = 19000, Last = Face * 65536 - 1 - Off;
            const uint16_t *const f = p.face;
            const auto two = [f, bright](int u, int v) {
                const uint32_t a = f[((v - Off) >> 16) * Face + ((u - Off) >> 16)], b = f[((v + Off) >> 16) * Face + ((u + Off) >> 16)];
                const uint32_t c = 0x8000 | ((a & 0x7BDE) + (b & 0x7BDE)) >> 1 | (a & b & 0x0421); return c - (c >> 4 & bright);
            };
            run(face, Face, 0, Face, 0, Off, Last, Off, Last, [&](int x, int u, int v, int of32) { const uint32_t c = two(u, v); to[x] = of32 == 32 ? uint16_t(c) : mix(to[x], c, of32); },
                [&](uint16_t *d, int u, int v, int du, int dv, int n, int) { for (; n > 0; --n, u += du, v += dv) *d++ = uint16_t(two(u, v)); });
        }
        const int in0 = face.has(y) ? face.from[y] >> 8 : Width, in1 = face.has(y) ? (face.to[y] + 255) >> 8 : 0;
        if (page.has(y)) {
            const uint16_t *const g = p.page; const int over = p.over;
            const auto some = [&](int x, int u, int v, int of32) { const uint16_t c = g[(v >> 16) * Width + (u >> 16)]; const int a = (x >= in0 && x < in1 ? over : 32) * of32 >> 5; to[x] = a >= 32 ? c : mix(to[x], c, a); };
            run(page, kx, p.at.left - p.part.u0 * kx, ky, p.at.top - p.part.v0 * ky, p.at.left * 65536, p.at.right * 65536 - 1, p.at.top * 65536, p.at.bottom * 65536 - 1, some,
                [&](uint16_t *d, int u, int v, int du, int dv, int n, int x) {
                    if (over == 32) { for (; n > 0; --n, u += du, v += dv) *d++ = g[(v >> 16) * Width + (u >> 16)]; }
                    else for (; n > 0; --n, ++x, u += du, v += dv) some(x, u, v, 32);
                });
        }
    }
}
}
