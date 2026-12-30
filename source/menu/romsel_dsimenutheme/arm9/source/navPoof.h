#pragma once
// A THING GOES TO PIECES: the poof. Until 25 December 2026 the picture of a closed game went this way; the owner wants it for what is
// deleted. No Close and no Switch uses it (nav_ending_test.py), and nothing includes it until the deleting does.
//
// burst(stage, sent, trig, shot, age, size): one refresh of it over the stage compose() has just laid WITHOUT the thing. `shot`: the
// thing as it was painted last (its dots, their box, its middle, Q8), 0 where it has no dot; it must stay until the last refresh.
// `age`: refreshes since it burst, 0 to BurstLife - 1. `size`: how large it was then, of One. Before it the picture drew in for five
// refreshes and swelled for four, swell(); its sound is number 20 of Home's cues (endings.bin, the seventh), given one refresh early.
#include "navEnding.h"

namespace NavEnding {
constexpr int Tile = 12, BurstLife = 32, PuffLife = 20, Swell = 4540, Breath = 5, Pop = 9;
// Its size in the refreshes before, 0 to Pop - 1.
inline int swell(int f) { return f < Breath ? mix(One, 3860, ease(f, 0, Breath)) : mix(3860, Swell, in(f, Breath, Pop)); }
// The cloud from lit to its underside; the card's edge and its back.
struct Shades { uint16_t of[33]; };
constexpr Shades CloudShade = [] { Shades s{}; for (int i = 0; i < 33; ++i) s.of[i] = uint16_t(0x8000 | (31 * 32 - 10 * i) / 32 | (31 * 32 - 6 * i) / 32 << 5 | (31 * 32 - 2 * i) / 32 << 10); return s; }();
constexpr uint16_t CardShade[2] = {0xD294, 0xF7BD};
// THE PICTURE POPS. Its card falls into the tiles it was made of: each solid, a piece of the picture on its front and the
// card's white on its back and its edge, its light turning with it. Thrown out from the middle, slowed by the air, pulled
// down, gone as they shrink away; and a little cloud where the card was. Where a thing is at an age is a formula, so
// nothing is kept.
// (noinline: folded into its caller it would be built in that one's Thumb, many times slower.)
template <class Trig> GAME_CASE_ARM __attribute__((noinline)) void burst(Stage &st, Sent &sent, const Trig &trig, const Shot &s, int age, int size) {
    constexpr uint32_t M = 0x03E07C1F; constexpr int Cell = Tile, Tall = 47;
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
        const int reach = (big * 17 >> 13) + 2; bool hidden = X + reach * 256 < 0 || X - reach * 256 > 65536 || Y + reach * 256 < 0 || Y - reach * 256 > 192 * 256;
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
        top = (top + 127) >> 8; bottom = std::min((bottom + 127) >> 8, top + Tall); if (top >= 192 || bottom <= 0 || top >= bottom) continue;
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
            if (y < 0) continue;
            if (y >= 192) break;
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
        if (minX < maxX) { sent.x0 = std::min(sent.x0, minX & ~1); sent.x1 = std::max(sent.x1, (maxX + 1) & ~1); sent.y0 = std::min(sent.y0, std::max(0, top)); sent.y1 = std::max(sent.y1, std::min(192, bottom + 1)); }
    }
    ENDING_MARK(2);
    // The cloud over it: solid round puffs lit from above, there at once, that part and shrink away one after another.
    {
        for (int i = 0; i < puffs; ++i) {
            const int r = puff[i].r, X = puff[i].x, Y0 = puff[i].y, full = r * r;
            const int edge = (6 * 32 << 16) / full, round = (32 << 16) / full, up = r / 3, solid = full / 6 + 1;   // no division per dot
            int half = 0;                                                   // the row's half width: grows to the middle, then shrinks
            for (int dy = -r + 1; dy < r; ++dy) {
                const int in0 = full - dy * dy; while ((half + 1) * (half + 1) < in0) ++half; while (half && half * half >= in0) --half;
                const int Y = Y0 + dy; if (Y < 0 || Y >= 192) continue;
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
}
