/* The player of waitscene.h. All poses are functions of the time since the start (W.t, in frames, kept by a hardware
 * timer: a frame that was not drawn is not missed) and of how many beads have been sent off, which follows the loading.
 *
 * Video memory  A  0x00000  the upper screen's beads, 256 x 256, 8 bit (BG3); below line 208 the paper's tiles and map
 *                  0x10000  where they throw a shadow (BG2, blended)
 *               B  the lower screen's heap without the beads that move, what each bead covers, lists
 *               F  the sprites: beads in the air; behind them what is known of each bead
 *               H, I  the lower screen, 256 x 192, 8 bit (BG3)
 * Colours: a pixel is icon colour << 4 | shade, in all palettes; colour 0 is the paper. */
#include "../waitscene.h"
#if WAIT_SCENE == 1
#include "../before/wait.c"
#else
#include "hw.h"
#include "../paper.h"
#include "tables.h"

#ifndef TELL
#define TELL(what, bead, many)          /* the lab writes down what happens (tools/lab.c) */
#endif
#define ITCM   __attribute__((target("arm"), noinline))
#define PITCH  5
#define BOARD_X 48
#define BOARD_Y 16
#define HINGE  44                       /* pixels of flight between the screens */
#define READY  5                        /* a bead crouches so long before it jumps */
#define SHINE  16                       /* the iron, once across */
#define AGAIN  36                       /* a finished picture that has to wait gets another ironing so long after the last */
#define LEAP   28                       /* crouch and leap: the frames of leapStep */
#define FADE   10
#define NEEDS  150                      /* so long takes the shortest scene that is still one: heap, parts, iron, leap */
#define BEAT   18                       /* the finished beads are seen so long before the iron */
#define REST   14                       /* the laid picture is seen at least so long before it leaps */
#define RUNUP  -4                       /* the first bead is in the picture at once */
#define POUR   28                       /* all beads start to fall within so many frames */
#define MOST   1012                     /* beads: a full icon without its corners */
#define CROUCH 9                        /* a swoop's beads draw together in the heap before the first one goes */
#define CALLS  40                       /* beads taken off the heap in a frame, at most */
#define SPAN(n) (5 + least(n, 80) / 8)  /* so many pictures from its first bead to its last */
#define COST(n) (12 + (n) / 8)          /* how much of the time a swoop gets */
#define UPWARD 10                       /* the last handful jumps: a bead of it is off the lower screen after so long */
#define LIFTS(n) (7 + (n) / 10)          /* and so long after the first of n the last one goes: never more in the air than can be drawn */
#define MANY   120                      /* so many left when the time is up are no handful: they start as late as they can, the forecast may have been wrong */
#define AIR    96                       /* beads in the air over the lower screen, at most */
#define PAPER_LOW 6                     /* shades of colour 0: 1 the paper, 2..5 a peg's four pixels, 6 the lower paper */

#define TOP     ((vu16 *)VRAM(0x06000000))
#define SHADE   ((vu16 *)VRAM(0x06010000))
#define LOW     ((vu16 *)VRAM(0x06200000))
#define HEAP    ((vu16 *)VRAM(0x06820000))              /* bank B */
#define COVERED ((vu16 *)VRAM(0x0682C000))              /* 33 halfwords a bead */
#define MOVING  ((vu32 *)VRAM(0x0683C800))              /* a bead that moves: the next in its strip, its line */

typedef struct { int16_t x, y; uint8_t shape, colour; } Flying;
static struct {
    int32_t  t;                         /* frames since the start */
    uint32_t clock;                     /* the timer when last looked at, and what is left over of a frame */
    int32_t  goal, after;               /* W.t when the loading is expected to end; what will still be to do when its present work is done */
    int32_t  beat, credit;              /* frames for each of a swoop's cost, of 256, changing gently; what has come together since the last one */
    int32_t  over, calm, from, handAt, rest;        /* when the present swoop's first bead goes; when the last handful came up; when it was let in */
    uint16_t parts, next, first, due, last;  /* how many swoops; the next one; the present one's first bead, and the one after its last; the handful's first */
    int16_t  dip, sink;                 /* the board gives a little under many beads: how far down, of 256, and how fast */
    uint16_t glint, glintTo, lit, dark; int32_t glintAt;   /* a part that has just become whole shines once, from bead to bead */
    uint8_t  weight, partOf, alone, low, hurry, idly, gone, late; /* beads that landed in this frame; the swoop the next one to land belongs to */
    uint8_t  code[4];                   /* the game's */
    int32_t  pace, ahead;               /* 16: the scene's time is the clock's; more: a short loading */
    int32_t  laidAt, leapAt, leapFor;   /* when the last bead landed; when the picture crouches; how long that and the leap take */
    uint32_t shown;                     /* what the first screen showed before Home's visit, until it does again; steps made behind that still picture */
    uint16_t n, landed, up, called, still;   /* beads [landed, up) fly, [up, called) crouch, [called, still) fall, the rest lies */
    uint16_t burnt, melted, seen, keys, setUp, overAt; int16_t ground;
    uint16_t paper, pegs[4];            /* begins on its paper, not in white: the pegs come up out of it; their colours */
    uint16_t stands, waited, leapt;          /* 1: the picture will stand (stands.h), 2: now; since when the loading waits for it; the leap's afterwards */
    struct { uint32_t ticks; uint16_t shown, missed, longest; } part[4];     /* WaitTold */
    uint32_t rng;
    uint32_t dirty[2][24], heaped[24];  /* the lower screen's cells of eight by eight, a bit each: drawn anew now and last time; with heap in them */
    struct { uint16_t at; uint8_t side, high; } run[40];        /* parts.h */
    uint32_t strip[8 * 64];
} W;
/* What is known of each bead lies in block F behind the sprites' tiles, 6 KB that the ITCM has no room for; no bytes can be written there. */
#define PEG     ((vu16 *)VRAM(0x06400800))              /* column, line << 5, colour << 10; in the order in which they are laid */
#define LIE     ((vu32 *)VRAM(0x06401000))              /* the corner of its nine by nine pixels in the heap; how it lies, and in four bits how high it flies; WHEN */
#define X(i)    ((int)(LIE[i] & 0xFF))
#define Y(i)    ((int)(LIE[i] >> 8 & 0xFF))
#define FORM(i) ((int)(LIE[i] >> 16 & 0xFF))
#define WHEN(i) ((int)(LIE[i] >> 24))                   /* it starts to fall; once it is called: when it jumps, the time's lowest eight bits */
static void when(int i, uint32_t t) { vu16 *const p = (vu16 *)(LIE + i) + 1; *p = (*p & 0xFF) | t << 8; }

typedef __typeof__(W.run[0]) Part;
static uint32_t dice(void) { W.rng ^= W.rng << 13; W.rng ^= W.rng >> 17; W.rng ^= W.rng << 5; return W.rng >> 8; }
static uint32_t upTo(uint32_t most) { return (dice() & 0xFFFFu) * most >> 16; }

/* ---- once, before the first picture ------------------------------------------------------------------------------ */
static void colours(const Rgb *c, const uint8_t *p, int deep)
{
    static const uint8_t pegs[5] = {0, 0, 237, 242, 230};      /* of 255: the shaded sides */
    vu16 *const top = (vu16 *)VRAM(0x05000000), *const air = (vu16 *)VRAM(0x05000200), *const low = (vu16 *)VRAM(0x05000400);
    int i, k, v[3];
    for (i = 1; i < 16; ++i) for (k = 0; k < 15; ++k) {
        const s16 *l = shadeLine[k];
        top[i * 16 + k + 1] = air[i * 16 + k + 1] = low[i * 16 + k + 1] = bgr((c[i].r * l[0] >> 8) + l[3], (c[i].g * l[1] >> 8) + l[3], (c[i].b * l[2] >> 8) + l[3]);
    }
    for (k = 1; k <= PAPER_LOW; ++k) {
        for (i = 0; i < 3; ++i) v[i] = k == 1 ? p[i] : k == 2 ? p[i] + (255 - p[i]) * (deep ? 40 : 97) / 255 : p[i] * (k == 6 ? 237 : pegs[k - 1]) / 255;
        top[k] = low[k] = bgr(v[0], v[1], v[2]);
    }
    top[0] = top[1]; low[0] = low[PAPER_LOW];
    for (k = 0; k < 4; ++k) W.pegs[k] = top[k + 2];
    for (k = 1; k < 16; ++k) air[k] = 0;                       /* the shadow of a bead in the air, blended */
    for (k = 1; k < PAPER_LOW; ++k) {                          /* paper and pegs under a bead that lies: shades no bead has */
        const Rgb v5 = rgbOf(top[k]);
        top[k * 16] = bgr(v5.r * 220 / 255, v5.g * 220 / 255, v5.b * 220 / 255);
    }
}
/* The board: pegs five pixels apart, so five tiles by five. */
static void board(void)
{
    vu16 *const map = TOP + 0xF000 / 2, *const tiles = TOP + 0xD000 / 2;
    int a, b, x, y;
    for (b = 0; b < 5; ++b) for (a = 0; a < 5; ++a) for (y = 0; y < 8; ++y) for (x = 0; x < 8; x += 4) {
        uint32_t v = 0; int i;
        for (i = 0; i < 4; ++i) {
            const int px = (a * 8 + x + i - BOARD_X - 2 + 50) % PITCH, py = (b * 8 + y - BOARD_Y - 2 + 20) % PITCH;
            v |= (px > 1 || py > 1 ? 1u : py ? (px ? 5u : 3u) : px ? 4u : 2u) << 4 * i;
        }
        tiles[(b * 5 + a) * 16 + y * 2 + x / 4] = v;
    }
    for (y = 0; y < 32; ++y) for (x = 0; x < 32; ++x) map[y * 32 + x] = 128 + y % 5 * 5 + x % 5;
}
static int angle(int x, int y)                                 /* -128..128 once around */
{
    const int s = most(x < 0 ? -x : x, 0) + (y < 0 ? -y : y), q = s ? y * 64 / s : 0;
    return x >= 0 ? q : (y < 0 ? -128 : 128) - q;
}
#include "parts.h"
#include "hand.h"
/* Where each bead comes to lie: bead i above bead i + 1, the first to jump on top. */
static void heapUp(int16_t *line)                              /* line: how high the heap is, by column, in eighths */
{
    int i, k, a, top = 187 * 8;
    for (a = 0; a < 256; ++a) line[a] = 187 * 8;
    for (i = W.n - 1; i >= 0; --i) {
        int bx = 0, by = 0, bq = -(1 << 20);
        for (k = 0; k < 7; ++k) {
            const int x = 7 + upTo(243), d = x < 128 ? 128 - x : x - 128; int y = 187 * 8, q;
            for (a = x - 3; a <= x + 3; ++a) y = least(y, line[a & 255]);
            q = y - (mound[d >> 3] + ((mound[least((d >> 3) + 1, 16)] - mound[d >> 3]) * (d & 7) >> 3)) * 8 + upTo(24);
            if (q > bq) bx = x, by = y, bq = q;
        }
        LIE[i] = ((bx - 4) & 0xFF) | ((by >> 3) - 4) << 8 | (dice() & 0xFF) << 16;
        for (a = bx - 4; a <= bx + 4; ++a) line[a & 255] = least(line[a & 255], by - 24);
        top = least(top, by);
    }
    top = (top >> 3) - 4;
    for (i = 0; i < W.n; ++i) when(i, 2 + (182 - Y(i)) * POUR / most(182 - top, 1) + upTo(8));
}

/* ---- the lower screen -------------------------------------------------------------------------------------------- */
/* Beads that lie, in the heap's picture: each keeps what it covers, so the uppermost can always be taken off again. */
ITCM static void heapBead(int i, int down)
{
    const uint8_t *r = looseRows + looseAt[FORM(i) & 15];
    const uint32_t colour = PEG[i] >> 10 << 4;
    vu16 *line = HEAP + Y(i) * 128, *keep = COVERED + i * 33;
    uint32_t held = 0, half = 0;
    int k, j;
    for (k = 0; k < LOOSE_SIZE; ++k, line += 128) {
        const int x = X(i) + r[0], len = r[1]; uint16_t row[6]; uint8_t *const b = (uint8_t *)row;
        vu16 *const at = line + (x >> 1); const int halves = ((x & 1) + len + 1) >> 1;
        r += 2;
        if (!len) continue;
        for (j = 0; j < halves; ++j) row[j] = at[j];
        for (j = 0; j < len; ++j) if (r[j]) {
            uint8_t *const p = b + (x & 1) + j;
            if (down) {
                if (half) *keep++ = held | *p << 8; else held = *p;
                *p = colour | r[j];
            } else {
                if (half) *p = held >> 8; else { held = *keep++; *p = held; }
            }
            half ^= 1;
        }
        for (j = 0; j < halves; ++j) at[j] = row[j];
        r += len;
    }
    if (down && half) *keep = held;
}
static void mark(uint32_t *lines, int x, int y, int size)
{
    const uint32_t cells = (2u << (least(x + size - 1, 255) >> 3)) - (1u << (most(x, 0) >> 3));
    int s = most(y, 0) >> 3; const int e = least(y + size - 1, 191) >> 3;
    for (; s <= e; ++s) lines[s] |= cells;
}
static void touch(int x, int y, int size) { mark(W.dirty[0], x, y, size); }       /* these pixels are drawn anew */
/* where a byte is set, its colour and shade; else what was there */
#define OVER(k, v) { const uint32_t n = v; if (n) { const uint32_t t = (n + 0x7F7F7F7Fu) & 0x80808080u, m = (t << 1) - (t >> 7); to[k] = (to[k] & ~m) | (colour & m) | n; } }
ITCM static void stripBead(const uint32_t (*r)[2], int size, int x, int y, uint32_t colour)     /* y: from the strip's first line */
{
    int k = most(-y, 0), left = least(size, 8 - y) - k; const uint32_t s = (x & 3) * 8, back = 31 - s;
    uint32_t *to = W.strip + (y + k) * 64 + (x >> 2); const uint32_t *from = r[k];
    colour *= 0x01010101u;
    for (; left > 0; --left, to += 64, from += 2) {
        const uint32_t a = from[0], more = from[1], b = more & 0x0FFFFFFFu;
        OVER(0, a << s) OVER(1, b << s | a >> 1 >> back) OVER(2, more >> 28 << s | b >> 1 >> back)
    }
}
/* A cell's row in one go, two neighbours' in one as well: the video memory charges for each beginning, hardly for what follows. */
typedef struct { uint32_t w[2]; } Two;
typedef struct { uint32_t w[4]; } Four;
#define ROWS(kind, to, from) for (y = 0; y < 512; y += 64) *(kind *)((to) + y) = *(const kind *)((from) + y)
ITCM static void stripFrom(const uint32_t *heap, uint32_t cells, uint32_t heaped)      /* what lies there; most of it is plain */
{
    uint32_t *to = W.strip; int y;
    for (; cells; cells >>= 1, heaped >>= 1, to += 2, heap += 2) {
        if (!(cells & 1)) continue;
        if ((cells & heaped & 3) == 3) { ROWS(Four, to, heap); cells >>= 1, heaped >>= 1, to += 2, heap += 2; }
        else if (heaped & 1) ROWS(Two, to, heap);
        else for (y = 0; y < 512; y += 64) to[y] = to[y + 1] = PAPER_LOW * 0x01010101u;
    }
}
ITCM static void stripTo(uint32_t *low, uint32_t cells)
{
    const uint32_t *from = W.strip; int y;
    for (; cells; cells >>= 1, from += 2, low += 2) {
        if ((cells & 3) == 3) { ROWS(Four, low, from); cells >>= 1, from += 2, low += 2; }
        else if (cells & 1) ROWS(Two, low, from);
    }
}
/* Only what comes to lie on top bounces: the others are covered at once, and each costs time that the loading needs. */
static int bounces(int i) { return i < W.called + W.n / 4 ? BOUNCE : 0; }
#define NOBODY 1023
ITCM static void lowerScreen(const Flying *air, int flying)
{
    int16_t head[25], flies[25]; uint8_t then[AIR]; int s, i;
    for (s = 0; s < 25; ++s) head[s] = flies[s] = NOBODY;
    for (i = W.up; i < W.still; ++i) {                         /* later ones lie deeper: each strip's list starts with the deepest. The block is slow: one read a bead */
        const uint32_t l = LIE[i]; int x = l & 0xFF, y = l >> 8 & 0xFF, look = l >> 16 & 15, at;
        if (i < W.called) ++y;
        else {
            const int f = W.t - W.ground - (int)(l >> 24);
            if (f < 0) continue;
            if (f < FALL) {                                    /* they all come through the hinge at one place, where the card went, and spread out */
                if (W.t <= 90) x += (116 + (int)(l >> 20 & 15) - x) * fallLeft[f] >> 8;
                y -= fallLeft[f] * (y + 18) >> 8; look = 16 | (((f >> 1) + i) & 7);
            } else if (f < FALL + bounces(i)) y -= (bounceUp[f - FALL] + 8) >> 4;
        }
        if (y <= -9) continue;
        at = (y + 8) >> 3;                                     /* strip 0 is above the screen */
        MOVING[i] = (uint32_t)head[at] << 21 | look << 16 | (y + 16) << 8 | x; head[at] = i;
        touch(x, y, 9);
    }
    for (i = flying - 1; i >= 0; --i) {                        /* those in the air: each strip's list in their order */
        const int y = air[i].y, at = (y + 8) >> 3;
        if (y <= -FLY_SIZE || y > 191) continue;
        then[i] = flies[at] < AIR ? flies[at] : AIR; flies[at] = i; touch(air[i].x, y, FLY_SIZE);
    }
    for (s = 0; s < 24; ++s) {
        const uint32_t cells = W.dirty[0][s] | W.dirty[1][s]; int a, b;
        W.dirty[1][s] = W.dirty[0][s]; W.dirty[0][s] = 0;
        if (!cells) continue;
        stripFrom((const uint32_t *)HEAP + s * 512, cells, W.heaped[s]);
        a = head[s]; b = head[s + 1];
        while (a != NOBODY || b != NOBODY) {
            const int one = b == NOBODY || (a != NOBODY && a > b) ? a : b; const uint32_t m = MOVING[one], colour = PEG[one] >> 10 << 4;
            const int x = m & 0xFF, y = (int)(m >> 8 & 0xFF) - 16 - s * 8, look = m >> 16 & 31;
            if (look & 16) stripBead(flyWords + (look & 7) * FLY_SIZE, FLY_SIZE, x, y, colour);
            else stripBead(looseWords + look * LOOSE_SIZE, LOOSE_SIZE, x, y, colour);
            if (one == a) a = m >> 21; else b = m >> 21;
        }
        a = flies[s]; b = flies[s + 1];
        while (a < AIR || b < AIR) {
            const int one = a < b ? a : b;
            stripBead(flyWords + air[one].shape * FLY_SIZE, FLY_SIZE, air[one].x, air[one].y - s * 8, air[one].colour << 4);
            if (one == a) a = then[one]; else b = then[one];
        }
        stripTo((uint32_t *)LOW + s * 512, cells);
    }
}

/* ---- the upper screen -------------------------------------------------------------------------------------------- */
ITCM static void seat(vu16 *picture, uint32_t peg, const uint8_t *shades, uint32_t colour)       /* five by five pixels on a peg */
{
    const int x = BOARD_X + (peg & 31) * PITCH; int y, i;
    vu16 *p = picture + (BOARD_Y + (peg >> 5 & 31) * PITCH) * 128 + (x >> 1);
    for (y = 0; y < 5; ++y, p += 128, shades += 5) {
        uint32_t v[5];
        for (i = 0; i < 5; ++i) v[i] = colour | shades[i];
        if (x & 1) { p[0] = (p[0] & 0xFF) | v[0] << 8; p[1] = v[1] | v[2] << 8; p[2] = v[3] | v[4] << 8; }
        else { p[0] = v[0] | v[1] << 8; p[1] = v[2] | v[3] << 8; p[2] = (p[2] & 0xFF00) | v[4]; }
    }
}
static const uint8_t under[25] = {16, 32, 64, 16, 16, 16, 48, 80, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 16};
static void sprite(int *next, int x, int y, int tile, int colour, int shadow)
{
    vu16 *const o = (vu16 *)VRAM(0x07000000) + *next * 4;
    if (*next >= 128 || x <= -8 || y <= -8 || x > 255 || y > 191) return;
    o[0] = (y & 0xFF) | (shadow ? 0x0400 : 0); o[1] = x & 0x1FF; o[2] = tile | colour << 12; ++*next;
}
static void bothScreens(uint32_t far) { vu16 *const b = (vu16 *)0x0400006C; b[0x800] = *b = (*b & 0xC000) | far; }    /* 0: the picture, 16: all white, or all black: start() says which */
static void pegsUp(int of16)
{
    vu16 *const top = (vu16 *)VRAM(0x05000000); int i, k;
    for (i = 0; i < 4; ++i) {
        uint32_t v = 0;
        for (k = 0; k < 15; k += 5) v |= ((top[1] >> k & 31) * (16 - of16) + (W.pegs[i] >> k & 31) * of16) >> 4 << k;
        top[i + 2] = v;
    }
}
/* The picture's size and place: 256 / its size, how far down in sixteenths; its shadow falls from the same height. */
static void place(int size, int down)
{
    const int lift = down < 0 ? -down * 13 >> 8 : 0, sx = size == 256 && !down ? 1 : 2, sy = 2 + lift;
    REG16(0x04000030) = REG16(0x04000036) = REG16(0x04000020) = REG16(0x04000026) = size;
    REG32(0x04000038) = (128 << 8) - 128 * size; REG32(0x0400003C) = (96 << 8) - (96 * size + (down * size >> 4));
    REG32(0x04000028) = (128 << 8) - (128 + sx) * size; REG32(0x0400002C) = (96 << 8) - ((96 + sy) * size + (down * size >> 4));
}
/* How far the iron has melted a peg's bead. */
static int melt(int d, uint32_t peg)
{
    const int k = (d * 96 / SHINE - (int)((peg & 31) + (peg >> 5 & 31))) * IRON_STEPS / 32;
    return least(most(k, 0), IRON_STEPS);
}
/* Another ironing: there is only the shine, on what has melted already. */
static int shine(int m, int again) { return again ? IRON_STEPS - least(m, IRON_STEPS - m) : m; }
static void layBead(int i) { const uint32_t g = PEG[i]; seat(TOP, g, ironSeat[melt(W.melted, g)], g >> 10 << 4); }

/* ---- time -------------------------------------------------------------------------------------------------------- */
#define FRAME_TICKS 35012u              /* of the timer at 33.5 MHz / 1024, in 64ths: 59.83 a second */
static int passed(void)                                        /* frames since the last look */
{
    const uint32_t now = REG16(0x0400010C); int n;
    W.clock += ((now - W.seen) & 0xFFFFu) << 6; W.seen = now;
    n = (W.clock + FRAME_TICKS / 2) / FRAME_TICKS;
    if (n < 1) n = 1;                                          /* one vertical blank: at least a frame, whatever the timer rounds to */
    W.clock -= least(W.clock, n * FRAME_TICKS);
    return n;
}
/* The loading takes about so many frames more, and so many at least however long its present work takes. */
static void expect(int frames, int after)
{
    W.stands = frames & WAIT_STANDS ? frames & WAIT_NOW ? 2 : 1 : 0;
    if (W.stands == 2) { W.leapt = after; after = 0; W.waited = W.t; }
    if (W.stands) frames = (frames & 0x3FFF);                  /* until the picture stands: the handful is up by then */
    else W.gone = 0;                                           /* Home does not come after all: the last handful lands here */
    if (!W.landed) { W.pace = W.stands ? 16 : least(most((NEEDS - W.t) * 16 / most(frames, 1), 16), 32); if (W.next) W.hurry = W.pace > 16; }          /* a loading that is over before the scene could be: the same scene, up to twice as quick; settled before the first bead jumps */
    W.goal = W.t + frames * W.pace / 16; W.after = after * W.pace / 16; W.over = 0;
}
static int since(int i) { return (W.t - WHEN(i)) & 0xFF; }  /* a bead that has jumped: how long ago */

/* Which beads go now. The loading steers only how soon the next swoop starts, and that gently; the rhythm is the swoops' own.
 * What has not had its turn when the end comes goes up with the last handful. */
static void call(int dt)
{
    const int parts = W.parts + !W.stands;                     /* only where Home gets ready the last handful has to go on its own */
    const int end = W.stands ? W.n - W.up <= MANY ? CROUCH - 3 + LIFTS(W.n - W.up) + UPWARD : 16 : W.hurry ? 36 : 2 * BEAT + SHINE + LEAP; int k, sum = 0, left, want;
    if (W.goal < W.t + W.after) { W.goal = W.t + W.after; W.over += dt; }       /* later than said: the longer already, the longer it may still be */
    if (W.t < W.ground + 2 + POUR + 8 + FALL - CROUCH) return;                  /* all have come down first */
    if (!W.next) W.hurry = !W.stands && W.goal - W.t < 170;
    left = W.goal - W.t - end + W.over;
    if (!W.gone && W.stands && (left <= 0 || W.stands == 2)) {                  /* the last handful, and whatever is left with it; none at all if nobody had said that Home comes */
        W.first = W.last = W.called = W.up; W.due = W.n; W.next = W.parts + 1; W.gone = 1; W.from = W.t + (W.n - W.last <= MANY ? CROUCH - 3 : 1); W.handAt = W.from + LIFTS(W.n - W.last) + UPWARD;
    }
    if (W.gone && W.stands) {                                  /* the loading never waits for them: short of time they go faster, but every one goes, and those on their way arrive */
        int rest, late;
        W.handAt = least(W.handAt, W.stands == 2 ? W.t + 3 : most(W.goal, W.t + 3));
        rest = most(W.handAt - W.t, 1); late = W.from + LIFTS(W.n - W.last) + UPWARD - W.handAt;
        if (late > 0) for (late = (late + rest - 1) / rest, W.from -= late, k = W.last; k < W.called; ++k) when(k, WHEN(k) - late);
        if (W.landed < W.last && (late = FLIGHT - since(W.last - 1) - rest) > 0) for (late = (late + rest - 1) / rest, k = W.landed; k < W.last; ++k) when(k, WHEN(k) - late);
    }
    if (W.next < parts) {
        const int n = W.run[W.next + 1].at - W.run[W.next].at;
        for (k = W.next; k < parts; ++k) sum += COST(W.run[k + 1].at - W.run[k].at);
        want = least(most((left - FLIGHT - 16) * 256 / sum, 40), 1100);         /* the last one is to have landed by then */
        if (!W.beat) W.beat = want;
        for (k = 0; k < dt; ++k) W.beat += (want - W.beat) / 32;
        W.credit += dt * 256;
        if (W.called == W.due && !W.stands && left <= FLIGHT) { W.first = W.called; W.due = W.n; W.next = parts; W.from = W.t + 3; }      /* time is up: all that is left */
        else if (W.called == W.due && W.credit >= W.beat * W.alone && (!W.stands || left >= FLIGHT + SPAN(n) - 6)) {     /* one that would not have landed by the end waits for that */
            W.first = W.due; W.due += n; W.from = W.t + CROUCH; W.credit = 0; W.alone = COST(n); ++W.next;
        }
    }
    for (k = 0; k < (W.gone ? 4 : 1) * CALLS * dt && W.called < W.due; ++k) {
        const int i = W.called, n = W.due - W.first;
        if (i == W.still) { heapBead(i, 0); touch(X(i), Y(i), 9); ++W.still; }
        when(i, W.from + (i - W.first) * (W.gone ? LIFTS(n) : SPAN(n) * most(W.beat, 400) / 400) / n); ++W.called;     /* time to fill: a longer stream */
    }
}

/* ---- what makes it satisfying ------------------------------------------------------------------------------------- */
/* A part that has just become whole: a light runs over it once, from bead to bead as they came. */
static void shineOf(void)
{
    uint8_t bright[25]; int i, on, off; const int m = W.glintTo - W.glint, d = W.t - W.glintAt;
    if (!W.glintTo || d < 0) return;
    for (i = 0; i < 25; ++i) bright[i] = least(ironSeat[0][i] + 4, 15);
    on = W.glint + m * least(d + 1, 10) / 10; off = W.glint + m * least(most(d - 3, 0), 10) / 10;
    for (i = W.lit; i < on; ++i) seat(TOP, PEG[i], bright, PEG[i] >> 10 << 4);
    for (i = W.dark; i < off; ++i) layBead(i);
    W.lit = on; W.dark = off;
    if (off == W.glintTo) W.glintTo = 0;
}
static void shineOn(int from, int to)
{
    if (to < 1) return;
    if (W.glintTo) for (; W.dark < W.lit; ++W.dark) layBead(W.dark);
    W.glint = W.lit = W.dark = from; W.glintTo = to; W.glintAt = W.t + 6;
}
/* The board gives a little under what lands on it, and comes back. */
static void give(int dt)
{
    int px = W.low;
    while (dt--) { W.sink += W.weight * 9 - W.dip / 10 - W.sink / 3; W.dip = least(most(W.dip + W.sink, 0), 3 * 256 - 1); W.weight = 0; }
    if (W.gone) {                                              /* it lies straight when the picture will stand: Home lays the rest by the same pegs */
        W.dip = least(W.dip, most(W.handAt - W.t - 1, 0) * 200);
        if (W.t >= W.handAt) { px = 0; goto now; }             /* the step in which it stands writes even when it is late: Home has this picture for long */
    }
    if (W.dip > (px << 8) + 200) ++px; else if (W.dip < (px << 8) - 200) --px;                       /* it must not tremble between two lines */
    if (REG16(0x04000006) < 192) return;                       /* written while the picture is being drawn, a turned layer begins again there: a step that comes late leaves it */
now:
    REG16(0x04000012) = -px; REG32(0x0400003C) = -(px << 8); REG32(0x0400002C) = -((px + 1) << 8);
    W.low = px;
}

/* ---- the last handful (hand.h) ------------------------------------------------------------------------------------ */
static void handUp(Flying *low, int *lows)                     /* off the lower screen, towards the hinge's middle */
{
    int i;
    if (W.gone) for (i = W.last; i < W.up; ++i) {
        const int a = since(i), y = Y(i) - a * (7 + (i * 5 & 3) + a), x = X(i) + (120 - X(i)) * least(a, 14) / 18;
        if (a < 60 && y > -8 && *lows < AIR) { const Flying one = {x, y, ((a >> 1) + i) & 7, PEG[i] >> 10}; low[(*lows)++] = one; }
    }
}
/* What Home needs to go on with it, behind the picture that stands; and what has become of it. */
static void handOver(void)
{
    volatile Hand *const h = (volatile Hand *)VRAM(HAND_AT); int i, k;
    for (i = 0; i < 256; ++i) h->colour[i] = REG16(0x05000000 + i * 2);
    for (i = 0; i < 72; ++i) { h->fly[i][0] = flyWords[i][0]; h->fly[i][1] = flyWords[i][1]; }
    for (i = 0; i < 9; ++i) for (k = 0; k < 25; ++k) ((vu16 *)h->seat)[(i * 25 + k) >> 1] = (i * 25 + k) & 1 ? ((vu16 *)h->seat)[(i * 25 + k) >> 1] | ironSeat[i][k] << 8 : ironSeat[i][k];
    for (i = 0; i < W.n; ++i) h->peg[i] = PEG[i];
    h->n = W.n; h->first = h->landed = W.last; h->melted = h->go = 0; h->f = 0; h->full = -1; h->air = 0;
    h->magic = HAND_MAGIC;
}
static void handBack(void)
{
    volatile Hand *const h = (volatile Hand *)VRAM(HAND_AT); int i;       /* had Home not the time, or knew it nothing of it, the rest sits now */
    for (; W.landed < W.n; ++W.landed) { seat(SHADE, PEG[W.landed], under, 0); when(W.landed, W.t - FLIGHT - (h->full >= 0 ? 9 : 0)); }
    W.melted = h->magic == HAND_MAGIC ? h->melted * SHINE / HAND_SHINE : 0; W.laidAt = W.t - 2 - SHINE - BEAT; W.rest = BEAT;
    W.up = W.called = W.still = W.n; W.glintTo = 0; W.gone = 0;
    for (W.burnt = 0; W.burnt < W.landed; ++W.burnt) layBead(W.burnt);
    for (i = 0; i < 128; ++i) *((vu16 *)VRAM(0x07000000) + i * 4) = 0x0200;
    for (i = 0; i < 24; ++i) { W.dirty[0][i] |= W.heaped[i]; W.heaped[i] = 0; }     /* the heap's own memory had the picture */
}

/* A press: some beads on top of the heap hop. */
static void hop(void)
{
    const uint32_t keys = ~REG16(0x04000130) & 0x3FF, now = keys & ~W.keys;
    int i; uint32_t fresh = now;
    W.keys = keys;
    if (W.still != W.called || W.gone) { W.calm = W.t; return; }                /* not while some are still on the move */
    if (W.landed == W.called && W.laidAt < 0 && W.t - W.calm > 10) {           /* nothing in the air for a while: a light over one of the parts, or those that wait grow restless. Not over the finished picture: it shows beads that are not ironed */
        if (++W.idly & 1 && W.partOf) { const int p = dice() % W.partOf; W.calm = W.t + 16; shineOn(W.run[p].at, W.run[p + 1].at); return; }
        fresh = 1;
    }
    if (!fresh) return;
    W.ground = W.t - FALL - 40;
    for (i = W.called; i < least(W.called + 14, W.n); ++i) { heapBead(i, 0); touch(X(i), Y(i), 9); when(i, 40 - upTo(3)); ++W.still; }
}

#include "stands.h"
#if WAIT_VOICE && !defined WAIT_HOST
#include "../../beadsound/voice.h"
ITCM static void sent(const volatile void *line) { __asm__ volatile("mcr p15, 0, %0, c7, c10, 1\n mcr p15, 0, %1, c7, c10, 4" : : "r"(line), "r"(0)); }
/* What the sound goes by, once a picture, into its own line of the main memory; and the level pill (voice.h), whose sprites are the first four. */
static __attribute__((noinline)) void speak(int real)
{
    Voice *const v = (Voice *)waitPlayer->say; const int due = WHEN(W.n - 1) + FLIGHT - W.t;
    if (!v) return;
    const int white = W.leapAt >= 0 ? most(W.leapAt + W.leapFor - W.t, 1) : W.waited && !W.stands ? least(most(W.goal - W.t, 1), 254) : BS_UNKNOWN;     /* all lie: so long until the white */
    if (!v->word) { v->all = W.n; v->from = W.t; }
    v->word = BS_WORD(W.landed, W.landed == W.n ? white : W.called == W.n && !W.gone ? least(most((int8_t)due, 0) * 16 / W.pace, 254) : BS_UNKNOWN, waitPlayer->over ? BS_SAY_HUSH : BS_NONE, ((v->word >> 22) + real) & 1023);
    sent(&v->word);
    pillStep(W.stands && W.gone ? W.handAt - W.t : 99, v->word);
}
#define SPEAK(real) speak(real)
#else
#define SPEAK(real)
#endif
ITCM __attribute__((used)) static void frame(void)
{
    Flying low[AIR]; int lows = 0, next = waitPlayer->say ? 4 : 0, i, d, p = W.partOf;       /* (sprites 0 to 3: the level pill's, as long as the piece with it is there: it can go in the middle, and nobody else would take the pill off) */
#ifdef WAIT_SHOW
    const uint32_t line = REG16(0x04000006); static uint32_t took;
#define LAP(k) (lap[k] = (REG16(0x04000006) + 263 - line) % 263)       /* lines since the picture's work began */
    static uint8_t lap[4];
#else
#define LAP(k)
#endif
    const uint32_t from = REG16(0x0400010C), in = waitPlayer->part & 3;
    const int real = passed(), dt = (W.ahead += real * W.pace) >> 4;
    if (W.shown && (REG16(0x04000006) >= 192 || W.late++)) {   /* in a blank: a turned layer switched on further down begins there with its first row. The step before it is made at once, unseen */
        while (REG16(0x04000006) < 192) {}
        REG32(0x04000000) = W.shown; W.shown = 0;
    }
    if (WAIT_STILL && waitPlayer->over) return;
    if (W.leapAt >= 0 && W.t - W.leapAt >= W.leapFor) { if (!waitPlayer->over) W.overAt = W.t; waitPlayer->over = 1; SPEAK(real); return; }
    W.ahead &= 15; W.t += dt; ++W.part[in].shown; W.part[in].missed += real - 1;
    if (WAIT_STILL) {                                          /* nothing is drawn; if no game takes their place in the end, they go white as the beads do */
        if (W.goal < W.t + W.after) W.goal = W.t + W.after;
        if (W.stands == 2) { standsNow(); W.stands = 0; W.after = 0; W.goal = W.t + FADE; return; }
        i = W.stands ? FADE : most(W.goal - W.t, 0);
        bothScreens(i < FADE ? 0x4000 | (FADE - i) * 16 / FADE : 0);
        if (!i) { W.overAt = W.t; waitPlayer->over = 1; }
        return;
    }

    /* who jumps, who has landed */
    call(dt);
    while (W.up < W.called && since(W.up) < 128) ++W.up;
    W.weight = 0;
    while (W.landed < least(W.up, W.gone ? W.last : W.n) && (since(W.landed) >= FLIGHT || (W.stands == 2 && W.gone && W.t >= W.handAt))) {
        TELL("land", W.landed, 1); seat(SHADE, PEG[W.landed], under, 0); ++W.landed; ++W.weight;
        if (W.landed == W.run[W.partOf + 1].at) {
            const int at = W.run[W.partOf++].at;
            if (W.landed - at >= 8) { TELL("part", at, W.landed - at); shineOn(at, W.landed); }
        }
    }
    while (W.burnt < W.landed && (since(W.burnt) >= FLIGHT + 5 || (W.stands == 2 && W.gone && W.t >= W.handAt))) layBead(W.burnt++);      /* what is in the picture that will stand has come to rest */
    if (W.landed == W.n && W.laidAt < 0) { W.laidAt = W.t; W.rest = least(most((W.goal - W.t - LEAP - SHINE) * 5 / 8, 2), BEAT); }   /* a beat to see it; short of time, that is the first to go */
    if (W.leapAt < 0) {                                        /* out of the white, and without a leap if it is too late for one */
        const int left = W.stands || (W.gone && W.landed < W.n) ? FADE : most(W.goal - W.t, 0);
        bothScreens(W.t < 14 && !W.paper ? (14 - W.t) * 16 / 14 : left < FADE ? (FADE - left) * 16 / FADE : 0);
        if (W.paper) { pegsUp(least(W.t, 16)); W.paper = W.t < 16; }
    }

    LAP(0); shineOf(); if (W.leapAt < 0) give(dt); LAP(1);       /* in the leap place() has the board */
    /* beads in the air and those just landed; the shadows after them, so that they are the ones to go when it gets full */
    for (i = W.burnt; i < W.landed; ++i) {
        const int a = since(i) - FLIGHT, g = PEG[i];
        if (next >= 100) { while (W.burnt < W.landed) layBead(W.burnt++); break; }
        sprite(&next, BOARD_X + (g & 31) * PITCH, BOARD_Y + W.low + (g >> 5 & 31) * PITCH - (a >= 1 && a < 4), TILE_LANDED + a, g >> 10, 0);
    }
    handUp(low, &lows);
    for (i = W.landed; i < least(W.up, W.gone ? W.last : W.n); ++i) {      /* they land in their order: one that is there before those ahead of it waits on its peg */
        const uint32_t l = LIE[i]; const int g = PEG[i], near = l >> 16 & 15, wide = l >> 20 & 15;
        const int a = least((W.t - (l >> 24)) & 0xFF, FLIGHT), ax = (int)(l & 0xFF) + 4, ay = 192 + HINGE + (int)(l >> 8 & 0xFF) + 4;
        const int bx = BOARD_X + (g & 31) * PITCH + 2, by = BOARD_Y + (g >> 5 & 31) * PITCH + 2;
        const int go = flyAlong[a], u = W.hurry ? go + ((near - 8) * go * (256 - go) >> 12) : go, v = 256 - u; int x, y, cx, cy;     /* whole layers go at once then: not in rows */
        while (W.run[p + 1].at <= i) ++p;
        cx = W.run[p].side + wide - 8; cy = W.run[p].high + near;
        x = (ax * v * v + 2 * cx * u * v + bx * u * u) >> 16; y = (ay * v * v + 2 * cy * u * v + by * u * u) >> 16;
        const int shape = a * 5 < FLIGHT * 4 ? ((a >> 1) + i) & 7 : TILE_OVER;
        if (y < 192 + 8) sprite(&next, x - 4, y - 4, shape, g >> 10, 0);
        else if (y > 192 + HINGE - 8 && lows < AIR) { const Flying f = {x - 4, y - 4 - 192 - HINGE, shape, g >> 10}; low[lows++] = f; }
    }
    for (i = W.landed; i < least(W.up, W.gone ? W.last : W.n); ++i) {
        const int a = since(i), q = most(FLIGHT - a, 0), g = PEG[i];
        if (a * 2 <= FLIGHT) break;
        sprite(&next, BOARD_X + (g & 31) * PITCH + q * 14 / FLIGHT, BOARD_Y + (g >> 5 & 31) * PITCH + q * 22 / FLIGHT, TILE_SHADOW, 0, 1);
    }
    for (i = next; i < 128; ++i) *((vu16 *)VRAM(0x07000000) + i * 4) = 0x0200;

    LAP(2);
    /* all laid: the iron goes over it from corner to corner; when it is time the picture crouches, and leaps */
    if (W.laidAt >= 0 && W.t > W.laidAt + W.rest) {
        const int age = W.t - W.laidAt - W.rest, at = least(age % AGAIN, SHINE);
        if (REG16(0x04000006) >= 192) {                        /* a step that comes late leaves the picture as it is: its size and place, written further down, would tear it */
        if (W.leapAt < 0 && W.t - W.laidAt >= least(REST, W.rest + 6) && W.goal - W.t <= LEAP && !W.stands && (W.waited || W.goal - W.t >= 10)) {      /* never before Home, always behind it. Its shadow comes off the paper: black, blended */
            W.leapAt = W.t; W.leapFor = most(W.goal - W.t, 8);
            for (i = 1; i < PAPER_LOW; ++i) *((vu16 *)VRAM(0x05000000) + i * 16) = 0;
            REG16(0x04000052) = 0x0F01; REG16(0x04000050) = 0x3D44;
        }
        if (W.leapAt >= 0) {
            d = least((W.t - W.leapAt) * LEAP / W.leapFor, LEAP);
            place(leapStep[d], leapDown[d]);
            if (d > LEAP - FADE) bothScreens((d - (LEAP - FADE)) * 16 / FADE);
        }
        }
        /* last: a thousand beads can take longer than the blank, and the leap's size and place belong into it */
        const int now = least(W.leapAt >= 0 ? most(at, W.melted) : at, W.melted + 3), was = now < W.melted ? 0 : W.melted;    /* none begins during the leap; and it never jumps */
        if (now != was) for (i = 0; i < W.n; ++i) {
            const uint32_t g = PEG[i]; const int m = melt(now, g);
            if (m != melt(was, g)) seat(TOP, g, ironSeat[shine(m, age >= AGAIN)], g >> 10 << 4);
        }
        W.melted = now;
    }

    if (W.stands == 2 && W.gone && W.t >= W.handAt) {
        lowerScreen(low, 0);                                   /* empty first: the last bead's last row would stand there, and show further down when the layer comes on again */
        SPEAK(0);                                              /* the level pill off, if pictures were missed; to the sound a word of the same count is none */
        standsNow();
        W.stands = 0; W.after = 0; W.goal = W.t + most(W.leapt - (W.t - W.waited), 11);      /* what it waited comes off the leap: no start is longer for it */
        handBack(); lows = 0;
    }
    SPEAK(real);
    hop();
    while (W.still > W.called && W.t - (W.ground + WHEN(W.still - 1)) >= FALL + bounces(W.still - 1)) { heapBead(--W.still, 1); touch(X(W.still), Y(W.still), 9); mark(W.heaped, X(W.still), Y(W.still), 9); }
    LAP(3);
    lowerScreen(low, lows);
#ifdef WAIT_SHOW                        /* for measurements: what follows the present work, time and what is still expected, as dots */
    { const uint32_t v[6] = {0x8000 | W.after, W.t, W.goal - W.t, took, lap[0] << 8 | lap[1], lap[2] << 8 | lap[3]}; int k, x, y;     /* and the lines its parts take */
      for (k = 0; k < 6; ++k) for (i = 0; i < 16; ++i) for (y = 0; y < 4; ++y) for (x = 0; x < 2; ++x) LOW[(k * 5 + y) * 128 + i * 2 + x] = v[k] >> (15 - i) & 1 ? 0x0101 : 0;
      took = (REG16(0x04000006) + 263 - line) % 263; }                   /* lines a frame takes */
#endif
    { const uint32_t took = (REG16(0x0400010C) - from) & 0xFFFF; W.part[in].ticks += took; if (took > W.part[in].longest) W.part[in].longest = took; }
}

static void tell(void)
{
    static WaitTold o; int i; const uint32_t *w = (const uint32_t *)&o;
    for (i = 0; i < 4; ++i) o.code[i] = W.code[i];
    o.beads = W.n; o.setUp = W.setUp; o.laid = W.laidAt; o.leap = W.leapAt; o.over = W.overAt; o.now = W.t; o.number = o.voice = o.spare = 0; o.mark = WAIT_MAGIC;
    for (i = 0; i < 4; ++i) {
        o.part[i].shown = W.part[i].shown; o.part[i].missed = W.part[i].missed; o.part[i].longest = W.part[i].longest;
        o.part[i].average = W.part[i].shown ? W.part[i].ticks / W.part[i].shown : 0;
    }
    REG16(0x04000184) = 0x8008;                                /* on, and empty */
    for (i = 0; i < 16; ++i) REG32(0x04000188) = w[i];         /* it stays on until the ARM7 has them */
}

static uint32_t hosting __attribute__((section(".data"))) = 0;  /* the boot helper's next job, from 1 on (head.h) */
#ifdef WAIT_HOST
static void jobs(void) {}
#else
static void jobs(void);                                        /* it need not wait for the set-up */
#endif

static void quietly(const WaitBlock *b)
{
    int i;
#if WAIT_TEST_STILL
    REG8(0x04000241) = REG8(0x04000248) = REG8(0x04000249) = 0x80;
    for (i = 0; i < 256; ++i) ((vu16 *)VRAM(0x05000400))[i] = bgr(255, (i >> 4) * 16, (i & 15) * 16);
    for (i = 0; i < 0xC000; ++i) { const int x = i & 255, y = i >> 8, line = !(x & 15) || !(y & 15);
        ((vu16 *)VRAM(0x06820000))[i] = line ? 0xFFFF : 0xA000 | x >> 3 | (y >> 3) << 5;
        if (i & 1) ((vu16 *)VRAM(0x06898000))[i >> 1] = (line ? 0xFFu : (uint32_t)((y >> 4) << 4 | x >> 4)) << 8 | (!(y & 15) ? 0xFFu : (uint32_t)((y >> 4) << 4 | x >> 4));
        if (!(i & 2047)) jobs(); }
    REG16(0x04000304) = (WAIT_TEST_STILL == 1 ? 0x8203 : 0x0203) | (REG16(0x04000304) & 0x000C);
    REG16(0x0400006C) = REG16(0x0400106C) = 0;
#endif
    REG8(0x04000240) = 0x81;                                   /* nothing of it is seen: the loader's own interrupt, and the house, are carried in it (sign.h) */
    for (i = 0; i < 4; ++i) W.code[i] = b->code[i];
    W.pace = 16; W.laidAt = W.leapAt = -1; W.overAt = 0xFFFF;
    REG16(0x0400010E) = 0; REG16(0x0400010C) = 0; REG16(0x0400010E) = 0x0083;
    REG8(0x04000241) = 0x80; REG8(0x04000248) = REG8(0x04000249) = 0x81;
    REG16(0x0400100E) = 0x4083; REG16(0x04001030) = REG16(0x04001036) = 0x100; REG16(0x04001032) = REG16(0x04001034) = 0;
    REG32(0x04001038) = REG32(0x0400103C) = 0; REG16(0x04001050) = 0;
    REG32(0x04001000) = 0x00010805; REG32(0x04000000) = 0x00060000;
    waitPlayer->over = 0; waitPlayer->dead = ~WAIT_ALIVE; waitPlayer->alive = WAIT_ALIVE;
}
static int start(const WaitBlock *b, void *scratch)
{
    uint8_t *const ic = (uint8_t *)scratch; Rgb c[16]; int i;
    const uint32_t own = waitSum(b->code, 8);
    uint32_t *const w = (uint32_t *)&W;
    REG8(0x04000245) = 0x80;                                   /* first: W lies over these tiles (waitscene.ld) */
    for (i = 0; i < 16; ++i) { int k; for (k = 0; k < 16; ++k) ((vu16 *)VRAM(0x06890000))[i * 16 + k] = spriteTiles[i][k >> 1] >> (k & 1) * 16; }   /* F */
    for (i = 0; i < (int)(sizeof W / 4); ++i) w[i] = 0;
    if (WAIT_STILL) { quietly(b); return 1; }
    W.n = readIcon(b, ic);
    if (W.n < 40) return 0;                                    /* no icon to speak of */
    for (i = 0; i < 4; ++i) W.code[i] = b->code[i];
    W.overAt = 0xFFFF;
    REG16(0x0400010E) = 0; REG16(0x0400010C) = 0; REG16(0x0400010E) = 0x0083;
    W.rng = own | 1; W.still = W.n; W.laidAt = W.leapAt = -1; W.pace = 16; W.ground = RUNUP; W.dip = W.sink = 0;
    for (i = 0; i < 16; ++i) c[i] = rgbOf(b->palette[i]);

    W.paper = (b->version & ~WAIT_ADDED) == WAIT_PAPER;
    REG16(0x0400006C) = b->version & WAIT_BLACK ? 0x8000 : 0x4000; bothScreens(W.paper ? 0 : 16);
    REG8(0x04000240) = REG8(0x04000241) = REG8(0x04000248) = REG8(0x04000249) = 0x80;
    for (i = 0; i < 0x20000 / 4; ++i) { ((vu32 *)VRAM(0x06800000))[i] = 0; if (!(i & 511)) jobs(); }      /* A */
    for (i = 0; i < 0xC000 / 4; ++i) { ((vu32 *)VRAM(0x06820000))[i] = ((vu32 *)VRAM(0x06898000))[i] = PAPER_LOW * 0x01010101u; if (!(i & 511)) jobs(); }     /* B; H and I */
    REG8(0x04000240) = 0x81; REG8(0x04000245) = 0x82; REG8(0x04000248) = REG8(0x04000249) = 0x81;
    for (i = 0; i < 512; ++i) ((vu16 *)VRAM(0x07000000))[i] = i & 3 ? 0 : 0x0200;
    colours(c, paperOf(b, choosePaper(ic, c, W.n, own >> 8)), b->version & WAIT_DEEP);
    jobs();
    board();
    partsUp(ic, c, (uint32_t *)scratch + 256);
    jobs();
    heapUp((int16_t *)scratch);

    REG16(0x04000304) = 0x8203 | (REG16(0x04000304) & 0x000C);  /* both screens' engines on, the first one above */
    REG16(0x04000008) = 0x1E00 | 3 << 2 | 3; REG16(0x0400000C) = 0x4400 | 0x80 | 2; REG16(0x0400000E) = 0x4000 | 0x80 | 1;
    REG16(0x04000010) = REG16(0x04000012) = 0;
    REG16(0x04000022) = REG16(0x04000024) = REG16(0x04000032) = REG16(0x04000034) = 0;
    REG16(0x04000050) = 0x3D40; REG16(0x04000052) = 0x0E02; place(256, 0);
    REG16(0x0400100E) = 0x4000 | 0x80; REG16(0x04001030) = REG16(0x04001036) = 0x100; REG16(0x04001032) = REG16(0x04001034) = 0;
    REG32(0x04001038) = REG32(0x0400103C) = 0; REG16(0x04001050) = 0;
    if (W.paper) pegsUp(0);
    REG32(0x04001000) = 0x00010000 | 5 | 0x0800;
    REG32(0x04000000) = 0x00010000 | 5 | 0x10 | 0x0100 | 0x0400 | 0x0800 | 0x1000;

    W.seen = W.setUp = REG16(0x0400010C);
    waitPlayer->over = 0; waitPlayer->dead = ~WAIT_ALIVE; waitPlayer->alive = WAIT_ALIVE;
    return 1;
}
#include "head.h"
#endif
