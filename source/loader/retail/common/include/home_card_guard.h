/* While a game waits, may this sector of the card be written with these bytes? Asked of the list the loader made before the
 * game started (home_protect_builder.h): its file, its save, what is kept for it, and Home's own files. Their sectors are
 * nobody's, and their links in every copy of the table stay as they are; all else on the volume may change. */
#ifndef HOME_CARD_GUARD_H
#define HOME_CARD_GUARD_H
#include "home_protection.h"

/* One loop for all of it, and the runs one after the other: the game's part of the loader is full to the last hundred bytes, and a
 * list of 2048 runs read through is a millisecond. They lie in order, none over another. */
static inline int hcgMayWrite(const HsvProtect *p, uint32_t sector, const uint8_t *data) {
    const uint32_t wide = p->entryBytes == 4u, bits = wide ? 28u : 16u;
    uint32_t first, end, copies = p->numFats;
    if (p->magic != HSV_PROTECT_MAGIC || !p->runCount || p->runCount > HSV_PROTECT_MAX_RUNS) return 0;
    if (sector >= p->dataStart) {
        first = sector - p->dataStart;
        for (end = p->secPerClus; end > 1u; end >>= 1) first >>= 1;
        if (first >= p->clusters) return 0;
        first += 2u; end = first + 1u; data = 0;                              /* of a cluster that is taken nothing at all */
    } else {
        if (sector < p->fatStart) return p->fsInfo && sector == p->fsInfo;   /* the count of what is free; never what the volume is */
        for (sector -= p->fatStart; copies && sector >= p->fatSectors; --copies) sector -= p->fatSectors;
        if (!copies) return 1;                                               /* the old kind's first folder */
        first = sector << (wide ? 7 : 8); end = first + (wide ? 128u : 256u);
    }
    for (const HsvRun *r = p->runs, *last = r + p->runCount; r < last; ++r)
        for (uint32_t c = r->first > first ? r->first : first, stop = r->first + r->count; c < stop && c < end; ++c) {
            uint32_t is, was = c + 1u < stop ? c + 1u : r->next;
            if (!data) return 0;
            is = ((const uint16_t *)data)[(c - first) << (wide ? 1 : 0)];
            if (wide) is |= (uint32_t)(((const uint16_t *)data)[((c - first) << 1) + 1u] & 0xFFFu) << 16;
            if (was == HSV_PROTECT_END ? !((is + 8u) >> bits) : is != was) return 0;
        }
    return 1;
}
#endif
