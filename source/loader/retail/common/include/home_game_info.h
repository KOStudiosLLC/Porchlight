#ifndef HOME_GAME_INFO_H
#define HOME_GAME_INFO_H
#include <stddef.h>
#include "homeGuestAbi.h"

/* Preserve the menu's exact spelling. An absent, truncated or non-SD path
 * cannot identify a resumable selection; never publish a partial identity. */
static inline int homeGamePathCopy(volatile char *dst, size_t capacity, const char *src) {
    size_t n = 0;
    for (size_t i = 0; i < capacity; ++i) dst[i] = 0;
    if (!src) return 0;
    while (n < capacity && src[n]) ++n;
    if (n < 5 || n == capacity || src[0] != 's' || src[1] != 'd' ||
        src[2] != ':' || src[3] != '/') return 0;
    for (size_t i = 0; i < n; ++i) dst[i] = src[i];
    return 1;
}

static inline int homeGameInfoCapture(volatile HomeGuestGameInfo *info,
                                      const char *ndsPath, const char *savPath) {
    info->magic = 0;
    info->flags = 0;
    const int nds = homeGamePathCopy(info->ndsPath, sizeof(info->ndsPath), ndsPath);
    const int sav = homeGamePathCopy(info->savPath, sizeof(info->savPath), savPath);
    if (!nds || !sav) return 0;
    info->flags = HGA_GAME_INFO_PATHS;
    info->magic = HGA_GAME_INFO_MAGIC;
    return 1;
}
#endif
