/* hsgSeal (home_guard.h) for an image that is still being read: the same guard, the same CRC-32, a block at a time behind
 * the reading. tools/seal_test.c compares the two. */
#ifndef WAIT_FOR_READING
#define WAIT_FOR_READING
#endif
static inline uint32_t sealBehind(HsvGuard *g, const uint32_t *image, uint32_t bytes, const volatile uint32_t *read, uint32_t *crc)
{
    typedef struct { uint32_t w[8]; } Eight;
    const uint32_t words = bytes / 4u;
    uint32_t c = 0xFFFFFFFFu, s = 0, b, i, k;
    for (i = 0; i < 256u; ++i) {
        uint32_t v = i;
        for (k = 0; k < 8u; ++k) v = (v & 1u) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
        crc[i] = v;
    }
    for (i = 0; i < 768u; ++i) crc[256u + i] = (crc[i] >> 8) ^ crc[crc[i] & 255u];
    for (i = 0; i < HSG_ROWS * HSG_BLOCK_WORDS / 8u; ++i) ((Eight *)g->parity)[i] = (Eight){{0}};
    for (b = 0; b * HSG_BLOCK_WORDS < words; ++b) {
        const uint32_t n = hsgWordsOf(bytes, b), until = (b * HSG_BLOCK_WORDS + n) * 4u; uint32_t there;
        const uint32_t *p = image + b * HSG_BLOCK_WORDS; Eight *q = (Eight *)g->parity[b % HSG_ROWS];
        do { WAIT_FOR_READING there = *read; } while (there < until);
        if (there == WAIT_NO_IMAGE) return 0;
        for (i = 0; i < n; i += 8u, p += 8, ++q) {
            const uint32_t m = n - i < 8u ? n - i : 8u;
            Eight a, x = *q;
            if (m == 8u) a = *(const Eight *)p;
            else for (k = 0; k < m; ++k) a.w[k] = p[k];
            for (k = 0; k < m; ++k) {
                const uint32_t w = a.w[k];
                x.w[k] ^= w;
                s = hsgAdd(s, w);
                if (b | (i + k) ^ 4u) c ^= w;
                c = crc[768u + (c & 255u)] ^ crc[512u + ((c >> 8) & 255u)] ^ crc[256u + ((c >> 16) & 255u)] ^ crc[c >> 24];
            }
            *q = x;
        }
        g->sum[b] = s;
    }
    return ~c;
}
