/* Host test of retail/common/include/home_guard.h (built and mutated by home_guard_test.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "home_guard.h"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); bad = 1; } } while (0)
static uint32_t whole[HSG_MAX_BLOCKS * HSG_BLOCK_WORDS], img[HSG_MAX_BLOCKS * HSG_BLOCK_WORDS], hit[HSG_MAX_BLOCKS * HSG_BLOCK_WORDS];
static HsvGuard g;
static HsgWord out[HSG_MAX_WORDS];
static unsigned polls;
static void poll(void *ctx) { ++*(unsigned *)ctx; }
static uint32_t rnd(void) { static uint32_t s = 0x2A5F1D37u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
static uint32_t scratch[1024];
static uint32_t crc(const uint32_t *image, uint32_t bytes)      /* bit by bit, the image's own CRC word as 0 */
{
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < bytes; ++i) {
        c ^= i / 4u == 4u ? 0u : ((const uint8_t *)image)[i];
        for (int b = 0; b < 8; ++b) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}
/* the image with `n` words from word `at` on overwritten; want: the answer */
static void run(const char *name, uint32_t bytes, uint32_t want, uint32_t wantWords)
{
    uint32_t n = 99;
    memcpy(hit, img, bytes);
    const uint32_t r = hsgMend(&g, img, bytes, out, &n, poll, &polls);
    CHECK(r == want, "%s: answer %u, wanted %u", name, r, want);
    if (r == HSG_MENDED) {
        CHECK(n == wantWords, "%s: %u words, wanted %u", name, n, wantWords);
        CHECK(!memcmp(img, whole, bytes), "%s: the mended image is not Home's", name);
        for (uint32_t i = 0; i < n; ++i) img[out[i].index] = out[i].game;
    }
    CHECK(!memcmp(img, hit, bytes), "%s: the game's bytes are not as they were", name);
    memcpy(img, whole, bytes);
}
int main(void)
{
    static const uint32_t sizes[] = { 1343040u, 4u, 4096u, 4100u, 65536u, 65540u, HSG_MAX_BLOCKS * 4096u };
    for (unsigned z = 0; z < sizeof sizes / sizeof sizes[0]; ++z) {
        const uint32_t bytes = sizes[z], words = bytes / 4u;
        for (uint32_t i = 0; i < words; ++i) whole[i] = (i & 63u) < 8u && i != 4u ? 0u : rnd();
        memcpy(img, whole, bytes);
        memset(&g, 0xA5, sizeof g); CHECK(hsgSeal(&g, img, bytes, scratch) == crc(img, bytes), "%u bytes: the CRC", bytes);
        run("whole", bytes, HSG_WHOLE, 0);
        img[words - 1] ^= 1u; run("last word", bytes, HSG_MENDED, 1);
        img[0] = ~img[0]; run("first word", bytes, HSG_MENDED, 1);
        if (words < sizeof img / 4u) { img[words] ^= 1u; run("the word after the image", bytes, HSG_WHOLE, 0); img[words] ^= 1u; }
        if (words > 0x9BDC0u / 4u + 3u) {                      /* the case that was found: three words at 0x0289BDC0 */
            const uint32_t a = 0x9BDC0u / 4u; img[a] = 0x022BA780u; img[a + 1] = 0; img[a + 2] = 0x7ED20u;
            run("the record that was found", bytes, HSG_MENDED, 3);
            const uint32_t t = img[a]; img[a] = img[a + 1]; img[a + 1] = t; run("two words exchanged", bytes, HSG_MENDED, 2);
            for (uint32_t i = 0; i < 32u; ++i) img[1024u * 5u - 16u + i] ^= 0x80000000u; run("32 words over a block's edge", bytes, HSG_MENDED, 32);
            for (uint32_t i = 0; i < 33u; ++i) img[7000u + i] ^= 1u; run("33 words", bytes, HSG_DAMAGED, 0);
            img[100] ^= 4u; img[100 + 16u * 1024u] ^= 4u; run("two blocks of one row, the same bit", bytes, HSG_DAMAGED, 0);
            img[100] ^= 4u; img[200 + 32u * 1024u] ^= 8u; run("two blocks of one row", bytes, HSG_DAMAGED, 0);
            for (uint32_t k = 0; k < 16u; ++k) img[k * 1024u + 3u * k] ^= 1u << k; run("sixteen rows at once", bytes, HSG_MENDED, 16);
            const uint32_t p = g.parity[2][5]; g.parity[2][5] ^= 1u; run("parity hit, image whole", bytes, HSG_WHOLE, 0);
            img[2u * 1024u + 9u] ^= 2u; run("parity hit in the row that is needed", bytes, HSG_DAMAGED, 0); g.parity[2][5] = p;
            const uint32_t s = g.sum[7]; g.sum[7] ^= 1u; run("a sum hit, image whole", bytes, HSG_WHOLE, 0);
            img[7u * 1024u + 9u] ^= 2u; run("a sum hit and its block", bytes, HSG_DAMAGED, 0);
            img[9u * 1024u + 9u] ^= 2u; run("a sum hit and another block", bytes, HSG_MENDED, 1); g.sum[7] = s;
        }
        for (int k = 0; k < 40; ++k) {                         /* anywhere, one to eight words */
            const uint32_t c = 1u + rnd() % 8u, a = rnd() % words; uint32_t d = 0;
            for (uint32_t i = 0; i < c && a + i < words; ++i) { const uint32_t v = rnd() | 1u; if (img[a + i] != v) { img[a + i] = v; ++d; } }
            run("anywhere", bytes, d ? HSG_MENDED : HSG_WHOLE, d);
        }
    }
    CHECK(polls > 1000u, "poll was hardly called");
    if (!bad) printf("PASS home_guard\n");
    return bad;
}
