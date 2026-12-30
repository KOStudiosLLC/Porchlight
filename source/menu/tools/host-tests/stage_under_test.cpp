// What lies behind a body (stageUnder.h) is worked out from what the last picture left. Here long walks of bodies - small
// steps and leaps, one to three of them, one or two holes, one or two fields, clipped or not, another painter in between -
// are laid down picture upon picture, and each beside it once more from nothing. Every dot the body does not cover and every
// strength asked for under its edges must be the same, and nothing may lie outside what is said to be covered or to be sent.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <vector>
#include "stageUnder.h"
using namespace StageShadow;
constexpr int SW = 256, SHt = 152;
static uint32_t seed = 1; static int rnd(int n) { seed = seed * 1664525u + 1013904223u; return int((seed >> 8) % uint32_t(n)); }
static uint16_t back[2][SW * SHt];
struct Side { alignas(8) uint16_t stage[2][SW * SHt]; StageCompose::Covered cov; alignas(8) uint32_t room[65536 / 4]; } A, B;
static StageUnder::Kept ka, kb; static uint16_t before[2][SW * SHt];
struct Body { float x, y, w, h, turn, skew; };
static void outline(const Body &b, Shape &s) {                 // a turned sheet: four corners, its solid columns
    s.clear(); const float c = cosf(b.turn), n = sinf(b.turn); float px[4], py[4]; const int sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; ++i) { const float u = sx[i] * b.w, v = sy[i] * b.h * (1 + sx[i] * b.skew); px[i] = b.x + u * c - v * n; py[i] = b.y + u * n + v * c; }
    int y0 = SHt, y1 = 0; for (int y = 0; y < SHt; ++y) { s.x0[y] = SW; s.x1[y] = 0; float l = 1e9f, r = -1e9f; for (int i = 0; i < 4; ++i) { const int k = (i + 1) & 3; const float a = py[i], e = py[k], q = y + .5f; if ((a <= q) == (e <= q)) continue; const float x = px[i] + (px[k] - px[i]) * (q - a) / (e - a); l = std::min(l, x); r = std::max(r, x); }
        const int a = std::max(0, int(ceilf(l + .3f))), e = std::min(SW, int(floorf(r - .3f))); if (l < r && a < e) { s.x0[y] = int16_t(a); s.x1[y] = int16_t(e); y0 = std::min(y0, y); y1 = std::max(y1, y + 1); } }
    s.y0 = y0; s.y1 = y1;
}
static long bad = 0;
static void fail(const char *what, int walk, int step, int y, int x, int a, int b) { if (++bad <= 12) printf("FAIL %s: walk %d step %d row %d column %d: it is %d, not %d\n", what, walk, step, y, x, a, b); }
int main(int argc, char **argv) {
    const int walks = argc > 1 ? atoi(argv[1]) : 400, first = argc > 2 ? atoi(argv[2]) : 0; long pictures = 0, freshOnes = 0;
    for (int walk = first; walk < first + walks; ++walk) {
        seed = uint32_t(walk) * 7919u + 17; for (auto &f : back) for (auto &p : f) p = uint16_t(0x8000 | rnd(32768));
        const bool two = rnd(3) == 0, clipped = rnd(3) != 0; const int count = 1 + (rnd(3) == 0) + (rnd(6) == 0), twoHoles = count > 1 && rnd(2);
        for (Side *s : {&A, &B}) { memcpy(s->stage, back, sizeof back); memset(s->room, 0xA5, sizeof s->room); for (int y = 0; y < SHt; ++y) { s->cov.x0[y] = 192; s->cov.x1[y] = 0; } }
        ka = {}; kb = {}; ka.strength = A.room; kb.strength = B.room; memset(ka.from, 7, sizeof ka.from); memset(kb.from, 7, sizeof kb.from);
        Body b[3]; for (auto &q : b) q = {90.f + rnd(80), 50.f + rnd(50), 15.f + rnd(45), 15.f + rnd(45), rnd(628) / 100.f, 0};
        int height = rnd(4096), presence = rnd(2) ? 4096 : rnd(4097); const float pace = rnd(3) ? .004f : .08f;
        for (int step = 0; step < 40; ++step) {
            for (auto &q : b) { q.turn += pace * (rnd(100) - 30) / 30; q.x += pace * (rnd(200) - 100); q.y += pace * (rnd(200) - 100); q.w = std::clamp(q.w + pace * (rnd(200) - 100), 2.f, 90.f); q.skew = std::clamp(q.skew + pace * (rnd(200) - 100) / 100, -.4f, .4f); }
            if (rnd(14) == 0) b[rnd(3)] = {rnd(256) * 1.f, rnd(152) * 1.f, 2.f + rnd(80), 2.f + rnd(80), rnd(628) / 100.f, 0};
            if (rnd(4) == 0) height = std::clamp(height + rnd(400) - 200, 0, 4096);
            if (rnd(6) == 0) presence = std::clamp(presence + rnd(1200) - 600, 0, 4096);
            if (rnd(9) == 0) {                                 // somebody else drew: where `cov` says, and nowhere else
                ++freshOnes; ka.valid = kb.valid = false; for (int y = 0; y < SHt; ++y) { const int l = rnd(3) ? rnd(100) : 192, h = l < 192 ? l + rnd(92) : 0; for (Side *s : {&A, &B}) { s->cov.x0[y] = int16_t(l); s->cov.x1[y] = int16_t(h); } for (int f = 0; f < 2; ++f) for (int x = 0; x < SW; ++x) { const uint16_t p = x >= l + 32 && x < h + 32 ? uint16_t(0x8000 | rnd(32768)) : back[f][y * SW + x]; A.stage[f][y * SW + x] = B.stage[f][y * SW + x] = p; } }
                for (auto &w : A.room) w = uint32_t(rnd(1 << 24)) * 257u; memcpy(B.room, A.room, sizeof B.room);
            }
            static Shape s[3]; for (int i = 0; i < count; ++i) { outline(b[i], s[i]); if (clipped) for (int y = 0; y < SHt; ++y) { s[i].x0[y] = std::max<int16_t>(s[i].x0[y], 33); s[i].x1[y] = std::min<int16_t>(s[i].x1[y], 223); if (s[i].x0[y] >= s[i].x1[y]) { s[i].x0[y] = SW; s[i].x1[y] = 0; } } }
            const Law l = law(height, presence, Behind); StageUnder::Hole h[2] = {{s[0].y0, s[0].y1, s[0].x0, s[0].x1}, {s[1].y0, s[1].y1, s[1].x0, s[1].x1}}; const bool over = rnd(12) == 0; const int holes = rnd(20) == 0 ? 0 : 1 + twoHoles;
            StageUnder::Target ta{A.stage[0], two ? A.stage[1] : nullptr, back[0], two ? back[1] : nullptr, 32, &A.cov}, tb{B.stage[0], two ? B.stage[1] : nullptr, back[0], two ? back[1] : nullptr, 32, &B.cov};
            if (clipped) { ta.clip0 = tb.clip0 = 32; ta.clip1 = tb.clip1 = 224; } ta.over = over;
            memcpy(before, A.stage, sizeof before); StageUnder::lay(ta, s, count, l, h, holes, ka); ++pictures;
            memcpy(B.stage, back, sizeof back); for (int y = 0; y < SHt; ++y) { B.cov.x0[y] = 192; B.cov.x1[y] = 0; } kb.valid = false; StageUnder::lay(tb, s, count, l, h, holes, kb);   // from nothing
            for (int y = 0; y < SHt; ++y) {
                const int left = A.cov.x0[y], end = A.cov.x1[y]; const bool sent = y >= ta.rowFirst && y <= ta.rowLast;
                for (int x = 0; x < SW; ++x) for (int f = 0; f < 1 + two; ++f) {
                    const uint16_t p = A.stage[f][y * SW + x]; if (x >= 32 && x < 224 && !(x - 32 >= left && x - 32 < end) && p != back[f][y * SW + x]) fail("lies outside what is covered", walk, step, y, x, p, back[f][y * SW + x]);
                    if (p != before[f][y * SW + x] && !(sent && x >= ta.colFirst && x < ta.colEnd)) fail("is not sent", walk, step, y, x, p, before[f][y * SW + x]);
                }
                bool cut[32] = {}; for (int i = 0; i < holes; ++i) if (y >= h[i].y0 && y < h[i].y1 && h[i].x0[y] < h[i].x1[y]) for (int g = (h[i].x0[y] + 7) >> 3; g < h[i].x1[y] >> 3; ++g) cut[g] = true;
                for (int x = 0; x < SW; ++x) { if (cut[x >> 3]) continue;
                    for (int f = 0; f < 1 + two; ++f) if (A.stage[f][y * SW + x] != B.stage[f][y * SW + x]) fail("dot", walk, step, y, x, A.stage[f][y * SW + x], B.stage[f][y * SW + x]);
                    if (x >> 3 >= ka.body0[y] && x >> 3 < ka.body1[y]) { const int p = reinterpret_cast<uint8_t *>(A.room)[y * SW + x], q = reinterpret_cast<uint8_t *>(B.room)[y * SW + x]; if (p != q) fail("strength", walk, step, y, x, p, q); }
                }
                // the body: anywhere in the groups it may touch
                if (ka.body0[y] < ka.body1[y]) { int a = 256, e = 0; for (int i = 0; i < count; ++i) for (int q = std::max(0, y - 1); q < std::min(SHt, y + 2); ++q) if (q >= s[i].y0 && q < s[i].y1 && s[i].x0[q] < s[i].x1[q]) { a = std::min<int>(a, s[i].x0[q]); e = std::max<int>(e, s[i].x1[q]); }
                    for (int x = std::max(0, a - 1); x < std::min(SW, e + 1); ++x) for (int f = 0; f < 1 + two; ++f) A.stage[f][y * SW + x] = B.stage[f][y * SW + x] = uint16_t(0x8000 | rnd(32768)); }
            }
        }
    }
    printf("%s: %ld pictures, %ld of them after another painter, %ld differences\n", bad ? "FAIL" : "PASS", pictures, freshOnes, bad); return bad != 0;
}
