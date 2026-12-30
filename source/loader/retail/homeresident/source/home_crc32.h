#ifndef SUSPEND_HOME_CRC32_H
#define SUSPEND_HOME_CRC32_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CRC-32 as the theme package and the catalogue define it (IEEE 802.3, reflected,
 * polynomial 0xEDB88320). Both functions work on the running register: no initial
 * or final complement is applied here, exactly like the bit-at-a-time loops they
 * replace. The usual CRC-32 of p[0..n) is
 *     home_crc32_update(0xFFFFFFFF, p, n) ^ 0xFFFFFFFF.
 *
 * Every Home entry checks about 480 KiB of resident data with this while the game
 * is suspended, so it is the hot loop of the entry. It allocates nothing, reads
 * only [bytes, bytes + length) and the two constant tables, and accepts any
 * alignment. */
uint32_t home_crc32_update(uint32_t crc, const uint8_t *bytes, uint32_t length);

/* Joining two runs without reading any byte again.
 *
 * `before` is the register after some bytes A (started from anything). `fresh` is
 * the register a run started from 0xFFFFFFFF ends in after the `length` bytes B.
 * The result is the register after A followed by B: the same value, for every
 * input, as home_crc32_update(before, B, length). CRC-32 is linear over GF(2), so
 * this is an identity, not an approximation (proof in home_crc32.c). */
uint32_t home_crc32_append(uint32_t before, uint32_t fresh, uint32_t length);

/* Exposed so the host proof can check every entry against the definition. */
extern const uint32_t home_crc32_table[256];
extern const uint32_t home_crc32_x2n[32];

#ifdef __cplusplus
}
#endif

#endif
