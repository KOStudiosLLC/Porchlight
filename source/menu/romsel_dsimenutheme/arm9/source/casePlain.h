#pragma once
// A case whose cover has not been read yet: plain paper with a breath of its icon's main colour, the icon twice as large, a spine
// to match. No case waits, and none wears another game's cover. The cover then runs over the paper from the spine outward, with a
// little light on its front. No platform in it; colours are 15 bits, bit 15 set: there is a dot.
// A game whose box will be drawn from its icon (gameCaseDrawn.h) has that box's own colour at once, and its icon as large and where its beads will lie (Ground):
// what comes over it is the same box, finished, and not another one.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include "iconCorners.h"
namespace CasePlain {
constexpr int Side = 128, Spine = 16, Runs = 12;   // Runs: refreshes the cover takes
// Its front, in quarter dots of the cover: 24 dots deep, and a row further down it is half a dot ahead, as the streak of light on the box lies. From the
// spine's lowest dot to where the last one of the cover has all of it.
constexpr int Band = 24 * 4, Lean = 2, From = -(Spine * 4 + Lean * (Side - 1)), Way = 4 * (Side - 1) + Band - From;
inline int front(int step) { return From + (Way * step + Runs - 1) / Runs; }
struct Paper { uint16_t icon[32 * 32], row[Side], spine; uint8_t across[Side], down[Side]; /* the icon's column and row on each of the front's, 32: none */ bool bare = false, pictured = false; };   // bare: made, and nothing of a cover on it yet; pictured: its front is a picture of its own, not the icon
struct Ground { uint16_t own, deep; int left, top, n, d, m, e, sunk; };   // its colour, the title's; the icon's first texel, n texels for d points across, m for e down; the row where the title's colour begins
inline uint16_t rgb(int r, int g, int b) { return uint16_t(0x8000 | r | g << 5 | b << 10); }
inline uint16_t mix(uint16_t a, uint16_t b, int k) {   // k of 32
    const uint32_t x = (a | uint32_t(a) << 16) & 0x03e07c1f, y = (b | uint32_t(b) << 16) & 0x03e07c1f, m = (x * uint32_t(32 - k) + y * uint32_t(k)) >> 5 & 0x03e07c1f; return uint16_t(0x8000 | m | m >> 16);
}
inline uint16_t at(const Paper &p, int x, int y) { if ((p.across[x] | p.down[y]) < 32) if (const uint16_t v = p.icon[p.down[y] * 32 + p.across[x]]; v & 0x8000) return v; return p.row[y]; }
// `out`: front, back, spine, as in an artwork file.
inline void make(Paper &p, uint16_t *out, const Ground &as) {   // (its icon is as its box has it already)
    p.bare = p.pictured = false; p.spine = as.deep;   // (not bare: the quick way knows the small icon's place only, caseBody.h)
    uint16_t *const back = out + Side * Side, line[Side];
    for (int k = 0; k < Side; ++k) {
        const int x = (k - as.left) * as.d, y = (k - as.top) * as.e; p.across[k] = uint8_t(x < 0 || x >= 32 * as.n ? 32 : x / as.n); p.down[k] = uint8_t(y < 0 || y >= 32 * as.m || k >= as.sunk + 4 ? 32 : y / as.m);
        p.row[k] = mix(as.own, as.deep, std::clamp((k - as.sunk) * 4, 0, 32));
    }
    for (int y = 0; y < Side; ++y) {   // (three rows in a row are the same one, mostly)
        if (!y || p.down[y] != p.down[y - 1] || p.row[y] != p.row[y - 1]) for (int x = 0; x < Side; ++x) line[x] = at(p, x, y);
        memcpy(out + y * Side, line, sizeof line); std::fill_n(back + y * Side, Side, p.row[y]);
    }
    std::fill_n(back + Side * Side, Side * Spine, p.spine);
}
inline void make(Paper &p, uint16_t *out) {
    p.bare = true; p.pictured = false; uint16_t *const back = out + Side * Side, *const spine = back + Side * Side;
    IconCorners::clear(p.icon); for (int k = 0; k < Side; ++k) p.across[k] = p.down[k] = uint8_t(unsigned(k - 32) < 64 ? (k - 32) >> 1 : 32);
    int c[3] = {0, 0, 0}, w = 1;
    for (const uint16_t v : p.icon) if (v & 0x8000) { const int r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31, k = std::max({r, g, b}) - std::min({r, g, b}); c[0] += r * k; c[1] += g * k; c[2] += b * k; w += k; }
    for (int &v : c) v /= w;
    // An icon that brings its own ground (its rim is one colour all round, and so is the next ring) lends it to the whole case: no square glued on paper.
    // Not a dark one, darker than a middle grey (15 of 31): among light cases, one after the other while the row runs, a black one is a flash.
    uint16_t rim[124], ground = 0; int there = 0, best = 0, second = 0;
    for (int m = 0; m < 31; ++m) { rim[m] = p.icon[m]; rim[31 + m] = p.icon[m * 32 + 31]; rim[62 + m] = p.icon[31 * 32 + 31 - m]; rim[93 + m] = p.icon[(31 - m) * 32]; }
    uint16_t seen[16]; int kinds = 0;    // an icon has fifteen colours: each is counted once
    for (int k = 0; k < 124; ++k) { if (!(rim[k] & 0x8000)) continue; ++there; if (std::find(seen, seen + kinds, rim[k]) != seen + kinds) continue; if (kinds < 16) seen[kinds++] = rim[k]; int same = 0; for (const uint16_t v : rim) same += v == rim[k]; if (same > best) { best = same; ground = rim[k]; } }
    for (int m = 1; m < 31; ++m) second += (p.icon[32 + m] == ground) + (p.icon[30 * 32 + m] == ground) + (p.icon[m * 32 + 1] == ground) + (p.icon[m * 32 + 30] == ground);
    const int g[3] = {ground & 31, ground >> 5 & 31, ground >> 10 & 31}; const bool own = there > 112 && best > 77 && second > 72 && 3 * g[0] * g[0] + 6 * g[1] * g[1] + g[2] * g[2] >= 2250; if (own) std::copy(g, g + 3, c);
    const auto tint = [&](int part) { if (own) part = 32; return rgb((c[0] * part + 31 * (32 - part)) / 32, (c[1] * part + 31 * (32 - part)) / 32, (c[2] * part + 31 * (32 - part)) / 32); };
    // Row by row from two that lie in fast memory: dot by dot into the big one this took a whole refresh, at every step of a row that runs.
    p.spine = tint(22);
    alignas(4) uint16_t bare[Side], line[Side], edge[Spine]; std::fill_n(edge, Spine, p.spine);
    for (int y = 0, part = 0; y < Side; ++y) {   // (no icon on the spine: of it a case at rest shows four dots across, a few specks)
        const bool anew = part != 5 + (y * 7 >> 7), icon = y >= 32 && y < 96;
        if (anew) { part = 5 + (y * 7 >> 7); std::fill_n(bare, Side, tint(part)); }
        p.row[y] = bare[0];
        if (anew || y == 96) memcpy(line, bare, sizeof line);
        if (icon && (anew || !(y & 1))) for (int x = 0; x < 32; ++x) { const uint16_t v = p.icon[((y - 32) >> 1) * 32 + x]; line[32 + 2 * x] = line[33 + 2 * x] = v & 0x8000 ? v : bare[0]; }
        memcpy(out + y * Side, line, sizeof line); memcpy(back + y * Side, bare, sizeof bare); memcpy(spine + y * Spine, edge, sizeof edge);
    }
}
// `out` has a picture as its front already: back and spine get its middle colour.
inline void pictured(Paper &p, uint16_t *out) {
    p.bare = false; p.pictured = true; int c[3] = {0, 0, 0}, n = 0;
    for (int i = 5; i < Side * Side; i += 37, ++n) { c[0] += out[i] & 31; c[1] += out[i] >> 5 & 31; c[2] += out[i] >> 10 & 31; }
    p.spine = rgb(c[0] / n, c[1] / n, c[2] / n); std::fill_n(out + Side * Side, Side * Side + Spine * Side, p.spine); std::fill_n(p.row, Side, p.spine);
}
// d: how far the front is past a dot, in quarter dots. The cover gathers there, with a little light in the middle of it.
inline uint16_t over(uint16_t was, uint16_t is, int d, uint16_t white = 0xffff) { if (d >= Band) return is; if (d <= 0) return was; const int a = d * 85 >> 8; return mix(mix(was, is, a), white, a * (32 - a) * 10 / 256); }
// The cover's front moves from step `from` to step `to` (of Runs); only the dots it passes are touched. `flags`: 2 has a back, 4 a spine.
inline void run(Paper &p, uint16_t *f, const uint16_t *c, unsigned flags, int from, int to) {
    p.bare = false; const int done = front(from) - Band, reach = front(to);
    // Over a picture nothing is left of what was under it: the cover's edge is hard there, with the same light on it.
    const auto lit = [](uint16_t &f, uint16_t is, int d) { if (d >= Band) f = is; else if (d > 0) { const int a = d * 85 >> 8; f = mix(is, 0xffff, a * (32 - a) * 10 / 256); } };
    if (p.pictured) {
        for (int y = 0; y < Side; ++y) {
            const int e = reach + Lean * y, x0 = from ? std::clamp((done + Lean * y) >> 2, 0, Side) : 0, x1 = std::clamp((e + 3) >> 2, 0, Side);
            for (int x = x0; x < x1; ++x) { const int o = y * Side + x; lit(f[o], c[o], e - x * 4); if (flags & 2) lit(f[Side * Side + o], c[Side * Side + o], e - x * 4); }
            if (flags & 4) for (int x = 0, o = Side * Side * 2 + y * Spine; x < Spine; ++x) lit(f[o + x], c[o + x], e + (Spine - x) * 4);
        }
        return;
    }
    for (int y = 0; y < Side; ++y) {
        const int e = reach + Lean * y, x0 = from ? std::clamp((done + Lean * y) >> 2, 0, Side) : 0, x1 = std::clamp((e + 3) >> 2, 0, Side);
        for (int x = x0; x < x1; ++x) f[y * Side + x] = over(at(p, x, y), c[y * Side + x], e - x * 4);
        if (flags & 2) for (int x = x0, o = Side * Side + y * Side; x < x1; ++x) f[o + x] = over(p.row[y], c[o + x], e - x * 4);
        if (flags & 4) for (int x = 0, o = Side * Side * 2 + y * Spine; x < Spine; ++x) f[o + x] = over(p.spine, c[o + x], e + (Spine - x) * 4);
    }
}
}
