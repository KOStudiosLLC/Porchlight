#ifndef HOME_RESIDENT_H
#define HOME_RESIDENT_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Opt-in memory-ownership probe. This is not the Home presentation ABI. */
#define HOME_RESIDENT_BASE 0x02800000u
#define HOME_RESIDENT_SIZE 0x00300000u
#define HOME_RESIDENT_ENTRY (HOME_RESIDENT_BASE + 0x100u)
#define HOME_RESIDENT_GUARDS (HOME_RESIDENT_BASE + 0x1000u)
#define HOME_RESIDENT_STACK_BOTTOM (HOME_RESIDENT_BASE + 0x2FC000u)
#define HOME_RESIDENT_STACK_TOP (HOME_RESIDENT_BASE + 0x2FF000u)
#define HOME_RESIDENT_MAGIC 0x31505248u /* HRP1 */
#define HOME_RESIDENT_CANARY 0xA55AA55Au

typedef struct {
    uint32_t magic, version, bytes, arenaBytes;
    uint32_t entry, payloadBytes, payloadHash, stackBottom, stackTop;
    uint32_t status, entries, failures, lastSp, stackLow, guardChecks;
} HomeResidentProof;

enum { HOME_RESIDENT_READY = 1, HOME_RESIDENT_RETURNED = 2,
       HOME_RESIDENT_BAD_CODE = 3, HOME_RESIDENT_BAD_GUARD = 4,
       HOME_RESIDENT_BAD_RETURN = 5 };

/* Retail DSi main RAM mirrors at both CPU aliases. Fail closed on wrapping
 * intervals; split boundary-crossing ranges so an alias never hides a hit. */
static inline bool homeResidentIntersects(uint32_t address, uint32_t size) {
    if (!size) return false;
    if (size > UINT32_MAX - address) return true;
    const uint32_t aliases[] = {0x02000000u, 0x0C000000u};
    for (unsigned i = 0; i < 2; ++i) {
        uint32_t lo = aliases[i] + 0x800000u;
        uint32_t hi = lo + HOME_RESIDENT_SIZE;
        if (address < hi && address + size > lo) return true;
    }
    return false;
}

static inline uint32_t homeResidentHash(const volatile uint8_t *p, uint32_t n) {
    uint32_t hash = 2166136261u;
    while (n--) hash = (hash ^ *p++) * 16777619u;
    return hash;
}

static inline bool homeResidentDescriptorValid(const volatile HomeResidentProof *p) {
    return p->magic == HOME_RESIDENT_MAGIC && p->version == 1 &&
        p->bytes == sizeof(*p) && p->arenaBytes == HOME_RESIDENT_SIZE &&
        p->entry == HOME_RESIDENT_ENTRY && p->payloadBytes >= 4 &&
        p->payloadBytes <= 0xF00 && !(p->payloadBytes & 3) &&
        p->stackBottom == HOME_RESIDENT_STACK_BOTTOM &&
        p->stackTop == HOME_RESIDENT_STACK_TOP;
}

#endif
