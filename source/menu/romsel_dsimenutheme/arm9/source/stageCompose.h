#pragma once
// The game case's composite onto the top screen, and what it remembers so the
// next frame's composite touches only what changes.
//
// ThemeTextures::drawGameCase lays the whole 256 x 152 stage down from the
// backdrop and then every covered arena pixel over it - 38,912 pixels copied
// and 29,184 coverage bytes tested per field, every frame the case is on show,
// whether it moved or not - and sends all 152 rows to the screen. Measured on
// Pink (DSi, 133 MHz; 18 Sep 2026): 8.1 ms for
// the backdrop and 6.4 ms for the overlay, against a 16.7 ms frame.
//
// But at rest the stage IS the backdrop except where the last composite's
// arena was covered. So once a composite has laid the whole stage down
// (Covered::valid), the next one need only rewrite, row by row, the columns
// the last composite covered or this one covers: backdrop where this frame's
// coverage is zero, the arena pixel over the backdrop where it is not, the very
// rule the full composite applies. Every other stage pixel is backdrop before
// and after. Only the rows it rewrote are sent to the screen.
//
// The pixels on screen are the full composite's, byte for byte, as long as
// nothing else drew on the stage in between: every other writer of the top
// screen's stage rows clears Covered::valid (ThemeTextures.cpp), and the next
// case composite is then a full one again. tools/host-tests/
// render_identity_test.cpp composes every frame of every drive through this
// header and checks the whole screen, and the rows sent, against the full
// composite of the lane base.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "gameCaseRaster.h"
#include "stageGround.h"
#include "stageShadow.h"
#include "stageRuns.h"

namespace StageCompose {
using GameCaseRaster::Width; using GameCaseRaster::Height;
using StageGround::Rect;
constexpr int StageRow = 20, StageColumn = 32, ScreenWidth = 256;   // where the arena sits on the top screen

// One arena pixel of coverage a (1..31) over one backdrop pixel: the rule every
// composite of the arena uses (drawGameCase, drawObjectRect*).
GAME_CASE_ARM inline uint16_t over(uint16_t c, int a, uint16_t back) {
    if (a == 31) return c;
    constexpr uint32_t mask = 0x03E07C1F;
    const uint32_t fg = (c | (uint32_t(c) << 16)) & mask, bg = (back | (uint32_t(back) << 16)) & mask;
    const uint32_t mixed = ((fg * uint32_t(a) + bg * uint32_t(32 - a)) >> 5) & mask;
    return uint16_t(0x8000 | mixed | (mixed >> 16));
}
GAME_CASE_ARM inline uint16_t mapped(uint16_t c, const uint16_t *colorTable) { return colorTable ? uint16_t(colorTable[c & 0x7FFF] | 0x8000) : c; }

// Nothing in the arena: no picture of a case, no shadow.
inline bool empty(const uint8_t *alpha) {
    const uint32_t *a = reinterpret_cast<const uint32_t *>(alpha), *const end = a + Width * Height / 4;
    for (; a < end; a += 8) if (a[0] | a[1] | a[2] | a[3] | a[4] | a[5] | a[6] | a[7]) return false;
    return true;
}

// Per arena row, the columns [x0, x1) the last composite covered (coverage not
// zero); x0 >= x1 is an empty row. Valid only while the stage still holds
// exactly that composite over the backdrop.
struct Covered {
    int16_t x0[Height], x1[Height];
    bool valid = false;
};

// Where a frame's arena can differ from the frame before: a few rectangles,
// or everything. The case's drawing keeps one for what it drew over the tray
// it restored (the halo, the piece in hand, its shadow, the lid's clips), and
// the composite rewrites only those (recomposeDamage).
struct Damage {
    static constexpr int Max = 12;
    // Plain storage (no default member values), so a Damage - and the tray
    // cache that holds one - stays in zero-initialised memory, not in the image.
    struct Box { int x0, y0, x1, y1; bool empty() const { return x0 >= x1 || y0 >= y1; } };
    Box rect[Max]; int count = 0; bool all = false;
    const StageShadow::Shape *covered = nullptr;   // with `all`: every row's covered columns, where the frame's drawing knows them
    void clear() { count = 0; all = false; covered = nullptr; }
    void everything() { count = 0; all = true; covered = nullptr; }
    void add(const Rect &r) {
        if (all || r.empty()) return;
        if (count == Max) { everything(); return; }
        rect[count++] = Box{r.x0, r.y0, r.x1, r.y1};
    }
    void add(const Damage &d) {
        if (d.all) { everything(); return; }
        for (int i = 0; i < d.count; ++i) { const Box &b = d.rect[i]; Rect r; r.x0 = b.x0; r.y0 = b.y0; r.x1 = b.x1; r.y1 = b.y1; add(r); }
    }
    bool empty() const { return !all && !count; }
    // The rows any rectangle reaches: [y0, y1).
    void rows(int &y0, int &y1) const {
        y0 = Height; y1 = 0;
        for (int k = 0; k < count; ++k) if (!rect[k].empty()) { y0 = std::min(y0, rect[k].y0); y1 = std::max(y1, rect[k].y1); }
    }
    // Row y's damaged columns as disjoint runs, left to right: the rectangles
    // that reach the row, merged where they overlap or touch. Returns how many.
    int runs(int y, int (*out)[2]) const {
        int n = 0;
        for (int k = 0; k < count; ++k) {
            const Box &r = rect[k];
            if (r.empty() || y < r.y0 || y >= r.y1) continue;
            int i = n++;   // insertion by x0
            while (i && out[i - 1][0] > r.x0) { out[i][0] = out[i - 1][0]; out[i][1] = out[i - 1][1]; --i; }
            out[i][0] = r.x0; out[i][1] = r.x1;
        }
        int m = 0;
        for (int i = 0; i < n; ++i) {
            if (m && out[i][0] <= out[m - 1][1]) out[m - 1][1] = std::max(out[m - 1][1], out[i][1]);
            else { out[m][0] = out[i][0]; out[m][1] = out[i][1]; ++m; }
        }
        return m;
    }
};
// A rectangle clipped to the arena.
inline Rect clipped(Rect r) {
    r.x0 = std::max(r.x0, 0); r.y0 = std::max(r.y0, 0); r.x1 = std::min(r.x1, Width); r.y1 = std::min(r.y1, Height);
    return r;
}

// This row's covered columns, found a word of coverage at a time from each end
// (every coverage plane the arena uses is word-aligned and a row is 192 bytes;
// a plane that is not is read a byte at a time).
typedef uint32_t __attribute__((may_alias)) CoverageWord;
GAME_CASE_ARM inline void rowCoverage(const uint8_t *a, int &x0, int &x1) {
    int lo = 0, hi = Width;
    if (!(uintptr_t(a) & 3)) {
        const CoverageWord *w = reinterpret_cast<const CoverageWord *>(a);
        int wl = 0, wh = Width / 4;
        while (wl < wh && !w[wl]) ++wl;
        if (wl == wh) { x0 = Width; x1 = 0; return; }
        while (!w[wh - 1]) --wh;
        lo = wl * 4; hi = wh * 4;
    }
    while (lo < hi && !a[lo]) ++lo;
    if (lo == hi) { x0 = Width; x1 = 0; return; }
    while (!a[hi - 1]) --hi;
    x0 = lo; x1 = hi;
}

// One row of the arena rewritten over the backdrop, columns [x0, x1): where
// the coverage is zero the backdrop, elsewhere the arena pixel over it (over()).
// The coverage is read four bytes at a time; four that are all zero or all
// 31 - nearly every group in a picture - move as two words of backdrop or of
// arena, and only a mixed group goes a pixel at a time. The same pixels as
// one at a time; a colour table or an unaligned row takes the pixel path.
#define STAGE_COMPOSE_ROW 1   // composeRow() exists (the host tools key off it)
typedef uint16_t __attribute__((may_alias)) StagePixel;
// Pixels [x0, x1) one at a time.
GAME_CASE_ARM inline void composePixels(uint16_t *d0, uint16_t *d1, const uint16_t *b0, const uint16_t *b1,
                                        const uint16_t *src, const uint8_t *a, int x0, int x1, const uint16_t *colorTable) {
    for (int x = x0; x < x1; ++x) {
        const int av = a[x];
        if (!av) { d0[x] = b0[x]; if (d1) d1[x] = b1[x]; continue; }
        const uint16_t c = mapped(src[x], colorTable);
        d0[x] = over(c, av, b0[x]);
        if (d1) d1[x] = over(c, av, b1[x]);
    }
}
// Groups of four dots of nothing but shadow (Black, any coverage) - most of
// what is mixed: the backdrop darkened, the same bytes as over() with black.
// Returns the first group, up to `end`, that holds anything else. A function of
// its own, so that all it uses stays in registers.
GAME_CASE_ARM __attribute__((noinline)) inline int shadowGroups(uint16_t *d, const uint16_t *b, const uint16_t *src, const uint8_t *a, int x, int end) {
    constexpr uint32_t ink = uint32_t(StageGround::Black) << 16 | StageGround::Black, mask = 0x03E07C1F;
    const CoverageWord *q = reinterpret_cast<const CoverageWord *>(src + x), *w = reinterpret_cast<const CoverageWord *>(a + x);
    const CoverageWord *const stop = reinterpret_cast<const CoverageWord *>(a + end);
    // Two dots, their channels spread as above, as one word (green sits where the second dot has it).
    auto pair = [](uint32_t p, uint32_t r) { return (p & 0x7C1F) | p >> 16 | r << 16 | (r & 0x03E00000) | ink; };
    d += x; b += x;
    for (; w < stop; ++w, q += 2, d += 4, b += 4) {
        if (q[0] != ink || q[1] != ink) break;
        const uint32_t keep = 0x20202020u - *w;                // what each dot leaves of the light, of 32
        uint32_t p = b[0], r = b[1];
        p = (p | p << 16) & mask; r = (r | r << 16) & mask;
        p = (p * (keep & 63)) >> 5 & mask; r = (r * (keep >> 8 & 63)) >> 5 & mask;
        reinterpret_cast<CoverageWord *>(d)[0] = pair(p, r);   // two dots a store: a store of one takes as long
        p = b[2]; r = b[3];
        p = (p | p << 16) & mask; r = (r | r << 16) & mask;
        p = (p * (keep >> 16 & 63)) >> 5 & mask; r = (r * (keep >> 24)) >> 5 & mask;
        reinterpret_cast<CoverageWord *>(d)[1] = pair(p, r);
    }
    return int(reinterpret_cast<const uint8_t *>(w) - a);
}
#if OBJECT_UNDER
// Groups of four dots of one and the same coverage, 1..30 (an object that is still fading in or already leaving is
// nothing else): two dots a sum, the same bytes as over(). Returns the first group, up to `end`, that is not so.
GAME_CASE_ARM __attribute__((noinline)) inline int evenGroups(uint16_t *d, const uint16_t *b, const uint16_t *src, const uint8_t *a, int x, int end) {
    constexpr uint32_t low = 0x03E07C1F, solid = 0x80008000;   // of two dots red, blue and the other's green
    uint32_t high = 0xFC1F07E0;                                // the rest, five bits down; turned over, as in topHeldPhotoStep: 0x03E0F81F would read as an address
#if defined(__arm__)
    asm("mvn %0, %0" : "+r"(high));
#else
    high = ~high;
#endif
    const uint32_t all = *reinterpret_cast<const CoverageWord *>(a + x), av = all & 255, keep = 32 - av;
    const CoverageWord *q = reinterpret_cast<const CoverageWord *>(src + x), *k = reinterpret_cast<const CoverageWord *>(b + x), *w = reinterpret_cast<const CoverageWord *>(a + x), *const stop = reinterpret_cast<const CoverageWord *>(a + end);
    CoverageWord *o = reinterpret_cast<CoverageWord *>(d + x);
    for (; w < stop && *w == all; ++w, q += 2, k += 2, o += 2) {
        uint32_t p = q[0], r = k[0];
        o[0] = ((((p & low) * av + (r & low) * keep) >> 5) & low) | ((((p >> 5 & high) * av + (r >> 5 & high) * keep) & high << 5)) | solid;
        p = q[1]; r = k[1];
        o[1] = ((((p & low) * av + (r & low) * keep) >> 5) & low) | ((((p >> 5 & high) * av + (r >> 5 & high) * keep) & high << 5)) | solid;
    }
    return int(reinterpret_cast<const uint8_t *>(w) - a);
}
#endif
GAME_CASE_ARM inline void composeRow(uint16_t *d0, uint16_t *d1, const uint16_t *b0, const uint16_t *b1,
                                     const uint16_t *src, const uint8_t *a, int x0, int x1, const uint16_t *colorTable) {
    const bool grouped = !colorTable && !((uintptr_t(d0) | uintptr_t(b0) | (d1 ? uintptr_t(d1) | uintptr_t(b1) : 0)) & 3) && !(uintptr_t(a) & 3);
    if (!grouped || x1 - x0 < 8) { composePixels(d0, d1, b0, b1, src, a, x0, x1, colorTable); return; }
    int x = std::min(x1, (x0 + 3) & ~3);
    composePixels(d0, d1, b0, b1, src, a, x0, x, colorTable);
    const bool srcWords = !(uintptr_t(src) & 3);
    auto word = [a](int at) { return *reinterpret_cast<const CoverageWord *>(a + at); };
    while (x + 4 <= x1) {
        const uint32_t w = word(x);
        CoverageWord *o0 = reinterpret_cast<CoverageWord *>(d0 + x), *o1 = d1 ? reinterpret_cast<CoverageWord *>(d1 + x) : nullptr;
        // A run of four or more groups all bare or all solid - most of a row -
        // goes as one block copy (memcpy's eight words a go) per field, rather
        // than two words at a time: the same bytes (lane/renderer-speed).
        if ((!w || (w == 0x1F1F1F1Fu && srcWords)) && x + 16 <= x1 && word(x + 4) == w && word(x + 8) == w && word(x + 12) == w) {
            int e = x + 16;
            while (e + 4 <= x1 && word(e) == w) e += 4;
#if OBJECT_UNDER
            { const CoverageWord *from = reinterpret_cast<const CoverageWord *>((w ? src : b0) + x); const int words = (e - x) >> 1;
              StageRuns::copy(o0, from, words); if (d1) StageRuns::copy(o1, w ? from : reinterpret_cast<const CoverageWord *>(b1 + x), words); }
            x = e; continue;
#endif
            const size_t bytes = size_t(e - x) * sizeof(uint16_t);
            if (!w) { memcpy(d0 + x, b0 + x, bytes); if (d1) memcpy(d1 + x, b1 + x, bytes); }
            else { memcpy(d0 + x, src + x, bytes); if (d1) memcpy(d1 + x, src + x, bytes); }
            x = e; continue;
        }
        if (!w) {
            const CoverageWord *k0 = reinterpret_cast<const CoverageWord *>(b0 + x);
            o0[0] = k0[0]; o0[1] = k0[1];
            if (o1) { const CoverageWord *k1 = reinterpret_cast<const CoverageWord *>(b1 + x); o1[0] = k1[0]; o1[1] = k1[1]; }
            x += 4; continue;
        }
        if (w == 0x1F1F1F1Fu) {
            uint32_t p0, p1;
            if (srcWords) { p0 = reinterpret_cast<const CoverageWord *>(src + x)[0]; p1 = reinterpret_cast<const CoverageWord *>(src + x)[1]; }
            else { const StagePixel *q = src + x; p0 = q[0] | uint32_t(q[1]) << 16; p1 = q[2] | uint32_t(q[3]) << 16; }
            o0[0] = p0; o0[1] = p1;
            if (o1) { o1[0] = p0; o1[1] = p1; }
            x += 4; continue;
        }
#if OBJECT_UNDER
        if (srcWords && !d1 && w == (w & 255) * 0x01010101u && *reinterpret_cast<const CoverageWord *>(src + x) != (uint32_t(StageGround::Black) << 16 | StageGround::Black)) {
            const int e = evenGroups(d0, b0, src, a, x, x1 & ~3);
            if (e > x) { x = e; continue; }
        }
#endif
        if (srcWords && !d1) {
            const int e = shadowGroups(d0, b0, src, a, x, x1 & ~3);
            if (e > x) { x = e; continue; }
        }
        composePixels(d0, d1, b0, b1, src, a, x, x + 4, colorTable);
        x += 4;
    }
    composePixels(d0, d1, b0, b1, src, a, x, x1, colorTable);
}

// The stage fading into the object's backdrop as the case arrives or leaves
// (presence under 4096): every stage pixel is the backdrop of its field
// `amount`/32 over the theme's own picture - the full composite used to put
// the theme's picture on the stage first (restoreBoxArtRectPixels) and then
// blend each field's backdrop over what it had put there. The same arithmetic
// from the same numbers, the theme's lanes taken once for both fields, and no
// pass to put the picture down first (lane/renderer-speed). `count` pixels
// from each pointer; `second`/`back1` null for one field.
// (ThemeTextures.cpp runs it from ITCM through a wrapper of its own: an
// inline function placed in .itcm from here would clash with that file's
// ITCM_CODE functions.)
#define STAGE_COMPOSE_FADE 1   // fadeStage() exists (the host tools key off it)
GAME_CASE_ARM inline void fadeStage(uint16_t *first, uint16_t *second, const uint16_t *back0, const uint16_t *back1,
                                        const uint16_t *theme, int amount, int count) {
    constexpr uint32_t mask = 0x03E07C1F;
#ifdef STAGE_COMPOSE_MUTANT_FADE
    if (amount > 0 && amount < 32) ++amount;   // a deliberate mutant: the fade one step ahead
#endif
    const unsigned keep = unsigned(32 - amount), take = unsigned(amount);
    for (int i = 0; i < count; ++i) {
        const uint16_t t = theme[i];
        const uint32_t b = ((t | (uint32_t(t) << 16)) & mask) * keep;
        const uint16_t f0 = back0[i];
        const uint32_t m0 = ((((f0 | (uint32_t(f0) << 16)) & mask) * take + b) >> 5) & mask;
        first[i] = uint16_t(0x8000 | m0 | (m0 >> 16));
        if (second) {
            const uint16_t f1 = back1[i];
            const uint32_t m1 = ((((f1 | (uint32_t(f1) << 16)) & mask) * take + b) >> 5) & mask;
            second[i] = uint16_t(0x8000 | m1 | (m1 >> 16));
        }
    }
}

// The full composite's overlay, remembering each row's coverage: every covered
// arena pixel over what the stage already holds (the backdrop, just laid down).
// `fields` are the de-band fields' stage rows (row 0 = screen row StageRow +
// offset); `second` may be null.
GAME_CASE_ARM inline void overlay(uint16_t *first, uint16_t *second, const uint16_t *pixels, const uint8_t *alpha,
                                  const uint16_t *colorTable, Covered &cov) {
    for (int y = 0; y < Height; ++y) {
        const uint8_t *a = alpha + y * Width;
        int x0, x1; rowCoverage(a, x0, x1);
        cov.x0[y] = int16_t(x0); cov.x1[y] = int16_t(x1);
        uint16_t *d0 = first + y * ScreenWidth + StageColumn, *d1 = second ? second + y * ScreenWidth + StageColumn : nullptr;
        const uint16_t *src = pixels + y * Width;
        for (int x = x0; x < x1; ++x) {
            const int av = a[x];
            if (!av) continue;
            const uint16_t c = mapped(src[x], colorTable);
            d0[x] = over(c, av, d0[x]);
            if (d1) d1[x] = over(c, av, d1[x]);
        }
    }
}

// The composite that follows a full one: only the columns the last composite
// covered or this one covers, row by row, from the backdrop (`back*`: the
// stage's own rows, the same layout as the fields). Returns the first and last
// arena rows it wrote (first > last: nothing changed on the stage).
// `colFirst`/`colEnd`: the arena columns [colFirst, colEnd) any row wrote
// (empty when colFirst >= colEnd), so the VBlank need copy only those
// (ThemeTextures::queueBgSubCommitRect).
#define STAGE_COMPOSE_COLUMNS 1   // recompose()/recomposeDamage() report their columns (the host tools key off it)
GAME_CASE_ARM inline void recompose(uint16_t *first, uint16_t *second, const uint16_t *back0, const uint16_t *back1,
                                    const uint16_t *pixels, const uint8_t *alpha, const uint16_t *colorTable, Covered &cov,
                                    int &rowFirst, int &rowLast, int &colFirst, int &colEnd, const StageShadow::Shape *known = nullptr) {
    // `known`: every row's covered columns, when the shadow's step has them
    // already (never fewer than there are; none outside its rows).
    rowFirst = Height; rowLast = -1; colFirst = Width; colEnd = 0;
    for (int y = 0; y < Height; ++y) {
        const uint8_t *a = alpha + y * Width;
        int x0 = Width, x1 = 0;
        if (!known) rowCoverage(a, x0, x1);
        else if (y >= known->y0 && y < known->y1 && known->x0[y] < known->x1[y]) { x0 = known->x0[y]; x1 = known->x1[y]; }
#ifdef STAGE_COMPOSE_MUTANT_FORGET
        const int u0 = x0, u1 = x1;   // a deliberate mutant: what the case vacates keeps the old picture
#else
        const int u0 = std::min<int>(x0, cov.x0[y]), u1 = std::max<int>(x1, cov.x1[y]);
#endif
        cov.x0[y] = int16_t(x0); cov.x1[y] = int16_t(x1);
        if (u0 >= u1) continue;
        if (y < rowFirst) rowFirst = y;
        rowLast = y;
        if (u0 < colFirst) colFirst = u0;
        if (u1 > colEnd) colEnd = u1;
        const int at = y * ScreenWidth + StageColumn;
        composeRow(first + at, second ? second + at : nullptr, back0 + at, second ? back1 + at : nullptr, pixels + y * Width, a, u0, u1, colorTable);
    }
#ifdef STAGE_COMPOSE_MUTANT_COLUMNS
    colEnd -= 16;   // a deliberate mutant: the last columns rewritten are not reported, so never sent
#endif
}
GAME_CASE_ARM inline void recompose(uint16_t *first, uint16_t *second, const uint16_t *back0, const uint16_t *back1,
                                    const uint16_t *pixels, const uint8_t *alpha, const uint16_t *colorTable, Covered &cov,
                                    int &rowFirst, int &rowLast) {
    int colFirst, colEnd;
    recompose(first, second, back0, back1, pixels, alpha, colorTable, cov, rowFirst, rowLast, colFirst, colEnd);
}

// The composite that follows another when only `changed` of the arena can
// differ from what that one composed: in each row it reaches, the damaged
// columns that the last composite or this one covers are rewritten from the
// backdrop by the same rule (elsewhere arena and stage are unchanged, or
// uncovered both times and so backdrop both times), and the row's coverage is
// found again for the composites after. Returns the first and last arena rows
// it wrote (first > last: none).
GAME_CASE_ARM inline void recomposeDamage(uint16_t *first, uint16_t *second, const uint16_t *back0, const uint16_t *back1,
                                          const uint16_t *pixels, const uint8_t *alpha, const uint16_t *colorTable, Covered &cov,
                                          const Damage &changed, int &rowFirst, int &rowLast, int &colFirst, int &colEnd) {
    rowFirst = Height; rowLast = -1; colFirst = Width; colEnd = 0;
    int y0, y1; changed.rows(y0, y1);
    y0 = std::max(y0, 0); y1 = std::min(y1, Height);
    int run[Damage::Max][2];
    for (int y = y0; y < y1; ++y) {
        const int n = changed.runs(y, run);
        if (!n) continue;
        const uint8_t *a = alpha + y * Width;
        int x0, x1; rowCoverage(a, x0, x1);
        const int u0 = std::min<int>(x0, cov.x0[y]), u1 = std::max<int>(x1, cov.x1[y]);
        cov.x0[y] = int16_t(x0); cov.x1[y] = int16_t(x1);
        const int at = y * ScreenWidth + StageColumn;
        uint16_t *d0 = first + at, *d1 = second ? second + at : nullptr;
        const uint16_t *b0 = back0 + at, *b1 = second ? back1 + at : nullptr;
        const uint16_t *src = pixels + y * Width;
        for (int k = 0; k < n; ++k) {
            const int s0 = std::max(run[k][0], u0), s1 = std::min(run[k][1], u1);
            if (s0 >= s1) continue;
            if (y < rowFirst) rowFirst = y;
            rowLast = y;
            if (s0 < colFirst) colFirst = s0;
            if (s1 > colEnd) colEnd = s1;
            composeRow(d0, d1, b0, b1, src, a, s0, s1, colorTable);
        }
    }
}
GAME_CASE_ARM inline void recomposeDamage(uint16_t *first, uint16_t *second, const uint16_t *back0, const uint16_t *back1,
                                          const uint16_t *pixels, const uint8_t *alpha, const uint16_t *colorTable, Covered &cov,
                                          const Damage &changed, int &rowFirst, int &rowLast) {
    int colFirst, colEnd;
    recomposeDamage(first, second, back0, back1, pixels, alpha, colorTable, cov, changed, rowFirst, rowLast, colFirst, colEnd);
}
}
