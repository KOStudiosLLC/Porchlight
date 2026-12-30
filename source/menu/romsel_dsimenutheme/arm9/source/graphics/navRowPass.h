// The row passes under the frame. The frame of the selected tile stands in the middle and never opens: it has a tile of its
// own under it that stays where it is, and the row's tiles go in on one side of it and come out on the other. Each picture
// stays on its tile all the way, over that standing tile and under the frame. While an arrow is held the pictures do not
// travel through the frame: it shows the one that is nearest and changes over at the half, like a counter.
// One number moves: the row's place in dots, 58 a tile (titleboxXpos). It starts softly, brakes evenly, never crawls, never
// passes its goal, and can be sent anywhere at any moment. No game, folder or theme is known here.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <algorithm>
// THE SWITCH. 0: the open frame over the moving row, as before.
#define NAV_ROW_PASS 1
struct NavRowPass {
    static constexpr int Tile = 58, Side = 7, One = 256;        // dots from tile to tile, more of them beside the selected one, Q8
    static constexpr int Start = 2284, Turn = 4568;             // Q8 dots a picture: the most it gets faster, the most it slows down
    static constexpr int Fast = 5254;                           // the fastest: about twenty dots a picture
    static constexpr int Run = Tile * One / 6 + 1, RunStart = 768;   // held: a tile every six pictures, the arrows' own repeat
    static constexpr int Jump = 5 * Tile * One;                 // a longer way (L or R to the end of the row) is this way made larger: speed and pull grow with it, the time does not
    static constexpr int Every = 6;                             // held: the pictures from one repeat to the next. The row is over a tile when the next one comes, and goes on evenly
    static constexpr int Give = 14 * One;                       // held: from here on the row waits for a repeat that is late, slower and slower
    static constexpr int Early = 35 * One;                      // a step: the next tile is the chosen one from here on
    int x = 0, v = 0;                                           // Q8
    int wide = One;                                             // Q8: how much larger than Jump the way under way is
    int sent = 0;                                               // the goal of the last picture
    int since = 0;                                              // held: pictures since it changed
    int px = -0x7fffffff;                                       // the whole dots it wrote last: anything else is a new start
    bool counting = false;
    int named = -1;                                             // held: the tile whose name and box are shown (navStepTogether.h). -1: the nearest
    static uint32_t root(uint32_t n) {                          // whole square root, for the interrupt: no shared chip
        uint32_t r = 0, b = 1u << 30;
        while (b > n) b >>= 2;
        for (; b; b >>= 2) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; }
        return r;
    }
    static int dots(int q) { return q >= 0 ? (q + 128) >> 8 : -((-q + 128) >> 8); }
    void at(int pos) { x = pos * One; v = 0; wide = One; px = pos; counting = false; named = -1; }
    // Once a picture. pos: the row's place, moved here; goal: where it is to go; run: an arrow is held and repeats.
    // True: it moved.
    bool tick(int &pos, int goal, bool run, int name = -1) {
        if (pos != px) at(pos);
        const int to = goal * One, left = to - x, far = std::abs(left);
        const bool anew = name >= 0 && name != named;
        if (name >= 0) named = name;
        else if (named >= 0 && (named - nearest()) * (left < 0 ? -1 : 1) <= 0) named = -1;   // the row has come to it by itself: never back to the tile before
        if (!left && !v) { const bool was = counting; counting = false; named = -1; wide = One; return was && anew; }
        since = std::min(since + 1, 99);
        if (goal != sent) { sent = goal; since = 1; wide = std::max(One, std::abs(v) * One / Fast); }      // sent elsewhere on the way: only as wide as the speed it still has, a step stays a step
        if (!run && far > Jump) wide = std::max(wide, far / (Jump / One));
        const int side = left < 0 ? -1 : 1;
        if (run && !counting && std::abs(x - (nearest() * Tile) * One) < Tile * One / 7) counting = true;
        int want = std::min<int>(far, root(uint32_t(std::min(far, 400 * One)) * 1050u));
        if (wide > One && !run) want = std::min(far, int(root(uint32_t(std::min(far * One / wide, 400 * One)) * 1050u) * wide >> 8));
        // Held: an even run, a tile from one repeat to the next. What it is behind (it began from rest) it makes good a little in every picture, or
        // the frame would have the next game's icon while that one's own tile is still far off. Near the goal it gives way without ever standing.
        if (run) {
            const int behind = far - Run - 4 * One - std::max(0, Tile * One * (Every - since) / Every);
            want = far >= Give ? std::clamp(Run + behind / 6, Run / 2, Run * 5 / 4) : std::max(One, int(far / (Give / 256) * Run >> 8));
        }
        want = std::min(want, run ? Fast : Fast * wide >> 8) * side;
        const bool faster = (want >= 0) == (v >= 0) && std::abs(want) > std::abs(v);
        const int most = (faster || !v ? (run ? RunStart : Start) : Turn) * (run ? One : wide) >> 8;
        v += std::clamp(want - v, -most, most);
        x += v;
        if ((to - x) * side <= 0 || (std::abs(to - x) < 128 && std::abs(v) < 700)) { x = to; v = 0; }
        pos = px = dots(x);
        return true;
    }
    int nearest() const { return std::max(0, (x + Tile * One / 2) / (Tile * One)); }
    // The tile the frame belongs to: held, the nearest; a step, the next one early on the way.
    int shown(int goal) const {
        if (counting) return named >= 0 ? named : nearest();
        const int to = goal * One, whole = Tile * One;
        if (x == to) return (goal + Tile / 2) / Tile;
        // As early to the left as to the right. Sent back on the way it still rolls on a little: its own way counts, not the goal's,
        // or the frame went back to the last tile and at once on to the next.
        const bool on = v ? v > 0 : x < to; const int n = (on ? x + Early : x - Early + whole - 1) / whole;
        return std::max(0, n);
    }
    // Where a tile `d` dots (Q8) along the row from the middle stands: near the frame it slips in or out, further off all keep one distance.
    static int place(int d) {
        const int a = std::abs(d); int w;
        if (a >= Tile * One) w = a + Side * One;
        else {
            const int u = a * 4096 / (Tile * One), u2 = u * u >> 12, u3 = u2 * u >> 12;
            w = (79 * One * u2 - 14 * One * u3) >> 12;
        }
        return dots(d < 0 ? -w : w);
    }
    // Pulled by the stylus there is no frame to go under: the wider place beside the middle opens evenly, or the tiles would slide over
    // each other in plain sight. At rest it is the same row.
    static int open(int d) { const int a = std::abs(d), w = a >= Tile * One ? a + Side * One : a * (Tile + Side) / Tile; return dots(d < 0 ? -w : w); }
    int tileX(int slot, bool framed = true) const { const int d = slot * Tile * One - x; return framed ? place(d) : open(d); }
};
