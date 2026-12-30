#pragma once
// WHAT IS DELETED GOES TO PIECES, and what is brought back comes together out of them. The drawing alone, for the upper screen's stage and for
// a tile on the lower screen; when and of what is navBurst.cpp's. Nothing here keeps anything: where a piece is follows from the age alone
// (refreshes since the thing burst), so a way back is the same with the age running down.
// From navPoof.h (25 Dec 2026, "sound and motion"), which was the picture of a closed game until then.
//
// Pure: no platform calls.
#include "gameCaseRaster.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace NavBurst {
constexpr int One = 4096, Tile = 12, BurstLife = 32, PuffLife = 20;
inline int out(int f, int a, int b) { const int t = One - std::clamp((f - a) * One / (b - a), 0, One); return One - ((t * t >> 12) * t >> 12); }
inline int in(int f, int a, int b) { const int t = std::clamp((f - a) * One / (b - a), 0, One); return t * t >> 12; }
// The thing as it was painted last: its dots, 0 where it has none, where they lie in the arena, and its middle (Q8).
struct Shot { uint16_t *dots = nullptr; int x0 = 0, y0 = 0, w = 0, h = 0, cx = 0, cy = 0; };
// The stage: the upper screen's picture (256 dots a row), and in which of its rows the last picture laid something.
struct Stage {
    static constexpr int Left = 32, Top = 20, High = GameCaseRaster::Height;
    uint16_t *screen = nullptr; struct Row { int16_t from, to; } bits[192];
    void clean() { for (Row &r : bits) r = {256, 0}; }
};
struct Sent { int x0 = 256, y0 = 192, x1 = 0, y1 = 0; };
inline void fetch(const uint16_t *from, const uint16_t *to) { for (const volatile uint16_t *p = from; p < to; p += 16) (void)*p; if (from < to) (void)*static_cast<const volatile uint16_t *>(to - 1); }
// What the last picture laid goes: the stage without the thing, `back`: 256 dots a row from the stage's first.
inline void wipe(Stage &st, Sent &sent, const uint16_t *back) {
    for (int y = Stage::Top; y < Stage::Top + Stage::High; ++y) {
        Stage::Row &r = st.bits[y]; if (r.from >= r.to) continue;
        const uint32_t *f = reinterpret_cast<const uint32_t *>(back + (y - Stage::Top) * 256 + r.from); uint32_t *t = reinterpret_cast<uint32_t *>(st.screen + y * 256 + r.from);
        for (int n = (r.to - r.from) >> 1; n > 0; --n) *t++ = *f++;
        sent.x0 = std::min<int>(sent.x0, r.from); sent.x1 = std::max<int>(sent.x1, r.to); sent.y0 = std::min(sent.y0, y); sent.y1 = y + 1 > sent.y1 ? y + 1 : sent.y1;
        r = {256, 0};
    }
}
// The thing itself, where it stood: what the pieces are when they have come together.
inline void stand(Stage &st, Sent &sent, const Shot &s) {
    for (int y = 0; y < s.h; ++y) {
        const int Y = Stage::Top + s.y0 + y; if (Y < Stage::Top || Y >= Stage::Top + Stage::High) continue;
        const uint16_t *from = s.dots + y * s.w; uint16_t *to = st.screen + Y * 256 + Stage::Left + s.x0; int a = 0, b = s.w;
        while (a < b && !from[a]) ++a;
        while (b > a && !from[b - 1]) --b;
        if (a >= b) continue;
        for (int x = a; x < b; ++x) if (from[x]) to[x] = from[x];
        a += Stage::Left + s.x0; b += Stage::Left + s.x0; Stage::Row &r = st.bits[Y]; r.from = int16_t(std::min<int>(r.from, a & ~1)); r.to = int16_t(std::max<int>(r.to, (b + 1) & ~1));
        sent.x0 = std::min(sent.x0, a & ~1); sent.x1 = std::max(sent.x1, (b + 1) & ~1); sent.y0 = std::min(sent.y0, Y); sent.y1 = std::max(sent.y1, Y + 1);
    }
}
// The cloud from lit to its underside; the card's edge and its back.
struct Shades { uint16_t of[33]; };
constexpr Shades CloudShade = [] { Shades s{}; for (int i = 0; i < 33; ++i) s.of[i] = uint16_t(0x8000 | (31 * 32 - 10 * i) / 32 | (31 * 32 - 6 * i) / 32 << 5 | (31 * 32 - 2 * i) / 32 << 10); return s; }();
constexpr uint16_t CardShade[2] = {0xD294, 0xF7BD};
// Its card falls into the tiles it was made of: each solid, a piece of the picture on its front and the
// card's white on its back and its edge, its light turning with it. Thrown out from the middle, slowed by the air, pulled
// down, gone as they shrink away; and a little cloud where the card was. Where a thing is at an age is a formula, so
// nothing is kept.
// (noinline: folded into its caller it would be built in that one's Thumb, many times slower.)
template <class Trig> GAME_CASE_ARM __attribute__((noinline)) void burst(Stage &st, Sent &sent, const Trig &trig, const Shot &s, int age, int size) {
    constexpr uint32_t M = 0x03E07C1F; constexpr int Cell = Tile, Tall = 47, Top0 = Stage::Top, Under = Stage::Top + Stage::High;
    int left[Tall + 1], right[Tall + 1];
    auto touch = [&](int Y, int a, int b) {
        Stage::Row &r = st.bits[Y]; r.from = int16_t(std::min<int>(r.from, a & ~1)); r.to = int16_t(std::max<int>(r.to, (b + 1) & ~1));
        sent.x0 = std::min(sent.x0, a & ~1); sent.x1 = std::max(sent.x1, (b + 1) & ~1); sent.y0 = std::min(sent.y0, Y); sent.y1 = std::max(sent.y1, Y + 1);
    };
    const int midX = s.cx + Stage::Left * 256, midY = s.cy + Stage::Top * 256, e = out(age, 0, 20);
    // Where the cloud's puffs are: what one of them hides is not drawn.
    struct Puff { int8_t x, y, r, last; };                              // from the middle and its size, dots; when it is gone
    static constexpr Puff Cloud[] = {{-46, 8, 21, 14}, {47, -4, 23, 16}, {-27, 24, 24, 17}, {29, 23, 21, 13}, {-33, -19, 25, 18}, {14, -31, 22, 15}, {38, -26, 14, 12}, {3, 31, 17, 15}, {-54, -10, 13, 11}, {2, -2, 38, 20}};
    struct { int x, y, r, hides; } puff[10]; int puffs = 0;
    if (age >= 1 && age < PuffLife) {
        const int far = out(age, 0, PuffLife), grown = One * 2 / 5 + out(age, 1, 6) * 3 / 5, much = grown * 3 / 4 + far / 2;
        for (const Puff &p : Cloud) {
            if (age >= p.last) continue;
            const int r = int(int64_t(p.r * 256) * grown / One * (One - in(age, p.last / 3, p.last)) / One) >> 8; if (r < 2) continue;
            puff[puffs++] = {(midX + p.x * much / 16) >> 8, (midY + (p.y * much - 9 * far) / 16) >> 8, r, r * 9 / 10};
        }
    }
    for (int row = 0; row * Cell < s.h; ++row) for (int col = 0; col * Cell < s.w; ++col) {
        uint32_t h = uint32_t(row * 37 + col + 5) * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
        const int a = int(h & 255) - 128, b = int(h >> 8 & 255) - 128, c = int(h >> 16 & 255), d = int(h >> 24 & 255);   // four throws of the dice
        const int life = 15 + c * (BurstLife - 15) / 256; if (age >= life) continue;
        const int px = (s.x0 + col * Cell + Cell / 2) * 256 - s.cx, py = (s.y0 + row * Cell + Cell / 2) * 256 - s.cy;
        const int X = midX + px * size / One + (px * 7 / 8 + a * 40) * e / One;
        const int Y = midY + py * size / One + (py * 7 / 8 + b * 30 - 14 * 256) * e / One + age * age * 19;
        const int near = One + (d * 12 - 900) * e / One, big = (size * near >> 12) * (One - in(age, life / 3, life)) >> 12; if (big < 700) continue;
        const int reach = (big * 17 >> 13) + 2; bool hidden = X + reach * 256 < 0 || X - reach * 256 > 65536 || Y + reach * 256 < Top0 * 256 || Y - reach * 256 > Under * 256;
        for (int i = 0; i < puffs && !hidden; ++i) { const int dx = (X >> 8) - puff[i].x, dy = (Y >> 8) - puff[i].y, free = puff[i].hides - reach; hidden = free > 0 && dx * dx + dy * dy < free * free; }
        if (hidden) continue;
        // It rolls one way and rocks about its own middle; one in three goes over.
        const int spin = age * (a * 7 + (a < 0 ? -150 : 150)), flip = c % 6 ? trig.sin(age * (500 + c * 2) & 32767) * 6200 / One : age * (900 + d * 3);
        const int sn = trig.sin(spin & 32767), cs = trig.cos(spin & 32767), face = trig.cos(flip & 32767), wide = std::max(std::abs(face), 700);   // edge on it is still a tile thick
        // Its two sides on the screen, Q12 of a dot for a dot of the picture, and its corners (Q8).
        const int Vx = -(sn * big >> 12), Vy = cs * big >> 12, Ux = (cs * big >> 12) * wide >> 12, Uy = (sn * big >> 12) * wide >> 12;
        const int cw = std::min(Cell, s.w - col * Cell), ch = std::min(Cell, s.h - row * Cell); int qx[4], qy[4], top = 192 << 8, bottom = 0;
        for (int i = 0; i < 4; ++i) {
            const int u = (i == 1 || i == 2 ? cw : 0) - Cell / 2, v = (i >= 2 ? ch : 0) - Cell / 2;
            qx[i] = X + ((u * Ux + v * Vx) >> 4); qy[i] = Y + ((u * Uy + v * Vy) >> 4); top = std::min(top, qy[i]); bottom = std::max(bottom, qy[i]);
        }
        top = (top + 127) >> 8; bottom = std::min((bottom + 127) >> 8, top + Tall); if (top >= Under || bottom <= Top0 || top >= bottom) continue;
        int slopes[2] = {0, 0};                                            // sides across from each other run alike
        // Its outline: the sides that go down are its right one, those that go up its left one.
        for (int i = 0; i < 4; ++i) {
            int g = i, h2 = (i + 1) & 3; int *side = right; if (qy[g] > qy[h2]) std::swap(g, h2), side = left;
            const int y0 = (qy[g] + 127) >> 8, y1 = std::min((qy[h2] + 127) >> 8, bottom); if (y0 >= y1) continue;
            int &slope = slopes[i & 1]; if (i < 2 || !slope) slope = (qx[h2] - qx[g]) * 65536 / (qy[h2] - qy[g]); uint32_t x = uint32_t(qx[g] * 256 + 32767) + uint32_t(int(int64_t(slope) * (y0 * 256 + 128 - qy[g]) >> 8));
            for (int y = y0; y < y1; ++y, x += uint32_t(slope)) side[y - top] = int(x) >> 16;
        }
        // Its light: every dot times `much`, and `glow` on top (white at first).
        const bool front = face > 0; const uint16_t *cell = s.dots + row * Cell * s.w + col * Cell; const int w = s.w;
        const bool whole = cell[0] && cell[cw - 1] && cell[(ch - 1) * w] && cell[(ch - 1) * w + cw - 1];
        const uint32_t flash = age < 3 ? uint32_t((3 - age) * 7) : 0, much = uint32_t(22 + 10 * wide / One) * (32 - flash) >> 5, glow = M * flash;
        auto lit = [=](uint32_t q) { const uint32_t m = (((q | q << 16) & M) * much + glow) >> 5 & M; return uint16_t(0x8000 | m | m >> 16); };
        const uint16_t behind = lit(CardShade[front ? 0 : 1]), under = CardShade[0];
        // From a dot of the screen back to the tile, Q12 of its dot, both ways in one word: column low, row high. (Two dots
        // are added to each, so an end that rounds over stays a small number and is seen.)
        constexpr int Off = 2 * One; uint32_t uv = 0, step = 0, down = 0;
        if (front) {
            const int perX = (One * One) / big, perW = perX * One / wide, ux = cs * (perW >> 2) >> 10, uy = sn * (perW >> 2) >> 10, vx = -(sn * (perX >> 2) >> 10), vy = cs * (perX >> 2) >> 10;
            const int u = int((int64_t(128 - X) * ux + int64_t(top * 256 + 128 - Y) * uy) >> 8) + Cell / 2 * One + Off, v = int((int64_t(128 - X) * vx + int64_t(top * 256 + 128 - Y) * vy) >> 8) + Cell / 2 * One + Off;
            uv = uint32_t(v) * 65536u + uint32_t(u); step = uint32_t(vx) * 65536u + uint32_t(ux); down = uint32_t(vy) * 65536u + uint32_t(uy);
        }
        auto inside = [=](uint32_t p) { return (p & 65535) - Off < uint32_t(cw * One) && (p >> 16) - Off < uint32_t(ch * One); };
        const uint16_t *const read = cell - 2 * w - 2;
        int pa = 0, pb = 0, minX = 256, maxX = 0;                          // the row above: what of it this one leaves free is the tile's edge
        for (int y = top; y <= bottom; ++y, uv += down) {
            const int k = y - top, a0 = y < bottom ? std::max(0, left[k]) : 0, b0 = y < bottom ? std::min(256, right[k]) : 0;
            if (y < Top0) continue;
            if (y >= Under) break;
            uint16_t *const to = st.screen + y * 256; int from = 256, until = 0;
            if (pa < pb && age && whole) {
                const int e = a0 < b0 ? std::min(pb, a0) : pb, h2 = a0 < b0 ? std::max(pa, b0) : pb;
                for (int x = pa; x < e; ++x) to[x] = under;
                for (int x = h2; x < pb; ++x) to[x] = under;
                if (pa < e || h2 < pb) from = pa, until = pb;
            }
            if (a0 < b0) {
                fetch(to + a0, to + b0);
                uint16_t *d = to + a0, *const end = to + b0;
                if (!front) while (d < end) *d++ = behind;
                else {
                    uint32_t p = uv + uint32_t(a0) * step, last = uv + uint32_t(b0 - 1) * step; uint16_t *stop = end;
                    while (d < stop && !inside(p)) *d++ = under, p += step;           // an end that rounded over: the card's edge
                    while (d < stop && !inside(last)) *--stop = under, last -= step;
                    if (whole) for (; d < stop; p += step) *d++ = lit(read[int(p >> 28) * w + int(p >> 12 & 15)]);
                    else for (; d < stop; p += step, ++d) if (const uint16_t c = read[int(p >> 28) * w + int(p >> 12 & 15)]) *d = lit(c);
                }
                from = std::min(from, a0); until = std::max(until, b0);
            }
            pa = a0; pb = b0;
            if (from < until) { Stage::Row &r = st.bits[y]; r.from = int16_t(std::min<int>(r.from, from & ~1)); r.to = int16_t(std::max<int>(r.to, (until + 1) & ~1)); minX = std::min(minX, from); maxX = std::max(maxX, until); }
        }
        if (minX < maxX) { sent.x0 = std::min(sent.x0, minX & ~1); sent.x1 = std::max(sent.x1, (maxX + 1) & ~1); sent.y0 = std::min(sent.y0, std::max(Top0, top)); sent.y1 = std::max(sent.y1, std::min(Under, bottom + 1)); }
    }
    // The cloud over it: solid round puffs lit from above, there at once, that part and shrink away one after another.
    {
        for (int i = 0; i < puffs; ++i) {
            const int r = puff[i].r, X = puff[i].x, Y0 = puff[i].y, full = r * r;
            const int edge = (6 * 32 << 16) / full, round = (32 << 16) / full, up = r / 3, solid = full / 6 + 1;   // no division per dot
            int half = 0;                                                   // the row's half width: grows to the middle, then shrinks
            for (int dy = -r + 1; dy < r; ++dy) {
                const int in0 = full - dy * dy; while ((half + 1) * (half + 1) < in0) ++half; while (half && half * half >= in0) --half;
                const int Y = Y0 + dy; if (Y < Top0 || Y >= Under) continue;
                uint16_t *to = st.screen + Y * 256; const int from = std::max(-half, -X), last = std::min(half, 255 - X); if (from > last) continue;
                fetch(to + X + from, to + X + last + 1);
                int shade = ((from * from + (dy + up) * (dy + up)) * round) - (14 << 16), step = (2 * from + 1) * round;
                auto of = [&] { return uint32_t(CloudShade.of[shade <= 0 ? 0 : shade >> 16 > 32 ? 32 : shade >> 16]); };
                for (int dx = from; dx <= last; ++dx, shade += step, step += 2 * round) {
                    const int in2 = in0 - dx * dx;
                    if (in2 < solid) { const uint32_t own = of(), k = uint32_t(in2 * edge >> 16), c = to[X + dx], m = (((c | c << 16) & M) * (32 - k) + ((own | own << 16) & M) * k) >> 5 & M; to[X + dx] = uint16_t(0x8000 | m | m >> 16); continue; }
                    // Inside its soft rim: two dots at a time, as far as the rim on the other side.
                    int until = std::min(last, dx <= 0 ? -dx : dx);
                    if ((X + dx) & 1) { to[X + dx] = uint16_t(of()); continue; }
                    uint32_t *two = reinterpret_cast<uint32_t *>(to + X + dx);
                    for (; dx + 1 <= until; dx += 2) { const uint32_t own = of(); *two++ = own | own << 16; shade += 2 * step + 2 * round; step += 4 * round; }
                    if (dx > last) break;
                    const int in3 = in0 - dx * dx; const uint32_t own = of(), k = in3 < solid ? uint32_t(std::max(0, in3) * edge >> 16) : 32, c = to[X + dx], m = (((c | c << 16) & M) * (32 - k) + ((own | own << 16) & M) * k) >> 5 & M;
                    to[X + dx] = uint16_t(0x8000 | m | m >> 16);
                }
                touch(Y, X + from, X + last + 1);
            }
        }
    }
}

// ---- THE TILE BELOW. The same thing small: 64 x 64 dots as 4 x 4 pieces of 16, as sprites that turn. There are six turns for all of them
// (a turn takes four sprites' spare words): the pieces share five, the cloud has the sixth.
namespace Below {
constexpr int Cells = 4, Cell = 16, Turns = 5;
struct Turn { int16_t m[4]; bool seen; };                         // from the screen's dots to the picture's, Q8
struct Place { int16_t x, y; };                                   // its middle, dots from the tile's
constexpr int turnOf(int row, int col) { return (row * 2 + col * 3 + (row >> 1)) % Turns; }
inline uint32_t dice(int k) { uint32_t h = uint32_t(k + 11) * 2654435761u; h ^= h >> 15; h *= 2246822519u; return h ^ h >> 13; }
template <class Trig> Turn turn(const Trig &trig, int k, int age) {
    const uint32_t h = dice(k); const int a = int(h & 255) - 128, d = int(h >> 16 & 255), life = 20 + k * 3;
    if (age >= life) return {{0, 0, 0, 0}, false};
    const int e = out(age, 0, 20), big = (One + (d * 8 - 500) * e / One) * (One - in(age, life / 3, life)) >> 12; if (big < 500) return {{0, 0, 0, 0}, false};
    const int spin = age * (a * 7 + (a < 0 ? -170 : 170)), tip = trig.sin(age * (520 + d * 2) & 32767) * 6000 / One, wide = std::max(900, trig.cos(tip & 32767)) * big >> 12;
    const int sn = trig.sin(spin & 32767), cs = trig.cos(spin & 32767);
    return {{int16_t(cs * 256 / wide), int16_t(sn * 256 / wide), int16_t(-sn * 256 / big), int16_t(cs * 256 / big)}, true};
}
inline Place place(int row, int col, int age) {
    const uint32_t h = dice(row * 7 + col * 3 + 40); const int a = int(h & 255) - 128, b = int(h >> 8 & 255) - 128, e = out(age, 0, 20);
    const int px = (col * Cell + Cell / 2 - 32) * 256, py = (row * Cell + Cell / 2 - 32) * 256;
    return {int16_t((px + (px * 7 / 8 + a * 16) * e / One + 128) >> 8), int16_t((py + (py * 3 / 4 + b * 14 - 12 * 256) * e / One + age * age * 14 + 128) >> 8)};
}
// The cloud's two puffs, 32 dots across: how large (Q12, 0: gone), and how far from the middle.
inline int puff(int age) { return age < 1 || age >= 15 ? 0 : (One * 2 / 5 + out(age, 1, 6) * 9 / 10) * (One - in(age, 4, 15)) >> 12; }
}
}
