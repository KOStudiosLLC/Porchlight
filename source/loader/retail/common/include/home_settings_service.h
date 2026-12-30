#ifndef HOME_SETTINGS_SERVICE_H
#define HOME_SETTINGS_SERVICE_H
#include "home_settings_map.h"
#include "homeSettingsRecord.h"

typedef struct HgsRecordIo {
    void *context;
    int (*read)(void *, uint32_t, uint8_t *);
    int (*write)(void *, uint32_t, const uint8_t *);
    int (*ready)(void *);
} HgsRecordIo;
typedef struct HgsRecordWork {
    uint32_t enabled, uncertain;
    uint8_t candidate[512], previous[2][512], check[512];
} HgsRecordWork;
#define HSV_SETTINGS_WORK_ADDR ((HSV_SETTINGS_MAP_ADDR + sizeof(HsvSettingsMap) + 31u) & ~31u)
HGA_STATIC_ASSERT(HSV_SETTINGS_WORK_ADDR + sizeof(HgsRecordWork) <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES, "settings work fits arena");

/* This cold path shares the fixed 61 KiB card-engine region. Keep the
 * validation/transaction routines out of the hot serve loop and emit one
 * compact copy; do not enlarge the region or move paused-game state. */
#if defined(__GNUC__) && !defined(__clang__)
#define HGS_COMPACT __attribute__((noinline, optimize("Os")))
#else
#define HGS_COMPACT __attribute__((noinline))
#endif
static inline int hgsSame(const uint8_t *a, const uint8_t *b) {
    for (unsigned i = 0; i < 512; ++i) if (a[i] != b[i]) return 0;
    return 1;
}
/* Only a complete admitted options record can reach a mapped data sector.
 * Neither a guest LBA nor a filesystem metadata write is accepted here.
 * The candidate and all IO buffers must belong to the ARM7 arena, not the
 * guest: validation and the bytes actually written are the same snapshot. */
static HGS_COMPACT uint32_t hgsCommitRecord(const HsvSettingsMap *map, uint32_t slot,
                                      HgsRecordWork *w, const HgsRecordIo *io) {
    if (!w->enabled || map->magic != HGS_MAP_MAGIC || map->crc != hgsMapCrc(map))
        return HGA_SD_WRITES_OFF;
    if (slot >= HGS_STORE_SLOTS || !hgsRecordValid(w->candidate)) return HGA_SD_BAD_REQUEST;
    if (!io->ready(io->context)) return HGS_SD_UNCERTAIN;
    for (unsigned bank = 0; bank < 2; ++bank)
        if (!io->read(io->context, map->sectors[slot * 2 + bank], w->previous[bank])) return HGS_SD_UNCERTAIN;
    const int old = hgsRecordChoose(w->previous[0], w->previous[1]);
    if (old == -2) return HGS_SD_CONFLICT;
    if (old >= 0 && !hgsRecordKeyEq(w->previous[old], (const char *)w->candidate + 16)) return HGS_SD_CONFLICT;
    const uint32_t generation = old < 0 ? 1u : hgsRecordGeneration(w->previous[old]) + 1u;
    if (hgsRecordGeneration(w->candidate) != generation) return HGS_SD_CONFLICT;
    const unsigned bank = old < 0 ? 0u : 1u - (unsigned)old;
    const uint32_t sector = map->sectors[slot * 2 + bank];
    /* A write error can mean the reply was lost after the data arrived.
     * Resolve that only with card-ready plus a direct device readback. If
     * either is unavailable the UI must say unconfirmed, never saved. The
     * previous bank is never modified, including on this uncertain path. */
    const int wrote = io->write(io->context, sector, w->candidate);
    if (!io->ready(io->context)) return HGS_SD_UNCERTAIN;
    if (!io->read(io->context, sector, w->check)) return HGS_SD_UNCERTAIN;
    if (!hgsSame(w->candidate, w->check)) return HGA_SD_IO_ERROR;
    (void)wrote; /* exact readback and ready resolve a lost write acknowledgement */
    return HGA_SD_OK;
}
#undef HGS_COMPACT
#endif
