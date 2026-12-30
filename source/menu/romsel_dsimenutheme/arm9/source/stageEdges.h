#pragma once
// Smooth edges for every object on the top screen.
//
// The raster asks one question per pixel - is its centre inside the face? - so an edge steps from row to row, and steps
// again from picture to picture as the object turns. Asking it several times a pixel would cost the whole face again.
// But only the pixels an edge passes through are wrong, and where the edge passes is known exactly (1/256 px): so the
// faces are drawn as they always were, and then each edge is walked once, a row at a time (a column at a time when it
// lies flat), and the ONE pixel it cuts on that row is given its true share of both sides:
//   - outline (nothing on the other side): the pixel holds the object's own colour and its share is its coverage, 1..31
//     in the arena's alpha plane, which the composite already lays over whatever is behind (StageCompose::over);
//   - an edge between two faces, or in front of something drawn before: the two colours mixed by their shares.
// The work goes with the length of the edges, not the area of the faces.
#include "gameCaseRaster.h"

#ifndef STAGE_SMOOTH_EDGES
#define STAGE_SMOOTH_EDGES STAGE_OVERHAUL   // 0: the stepped edges, as before
#endif
namespace StageEdges {
using GameCaseRaster::Point; using GameCaseRaster::Width; using GameCaseRaster::Height;
#if defined(__arm__)
#define STAGE_EDGE_CODE __attribute__((target("arm"), noinline))
#else
#define STAGE_EDGE_CODE
#endif
#ifdef STAGE_EDGES_SWITCH
inline bool on = true;       // the lab's own switch
inline long twice = 0;       // and its count: how often an edge adds a colour to a dot that has it already (a bright or dark speck)
#else
constexpr bool on = STAGE_SMOOTH_EDGES;
#endif
// The colour of a pixel when `share`/256 of it turns from `from` into `to`. Adding shares, not mixing neighbours, is what
// keeps a strip thinner than a pixel right: each edge that cuts the pixel adds its own part, in any order.
GAME_CASE_ARM inline uint16_t turnInto(uint16_t p, uint16_t to, uint16_t from, int share) {
    if (p == from) {   // nearly always: the only edge here. The three channels at once.
        constexpr uint32_t lanes = 0x03E07C1F;
        const uint32_t s = uint32_t(share + 4) >> 3, a = (to | uint32_t(to) << 16) & lanes, b = (from | uint32_t(from) << 16) & lanes;
        const uint32_t m = (a * s + b * (32 - s) + 0x02004010u) >> 5 & lanes;
        return uint16_t(0x8000 | m | m >> 16);
    }
    // It has that colour already, or all but (another edge turned it): nothing of `from` is left in it to turn.
    if (unsigned((p & 31) - (to & 31) + 1) < 3 && unsigned((p >> 5 & 31) - (to >> 5 & 31) + 1) < 3 && unsigned((p >> 10 & 31) - (to >> 10 & 31) + 1) < 3) return p;
#ifdef STAGE_EDGES_SWITCH
    { int off = 0, way = 0; for (int at : {0, 5, 10}) { off = std::max(off, std::abs(int(p >> at & 31) - int(to >> at & 31))); way = std::max(way, std::abs(int(to >> at & 31) - int(from >> at & 31))); }
      if (off <= 1 && way > 5 && share >= 32) ++twice; }
#endif
    auto part = [=](int at) {
        const int v = int(p >> at & 31) + ((share * (int(to >> at & 31) - int(from >> at & 31)) + 128) >> 8);
        return v < 0 ? 0 : v > 31 ? 31 : v;
    };
    return uint16_t(0x8000 | part(0) | part(5) << 5 | part(10) << 10);
}
// Two colours one step apart or less in every channel: no eye tells where one ends.
inline bool alike(int a, int b) { return unsigned((a & 31) - (b & 31) + 1) < 3 && unsigned((a >> 5 & 31) - (b >> 5 & 31) + 1) < 3 && unsigned((a >> 10 & 31) - (b >> 10 & 31) + 1) < 3; }
constexpr int Picture = -1;   // a face with a picture: its colour at the edge is what stands there
constexpr int Outline = -2;   // as `next`: nothing of this object meets the face there

// The face an edge belongs to, as the depth buffer holds it: its depth at any pixel, and the range its corners span.
struct Plane { int ax, ay, depth, dx, dy, low, high; };
GAME_CASE_ARM inline bool planeOf(const Point &a, const Point &b, const Point &c, Plane &p) {
    const int64_t bx = b.x - a.x, by = b.y - a.y, cx = c.x - a.x, cy = c.y - a.y, area = bx * cy - by * cx;
    if (!area) return false;
    const GameCaseRaster::Divisor byArea(area);
    p.ax = a.x; p.ay = a.y; p.depth = a.depth;
    p.dx = int(byArea(((int64_t(b.depth) - a.depth) * cy - (int64_t(c.depth) - a.depth) * by) * 65536));   // Q8 per whole pixel, as the raster's
    p.dy = int(byArea((bx * (int64_t(c.depth) - a.depth) - cx * (int64_t(b.depth) - a.depth)) * 65536));
    p.low = std::min({a.depth, b.depth, c.depth}); p.high = std::max({a.depth, b.depth, c.depth});
    return true;
}

// One edge on its way: where it cuts the row (or column) it has reached.
struct Walker {
    int at, slope, first, last;       // Q16 px across, and its step a row; the rows [first, last)
    int in, own, next;                // which way the face lies; the two colours
    const Plane *plane;               // the face in the depth buffer, or null: nothing can stand in front
};
struct Arena { static constexpr int Stride = Width; uint16_t *pixels; uint8_t *alpha; const uint16_t *depth; };   // Stride: the picture's; coverage and depth are Width wide
// The edge a to b of a front face, with the face on its right hand (as every face here is wound). `own`: the face's
// colour; `next`: that of the front face that meets it there, or Outline. False: it crosses no pixel centre's row.
GAME_CASE_ARM inline bool start(const Point &a, const Point &b, int own, int next, const Plane *plane, Walker &w, bool &steep) {
    const int dx = b.x - a.x, dy = b.y - a.y;
    if (!dx && !dy) return false;
    steep = std::abs(dy) >= std::abs(dx);
    const int al = steep ? dy : dx, ac = steep ? dx : dy;
    const Point &s = al > 0 ? a : b, &e = al > 0 ? b : a;
    const int s0 = steep ? s.y : s.x, e0 = steep ? e.y : e.x, c0 = steep ? s.x : s.y;
    w.first = std::max(0, (s0 + 127) >> 8); w.last = std::min(steep ? Height : Width, (e0 + 127) >> 8);
    if (w.first >= w.last) return false;
    w.slope = int(GameCaseRaster::divide(int64_t(al > 0 ? ac : -ac) * 65536, al > 0 ? al : -al));
    w.at = int(int64_t(c0) * 256 + int64_t(w.slope) * (w.first * 256 + 128 - s0) / 256);
    w.in = steep ? (dy < 0 ? 1 : -1) : (dx > 0 ? 1 : -1);   // steep and going up: the face is on the right; flat and going right: below
    w.own = own; w.next = next; w.plane = plane;
    return true;
}
// The pixel the edge cuts at step n. `ground`, `base`: the picture's and the coverage's index of the row's (column's)
// first pixel; `along`, `across`: from one pixel to the next over the edge, in each.
template <bool Steep, bool Deep, class To>
GAME_CASE_ARM inline __attribute__((always_inline)) void step(const Walker &w, int n, int at, int ground, int base, const To &to) {
    constexpr int along = Steep ? 1 : To::Stride, across = Steep ? 1 : Width, end = Steep ? Width : Height;
    const int c = at >> 16, f = (at >> 8) & 255, in = w.in;
    const int cover = in > 0 ? 256 - f : f;            // the face's share of pixel c, in 256ths
    bool centre = in > 0 ? (at & 0xFFFF) <= 0x8000 : (at & 0xFFFF) > 0x8000;   // the raster's own rule: did it draw pixel c?
    // A picture's moulded ring is no face: the raster tells it by the picture's texels (triangle()), and this line, one texel
    // in from the edge, passes up to a sixteenth of a pixel beside. There the dot itself says which of the two it is.
    const bool ring = w.own == Picture && w.next >= 0 && unsigned(f - 104) < 48;
    if (ring || f == 127 || f == 128) {   // the edge through the dot's very middle: too close to call from here, so see what the fill did
        if (unsigned(c) >= unsigned(end)) return;
        const int alphaThere = to.alpha[base + c * across]; const uint16_t there = to.pixels[ground + c * along];
        if (w.next == Outline) {   // over nothing: is there anything? Over a face drawn before: is it this one's colour?
            const int o = c - in; const bool over = unsigned(o) < unsigned(end) && to.alpha[base + o * across] == 31 && w.own != Picture;
            if (alphaThere == 31 || !alphaThere) centre = alphaThere == 31 && (!over || there == uint16_t(w.own));
        }
        else if (w.own != Picture && there == uint16_t(w.own)) centre = true;
        else if (w.next != Picture) { if (there == uint16_t(w.next)) centre = false; else if (w.own == Picture) centre = true; }
        else if (w.own != Picture) centre = false;   // not this face's one colour: the picture beside it was drawn there
    }
    const int inside = centre ? c : c + in, outside = inside - in;
    if (unsigned(inside) >= unsigned(end) || unsigned(outside) >= unsigned(end)) return;
    const int pi = base + inside * across, po = base + outside * across;
    if constexpr (Deep) {   // something in front of this edge here?
        const Plane &p = *w.plane;
        const int ix = Steep ? inside : n, iy = Steep ? n : inside;
        int want = p.depth + int((int64_t(p.dx) * (ix * 256 + 128 - p.ax) + int64_t(p.dy) * (iy * 256 + 128 - p.ay)) >> 16);
        want = std::clamp(want, p.low, p.high) + 14;
        if (to.depth[pi] > want || to.depth[po] > want) return;
    }
    uint16_t &pin = to.pixels[ground + inside * along], &pout = to.pixels[ground + outside * along]; uint8_t *const al = to.alpha;
    if (w.next != Outline) {
        const int pc = centre ? pi : po;
        if (!al[pc]) return;
        // A picture's colour is read from the dot across the edge: where no face drew that dot, an earlier picture's stands there.
        if ((centre ? w.next : w.own) == Picture && !al[centre ? po : pi]) return;
        const uint16_t mine = w.own == Picture ? pin : uint16_t(w.own), theirs = w.next == Picture ? pout : uint16_t(w.next);
        if (centre) pin = turnInto(pin, theirs, mine, 256 - cover); else pout = turnInto(pout, mine, theirs, cover);
        return;
    }
    const int ao = al[po];
    if (!al[pi]) return;
    const uint16_t mine = w.own == Picture ? pin : uint16_t(w.own);
    if (ao == 31) {
        const uint16_t was = pout;
        if (centre) pin = turnInto(pin, was, mine, 256 - cover); else pout = turnInto(was, mine, was, cover);
    } else if (centre) {
        al[pi] = uint8_t(std::max(1, int(al[pi]) - (((256 - cover) * (31 - ao) + 128) >> 8)));
    } else {
        // The same colour beside it is the same surface going on (an edge met by two shorter ones): the shares add up.
        const int k = std::min(31, ao + (((ao && pout == mine ? 31 : 31 - ao) * cover + 128) >> 8));
        if (k <= ao) return;
        pout = mine; al[po] = uint8_t(k);
    }
}
template <bool Steep, bool Deep>
STAGE_EDGE_CODE void one(const Walker &w, const Arena &to) {
    int at = w.at, base = w.first * (Steep ? Width : 1);
    for (int n = w.first; n < w.last; ++n, base += Steep ? Width : 1, at += w.slope) step<Steep, Deep>(w, n, at, base, base, to);
}
// Edges given in the order they are to be laid down. The flat ones go along their row at once. The steep ones are kept
// and go down together, a row at a time: their pixels lie side by side, and a row's few cache lines are read once.
struct Walk {
    static constexpr int Max = 48;
    Arena to; Walker steep[Max]; int count = 0;
    GAME_CASE_ARM Walk(uint16_t *pixels, uint8_t *alpha, const uint16_t *depth) : to{pixels, alpha, depth} {}
    GAME_CASE_ARM ~Walk() { down(); }
    GAME_CASE_ARM void add(const Point &a, const Point &b, int own, int next, const Plane *plane) {
        Walker w; bool isSteep;
        if (!start(a, b, own, next, plane, w, isSteep)) return;
        if (isSteep) { if (count == Max) down(); steep[count++] = w; }
        else if (to.depth) one<false, true>(w, to); else one<false, false>(w, to);
    }
    GAME_CASE_ARM void down() { if (count) { if (to.depth) rows<true>(); else rows<false>(); } count = 0; }
    template <bool Deep> STAGE_EDGE_CODE void rows() {
        if (count == 1) { one<true, Deep>(steep[0], to); return; }
        int y = Height, end = 0;
        for (int i = 0; i < count; ++i) { y = std::min(y, steep[i].first); end = std::max(end, steep[i].last); }
        for (int base = y * Width; y < end; ++y, base += Width)
            for (Walker *w = steep; w < steep + count; ++w) {
                if (y < w->first || y >= w->last) continue;
                step<true, Deep>(*w, y, w->at, base, base, to); w->at += w->slope;
            }
    }
};
// Which edges two faces share: an edge met a second time, end for end. 4 KB, for the busiest scene (the open case).
struct Meeting {
    static constexpr int Size = 2048;                                              // the closed case has forty edges: it clears and asks a small part of the table
    static int bits(int faces) { int b = 7; while (b < 11 && (1 << b) < faces * 16) ++b; return b; }   // at least four places an edge
    struct Table { uint16_t slot[Size]; };
    static Table &table() { static Table t; return t; }
    static unsigned hash(const Point &a, const Point &b, int bits = 11) {   // the same for both directions
        const unsigned x = unsigned(a.x) + unsigned(b.x), y = unsigned(a.y) + unsigned(b.y);
        return (x * 0x9E3779B1u ^ y * 0x85EBCA6Bu) >> (32 - bits);
    }
};
}
