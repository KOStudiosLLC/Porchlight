/*
 * home_guard.h - Home's image, checked and mended at every tap.
 *
 * The guest's image waits in the arena while the game plays. A DS game sees its 4 MiB of main memory repeated
 * up to 0x03000000 and may use a repeat's address; under the loader that address is memory of its own, and it can
 * be the image's (found 21 Dec 2026: a game's memory manager keeps the 12-byte record of a free block there, and
 * Home ran into it). The map of the game cannot be changed, so the image is looked at before it is used:
 *
 *   install (with the file's CRC)        the running sum at the end of each 4 KiB block, and 16 parity
 *                                        blocks: number k is the exclusive-or of the blocks k, k + 16, k + 32, ...
 *   tap (ARM9)      every sum again; a block that differs is worked out from its parity block and the others of
 *                   its row; the words that differ get Home's value, the game's own are kept
 *   end of visit    the game's words back: for the game that memory never changed
 *
 * One damaged block a row (so any stretch up to 64 KiB) can be mended, HSG_MAX_WORDS words in all; beyond that the
 * visit does not begin. Plain arithmetic on two pointers: tools/home_guard_test.c runs this code on the host.
 * No game is named or known here.
 */
#ifndef HOME_GUARD_H
#define HOME_GUARD_H

#include <stdint.h>

#define HSG_BLOCK_WORDS  1024u           /* 4 KiB */
#define HSG_ROWS         16u
#define HSG_MAX_BLOCKS   514u            /* 0x02800000 up to HSG_ADDRESS */
#define HSG_MAX_WORDS    32u

typedef struct HsvGuard {
    uint32_t sum[HSG_MAX_BLOCKS];        /* the sum of the image up to the end of each block (hsgSum) */
    uint32_t parity[HSG_ROWS][HSG_BLOCK_WORDS];
} HsvGuard;

typedef struct HsgWord { uint32_t index, game, home; } HsgWord;   /* index: the word's place in the image */

enum { HSG_NONE = 0,                     /* not looked at */
       HSG_WHOLE, HSG_MENDED, HSG_DAMAGED };

static inline uint32_t hsgBlocks(uint32_t bytes) { return (bytes + HSG_BLOCK_WORDS * 4u - 1u) / (HSG_BLOCK_WORDS * 4u); }
static inline uint32_t hsgWordsOf(uint32_t bytes, uint32_t block)
{
    const uint32_t left = bytes / 4u - block * HSG_BLOCK_WORDS;
    return left < HSG_BLOCK_WORDS ? left : HSG_BLOCK_WORDS;
}
/* small where it runs once a visit; the sum of a whole block, which is nearly all of a look, stays quick */
#if defined(__arm__) && defined(__GNUC__)
#ifdef HSG_THUMB                               /* (the supervisor: its room is short) */
#define HSG_ONCE  static __attribute__((unused, noinline, optimize("Os"), target("thumb")))
#else
#define HSG_ONCE  static __attribute__((unused, noinline, optimize("Os")))
#endif
#define HSG_QUICK static __attribute__((unused, noinline, optimize("O2")))
#else
#define HSG_ONCE  static inline
#define HSG_QUICK static inline
#endif
/* the order of the words counts too */
static inline uint32_t hsgAdd(uint32_t s, uint32_t w) { return ((s << 1) | (s >> 31)) + w; }
HSG_QUICK uint32_t hsgSum(uint32_t s, const volatile uint32_t *p, uint32_t words)
{
    for (; words >= 8u; words -= 8u, p += 8) {
        s = hsgAdd(s, p[0]); s = hsgAdd(s, p[1]); s = hsgAdd(s, p[2]); s = hsgAdd(s, p[3]);
        s = hsgAdd(s, p[4]); s = hsgAdd(s, p[5]); s = hsgAdd(s, p[6]); s = hsgAdd(s, p[7]);
    }
    for (; words; --words) s = hsgAdd(s, *p++);
    return s;
}

/* The image: a whole number of words, at most HSG_MAX_BLOCKS long. One pass works out its guard and its CRC-32, for
 * which its own word (number 4, in the header) counts as 0; the caller drops the guard with the image when the CRC does
 * not hold. crc: 1024 words of scratch. Eight words at a time: where this runs, at a game's start, nothing is cached. */
static inline uint32_t hsgSeal(HsvGuard *g, const uint32_t *image, uint32_t bytes, uint32_t *crc)
{
    typedef struct { uint32_t w[8]; } Eight;
    const uint32_t words = bytes / 4u;
    uint32_t c = 0xFFFFFFFFu, s = 0, i, k;
    for (i = 0; i < 256u; ++i) {
        uint32_t v = i;
        for (k = 0; k < 8u; ++k) v = (v & 1u) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
        crc[i] = v;
    }
    for (i = 0; i < 768u; ++i) crc[256u + i] = (crc[i] >> 8) ^ crc[crc[i] & 255u];
    for (i = 0; i < HSG_ROWS; ++i) for (k = 0; k < HSG_BLOCK_WORDS; ++k) g->parity[i][k] = 0;
    for (i = 0; i < words; ) {
        uint32_t *q = &g->parity[i / HSG_BLOCK_WORDS % HSG_ROWS][i % HSG_BLOCK_WORDS];
        const uint32_t n = words - i < 8u ? words - i : 8u;
        Eight a, p = *(const Eight *)q;                        /* the table is a whole number of eights */
        if (n == 8u) a = *(const Eight *)(image + i);
        else for (k = 0; k < n; ++k) a.w[k] = image[i + k];
        for (k = 0; k < n; ++k) {
            const uint32_t w = a.w[k];
            p.w[k] ^= w;
            s = hsgAdd(s, w);
            if (i + k != 4u) c ^= w;
            c = crc[768u + (c & 255u)] ^ crc[512u + ((c >> 8) & 255u)] ^ crc[256u + ((c >> 16) & 255u)] ^ crc[c >> 24];
        }
        *(Eight *)q = p;
        i += n;
        if (!(i % HSG_BLOCK_WORDS) || i == words) g->sum[(i - 1u) / HSG_BLOCK_WORDS] = s;
    }
    return ~c;
}

/* Is this one block as it was installed? (The look in small pieces, while the screens' work waits for a frame; one
 * that is not sends the caller to hsgMend, which looks at everything again.) */
static inline uint32_t hsgBefore(const volatile HsvGuard *g, uint32_t b) { return b ? g->sum[b - 1u] : 0; }
static inline int hsgBlockWhole(const volatile HsvGuard *g, const volatile uint32_t *image, uint32_t bytes, uint32_t b)
{
    return hsgSum(hsgBefore(g, b), image + b * HSG_BLOCK_WORDS, hsgWordsOf(bytes, b)) == g->sum[b];
}

/* Looks at the whole image and mends it. Nothing is written unless all of it can be mended (HSG_MENDED).
 * poll is called often (every 4 KiB looked at, every 128 bytes worked out). */
HSG_ONCE uint32_t hsgMend(const volatile HsvGuard *g, volatile uint32_t *image, uint32_t bytes,
                               HsgWord *out, uint32_t *count, void (*poll)(void *), void *ctx)
{
    uint32_t n = 0, rows = 0;
    *count = 0;
    const uint32_t blocks = hsgBlocks(bytes);
    for (uint32_t b = 0; b < blocks; ++b) {
        const uint32_t words = hsgWordsOf(bytes, b), row = b % HSG_ROWS, before = hsgBefore(g, b), had = n;
        poll(ctx);
        if (hsgBlockWhole(g, image, bytes, b)) continue;
        if (rows & (1u << row)) return HSG_DAMAGED;            /* a second one in its row: equal changes would hide each other */
        rows |= 1u << row;
        uint32_t s = before;
        for (uint32_t i = 0; i < words; ++i) {
            uint32_t w = g->parity[row][i];
            if (!(i & 31u)) poll(ctx);
            for (uint32_t o = row; o < blocks; o += HSG_ROWS)
                if (o != b && i < hsgWordsOf(bytes, o)) w ^= image[o * HSG_BLOCK_WORDS + i];
            s = hsgAdd(s, w);
            const uint32_t at = b * HSG_BLOCK_WORDS + i, now = image[at];
            if (now == w) continue;
            if (n == HSG_MAX_WORDS) return HSG_DAMAGED;
            out[n].index = at;
            out[n].game = now;
            out[n++].home = w;
        }
        if (n == had) continue;                                /* its row says it is whole: a sum was hit, not the image */
        if (s != g->sum[b]) return HSG_DAMAGED;                /* its row or a sum is hit too */
    }
    if (!n) return HSG_WHOLE;
    for (uint32_t i = 0; i < n; ++i) image[out[i].index] = out[i].home;
    *count = n;
    return HSG_MENDED;
}

#endif /* HOME_GUARD_H */
