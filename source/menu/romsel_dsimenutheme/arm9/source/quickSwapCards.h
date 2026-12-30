// QUICK SWAP, THE CARDS: every open game is a card, its picture in a white edge with its name on the white below it. The game one is in stands large above, the others lie
// straight below, and a blue frame says which of them the keys are about. That one is open: its whole name, and since when it waits.
//
// Row by row into one buffer, on both screens by the same hand: the ground, the shadows, the cards, the frame. Only the stretches of a row that changed (Spans).
// Pure: no platform calls. The pictures: 128 x 96 dots, or any other size.
#pragma once
#include "quickSwapLook.h"
#include <string.h>

#if defined(__arm__)
// No jump into another function at the end (memset): from ARM code that needs a bridge of the linker's, and one in the start page
// (start_page_ds9.ld) makes the whole section part of the program file.
#define QS_ARM __attribute__((target("arm"), optimize("O2", "no-optimize-sibling-calls")))
#else
#define QS_ARM
#endif
#define QS_ROW QS_ARM __attribute__((noinline))
// For what is done to every dot. The rows are compiled at another level than the rest of the program, and then the compiler only puts a function
// into them if it is told to: left to itself it made three to six calls a dot, and the first pictures of the page took three refreshes each.
#define QS_DOT inline __attribute__((always_inline))
#ifndef QS_WORDS
#define QS_WORDS(d, s, n) memcpy(d, s, n)
#endif

namespace QuickSwap {

constexpr uint16_t White = 0xFFFF, Blank = 0x8000 | 30 << 10 | 30 << 5 | 29;
constexpr int SmallW = 128, SmallH = 96, SmallDots = SmallW * SmallH;
constexpr int LargeW = 168, LargeH = 126, LargeX = 44, LargeY = 25, Rim = 4, Foot = 34;       // the one above: its picture; the white around it, and below it
constexpr int NewH = 112, NewFoot = 46;                                   // the same of the game that waits to start: three lines
QS_DOT uint32_t lanes() { uint32_t m = 0x03E07C1F;
#if defined(__arm__)
    asm("" : "+r"(m));
#endif
    return m; }
QS_DOT uint32_t apart(uint32_t c, uint32_t m) { return (c | c << 16) & m; }
QS_DOT uint16_t joined(uint32_t s) { return uint16_t(0x8000 | s | s >> 16); }

// Where the picture of card i of n lies below. One or two in one row, more in two; between two rows there is room for an open card and the frame around it.
struct Spot { int x, y, w, h; bool two, lower; };
inline Spot spot(int n, int i) {
    static constexpr uint8_t W[] = {128, 108, 76, 76, 74, 74}, H[] = {96, 81, 57, 57, 56, 56}, Step[] = {0, 122, 104, 104, 84, 84};
    n = n < 1 ? 1 : n > 6 ? 6 : n; const int first = Rules::up(n); Spot s; s.lower = i >= first; s.two = n > first; s.w = W[n - 1]; s.h = H[n - 1];
    const int in = s.lower ? n - first : first, at = s.lower ? i - first : i;
    s.x = 128 - s.w / 2 + (2 * at - (in - 1)) * Step[n - 1] / 2; s.y = !s.two ? (170 - s.h - 21) / 2 - 4 : s.lower ? 34 + s.h : 6; return s;
}

// WHAT A CARD SAYS, a level of ink a dot (0 .. 3), each line in the middle of 160 dots: its name on one line, cut where it has to be; the whole name on one or two; since when.
struct Words {
    static constexpr int W = 160, One = 0, Name = 12, Next = 29, When = 46, Rows = 58;
    uint8_t dots[W * Rows];
    bool big = false, cut = false; uint8_t lines = 1;                     // big: for one or two cards, the open one in larger letters; cut: the one line is not the whole name
    int16_t one0 = 0, one1 = 0, name0 = 0, name1 = 0, share = 0;          // from where to where the one line and the first of the whole name reach; so many dots at their beginning are the same word for word
    int more() const { return big ? lines > 1 ? 29 : 16 : lines > 1 ? 25 : 14; }      // so many rows an open card has more
    void measure() {
        const auto reach = [&](int row, int rows, int16_t &a, int16_t &b) { a = W; b = 0; for (int y = row; y < row + rows; ++y) for (int x = 0; x < W; ++x) if (dots[y * W + x]) { if (x < a) a = int16_t(x); if (x >= b) b = int16_t(x + 1); } if (a >= b) a = b = W / 2; };
        reach(One, 12, one0, one1); reach(Name, 17, name0, name1);
    }
};
// And the large one above: three lines at most.
struct Title { static constexpr int W = 172, Rows = 17 + 12 + 12; uint8_t dots[W * Rows]; int8_t row[3] = {5, 21, -1}; };      // row: how far each lies below the picture, -1: there is none

struct Placed {                                                           // a card as it stands in this refresh, all in whole dots
    int16_t x = 0, y = 0, w = 0, h = 0, rim = 3, foot = 18;               // its picture, as far as it is seen; the white around it; the white below it, edge and all
    int16_t tall = 0, open = 0; uint8_t ink = 0; bool cast = true; uint8_t flies = 0;      // tall: the picture's height with what the white has slid over; open: of 256; ink: of 16; flies: it is on its way between two places, 2: fast
    const uint16_t *from = nullptr; int16_t fw = SmallW, fh = SmallH;     // its dots, so many across and down; none: white paper
    const Words *words = nullptr; const Title *title = nullptr; unsigned says = 0;      // says: another number for other words
    int left() const { return x - rim; } int right() const { return x + w + rim; } int top() const { return y - rim; } int bottom() const { return y + h + foot; }
    bool same(const Placed &o) const { return x == o.x && y == o.y && w == o.w && h == o.h && rim == o.rim && foot == o.foot && tall == o.tall && open == o.open && ink == o.ink && from == o.from && flies == o.flies && words == o.words && title == o.title && says == o.says; }
    bool stands(const Placed &o) const { return x == o.x && y == o.y && w == o.w && rim == o.rim && tall == o.tall && from == o.from && flies == o.flies; }      // only what lies below its picture is new
};
struct Frame { int16_t l = 0, t = 0, r = 0, b = 0; uint8_t ink = 0; uint16_t colour = 0; bool operator==(const Frame &o) const { return l == o.l && t == o.t && r == o.r && b == o.b && ink == o.ink && (colour == o.colour || !ink); } };      // its outer edge; ink: of 32
constexpr int Thick = 4;

// The stretches of each row that are to be laid anew, two a row, in eights.
struct Spans {
    alignas(4) uint8_t at[192][4]; int y0 = 192, y1 = 0;
    void clear() { memset(at, 0, sizeof(at)); y0 = 192; y1 = 0; }
    bool any() const { return y0 < y1; }
    void add(int y, int x0, int x1) {
        if (y < 0 || y >= 192) return;
        const int a = (x0 < 0 ? 0 : x0) >> 3, b = ((x1 > 256 ? 256 : x1) + 7) >> 3; if (a >= b) return;
        if (y < y0) y0 = y; if (y >= y1) y1 = y + 1;
        uint8_t *const s = at[y]; const auto into = [&](int k) { if (a < s[k]) s[k] = uint8_t(a); if (b > s[k + 1]) s[k + 1] = uint8_t(b); };
        if (s[0] >= s[1]) { s[0] = uint8_t(a); s[1] = uint8_t(b); return; }
        if (a <= s[1] && b >= s[0]) into(0);
        else if (s[2] >= s[3]) { s[2] = uint8_t(a); s[3] = uint8_t(b); return; }
        else if (a <= s[3] && b >= s[2]) into(2);
        else into((a > s[1] ? a - s[1] : s[0] - b) <= (a > s[3] ? a - s[3] : s[2] - b) ? 0 : 2);
        if (s[2] < s[3] && s[2] <= s[1] && s[3] >= s[0]) { if (s[2] < s[0]) s[0] = s[2]; if (s[3] > s[1]) s[1] = s[3]; s[2] = s[3] = 0; }
    }
    void above(int y) { for (int i = y < y0 ? y0 : y; i < y1; ++i) memset(at[i], 0, 4); if (y1 > y) y1 = y; if (y0 >= y1) y0 = 192, y1 = 0; }      // nothing from this row on
    void box(int x0, int y0, int x1, int y1) { for (int y = y0 < 0 ? 0 : y0; y < y1 && y < 192; ++y) add(y, x0, x1); }
    void all(int from = 0, int to = 192) { for (int y = from; y < to; ++y) { at[y][0] = 0; at[y][1] = 32; at[y][2] = at[y][3] = 0; } if (from < y0) y0 = from; if (to > y1) y1 = to; }
    // What lies there already and stays: of a row that is laid from one side of it to the other only the two sides are.
    void spare(const Placed &c) {
        const int a = (c.x + 7) >> 3, b = (c.x + c.w) >> 3; if (c.x < 0 || c.x + c.w > 256 || a >= b) return;
        for (int y = c.y < 0 ? 0 : c.y; y < c.y + c.h && y < 192; ++y) {
            uint8_t *const s = at[y]; if (s[2] < s[3] || s[0] > a || s[1] < b) continue;
            const uint8_t from = s[0], to = s[1]; s[0] = s[1] = s[2] = s[3] = 0; int k = 0; if (from < a) s[0] = from, s[1] = uint8_t(a), k = 2; if (b < to) s[k] = uint8_t(b), s[k + 1] = to;
        }
    }
    void card(const Placed &c, int down = 0) { box(c.left() - 11, c.top() - down, c.right(), c.bottom() + 10 - down); }
    // The same of one that lies behind another, which does not move: only what looks out from behind it.
    void behind(const Placed &c, const Placed &front) {
        const int x0 = c.left() - 11, x1 = c.right(); for (int y = c.top() < 0 ? 0 : c.top(); y < c.bottom() + 10 && y < 192; ++y)
            if (y < front.top() || y >= front.bottom()) add(y, x0, x1); else { add(y, x0, x1 < front.left() ? x1 : front.left()); add(y, x0 > front.right() ? x0 : front.right(), x1); }
    }
    // `was` stood there (null: nothing did), `is` does now.
    void changed(const Placed *was, const Placed *is, int down = 0) {
        if (was && is) {
            if (was->same(*is)) return;
            if (was->stands(*is)) { const int f = (was->h < is->h ? was->y + was->h : is->y + is->h), e = was->bottom() > is->bottom() ? was->bottom() : is->bottom(); box(is->left() - 11, f - down, is->right(), e + 10 - down); return; }
        }
        if (was) card(*was, down); if (is) card(*is, down);
    }
    void rim(const Frame &f, int down = 0) {
        if (!f.ink) return;
        for (int y = f.t - down < 0 ? 0 : f.t - down; y < f.b - down && y < 192; ++y) if (y < f.t - down + Thick || y >= f.b - down - Thick) add(y, f.l, f.r); else { add(y, f.l, f.l + Thick); add(y, f.r - Thick, f.r); }
    }
};

// How much of a shadow is there i dots inside its edge, of 32; it goes five dots beyond it.
#ifndef QS_STAYS
#define QS_STAYS
#define QS_STAYS_TABLE
#endif
static constexpr uint8_t Soft[] = {1, 2, 5, 9, 13, 19, 23, 27, 30, 31};
QS_DOT int softly(int i) { return i < -5 ? 0 : i > 4 ? 32 : Soft[i + 5]; }
QS_DOT uint16_t shade(uint16_t c, int k, uint32_t m) { const uint32_t a = (apart(c, m) * (32 - k) + 0x00200401u * 12) >> 5 & m; return joined(a); }

// From line to line of a card, on dots a .. e of a row.
class Hand {
    typedef uint32_t __attribute__((may_alias)) Two;                       // two dots in one word: what runs over a whole picture goes by these
    struct { uint32_t of = 0, is = 0; } ratios[8];                         // each row asks for the same two, and nothing here divides by itself
    QS_DOT uint32_t ratio(int whole, int into) { auto &k = ratios[(whole ^ into) & 7]; const uint32_t of = uint32_t(whole) << 16 | uint32_t(into); if (k.of != of) k.of = of, k.is = (uint32_t(whole) << 16) / uint32_t(into); return k.is; }
    static QS_DOT void plain(uint16_t *line, int x, int z, uint16_t c) { if (x < z && (x & 1)) line[x++] = c; for (const uint32_t w = c | uint32_t(c) << 16; z - x >= 2; x += 2) *reinterpret_cast<Two *>(line + x) = w; if (x < z) line[x] = c; }
    uint16_t ramp[13]; int inked = -1;
    uint8_t fall[10]; int fallen = -1;                                     // how dark the ten dots at a card's side are in this row, from outside in
    // The shadow of a card l .. r on dots x .. end of a row, k0 where it is darkest: ten dots of it on either side, and all between them are the same.
    QS_ROW void shadow(uint16_t *line, int x, int end, int l, int r, int k0, bool flies) {
        if (r - l < 10) return;
        const uint32_t m = lanes(); if (k0 != fallen) { fallen = k0; for (int i = 0; i < 10; ++i) fall[i] = uint8_t((k0 * Soft[i] + 1024) >> 11); }
        uint32_t A = 0xFC1F83E0u, B = 0xFC1F07E0u; const uint32_t C = 0x00200401u * 12, D = 0x00200801u * 12;      // (turned over: the image check takes the masks for addresses)
#if defined(__arm__)
        asm("mvn %0, %0\n mvn %1, %1" : "+r"(A), "+r"(B));
#else
        A = ~A; B = ~B;
#endif
        const int side = end < l - 1 ? end : l - 1;
        if (flies) {                                                       // on its way its soft side is done two dots at a time, both as dark as the one nearer to it
            const auto dark = [&](int x) { const int i = (x | 1) - l + 11; return int(fall[i > 9 ? 9 : i]); };      // (by where it lies, so that a row done in pieces is the same)
            if (x < side && (x & 1)) { if (const int k = dark(x)) line[x] = shade(line[x], k, m); ++x; }
            for (; side - x >= 2; x += 2) if (const int k = dark(x)) {
                Two *const o = reinterpret_cast<Two *>(line + x); const uint32_t w = *o, n = uint32_t(32 - k); *o = (((w & A) * n + C) >> 5 & A) | (((w >> 5 & B) * n + D) >> 5 & B) << 5 | 0x80008000u;
            }
            if (x < side) { if (const int k = dark(x)) line[x] = shade(line[x], k, m); ++x; }
        }
        for (; x < side; ++x) if (const int k = fall[x - l + 11]) line[x] = shade(line[x], k, m);
        const int k = (k0 * 32 + 1024) >> 11, z = end < r - 11 ? end : r - 11;
        if (!k) { if (x < z) x = z; }
        else {
            const uint32_t n = uint32_t(32 - k);
            if (x < z && (x & 1)) line[x] = shade(line[x], k, m), ++x;
            for (; z - x >= 2; x += 2) { Two *const o = reinterpret_cast<Two *>(line + x); const uint32_t w = *o; *o = (((w & A) * n + C) >> 5 & A) | (((w >> 5 & B) * n + D) >> 5 & B) << 5 | 0x80008000u; }
            if (x < z) line[x] = shade(line[x], k, m), ++x;
        }
        for (; x < end && x < r - 1; ++x) if (const int q = fall[r - 2 - x]) line[x] = shade(line[x], q, m);
    }
    void ink(int alpha) {                                                  // of 256: what lies on white paper
        if (alpha == inked) return;
        inked = alpha; for (int i = 0; i < 13; ++i) { const int k = i * alpha; ramp[i] = uint16_t(0x8000 | (31 - (26 * k + 1536) / 3072) | (31 - (25 * k + 1536) / 3072) << 5 | (31 - (24 * k + 1536) / 3072) << 10); }
    }
    // Dots `from` to `to` of a line of ink, its first dot on x.
    QS_ROW void put(uint16_t *line, int a, int e, const uint8_t *row, int from, int to, int x, int alpha) {
        if (alpha <= 0) return; ink(alpha > 256 ? 256 : alpha);
        int i = from > a - x ? from : a - x; const int z = to < e - x ? to : e - x; for (; i < z; ++i) if (const int l = row[i]) line[x + i] = ramp[l * 4];
    }
    // A FAST CARD'S PICTURE is made for every second row only, and the row below has the same again: at that speed nobody sees it, and two cards that trade places came every second refresh.
    struct Twice { const uint16_t *from; int16_t x0, x1, x, w, tall, r; alignas(4) uint16_t dots[LargeW + 4]; } twice[3]; unsigned twiceAt = 0;      // (nought from the start, as all that stands for good; with a value here each start of the menu had to run it)
    static QS_DOT void across(uint16_t *line, int x0, int x1, const uint16_t *dots) {      // dots: from the even dot at or before x0
        const int a = (x0 + 1) & ~1, n = (x1 & ~1) - a; dots -= x0 & ~1; if (x0 & 1) line[x0] = dots[x0]; if (n > 0) QS_WORDS(line + a, dots + a, n * 2); if (x1 & 1 && x1 > x0) line[x1 - 1] = dots[x1 - 1];
    }
    QS_ROW void quick(uint16_t *line, int a, int e, const Placed &c, int r) {
        const int x0 = a > c.x ? a : c.x, x1 = e < c.x + c.w ? e : c.x + c.w; if (x0 >= x1) return;
        r &= ~1; for (const Twice &t : twice) if (t.from == c.from && t.r == r && t.x0 == x0 && t.x1 == x1 && t.x == c.x && t.w == c.w && t.tall == c.tall) { across(line, x0, x1, t.dots); return; }
        picture(line, a, e, c, r); if (x1 - x0 > LargeW) return;
        Twice &t = twice[twiceAt]; twiceAt = twiceAt == 2 ? 0 : twiceAt + 1; t.from = c.from; t.r = int16_t(r); t.x0 = int16_t(x0); t.x1 = int16_t(x1); t.x = c.x; t.w = c.w; t.tall = c.tall;
        const int first = x0 & ~1; QS_WORDS(t.dots, line + first, size_t(((x1 + 1) & ~1) - first) * 2);
    }
    QS_ROW void picture(uint16_t *line, int a, int e, const Placed &c, int r) {
        const int x0 = a > c.x ? a : c.x, x1 = e < c.x + c.w ? e : c.x + c.w; if (x0 >= x1) return;
        if (!c.from) { plain(line, x0, x1, Blank); return; }
        if (c.w == c.fw && c.tall == c.fh) { const uint16_t *const t = c.from + r * c.fw - c.x; int x = x0; if (x & 1) line[x] = t[x], ++x; const int n = (x1 - x) & ~1; if (((x - c.x) & 1) == 0) QS_WORDS(line + x, t + x, n * 2); else for (int i = 0; i < n; ++i) line[x + i] = t[x + i]; if (x + n < x1) line[x1 - 1] = t[x1 - 1]; return; }
        const uint32_t du = ratio(c.fw, c.w), dv = ratio(c.fh, c.tall); uint32_t u = (x0 - c.x) * du + du / 2; const uint32_t v = r * dv + dv / 2; uint16_t *o = line + x0, *const z = line + x1;
        const auto at = [](const uint16_t *row, uint32_t u) __attribute__((always_inline)) -> uint32_t { return *reinterpret_cast<const uint16_t *>(reinterpret_cast<const uint8_t *>(row) + (u >> 15 & 0x1FFFEu)); };
        if (c.w > c.fw || c.w > SmallW || c.flies > 1) {                   // on its way between the screens
            const uint16_t *const t = c.from + (v >> 16) * c.fw; if (reinterpret_cast<uintptr_t>(o) & 2) { *o++ = uint16_t(at(t, u) | 0x8000); u += du; }
            for (; z - o >= 4; o += 4) {                                   // two words in one go
                uint32_t s = at(t, u); u += du; s |= at(t, u) << 16; u += du; uint32_t q = at(t, u); u += du; q |= at(t, u) << 16; u += du;
                reinterpret_cast<Two *>(o)[0] = s | 0x80008000u; reinterpret_cast<Two *>(o)[1] = q | 0x80008000u;
            }
            for (; z - o >= 2; o += 2) { uint32_t s = at(t, u); u += du; s |= at(t, u) << 16; u += du; *reinterpret_cast<Two *>(o) = s | 0x80008000u; }
            if (o < z) *o = uint16_t(at(t, u) | 0x8000); return;
        }
        const uint16_t *const p = c.from + ((v - dv / 4) >> 16) * c.fw, *const q = c.from + ((v + dv / 4) >> 16) * c.fw; const uint32_t half = du / 4, m = lanes();      // four looks a dot, evenly over what it stands for;
        if (c.flies) {                                                     // two of them on its way, corner to corner: with four, two cards that trade places came every second refresh only
            u -= half; if (reinterpret_cast<uintptr_t>(o) & 2) { *o++ = uint16_t(((at(p, u) & 0x7BDEu) + (at(q, u + 2 * half) & 0x7BDEu)) >> 1 | 0x8000); u += du; }
            for (; z - o >= 2; o += 2) {                                   // two dots in one word
                uint32_t s = at(p, u), r = at(q, u + 2 * half); u += du; s |= at(p, u) << 16; r |= at(q, u + 2 * half) << 16; u += du;
                *reinterpret_cast<Two *>(o) = ((s & 0x7BDE7BDEu) + (r & 0x7BDE7BDEu)) >> 1 | 0x80008000u;
            }
            if (o < z) *o = uint16_t(((at(p, u) & 0x7BDEu) + (at(q, u + 2 * half) & 0x7BDEu)) >> 1 | 0x8000);
            return;
        }
        for (u -= half; o < z; u += du) { const int i = u >> 16, j = (u + 2 * half) >> 16; const uint32_t s = (apart(p[i], m) + apart(p[j], m) + apart(q[i], m) + apart(q[j], m) + 0x00400802u) >> 2 & m; *o++ = joined(s); }
    }
    static int smooth(int q) { return q * q * (768 - 2 * q) >> 16; }
    void words(uint16_t *line, int a, int e, const Placed &c, int r) {     // r rows below the picture
        const Words &w = *c.words; const int all = c.ink * 16, q = c.open, z = smooth(q), left = c.x + c.w / 2 - Words::W / 2; const auto row = [&](int first, int i) { return w.dots + (first + i) * Words::W; };
        if (!w.cut && w.lines == 1 && (!w.big || q < 6)) { if (const int i = r - 4; i >= 0 && i < 12) put(line, a, e, row(Words::One, i), 0, Words::W, left, all); }
        else if (!w.cut && w.lines == 1) {                                 // the same word, larger
            const int high = 11 * 256 + 5 * z, i = (r * 256 + 128 - (1152 - 384 * z / 256)) * 4096 / high;      // of 256: which row of the larger letters
            if (i >= 0 && i < 17 * 256) {
                if (z > 250) put(line, a, e, row(Words::Name, i >> 8), 0, Words::W, left, all);
                else {
                    const int from = w.one1 - w.one0, to = w.name1 - w.name0, wide = from * 256 + (to - from) * z; if (wide > 0 && to > 0) {
                        const uint8_t *const p = row(Words::Name, i >> 8) + w.name0; const int x0 = (left + Words::W / 2) * 256 - wide / 2, step = to * 65536 / wide; ink(all > 256 ? 256 : all);
                        for (int x = a > (x0 >> 8) ? a : x0 >> 8; x < e; ++x) { const int at = (x * 256 + 128 - x0) * step / 256 - 128, k = at >> 8; if (k >= to) break; const int f = (at & 255) >> 6, l = (k >= 0 ? p[k] : 0) * (4 - f) + (k + 1 < to && k >= -1 ? p[k + 1] : 0) * f; if (l) line[x] = ramp[l]; }
                    }
                }
            }
        } else if (w.big) {
            if (const int i = r - 4; i >= 0 && i < 12) put(line, a, e, row(Words::One, i), 0, Words::W, left, all * (256 - 3 * q) >> 8);
            if (const int i = r - 3; i >= 0 && i < 17) put(line, a, e, row(Words::Name, i), 0, Words::W, left, q < 48 ? 0 : all * (q < 176 ? 2 * (q - 48) : 256) >> 8);
        } else if (const int i = r - 4; i >= 0 && i < 12) {                // what both have goes over to its new place; the rest of the one goes, the rest of the other comes
            const int on = (w.one0 - w.name0) * (256 - q) / 256;
            put(line, a, e, row(Words::One, i), w.one0 + w.share, Words::W, left - (w.one0 - w.name0) + on, all * (256 - 3 * q) >> 8);
            put(line, a, e, row(Words::Name, i), w.name0 + w.share, Words::W, left + on, all * (2 * q - 128) >> 8);
            put(line, a, e, row(Words::Name, i), 0, w.name0 + w.share, left + on, all);
        }
        if (!q) return;
        if (w.lines > 1) if (const int i = r - (w.big ? 16 + ((256 - z) * 5 >> 8) : 15 + ((256 - z) * 4 >> 8)); i >= 0 && i < 17) put(line, a, e, row(Words::Next, i), 0, Words::W, left, all * (2 * q - 128) >> 8);
        const int t = q <= 64 ? 0 : smooth((q - 64) * 4 / 3), i = r - ((w.big ? 6 + 13 * w.lines : 5 + 11 * w.lines) + ((256 - t) * 9 >> 8)); if (t && i >= 0 && i < 12) put(line, a, e, row(Words::When, i), 0, Words::W, left, all * t * 184 >> 16);
    }
    void title(uint16_t *line, int a, int e, const Placed &c, int r) {
        static constexpr uint8_t First[] = {0, 17, 29}, Rows[] = {17, 12, 12}, Ink[] = {16, 12, 10};
        for (int k = 0; k < 3; ++k) if (const int i = r - c.title->row[k]; c.title->row[k] >= 0 && i >= 0 && i < Rows[k]) put(line, a, e, c.title->dots + (First[k] + i) * Title::W, 0, Title::W, c.x + c.w / 2 - Title::W / 2, c.ink * Ink[k]);
    }
public:
    QS_ROW void card(uint16_t *line, int y, int a, int e, const Placed &c) {
        const int l = c.left(), r = c.right(), t = c.top(), b = c.bottom(); const bool in = y >= t && y < b; if (a < l - 11) a = l - 11; if (e > r) e = r; if (a < 0) a = 0; if (a >= e) return;
        if (c.cast) { const int s = softly(y - t - 6), z = softly(b + 5 - y), k0 = (s < z ? s : z) * 23; const int end = in ? (e < l ? e : l) : (e < r - 1 ? e : r - 1); if (k0 && a < end) shadow(line, a, end, l, r, k0, c.flies); }
        if (!in) return; if (a < l) a = l; if (a >= e) return;
        const int row = y - c.y;
        if (row >= 0 && row < c.h) { plain(line, a, e < c.x ? e : c.x, White); plain(line, a > c.x + c.w ? a : c.x + c.w, e, White); if (c.flies > 1 && c.from) quick(line, a, e, c, row); else picture(line, a, e, c, row); return; }
        plain(line, a, e, White);
        if (row >= c.h && c.ink && y < b - 2) { if (a < l + 2) a = l + 2; if (e > r - 2) e = r - 2; if (c.words) words(line, a, e, c, row - c.h); else if (c.title) title(line, a, e, c, row - c.h); }
    }
    static QS_ROW void frame(uint16_t *line, int y, int a, int e, const Frame &f) {
        if (!f.ink || y < f.t || y >= f.b) return;
        const uint32_t m = lanes(), c = apart(f.colour, m) * f.ink; const int d = y - f.t < f.b - 1 - y ? y - f.t : f.b - 1 - y, in = d == 0 ? 2 : d == 1 ? 1 : 0, l = f.l + in, r = f.r - in;
        const auto lay = [&](int x, int z) { if (x < a) x = a; if (z > e) z = e; if (f.ink >= 32) for (; x < z; ++x) line[x] = f.colour; else for (; x < z; ++x) line[x] = joined((apart(line[x], m) * (32 - f.ink) + c) >> 5 & m); };
        if (d < Thick) lay(l, r); else { lay(l, f.l + Thick); lay(f.r - Thick, r); }
    }
    // A line of ink on whatever lies there: dark, or white on a dark or strong ground; around the letters (4) a breath of the other one.
    static void note(uint16_t *line, const uint8_t *row, int w, int x, int k, bool light) {
        const uint32_t m = lanes(), white = apart(White, m), dark = apart(0x8000 | 5 | 6 << 5 | 7 << 10, m);
        for (int i = 0; i < w; ++i) if (const int l = row[i]) { const int n = l > 3 ? k * 2 / 5 : l * k / 3; line[x + i] = joined((apart(line[x + i], m) * (32 - n) + ((l > 3) == light ? dark : white) * n) >> 5 & m); }
    }
};

// WHO LIES WHERE IN A ROW: of the ground and of each card, from the lowest to the uppermost, only that which none above it covers: a dot is made once, however many lie there. (A card on its way
// over two others was made three times, and came every second refresh only.) It is the same for all rows from one edge of a card to the next, and is worked out once for those: for every row anew it
// took as long as a third of the pictures themselves.
struct Plan {
    static constexpr int Lying = 10;                                       // so many cards at most, those in the air among them
    struct Piece { const Placed *c; int16_t a, e; } p[(Lying + 1) * (Lying + 2) / 2];      // dots a .. e of a card; null: of the ground
    int n = 0, from = 0, till = 0, a = 0, e = 0; bool up = false;
    bool holds(int y, int a_, int e_, bool up_) const { return y >= from && y < till && a == a_ && e == e_ && up == up_; }
    // on: the cards of a screen, the lowest first.
    void make(const Placed *const *on, int many, int y, int a_, int e_, bool up_) {
        const Placed *c[Lying]; int k = 0; n = 0; from = y; till = 192; a = a_; e = e_; up = up_;
        for (int i = 0; i < many; ++i) {
            const Placed &o = *on[i]; const int t = o.top(), b = o.bottom(); for (const int edge : {t, b, b + 10}) if (edge > y && edge < till) till = edge;
            if (y >= t && y < b + 10) c[k++] = &o;
        }
        for (int i = -1; i < k; ++i) cut(c, k, i, i + 1, y, a, e);
    }
private:
    void cut(const Placed *const *c, int k, int i, int j, int y, int x, int z) {      // card i, or the ground (-1), under those from j on; dots x .. z, for the ground even ones
        for (; j < k; ++j) {
            const Placed &o = *c[j]; if (y < o.top() || y >= o.bottom()) continue;
            int l = o.left(), r = o.right(); if (i < 0) l = (l + 1) & ~1, r &= ~1; if (l >= r || l >= z || r <= x) continue;
            if (l > x) cut(c, k, i, j + 1, y, x, l); x = r; if (x >= z) return;
        }
        if (i >= 0) { if (x < c[i]->left() - 11) x = c[i]->left() - 11; if (z > c[i]->right()) z = c[i]->right(); if (x >= z) return; }
        p[n++] = {i < 0 ? nullptr : c[i], int16_t(x), int16_t(z)};
    }
};
constexpr uint16_t Blue[] = {0x8000 | 2 | 15 << 5 | 29 << 10, 0x8000 | 4 | 16 << 5 | 30 << 10, 0x8000 | 5 | 18 << 5 | 30 << 10, 0x8000 | 6 | 20 << 5 | 31 << 10, 0x8000 | 7 | 23 << 5 | 31 << 10};      // it breathes between these

// ---- how they move. The others make room; a card opens and closes; the frame goes to another one.
struct Glide {                                                            // so many values that get there together, slowly at first
    static constexpr int N = 7; Fx p[N], v[N], to[N]; bool rests = true;      // the picture's middle and its size; the white below; two rows; how much of what an open card needs lies above it
    void set() { for (int i = 0; i < N; ++i) p[i] = to[i], v[i] = 0; rests = true; }
    void step() { rests = true; for (int i = 0; i < N; ++i) { const Fx d = to[i] - p[i]; if (abs(d) < Fx(.4) * (i > 4 ? Fx(.05) : Fx(1)) && abs(v[i]) < Fx(.3)) { p[i] = to[i]; v[i] = 0; continue; } v[i] += d * Fx(.085) - v[i] * Fx(.5); p[i] += v[i]; rests = false; } }
    void aim(const Spot &s) { to[0] = Fx(2 * s.x + s.w) * Fx(.5); to[1] = Fx(2 * s.y + s.h) * Fx(.5); to[2] = s.w; to[3] = s.h; to[4] = s.two ? 18 : 19; to[5] = s.two; to[6] = !s.two ? Fx(.5) : Fx(s.lower); }
};
struct Card {
    bool on = false; Glide at; Fx e, ev, more = 12; Fx goal; uint8_t ink = 0;
    void opens() { ev += (goal - e) * Fx(.115) - ev * Fx(.52); e += ev; if (abs(goal - e) < Fx(.01) && abs(ev) < Fx(.01)) e = goal, ev = 0; }
    bool rests() const { return at.rests && e.v == goal.v; }
    Placed placed() const {
        Placed c; const Fx o = clamp(e, 0, 1.05); const int w = at.p[2].round(), h = at.p[3].round(), more_ = (o * more).round(), six = (o * Fx(6)).round(), few = more_ < six ? more_ : six, out = few + (Fx(more_ - few) * (Fx(1) - at.p[5])).round();
        c.w = int16_t(w); c.tall = int16_t(h); c.h = int16_t(h - (more_ - out)); c.x = int16_t((at.p[0] - Fx(w) * Fx(.5)).round()); c.y = int16_t((at.p[1] - Fx(h) * Fx(.5)).round() - (Fx(out) * at.p[6]).round());
        c.rim = o > Fx(.5) ? 4 : 3; c.foot = int16_t(at.p[4].round() + more_); c.open = int16_t(clamp(o, 0, 1).v >> 8); c.ink = ink; return c;
    }
};
struct Ring {                                                             // the frame's own way: a dot of the two screens as one, the lower one below row 192
    Fx p[4], v[4], last[4]; int ink = 0; bool rests = true; int beat = 0, whose = -1;
    static void around(const Placed &c, int down, Fx *to) { to[0] = c.left() - 2; to[1] = c.top() - 2 + down; to[2] = c.right() + 2; to[3] = c.bottom() + 2 + down; }
    void set(const Fx *to) { for (int i = 0; i < 4; ++i) p[i] = to[i], v[i] = 0; rests = true; }
    void on(int k, const Fx *to) { for (int i = 0; i < 4; ++i) { if (k == whose) p[i] += to[i] - last[i]; last[i] = to[i]; } whose = k; }      // its card moves or opens: with it, dot for dot
    void step(const Fx *to) {
        rests = true; for (int i = 0; i < 4; ++i) {
            const Fx d = to[i] - p[i]; if (abs(d) <= Fx(.6) && abs(v[i]) < Fx(2)) { p[i] = to[i]; v[i] = 0; continue; }
            const Fx soft = abs(d) * Fx(.13) + abs(v[i]) * Fx(.3) + Fx(1.2); Fx w = d * Fx(.34); if (w > v[i] + soft) w = v[i] + soft; if (w < v[i] - soft) w = v[i] - soft; v[i] = w; p[i] += w; rests = false;
        }
    }
    Frame frame() const { Frame f; f.l = int16_t(p[0].round()); f.t = int16_t(p[1].round()); f.r = int16_t(p[2].round()); f.b = int16_t(p[3].round()); f.ink = uint8_t(ink); f.colour = Blue[((sinTurn(beat * 939) + Fx(1)) * Fx(2)).round()]; return f; }
};

}  // namespace QuickSwap
