#include <stdbool.h>
#include <stddef.h>
#include "hopgx.h"
#include "home_hw_words.h"
#define R32(a) (*(volatile uint32_t *)(a))
#define R16(a) (*(volatile uint16_t *)(a))
#define R8(a)  (*(volatile uint8_t *)(a))
/* A chip that is locked up takes nothing any more, and once its list is full the processor stands in the next store for good: so nothing goes to it then. */
#define GX(c)  (*(stuck ? &nowhere : (volatile uint32_t *)(0x04000400u + 4u * (c))))
enum { MODE = 0x10, PUSH, POP, STORE, RESTORE, IDENT, LOAD44, LOAD43, MULT44, MULT43, MULT33, COLOR = 0x20, NORMAL, TEXC, VTX16, VTX10, POLY = 0x29, TPARAM, TPAL, DIFAMB = 0x30, SPEEMI, LIGHTCOL = 0x33, SHINE, BEGIN = 0x40, END, SWAP = 0x50, VIEW = 0x60, BOXTEST = 0x70, POSTEST, VECTEST };
static bool stuck;                              /* the chip did not come to rest within a second: no wait after that, and nothing is sent */
static volatile uint32_t nowhere;
#define STAT R32(0x04000600u)
#define ONE 4096
#define W   0x4000                              /* w of every test point: one step of z is one step of the 15-bit depth */
unsigned hopGxFrames;
/* where it is, for the second processor, which writes it to the card (home_hop.h HOP_STEP9_AT, past the cache) */
static void here(uint32_t n) { volatile uint32_t *const w = (volatile uint32_t *)(0x02477000u + 0x5F0u + 0x0A000000u); w[0] = n; w[1] = STAT; w[2] = R32(0x04000604u); w[3] = hopGxFrames; }
static bool rest(uint32_t limit) { if (stuck) return false; for (uint32_t n = 0; STAT & (1u << 27 | 1u << 14); ++n) if (n >= limit) return false; return true; }
static void soon(void) { rest(3000u); }         /* where a command may lack numbers: whether that counts as work is not in the manual */
static void idle(void) { if (!stuck && !rest(4000000u)) stuck = true; }
static void clip(int32_t *m) { idle(); for (unsigned i = 0; i < 16; ++i) m[i] = (int32_t)R32(0x04000640u + 4u * i); }
static void vecm(int32_t *m) { idle(); for (unsigned i = 0; i < 9; ++i) m[i] = (int32_t)R32(0x04000680u + 4u * i); }
static void load(const int32_t *m) { for (unsigned i = 0; i < 16; ++i) GX(LOAD44) = (uint32_t)m[i]; }
static void loadVec(const int32_t *v) { for (unsigned i = 0; i < 16; ++i) GX(LOAD44) = i == 15 ? ONE : (i & 3) == 3 || i > 11 ? 0 : (uint32_t)v[(i >> 2) * 3 + (i & 3)]; }
static int same(const int32_t *a, const int32_t *b, unsigned n) { while (n--) if (a[n] != b[n]) return 0; return 1; }

/* The current matrix kind. A shear (row 0 += 11 x row 1, exact) is laid on whatever is current: nothing changes = textures; the direction
 * changes too = both; else projection or position. Those two show only as their product, so the shear is taken out of the one, then of the
 * other: the pair that gives the old product is right. If both do (a position of 1, or one that swaps with a shear), its own corner tells: a
 * position without anything there has not been sheared, one with exactly the shear there has. */
#define SHEAR 11
static bool gives(const int32_t *p, const int32_t *q, const int32_t *product)
{
    int32_t c[16];
    GX(MODE) = 0; load(p); GX(MODE) = 1; load(q); clip(c);
    return same(c, product, 16);
}
static void shear(int32_t by) { for (unsigned i = 0; i < 9; ++i) GX(MULT33) = i == 1u ? (uint32_t)(by * ONE) : i & 3u ? 0 : ONE; }
static void matrices(HopGx *h)
{
    int32_t c0[16], c1[16], v0[9], v1[9], *p = h->proj, *q = h->pos, P[16], Q[16];
    clip(c0); vecm(v0);
    shear(SHEAR);
    clip(c1); vecm(v1);
    h->mode = !same(v0, v1, 9) ? 2 : same(c0, c1, 16) ? 3 : 1;                    /* 1: or 0 */
    if (h->mode >= 2) shear(-SHEAR);
    if ((h->mode == 3 && !(c0[4] | c0[5] | c0[6] | c0[7])) || (h->mode == 1 && !(v0[3] | v0[4] | v0[5]))) h->lost |= HOPGX_MATRIX;      /* a row of nothing: no shear shows */
    GX(MODE) = 2; GX(STORE) = 31; GX(IDENT) = 0;
    clip(p);                                    /* the projection (sheared, if that was the current kind) */
    GX(MODE) = 0; GX(RESTORE) = 0; clip(h->projSt);
    GX(IDENT) = 0; GX(MODE) = 2; GX(RESTORE) = 31; clip(q);
    for (unsigned i = 0; i < 9; ++i) h->vec[i] = v0[i];
    if (h->mode == 1) {
        for (unsigned i = 0; i < 16; ++i) { P[i] = i < 4 ? p[i] - SHEAR * p[i + 4] : p[i]; Q[i] = i < 4 ? q[i] - SHEAR * q[i + 4] : q[i]; }
        bool a = gives(P, q, c0), b = gives(p, Q, c0);
        if (a && b) { a = !q[1]; b = q[1] == SHEAR * q[5]; }
        if (a == b) h->lost |= HOPGX_MATRIX;
        if (a) { h->mode = 0; for (unsigned i = 0; i < 4; ++i) p[i] = P[i]; } else for (unsigned i = 0; i < 4; ++i) q[i] = Q[i];
    }
    if (!gives(p, q, c0)) h->lost |= HOPGX_MATRIX;
    GX(MODE) = 0; GX(IDENT) = 0; GX(MODE) = 2;
    for (unsigned n = 0; n < 31; ++n) { GX(RESTORE) = n; clip(h->slot[n]); vecm(h->slot[n] + 16); }
}
/* ---- a game stopped in the middle of a command ----
 * Some of a command's numbers have come: they would stay in front of the numbers of the next command that takes more than one, and of every one
 * after it. The test of a place takes two (and changes nothing but its result), so one word too many or too few shows: sent word by word, the
 * second and the third give the same result if nothing was left over. */
#define PLACE 0x12340567u
static uint32_t placed(void) { GX(POSTEST) = PLACE; soon(); return R32(0x04000620u) ^ R32(0x04000624u) << 1 ^ R32(0x04000628u) << 2 ^ R32(0x0400062Cu) << 3; }
static bool leftOver(void)
{
    placed();
    const uint32_t two = placed();
    if (placed() != two) return true;
    placed();
    return false;
}
/* ---- the test pictures ---- */
static uint32_t capAt;
static void blank(void) { while (R16(0x04000006u) == 192u) {} while (R16(0x04000006u) != 192u) {} ++hopGxFrames; ((volatile uint32_t *)(0x02477000u + 0x5F0u + 0x0A000000u))[3] = hopGxFrames; }
static void change(void) { idle(); GX(SWAP) = 0; blank(); idle(); }               /* (the chip rests again once the new list is in use) */
/* the list is sent: it is drawn after the next blank, shown and captured in the picture after that */
#define LAYERS 0x100u                           /* ... with the main screen's layers and windows (a block may be on the screen meanwhile) */
static void shoot(unsigned cap)
{
    capAt = 0x06800000u + 0x20000u * (cap & 3u);
    change();
    R32(0x04000064u) = (0x80000000u | 3u << 20 | 1u << 24) ^ cap << 16;          /* 256 x 192, the 3D picture alone */
    blank();
    for (uint32_t n = 0; R32(0x04000064u) >> 31; ++n) if (n > 400000u) { stuck = true; break; }
}
static uint16_t dot(unsigned x, unsigned y) { return R16(capAt + 2u * (y * 256u + x)); }
static void v(int32_t x, int32_t y, int32_t z) { GX(VTX16) = (uint16_t)x | (uint32_t)(uint16_t)y << 16; GX(VTX16) = (uint16_t)z; }
static void quad(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t z) { GX(BEGIN) = 1; v(x0, y0, z); v(x0, y1, z); v(x1, y1, z); v(x1, y0, z); GX(END) = 0; }
/* cell n of 32 columns: 8 x 6 dots (whole steps in both directions); at(n) reads its middle. d: 15-bit depth */
#define CX (2 * W / 32)
#define CY (2 * W / 32)
static void cell(unsigned n, int32_t d) { const int32_t x = -W + (int32_t)(n & 31u) * CX, y = W - (int32_t)(n >> 5) * CY; quad(x, y, x + CX, y - CY, d - 0x3FFF); }
static uint16_t at(unsigned n) { return dot((n & 31u) * 8u + 4u, (n >> 5) * 6u + 3u); }
#define OPAQUE 0x001F00C0u
#define NEAR 3
static const int32_t own[16] = { ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, W };
static void ours(void) { GX(MODE) = 0; load(own); GX(MODE) = 2; GX(IDENT) = 0; }

/* ---- a polygon the game has begun ----
 * The chip locks up for good (GBATEK) if the pictures change while a polygon lacks corners. A game stopped between two corners leaves that behind,
 * and it goes on with the rest of them later. So: send corners and watch the count of polygons. How far apart it goes up tells the kind (1 a strip
 * of triangles, 2 a strip of squares, 3 triangles, 4 squares), where it goes up how many corners had come. A ring in both directions and a
 * zigzag in both, for a polygon that shows one side only. 72 corners in all: every kind stands then where it stood. */
static unsigned polygons(void) { soon(); return R32(0x04000604u) & 0xFFFu; }
static bool corner(int32_t x, int32_t y) { const unsigned n = polygons(); v(x, y, NEAR - 0x3FFF); return polygons() != n; }
static bool round8(unsigned n, int32_t way) { static const int8_t c[8] = { 2, 1, -1, -2, -2, -1, 1, 2 }; return corner(c[n & 7u] * way * 0x1000, c[(n - 2u) & 7u] * 0x1000); }
static unsigned openPolygon(HopGx *h)
{
    unsigned gap = 5, last = 0, n = 0;
    for (unsigned t = 0; t < 4u; ++t) {
        uint32_t seen = 0; const int32_t way = t & 1u ? -1 : 1;
        for (unsigned i = 0; i < 18u; ++i) {
            const bool up = t < 2u ? round8(i, way) : corner((i & 1u ? 0x2000 : -0x2000) * way, 0x3000 - (int32_t)(i >> 1) * 0xA00);
            ++n; seen <<= 1;
            if (!up || i < 3u) continue;                                          /* the first three share a polygon with corners from before */
            last = n; seen |= 1u;
            for (unsigned g = 1; g < gap; ++g) if (seen >> g & 1u) gap = g;
        }
    }
    if (gap == 5u) { h->lost |= HOPGX_OPEN; return 0; }                            /* no polygon since power-on, or one that shows no side (hopgx.h) */
    const unsigned kind = (gap + 1u) & 3u, step = gap;                            /* 1 2, 2 3, 3 0, 4 1 */
    unsigned come = 72u - last; while (come >= step) come -= step;                                    /* the last polygon was whole with corner "last" */
    for (unsigned i = come; i && i < step; ++i) round8(i, 1);                          /* make it whole */
    return kind | come << 2;
}

/* Commands sent as a list (04000400): up to four in a word, then their numbers. If the word has come and not all numbers, the chip takes what comes
 * next for them, whoever sends it. How many are missing: words are sent that are a command of their own (a direction to test) as soon as they are
 * not swallowed; the first result tells. What did each of them end? A strip of triangles is open meanwhile and whole all the time (a BEGIN or SWAP
 * may be among them), so every corner counts a polygon; and after each word comes a corner of ours: if that counts none, the number was a BEGIN's.
 * Ours go round four places, two after each word: no three in a row lie on one line, so nothing depends on whether the chip counts a polygon without an area.
 * In between only commands of one number or none: longer ones would mix with those of the list.
 * On the way back the chip is to wait for so many again, for tests that change nothing, with a corner and a BEGIN wherever the game has one: its
 * polygon must get as many as it counts on, in its kind. Everything else has been read by now. */
#define LIST GX(0)
static bool tip(unsigned n) { const unsigned p = polygons(); GX(VTX10) = (n & 1u ? 0x80u : 0x380u) | (n & 2u ? 0x40u : 0x380u) << 10; return polygons() != p; }
static void strip(void) { GX(BEGIN) = 2; for (unsigned i = 0; i < 3u; ++i) tip(i); }
static void plain(void) { GX(MODE) = 0; GX(RESTORE) = 0; GX(MODE) = 2; GX(IDENT) = 0; GX(POLY) = OPAQUE | 1u << 13; GX(VIEW) = 0xBFFF0000u; }      /* (the projection's own place holds ours) */
static void missing(HopGx *h, bool part)
{
    uint32_t ends = 0, begins = 0, w = 0; unsigned n = 0, i = 0, at3 = 3;
    R16(0x04000610u) = 0x7FFF; ours(); GX(MODE) = 0; GX(STORE) = 0; plain(); strip(); GX(VECTEST) = 0;
    if (part) GX(VTX16) = VECTEST;                                                /* the numbers that had come went lost at the start: one again */
    for (;; ++n) {
        const uint32_t bit = n < 32u ? 1u << n : 0;
        plain();
        const unsigned p = polygons();
        LIST = VECTEST; rest(150000u);                                            /* (after a SWAP's number the chip rests at the next blank) */
        if (R16(0x04000630u) || n == 130u) break;
        if (polygons() > p) ends |= bit;
        plain();
        for (i = 0; !tip(at3++) && i < 6u; ++i) {}
        if (i) { if (!(ends & bit)) begins |= bit; strip(); at3 = 3; } else tip(at3++);
    }
    n = n ? n - 1u : 0;
    leftOver();
    if (n > 12u) h->lost |= HOPGX_HALF;
    i = 0;
    for (unsigned k = 0; i < n && k < 4u; ++k) {
        unsigned r = 0, c; while (i + r < n && !(i + r < 32u && (ends | begins) >> (i + r) & 1u)) ++r;
        if (!r) { c = begins >> i & 1u ? BEGIN : VTX10; r = 1; }
        else if (r == 1u && i < 31u && ends >> (i + 1u) & 1u) { c = VTX16; r = 2; }
        else if (r > 8u && r > 3u * (4u - k - (i + r < n))) { if (r >= 32u) { c = SHINE; r = 32; } else if (r >= 16u) { c = LOAD44; r = 16; } else { c = MULT33; r = 9; } }
        else { if (r > 3u) r = 3; c = VECTEST + 1u - r; }
        w |= c << 8u * k; i += r;
    }
    if (i < n) h->lost |= HOPGX_HALF;
    h->half = (uint8_t)n; h->list = w; h->part = part && !n;
}

/* ---- fog ----
 * Its offset, its 32 densities and its colour are three unknowns that only show together. With a step of one depth (shift 10) the whole table lies
 * within 32 depths: entry k counts at offset + k + 1. So: find where the ramp is (1 and 2), take the ramp over sixteen greys (3), and only then
 * put a table of our own in: it shows the offset to the depth, and at its full density the fog's bare colour (4). Then the ramp can be solved.
 * A table with the same density everywhere has no ramp: the greys at once, then our own table twice. Four pictures either way, also when the game
 * has the fog switched off at the moment: it may use the words again later. */
static void table(uint32_t first, uint32_t others) { for (unsigned i = 0; i < 8u; ++i) R32(0x04000360u + 4u * i) = i ? others : first; }
static void pair(unsigned n, int32_t d) { d = d < 0 ? 0 : d > 0x7FFF ? 0x7FFF : d; GX(COLOR) = 0; cell(2u * n, d); GX(COLOR) = 0x7FFF; cell(2u * n + 1u, d); }
static __attribute__((noinline)) bool alike(unsigned n) { return at(2u * n) == at(0) && at(2u * n + 1u) == at(1); }
static int32_t coarse(unsigned n) { return n ? (int32_t)(n * 256u - 1u) : 0; }
static void fogged(void) { GX(POLY) = OPAQUE | 0x8000u | 1u << 24; }
/* the first depth that differs from the ones before it, in two pictures; -1 if all are alike */
static int32_t edgeOf(unsigned cap, bool *all, unsigned *at2)
{
    unsigned n = 1;
    fogged(); for (unsigned i = 0; i < 129u; ++i) pair(i, coarse(i));
    shoot(cap);
    while (n < 129u && alike(n)) ++n;
    *all = n == 129u; if (*all) return -1;
    const int32_t from = coarse(n - 1u);
    fogged(); for (unsigned i = 0; i < 257u; ++i) pair(i, from + (int32_t)i);
    shoot(cap);
    for (n = 1; n < 257u && alike(n); ++n) {}
    *at2 = n; return n == 257u ? -1 : from + (int32_t)n;
}
static void greys(unsigned block, int32_t from) { fogged(); for (unsigned n = 0; n < 1024u; ++n) { GX(COLOR) = (2u * (n & 15u) + 1u) * 0x421u; const int32_t d = from + (int32_t)(n >> 4); cell(n, d < 0 ? 0 : d > 0x7FFF ? 0x7FFF : d); } shoot(block); }
static unsigned six(unsigned c) { return c ? 2u * c + 1u : 0; }
static void fog(HopGx *h, unsigned cap, unsigned other)
{
    bool flat, none; unsigned n = 0;
    R32(0x04000060u) = 1u << 7 | 10u << 8;
    int32_t from = edgeOf(cap, &flat, &n) - 32;                                   /* the 64 depths that hold all of the ramp */
    if (flat) from = 0; else if (from < -32) h->lost |= HOPGX_FOG;
    greys(other, from);
    table(0x7F7F7F00u, 0x7F7F7F7Fu);
    unsigned c;
    if (flat) {
        const int32_t d = edgeOf(cap, &none, &n);
        if (d < 2) { h->lost |= HOPGX_FOG; c = at(256); } else { h->fogOffset = (uint16_t)(d - 2); c = at(2u * n); }
    } else {
        fogged(); for (unsigned i = 0; i < 64u; ++i) pair(i, from + (int32_t)i);
        shoot(cap);
        c = at(126);
        for (n = 1; n < 64u && alike(n); ++n) {}      /* our entry 1: offset + 2 */
        if (n == 64u || from + (int32_t)n < 2) { h->lost |= HOPGX_FOG; n = 2; } else h->fogOffset = (uint16_t)(from + (int32_t)n - 2);
    }
    h->fogColor = (c & 0x7FFFu) | (c >> 15 ? 31u << 16 : 0);                       /* its alpha: there or not */
    capAt = 0x06800000u + 0x20000u * other;
    for (unsigned k = 0; k < 32u; ++k) {
        const unsigned row = flat ? 0 : (n + k - 1u) & 63u; unsigned a = 129, b = 0;
        for (unsigned d = 0; d < 129u; ++d) {
            unsigned g = 0;
            for (; g < 48u; ++g) {
                const unsigned sh = g / 16u * 5u, want = at(row * 16u + (g & 15u)) >> sh & 31u;
                if ((six(h->fogColor >> sh & 31u) * d + six(2u * (g & 15u) + 1u) * (128u - d)) >> 8 != want) break;
            }
            if (g == 48u) { if (a > d) a = d; b = d; }
        }
        if (a > b) h->lost |= HOPGX_FOG; else { const unsigned d = b == 128u ? 127u : (a + b) / 2u; h->fog[k] = (uint8_t)d; }
    }
}

static __attribute__((noinline)) uint16_t rim(unsigned i) { return dot((i & 15u) * 16u, (i >> 4) * 6u + 51u) & 0x7FFFu; }      /* the left rim of cell 256 + 2 i */
static void strips(uint16_t a, uint16_t b)
{
    for (unsigned i = 0; i < 2; ++i) {
        const int32_t s = i ? W / 2 : -W / 2;
        GX(COLOR) = i ? b : a;
        quad(-W, s + W / 16, W, s - W / 16, NEAR - 0x3FFF); quad(s - W / 16, W, s + W / 16, -W, NEAR - 0x3FFF);
    }
}

/* where the two colours are in the picture: first column and row, last column and row. False: nowhere, b as it was. set: bits that do not count */
static bool box(uint8_t *b, unsigned s1, unsigned s2, unsigned set)
{
    unsigned x1 = 256, x2 = 0, y1 = 192, y2 = 0;
    for (unsigned y = 0; y < 192u; ++y) for (unsigned x = 0; x < 256u; ++x) { const unsigned c = dot(x, y) | set; if (c == s1 || c == s2) { if (x < x1) x1 = x; if (x > x2) x2 = x; if (y < y1) y1 = y; y2 = y; } }
    if (x1 > 255u) return false;
    b[0] = (uint8_t)x1; b[1] = (uint8_t)y1; b[2] = (uint8_t)x2; b[3] = (uint8_t)y2;
    return true;
}
static void pictures(HopGx *h, unsigned cap, unsigned texb)
{
    const uint8_t vc = R8(0x04000240u + cap), vt = R8(0x04000240u + texb);
    R8(0x04000240u + cap) = 0x80; R8(0x04000240u + texb) = 0x80;
    R32(0x04000060u) = 0;
    change();                                                                     /* the half-built scene away; no polygon is open (openPolygon). Always: the first scene after the chip was switched on is never shown (measured on the console, 15 Dec 2026) */

    /* 1: the game's clear words, viewport, colour. Strips over the full width and height of its viewport; if they have the clear colour, once more in
     * two others (into the other block, the first picture still has the game's own colour) */
    ours(); GX(TPARAM) = 0; GX(POLY) = OPAQUE | 1u << 24;
    quad(-W / 4, W / 4, W / 4, -W / 4, NEAR - 0x3FFF);                              /* the middle: the game's own colour */
    uint16_t s1 = 0x7C1Fu, s2 = 0x03E0u; strips(s1, s2); shoot(cap);
    const uint16_t clear = dot(0, 0);                                             /* outside the window, or in its corner: never drawn */
    if (clear >> 15 && ((clear & 0x7FFFu) == s1 || (clear & 0x7FFFu) == s2)) { s1 = 0x001Fu; s2 = 0x7FE0u; strips(s1, s2); shoot(texb); }
    {
        uint8_t b[4] = { 0, 0, 255, 191 };
        if (!box(b, s1 | 0x8000u, s2 | 0x8000u, 0)) h->lost |= HOPGX_VIEW;        /* no strip: a window of a few dots, as after power-on in a game that has sent none */
        const unsigned x1 = b[0], y1 = b[1], x2 = b[2], y2 = b[3];
        h->view[0] = (uint8_t)x1; h->view[1] = (uint8_t)(191u - y2); h->view[2] = (uint8_t)x2; h->view[3] = (uint8_t)(191u - y1);
        capAt = 0x06800000u + 0x20000u * cap;
        h->color = dot(x1 + (x2 - x1 + 1) / 2, y1 + (y2 - y1 + 1) / 2) & 0x7FFFu;    /* the middle square */
        h->clear = clear & 0x7FFFu; if (clear >> 15) h->clear |= 31u << 16;        /* the alpha in between: picture 4 */
    }
    GX(VIEW) = 0xBFFF0000u;

    /* 2 and 3: the clear depth, in steps of 256 and then exactly. After that it is ours: behind it nothing shows, and the fog reaches further */
    const uint16_t mark = (h->clear & 0x7FFFu) ^ 0x4210u; bool zero = false;
    unsigned base = 0, more = 0;
    GX(POLY) = OPAQUE | 1u << 24; GX(COLOR) = mark; for (unsigned n = 0; n < 128u; ++n) cell(n, (int32_t)(n * 256u + 255u));
    shoot(cap);
    while (base < 128u && (at(base) & 0x7FFFu) == mark) ++base;                   /* visible while depth <= clear depth, or < (picture 9) */
    base *= 256u;                                                                 /* the answer lies in [base-1 .. base+255] */
    h->clearZ = 0x7FFF;
    if (base < 0x8000u) {
        GX(POLY) = OPAQUE | 1u << 24; GX(COLOR) = mark; for (unsigned n = 0; n < 255u; ++n) cell(n, (int32_t)(base + n));
        shoot(cap);
        while (more < 255u && (at(more) & 0x7FFFu) == mark) ++more;
        zero = !(base + more); h->clearZ = (uint16_t)(zero ? 0 : base + more - 1u);
    }
    R16(0x04000354u) = 0x7FFF;
    fog(h, cap, texb);                                                            /* 4 to 7 */
    /* the test texture (made after the fog, which takes a picture into that block): 1024 wide, 8 high, dot n has the colour n (ten bits); and the same upright */
    volatile uint16_t *t = (volatile uint16_t *)(0x06800000u + 0x20000u * texb);
    for (unsigned n = 0; n < 8192u; ++n) { t[n] = (uint16_t)(0x8000u | (n & 1023u)); t[8192u + n] = (uint16_t)(0x8000u | n >> 3); }
    R8(0x04000240u + texb) = 0x83;                                                /* texture place 0 */

    /* 8: toon, edges, whether clear and polygon numbers agree, the lights' colours, the texture matrix */
    const unsigned fogC = (h->clear & 0x7FFFu) ^ 0x4210u;
    R32(0x04000358u) = fogC | 31u << 16; R32(0x0400035Cu) = 0; for (unsigned i = 0; i < 8u; ++i) R32(0x04000360u + 4u * i) = 0x7F7F7F7Fu;
    R32(0x04000060u) = 1u | 1u << 5 | 1u << 7;
    for (unsigned i = 0; i < 32u; ++i) { GX(POLY) = OPAQUE | 2u << 4 | 1u << 24; GX(COLOR) = i; cell(128u + i, NEAR); }
    for (unsigned i = 0; i < 64u; ++i) { GX(POLY) = OPAQUE | i << 24; GX(COLOR) = 0; cell(256u + i * 2u, NEAR); }      /* one cell apart: its rim shows the edge colour unless its number is the clear one */
    GX(DIFAMB) = 0x7FFF0000u; GX(SPEEMI) = 0;                                       /* a surface that only answers to a light's colour, from wherever it shines. A polygon's word counts from BEGIN on, so that comes first */
    for (unsigned i = 0; i < 4u; ++i) { GX(POLY) = OPAQUE | 1u << 24 | 1u << i; GX(BEGIN) = 1; GX(NORMAL) = 0x200; cell(448u + i * 2u, NEAR); }
    GX(MODE) = 3; GX(STORE) = 0;
    for (unsigned r = 0; r < 4u; ++r) for (unsigned k = 0; k < 4u; ++k) for (unsigned c = 0; c < 2u; ++c) {
        static const int32_t f[4] = { ONE << 16, ONE << 6, ONE >> 4, ONE >> 6 };  /* bits 0-9, 10-19, 20-29, 22-31 come to 16-25 */
        GX(MODE) = 3; GX(RESTORE) = 0;
        for (unsigned i = 0; i < 16u; ++i) GX(MULT44) = i == r ? (uint32_t)f[k] : 0;
        GX(POLY) = OPAQUE | 1u << 24; GX(COLOR) = 0x7FFF;
        GX(TPARAM) = 1u << 30 | 7u << 26 | 3u << 16 | (c ? 7u << 23 | 0x4000u >> 3 : 7u << 20);
        GX(TEXC) = 1;                                                             /* s = 1/16, t = 0 */
        cell(512u + r * 8u + k * 2u + c, NEAR);
    }
    GX(MODE) = 3; GX(RESTORE) = 0; GX(TPARAM) = 0;
    shoot(cap);
    {
        for (unsigned i = 0; i < 4u; ++i) { const uint16_t c = at(448u + i * 2u) & 0x7FFFu; h->light[i] = (uint16_t)(c + ((c & 31u) ? 1u : 0) + ((c >> 5 & 31u) ? 32u : 0) + ((c >> 10) ? 1024u : 0)); }      /* 31/32 of it was seen */
        for (unsigned i = 0; i < 32u; ++i) h->toon[i] = at(128u + i) & 0x7FFFu;
        unsigned id = 64;
        for (unsigned i = 0; i < 64u; ++i) if (rim(i)) h->edge[i >> 3] = rim(i);
        for (unsigned i = 0; i < 64u; ++i) if (!rim(i) && h->edge[i >> 3]) id = i;
        const uint16_t e = dot(252, 188); if (e >> 15 && (e & 0x7FFFu) == fogC) h->clear |= 0x8000u;      /* an empty corner */
        if (id == 64u) h->lost |= HOPGX_NUMBER;
        h->clear |= (id < 64u ? id : 63u) << 24;                                  /* no edge colour at all: the number cannot be seen now, 63 is what programs take */
        for (unsigned r = 0; r < 4u; ++r) for (unsigned c = 0; c < 2u; ++c) {
            uint32_t q[4]; for (unsigned k = 0; k < 4u; ++k) q[k] = at(512u + r * 8u + k * 2u + c) & 1023u;
            h->tex[r * 2u + c] = (int32_t)(q[0] | q[1] << 10 | q[2] << 20 | q[3] >> 8 << 30);
        }
    }

    /* and one more if the clear alpha is not 0. Fog takes a share of it away that differs from cell to cell (each at its own depth, a see-through polygon of alpha 1 only
     * brings the depth): what is left shows as long as alpha x (128 - density) reaches 128 */
    static const uint8_t from[18] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 19, 22, 26 };      /* the smallest alpha that still shows in cell n; ceil(128 / it) is what the fog leaves */
    uint8_t part[32];
    if (h->clear >> 16 & 31u) {
        for (unsigned n = 0; n < 32u; ++n) { unsigned q = 0; if (n < 18u) for (unsigned a = 0; a < 128u; a += from[n]) ++q; part[n] = (uint8_t)(n < 18u ? 128u - q : 0); }      /* (no division: its library routine is 244 bytes) */
        R16(0x04000350u) = 0x8000; R32(0x04000358u) = 0; for (unsigned i = 0; i < 8u; ++i) R32(0x04000360u + 4u * i) = part[4 * i] | (uint32_t)part[4 * i + 1] << 8 | (uint32_t)part[4 * i + 2] << 16 | (uint32_t)part[4 * i + 3] << 24;
        R16(0x04000354u) = 0x7FFFu; R32(0x04000060u) = 1u << 3 | 1u << 7;
        for (unsigned n = 0; n < 18u; ++n) { GX(POLY) = 0x88C0u | 1u << 16 | 2u << 24; GX(COLOR) = 0x7FFF; cell(n, (int32_t)(n * 1024u + 1024u)); }                  /* entry n of the table counts from step n + 1 on */
        shoot(cap);
        unsigned n = 0; while (n < 18u && at(n) >> 15) ++n;
        const unsigned a = n == 18u ? 31u : n ? from[n - 1u] : 0;
        if (n == 0 || n == 13 || (n > 14u && n < 18u)) h->lost |= HOPGX_CLEAR;      /* between two values the fog cannot tell apart */
        h->clear = (h->clear & ~(31u << 16)) | a << 16;
    }

    /* 9: alpha limit: 31 polygons. At 31 it hides everything: then the two other questions once more without it */
    for (bool again = false;; again = true) {
    ours();
    R32(0x04000350u) = 0x3F000000u; R16(0x04000354u) = 0x4000u;
    R32(0x04000060u) = 1u << 2;
    for (unsigned a = 1; a < 32u; ++a) { GX(POLY) = 0xC0u | a << 16 | a << 24; GX(COLOR) = 0x7FFF; cell(a, NEAR); }
    /* does a dot as deep as the clear depth show? (emulator yes, GBATEK no; all other cells here lie in front) */
    GX(POLY) = OPAQUE | 1u << 24; cell(64, 0x4000);
    /* and the limit for polygons of one dot: at which distances (w) does one still show? 1, 32, 64 ... 16384 and the end */
    GX(MODE) = 0; GX(POLY) = OPAQUE | 1u << 24;
    for (unsigned i = 0; i < 12u; ++i) {
        const int32_t f = i == 11u ? 1023 * ONE : i ? ONE << (i - 1u) : ONE / 32, x = -W + (int32_t)i * CX + CX / 2, y = W - CY - CY / 2;
        for (unsigned k = 0; k < 16u; ++k) GX(LOAD44) = k == 15u ? (uint32_t)(f * 4) : k % 5u ? 0 : (uint32_t)f;
        GX(BEGIN) = 1; for (unsigned k = 0; k < 4u; ++k) v(x, y, NEAR - 0x3FFF); GX(END) = 0;
    }
    shoot(cap);
    if (!again) {
        unsigned a = 1; while (a < 32u && !(at(a) >> 15)) ++a;
        h->alphaRef = (uint16_t)(a - 1u);
        if (a == 32u) { R32(0x04000340u) = 0; continue; }
    }
    { unsigned i = 0; while (i < 12u && at(32u + i) >> 15) ++i; h->dotZ = (uint16_t)(i == 12u ? 0x7FFFu : i ? 1u << (i + 4u) : 0); if (i && i < 12u) { h->lost |= HOPGX_DOT; if (i == 1u) h->dotZ = 1; } }
    if (at(64) >> 15) { if (zero) h->lost |= HOPGX_DEPTH; } else if (!zero && h->clearZ < 0x7FFFu) ++h->clearZ;
    break;
    }
    R32(0x04000340u) = 0;
    /* The edges of the main screen's two windows, if the game has one on: they cannot be read back, and the game that runs meanwhile sets its own (Super Princess Peach writes
     * hers once: her sprites were cut). A 3D picture that is one colour is let through inside alone. The screen shows its block all the time */
    const uint32_t shows = R32(0x04000000u), c = (R16(0x05000000u) ^ 1u) | 0x3F1F8000u;      /* one step of red beside the plain colour round it: where that is on the screen (a Switch) nobody sees it */
    R32(0x04000350u) = c; R32(0x04000060u) = 0; R32(0x04000048u) = 0x0101u;
    change();                                                                     /* the last test picture is gone before anything of this shows */
    for (unsigned i = 0; i < 2u; ++i) {
        uint8_t b[4] = { 0, 0, 255, 255 };
        R32(0x04000000u) = (shows & 0x000F0000u) | 0x108u | 0x2000u << i;
        shoot(cap | LAYERS);
        (void)box(b, c, c, 0x3F1F8000u);
        h->win[i] = (uint16_t)(b[0] << 8 | (uint8_t)(b[2] + 1u)); h->win[2u + i] = (uint16_t)(b[1] << 8 | (uint8_t)(b[3] + 1u));      /* nowhere: 0 and 0, which is no window */
        if (!h->win[i]) h->win[i] = 255u;                                         /* in every column: only one that goes round the edge can be (the chip has no word for it): as near as can be */
    }
    R32(0x04000000u) = shows;
    R8(0x04000240u + cap) = vc; R8(0x04000240u + texb) = vt;
}

_Static_assert(offsetof(HopGx, edge) % 4u == 0 && offsetof(HopGx, toon) % 4u == 0 && offsetof(HopGx, fog) % 4u == 0, "whole words");
static void put(uint32_t to, const void *from, unsigned n) { for (unsigned i = 0; i < n; ++i) R32(to + 4u * i) = ((const uint32_t *)from)[i]; }

static void matricesBack(const HopGx *h)
{
    GX(MODE) = 0; load(h->projSt); GX(STORE) = 0;
    if (h->stat >> 13 & 1u) GX(PUSH) = 0;
    load(h->proj);
    GX(MODE) = 2; idle(); GX(POP) = (STAT >> 8) & 31u;                            /* level 0 */
    for (unsigned n = 0; n < 31u; ++n) { GX(MODE) = 2; loadVec(h->slot[n] + 16); GX(MODE) = 1; load(h->slot[n]); GX(STORE) = n; }
    GX(POP) = (0u - (h->stat >> 8 & 31u)) & 63u;
    GX(MODE) = 2; loadVec(h->vec); GX(MODE) = 1; load(h->pos);
}

bool hopGxTake(HopGx *h, unsigned cap, unsigned texb)
{
    for (unsigned i = 0; i < sizeof *h / 4u; ++i) ((uint32_t *)h)[i] = 0;
    hopGxFrames = 0; stuck = false; here(1);
    const uint16_t power = R16(0x04000304u); R16(0x04000304u) = power | 0xCu;     /* both halves of the 3D chip on, as long as this lasts */
    const uint32_t full = rest(400000u) ? R32(0x04000604u) : 0xFFFu;               /* nothing has been sent yet: it works on, or waits for numbers, or has no room for a test: not now */
    if ((full & 0xFFFu) > 1900u || (full >> 16 & 0x1FFFu) > 5700u) { here(2); h->stat = STAT; h->list = full; h->lost = HOPGX_STUCK; R16(0x04000304u) = power; return false; }
    h->stat = STAT; h->disp3d = R16(0x04000060u); h->dotZ = 0x7FFF;
    if (h->disp3d >> 14 & 1u) h->lost |= HOPGX_REAR;
    here(3); const bool part = leftOver(); here(4);
    if (part) h->lost |= HOPGX_HALF;
    matrices(h); here(5);
    ours();
    /* Corners without any BEGIN since the chip was switched on: a game that is still at its first pictures has sent none, and no test on a console has shown what the chip
     * makes of them (pink stood still in here twice, 26 Dec 2026, both times seconds after a game's start). A half polygon there is not: the chip would have called itself
     * busy (sv_hop.c chipHalf). So they are sent only if the list that is being built holds something. */
    if (full) h->open = (uint8_t)openPolygon(h); else h->lost |= HOPGX_OPEN;
    here(6); pictures(h, cap, texb); here(7);
    missing(h, part); here(8);
    if (stuck) {                                                                  /* what was read is worth nothing: this game does not wait, it closes. The chip off and on for whoever comes */
        h->lost |= HOPGX_STUCK;
        R16(0x04000304u) = power & ~0xCu; blank();
    }
    R16(0x04000304u) = power;
    return !stuck;
}

void hopGxGive(const HopGx *h)
{
    const uint16_t power = R16(0x04000304u); R16(0x04000304u) = power | 0xCu;
    /* Twice: with the first our last corners (or what a game that was closed had begun) leave the list and stand in the picture, with the second they are gone from there as
     * well. A game that draws nothing of its own for a while showed them until then. The change that shows nothing is not the game's either */
    stuck = false; change(); change();
    STAT = (h->stat & 0xC0000000u) | 0x8000u;                                     /* the error mark and the two short stacks' levels go */
    R32(0x04000350u) = h->clear; R16(0x04000354u) = h->clearZ; R16(0x04000356u) = 0;
    R32(0x04000358u) = h->fogColor; R32(0x0400035Cu) = h->fogOffset;
    R16(0x04000610u) = h->dotZ;
    put(0x04000040u, h->win, 2); put(0x04000380u, h->toon, 16); put(0x04000330u, h->edge, 4); put(0x04000360u, h->fog, 8);
    R32(0x04000340u) = h->alphaRef;
    R16(0x04000060u) = (uint16_t)(h->disp3d | 0x3000u);
    GX(VIEW) = h->view[0] | (uint32_t)h->view[1] << 8 | (uint32_t)h->view[2] << 16 | (uint32_t)h->view[3] << 24;
    for (unsigned i = 0; i < 4u; ++i) GX(LIGHTCOL) = i << 30 | h->light[i];
    GX(POLY) = OPAQUE;                                                            /* the usual one: only one game of 54 leaves it for good (it has this) */
    /* The game goes on with the polygons of its last begin: the same kind, and as many corners as had come (off the screen). A strip needs only to be
     * whole and to stand at the same side */
    ours();
    { const unsigned kind = h->open & 3u, come = h->open >> 2; GX(BEGIN) = kind; for (unsigned n = kind == 2u ? 3u : kind == 3u ? 4u + come : come; n; --n) v(0x7FFF, 0, 0); }
    matricesBack(h);
    GX(MODE) = 3;
    for (unsigned i = 0; i < 16u; ++i) GX(LOAD44) = (i & 3u) < 2u ? (uint32_t)h->tex[(i >> 2) * 2u + (i & 3u)] : i == 10u || i == 15u ? ONE : 0;
    GX(COLOR) = h->color;
    GX(MODE) = h->mode;
    idle();
    STAT = (h->stat & 0xC0000000u);
    if (h->list) LIST = h->list; else if (h->part) GX(VTX16) = 0;                 /* one number of a corner had come (the only command so short that is sent all the time): one is there again */
    R16(0x04000304u) = power;
}
