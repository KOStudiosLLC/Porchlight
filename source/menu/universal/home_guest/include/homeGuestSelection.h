#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include "homeGuestAbi.h"

static inline size_t hgaGameInfoPathBytes(const char *path, size_t capacity) {
    size_t n = 0;
    while (n < capacity && path[n]) ++n;
    return n >= 5 && n < capacity && memcmp(path, "sd:/", 4) == 0 ? n : 0;
}

// Both captured paths are needed before callers can protect a paused session.
// Bounded reads also reject an unpublished or truncated loader record.
static inline bool hgaGameInfoPathsValid(const HomeGuestGameInfo *info) {
    return info && info->magic == HGA_GAME_INFO_MAGIC && info->flags == HGA_GAME_INFO_PATHS &&
        hgaGameInfoPathBytes(info->ndsPath, sizeof(info->ndsPath)) &&
        hgaGameInfoPathBytes(info->savPath, sizeof(info->savPath));
}

// A game code is not an identity: a modified ROM can have the same code.
// Only the exact path captured at launch may resume the suspended session.
static inline bool hgaSelectedGameIsPaused(const HomeGuestGameInfo *info,
                                         const char *path, size_t bytes) {
    if (!hgaGameInfoPathsValid(info) ||
        !path || bytes < 5 || bytes >= sizeof(info->ndsPath) ||
        memcmp(path, "sd:/", 4) != 0) return false;
    size_t n = 0;
    while (n < sizeof(info->ndsPath) && info->ndsPath[n]) ++n;
    return n == bytes && memcmp(info->ndsPath, path, bytes) == 0;
}
