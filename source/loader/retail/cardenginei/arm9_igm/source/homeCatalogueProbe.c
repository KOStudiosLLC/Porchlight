#if defined(HOME_CATALOGUE_PROBE) && HOME_CATALOGUE_PROBE && !defined(B4DS)
#if !defined(HOME_CATALOGUE_IO) || !HOME_CATALOGUE_IO || defined(SUSPEND_HOME_EXPERIMENT)
#error Catalogue proof requires HOME_CATALOGUE_IO=1 and HOME_EXPERIMENT=0
#endif
#include <nds/ndstypes.h>
#include <nds/bios.h>
#include "homeCatalogueClient.h"
#include "home_catalogue_io.h"
#include "locations.h"
void DC_FlushRange(const void *, u32);
void DC_InvalidateRange(const void *, u32);
typedef struct {
    uint32_t magic, entries, checks, failures, fileBytes;
    uint32_t offsets[4], hashes[4], counts[4], statuses[4];
} CatalogueProbe;
/* Engineering evidence only, persisted by the existing IGM swap. This occupies
 * HomeData while the old UI experiment is disabled, not the game's memory. */
void homeCatalogueProbe(void) {
    volatile CatalogueProbe *t = (void *)(INGAME_MENU_LOCATION + HOME_DATA_OFFSET);
    const volatile HomeCatalogueIo *io = (void *)(INGAME_MENU_LOCATION + HOME_CATALOGUE_IO_OFFSET);
    uint8_t buffer[128];
    if (t->magic != 0x31504348u) {
        volatile uint32_t *words = (void *)t;
        for (unsigned i = 0; i < sizeof(*t) / 4; ++i) words[i] = 0;
        t->magic = 0x31504348u; /* HCP1 */
    }
    ++t->entries;
    t->fileBytes = io->fileBytes;
    const uint32_t offsets[4] = {0, 64, io->fileBytes > 16 ? io->fileBytes-16 : 0, io->fileBytes};
    for (unsigned sample = 0; sample < 4; ++sample) {
        const uint16_t length = sample == 0 ? 64 : 128;
        uint16_t count = 0;
        if (!homeCatalogueReadStart(offsets[sample], length)) { ++t->failures; break; }
        int status;
        do {
            status = homeCatalogueReadPoll(buffer, sizeof(buffer), &count);
            if (status == HOME_CATALOGUE_PENDING) swiDelay(100);
        } while (status == HOME_CATALOGUE_PENDING);
        uint32_t hash = 2166136261u;
        for (uint16_t i = 0; i < count; ++i) hash = (hash ^ buffer[i]) * 16777619u;
        t->offsets[sample] = offsets[sample];
        t->hashes[sample] = hash;
        t->counts[sample] = count;
        t->statuses[sample] = status;
        ++t->checks;
        const uint32_t remaining = offsets[sample] <= t->fileBytes ? t->fileBytes - offsets[sample] : 0;
        const int expected = !t->fileBytes ? HOME_CATALOGUE_IO_UNAVAILABLE :
            (remaining < length ? HOME_CATALOGUE_IO_EOF : HOME_CATALOGUE_IO_OK);
        const uint16_t expectedCount = remaining < length ? remaining : length;
        if (status != expected || count != expectedCount) ++t->failures;
    }
    DC_FlushRange((void *)t, sizeof(*t));
}
#endif
