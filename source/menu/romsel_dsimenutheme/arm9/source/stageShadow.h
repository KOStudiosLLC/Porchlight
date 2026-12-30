#pragma once
// THE SHADOW of every object on the top screen: the game case closed, opening
// and open, the Game Card and the manual in hand, the folder, the app plaque,
// the held game's card, and anything added later.
//
// What the owner asked for (2026-12-24): the shadows were "too exact", "fake".
// So the shadow is no longer a bar on an invisible floor (stageGround.h, his
// 2026-09-22 rule, whose floor was seen so flat that every shape became the
// same bar). It falls on the picture BEHIND the object, and it is the object's:
//   SHAPE    its own finished outline, read from the arena after the body is
//            drawn. Nothing describes an object a second time, so the shadow
//            follows every turn, tilt, swing and hop, whatever is drawn.
//   LIGHT    one light for everything (stageLight.h): from the upper right and
//            in front, so a shadow falls to the left and down.
//   HEIGHT   how far the object is in front of what the shadow falls on
//            (Law, below). Near: tight and dark, close to the edge. Lifted: it
//            slides away, spreads and pales. Every number is a continuous
//            function of the pose, so nothing pops.
//   DEPTH    two shadows in one: a close dark one and a wide faint one, as a
//            lamp and a bright room give.
// A piece in hand also throws its shadow on the open case under it (onto()).
//
// HOW. The outline is one run of columns per row (Shape). Its edges are laid,
// already softened, on a coarse net - one node every 4 dots each way - then
// softened down the net, and read back smoothly between the nodes. The net is
// fixed to the screen and the outline's place on it is exact to a fraction of a
// dot, so the shadow moves smoothly, not in steps of the net. Only nodes and
// dots the body does not hide are worked out.
//
// The arena stays what it was: a dot of shadow is Black with its strength in
// alpha, and every composite lays it down as before. Where a body's own edge is
// only partly there (alpha 1..30) the shadow goes UNDER it (join()): a soft
// edge and the shadow behind it meet without a light seam or a dark rim.
#include "stageGround.h"
#include "stageOverhaul.h"
#ifndef NAV_SOFT_SHADOW
#define NAV_SOFT_SHADOW STAGE_OVERHAUL   // 0: the ground shadows of stageGround.h again, exactly as they were
#endif

namespace StageShadow {
using StageGround::Width; using StageGround::Height; using StageGround::Rect; using StageGround::Black;
constexpr int Cell = 4, Columns = Width / Cell + 1, Rows = Height / Cell + 1;   // the net's nodes, the arena's edges included
constexpr int Words = (Columns + 1) / 2;                                       // two nodes to a word

// An outline: the columns [x0, x1) of every row in [y0, y1); x0 >= x1 is an empty row.
struct Shape { int y0, y1; int16_t x0[Height], x1[Height]; void clear() { y0 = Height; y1 = 0; } bool empty() const { return y0 >= y1; } };
// The one being worked on, kept out of the small stack.
inline Shape Outline;

// ---- the law: what height does. Heights in dots Q8, in front of the picture.
constexpr int Rest = 5 * 256;                   // a settled object
constexpr int Touch = 2 * 256;                   // as near as anything on the stage comes to the picture
constexpr int Highest = 30 * 256;               // beyond this nothing changes any more
struct Law {
    int near, wide;                             // how soft the two shadows are (Q8 dots)
    int nearX, nearY, wideX, wideY;             // how far each has slid (Q8 dots)
    int nearPart;                               // the close one's share of the strength (of 256)
    int strength;                               // of 256: the light lost where nothing softens it
};
constexpr bool sameShape(const Law &a, const Law &b) { return a.near == b.near && a.wide == b.wide && a.nearX == b.nearX && a.nearY == b.nearY && a.wideX == b.wideX && a.wideY == b.wideY && a.nearPart == b.nearPart; }
struct Look { int strength, pale, softest; };   // at height 0 (of 256); the height (Q8) at which half of it is left; its widest spread (Q8)
constexpr Look Behind{152, 30 * 256, 2350}, OnCase{198, 60 * 256, 1250};
constexpr Law law(int height, int presence, const Look &look) {
    const int h = height < 0 ? 0 : height > Highest ? Highest : (height + 32) & ~63;   // quarters of a dot
    Law l{};
    l.near = 460 + h * 27 / 100; l.wide = 1000 + h * 34 / 100;
    if (l.wide > look.softest) l.wide = look.softest;
    if (l.near > l.wide) l.near = l.wide;
    l.nearX = -h * 56 / 100; l.nearY = h * 84 / 100;
    l.wideX = -h * 66 / 100; l.wideY = h * 124 / 100;
    l.nearPart = 172;
    l.strength = int(int64_t(look.strength) * look.pale / (look.pale + h) * presence / 4096);
    if (h < Touch) l.strength = l.strength * h / Touch;        // still lying in its place: no gap for a shadow yet
    return l;
}
// The height of a body on the stage: its rest, what lifts it (Q8 object units
// at `scale` Q12), and how much nearer than `restScale` it has come.
constexpr int heightOf(int scale, int restScale, int liftQ8, int restLiftQ8) {
    const int lifted = int(int64_t(liftQ8 - restLiftQ8) * scale * 2 / 4096);
    const int nearer = restScale > 0 && scale > restScale ? int(int64_t(scale - restScale) * 30 * 256 / restScale) : 0;
    const int h = Rest + lifted + nearer;
    return h < Touch ? Touch : h;                              // however hard it lands: dark and tight, never gone
}

// ---- the outline
// Read from the arena inside `r`, where the body has just been drawn on nothing.
GAME_CASE_ARM inline void outlineOf(const uint8_t *alpha, Rect r, Shape &s) {
    typedef uint32_t __attribute__((may_alias)) Word;
    s.clear();
    r.x0 = std::max(0, r.x0) & ~3; r.x1 = (std::min(Width, r.x1) + 3) & ~3; r.y0 = std::max(0, r.y0); r.y1 = std::min(Height, r.y1);
    if (r.empty()) return;
    for (int y = r.y0; y < r.y1; ++y) {
        const uint8_t *row = alpha + y * Width;
        const Word *a = reinterpret_cast<const Word *>(row + r.x0), *b = reinterpret_cast<const Word *>(row + r.x1);
        while (a < b && !*a) ++a;
        if (a == b) { s.x0[y] = Width; s.x1[y] = 0; continue; }
        while (!b[-1]) --b;
        const uint8_t *l = reinterpret_cast<const uint8_t *>(a), *m = reinterpret_cast<const uint8_t *>(b);
        while (!*l) ++l;
        while (!m[-1]) --m;
        s.x0[y] = int16_t(l - row); s.x1[y] = int16_t(m - row);
        if (y < s.y0) s.y0 = y;
        s.y1 = y + 1;
    }
}
// The outline of a box from its corners on the arena (Q8 dots; bit 0, 1 and 2
// of a corner's number: its side, end and face), for a piece that is drawn over
// a picture and so cannot be read back from it.
GAME_CASE_ARM inline void outlineOf(const int (&p)[8][2], Shape &s) {
    constexpr int n = 8;
    s.clear();
    int low = p[0][1], high = p[0][1];
    for (int i = 1; i < n; ++i) { low = std::min(low, p[i][1]); high = std::max(high, p[i][1]); }
    const int y0 = std::max(0, (low + 128) >> 8), y1 = std::min(Height, (high + 128) >> 8);
    if (y0 >= y1) return;
    for (int y = y0; y < y1; ++y) { s.x0[y] = Width; s.x1[y] = 0; }
    // Its outline is made of its own twelve edges, and none of them lies outside it.
    for (int i = 0; i < n; ++i) for (int bit = 1; bit < n; bit <<= 1) {
        if (i & bit) continue;
        const int *a = p[i], *b = p[i | bit]; if (a[1] > b[1]) std::swap(a, b);
        const int from = std::max(y0, (a[1] + 128) >> 8), to = std::min(y1, (b[1] + 128) >> 8);
        if (from >= to) continue;
        const int step = (b[0] - a[0]) * 256 / (b[1] - a[1]);
        int x = a[0] * 256 + step * (from * 256 + 128 - a[1]);
        for (int y = from; y < to; ++y, x += step * 256) {
            const int at = std::clamp((x + 32768) >> 16, 0, Width);
            if (at < s.x0[y]) s.x0[y] = int16_t(at);
            if (at > s.x1[y]) s.x1[y] = int16_t(at);
        }
    }
    s.y0 = y0; s.y1 = y1;
}

// ---- the soft edge: how much of the light an edge has taken, from 1 1/2
// spreads before it to 1 1/2 after (a bell's running sum in 32 steps). Further
// out a bell only leaves dots nobody sees, and each costs as much as a dark one.
inline constexpr uint16_t Bell[18] = {0, 62, 132, 211, 300, 399, 508, 627, 756, 894, 1040, 1195, 1357, 1524, 1696, 1871, 2048, 2048};
constexpr int reach(int spread) { return spread * 3 / 2; }
GAME_CASE_ARM inline int bell(int d, int inverse) {            // d: Q8 dots past the edge; inverse: 32 steps over 3 spreads, Q16
    const int t = 16 * 256 + ((d * inverse) >> 8);             // steps, Q8
    if (t <= 0) return 0;
    if (t >= 32 * 256) return 4096;
    const bool far = t > 16 * 256; const int u = far ? 32 * 256 - t : t, i = u >> 8, v = Bell[i] + ((Bell[i + 1] - Bell[i]) * (u & 255) >> 8);
    return far ? 4096 - v : v;
}
constexpr int MostNodes = 16;                                  // nodes one edge can touch, down
// Everything the shadow needs from its law, kept while the law stays the same
// (the height counts in quarters of a dot, so an idle bob seldom changes it).
struct Curve {
    Law law; bool known;
    int first, count;                                          // across: the table starts `first` quarter dots past the edge
    uint16_t across[384];                                      // the light an edge has taken there, 0..256
    int down0, downs; uint32_t weight[MostNodes + 2];          // down: what a row of cells gives the nodes from down0 on; 255 in all
};
inline Curve curves[3];                                        // behind a body; under a piece in hand; and beyond the open case it is held over (stageUnder.h, Ground)
GAME_CASE_ARM __attribute__((noinline)) inline void shape(Curve &c, const Law &l) {
    c.law = l; c.known = true;
    const int a = 699051 / l.near, b = 699051 / l.wide, pa = l.nearPart, pb = 256 - pa;
    int lo = std::min(l.nearX - reach(l.near), l.wideX - reach(l.wide)), hi = std::max(l.nearX + reach(l.near), l.wideX + reach(l.wide));
    c.first = lo >> 6; c.count = std::min(383, (hi >> 6) + 1 - c.first);
    for (int i = 0, d = c.first * 64; i < c.count; ++i, d += 64) c.across[i] = uint16_t((bell(d - l.nearX, a) * pa + bell(d - l.wideX, b) * pb + 2048) >> 12);
    lo = std::min(l.nearY - reach(l.near), l.wideY - reach(l.wide)); hi = std::max(l.nearY + reach(l.near), l.wideY + reach(l.wide));
    c.down0 = lo >> 10; c.downs = std::min(MostNodes, ((hi + 1023) >> 10) + 1 - c.down0);
    for (int k = 0, last = 0; k < c.downs; ++k) {
        const int d = (c.down0 + k) * 1024, now = k == c.downs - 1 ? 255 : ((bell(d - l.nearY, a) * pa + bell(d - l.wideY, b) * pb) * 255 + (1 << 19)) >> 20;
        c.weight[k] = uint32_t(now - last); last = now;
    }
}

struct Net {
    alignas(4) uint32_t cells[Rows + 1][Words];                // the outline softened across: 0..256 at every node, two nodes a word
    int16_t left[Rows + 1], right[Rows + 1];
    uint8_t hollow[Height];                                    // rows in which the body leaves a gap between its two ends: there it hides nothing (gaps())
};
inline Net net;
typedef uint32_t __attribute__((may_alias)) Word;

// One stretch [a, b) (quarter dots) of the outline onto a row of cells, `part`
// halvings of its weight.
GAME_CASE_ARM inline void stretch(const Curve &c, uint16_t *cells, int a, int b, int part) {
    int n = std::max(0, (a + c.first + 15) >> 4); const int end = std::min(Columns, (b + c.first + c.count + 15) >> 4);
    int i = 16 * n - a - c.first, k = 16 * n - b - c.first; const int count = c.count; const uint16_t *t = c.across;
    uint16_t *p = cells + n, *const e = cells + end;
    for (; p < e && k < 0 && i < count; ++p, i += 16, k += 16) *p = uint16_t(*p + (t[i] >> part));
    const int full = 256 >> part;
    for (; p < e && k < 0; ++p, k += 16) *p = uint16_t(*p + full);
    i = 16 * int(p - cells) - a - c.first;
    for (; p < e; ++p, i += 16, k += 16) *p = uint16_t(*p + ((i < count ? t[i] : 256) >> part) - ((k < count ? t[k] : 256) >> part));
}
// Words [w, to) of one row of nodes: `rows` rows of cells, from `from` upwards, by their weights.
GAME_CASE_ARM inline void soften(uint32_t *out, const uint32_t *from, const uint32_t *weight, int rows, int w, int to) {
    for (; w < to; ++w) {
        uint32_t sum = 0; const uint32_t *p = from + w, *k = weight; int n = rows;
        for (; n >= 4; n -= 4, k += 4, p -= 4 * Words) sum += p[0] * k[0] + p[-Words] * k[1] + p[-2 * Words] * k[2] + p[-3 * Words] * k[3];
        for (; n > 0; --n, p -= Words) sum += *p * *k++;
        out[w] = sum >> 8 & 0x00FF00FF;
    }
}

// Coverage in the arena for a dot of shadow s (1..31) under a body's edge of
// coverage a (1..30): together they hide 1 - (1-a)(1-s) of what is behind, and
// the colour that shows is the body's, thinned by the black under it.
GAME_CASE_ARM inline void join(uint16_t &pixel, uint8_t &alpha, int s) {
    const int a = alpha, whole = std::min(31, 32 - (((32 - a) * (32 - s) + 16) >> 5));
    const uint32_t c = (pixel | uint32_t(pixel) << 16) & 0x03E07C1F, keep = uint32_t(a * 32 / whole), m = (c * keep >> 5) & 0x03E07C1F;
    pixel = uint16_t(0x8000 | m | m >> 16); alpha = uint8_t(whole);
}
// A dot of the picture the shadow falls on, darkened.
GAME_CASE_ARM inline uint16_t darker(uint16_t c, int s) {
    const uint32_t m = (((c | uint32_t(c) << 16) & 0x03E07C1F) * uint32_t(32 - s) >> 5) & 0x03E07C1F;
    return uint16_t(0x8000 | m | m >> 16);
}
// Four dots that already hold something, strengths s (a byte each).
template <bool Onto> GAME_CASE_ARM __attribute__((noinline)) void meet(uint16_t *px, uint8_t *al, uint32_t s) {
    for (int i = 0; i < 4; ++i, s >>= 8) {
        const int v = s & 255, a = al[i];
        if (!v) continue;
        if (!a) { px[i] = Black; al[i] = uint8_t(v); }
        else if (a >= 31) { if (Onto) px[i] = darker(px[i], v); }
        else if (Onto && px[i] == Black) al[i] = uint8_t(std::min(31, 32 - (((32 - a) * (32 - v) + 16) >> 5)));   // a shadow on a shadow
        else join(px[i], al[i], v);
    }
}
// The console has 32 steps of light, so a wide soft edge would end in rings. A
// fixed 4 x 4 grain, as the menu's own shading has (navigationShade.h), rounds
// each dot its own way. It stands still on the screen: a shadow that moves
// slides through it, it never crawls. Dots 0 and 2, then 1 and 3, of each row.
struct Grain { uint32_t even, odd; };
constexpr Grain grain(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return {(a * 128 + 64) | (c * 128 + 64) << 16, (b * 128 + 64) | (d * 128 + 64) << 16}; }
inline constexpr Grain Grains[4] = {grain(0, 8, 2, 10), grain(12, 4, 14, 6), grain(3, 11, 1, 9), grain(15, 7, 13, 5)};

// Four dots of a finished picture, all darkened.
GAME_CASE_ARM inline void darken(uint16_t *px, uint32_t s) {
    px[0] = darker(px[0], int(s & 31)); px[1] = darker(px[1], int(s >> 8 & 31)); px[2] = darker(px[2], int(s >> 16 & 31)); px[3] = darker(px[3], int(s >> 24));
}
// Four dots of strengths s (a byte each) onto what is there, when it is not nothing.
template <bool Onto> GAME_CASE_ARM __attribute__((noinline)) void lay(uint16_t *px, Word *aw, uint32_t s) {
    const uint32_t held = *aw, ink = uint32_t(Black) << 16 | Black;
    if (Onto) {
        const Word *q = reinterpret_cast<const Word *>(px);
        if (q[0] == ink && q[1] == ink) {                      // a shadow on a shadow (no strength here passes 24: never full)
            const uint32_t a = 0x20202020u - held, b = 0x20202020u - s;
            *aw = 0x20202020u - (((a & 63) * (b & 63) + 16) >> 5 | (((a >> 8 & 63) * (b >> 8 & 63) + 16) >> 5) << 8
                               | (((a >> 16 & 63) * (b >> 16 & 63) + 16) >> 5) << 16 | (((a >> 24) * (b >> 24) + 16) >> 5) << 24);
            return;
        }
    } else {
        if (held == 0x1F1F1F1Fu) return;
        const uint32_t solid = held & 0x01010101u;
        if (solid * 31 == held) {                              // the body's own hard edge: only the bare dots
            *aw = held | (s & ~(solid * 255));
            if (!(held & 0xFF)) px[0] = Black;
            if (!(held & 0xFF00)) px[1] = Black;
            if (!(held & 0xFF0000)) px[2] = Black;
            if (!(held & 0xFF000000)) px[3] = Black;
            return;
        }
    }
    meet<Onto>(px, reinterpret_cast<uint8_t *>(aw), s);
}
// Eight dots between the nodes of `v` and the first of `next`: strengths s and
// t, a byte a dot. Two dots are worked out in one sum: a strength takes 16
// bits, 2048 to a step.
GAME_CASE_ARM inline __attribute__((always_inline)) void eight(uint32_t v, uint32_t next, uint32_t even, uint32_t odd, uint32_t &s, uint32_t &t) {
    const int v0 = int(v & 0xFFFF), v1 = int(v >> 16), v2 = int(next & 0xFFFF), d = (v1 - v0) >> 3, e = (v2 - v1) >> 3;
    const uint32_t a = uint32_t(v0) * 0x10001u + uint32_t(d) * 0x50001u, b = uint32_t(v1) * 0x10001u + uint32_t(e) * 0x50001u;
    s = ((a + even) >> 11 & 0x001F001F) | ((a + uint32_t(d) * 0x20002u + odd) >> 3 & 0x1F001F00);
    t = ((b + even) >> 11 & 0x001F001F) | ((b + uint32_t(e) * 0x20002u + odd) >> 3 & 0x1F001F00);
}
// One row, words [w, to) of the net (eight dots each), between the rows of
// nodes `up` and `low`, which count wa and wb. `first` and `last`: the words
// that got any shadow. Behind a body, whose dots inside its edge are [in, out):
// nothing there, or a body that is still see-through would show pieces of it.
// `gap`: that row's alpha, if it has a gap: its open dots do get shadow.
GAME_CASE_ARM inline __attribute__((noinline)) void outside(int x, int in, int out, uint32_t &s, uint32_t &t, const uint8_t *gap) {
    // Both at once, a word each: the bytes before a column of the word, and those the gap's row has filled.
    const auto before = [](int n) { return n <= 0 ? 0u : n >= 4 ? ~0u : (1u << 8 * n) - 1; };
    const auto filled = [](uint32_t a) { return ((((a & 0x7F7F7F7Fu) + 0x7F7F7F7Fu) | a) >> 7 & 0x01010101u) * 255; };
    uint32_t p = before(out - x) & ~before(in - x), q = before(out - x - 4) & ~before(in - x - 4);
    if (gap) { const Word *const a = reinterpret_cast<const Word *>(gap + x); p &= filled(a[0]); q &= filled(a[1]); }
    s &= ~p; t &= ~q;
}
template <bool Onto>
GAME_CASE_ARM inline __attribute__((always_inline)) void stretchOut(const uint32_t *up, const uint32_t *low, uint32_t wa, uint32_t wb, const Grain &grains, uint16_t *px, uint8_t *al, int w, int to, int &first, int &last, int in, int out, bool gap) {
    if (w >= to) return;
    const uint32_t even = grains.even, odd = grains.odd, ink = uint32_t(Black) << 16 | Black;
    uint32_t v = up[w] * wa + low[w] * wb;
    do {
        const uint32_t next = up[w + 1] * wa + low[w + 1] * wb;
        if (v | (next & 0xFFFF)) {
            uint32_t s, t; eight(v, next, even, odd, s, t);
            if (!Onto && (w == in >> 3 || w == out >> 3 || gap)) outside(8 * w, in, out, s, t, gap ? al : nullptr);
            if (s | t) {
                if (w < first) first = w;
                if (w > last) last = w;
                Word *aw = reinterpret_cast<Word *>(al) + 2 * w;
                uint16_t *p = px + 8 * w; Word *q = reinterpret_cast<Word *>(p);
                const uint32_t h0 = aw[0], h1 = aw[1];
                if (!(h0 | h1)) { aw[0] = s; aw[1] = t; q[0] = ink; q[1] = ink; q[2] = ink; q[3] = ink; }
                else {
                    if (s) { if (!h0) { aw[0] = s; q[0] = ink; q[1] = ink; } else if (Onto && h0 == 0x1F1F1F1Fu) darken(p, s); else lay<Onto>(p, aw, s); }
                    if (t) { if (!h1) { aw[1] = t; q[2] = ink; q[3] = ink; } else if (Onto && h1 == 0x1F1F1F1Fu) darken(p + 4, t); else lay<Onto>(p + 4, aw + 1, t); }
                }
            }
        }
        v = next;
    } while (++w < to);
}

// ---- the shadow of one outline, a row at a time, from the top down
// begin() softens the outline across; the rows follow in their order. The body
// covers its columns of `s`, and what it covers in whole groups of eight dots is
// neither worked out nor given: so a body with smooth edges hands in, for every
// row, from where to where it is wholly solid, and lays its soft dots over the
// darkened picture (a level edge is a whole row of them). Onto: under a piece in hand. It is small enough
// for the stack, where memory is fast; one at a time, for they share `net`.
template <bool Onto> struct Falling {
    static constexpr int Rim = Onto ? 2 : 1;                   // the body's outermost dot can be a soft one, and has shadow under it; a piece in hand is drawn later, its outline is only near enough
    uint32_t node[2][Words];                                   // 0..255 at every node: the row above the dots being drawn and the one below, row j in node[j & 1]
    Shape *s; const Curve *c; uint32_t strength; int c0, c1, y0, y1, n0, n1, j, ga, gb;
    // False: there is no shadow. Otherwise it lies in the rows [top(), bottom()).
    GAME_CASE_ARM __attribute__((noinline)) bool begin(Shape &outline, const Law &l) {
        s = &outline; n0 = 1; n1 = 0; j = 0;
        if (s->empty() || l.strength <= 0) return false;
        Curve &k = curves[Onto]; if (!k.known || !sameShape(k.law, l)) shape(k, l);
        c = &k; strength = uint32_t(l.strength); y0 = s->y0; y1 = s->y1; c0 = y0 / Cell; c1 = (y1 + Cell - 1) / Cell;
        // The outline onto the net, four rows of dots to a row of cells. Where the
        // four are nearly the same stretch, their middle stands for them all.
        std::memset(net.cells[c0], 0, size_t(c1 - c0) * sizeof(net.cells[0]));
        for (int k = c0; k < c1; ++k) {
            uint16_t *cells = reinterpret_cast<uint16_t *>(net.cells[k]);
            const int y = k * Cell; const int16_t *a = s->x0 + y, *b = s->x1 + y;
            net.left[k] = Width; net.right[k] = 0;             // the body hides the dots [left, right) in the whole row of cells
            if (y >= y0 && y + Cell <= y1) {
                const int al = std::min({a[0], a[1], a[2], a[3]}), ah = std::max({a[0], a[1], a[2], a[3]}), bl = std::min({b[0], b[1], b[2], b[3]}), bh = std::max({b[0], b[1], b[2], b[3]});
                const uint8_t *const h = net.hollow + y;
                if (ah < bl) { if (!(h[0] | h[1] | h[2] | h[3])) { net.left[k] = int16_t(ah); net.right[k] = int16_t(bl); } if (ah - al <= 5 && bh - bl <= 5) { stretch(*c, cells, a[0] + a[1] + a[2] + a[3], b[0] + b[1] + b[2] + b[3], 0); continue; } }
            }
            for (int t = 0; t < Cell; ++t) if (y + t >= y0 && y + t < y1 && a[t] < b[t]) stretch(*c, cells, 4 * a[t], 4 * b[t], 2);
        }
        n0 = std::max(1, c0 + c->down0); n1 = std::min(Rows - 1, c1 - 1 + c->down0 + c->downs);   // (at the arena's edges the shadow has ended)
        j = n0 - 1; for (int w = 0; w < Words; ++w) node[j & 1][w] = 0;
        return n0 <= n1;
    }
    int top() const { return (n0 - 1) * Cell; }
    int bottom() const { return n1 * Cell; }
    // The row of nodes `at`, the one after the last. What the body hides both above
    // and below a node is never read, so not worked out. Then words [ga, gb) are
    // where the four rows of dots above it can hold anything: false, nowhere.
    GAME_CASE_ARM bool step(int at) {
        uint32_t *const up = node[(at - 1) & 1], *const low = node[at & 1]; j = at;
        if (at == n1) for (int w = 0; w < Words; ++w) low[w] = 0;
        else {
            int hideL = Words, hideR = Words;
            if (at - 1 >= c0 && at < c1) {
                const int L = std::max(net.left[at - 1], net.left[at]), R = std::min(net.right[at - 1], net.right[at]);
                hideL = ((L + Rim + 7) >> 3) + 1; hideR = std::max(0, R - Rim) >> 3;
                if (hideL >= hideR) hideL = hideR = Words;
            }
            const int k0 = std::max(0, at - c->down0 - (c1 - 1)), k1 = std::min(c->downs - 1, at - c->down0 - c0);
            const uint32_t *from = net.cells[at - c->down0 - k0];
            soften(low, from, c->weight + k0, k1 + 1 - k0, 0, hideL);
            for (int w = hideL; w < hideR; ++w) low[w] = 0;
            soften(low, from, c->weight + k0, k1 + 1 - k0, hideR, Words);
            low[0] &= 0x00FF0000; low[Words - 1] &= 0xFFFF0000;   // the arena's left and right
        }
        int wa = 0, wb = Words;
        while (wa < wb && !(up[wa] | low[wa])) ++wa;
        while (wb > wa && !(up[wb - 1] | low[wb - 1])) --wb;
        ga = std::max(0, wa - 1); gb = std::min((Columns - 1) / 2, wb);
        return wa < wb;
    }
    // Row y lies between the nodes' rows: how much each of them counts, and the
    // words [gl, gr) the body hides. A row without a body gets an empty one in `s`.
    GAME_CASE_ARM inline __attribute__((always_inline)) void row(int y, uint32_t &a, uint32_t &b, int &gl, int &gr) {
        b = (strength * uint32_t(2 * (y & 3) + 1)) >> 3; a = strength - b; gl = gr = gb;
        if (y >= y0 && y < y1 && s->x0[y] < s->x1[y]) { if (net.hollow[y]) return; gl = std::min(gb, (s->x0[y] + Rim + 7) >> 3); gr = std::max({ga, gl, std::max(0, s->x1[y] - Rim) >> 3}); }
        else { s->x0[y] = Width; s->x1[y] = 0; }
    }
    // The row's covered columns in `s`, once words first..last have shadow.
    GAME_CASE_ARM inline __attribute__((always_inline)) void covers(int y, int first, int last) {
        if (first * 8 < s->x0[y]) s->x0[y] = int16_t(first * 8);
        if (last * 8 + 8 > s->x1[y]) s->x1[y] = int16_t(last * 8 + 8);
    }
    // Row y of [top(), bottom()), each once and in order: its strengths, 0..31 a
    // byte, four dots to a word, into `out` (the arena's width, all zero before).
    // Words nothing falls on, or the body hides, are not written. `s` then holds
    // the row's covered columns, body and shadow together. False: none here.
    GAME_CASE_ARM bool open(int y, uint32_t *out) {
        const int at = (y >> 2) + 1; if (at != j) step(at);
        uint32_t a, b; int gl, gr; row(y, a, b, gl, gr);
        const uint32_t *const up = node[(at - 1) & 1], *const low = node[at & 1], even = Grains[y & 3].even, odd = Grains[y & 3].odd;
        int first = Words, last = -1;
        for (int w = ga, to = gl, part = 0; part < 2; ++part, w = gr, to = gb) {
            if (w >= to) continue;
            uint32_t v = up[w] * a + low[w] * b;
            do {
                const uint32_t next = up[w + 1] * a + low[w + 1] * b;
                if (v | (next & 0xFFFF)) {
                    uint32_t p, q; eight(v, next, even, odd, p, q);
                    if (p | q) { if (w < first) first = w; last = w; out[2 * w] = p; out[2 * w + 1] = q; }
                }
                v = next;
            } while (++w < to);
        }
        if (last < 0) return false;
        covers(y, first, last); return true;
    }
};

// The shadow of `s`, by the law `l`, into the arena. Behind the body (Onto
// false): the arena holds the finished body and nothing else, and only what it
// leaves open is written. Onto a picture (Onto true): the arena holds what the
// shadow falls on, and the body is drawn over it afterwards. Returns the
// rectangle it can have written. Afterwards `s` holds every row's covered
// columns, body and shadow together, so nobody has to search for them.
template <bool Onto>
GAME_CASE_ARM __attribute__((noinline)) Rect cast(Shape &s, const Law &l, uint16_t *pixels, uint8_t *alpha) {
    Rect r; Falling<Onto> f; if (!f.begin(s, l)) return r;
    int firstX = Words, lastX = -1, firstY = Height, lastY = -1;
    for (int j = f.n0; j <= f.n1; ++j) {
        if (!f.step(j)) continue;
        for (int y = (j - 1) * Cell; y < j * Cell; ++y) {
            uint32_t a, b; int gl, gr, first = Words, last = -1; f.row(y, a, b, gl, gr); const int in = s.x0[y] + f.Rim, out = s.x1[y] - f.Rim;
            for (int g = f.ga, to = gl, part = 0; part < 2; ++part, g = gr, to = f.gb)
                stretchOut<Onto>(f.node[(j - 1) & 1], f.node[j & 1], a, b, Grains[y & 3], pixels + y * Width, alpha + y * Width, g, to, first, last, in, out, !Onto && net.hollow[y]);
            if (last < 0) continue;
            firstX = std::min(firstX, first); lastX = std::max(lastX, last); firstY = std::min(firstY, y); lastY = y;
            f.covers(y, first, last);
        }
    }
    if (lastX >= 0) { r.x0 = firstX * 8; r.x1 = lastX * 8 + 8; r.y0 = firstY; r.y1 = lastY + 1; s.y0 = std::min(s.y0, firstY); s.y1 = std::max(s.y1, lastY + 1); }
    return r;
}
// The open case: where the lid ends above or below the tray, their edges run
// apart for a row or a few, with the picture between them. Those rows of `s`
// are marked. They lie next to where the outline steps in by more than an edge
// does, or ends; nothing else is looked at.
GAME_CASE_ARM inline bool gaps(const uint8_t *alpha, const Shape &s) {
    constexpr int Step = 8, Near = 3, Most = 8;                // dots; rows looked at beside a step, and at most, while there are gaps
    bool any = false;
    for (int down = 0; down < 2; ++down) for (int y = s.y0; y < s.y1; ++y) {
        const int out = down ? y + 1 : y - 1;                  // the row further out
        if (out >= s.y0 && out < s.y1 && s.x0[out] - s.x0[y] < Step && s.x1[y] - s.x1[out] < Step) continue;
        for (int k = 0, found = 0; k < Most && (k < Near || found); ++k) {
            const int at = down ? y - k : y + k; if (at < s.y0 || at >= s.y1) break;
            const uint8_t *const row = alpha + at * Width; found = 0;
            for (const Word *a = reinterpret_cast<const Word *>(row + ((s.x0[at] + 3) & ~3)), *const b = reinterpret_cast<const Word *>(row + (std::max<int>(0, s.x1[at]) & ~3)); a < b; ++a)
                if ((*a - 0x01010101u) & ~*a & 0x80808080u) { found = 1; break; }   // an open dot
            if (found) { net.hollow[at] = 1; any = true; }
        }
    }
    return any;
}
// Behind a finished body that lies inside `body`. Outline is then the covered
// columns of every row in [y0, y1) of the arena.
// `solid`: what a dot of its inside has just now (31, or less while it fades). A thinner one is its edge, and all of those up to the first solid one have shadow under them, as in objectUnder.h. 0: only the outermost.
GAME_CASE_ARM inline Rect behind(Rect body, const Law &l, uint16_t *pixels, uint8_t *alpha, int solid = 0) {
    outlineOf(alpha, body, Outline);
    if (solid) for (int y = Outline.y0; y < Outline.y1; ++y) {
        int a = Outline.x0[y], b = Outline.x1[y]; const uint8_t *const row = alpha + y * Width; if (a >= b) continue;
        while (a < b && row[a] < solid) ++a;
        while (b > a && row[b - 1] < solid) --b;
        if (a == b) { Outline.x0[y] = Width; Outline.x1[y] = 0; } else { Outline.x0[y] = int16_t(std::max<int>(Outline.x0[y], a - 1)); Outline.x1[y] = int16_t(std::min<int>(Outline.x1[y], b + 1)); }
    }
    if (l.strength <= 0 || !gaps(alpha, Outline)) return cast<false>(Outline, l, pixels, alpha);
    Shape &s = Outline; const int y0 = s.y0, y1 = s.y1; const Rect r = cast<false>(s, l, pixels, alpha);
    std::memset(net.hollow + y0, 0, size_t(y1 - y0)); return r;
}
}
