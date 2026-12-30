// The upper photograph in a slow swap. Its original pixels stay untouched. The
// waiting part takes on the paper tint from the outside, and the game's colors
// return through its bright, colorful shapes as the loader reports progress.
#pragma once
#include <stdint.h>

namespace QuickSwap {
struct Wake {
    static constexpr int W = 32, H = 24, N = W * H, Cells = 4 * N;
    // All scratch is borrowed from the small-print painter while the upper
    // photograph owns the screen. No heap or extra full-screen buffer.
    uint16_t cost[N], delay[N], first[257], list[Cells];
    uint8_t order[Cells];
    int8_t last[256];
    unsigned base, frame, progress, settled, cursor;
    bool touched;
    unsigned variation, age;
    // Local to this picture. Draw only during setup, never during
    // playback. Never consume a game's or the menu's random sequence.
    unsigned pick() {
        variation = variation * 1664525u + 1013904223u;
        return variation >> 24;
    }
    template<int shift> int field(int x, int y, int base) const {
        constexpr int width = (W >> shift) + 1, pitch = 1 << shift;
        const uint8_t *p = order + base + (y >> shift) * width + (x >> shift);
        const int fx = x & (pitch - 1), fy = y & (pitch - 1);
        int a = p[0] * (pitch - fx) + p[1] * fx;
        int b = p[width] * (pitch - fx) + p[width + 1] * fx;
        return (a * (pitch - fy) + b * fy) >> (shift * 2);
    }
    static int min(int a, int b) { return a < b ? a : b; }
    static int max(int a, int b) { return a > b ? a : b; }
    static int clip(int a) { return min(31, max(0, a)); }
    void begin(unsigned out, unsigned total, bool shut, unsigned seed) {
        variation = seed * 2654435769u;
        base = shut || out >= total ? total : out;
        age = frame = progress = settled = cursor = 0;
        touched = false;
    }
    // Bright and colorful regions conduct color faster. Two overlapping
    // scales of variation bend that path differently on each visit. Borrow
    // the ordering buffer until the geography of the picture is known.
    QS_ARM void sample(const uint16_t *src) {
        const int cx = 4 + (pick() * 24 >> 8), cy = 3 + (pick() * 18 >> 8);
        for (int i = 0; i < 64 + 17 * 13; ++i) order[i] = pick();
        int best = -100000, seed = 0;
        for (int i = 0; i < N; ++i) {
            const int x = i % W, y = i / W;
            const uint16_t *p = src + (y * 8 + 2) * 256 + x * 8 + 2;
            int sum = 0;
            for (int j = 0; j < 4; ++j) {
                int c = p[(j & 1) * 4 + (j >> 1) * 1024], r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
                sum += (r + g * 2 + b) + 10 * (max(max(r, g), b) - min(min(r, g), b));
            }
            const int vivid = sum >> 3, shade = 210 - vivid;
            const int breeze = field<2>(x, y, 0), grain = field<1>(x, y, 64);
            const int drag = max(42, 208 + (breeze - 128) * 2 + grain - 128);
            delay[i] = 4 + ((14 + (shade * shade >> 9)) * drag >> 8);
            const int dx = x - cx, dy = y - cy;
            const int score = vivid + (grain >> 2) - 2 * (dx * dx + dy * dy);
            if (score > best) { best = score; seed = i; }
            cost[i] = 60000;
        }
        cost[seed] = 0;
    }
    // The color finds faster routes through the scene. On the second sweep
    // one or two distant highlights can catch early, after the main one.
    QS_ARM void spread() {
        for (int pass = 0; pass < 4; ++pass) {
            if (pass == 2) {
                const int count = 1 + (pick() >> 7);
                for (int j = 0; j < count; ++j) {
                    int spot = 0, best = -100000;
                    for (int k = 0; k < 32; ++k) {
                        const int row = pick() * H >> 8;
                        const int i = row * W + (pick() >> 3);
                        const int score = min(700, cost[i]) - delay[i] * 3 + int(pick());
                        if (score > best) { best = score; spot = i; }
                    }
                    cost[spot] = cost[spot] * (55 + (pick() >> 2)) >> 8;
                }
            }
            const int d = pass & 1 ? -1 : 1;
            for (int n = 0, i = d > 0 ? 0 : N - 1; n < N; ++n, i += d) {
                const int x = n % W, step = delay[i];
                int v = cost[i];
                if (x) v = min(v, cost[i - d] + step);
                if (n >= W) {
                    v = min(v, cost[i - d * W] + step);
                    const int diagonal = step + (step * 3 >> 3);
                    if (x) v = min(v, cost[i - d * (W + 1)] + diagonal);
                    if (x < W - 1) v = min(v, cost[i - d * (W - 1)] + diagonal);
                }
                cost[i] = v;
            }
        }
    }
    QS_ARM void ranks() {
        int far = 1;
        for (auto value : cost) far = max(far, value);
        const int scale = (255 << 12) / far;
        for (int i = 0; i <= 256; ++i) first[i] = 0;
        for (int k = 0; k < Cells; ++k) {
            const int x = k % 64, y = k / 64, i = (y >> 1) * W + (x >> 1);
            const int dx = x == 0 || x == 63 ? 0 : x & 1 ? 1 : -1;
            const int dy = y == 0 || y == 47 ? 0 : y & 1 ? W : -W;
            const int v = cost[i] * 9 + (cost[i + dx] + cost[i + dy]) * 3 + cost[i + dx + dy];
            order[k] = (v * scale) >> 16;
            ++first[order[k] + 1];
        }
        for (int i = 1; i <= 256; ++i) first[i] += first[i - 1];
        for (int k = 0; k < Cells; ++k) list[first[order[k]]++] = k;
        for (int i = 0; i < 256; ++i) last[i] = 0;
    }
    // Positive values mix in cool paper. Just behind the wave the original
    // colors briefly run a little richer, then settle back to exact RGB555.
    static uint16_t shade(unsigned c, int t) {
        if (!t) return c;
        const int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31, l = (r * 5 + g * 9 + b * 2 + 8) >> 4;
        const int q = t > 0 ? (l * 7 + 16) >> 3 : l - 3;
        const int cool = t > 0 ? t : 0;
        return 0x8000 | clip(r + (((q - r) * t + 8) >> 4))
                      | clip(g + (((q - g) * t + cool + 8) >> 4)) << 5
                      | clip(b + (((q - b) * t + cool * 3 + 8) >> 4)) << 10;
    }
    // Called only during an accepted transfer. No waits, no storage operations.
    // A short transfer ends before the first color change. Finish, refusal and
    // cancellation always belong to the caller, regardless of this budget.
    template<class Put> QS_ARM void update(const uint16_t *src, unsigned out, unsigned in, unsigned total, Put put) {
        if (!total || in >= total) return;
        if (++age <= 5) return;
        const unsigned done = (out > base ? min(out, total) - base : 0) + in;
        const unsigned amount = 2 * total - base;
        // Smooth the real read/write counters, never a predicted duration.
        // The last few percent give even a trailing highlight time to settle.
        const unsigned p = done * 352 / amount;
        // A quick start can still stall. Reconsider after a third of a second
        // instead of ignoring the rest of a partially loaded game forever.
        if (!touched && p >= 112 && (age < 20 || p >= 288)) { frame = 0; return; }
        ++frame;
        if (frame == 1) { sample(src); return; }
        if (frame == 2) { spread(); return; }
        if (frame == 3) { ranks(); return; }
        progress = max(progress, p);
        // A burst should move through the picture over a few refreshes.
        // A stopped read settles in place. Late jumps catch up at handoff.
        if (!touched) settled = progress;
        settled += (progress - settled + 4) / 5;
        const int head = (progress + 7 * settled) >> 3;
        const int edge = max(-96, 256 - int(min(frame - 4, 32u)) * 13);
        // Twelve cells per rank, even for a single-color sky. Never take more
        // than 252 cells (4,032 pixels) in one refresh, including after a stall.
        constexpr int group = Cells / 256;
        int budget = 21;
        for (int n = 0; n < 256 && budget > 0; ++n) {
            const int i = cursor; cursor = (cursor + 1) & 255;
            const int rank = i;
            const int incoming = head - rank;
            int t = min(10, max(0, (rank - edge) / 9));
            if (incoming > 0) {
                // Ease across a soft crest, briefly a touch more colorful.
                static constexpr int8_t curve[] = {10,10,10,9,9,8,7,6,5,4,3,2,1,0,-1,-2,-2,-2,-1,-1,0};
                const int reveal = curve[min(20, incoming >> 2)];
                t = min(t, reveal);
            }
            if (frame < 8 && t < 0) continue;
            if (last[i] == t) continue;
            last[i] = t; touched = true; --budget;
            for (int j = i * group; j < (i + 1) * group; ++j) {
                const int k = list[j], x = (k & 63) * 4, y = (k >> 6) * 4;
                const uint16_t *a = src + y * 256 + x;
                for (int row = 0; row < 4; ++row) {
                    if (row) a += 256;
                    const uint32_t ab = shade(a[0], t) | (uint32_t(shade(a[1], t)) << 16);
                    const uint32_t cd = shade(a[2], t) | (uint32_t(shade(a[3], t)) << 16);
                    put(x, y + row, ab, cd);
                }
            }
        }
    }
};
} // namespace QuickSwap
