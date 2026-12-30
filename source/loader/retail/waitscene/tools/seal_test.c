/* seal_test: sealBehind against hsgSeal, on images of many lengths that arrive piece by piece. cc -I../../common/include seal_test.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../common/include/home_guard.h"
#include "../waitscene.h"
static uint32_t image[HSG_MAX_BLOCKS * HSG_BLOCK_WORDS], shown[HSG_MAX_BLOCKS * HSG_BLOCK_WORDS], total, stopAt; static volatile uint32_t there;
static void arrive(void)
{
    uint32_t n = rand() % 70000u & ~3u;
    if (rand() & 1) return;                                    /* nothing new this time */
    if (there >= stopAt) { there = WAIT_NO_IMAGE; return; }
    if (n > total - there) n = total - there;
    memcpy((char *)shown + there, (char *)image + there, n); there += n;
}
#define WAIT_FOR_READING arrive();
#include "../source/seal.h"
static HsvGuard a, b; static uint32_t crc[1024];
int main(void)
{
    int round;
    for (round = 0; round < 400; ++round) {
        uint32_t i, x, y;
        total = round < 40 ? 4u * (round + 1) : (rand() % (round & 1 ? 2000u : 520000u) + 5u) * 4u; stopAt = 0xFFFFFFF0u;
        for (i = 0; i < total / 4u; ++i) image[i] = (uint32_t)rand() * 2654435761u ^ rand();
        memset(shown, 0xEE, sizeof shown); memset(&a, 1, sizeof a); memset(&b, 1, sizeof b); there = 0;
        x = hsgSeal(&a, image, total, crc); y = sealBehind(&b, shown, total, &there, crc);
        if (x != y || memcmp(&a, &b, sizeof a)) { printf("FAIL at %u bytes: %08x %08x\n", total, x, y); return 1; }
    }
    total = 500000; there = 0; stopAt = 100000; sealBehind(&b, shown, total, &there, crc);
    if (there != WAIT_NO_IMAGE) return 1;
    printf("PASS: 400 images, the same guard and sum; one given up\n"); return 0;
}
