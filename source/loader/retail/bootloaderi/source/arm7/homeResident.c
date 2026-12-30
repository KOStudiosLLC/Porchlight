#ifdef HOME_RESIDENT_PROOF
#include "home_resident.h"

extern const uint8_t homeResidentPayloadStart[], homeResidentPayloadEnd[];
extern bool homeResidentReserved;

void homeResidentInstall(void) {
    if (!homeResidentReserved) return;
    volatile HomeResidentProof *p = (void *)HOME_RESIDENT_BASE;
    const uint32_t bytes = homeResidentPayloadEnd - homeResidentPayloadStart;
    if (bytes < 4 || bytes > 0xF00 || (bytes & 3)) return;
    /* ARM7's uncached writes precede ARM9 game startup/cache initialization. */
    volatile uint32_t *out = (void *)HOME_RESIDENT_BASE;
    for (uint32_t i = 0; i < HOME_RESIDENT_SIZE / 4; ++i)
        out[i] = HOME_RESIDENT_CANARY;
    volatile uint8_t *code = (void *)HOME_RESIDENT_ENTRY;
    for (uint32_t i = 0; i < bytes; ++i) code[i] = homeResidentPayloadStart[i];
    p->magic = 0;
    p->version = 1; p->bytes = sizeof(*p); p->arenaBytes = HOME_RESIDENT_SIZE;
    p->entry = HOME_RESIDENT_ENTRY; p->payloadBytes = bytes;
    p->payloadHash = homeResidentHash(code, bytes);
    p->stackBottom = HOME_RESIDENT_STACK_BOTTOM;
    p->stackTop = HOME_RESIDENT_STACK_TOP;
    p->status = HOME_RESIDENT_READY;
    p->entries = p->failures = p->lastSp = p->guardChecks = 0;
    p->stackLow = HOME_RESIDENT_STACK_TOP;
    p->magic = HOME_RESIDENT_MAGIC; /* Publish only a complete descriptor. */
}
#endif
