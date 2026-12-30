#pragma once
// THE AIR THAT GOES INTO THE SLOT WITH A PICTURE (inside navPull.h). Thin wisps and a little dust, a funnel of them over the slot's mouth: each
// starts slowly out of nothing, bends inwards and enters the mouth steeply, as long as it is fast. Most stand behind the picture and its shadow, a
// few before it: that is the depth. Never over the slot. It must be felt more than seen (the owner, 27 Dec 2026: "very subtle, but still like there").
// Every pull that uses this drawing has it: Close above a paused game and in the menu, and quick swap's cards on either screen.
struct Air {
    static constexpr int Wisps = 22, Trail = 72, Puff = 14, Most = 900, One = 4096;
    struct Wisp { int16_t x0, y0, xm, ym, x1, y1; int8_t born, lives; uint8_t much, thick; bool speck, before; } wisp[Wisps];      // from, past, to: 1/16 dot
    struct Dot { uint8_t x, k; int16_t next; } dot[Most]; int16_t head[2][192], from[192], to[192]; int used = 0;                 // each row's dots, k of 32; [1]: before the picture
    // Where they come from is another each time, but never bare on one side or all at once. `scale`: how large the picture is, of 4096.
    void stir(u32 seed, int scale) {
        u32 r = seed * 2654435769u + 77; auto any = [&](int n) { r = r * 1664525u + 1013904223u; return int((r >> 16) * u32(n) >> 16); };
        const int far = std::clamp(scale, 3100, 4400);
        for (int i = 0; i < Wisps; ++i) {
            Wisp &w = wisp[i]; const int side = (i ^ seed) & 1 ? 1 : -1, lane = 20 + (i * 7 + int(seed % 13) * 3) % 13 * 6 + any(8); w.speck = i % 4 == 3; w.before = i % 8 == 4;      // lane: of 100, how far out in the funnel
            const int up = (34 + any(w.speck ? 56 : 44)) * far >> 12, in = 46 * lane / 100, out = in + (14 + up * 3 / 4) * lane / 100;
            w.x0 = int16_t(MouthX + side * out * 16); w.y0 = int16_t(MouthY - 128 - up * 16); w.x1 = int16_t(MouthX + side * in * 16); w.y1 = int16_t(MouthY - 80);
            w.xm = int16_t(MouthX + side * (in + (out - in) / 8) * 16); w.ym = int16_t((w.y0 * 5 + w.y1 * 3) / 8);
            w.born = int8_t(i * 15 / Wisps + any(2)); w.lives = int8_t(10 + any(3)); w.much = uint8_t((scale > 4096 ? 5 : 4) * (w.speck ? 13 + any(6) : w.before ? 10 + any(3) : 13 + any(6)) / 4); w.thick = uint8_t(w.speck ? 220 : 170 + any(86));
        }
    }
    void put(int which, int x, int y, int k) {                           // k: 256 for one of 32
        if (k < 128 || used == Most || u32(x) > 255 || u32(y) > 191) return; dot[used] = {uint8_t(x), uint8_t(std::min(26, (k + 128) >> 8)), head[which][y]}; head[which][y] = int16_t(used++);
        from[y] = std::min<int16_t>(from[y], int16_t(x)), to[y] = std::max<int16_t>(to[y], int16_t(x + 1));
    }
    static int way(int age, int lives) { const int q = std::clamp(age * 256 / lives, 0, One), s = q * q >> 12; return (q * 1500 + s * 2596) >> 12; }   // age: 1/16 refresh
    GAME_CASE_ARM __attribute__((noinline)) void blow(int t) {
        used = 0; for (int y = 0; y < 192; ++y) head[0][y] = head[1][y] = -1, from[y] = 256, to[y] = 0;
        const int force = std::min(std::min(t * 36, 256), std::max(0, (P::Shuts - 1 - t) * 72));
        if (force) for (const Wisp &w : wisp) {
            const int age = (t - w.born) * 16; const int trail = w.speck ? Puff : Trail; if (age <= 0 || age >= w.lives * 16 + trail) continue;
            const int tip = way(age, w.lives), end = way(age - trail, w.lives);                                                  // its end goes in, too
            auto at = [&](int u, int a, int m, int b) { const int v = One - u; return int((int64_t(a) * v * v + int64_t(m) * 2 * u * v + int64_t(b) * u * u) >> 20); };      // 1/256 dot
            const int xa = at(end, w.x0, w.xm, w.x1), ya = at(end, w.y0, w.ym, w.y1), xh = at((end + tip) / 2, w.x0, w.xm, w.x1), yh = at((end + tip) / 2, w.y0, w.ym, w.y1), xb = at(tip, w.x0, w.xm, w.x1), yb = at(tip, w.y0, w.ym, w.y1);
            const bool steep = std::abs(yb - ya) >= std::abs(xb - xa); const int n = std::max(1, (steep ? std::abs(yb - ya) : std::abs(xb - xa)) >> 8);
            const int fresh = std::min(256, age * 768 / (w.lives * 16)), k = w.much * force * fresh >> 8;                               // it comes up over a third of its life
            for (int i = 0; i <= n; ++i) {
                const int u = i * 128 / n, v = 128 - u; const int x = (xa * v * (v - u) + xh * 4 * u * v + xb * u * (u - v)) >> 14, y = (ya * v * (v - u) + yh * 4 * u * v + yb * u * (u - v)) >> 14;      // through the three
                const int soft = w.speck ? 256 : std::min({u * 2, tip == One ? 256 : v * 6, 256}), c = k * soft >> 8, half = 64 + (w.thick * soft >> 9), on = steep ? x : y;       // it tapers off to both ends
                for (int j = (on - half) >> 8; j <= (on + half) >> 8; ++j) { const int much = std::clamp(half + 128 - std::abs(j * 256 + 128 - on), 0, std::min(256, 2 * half)); steep ? put(w.before, j, y >> 8, c * much >> 8) : put(w.before, x >> 8, j, c * much >> 8); }
            }
        }
    }
    // Light where it is dark, and a little dark where it is light: so it is there on every theme.
    GAME_CASE_ARM __attribute__((noinline)) void lay(u16 *line, int y, bool before, int skip = 0, int end = 0) const {
        for (int i = head[before][y]; i >= 0; i = dot[i].next) { if (dot[i].x >= skip && dot[i].x < end) continue; u16 &c = line[dot[i].x]; const int light = (c & 31) * 5 + (c >> 5 & 31) * 9 + (c >> 10 & 31) * 2; c = light < 400 ? mixed(c, 0xFFFF, dot[i].k) : mixed(c, 0xA94A, dot[i].k); }
    }
};
