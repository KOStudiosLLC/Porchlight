/* Proposed diagnostic-only installer helper. Not compiled or integrated.
 * Bounded adaptation of retail/arm9/source/lzss.c LZ77_Decompress.
 * Caller supplies fixed HSV_BASE; src/dst must not overlap.
 */
#ifndef HOME_LZ10_BOUNDED_H
#define HOME_LZ10_BOUNDED_H
#include <stdbool.h>
#include <stdint.h>
static bool homeLz10Bounded(const uint8_t *s, uint32_t n,
    volatile uint8_t *d, uint32_t expected, uint32_t capacity)
{
    if (n < 4u || s[0] != 0x10u || !expected || expected > capacity) return false;
    const uint32_t declared = (uint32_t)s[1] | ((uint32_t)s[2] << 8) |
        ((uint32_t)s[3] << 16);
    if (declared != expected) return false;
    uint32_t ip = 4u, op = 0;
    while (op < expected) {
        if (ip == n) return false;
        const uint8_t flags = s[ip++];
        for (uint32_t mask = 0x80u; mask && op < expected; mask >>= 1) {
            if (!(flags & mask)) {
                if (ip == n) return false;
                d[op++] = s[ip++];
            } else {
                if (n - ip < 2u) return false;
                const uint32_t a = s[ip++], b = s[ip++];
                const uint32_t distance = ((a & 15u) << 8) + b + 1u;
                uint32_t length = (a >> 4) + 3u;
                if (distance > op || length > expected - op) return false;
                while (length--) { d[op] = d[op - distance]; ++op; }
            }
        }
    }
    /* The existing compressor pads to a word boundary. No hidden stream. */
    return n - ip <= 3u;
}
#endif
