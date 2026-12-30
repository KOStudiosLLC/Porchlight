#pragma once
// Only the launcher's boot block is live. A new Home inside the same hold
// needs the very same services and loan but none of the opening animation.
#include "homeGuestAbi.h"
#include <stdbool.h>
#include <string.h>

static inline bool hgReopenCopy(HomeGuestBoot *out, const HomeGuestBoot *in) {
    if (!in || in->bytes < sizeof *out || in->abiMinor < 9 ||
        !(in->flags & HGA_BOOT_HARDWARE) || (in->flags & HGA_BOOT_OPENED)) return false;
    *out = *in;
    out->flags &= ~(HGA_BOOT_PHOTO | HGA_BOOT_KEPT | HGA_BOOT_PAGE |
                    HGA_BOOT_PREPARE | HGA_BOOT_STANDS | HGA_BOOT_WHITE);
    out->photoShrink = 0;
    out->firstFrameShown = 0;
    out->gameFrame = 0;
    out->pageSum = 0;
    memset(out->pageKeys, 0, sizeof out->pageKeys);
    // The old prepared theme was made before this choice. A theme's files,
    // font or language can differ even if its visible name has not changed.
    out->warmAddress = out->warmBytes = 0;
    return true;
}

static inline uint32_t hgReopenPeak(uint32_t previous, uint32_t now) {
    return previous > now ? previous : now;
}
