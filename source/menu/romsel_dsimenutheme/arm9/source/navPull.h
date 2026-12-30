#pragma once
// A GAME'S PICTURE IS SUCKED INTO THE SLOT, and the slot gives back its cartridge (the owner, 26 Dec 2026, of a film in three
// paces: "2 is fine"). Four beats, each the cause of the next: the slot opens and the picture tightens towards it; it is pulled
// in, slow and then fast, and the slot snaps shut on its upper edge; the slot bulges in three pushes, each higher than the
// last; it crouches and throws the cartridge out. The rest is the scene's (navEnding.h).
//
// The picture is a net of 12 by 10 pieces. Where its points are comes from the drawing itself (navPullTables.h); each refresh
// is laid row by row: backdrop, the slot's light, its back, the picture's shadow, the picture, the slot's front.
//
// Pure: no platform calls.
#include "navEnding.h"
#include "navPullTables.h"

#ifndef PULL_MARK
#define PULL_MARK(k)
#endif
namespace NavPull {
using NavEnding::Shot; using NavEnding::Stage; using NavEnding::Sent; using NavEnding::Layer; using u16 = uint16_t; using u32 = uint32_t;
using NavEnding::Width; using NavEnding::Height; namespace P = NavEnding::P;
constexpr int Gone = int(sizeof(Slots) / sizeof(Slots[0])), Up = 8, High = 64;       // the slot is up, or away again, in Up refreshes; High: all of it
constexpr int NX = 12, NY = 10, Points = (NX + 1) * (NY + 1), MouthX = 2040, MouthY = 3008;
constexpr u32 Mask = 0x03E07C1F;                                         // a colour spread over a word: room for sums and for a weight of 32
inline u32 spread(u32 c) { return (c | c << 16) & Mask; }
inline u16 pack(u32 s) { return u16(s | s >> 16 | 0x8000); }
inline u16 mixed(u16 a, u16 b, int k) { return k <= 0 ? a : pack(((spread(a) * u32(32 - k) + spread(b) * u32(k)) >> 5) & Mask); }   // k of 32
inline int root(u32 v) { u32 r = 0; for (u32 b = 1u << 24; b; b >>= 2) if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; return int(r); }   // up to 2^26

// ---- the slot between the screens
struct Slot {
    static constexpr int From = 52, To = 204; SlotAt a{}; int16_t top[To - From], lip[To - From], round[To - From]; uint16_t aside[88]; int16_t brink[88]; int reach = 0, shineFrom = 256, shineTo = 0, shineUp = 0, first = 192;   // 1/16 dot: its upper edge, where its front begins
    static SlotAt at(int t) { return t < 0 ? SlotAt{64, 0, 0, 0, 0, 0, 0} : t < Gone ? Slots[t] : SlotAt{}; }
    GAME_CASE_ARM void set(const SlotAt &s) {
        a = s; first = 192; shineUp = 0; if (!s.up) return; const int wide = 66 * 64 + 7 * s.flat, tall = 13 * 64 * 16 - 40 * s.flat, high = 192 * 16; int least = high;    // wide: 1/64 dot; tall: 1/1024
        for (int x = From; x < To; ++x) {
            const int far = std::abs(2 * x + 1 - 255) * 32, d = far * 64 / wide; int16_t &t = top[x - From], &l = lip[x - From];
            if (d >= 64) { t = l = 4095; continue; }
            const int off = std::min(111, std::abs((2 * x + 1 - 255) * 2 - s.at) >> 2), up = (tall >> 6) + (s.bulge * 2 * Hump[off] * Middle[d] >> 16);
            t = int16_t(high + s.give * 16 - (up * s.up >> 6) + Edge[d] * s.up / 64); const int e = std::min(64, d * 69 >> 6), rim = 256 - Curve[e];
            l = int16_t(t + 35 + (e < 64 ? (s.open * 13 * rim >> 10) + 14 : 0)); least = std::min<int>(least, t);
        }
        first = least >> 4;
        if (const int much = std::min(224, s.bulge * 2)) for (int x = From; x < To; ++x) round[x - From] = int16_t((112 - (top[std::min(x + 3, 188) - From] - top[std::max(x - 3, 66) - From]) * 8 / 5) * much / 224);   // how its front is lit where it bulges
        if (s.light) for (int i = 0; i < 88; ++i) { const int dx = std::max(0, std::abs(2 * (41 + 2 * i) - 256) * 8 - s.at * 2 - 640) * 13 >> 4; aside[i] = uint16_t(std::min(65535, dx * dx >> 4)); brink[i] = top[std::clamp(41 + 2 * i, 66, 188) - From]; }
        // As far as one of its dots changes at all, and no further is anything laid, copied or sent for it.
        shineFrom = 256; shineTo = shineUp = reach = 0; if (!s.light) return; reach = 200; while (reach && Glow[reach - 1] * s.light >> 5 < 10) --reach;
        while (shineUp < 40 && (shineUp * shineUp * 256 >> 4) >> 7 < reach) ++shineUp;
        for (int i = 0; i < 88; ++i) if (aside[i] >> 7 < reach) shineFrom = std::min(shineFrom, 40 + 2 * i), shineTo = 42 + 2 * i;
    }
    bool light() const { return a.light; }
    // What stands behind the thing that goes through it, what stands before it, or both at once where nothing goes through.
    enum Part { Back = 1, Front = 2, Both = 3 };
    template <int Which> GAME_CASE_ARM __attribute__((noinline)) void lay(u16 *line, int y, int noFrom = 256, int noTo = 0) const {   // Back, Both: not on dots noFrom to noTo. Front: only there
        if (y < first) return; const int m = y * 16 + 8; constexpr u16 Rim = 0xE2D5, Body = 0xA928, Low = 0x9CC5, Face = 0xC1EE, Dark = 0x8821; u32 rim = Rim; asm("" : "+r"(rim));   // spread out by the compiler it would be a number that the image check takes for an address
        const u16 inside = a.light ? mixed(Dark, 0xD3DF, a.light / 2) : Dark; const bool bulges = a.bulge * 2 > 0; const u16 body = m > 3046 ? Low : Body;
        const int x0 = Which == Front ? std::max<int>(From, noFrom) : From, x1 = Which == Front ? std::min<int>(To, noTo) : To; const int16_t *t = top + x0 - From, *l = lip + x0 - From; u16 *to = line + x0;
        for (int x = x0; x < x1; ++x, ++t, ++l, ++to) {
            if (m < *l) { if constexpr ((Which & Back) != 0) { const int in = m - *t; if (in >= 0 && (x < noFrom || x >= noTo)) *to = in < 18 ? Rim : in < 35 ? Body : inside; } continue; }
            if constexpr ((Which & Front) != 0) {
                const int in = m - *l; if (*t > m) continue; if (in < 18) { *to = Face; continue; }
                if (bulges && body == Body) { const int k = round[x - From] * Glow[std::min(199, in * in >> 11)] >> 10; *to = k > 0 ? mixed(Body, u16(rim), std::min(32, k)) : Body; } else *to = body;
            }
        }
    }
    // Its light on the wall above it: two dots together, their grain apart. Not on dots noFrom to noTo: something stands before it there.
    GAME_CASE_ARM __attribute__((noinline)) void shine(u16 *line, int y, int noFrom = 256, int noTo = 256) const {
        if (!a.light || y < first - shineUp) return; const int light = a.light, foot = y * 16, low = (y & 1) * 2, grain = (y & 1) * 4, parts[2][2] = {{shineFrom, std::min(shineTo, noFrom)}, {std::max(shineFrom, noTo), shineTo}};
        for (const auto &part : parts) for (int x = part[0]; x < part[1]; ) {
            const int i = (x - 40) >> 1, end = std::min(part[1], 42 + 2 * i), over = brink[i] - foot; if (over <= 0 || over > 640) { x = end; continue; }
            const int r = ((over * over >> 4) + aside[i]) >> 7; if (r >= reach) { x = end; continue; } const int k = (Glow[r] * light >> 5) + low;
            for (; x < end; ++x) { const int d = (k + (x & 1 ? 4 - grain : grain)) >> 4; if (d > 0) line[x] = pack((spread(line[x]) * u32(32 - d) + Mask * u32(d)) >> 5 & Mask); }
        }
    }
};

#include "navPullAir.h"

// ---- the picture as a net
// Laid by its thirteen COLUMNS: each runs down the screen from the picture's upper edge to its lower one, and a row of the screen
// meets each of them once. Between two of them the picture is a straight line of itself. So a row costs twelve short runs and no
// piece has to be cut up anew (240 triangles and four looks a dot took 720 lines of the 145 there are; Z4/pull, 26 Dec 2026).
// A run of n dots wholly inside the picture, two looks a dot. `p`: where the first look is, 8.8 of the picture across and 8.8 down in one
// word; `d`: from dot to dot; `o`: from the first look to the second; `wide`: bytes from one of its rows to the next; `l`: light, 24.8 of 32.
struct Run { int n; u32 p, d, o; const u16 *dots; int wide, l, dl; };
#ifdef __arm__
#define NAV_PULL_LOOKS "add r12, r2, r4\n and r10, lr, r2, lsr #8\n and r11, lr, r12, lsr #8\n smlabb r10, r10, r6, r5\n smlabb r11, r11, r6, r5\n add r10, r10, r2, lsr #23\n add r11, r11, r12, lsr #23\n bic r10, r10, #1\n bic r11, r11, #1\n ldrh r10, [r10]\n ldrh r11, [r11]\n add r2, r2, r3\n"
__attribute__((naked, noinline, target("arm"))) inline void runPlain(u16 *, const Run &) {
    asm("push {r4-r11, lr}\n ldmia r1, {r1-r6}\n mov lr, #255\n mov r9, #0x7B00\n orr r9, r9, #0xDE\n"
        "1: " NAV_PULL_LOOKS " eor r12, r10, r11\n and r10, r10, r11\n and r12, r12, r9\n add r10, r10, r12, lsr #1\n strh r10, [r0], #2\n subs r1, r1, #1\n bne 1b\n pop {r4-r11, pc}\n");
}
__attribute__((naked, noinline, target("arm"))) inline void runLit(u16 *, const Run &) {
    asm("push {r4-r11, lr}\n ldmia r1, {r1-r8}\n mov lr, #255\n mov r9, #0x03E00000\n orr r9, r9, #0x7C00\n orr r9, r9, #0x1F\n"
        "1: " NAV_PULL_LOOKS " orr r10, r10, r10, lsl #16\n orr r11, r11, r11, lsl #16\n and r10, r9, r10\n and r11, r9, r11\n add r10, r10, r11\n and r10, r9, r10, lsr #1\n mov r11, r7, asr #8\n mul r12, r10, r11\n"
        " add r7, r7, r8\n and r10, r9, r12, lsr #5\n orr r10, r10, r10, lsr #16\n orr r10, r10, #0x8000\n strh r10, [r0], #2\n subs r1, r1, #1\n bne 1b\n pop {r4-r11, pc}\n");
}
// One look a dot, at its middle: for a picture as good as in its own size.
__attribute__((naked, noinline, target("arm"))) inline void runOnce(u16 *, const Run &) {
    asm("push {r4-r6, r10, lr}\n ldmia r1, {r1-r6}\n add r2, r2, r4, lsr #1\n mov lr, #255\n"
        "1: and r10, lr, r2, lsr #8\n smlabb r10, r10, r6, r5\n add r10, r10, r2, lsr #23\n bic r10, r10, #1\n ldrh r10, [r10]\n add r2, r2, r3\n subs r1, r1, #1\n strh r10, [r0], #2\n bne 1b\n pop {r4-r6, r10, pc}\n");
}
#else
inline void runOnce(u16 *to, const Run &r) { u32 p = r.p + (r.o >> 1); for (int i = 0; i < r.n; ++i, p += r.d) to[i] = u16(r.dots[(p >> 8 & 255) * (r.wide / 2) + (p >> 24)] | 0x8000); }
inline u32 twoLooks(const Run &r, u32 p, u32 &b) { auto at = [&](u32 q) { return u32(r.dots[(q >> 8 & 255) * (r.wide / 2) + (q >> 24)]); }; b = at(p + r.o); return at(p); }
inline void runPlain(u16 *to, const Run &r) { u32 p = r.p, b; for (int i = 0; i < r.n; ++i, p += r.d) { const u32 a = twoLooks(r, p, b); to[i] = u16((a & b) + ((a ^ b) & 0x7BDE) / 2); } }
inline void runLit(u16 *to, const Run &r) { u32 p = r.p, b; for (int i = 0; i < r.n; ++i, p += r.d) { const u32 a = twoLooks(r, p, b); to[i] = pack(((spread(a) + spread(b)) / 2 & Mask) * u32((r.l + r.dl * i) >> 8) >> 5 & Mask); } }
#endif
struct Column { int x, dx, v, dv, l, dl; int16_t end, j; };              // where the middle of this row meets it: 16.16 dots, 16.16 of the picture, light 8 bits behind the point
struct Over { uint16_t of[512]; constexpr Over() : of{} { for (int i = 1; i < 512; ++i) of[i] = uint16_t(std::min(65535, ((1 << 21) / (2 * i + 1)))); } }; inline constexpr Over OverWide;   // 65536 over a run of so many sixteenths of a dot and a half
using NavEnding::copyRow; using NavEnding::Eight;
struct Net {
    struct Point { int16_t x, y; } at[Points]; int16_t light[Points]; Column col[NX + 1]; int begins, ends; 
    Air air; u32 breeze = 0; const u16 *dots; int w, h, scale;                                    // the picture; scale: its size of 4096 of the drawing's, seen from the mouth
    static constexpr int Glides = 14; bool other = false, once = false; int left = 0, right = 0, top = 0, foot = 0;   // it stands elsewhere, in another size (quick swap's): its sides against the drawing's, 1/16 dot, gone after so many refreshes
    // Its rim has places without a dot, where a shot of a card is a little round: filled from beside them.
    // keeps: it stays as large as it is, and is drawn that much smaller than the drawing's (a card of quick swap's lower page).
    void take(const Shot &s, bool keeps = false) {
        dots = s.dots; w = s.w; h = s.h; scale = s.w * 4096 / 136;
        const auto rest = [&](int at, int mouth) { return keeps ? mouth + ((at - mouth) * scale >> 12) : at; };
        left = (s.x0 + Stage::Left) * 16 - rest(RestX[0], MouthX); right = (s.x0 + Stage::Left + w) * 16 - rest(RestX[NX], MouthX); top = (s.y0 + Stage::Top) * 16 - rest(RestY[0], MouthY); foot = (s.y0 + Stage::Top + h) * 16 - rest(RestY[Points - 1], MouthY);
        other = keeps || std::max({std::abs(left), std::abs(right), std::abs(top), std::abs(foot)}) > 160; if (other && !keeps) scale = 4096;
        air.stir(breeze, scale);
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (!(s.dots[y * w + x] & 0x8000)) { const u16 c = s.dots[(y ? y - 1 : 1) * w + x]; s.dots[y * w + x] = c & 0x8000 ? c : x ? s.dots[y * w + x - 1] : 0xFFFF; }
    }
    template <class Trig> GAME_CASE_ARM void bend(const Trig &trig, int t) {
        const int taut = Taut[t], wild = Wild[t], shiver = Shiver[t], sunk = Sunk[t], beat = t * 3236, slow = trig.sin(t * 2608 & 32767); loose = t < 9 ? 32768 : 65536; once = other && t < 10;
        const int glides = other && t < Glides ? 4096 - NavEnding::ease(t, 0, Glides) : 0;
        for (int j = 0, n = 0; j <= NY; ++j) for (int i = 0; i <= NX; ++i, ++n) {
            int x, y; const int u = i - 6;                               // of 6
            if (!sunk) x = RestX[n] + (TautX[n] * taut >> 12), y = RestY[n] + (TautY[n] * taut >> 12);
            else {
                const int way = 4096 - int((int64_t(sunk - (sunk * (Lag[n] * Lags[t] >> 12) >> 12)) * PerWay[n]) >> 14), q = root(u32(std::min(4096, std::abs(way))) << 12);
                if (way > 0) {
                    const int k = q >> 6, narrow = Narrows[k] + ((k < 64 ? Narrows[k + 1] - Narrows[k] : 0) * (q & 63) >> 6), r = Far[n] * q >> 12;
                    const int a = Way[n] - (Way[n] * ((4096 - narrow) * (40 - std::abs(u)) / 40) >> 12);
                    const int wave = (320 * (q * (4096 - q) >> 12) >> 12) * trig.sin((r * 365 / 16 + beat + u * 695) & 32767) + ((80 * u * u * u * (NY - j) / (216 * NY)) * slow);
                    x = MouthX + (r * trig.sin(a & 32767) >> 12) + ((wave >> 12) * wild >> 12) + (u * 80 * (4096 - q) / 6 >> 12); y = MouthY - (r * trig.cos(a & 32767) >> 12);
                } else x = MouthX + u * 80 / 6, y = MouthY + (Far[n] * (q * 11 >> 4) >> 12);
            }
            if (shiver) x -= (shiver * trig.sin((t * 11995 + j * 2086) & 32767) >> 12) * 11 * j / NY >> 12, y += (shiver * trig.sin((t * 15125 + u * 2608) & 32767) >> 12) * 8 * j / NY >> 12;
            if (scale != 4096) x = MouthX + ((x - MouthX) * scale >> 12), y = MouthY + ((y - MouthY) * scale >> 12);
            if (glides) x += (left + (right - left) * i / NX) * glides >> 12, y += (top + (foot - top) * j / NY) * glides >> 12;
            at[n] = {int16_t(x), int16_t(std::min(y, 6000))};
        }
        const int step = 181 * scale >> 12;                              // a piece's width at rest
        for (int j = 0, n = 0; j <= NY; ++j) for (int i = 0; i <= NX; ++i, ++n) {
            const int a = i ? n - 1 : n, b = i < NX ? n + 1 : n, wide = std::abs(at[b].x - at[a].x), narrow = std::clamp(4096 - wide * 4096 / (step * (b - a)), 0, 4096);
            int l = 32 * 256 + (wild * trig.sin(((MouthY - at[n].y) * 365 / 16 + beat + 6258 + (i - 6) * 1565) & 32767) >> 12) * 1065 / 4096 - ((wild * narrow >> 12) * Sway[i] * 1638 >> 20) - (taut * Sway[i] * j * j / 100 * 410 >> 20);
            light[n] = int16_t(std::clamp(l, 0, 32 * 256));
        }
        
    }
    GAME_CASE_ARM __attribute__((noinline)) void segment(int i, int j, int y) {                       // column i from its point j on, as row y meets it
        Column &c = col[i]; const Point &p = at[j * (NX + 1) + i], &q = at[(j + 1) * (NX + 1) + i]; const int dy = std::max(1, q.y - p.y), past = y * 16 + 16 - p.y, per = (1 << 24) / dy;
        c.dx = std::clamp(int(int64_t(q.x - p.x) * per >> 8), -(24 << 16), 24 << 16); c.dv = int(int64_t(h * 65536 / NY) * per >> 20); c.dl = int(int64_t(light[(j + 1) * (NX + 1) + i] - light[j * (NX + 1) + i]) * per >> 12);
        c.x = p.x * 4096 + int(int64_t(c.dx) * past >> 4); c.v = j * h * 65536 / NY + int(int64_t(c.dv) * past >> 4); c.l = light[j * (NX + 1) + i] * 256 + int(int64_t(c.dl) * past >> 4);
        c.j = int16_t(j); c.end = int16_t(q.y >> 4);
    }
    GAME_CASE_ARM __attribute__((noinline)) int pointAt(int i, int y) const { int j = 0; while (j < NY - 1 && at[(j + 1) * (NX + 1) + i].y <= y * 16 + 16) ++j; return j; }
    // Above its first point and below its last a column runs beside the neighbour that is still there: so the picture's own upper and
    // lower edge between the two is the straight line it is in the drawing.
    struct Beside { int8_t whom; int x, v, l; } up[NX + 1], down[NX + 1]; int8_t firstUp[NX + 1], firstDown[NX + 1]; int allThere, oneGone;
    GAME_CASE_ARM __attribute__((noinline)) void columns() {
        const Point *const low = at + NY * (NX + 1); int top = 192 * 16, last = 0, all = 0, gone = 32767;
        for (int i = 0; i <= NX; ++i) top = std::min<int>(top, at[i].y), all = std::max<int>(all, at[i].y), last = std::max<int>(last, low[i].y), gone = std::min<int>(gone, low[i].y), firstUp[i] = firstDown[i] = int8_t(i);
        begins = std::max(0, (top >> 4) - 2) & ~1; ends = std::min(192, ((last >> 4) + 3) & ~1); allThere = all >> 4; oneGone = (gone >> 4) - 1;
        for (int k = 1; k <= NX; ++k) {                                     // whoever is there first, first
            for (int m = k; m > 0 && at[firstUp[m]].y < at[firstUp[m - 1]].y; --m) std::swap(firstUp[m], firstUp[m - 1]);
            for (int m = k; m > 0 && low[firstDown[m]].y > low[firstDown[m - 1]].y; --m) std::swap(firstDown[m], firstDown[m - 1]);
        }
        for (int i = 0; i <= NX; ++i) {
            const int a = std::max(0, i - 1), b = std::min(NX, i + 1), n = at[a].y <= at[b].y ? a : b, m = low[a].y >= low[b].y ? a : b;
            up[i].whom = down[i].whom = int8_t(i);
            if (at[n].y < at[i].y) {                                        // where that one is as this one begins
                int j = 0; while (j < NY - 1 && at[(j + 1) * (NX + 1) + n].y <= at[i].y) ++j; const Point &p = at[j * (NX + 1) + n], &q = at[(j + 1) * (NX + 1) + n]; const int f = (at[i].y - p.y) * 4096 / std::max(1, q.y - p.y);
                up[i] = {int8_t(n), at[i].x * 4096 - (p.x * 4096 + (q.x - p.x) * f), -(h * 16 / NY * (j * 4096 + f)), light[i] * 256 - (light[j * (NX + 1) + n] * 256 + ((light[(j + 1) * (NX + 1) + n] - light[j * (NX + 1) + n]) * f >> 4))};
            }
            if (low[m].y > low[i].y) down[i].whom = int8_t(m), down[i].x = 0x7FFFFFFF;
            segment(i, pointAt(i, begins), begins);
        }
        if (begins < allThere) above(begins);
    }
    GAME_CASE_ARM __attribute__((noinline)) void above(int y) {
        for (int k = 0; k <= NX; ++k) { const int i = firstUp[k]; if (y * 16 + 16 >= at[i].y || up[i].whom == i) continue; const Column &n = col[up[i].whom]; Column &c = col[i]; c.x = n.x + up[i].x; c.v = n.v + up[i].v; c.l = n.l + up[i].l; c.dx = n.dx; c.dv = n.dv; c.dl = n.dl; c.end = int16_t(at[i].y >> 4); c.j = -1; }
    }
    GAME_CASE_ARM __attribute__((noinline)) void below(int y) {
        const Point *const low = at + NY * (NX + 1);
        for (int k = 0; k <= NX; ++k) {
            const int i = firstDown[k]; Beside &d = down[i]; if (y * 16 + 16 < low[i].y || d.whom == i) continue; const Column &n = col[d.whom]; Column &c = col[i];
            if (d.x == 0x7FFFFFFF) { const int past = y * 16 + 16 - low[i].y; d.x = low[i].x * 4096 - (n.x - int(int64_t(n.dx) * past >> 4)); d.v = h * 65536 - (n.v - int(int64_t(n.dv) * past >> 4)); d.l = light[NY * (NX + 1) + i] * 256 - (n.l - int(int64_t(n.dl) * past >> 4)); }
            c.x = n.x + d.x; c.v = n.v + d.v; c.l = n.l + d.l; c.dx = n.dx; c.dv = n.dv; c.dl = n.dl;
        }
    }
    u32 look(int u, int v) const { return dots[std::clamp(v >> 8, 0, h - 1) * w + std::clamp(u >> 8, 0, w - 1)]; }
    // Is the column in the middle where the straight line between the outer two has it: to a quarter of a dot, of the picture's dot, and of
    // a step of light? In the narrow neck, where a dot is many of the picture's, only the first counts.
    GAME_CASE_ARM bool even(const Column &a, const Column &m, const Column &b) const {
        const int Even = loose; if (u32(2 * m.x - a.x - b.x + Even) > 2 * u32(Even)) return false;
        return b.x - a.x < 4 << 16 || (u32(2 * m.v - a.v - b.v + Even) <= 2 * u32(Even) && u32(2 * m.l - a.l - b.l + Even) <= 2 * u32(Even));
    }
    int loose = 32768;                                                      // that quarter; a half where the picture races by three dots a refresh and more
    // TWO ROWS of the screen, y and y + 1, are worked out together, at the line between them: a cell is what lies between two columns (or
    // more, where they lie evenly). All 24.8: where its dot x0 is in the picture, and by how much that changes a dot across and a row down.
    // The whole net is worked out before anything is drawn: Home has no fast memory of its own, and the picture's dots would throw the
    // columns out of the 4 KB cache after every row.
    struct alignas(4) Cell { int16_t x0, from, to, u, v, l, ux, vx, uy, vy, lx, ou, ov, near; int over; };   // 32 bytes, written as one block (a store that misses Home's cache costs 32 clocks, however small)
    // the outermost reach as far as the row does. over: 0, if it hides both rows wholly; else 65536 * 32 / how much of the picture one dot is; near: half of that
    struct Pair { int16_t cell, cells; int xLeft, xRight; int dLeft, dRight; int16_t halfLeft, halfRight; uint16_t overLeft, overRight; bool full; int8_t shift; } pair[96];   // half: 1/256 dot; shift: half rows from the middle of the two to the line it was worked out at
    Cell cell[96 * 8]; int used;
    GAME_CASE_ARM __attribute__((noinline)) void lines() {
        used = 0; const int step = w * 256 / NX, tall = h << 8; int8_t cut[NX + 1]; int cuts = 0;                                   // the columns the cells begin and end at: anew every eight rows
        int stood = begins, anew = begins; bool calm = false;
        for (int y = begins; y < ends;) {                                   // where the net goes down quietly, four rows by one line in their middle: between its points it is straight anyway
            const bool four = calm && y >= allThere && y + 4 <= std::min(oneGone, ends) && !(y & 1); const int mid = y + four, by = mid - stood; stood = mid;
            Pair &q = pair[y / 2]; if (y > begins) for (Column &c : col) { if (mid >= c.end && c.j < NY - 1) { const int i = int(&c - col); segment(i, pointAt(i, mid), mid); } else c.x += c.dx * by, c.v += c.dv * by, c.l += c.dl * by; }
            if (y > begins && mid < allThere) above(mid);
            if (mid >= oneGone) below(mid);
            if (y >= anew) { anew = y + 8; cuts = 0; for (int i = 0; i < NX;) { cut[cuts++] = int8_t(i); i += i <= NX - 4 && even(col[i], col[i + 2], col[i + 4]) && even(col[i], col[i + 1], col[i + 2]) && even(col[i + 2], col[i + 3], col[i + 4]) ? 4 : i <= NX - 2 && even(col[i], col[i + 1], col[i + 2]) ? 2 : 1; } cut[cuts] = NX; }
            int from = 0, to = cuts, least = col[0].v, most = least, x0 = col[0].x, x1 = col[NX].x;                                      // just above the slot the net folds over itself: only what lies between the two outermost
            for (int m = 0; m <= cuts; ++m) { const Column &c = col[cut[m]]; if (c.x < x0) x0 = c.x, from = m; if (c.x > x1) x1 = c.x, to = m; if (c.v < least) least = c.v; if (c.v > most) most = c.v; }
            const Column &left = col[cut[from]], &right = col[cut[to]]; const int wa = std::max(65536, std::abs(left.dx)), wz = std::max(65536, std::abs(right.dx)); const bool deep = least >= 12 << 16 && most <= (h - 12) << 16; bool full = true;
            Cell *k = cell + used, *const stop = cell + 96 * 8;
            for (int m = from; m < to && k < stop; ++m) {
                const Column &a = col[cut[m]], &b = col[cut[m + 1]]; const int first = m == from ? 0 : (a.x + 32767) >> 16, last = m + 1 == to ? 256 : (b.x + 32767) >> 16, wide = b.x - a.x; if (wide <= 0 || first >= last) continue;
                const int at0 = (a.x + 32767) >> 16, per = wide < 4096 ? 65535 : wide < 32 << 16 ? OverWide.of[wide >> 12] : wide < 64 << 16 ? OverWide.of[wide >> 13] >> 1 : OverWide.of[std::min(511, wide >> 14)] >> 2, av = a.v >> 8, bv = b.v >> 8, al = a.l >> 8, sx = std::clamp(a.dx >> 8, -2048, 2048), sv = a.dv >> 8, off = (at0 * 65536 + 32768 - a.x) >> 8;
                const int ux = step * (cut[m + 1] - cut[m]) * per >> 16, vx = (bv - av) * per >> 16, lx = ((b.l >> 8) - al) * per >> 16, uy = std::clamp(-(ux * sx >> 8), -32768, 32767), vy = std::clamp(sv - (vx * sx >> 8), -32768, 32767); int over = 0, near = 0;
                if (!deep) {
                    const int g = std::max({std::abs(vx), std::abs(vy), 128}); near = g + 16; if (std::max(av, bv) <= -near || std::min(av, bv) >= tall + near) { full = false; continue; }
                    if (std::min(av, bv) < near || std::max(av, bv) > tall - near) over = 65536 * 32 / g, near = std::min(32767, g / 2 + 16), full = false;
                }
                const Cell one{int16_t(at0), int16_t(first), int16_t(last), int16_t(cut[m] * step + (ux * off >> 8)), int16_t(av + (vx * off >> 8)), int16_t(al + (lx * off >> 8)), int16_t(ux), int16_t(vx), int16_t(uy), int16_t(vy), int16_t(lx), int16_t((ux + uy) * 7 >> 5), int16_t((vx + vy) * 7 >> 5), int16_t(near), over};
                *reinterpret_cast<Eight *>(k++) = reinterpret_cast<const Eight &>(one);
            }
            q = {int16_t(used), 0, left.x, right.x, left.dx, right.dx, int16_t(wa >> 9), int16_t(wz >> 9), OverWide.of[wa >> 12], OverWide.of[wz >> 12], full, int8_t(four ? -2 : 0)};
            q.cells = int16_t(k - cell - used); used = int(k - cell);
            calm = deep && std::abs(left.dx) < 3 << 15 && std::abs(right.dx) < 3 << 15; if (four) pair[y / 2 + 1] = q, pair[y / 2 + 1].shift = 2; y += four ? 4 : 2;
        }
    }
    struct Span { int from, to, in, out, xLeft, xRight; };                  // dots a row touches; dots inside both its sides; and those
    GAME_CASE_ARM Span span(const Pair &q, int half) const {                // `half`: half rows from the line it was worked out at
        const int a = q.xLeft + (q.dLeft * half >> 1), b = q.xRight + (q.dRight * half >> 1), ha = q.halfLeft << 8, hb = q.halfRight << 8; Span s;
        s.from = std::max(0, (a - ha + 32767) >> 16); s.to = std::min(256, (b + hb + 32767) >> 16); s.in = std::max(0, (a + ha + 32767) >> 16); s.out = std::max(s.in, std::min(256, (b - hb + 32768) >> 16)); s.xLeft = a; s.xRight = b; return s;
    }
    // Dots at an edge, n from x on: how much of each the picture covers (of 32). Says in from and to which it covers by half or more.
    GAME_CASE_ARM __attribute__((noinline)) void edge(u16 *line, int x, int n, const Cell &c, const Pair &q, const Span &s, int half, int soft, int &from, int &to) const {
        const int d = x - c.x0, tall = h << 8, near = c.near; int u = c.u + c.ux * d + (c.uy * half >> 1), v = c.v + c.vx * d + (c.vy * half >> 1), l = c.l + c.lx * d + soft;
        if (w > 127 && c.u < -4096) u += 65536; if (h > 127 && c.v < -16384) v += 65536;   // a large picture's places do not fit into 16 bits with a sign
        for (; n > 0; --n, ++x, u += c.ux, v += c.vx, l += c.lx) {
            const int m = x * 65536 + 32768; int k = 32; if (x < s.in) k = std::clamp(16 + ((m - s.xLeft >> 11) * q.overLeft >> 16), 0, 32); if (x >= s.out) k = k * std::clamp(16 + ((s.xRight - m >> 11) * q.overRight >> 16), 0, 32) >> 5;
            if (c.over) { if (v < near) k = k * std::clamp(16 + (std::max(v, -near) * c.over >> 16), 0, 32) >> 5; if (tall - v < near) k = k * std::clamp(16 + (std::max(tall - v, -near) * c.over >> 16), 0, 32) >> 5; }
            if (!k) continue; const u32 one = spread(look(u + c.ou, v + c.ov)), two = spread(look(u - c.ou, v - c.ov)); const u16 dot = pack((((one + two) >> 1 & Mask) * u32(std::clamp(l >> 8, 0, 32)) >> 5) & Mask); line[x] = k >= 32 ? dot : mixed(line[x], dot, k); if (k >= 16) from = std::min(from, x), to = std::max(to, x + 1);
        }
    }
    // Row y + `row` of the two. The dots it covers by half or more: from <= x < to.
    GAME_CASE_ARM __attribute__((noinline)) void row(u16 *line, const Pair &q, int half, int soft, const Span &s, int &from, int &to) const {
        from = 256; to = 0; const Cell *const end = cell + q.cell + q.cells; int x = s.from;
        for (const Cell *c = cell + q.cell; c < end; ++c) {
            x = std::max<int>(x, c->from); const int e = std::min<int>(c->to, s.to); if (x >= e) continue;
            if (c->over) { edge(line, x, e - x, *c, q, s, half, soft, from, to); x = e; continue; }
            if (x < s.in) { const int n = std::min(e, s.in) - x; edge(line, x, n, *c, q, s, half, soft, from, to); x += n; }
            const int n = std::min(e, s.out) - x;
            if (n > 0) {
                const int d = x - c->x0, uy = c->uy * half, vy = c->vy * half, l = c->l + c->lx * d; const u32 o = (u32(c->ou) << 16) + u32(c->ov);
                const Run r{n, (u32(c->u + c->ux * d + (uy >> 1)) << 16) + u32(c->v + c->vx * d + (vy >> 1)) - o, (u32(c->ux) << 16) + u32(c->vx), o * 2, dots, w * 2, l + soft, c->lx};
                if (once && l >= 0x1C00 && l + c->lx * n >= 0x1C00) runOnce(line + x, r); else if (l >= 0x1F80 && l + c->lx * n >= 0x1F80) runPlain(line + x, r); else runLit(line + x, r);
                if (from > x) from = x; x += n; to = x;
            }
            if (x < e) edge(line, x, e - x, *c, q, s, half, soft, from, to), x = e;
        }
    }
};

inline const u16 *under(const Stage &st, int Y) { if (st.flip) return st.flip + (191 - Y) * 256; return (Y < Stage::Top ? st.bar : Y < Stage::Top + NavEnding::Height ? st.back : st.rest) + Y * 256; }
inline void also(Sent &s, int x0, int x1, int y) { s.x0 = std::min(s.x0, x0); s.x1 = std::max(s.x1, x1); s.y0 = std::min(s.y0, y); s.y1 = std::max(s.y1, y + 1); }

// What compose() laid last, bodies and shadows: it keeps that in its boxes, not in the stage's rows.
inline void standing(const Stage &st, Stage::Row *bits) {
    auto also = [&](int x0, int x1, int y0, int y1) { if (x0 < x1) for (int y = std::max(0, y0 + Stage::Top); y < std::min(192, y1 + Stage::Top); ++y) bits[y] = {int16_t(std::clamp<int>(x0 + Stage::Left, 0, bits[y].from)), int16_t(std::clamp<int>(x1 + Stage::Left, bits[y].to, 256))}; };
    for (int k = 0; k < st.count; ++k) { const Stage::Box &b = st.box[k]; also(b.x0, b.x1, b.y0, b.y1); also(b.sx0, b.sx1, b.sy0, b.sy1); }
}

// The slot over what compose() has just laid: `through` goes through its mouth (no more than one thing does).
struct SlotRow { const Slot *slot; const Layer *through; int step; };
GAME_CASE_ARM inline void slotRow(void *with, u16 *line, int y) {
    const SlotRow &w = *static_cast<const SlotRow *>(with); const Slot &slot = *w.slot; if (y < slot.first - slot.shineUp) return; int a = 256, b = 256;
    if (const Layer *const l = w.through) {
        const Shot &s = *l->shot; const int v = int(((int64_t(y - Stage::Top) * 256 + 128 - l->y) * w.step >> 8) + int64_t(s.cy) * 256 - int64_t(s.y0) * 65536 >> 16);
        if (v >= 0 && v < s.h && s.row[v].to > s.row[v].from) { a = Stage::Left + int((l->x + int64_t(s.x0 + s.row[v].from) * l->ratio * 256 / 4096 - int64_t(s.cx) * l->ratio / 4096 + 128) >> 8); b = Stage::Left + int((l->x + int64_t(s.x0 + s.row[v].to) * l->ratio * 256 / 4096 - int64_t(s.cx) * l->ratio / 4096 + 128) >> 8); }
    }
    slot.shine(line, y, a, b); ROW_MARK(4); slot.lay<Slot::Both>(line, y, a, b); ROW_MARK(5);
}
// The stage's picture with the slot in it. Its rows are laid anew each time: its light and shape changed since the last refresh.
GAME_CASE_ARM inline Sent withSlot(Stage &st, const Layer *layers, int count, const Slot &slot, const Layer *through) {
    if (!slot.a.up) return NavEnding::compose(st, layers, count);
    const int top = std::max(Stage::Top, slot.first - slot.shineUp); SlotRow row{&slot, through, through ? int(int64_t(65536) * 4096 / through->ratio) : 0}; const NavEnding::Over over{&row, slotRow};
    auto wide = [&](int y) { const bool in = y >= slot.first; return Stage::Row{int16_t(in ? std::min<int>(Slot::From, slot.shineFrom) : slot.shineFrom), int16_t(in ? std::max<int>(Slot::To, slot.shineTo) : slot.shineTo)}; };
    for (int y = top; y < 192; ++y) { const auto w = wide(y); st.bits[y] = {std::min(st.bits[y].from, w.from), std::max(st.bits[y].to, w.to)}; }
    const Sent sent = NavEnding::compose(st, layers, count, &over); for (int y = top; y < 192; ++y) st.bits[y] = wide(y); return sent;
}

// The picture's shadow on dots x0 to x1: three rows of the picture above it, each softened to its sides. At most 11 of 32.
struct Shade { int l, r, much; };                                           // its sides, and how dark it is wholly inside (12 * much >> 7 of 32, 24.8)
__attribute__((noinline)) GAME_CASE_ARM inline void shade(u16 *line, int x0, int x1, int y, const Shade &s) {
    x0 = std::max(x0, s.l - 6); x1 = std::min(x1, s.r + 6); int soft = ((x0 ^ y) & 1) * 256 + (y & 1) * 128;
    for (int x = x0; x < x1; ++x, soft ^= 256) { const int d = (std::min(12, std::min(x - s.l, s.r - x) + 6) * s.much + soft) >> 9; if (d > 0) line[x] = pack((spread(line[x]) * u32(32 - d) >> 5) & Mask); }
}

// One refresh of the picture on its way in: 1 <= t < P::Shuts. Every row that differs from the refresh before goes to put(line, y, from, to);
// `bits`: which dots of each row differed from the ground before, and do now.
template <class Trig, class Put> GAME_CASE_ARM void pull(const Stage &st, Stage::Row *bits, Net &net, const Slot &slot, const Trig &trig, int t, Put &&put) {
    net.bend(trig, t); net.air.blow(t); PULL_MARK(0); net.columns(); PULL_MARK(1); net.lines(); alignas(32) u16 line[256]; int16_t left[12], right[12];                              // the last rows' extent, for the shadow
    for (int k = 0; k < 12; ++k) left[k] = 256, right[k] = 0;
    Shade sh; const int gone = std::max(0, 4096 - Sunk[t] * 1100 / 5000) * 5; const int glow = slot.light() ? slot.first - 40 : 192;
    for (int y = 0; y < 192; ++y) {
        int from = 256, to = 0; Net::Span s{256, 0, 0, 0, 0, 0}; const Net::Pair &pair = net.pair[y / 2]; const bool there = y >= net.begins && y < net.ends && pair.cells;
        const int half = (y & 1) * 2 - 1 + pair.shift; if (there) s = net.span(pair, half);
        PULL_MARK(2);
        const auto was = bits[y]; const bool slots = y >= slot.first; int a = 256, b = 0;
        int rows = 0; sh.l = 256; sh.r = 0; if (gone && st.flip) for (int k = 2; k < 9; k += 3) {       // upside down it falls the other way: from the rows that come next
            const int j = y + k; if (j >= net.ends || j < net.begins || !net.pair[j / 2].cells) { if (k == 8 && !rows) break; continue; }
            const Net::Span z = net.span(net.pair[j / 2], (j & 1) * 2 - 1 + net.pair[j / 2].shift); if (z.from < z.to) { if (k == 8 && !rows) break; ++rows; if (k < 8) sh.l = std::min<int>(sh.l, z.from), sh.r = std::max<int>(sh.r, z.to); }
        } else if (gone && y < 178) for (int k = 2; k < 9; k += 3) { const int j = (y + 12 - k) % 12; if (left[j] < right[j]) { if (k == 8 && !rows) break; ++rows; if (k < 8) sh.l = std::min<int>(sh.l, left[j]), sh.r = std::max<int>(sh.r, right[j]); } }   // the farthest only adds to it: under the tip it is the widest
        if (rows) { sh.l -= 5; sh.r -= 5; sh.much = rows * gone >> 7; a = sh.l - 6; b = sh.r + 6; }
        a = std::max(a, 0); const int airFrom = std::min<int>(net.air.from[y], a), airTo = std::max<int>(net.air.to[y], b); int lo = std::min({int(was.from), s.from, airFrom}), hi = std::max({int(was.to), s.to, airTo}); if (slots) lo = std::min(lo, int(Slot::From)), hi = std::max(hi, int(Slot::To));
        if (y >= glow) lo = std::min(lo, 40), hi = std::max(hi, 216);
        lo &= ~1; hi = std::min(256, (hi + 1) & ~1); left[y % 12] = 256; right[y % 12] = 0; if (lo >= hi) { bits[y] = {256, 0}; continue; }
        for (int x = lo & ~15; x < hi; x += 16) (void)*reinterpret_cast<const volatile u32 *>(line + x);          // into the cache before it is written
        // what stands behind it, wherever it does not hide that
        const bool full = there && pair.full && !slots && y < glow && s.in < s.out; const int in = full ? std::max(lo, (s.in + 1) & ~1) : hi, out = full ? std::max(in, s.out & ~1) : hi; const u16 *ground = under(st, y);
        copyRow(line + lo, ground + lo, in - lo); copyRow(line + out, ground + out, hi - out); PULL_MARK(3); if (y >= glow) slot.shine(line, y);
        net.air.lay(line, y, false, in, out);  // do not sample the opaque, unfilled span
        if (slots) slot.lay<Slot::Both>(line, y); PULL_MARK(4);
        if (rows) { if (full) shade(line, a, std::min(b, in), y, sh), shade(line, std::max(a, out), b, y, sh); else shade(line, a, b, y, sh); }
        PULL_MARK(5);
        if (there) net.row(line, pair, half, (y ^ t) & 1 ? 0xC0 : 0x40, s, from, to);
        PULL_MARK(6);
        left[y % 12] = int16_t(from); right[y % 12] = int16_t(to); bits[y] = {int16_t(std::min(s.from, airFrom)), int16_t(std::max(s.to, airTo))}; if (slots) bits[y] = {int16_t(std::min<int>(bits[y].from, Slot::From)), int16_t(std::max<int>(bits[y].to, Slot::To))};
        if (!slots) net.air.lay(line, y, true);
        if (slots && there) slot.lay<Slot::Front>(line, y, s.from, s.to);
        PULL_MARK(4); put(line, y, lo, hi); PULL_MARK(3);
    }
}
// The same, drawn in the refresh that shows it: over 145 lines, so only where there is no memory to draw ahead.
template <class Trig> Sent pull(Stage &st, Net &net, const Slot &slot, const Trig &trig, int t) {
    standing(st, st.bits); Sent sent; pull(st, st.bits, net, slot, trig, t, [&](const u16 *line, int y, int lo, int hi) { copyRow(st.screen + y * 256 + lo, line + lo, hi - lo); also(sent, lo, hi, y); });
    st.count = 0; st.fresh = false; return sent;
}

// DRAWN AHEAD. A picture of the pull takes up to 250 lines to draw, a refresh of Home has 145 free. But the pull is always the same, and Home
// is idle while the question stands: a thread below the scene's draws the pictures into a ring from then on, the scene only takes the next
// one out. A yes finds a dozen ready, and the rest is drawn in what the scene leaves over. A no: `stop`, join, free; nothing on the stage
// was touched.
// In the ring: of each picture its refresh, then its rows that differ from the picture before, each a word and its dots.
struct Ahead {
    static constexpr u32 Row = 1, Picture = 2, Turn = 3;                    // the word: kind << 30, then y << 20 | dots << 10 | x, or the refresh; Turn: on at the ring's start
    u32 *ring = nullptr, *second = nullptr; u32 size = 0, first = 0;        // it may lie in two pieces: `first` words in the one, the others in the second
    u32 *place(u32 at) const { at %= size; return at < first ? ring + at : second + (at - first); }
    u32 left(u32 at) const { at %= size; return (at < first ? first : size) - at; }   // so many words up to where its piece ends: no row lies across that
    volatile u32 made = 0, taken = 0;    // in words, and never back to 0: how much was written and is whole; how much was shown
    volatile int drawn = 0, wanted = 0; volatile bool stop = false, idle = false, full = false; int shown = 0;      // full: it has waited for room, no more goes in
    Stage::Row bits[192]; Slot slot; Net *net = nullptr;                    // the painter's own
    static constexpr int Low = 164, Wide = Slot::To - Slot::From; alignas(4) u16 lowest[(192 - Low) * Wide]; bool known[192 - Low];   // the slot's rows as they were laid last: they move by less than a dot, so most of each stays
    // What of a row of the slot's differs from the refresh before.
    GAME_CASE_ARM __attribute__((noinline)) void trim(const u16 *line, int y, int &lo, int &hi) {
        bool &knows = known[y - Low]; const bool knew = knows; knows = lo <= Slot::From && hi >= Slot::To; if (!knows) return;        // not laid over its whole width: nothing to go by, now or the next time
        const u32 *now = reinterpret_cast<const u32 *>(line + Slot::From); u32 *was = reinterpret_cast<u32 *>(lowest + (y - Low) * Wide); int a = 0, b = Wide / 2;
        if (knew) { while (a < b && now[a] == was[a]) ++a; while (b > a && now[b - 1] == was[b - 1]) --b; }
        for (int i = a; i < b; ++i) was[i] = now[i]; if (knew && lo == Slot::From && hi == Slot::To) lo = Slot::From + 2 * a, hi = Slot::From + 2 * b;
    }
    static constexpr u32 Least = 72 * 1024;                                 // bytes: the largest picture and the ring's turn must fit, or the painter would wait for ever
    bool begin(void *memory, u32 bytes, Net &n, const Stage &st, void *memory2 = nullptr, u32 bytes2 = 0) { if (!memory || bytes + bytes2 < Least || st.fresh) return false; ring = static_cast<u32 *>(memory); second = static_cast<u32 *>(memory2); first = bytes / 4; size = first + bytes2 / 4; net = &n; made = taken = 0; drawn = wanted = shown = 0; stop = idle = false; std::memcpy(bits, st.bits, sizeof bits); standing(st, bits); return true; }
    // The painter's thread. rest(): lets the others go on, until the next refresh.
    template <class Trig, class Rest> void paint(const Stage &st, const Trig &trig, Rest &&rest) {
        u32 at = 0; std::memset(known, 0, sizeof known); for (int t = 1; t < P::Shuts && !stop; t = std::max(t + 1, wanted + 1)) {
            auto room = [&](u32 words) { while (!stop && at + words - taken > size) { full = true; rest(); } return !stop; };
            if (!room(1)) return; slot.set(Slot::at(t)); *place(at++) = Picture << 30 | u32(t);
            pull(st, bits, *net, slot, trig, t, [&](const u16 *line, int y, int lo, int hi) {
                if (y >= Low) { trim(line, y, lo, hi); if (lo >= hi) return; }
                const u32 words = 1 + u32(hi - lo) / 2; if (left(at) < words) { if (!room(left(at) + words)) return; *place(at) = Turn << 30; at += left(at); } else if (!room(words)) return;
                u32 *to = place(at); *to = Row << 30 | u32(y) << 20 | u32(hi - lo) << 10 | u32(lo); copyRow(reinterpret_cast<u16 *>(to + 1), line + lo, hi - lo); at += words;
            });
            if (stop) return; made = at; drawn = t;
        }
        idle = true;
    }
    // The scene, at refresh t of it: the pictures up to t that are ready go to put(dots, y, from, to). False: none was.
    // Quick Swap can catch up four refreshes in one pass. One more picture may have been in
    // progress when the last pass asked. Send each physical row only once through the queue.
    static constexpr int Batch = 5;
    u16 rowAt[Batch][192];                         // words from this picture's header, zero if absent
    template <bool Up = false, class Put> bool show(int t, Put &&put) {
        wanted = t; const u32 end = made; u32 at = taken, base[Batch]; int many = 0;
        auto flush = [&] {
            for (int i = 0; i < 192; ++i) {
                const int y = Up ? 191 - i : i;
                int last = many - 1;
                while (last >= 0 && !rowAt[last][y]) --last;
                if (last < 0) continue;
                const u32 *const final = place(base[last] + rowAt[last][y]);
                const int a = int(*final & 1023), b = a + int(*final >> 10 & 1023);
                for (int k = 0; k < last; ++k) if (rowAt[k][y]) {
                    const u32 *const p = place(base[k] + rowAt[k][y]);
                    const int lo = int(*p & 1023), hi = lo + int(*p >> 10 & 1023);
                    if (lo < a || hi > b) put(reinterpret_cast<const u16 *>(p + 1), y, lo, hi);
                }
                put(reinterpret_cast<const u16 *>(final + 1), y, a, b);
            }
            many = 0;
        };
        while (at != end) {
            const u32 word = *place(at); const u32 kind = word >> 30;
            if (kind == Picture) {
                if (int(word & 255) > t) break;
                shown = int(word & 255);
                if (many == Batch) flush();
                base[many] = at++;
                std::memset(rowAt[many++], 0, sizeof rowAt[0]);
            } else if (kind == Turn) at += left(at);
            else { rowAt[many - 1][word >> 20 & 255] = u16(at - base[many - 1]); at += 1 + (word >> 10 & 1023) / 2; }
        }
        const bool any = many; if (any) flush();
        taken = at; return any;
    }
    // After the last picture, if they went to the screen and not onto the stage: that still holds what stood at the question, so the
    // swallow has to lay all of it anew that either of the two covers.
    void ends(Stage &st) const { standing(st, st.bits); st.count = 0; st.fresh = false; for (int y = 0; y < 192; ++y) st.bits[y] = {std::min(st.bits[y].from, bits[y].from), std::max(st.bits[y].to, bits[y].to)}; }
    // Onto the stage, and the caller sends that part of it: three times the time of rows that go to the screen themselves.
    Sent show(Stage &st, int t) {
        Sent sent; show(t, [&](const u16 *dots, int y, int lo, int hi) { copyRow(st.screen + y * 256 + lo, dots, hi - lo); also(sent, lo, hi, y); });
        if (shown == P::Shuts - 1 && idle) std::memcpy(st.bits, bits, sizeof bits); st.count = 0; st.fresh = false; return sent;
    }
};
// The slot alone, with what it has inside: P::Shuts <= t < P::Spits.
GAME_CASE_ARM inline Sent swallow(Stage &st, const Slot &slot) {
    Sent sent; alignas(4) u16 line[256];
    for (int y = 0; y < 192; ++y) {
        int lo = st.bits[y].from, hi = st.bits[y].to; const bool slots = y >= slot.first, shines = slot.light() && y >= slot.first - slot.shineUp; const int a = std::min(shines ? slot.shineFrom : 256, slots ? int(Slot::From) : 256), b = std::max(shines ? slot.shineTo : 0, slots ? int(Slot::To) : 0);
        st.bits[y] = {int16_t(a), int16_t(b)}; lo = std::min(lo, a) & ~1; hi = std::min(256, (std::max(hi, b) + 1) & ~1); if (lo >= hi) continue;
        copyRow(line + lo, under(st, y) + lo, hi - lo); slot.shine(line, y); if (slots) slot.lay<Slot::Both>(line, y);
        copyRow(st.screen + y * 256 + lo, line + lo, hi - lo); also(sent, lo, hi, y);
    }
    st.count = 0; st.fresh = false; return sent;
}

// ---- what stands there as the question comes, taken from the screen: its body has alpha 31, and what is dark round it is its shadow
inline void shadeOf(uint16_t *px, uint8_t *al, const uint16_t *screen, const uint16_t *back) {
    auto light = [](uint32_t c) { return int((c & 31) + (c >> 5 & 31) * 2 + (c >> 10 & 31)); };
    for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) {
        const int at = y * Width + x, on = (y + Stage::Top) * 256 + x + Stage::Left; if (al[at] == 31) { px[at] = screen[on] | 0x8000; continue; }
        const int was = light(back[on]), now = light(screen[on]); al[at] = uint8_t(now < was ? std::min(30, (was - now) * 32 / was) : 0);
    }
}
template <class Show> void takeStood(Show &show) {                          // its middle is the middle of its body
    int x0 = Width, x1 = 0, y0 = Height, y1 = 0; for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) if (show.al[y * Width + x] == 31) x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = y + 1;
    show.takePhoto(NavEnding::One, {(x0 + x1) * 128, (y0 + y1) * 128, NavEnding::One}, Show::Stood);
}
// THE CLOSE, refresh `f` of it; before the A f is 0. `up`: how far the slot has come up, of High. `net`: the picture, null without one.
// `gives` false: no cartridge comes out (a real one is in the console, or nothing is known of it): the slot swallows, and goes.
constexpr int Nothing = P::Shuts + 7, NothingEnds = Nothing + Up; static_assert(NothingEnds == NavEnding::Chain::Bare);
// How many rows lower than its place all below the bar lies in refresh `f`: down with the snap, up with each push, up with the throw.
inline int lies(int f, bool gives) { return f < P::Shuts || (!gives && f > Nothing) ? 0 : Slot::at(f).give; }
template <class Show, class Trig> Sent close(Show &show, Stage &st, Net *net, Slot &slot, const Trig &trig, int f, int up, bool gives) {
    SlotAt at = Slot::at(gives ? f : std::min(f, Nothing));
    if (!gives && f > Nothing) { const int left = std::max(0, NothingEnds - f); at.up = uint8_t(8 * left); at.bulge = uint8_t(at.bulge * left / Up); at.light = 0; }
    at.up = uint8_t(std::min<int>(at.up, up)); at.give = 0; slot.set(at);      // the whole stage goes with what the slot does, by lies(): not the slot by itself
    if (f > 0 && f < P::Shuts && net) return pull(st, *net, slot, trig, f);
    if (f >= P::Shuts && f < (gives || show.kind == NavEnding::Kind::Close ? int(P::Spits) : std::min(int(P::Spits), show.comes()))) return swallow(st, slot);
    Layer l[Stage::Most]; int n = 0; const Layer *through = nullptr;
    if (f < P::Shuts) {                                                     // what stands; without a picture it makes way to the side its case comes back from
        const Shot &s = show.shot[show.shot[Show::Photo].state == 1 ? Show::Photo : Show::Stood];
        if (s.state == 1 && f < P::Shuts - 2) l[n++] = {&s, s.cx + 240 * 256 * NavEnding::in(f, 0, P::Shuts - 2) / NavEnding::One, s.cy, NavEnding::One, NavEnding::One, 32, 172};
    } else if (gives || show.kind == NavEnding::Kind::Switch) { n = show.layers(f, l); if (gives && n && f <= P::Top) through = &l[n - 1]; }
    return withSlot(st, l, n, slot, through);
}
}
