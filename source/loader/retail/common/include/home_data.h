#ifndef HOME_DATA_H
#define HOME_DATA_H
#include <stdint.h>

/* Normal DSi IGM only. The linker owns the first 39 KiB (including stacks),
 * while loadInGameMenu/unloadInGameMenu preserve the full 40 KiB image.
 * This versioned loader metadata lives in that image's final KiB. It never
 * changes IgmText, entry offsets, mailbox words, or B4DS layouts. */
#define HOME_DATA_OFFSET (39u * 1024u)
#define HOME_DATA_MAGIC 0x314D4F48u /* HOM1 */
#define HOME_DATA_VERSION 2u
#define HOME_ASSETS_POINTER_OFFSET 0xF5Eu
typedef struct HomeData {
    uint32_t magic;
    uint16_t version;
    uint16_t bytes;
    char title[128];
    /* Engineering trace, persisted by the existing IGM image swap only.
     * No file IO is added to the input loop. */
    uint32_t inputFrames;
    uint32_t inputEvents;
    struct { uint32_t frame; uint16_t held, pressed; } input[16];
    /* Exact identities for the preloaded carousel. Empty means unavailable;
     * a long path is omitted rather than silently truncated. */
    char paths[3][192];
    uint16_t drawMaxScanlines, drawOverruns, renderFailures, reserved;
} HomeData;
#endif
