#pragma once
/* THE LAST HANDFUL. While Home gets ready before the game the player cannot draw, for more than a second. So the last beads leave
 * the lower screen just before, and Home lays them, one after another as they came, straight into the picture that stands
 * (block B, display mode 2); then the finished picture rests, and is ironed. What that needs lies behind the picture, in HAND.
 * Here for the player and Home both; nothing but the block. (Home has the same file: romsel_dsimenutheme/arm9/include/hand.h;
 * it works on a copy in its own cached memory and writes back what follows magic, HAND_SAYS bytes.) */
#include <stdint.h>
#define HAND_AT     0x06838000u         /* the last quarter of block B */
#define HAND_MAGIC  0x444E4148u         /* "HAND" */
#define HAND_AIR    112                 /* beads in the air, at most */
#define HAND_HOP    15                  /* from the hinge to the peg */
#define HAND_REST   18                  /* the finished picture is seen so long before the iron; less when they came late: */
#define HAND_LIVE   52                  /* Home draws at least so many pictures, and the iron is to be through by then */
#define HAND_SHINE  12
#define HAND_LEAP   11                  /* the shortest the player leaps after it (standsNow) */
typedef struct {
    uint32_t magic;
    uint16_t n, first, landed, melted;  /* beads; the first that was not laid; so many of all are laid; how far the iron is */
    int16_t  f, full;                   /* pictures since they came in; since the last one sat, -1 */
    uint16_t go;                        /* Home is nearly ready: now the iron may go over it, and nothing stands long after it */
    uint16_t air;                       /* so many are drawn into the picture now */
    uint16_t colour[256];               /* icon colour << 4 | shade */
    uint32_t fly[72][2];                /* the turned beads, a byte a pixel (tables.h) */
    uint8_t  seat[9][25];
    uint16_t peg[1012];
    uint16_t spot[HAND_AIR];            /* where they are drawn: line << 8 | column */
} Hand;
#define HAND_UNDER  ((volatile uint16_t *)(uintptr_t)(HAND_AT + 0x1000))       /* what was there, 40 words a bead; it stays in the block, too much for Home's own memory */
#define HAND_SAYS   16                  /* up to full */
#define HAND_KEEPS  ((uint32_t)(uintptr_t)&((Hand *)0)->spot)       /* what the player leaves there: all before spot */

/* Eight rows of what lies under a bead, there and back: whole words, a row in one go. The block charges for each beginning, hardly for what follows. */
typedef struct { uint32_t w[4]; } HandEven;
typedef struct { uint32_t w[5]; } HandOdd;
static inline void handKeep(uint32_t *to, int toStep, const uint32_t *from, int fromStep, int rows, int odd)
{
    if (odd) for (; rows > 0; --rows, to += toStep, from += fromStep) *(HandOdd *)to = *(const HandOdd *)from;
    else for (; rows > 0; --rows, to += toStep, from += fromStep) *(HandEven *)to = *(const HandEven *)from;
}
static inline uint32_t *handAt(volatile uint16_t *picture, int x, int y) { return (uint32_t *)(uintptr_t)(picture + y * 256 + (x & ~1)); }
static inline int handRows(int y) { return y > 184 ? 192 - y : 8; }       /* they come in over the lower edge; behind it lies HAND */
static inline void handSeat(volatile uint16_t *picture, const Hand *h, uint32_t peg, int melted, int more)
{
    volatile uint16_t *p = picture + (16 + (peg >> 5 & 31) * 5) * 256 + 48 + (peg & 31) * 5; const uint16_t *const c = h->colour + (peg >> 10 << 4); int x, y;
    const uint8_t *s = h->seat[melted];
    for (y = 0; y < 5; ++y, p += 251) for (x = 0; x < 5; ++x, ++s, ++p) { const int v = *s + more; *p = c[v > 15 ? 15 : v] | 0x8000; }
}
static inline void handBead(volatile uint16_t *picture, Hand *h, volatile uint16_t *under, int x, int y, int shape, uint32_t colour)
{
    const uint16_t *const c = h->colour + colour; const uint32_t *w = h->fly[shape * 8]; volatile uint16_t *p = picture + y * 256 + x; int b;
    if (h->air >= HAND_AIR || x < 0 || y < 0 || x > 248 || y > 191) return;
    handKeep((uint32_t *)(uintptr_t)under + h->air * 40, 5, handAt(picture, x, y), 128, handRows(y), x & 1);
    h->spot[h->air++] = y << 8 | x;
    for (b = handRows(y); b > 0; --b, p += 248) {
        int k;
        for (k = 0; k < 2; ++k, p += 4) {
            const uint32_t v = *w++;
            if (v & 15) p[0] = c[v & 15] | 0x8000;
            if (v >> 8 & 15) p[1] = c[v >> 8 & 15] | 0x8000;
            if (v >> 16 & 15) p[2] = c[v >> 16 & 15] | 0x8000;
            if (v >> 24 & 15) p[3] = c[v >> 24 & 15] | 0x8000;
        }
    }
}
/* The sound goes by this, a word a picture (the loader's beadsound: BS_WORD): so many beads lie, so many pictures until the last one does, one more each time. */
static inline uint32_t handWord(const Hand *h)
{
    const int total = h->n - h->first, over = total < 32 ? 8 : total < 104 ? total / 4 : 26, iron = HAND_SHINE - h->melted, live = HAND_LIVE - h->f,
        left = h->full >= 0 || total < 1 ? (live > iron ? live : iron) + HAND_LEAP : (total - 1) * over / total + HAND_HOP - h->f;     /* all lie: so long at least until the white */
    return h->landed | (uint32_t)(left < 0 ? 0 : left) << 10 | (uint32_t)(h->f & 1023) << 22;
}
/* One picture, in the blank. */
static inline void handStep(volatile uint16_t *picture, Hand *h, volatile uint16_t *under)
{
    const int total = h->n - h->first, over = total < 32 ? 8 : total < 104 ? total / 4 : 26; int i, q = h->air;
    while (q--) {                                              /* the last drawn first */
        const int x = h->spot[q] & 255, y = h->spot[q] >> 8;
        handKeep(handAt(picture, x, y), 128, (const uint32_t *)(uintptr_t)under + q * 40, 5, handRows(y), x & 1);
    }
    h->air = 0; ++h->f;
    if (h->full >= 0) ++h->full;
    for (i = h->first; i < h->n; ++i) {
        const int a = h->f - (i - h->first) * over / total; const uint32_t peg = h->peg[i]; const int x = 48 + (peg & 31) * 5 - 2, y = 16 + (peg >> 5 & 31) * 5 - 2;
        if (a <= 0) break;
        if (a >= HAND_HOP + 4) continue;
        if (a >= HAND_HOP) {                                   /* it sits; for a moment it shines */
            if (a == HAND_HOP) { handSeat(picture, h, peg, 0, 5); ++h->landed; }
            else if (a == HAND_HOP + 3) handSeat(picture, h, peg, 0, 0);
            continue;
        }
        { const int u = a * 256 / HAND_HOP, v = 256 - u, from = 104 + (i * 13 & 31), side = (i & 1 ? 30 : -30) + (i * 7 & 15) - 8 + x, above = y > 74 ? y - 74 : 0;       /* up through the hinge, over its place and down on it */
          handBead(picture, h, under, (from * v * v + 2 * side * u * v + x * u * u) >> 16, (200 * v * v + 2 * above * u * v + y * u * u) >> 16, a * 5 < HAND_HOP * 4 ? ((a >> 1) + i) & 7 : 8, peg >> 10 << 4); }
    }
    if (h->full < 0 && h->landed >= h->n) h->full = 0;
    if ((h->melted || (h->go && (h->full > HAND_REST || (h->full > 3 && h->f > HAND_LIVE - HAND_SHINE)))) && h->melted < HAND_SHINE) {       /* the iron, from corner to corner */
        const int was = h->melted, now = ++h->melted;
        for (i = 0; i < h->n; ++i) {
            const uint32_t peg = h->peg[i]; const int d = (peg & 31) + (peg >> 5 & 31); int a = (was * 96 / HAND_SHINE - d) / 4, b = (now * 96 / HAND_SHINE - d) / 4;
            a = a < 0 ? 0 : a > 8 ? 8 : a; b = b < 0 ? 0 : b > 8 ? 8 : b;
            if (a != b) handSeat(picture, h, peg, b, 0);
        }
    }
}
