#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../../retail/bootloaderi/source/arm7/home_lz10_bounded.h"

static unsigned checks;
static void check(const uint8_t *src, unsigned n, unsigned expected, unsigned capacity,
                  int valid, const uint8_t *want) {
    uint8_t *buf = malloc(capacity + 32u);
    if (!buf) exit(2);
    memset(buf, 0xA5, capacity + 32u);
    const int got = homeLz10Bounded(src, n, buf + 16, expected, capacity);
    if (got != valid || (valid && memcmp(buf + 16, want, expected)) ||
        memcmp(buf, (uint8_t[16]){[0 ... 15] = 0xA5}, 16) ||
        memcmp(buf + 16 + capacity, (uint8_t[16]){[0 ... 15] = 0xA5}, 16)) {
        fprintf(stderr, "LZ10 case %u failed\n", checks);
        exit(1);
    }
    ++checks;
    free(buf);
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    FILE *f = fopen(argv[1], "rb"), *g = fopen(argv[2], "rb");
    if (!f || !g) return 2;
    fseek(f, 0, SEEK_END); long rawBytes = ftell(f); rewind(f);
    fseek(g, 0, SEEK_END); long packedBytes = ftell(g); rewind(g);
    if (rawBytes < 1 || packedBytes < 1) return 2;
    uint8_t *raw = malloc(rawBytes), *packed = malloc(packedBytes);
    if (!raw || !packed || fread(raw, 1, rawBytes, f) != (size_t)rawBytes ||
        fread(packed, 1, packedBytes, g) != (size_t)packedBytes) return 2;
    fclose(f); fclose(g);
    check(packed, packedBytes, rawBytes, rawBytes, 1, raw);
    const uint8_t one[] = {0x10,1,0,0,0,'Z'};
    const uint8_t overlap[] = {0x10,6,0,0,0x40,'A',0x20,0};
    const uint8_t six[] = {'A','A','A','A','A','A'};
    check(one, sizeof(one), 1, 1, 1, (const uint8_t *)"Z");
    check(overlap, sizeof(overlap), 6, 6, 1, six);
    uint8_t bad[16]; memcpy(bad, one, sizeof(one)); bad[0] = 0; check(bad, 6, 1, 1, 0, 0);
    for (unsigned n = 0; n < 6; ++n) check(one, n, 1, 1, 0, 0);
    check(overlap, 7, 6, 6, 0, 0); /* second token byte */
    check(overlap, 6, 6, 6, 0, 0); /* first token byte */
    const uint8_t before[] = {0x10,3,0,0,0x80,0,0};
    check(before, sizeof(before), 3, 3, 0, 0);
    check(overlap, sizeof(overlap), 5, 6, 0, 0); /* header disagrees */
    uint8_t crossing[sizeof(overlap)]; memcpy(crossing, overlap, sizeof(overlap));
    crossing[1] = 5; check(crossing, sizeof(crossing), 5, 6, 0, 0);
    check(one, sizeof(one), 1, 0, 0, 0);
    uint8_t padded[] = {0x10,1,0,0,0,'Z',0,0,0,0};
    check(padded, sizeof(padded), 1, 1, 0, 0);
    printf("home_lz10_bounded: %u exact and negative cases PASS; raw=%ld packed=%ld\n",
           checks, rawBytes, packedBytes);
    free(raw); free(packed);
    return 0;
}
