/* The player of waitscene.h. All poses are functions of the time since the start (W.t, in frames, kept by a hardware
 * timer: a frame that was not drawn is not missed) and of how many beads have been sent off, which follows the loading.
 *
 * Video memory  A  0x00000  the upper screen's beads, 256 x 256, 8 bit (BG3); below line 208 the paper's tiles and map
 *                  0x10000  where they throw a shadow (BG2, blended)
 *               B  the lower screen's heap without the beads that move, what each bead covers, lists
 *               F  the sprites: beads in the air
 *               H, I  the lower screen, 256 x 192, 8 bit (BG3)
 * Colours: a pixel is icon colour << 4 | shade, in all palettes; colour 0 is the paper. */
#include "../waitscene.h"
#include "hw.h"
#include "../paper.h"
#include "tables.h"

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
#define NEEDS(n) (114 + (n) / 32)         /* so long takes a scene of n beads with a leap at its end (lanes/T/tools/callsim.py) */
#define REST   14                       /* the laid picture is seen at least so long before it leaps */
#define POUR   28                       /* all beads start to fall within so many frames */
#define MOST   1012                     /* beads: a full icon without its corners */
#define RATE_MOST (40 << 8)             /* beads a frame, of 256 */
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
    int32_t  pace, ahead;               /* 16: the scene's time is the clock's; more: a short loading, it all goes quicker */
    uint32_t clock;                     /* the timer when last looked at, and what is left over of a frame */
    int32_t  goal, after;               /* W.t when the loading is expected to end; what will still be to do when its present work is done */
    int32_t  rate, credit;              /* beads a frame, of 256 */
    uint8_t  code[4];                   /* the game's */
    int32_t  laidAt, leapAt, leapFor;   /* when the last bead landed; when the picture crouches; how long that and the leap take */
    uint32_t shown, late;               /* what the first screen showed before Home's visit, until it does again; steps made behind that still picture */
    uint16_t n, landed, up, called, still;   /* beads [landed, up) fly, [up, called) crouch, [called, still) fall, the rest lies */
    uint16_t burnt, melted, seen, keys, ground, setUp, overAt;
    uint16_t paper, pegs[4];            /* begins on its paper, not in white: the pegs come up out of it; their colours */
    uint16_t stands, waited, leapt, idle;    /* 1: the picture will stand (stands.h), 2: now; frames the loading waited for it; the leap's afterwards; between its ironing and that */
    struct { uint32_t ticks; uint16_t shown, missed, longest; } part[4];     /* WaitTold */
    uint32_t rng;
    uint32_t dirty[2][24], heaped[24];  /* the lower screen's cells of eight by eight, a bit each: drawn anew now and last time; with heap in them */
    uint16_t peg[MOST];                 /* column, line << 5, colour << 10; in the order in which they are laid */
    uint8_t  x[MOST], y[MOST];          /* the corner of its nine by nine pixels in the heap */
    uint8_t  form[MOST];                /* how it lies; bit 4..7: how high it flies */
    uint8_t  fall[MOST];                /* when it starts to fall; once it is called: when it jumps, the time's lowest eight bits */
    uint32_t strip[8 * 64];
} W;

static uint32_t dice(void) { W.rng ^= W.rng << 13; W.rng ^= W.rng >> 17; W.rng ^= W.rng << 5; return W.rng >> 8; }
static uint32_t upTo(uint32_t most) { return (dice() & 0xFFFFu) * most >> 16; }

/* ---- once, before the first picture ------------------------------------------------------------------------------ */
static void colours(const Rgb *c, const uint8_t *p)
{
    static const uint8_t pegs[5] = {0, 0, 237, 242, 230};      /* of 255: the shaded sides */
    vu16 *const top = (vu16 *)VRAM(0x05000000), *const air = (vu16 *)VRAM(0x05000200), *const low = (vu16 *)VRAM(0x05000400);
    int i, k, v[3];
    for (i = 1; i < 16; ++i) for (k = 0; k < 15; ++k) {
        const s16 *l = shadeLine[k];
        top[i * 16 + k + 1] = air[i * 16 + k + 1] = low[i * 16 + k + 1] = bgr((c[i].r * l[0] >> 8) + l[3], (c[i].g * l[1] >> 8) + l[3], (c[i].b * l[2] >> 8) + l[3]);
    }
    for (k = 1; k <= PAPER_LOW; ++k) {
        for (i = 0; i < 3; ++i) v[i] = k == 1 ? p[i] : k == 2 ? p[i] + (255 - p[i]) * 97 / 255 : p[i] * (k == 6 ? 237 : pegs[k - 1]) / 255;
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
/* In which order the icon is laid: from the middle, the rim first, colour by colour, or from the bottom up. */
static int angle(int x, int y)                                 /* -128..128 once around */
{
    const int s = most(x < 0 ? -x : x, 0) + (y < 0 ? -y : y), q = s ? y * 64 / s : 0;
    return x >= 0 ? q : (y < 0 ? -128 : 128) - q;
}
static void order(const uint8_t *ic, const Rgb *c, int way, uint32_t *at)
{
    int x, y, i, k, n = 0, gap, rank[16];
    const int cx = 64 + upTo(384), cy = 64 + upTo(384);        /* in sixteenths */
    for (i = 1; i < 16; ++i) for (rank[i] = 0, k = 1; k < 16; ++k) {
        const int a = c[i].r * 30 + c[i].g * 59 + c[i].b * 11, b = c[k].r * 30 + c[k].g * 59 + c[k].b * 11;
        rank[i] += b < a || (b == a && k < i);
    }
    for (y = 0; y < 32; ++y) for (x = 0; x < 32; ++x) {
        const int v = ic[y * 32 + x], dx = x * 16 - 248, dy = y * 16 - 248; int key;
        if (!v) continue;
        if (way == 0) key = root(dx * dx + dy * dy) + upTo(80);
        else if (way == 1) key = isRim(ic, x, y, 1) ? 302 + angle(dx, dy) * 302 / 128 + upTo(48) : 942 + root((x * 16 - cx) * (x * 16 - cx) + (y * 16 - cy) * (y * 16 - cy)) + upTo(48);
        else if (way == 2) key = rank[v] * 416 + x * 8 + y * 8 + upTo(224);
        else key = (31 - y) * 32 + (dx < 0 ? -dx : dx) * 35 / 100 + upTo(112);
        at[n++] = (uint32_t)key << 16 | v << 10 | y << 5 | x;
    }
    for (gap = 364; gap; gap /= 3) for (i = gap; i < n; ++i) {
        const uint32_t v = at[i];
        for (k = i; k >= gap && at[k - gap] > v; k -= gap) at[k] = at[k - gap];
        at[k] = v;
    }
    for (i = 0; i < n; ++i) W.peg[i] = at[i];
}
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
        W.x[i] = bx - 4; W.y[i] = (by >> 3) - 4; W.form[i] = dice() & 0xFF;
        for (a = bx - 4; a <= bx + 4; ++a) line[a & 255] = least(line[a & 255], by - 24);
        top = least(top, by);
    }
    top = (top >> 3) - 4;
    for (i = 0; i < W.n; ++i) W.fall[i] = 2 + (182 - W.y[i]) * POUR / most(182 - top, 1) + upTo(8);
}

/* ---- the lower screen -------------------------------------------------------------------------------------------- */
/* Beads that lie, in the heap's picture: each keeps what it covers, so the uppermost can always be taken off again. */
ITCM static void heapBead(int i, int down)
{
    const uint8_t *r = looseRows + looseAt[W.form[i] & 15];
    const uint32_t colour = W.peg[i] >> 10 << 4;
    vu16 *line = HEAP + W.y[i] * 128, *keep = COVERED + i * 33;
    uint32_t held = 0, half = 0;
    int k, j;
    for (k = 0; k < LOOSE_SIZE; ++k, line += 128) {
        const int x = W.x[i] + r[0], len = r[1]; uint16_t row[6]; uint8_t *const b = (uint8_t *)row;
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
ITCM static void stripBead(const uint32_t (*r)[2], int size, int x, int y, uint32_t colour)     /* y: from the strip's first line */
{
    const int k1 = least(size, 8 - y); int k = most(-y, 0); const uint32_t s = (x & 3) * 8;
    uint32_t *to = W.strip + (y + k) * 64 + (x >> 2);
    for (colour *= 0x01010101u; k < k1; ++k, to += 64) {
        const uint32_t a = r[k][0], b = r[k][1] & 0x0FFFFFFFu, c = r[k][1] >> 28;
        const uint32_t v[3] = {a << s, b << s | a >> 1 >> (31 - s), c << s | b >> 1 >> (31 - s)}; int i;
        for (i = 0; i < 3; ++i) if (v[i]) {                    /* where a byte is set, its colour and shade; else what was there */
            const uint32_t t = (v[i] + 0x7F7F7F7Fu) & 0x80808080u, m = (t << 1) - (t >> 7);
            to[i] = (to[i] & ~m) | (colour & m) | v[i];
        }
    }
}
ITCM static void stripFrom(const volatile uint32_t *heap, uint32_t cells, uint32_t heaped)      /* what lies there; most of it is plain */
{
    uint32_t *to = W.strip; int y;
    for (; cells; cells >>= 1, heaped >>= 1, to += 2, heap += 2) {
        if (!(cells & 1)) continue;
        if (heaped & 1) for (y = 0; y < 512; y += 64) { to[y] = heap[y]; to[y + 1] = heap[y + 1]; }
        else for (y = 0; y < 512; y += 64) to[y] = to[y + 1] = PAPER_LOW * 0x01010101u;
    }
}
ITCM static void stripTo(volatile uint32_t *low, uint32_t cells)
{
    const uint32_t *from = W.strip; int y;
    for (; cells; cells >>= 1, from += 2, low += 2) if (cells & 1) for (y = 0; y < 512; y += 64) { low[y] = from[y]; low[y + 1] = from[y + 1]; }
}
/* Only what comes to lie on top bounces: the others are covered at once, and each costs time that the loading needs. */
static int bounces(int i) { return i < W.called + W.n / 4 ? BOUNCE : 0; }
/* Where a falling bead's top line is now. */
static int fallsAt(int i)
{
    const int f = W.t - (W.ground + W.fall[i]), y = W.y[i];
    if (f < 0) return -32;
    if (f < FALL) return y - (fallLeft[f] * (y + 18) >> 8);
    return f < FALL + bounces(i) ? y - ((bounceUp[f - FALL] + 8) >> 4) : y;
}
ITCM static void lowerScreen(const Flying *air, int flying)
{
    int16_t head[25]; int s, i;
    for (s = 0; s < 25; ++s) head[s] = -1;
    for (i = W.up; i < W.still; ++i) {                         /* later ones lie deeper: each strip's list starts with the deepest */
        const int y = i < W.called ? W.y[i] + 1 : fallsAt(i); int at;
        if (y <= -9) continue;
        at = (y + 8) >> 3;                                     /* strip 0 is above the screen */
        MOVING[i] = (uint32_t)(uint16_t)head[at] << 16 | (y + 16); head[at] = i;
        touch(W.x[i], y, 9);
    }
    for (i = 0; i < flying; ++i) touch(air[i].x, air[i].y, FLY_SIZE);
    for (s = 0; s < 24; ++s) {
        const uint32_t cells = W.dirty[0][s] | W.dirty[1][s]; int a, b;
        W.dirty[1][s] = W.dirty[0][s]; W.dirty[0][s] = 0;
        if (!cells) continue;
        stripFrom((vu32 *)HEAP + s * 512, cells, W.heaped[s]);
        a = head[s]; b = head[s + 1];
        while (a >= 0 || b >= 0) {
            const int one = a > b ? a : b; const uint32_t m = MOVING[one];
            const int moves = W.t - (W.ground + W.fall[one]);
            if (one >= W.called && moves < FALL) stripBead(flyWords + (((moves >> 1) + one) & 7) * FLY_SIZE, FLY_SIZE, W.x[one], (int)(m & 0xFFFF) - 16 - s * 8, W.peg[one] >> 10 << 4);
            else stripBead(looseWords + (W.form[one] & 15) * LOOSE_SIZE, LOOSE_SIZE, W.x[one], (int)(m & 0xFFFF) - 16 - s * 8, W.peg[one] >> 10 << 4);
            if (one == a) a = (int16_t)(m >> 16); else b = (int16_t)(m >> 16);
        }
        for (i = 0; i < flying; ++i) if (air[i].y < s * 8 + 8 && air[i].y + FLY_SIZE > s * 8)
            stripBead(flyWords + air[i].shape * FLY_SIZE, FLY_SIZE, air[i].x, air[i].y - s * 8, air[i].colour << 4);
        stripTo((vu32 *)LOW + s * 512, cells);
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
static void bothScreens(uint32_t brightness) { REG16(0x0400006C) = REG16(0x0400106C) = brightness; }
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
static void layBead(int i) { seat(TOP, W.peg[i], ironSeat[melt(W.melted, W.peg[i])], W.peg[i] >> 10 << 4); }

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
    if (W.stands == 2) { W.leapt = after; after = 0; }
    if (W.stands) frames = (frames & 0x3FFF) + LEAP;           /* whole when a leap would begin */
    /* A loading that is over before the last bead lay and the picture leapt: the same scene, up to twice as quick. Settled before the first bead jumps. */
    if (!W.called) W.pace = least(most((NEEDS(W.n) - W.t) * 16 / most(frames, 1), 16), 32);
    W.goal = W.t + frames * W.pace / 16; W.after = after * W.pace / 16;
}
static int since(int i) { return (W.t - W.fall[i]) & 0xFF; }  /* a bead that has jumped: how long ago */

/* How many beads are called now. The last one shall land when the iron, the crouch and the leap are all that is left. */
static void call(int dt)
{
    int left, want, frames = dt;
    W.goal = most(W.goal, W.t + W.after);
    left = W.goal - W.t - (READY + FLIGHT + REST + 4 + LEAP);
    want = least(most((W.n - W.called) * 256 / most(left, 1), 128), RATE_MOST);
    while (frames--) W.rate += (want - W.rate) / 12;
    if (!W.called && W.t < W.ground + W.fall[0] + FALL) return;     /* once it is called, fall says when it jumps */
    for (W.credit += W.rate * dt; W.credit >= 256 && W.called < W.n; W.credit -= 256) {
        const int i = W.called;
        if (W.t + READY < W.ground + W.fall[i] + FALL) break;  /* it must have come down first */
        if (i == W.still) { heapBead(i, 0); touch(W.x[i], W.y[i], 9); ++W.still; }
        W.fall[i] = W.t + READY; ++W.called;
    }
    W.credit = least(W.credit, 512 + W.rate);
}

/* A press: some beads on top of the heap hop. */
static void hop(void)
{
    const uint32_t keys = ~REG16(0x04000130) & 0x3FF, fresh = keys & ~W.keys;
    int i;
    W.keys = keys;
    if (!fresh || W.still != W.called) return;                 /* not while some are still on the move */
    W.ground = W.t - FALL - 40;
    for (i = W.called; i < least(W.called + 14, W.n); ++i) { heapBead(i, 0); touch(W.x[i], W.y[i], 9); W.fall[i] = 40 - upTo(3); ++W.still; }
}

#include "stands.h"
ITCM __attribute__((used)) static void frame(void)
{
    Flying low[80]; int lows = 0, next = 0, i, d;
#ifdef WAIT_SHOW
    const uint32_t line = REG16(0x04000006); static uint32_t took;
#endif
    const uint32_t from = REG16(0x0400010C), in = waitPlayer->part & 3;
    const int real = passed(), dt = (W.ahead += real * W.pace) >> 4;
    W.ahead &= 15;
    if (W.shown && (REG16(0x04000006) >= 192 || W.late++)) {   /* in a blank: a turned layer switched on further down begins there with its first row. The step before it is made at once, unseen */
        while (REG16(0x04000006) < 192) {}
        REG32(0x04000000) = W.shown; W.shown = 0;
    }
    if (W.leapAt >= 0 && W.t - W.leapAt >= W.leapFor) { if (!waitPlayer->over) W.overAt = W.t; waitPlayer->over = 1; return; }
    W.t += dt; ++W.part[in].shown; W.part[in].missed += real - 1;

    /* who jumps, who has landed */
    if (W.stands) W.goal = most(W.goal, W.t + LEAP + 1);       /* neither leap nor white before it stood */
    call(dt);
    while (W.up < W.called && since(W.up) < 128) ++W.up;
    while (W.landed < W.up && since(W.landed) >= FLIGHT) { seat(SHADE, W.peg[W.landed], under, 0); ++W.landed; }
    while (W.burnt < W.landed && since(W.burnt) >= FLIGHT + 5) layBead(W.burnt++);
    if (W.landed == W.n && W.laidAt < 0) W.laidAt = W.t;
    if (W.leapAt < 0) {                                        /* out of the white, and without a leap if it is too late for one */
        const int left = most(W.goal - W.t, 0);
        bothScreens(W.t < 14 && !W.paper ? 0x4000 | (14 - W.t) * 16 / 14 : left < FADE ? 0x4000 | (FADE - left) * 16 / FADE : 0);
        if (W.paper) { pegsUp(least(W.t, 16)); W.paper = W.t < 16; }
    }

    /* beads in the air and those just landed; the shadows after them, so that they are the ones to go when it gets full */
    for (i = W.burnt; i < W.landed; ++i) {
        const int a = since(i) - FLIGHT;
        if (next >= 100) { while (W.burnt < W.landed) layBead(W.burnt++); break; }
        sprite(&next, BOARD_X + (W.peg[i] & 31) * PITCH, BOARD_Y + (W.peg[i] >> 5 & 31) * PITCH - (a >= 1 && a < 4), TILE_LANDED + a, W.peg[i] >> 10, 0);
    }
    for (i = W.landed; i < W.up; ++i) {
        const int a = since(i), ax = W.x[i] + 4, ay = 192 + HINGE + W.y[i] + 4;
        const int bx = BOARD_X + (W.peg[i] & 31) * PITCH + 2, by = BOARD_Y + (W.peg[i] >> 5 & 31) * PITCH + 2;
        const int x = ax + ((bx - ax) * flyAcross[a] >> 8), y = ay + ((by - ay) * flyUp[a] >> 8) - (flyArc[a] * (26 + (W.form[i] >> 4) * 20 / 15) >> 8);
        const int shape = a * 5 < FLIGHT * 4 ? ((a >> 1) + i) & 7 : TILE_OVER;
        if (y < 192 + 8) sprite(&next, x - 4, y - 4, shape, W.peg[i] >> 10, 0);
        else if (y > 192 + HINGE - 8 && lows < 80) { const Flying f = {x - 4, y - 4 - 192 - HINGE, shape, W.peg[i] >> 10}; low[lows++] = f; }
    }
    for (i = W.landed; i < W.up; ++i) {
        const int a = since(i), q = FLIGHT - a;
        if (a * 2 <= FLIGHT) break;
        sprite(&next, BOARD_X + (W.peg[i] & 31) * PITCH + q * 14 / FLIGHT, BOARD_Y + (W.peg[i] >> 5 & 31) * PITCH + q * 22 / FLIGHT, TILE_SHADOW, 0, 1);
    }
    for (i = next; i < 128; ++i) *((vu16 *)VRAM(0x07000000) + i * 4) = 0x0200;

    /* all laid: the iron goes over it from corner to corner; when it is time the picture crouches, and leaps */
    if (W.laidAt >= 0 && W.t > W.laidAt + 2) {
        const int past = W.t - W.laidAt - 2 - W.idle, age = W.stands ? least(past, SHINE) : past, at = least(age % AGAIN, SHINE);
        const int now = W.leapAt >= 0 ? most(at, W.melted) : at, was = now < W.melted ? 0 : W.melted;    /* none begins during the leap */
        if (now != was) for (i = 0; i < W.n; ++i) {
            const int m = melt(now, W.peg[i]);
            if (m != melt(was, W.peg[i])) seat(TOP, W.peg[i], ironSeat[shine(m, age >= AGAIN)], W.peg[i] >> 10 << 4);
        }
        W.melted = now;
        if (W.leapAt < 0 && W.t - W.laidAt >= REST && W.goal - W.t <= LEAP && W.goal - W.t >= 10) {      /* its shadow comes off the paper: black, blended */
            W.leapAt = W.t; W.leapFor = W.goal - W.t;
            for (i = 1; i < PAPER_LOW; ++i) *((vu16 *)VRAM(0x05000000) + i * 16) = 0;
            REG16(0x04000052) = 0x0F01; REG16(0x04000050) = 0x3D44;
        }
        if (W.leapAt >= 0) {
            d = least((W.t - W.leapAt) * LEAP / W.leapFor, LEAP);
            place(leapStep[d], leapDown[d]);
            if (d > LEAP - FADE) bothScreens(0x4000 | (d - (LEAP - FADE)) * 16 / FADE);
        }
    }

    if (W.stands == 2) {
        if (W.laidAt >= 0 && W.melted == SHINE) {
            standsNow();
            W.stands = 0; W.idle = W.t - W.laidAt - 2 - SHINE; W.after = 0; W.goal = W.t + W.leapt * W.pace / 16;
        } else if (W.leapAt >= 0 || (W.landed < W.n && ++W.waited > STANDS_WAIT)) { W.stands = 0; standsNot(); }
    }
    hop();
    while (W.still > W.called && W.t - (W.ground + W.fall[W.still - 1]) >= FALL + bounces(W.still - 1)) { heapBead(--W.still, 1); touch(W.x[W.still], W.y[W.still], 9); mark(W.heaped, W.x[W.still], W.y[W.still], 9); }
    lowerScreen(low, lows);
#ifdef WAIT_SHOW                        /* for measurements: what follows the present work, time and what is still expected, as dots */
    { const uint32_t pc = REG32(0x0B003DFC), v[6] = {0x8000 | W.after, W.t, W.goal - W.t, took, pc >> 16, pc & 0xFFFF}; int k, x, y;     /* and where the program was */
      for (k = 0; k < 6; ++k) for (i = 0; i < 16; ++i) for (y = 0; y < 4; ++y) for (x = 0; x < 2; ++x) LOW[(k * 5 + y) * 128 + i * 2 + x] = v[k] >> (15 - i) & 1 ? 0x0101 : 0;
      took = (REG16(0x04000006) + 263 - line) % 263; }                   /* lines a frame takes */
#endif
    { const uint32_t took = (REG16(0x0400010C) - from) & 0xFFFF; W.part[in].ticks += took; if (took > W.part[in].longest) W.part[in].longest = took; }
}

static void tell(void)
{
    static WaitTold o; int i; const uint32_t *w = (const uint32_t *)&o;
    for (i = 0; i < 4; ++i) o.code[i] = W.code[i];
    o.beads = W.n; o.setUp = W.setUp; o.laid = W.laidAt; o.leap = W.leapAt; o.over = W.overAt; o.now = W.t; o.number = o.spare[0] = o.spare[1] = 0; o.mark = WAIT_MAGIC;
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

static int start(const WaitBlock *b, void *scratch)
{
    uint8_t *const ic = (uint8_t *)scratch; Rgb c[16]; int i;
    const uint32_t own = waitSum(b->code, 8);
    uint32_t *const w = (uint32_t *)&W;
    REG8(0x04000245) = 0x80;                                   /* first: W lies over these tiles (waitscene.ld) */
    for (i = 0; i < 16; ++i) { int k; for (k = 0; k < 16; ++k) ((vu16 *)VRAM(0x06890000))[i * 16 + k] = spriteTiles[i][k >> 1] >> (k & 1) * 16; }   /* F */
    for (i = 0; i < (int)(sizeof W / 4); ++i) w[i] = 0;
    W.n = readIcon(b, ic);
    if (W.n < 40) return 0;                                    /* no icon to speak of */
    for (i = 0; i < 4; ++i) W.code[i] = b->code[i];
    W.overAt = 0xFFFF;
    REG16(0x0400010E) = 0; REG16(0x0400010C) = 0; REG16(0x0400010E) = 0x0083;
    W.rng = own | 1; W.still = W.n; W.laidAt = W.leapAt = -1; W.rate = 128; W.pace = 16;
    for (i = 0; i < 16; ++i) c[i] = rgbOf(b->palette[i]);

    W.paper = b->version == WAIT_PAPER;
    if (!W.paper) bothScreens(0x4010);
    REG8(0x04000240) = REG8(0x04000241) = REG8(0x04000248) = REG8(0x04000249) = 0x80;
    for (i = 0; i < 0x20000 / 4; ++i) { ((vu32 *)VRAM(0x06800000))[i] = 0; if (!(i & 511)) jobs(); }      /* A */
    for (i = 0; i < 0xC000 / 4; ++i) { ((vu32 *)VRAM(0x06820000))[i] = ((vu32 *)VRAM(0x06898000))[i] = PAPER_LOW * 0x01010101u; if (!(i & 511)) jobs(); }     /* B; H and I */
    REG8(0x04000240) = 0x81; REG8(0x04000245) = 0x82; REG8(0x04000248) = REG8(0x04000249) = 0x81;
    for (i = 0; i < 512; ++i) ((vu16 *)VRAM(0x07000000))[i] = i & 3 ? 0 : 0x0200;
    colours(c, choosePaper(ic, c, W.n, own >> 8));
    jobs();
    board();
    order(ic, c, own >> 4 & 3, (uint32_t *)scratch + 256);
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
