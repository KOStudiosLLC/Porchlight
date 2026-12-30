#pragma once
// WHAT IS BEHIND A BODY, straight onto the stage and before its first dot: the backdrop, darkened by the body's shadow
// (stageShadow.h: its law, curves and grain), over the whole width of the screen. The body is then painted over it, and
// its soft edges simply mix with what lies there.
//   casters  the outlines that throw the shadow, one run of solid columns a row;
//   holes    what will be painted over for certain, a run a row: whole groups of eight dots inside one are neither read
//            nor written. The largest first.
// Of a picture that differs little from the last (a case that sways) most of the shadow is the same dot for dot. So two
// things are kept: the strengths laid down, a byte a dot, and the net they came from. A group of eight dots is worked out
// again only where a point of the net beside it has moved, where the last body stood, or where its strength is not known;
// and it is written again only where the body stood or its strength changed. Kept is good only while nobody else has drawn
// on the stage or in its memory.
// Never do this between the faces: the two programs drive each other out of the small cache (12 ms of 35).
#include "stageShadow.h"
#include "stageCompose.h"

namespace StageUnder {
constexpr int Width = StageCompose::ScreenWidth, Height = StageShadow::Height, Cell = StageShadow::Cell;
constexpr int Groups = Width / 8, Columns = Width / Cell + 1, Words = (Columns + 1) / 2, Nodes = Height / Cell + 1;
typedef uint32_t __attribute__((may_alias)) Word;
typedef StageShadow::Shape Shape;
struct Hole { int y0, y1; const int16_t *x0, *x1; };
struct Kept {
    static constexpr size_t Room = size_t(Height) * Width + size_t(Nodes) * Words * 4;
    uint32_t *strength = nullptr;                              // Room bytes: Height * Width of strengths, then the net
#if OBJECT_UNDER
    uint32_t *light = nullptr;                                 // or, without the strengths (what moves all the time, or has no such room): Light bytes, the net alone
    static constexpr size_t Light = size_t(Nodes) * Words * 4;
#endif
    bool valid = false; const void *back = nullptr;
    uint8_t from[Height], to[Height];                          // the groups of a row whose strengths are known (0 outside)
    uint8_t body0[Height], body1[Height];                      // the groups a body may have touched since
    int power, w0, w1, n0, n1;                                 // the net: how dark it was laid, and which words of which rows were worked out
#if OBJECT_UNDER
    uint32_t *net() const { return light ? light : strength + Height * Width / 4; }
#else
    uint32_t *net() const { return strength + Height * Width / 4; }
#endif
};
static_assert(Kept::Room <= size_t(StageShadow::Width) * Height * 2);   // it lies in the arena's picture, which is free then
struct Net { alignas(4) uint32_t cells[Nodes][Words]; int16_t left[Nodes], right[Nodes]; };
inline Net net;
alignas(4) inline uint32_t farCells[Nodes][Words];             // the outline softened across once more, for a ground further off (Ground)

// Reading a line before writing it brings it into the cache; a write that misses goes out word by word.
GAME_CASE_ARM inline __attribute__((always_inline)) void touch(const void *p) { asm volatile("" : : "r"(*reinterpret_cast<const volatile uint32_t *>(p))); }

GAME_CASE_ARM inline __attribute__((always_inline)) void four(Word *d, const Word *b, uint32_t s) {   // s: a strength a byte
    constexpr uint32_t mask = 0x03E07C1F, solid = 0x80008000; const uint32_t keep = 0x20202020u - s;
    uint32_t p = b[0], q = p >> 16; p &= 0xFFFF; p = (p | p << 16) & mask; q = (q | q << 16) & mask;
    p = (p * (keep & 63)) >> 5 & mask; q = (q * (keep >> 8 & 63)) >> 5 & mask;
    d[0] = ((p | p >> 16) & 0xFFFF) | (q | q >> 16) << 16 | solid;
    p = b[1]; q = p >> 16; p &= 0xFFFF; p = (p | p << 16) & mask; q = (q | q << 16) & mask;
    p = (p * (keep >> 16 & 63)) >> 5 & mask; q = (q * (keep >> 24)) >> 5 & mask;
    d[1] = ((p | p >> 16) & 0xFFFF) | (q | q >> 16) << 16 | solid;
}
GAME_CASE_ARM __attribute__((noinline)) inline void eight(uint16_t *to, const uint16_t *from, uint32_t s, uint32_t t) {
    Word *d = reinterpret_cast<Word *>(to); const Word *b = reinterpret_cast<const Word *>(from);
#if OBJECT_UNDER
    uint32_t w[4]; if (s) four(w, b, s); else { w[0] = b[0]; w[1] = b[1]; }
    if (t) four(w + 2, b + 2, t); else { w[2] = b[2]; w[3] = b[3]; }
    StageRuns::four(d, w[0], w[1], w[2], w[3]); return;        // (a group is half a line: cheaper written at once than read first)
#endif
    touch(d);
    if (s) four(d, b, s); else { d[0] = b[0]; d[1] = b[1]; }
    if (t) four(d + 2, b + 2, t); else { d[2] = b[2]; d[3] = b[3]; }
}
#ifdef STAGE_UNDER_COUNT
inline long asked, bodies, news;
#define STAGE_UNDER_ADD(what) (++what)
#else
#define STAGE_UNDER_ADD(what) ((void)0)
#endif
// The groups of a row, a bit each: [a, b).
GAME_CASE_ARM inline __attribute__((always_inline)) uint32_t bits(int a, int b) { return a < b ? ~0u >> (Groups - b) & ~0u << a : 0; }
GAME_CASE_ARM inline __attribute__((always_inline)) int lowest(uint32_t m) { return 31 - __builtin_clz(m & -m); }
GAME_CASE_ARM inline __attribute__((always_inline)) int beyond(uint32_t m) { return 32 - __builtin_clz(m); }
static_assert(Groups == 32);
// Four rows of dots between two rows of the net.
struct Block {
    uint16_t *d, *e; const uint16_t *b, *c; int backStride; Word *kept; const uint32_t *up, *low;
    uint32_t work[Cell], body[Cell], known[Cell], share[Cell];   // groups to be worked out; to be written whatever comes out; with a known strength; the lower net row's part
    uint32_t strength, rows, groups;                           // out: which rows and which groups were written
};
GAME_CASE_ARM __attribute__((noinline)) inline void dots(Block &o) {
    const uint32_t strength = o.strength; uint32_t rows = 0, written = 0;
    for (uint32_t left = o.work[0] | o.work[1] | o.work[2] | o.work[3]; left; left &= left - 1) {
        const int w = lowest(left); const uint32_t bit = 1u << w;
        // (up * (strength - part) + low * part, in whole words: the borrow of one half goes back in with the other's)
        const uint32_t u0 = o.up[w], u1 = o.up[w + 1], l0 = o.low[w] - u0, l1 = o.low[w + 1] - u1, base0 = u0 * strength, base1 = u1 * strength;
        const bool dark = u0 | l0 | ((u1 | (l1 + u1)) & 0xFFFF);
        for (int row = 0; row < Cell; ++row) {
            if (!(o.work[row] & bit)) continue;
            uint32_t s = 0, t = 0; STAGE_UNDER_ADD(asked);
            if (dark) {                                        // (the same sums as stageShadow.h, stretchOut)
                const StageShadow::Grain &g = StageShadow::Grains[row]; const uint32_t part = o.share[row], v = base0 + l0 * part, next = base1 + l1 * part, even = g.even, odd = g.odd;
                const int v0 = int(v & 0xFFFF), v1 = int(v >> 16), v2 = int(next & 0xFFFF), dx = (v1 - v0) >> 3, ex = (v2 - v1) >> 3;
                const uint32_t a = uint32_t(v0) * 0x10001u + uint32_t(dx) * 0x50001u, b = uint32_t(v1) * 0x10001u + uint32_t(ex) * 0x50001u;
                s = ((a + even) >> 11 & 0x001F001F) | ((a + uint32_t(dx) * 0x20002u + odd) >> 3 & 0x1F001F00);
                t = ((b + even) >> 11 & 0x001F001F) | ((b + uint32_t(ex) * 0x20002u + odd) >> 3 & 0x1F001F00);
            }
#if OBJECT_UNDER
            if (!o.kept) {                                     // (light: a net that has moved is reason enough)
                if (!(s | t) && !((o.body[row] | o.known[row]) & bit)) continue;
                rows |= 1u << row; written |= bit; const int at = row * Width + 8 * w, from = row * o.backStride + 8 * w;
                eight(o.d + at, o.b + from, s, t); if (o.e) eight(o.e + at, o.c + from, s, t);
                continue;
            }
#endif
            Word *const k = o.kept + row * (Width / 4) + 2 * w;
            if (!(o.body[row] & bit)) {
                if (o.known[row] & bit) { if (s == k[0] && t == k[1]) continue; }
                else if (!(s | t)) { k[0] = k[1] = 0; continue; }
                STAGE_UNDER_ADD(news);
            } else STAGE_UNDER_ADD(bodies);
            k[0] = s; k[1] = t; rows |= 1u << row; written |= bit;
            const int at = row * Width + 8 * w, from = row * o.backStride + 8 * w;
            eight(o.d + at, o.b + from, s, t); if (o.e) eight(o.e + at, o.c + from, s, t);
        }
    }
    o.rows = rows; o.groups = written;
}
// Words [w, to) of a row of the net, softened (StageShadow::soften, for this width), beside what they were in the last
// picture. Added to `moved`: the groups beside a point that is another now. `lo`, `hi`: the words that hold anything.
struct Seen { uint32_t moved = 0; int lo = Words, hi = 0; };
GAME_CASE_ARM inline void soften(uint32_t *out, const uint32_t *from, const uint32_t *weight, int rows, int w, int to, uint32_t keep, uint32_t all, Seen &seen) {
    if (w >= to) return;
    uint32_t own = w < Groups ? 1u << w : 0, before = w ? 1u << (w - 1) : 0, moved = seen.moved;
    for (; w < to; ++w, before = own, own <<= 1, keep = ~0u) {
        uint32_t sum = 0; const uint32_t *p = from + w, *k = weight; int n = rows;
        for (; n >= 4; n -= 4, k += 4, p -= 4 * Words) sum += p[0] * k[0] + p[-Words] * k[1] + p[-2 * Words] * k[2] + p[-3 * Words] * k[3];
        for (; n > 0; --n, p -= Words) sum += *p * *k++;
        sum = sum >> 8 & 0x00FF00FF & keep; if (sum) { if (w < seen.lo) seen.lo = w; seen.hi = w + 1; }
        const uint32_t was = out[w], is = (sum ^ was) | (all & (sum | was)); if (!is) continue;
        out[w] = sum; moved |= is & 0xFFFF ? own | before : own;
    }
    seen.moved = moved;
}
GAME_CASE_ARM inline void clear(uint32_t *out, int w, int to, Seen &seen) {   // the same for words that hold nothing now
    for (; w < to; ++w) if (out[w]) { out[w] = 0; seen.moved |= (w < Groups ? 1u << w : 0) | (w ? 1u << (w - 1) : 0); }
}
GAME_CASE_ARM inline void stretch(const StageShadow::Curve &c, uint16_t *cells, int a, int b, int part) {                 // (StageShadow::stretch, likewise)
    int n = std::max(0, (a + c.first + 15) >> 4); const int end = std::min(Columns, (b + c.first + c.count + 15) >> 4);
    int i = 16 * n - a - c.first, k = 16 * n - b - c.first; const int count = c.count; const uint16_t *t = c.across; uint16_t *p = cells + n, *const e = cells + end;
    for (; p < e && k < 0 && i < count; ++p, i += 16, k += 16) *p = uint16_t(*p + (t[i] >> part));
    const int full = 256 >> part;
    if (p < e && k < 0) {                                      // wholly under the body: two nodes a word
        int n = std::min(int(e - p), (15 - k) >> 4); k += 16 * n; const uint32_t both = uint32_t(full) * 0x10001u;
        if (reinterpret_cast<uintptr_t>(p) & 2) { *p = uint16_t(*p + full); ++p; --n; }
        for (; n >= 8; n -= 8, p += 8) { Word *const q = reinterpret_cast<Word *>(p); q[0] += both; q[1] += both; q[2] += both; q[3] += both; }
        for (; n >= 2; n -= 2, p += 2) *reinterpret_cast<Word *>(p) += both;
        if (n > 0) { *p = uint16_t(*p + full); ++p; }
    }
    i = 16 * int(p - cells) - a - c.first;
    for (; p < e; ++p, i += 16, k += 16) *p = uint16_t(*p + ((i < count ? t[i] : 256) >> part) - ((k < count ? t[k] : 256) >> part));
}

// A piece held over the open case has two grounds: the case, near behind it, and the picture beyond the case's upper and lower
// edge, further off. The same light, and one shadow across both; only the distance differs. `y0`..`y1`: the case's rows there;
// `beyond`: the law outside them. Between the last point of the net on the one and the first on the other it passes over.
struct Ground { int y0, y1; StageShadow::Law beyond; };
// The outline softened across for the rows of cells [a, b) of [c0, c1), the rows the casters stand in.
GAME_CASE_ARM __attribute__((noinline)) inline void cast(const StageShadow::Curve &c, uint32_t (*into)[Words], const Shape *casters, int count, int c0, int c1, int a, int b) {
    c0 = std::max(c0, a); c1 = std::min(c1, b); if (c0 >= c1) return;
#if OBJECT_UNDER
    StageRuns::set(reinterpret_cast<StageRuns::Word *>(into[c0]), 0, (c1 - c0) * Words);
#else
    std::memset(into[c0], 0, size_t(c1 - c0) * sizeof(into[0]));
#endif
    for (int i = 0; i < count; ++i) { const Shape &o = casters[i]; for (int k = std::max(c0, o.y0 / Cell); k < c1 && k * Cell < o.y1; ++k) {   // as StageShadow::cast
        uint16_t *cells = reinterpret_cast<uint16_t *>(into[k]); const int y = k * Cell; const int16_t *a = o.x0 + y, *b = o.x1 + y;
        if (y >= o.y0 && y + Cell <= o.y1) {
            const int al = std::min({a[0], a[1], a[2], a[3]}), ah = std::max({a[0], a[1], a[2], a[3]}), bl = std::min({b[0], b[1], b[2], b[3]}), bh = std::max({b[0], b[1], b[2], b[3]});
            if (ah < bl && ah - al <= 5 && bh - bl <= 5) { StageUnder::stretch(c, cells, a[0] + a[1] + a[2] + a[3], b[0] + b[1] + b[2] + b[3], 0); continue; }
        }
        for (int t = 0; t < Cell; ++t) if (y + t >= o.y0 && y + t < o.y1 && a[t] < b[t]) StageUnder::stretch(c, cells, 4 * a[t], 4 * b[t], 2);
    } }
    if (count > 1) for (int k = c0; k < c1; ++k) { uint16_t *v = reinterpret_cast<uint16_t *>(into[k]); for (int i = 0; i < Columns; ++i) if (v[i] > 256) v[i] = 256; }
}
struct Target {
    uint16_t *first, *second; const uint16_t *back0, *back1;   // column 0 of the stage's first row; second and back1: the other field, or none
    int origin;                                                // the screen's column that is column 0 of `cov`
    StageCompose::Covered *cov;                                // what the last picture covered; afterwards, what this one can
    int backStride = Width;                                    // dots from a row of back0 (and back1) to the next
    int clip0 = 0, clip1 = Width;                              // the shadow ends here (multiples of eight)
    const Ground *ground = nullptr;                            // none: `law` holds everywhere
    bool over = false;                                         // what `cov` tells of stays there, under the body (the open case under the card)
    int rowFirst = Height, rowLast = -1, colFirst = Width, colEnd = 0; bool wide = false;   // what is to be sent; wide: something stands outside `cov`
};
GAME_CASE_ARM __attribute__((noinline)) inline void lay(Target &to, const Shape *casters, int count, const StageShadow::Law &law, const Hole *holes, int holeCount, Kept &kept) {
    using StageShadow::curves; if (kept.back != to.back0) { kept.valid = false; kept.back = to.back0; }
    const bool fresh = !kept.valid; uint32_t *const nodes = kept.net(); if (fresh) { std::memset(nodes, 0, size_t(Nodes) * Words * 4); kept.power = kept.w0 = kept.w1 = kept.n0 = kept.n1 = 0; }
    bool any = law.strength > 0; int y0 = Height, y1 = 0; for (int i = 0; i < count; ++i) if (!casters[i].empty()) { y0 = std::min(y0, casters[i].y0); y1 = std::max(y1, casters[i].y1); }
    any = any && y0 < y1; const Ground *const g = any && to.ground && to.ground->y0 < to.ground->y1 ? to.ground : nullptr;
    const int g0 = g ? (g->y0 + Cell - 1) / Cell : 0, g1 = g ? (g->y1 + Cell - 1) / Cell : Nodes; uint32_t paler[StageShadow::MostNodes + 2];   // the points [g0, g1) lie on the near ground
    StageShadow::Curve &f = curves[2], &c = curves[0]; int c0 = 0, c1 = 0, n0 = 1, n1 = 0, w0 = Words, w1 = 0;   // w0..w1: the words of a row of nodes that can hold anything
    if (any) {
        if (!c.known || !StageShadow::sameShape(c.law, law)) StageShadow::shape(c, law);
        if (g && (!f.known || !StageShadow::sameShape(f.law, g->beyond))) StageShadow::shape(f, g->beyond);
        c0 = y0 / Cell; c1 = (y1 + Cell - 1) / Cell; n0 = std::max(1, c0 + c.down0); n1 = std::min(Nodes - 1, c1 - 1 + c.down0 + c.downs);
        if (!g) cast(c, net.cells, casters, count, c0, c1, c0, c1);
        else {                                                 // each ground's own rows of cells, and only those its points ask for
            const int past = c0 + f.down0 + f.downs + (c1 - c0) - 1; n0 = std::max(1, std::min(n0, c0 + f.down0)); n1 = std::min(Nodes - 1, std::max(n1, past));
            cast(c, net.cells, casters, count, c0, c1, g0 - c.down0 - c.downs + 1, g1 - c.down0);
            const int a = g0 - f.down0, b = g1 - f.down0 - f.downs + 1;   // above the case: the rows up to a; below it: from b on
            if (a >= b) cast(f, farCells, casters, count, c0, c1, c0, c1); else { cast(f, farCells, casters, count, c0, c1, c0, a); cast(f, farCells, casters, count, c0, c1, b, c1); }
            const uint32_t part = std::min<uint32_t>(256, uint32_t(g->beyond.strength) * 256 / uint32_t(law.strength));   // (never darker than on the near ground: a point has 16 bits)
            for (int k = 0; k < f.downs; ++k) paler[k] = f.weight[k] * part >> 8;
        }
        for (int i = 0; i < count; ++i) if (!casters[i].empty()) {
            const Shape &o = casters[i]; int l = Width, h = 0; for (int y = o.y0; y < o.y1; ++y) if (o.x0[y] < o.x1[y]) { l = std::min<int>(l, o.x0[y]); h = std::max<int>(h, o.x1[y]); }
            if (l < h) { const int first = g ? std::min(c.first, f.first) : c.first, last = g ? std::max(c.first + c.count, f.first + f.count) : c.first + c.count; w0 = std::min(w0, std::max(0, (4 * l + first) >> 5)); w1 = std::max(w1, std::min(Words, ((4 * h + last + 15) >> 5) + 1)); }
        }
        // What the largest hole hides in the whole of a row of cells: the nodes nobody will ask for.
        for (int k = c0; k < c1; ++k) {
            net.left[k] = Width; net.right[k] = 0; if (!holeCount || k * Cell < holes[0].y0 || (k + 1) * Cell > holes[0].y1) continue;
            const int16_t *a = holes[0].x0 + k * Cell, *b = holes[0].x1 + k * Cell; bool all = true; for (int t = 0; t < Cell; ++t) all = all && a[t] < b[t];
            if (all) { net.left[k] = std::max({a[0], a[1], a[2], a[3]}); net.right[k] = std::min({b[0], b[1], b[2], b[3]}); }
        }
    }
    const int clipL = to.clip0 >> 3, clipR = to.clip1 >> 3;    // (it has faded out at the borders)
    w0 = std::max(w0, clipL); w1 = std::min(w1, to.clip1 < Width ? clipR : Words); if (w0 >= w1 || n0 >= n1) { w0 = w1 = 0; n0 = n1 = 0; }
    const uint32_t strength = any ? uint32_t(law.strength) : 0, all = int(strength) != kept.power ? ~0u : 0;
    Block o; o.strength = strength; o.backStride = to.backStride; for (int t = 0; t < Cell; ++t) o.share[t] = (strength * uint32_t(2 * t + 1)) >> 3;
    Seen up;                                                   // the row of the net above
    // Each row's solid columns, all casters together: above, here and below.
    const auto solid = [&](int y, int &l, int &h) { l = Width; h = 0; if (y < y0 || y >= y1) return; for (int i = 0; i < count; ++i) { const Shape &c = casters[i]; if (y < c.y0 || y >= c.y1) continue; const int a = c.x0[y], b = c.x1[y]; if (a < b) { if (a < l) l = a; if (b > h) h = b; } } };
    int al = Width, ah = 0, hl, hh, bl, bh; solid(0, hl, hh);
    for (int j = 1; j < Nodes; ++j) {                          // the rows of the net below the four rows of dots (j - 1) * 4 on
        Seen low; uint32_t *const row = nodes + j * Words; const bool had = j >= kept.n0 && j < kept.n1;
        if (j >= n0 && j < n1) {
            int hideL = w1, hideR = w1;
            if (j - 1 >= c0 && j < c1) { hideL = ((std::max(net.left[j - 1], net.left[j]) + 7) >> 3) + 1; hideR = std::max<int>(0, std::min(net.right[j - 1], net.right[j])) >> 3; if (hideL >= hideR) hideL = hideR = w1; }
            const bool off = j < g0 || j >= g1; const StageShadow::Curve &u = off ? f : c; const uint32_t *const weight = off ? paler : c.weight;
            const int k0 = std::max(0, j - u.down0 - (c1 - 1)), k1 = std::min(u.downs - 1, j - u.down0 - c0); const uint32_t *from = (off ? farCells : net.cells)[k0 <= k1 ? j - u.down0 - k0 : 0];
            const uint32_t edge = to.clip0 && w0 == clipL ? 0xFFFF0000u : ~0u; const int right = std::max(hideR, w0);
            soften(row, from, weight + k0, k1 + 1 - k0, w0, std::min(hideL, w1), edge, all, low); soften(row, from, weight + k0, k1 + 1 - k0, right, w1, right == w0 ? edge : ~0u, all, low);
            if (had) { clear(row, kept.w0, std::min(kept.w1, w0), low); clear(row, std::max(kept.w0, w1), kept.w1, low); }
        } else if (had) clear(row, kept.w0, kept.w1, low);
        const uint32_t moved = up.moved | low.moved; const int lo = std::min(up.lo, low.lo), hi = std::max(up.hi, low.hi);
        const int ga = lo < hi ? std::max(clipL, lo - 1) : Groups, gb = lo < hi ? std::min(clipR, hi) : 0; const uint32_t shade = bits(ga, gb);
        uint32_t some = 0;
        for (int t = 0; t < Cell; ++t) {
            const int y = (j - 1) * Cell + t; if (y + 1 < Height) solid(y + 1, bl, bh); else bl = Width, bh = 0;
            // Where a body can touch this row: its solid columns here, above and below, and one more.
            const int sl = std::min(hl, std::min(al, bl)), sr = std::max(hh, std::max(ah, bh)); al = hl; ah = hh; hl = bl; hh = bh;
            const int body0 = sl < sr ? std::max(to.clip0, sl - 1) >> 3 : 0, body1 = sl < sr ? std::min(to.clip1, sr + 1 + 7) >> 3 : 0;
            const uint32_t body = bits(body0, body1), covers = shade | body; uint32_t known = 0, was;
            if (!fresh) { known = bits(kept.from[y], kept.to[y]); was = bits(kept.body0[y], kept.body1[y]); }
            else was = to.cov->x0[y] < to.cov->x1[y] ? bits((to.cov->x0[y] + to.origin) >> 3, (to.cov->x1[y] + to.origin + 7) >> 3) : 0;
            kept.body0[y] = uint8_t(body0); kept.body1[y] = uint8_t(body1);
            int l = StageShadow::Width, h = 0;                 // what this picture covers
            if (covers) { const int g0 = lowest(covers) * 8, g1 = beyond(covers) * 8; l = std::clamp(g0 - to.origin, 0, StageShadow::Width); h = std::clamp(g1 - to.origin, 0, StageShadow::Width); if (g0 < to.origin || g1 > to.origin + StageShadow::Width) to.wide = true; }
            if (to.over) { l = std::min<int>(l, to.cov->x0[y]); h = std::max<int>(h, to.cov->x1[y]); }
            to.cov->x0[y] = int16_t(l); to.cov->x1[y] = int16_t(h);
            uint32_t whole = covers | known | was; if (!whole) { kept.from[y] = kept.to[y] = 0; o.work[t] = o.body[t] = 0; continue; }
            const int from = lowest(whole), end = beyond(whole); whole = bits(from, end); kept.from[y] = uint8_t(from); kept.to[y] = uint8_t(end);
            if (fresh) was = whole;
            uint32_t work = was | (moved & whole) | (whole & ~known);
            for (int i = 0; i < holeCount; ++i) if (y >= holes[i].y0 && y < holes[i].y1) { const int a = holes[i].x0[y], b = holes[i].x1[y]; if (a < b) work &= ~bits(std::max(0, (a + 7) >> 3), std::min(Groups, b >> 3)); }
            o.work[t] = work; o.body[t] = was; o.known[t] = known; some |= work;
        }
        const int y = (j - 1) * Cell; o.rows = o.groups = 0;
        if (some) {
            o.d = to.first + y * Width; o.e = to.second ? to.second + y * Width : nullptr; o.b = to.back0 + y * to.backStride; o.c = to.second ? to.back1 + y * to.backStride : nullptr;
#if OBJECT_UNDER
            o.kept = kept.light ? nullptr : reinterpret_cast<Word *>(kept.strength) + y * (Width / 4); o.up = row - Words; o.low = row; dots(o);
#else
            o.kept = reinterpret_cast<Word *>(kept.strength) + y * (Width / 4); o.up = row - Words; o.low = row; dots(o);
#endif
        }
        for (int t = 0; t < Cell; ++t) if (kept.body0[y + t] < kept.body1[y + t]) { o.rows |= 1u << t; o.groups |= bits(kept.body0[y + t], kept.body1[y + t]); }   // the body itself is new
        if (o.rows) { to.rowFirst = std::min(to.rowFirst, y + lowest(o.rows)); to.rowLast = y + beyond(o.rows) - 1; to.colFirst = std::min(to.colFirst, lowest(o.groups) * 8); to.colEnd = std::max(to.colEnd, beyond(o.groups) * 8); }
        up = low;
    }
    kept.power = int(strength); kept.w0 = w0; kept.w1 = w1; kept.n0 = n0; kept.n1 = n1; kept.valid = true;
}
}
