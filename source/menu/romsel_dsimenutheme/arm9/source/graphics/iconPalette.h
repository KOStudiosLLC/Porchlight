#pragma once
// Icon bank payloads and the palette copy that feeds them.
//
// Native root cause (lead, BOOT.ml2 on 3a907f88): PendingIcon was 4130 bytes,
// so the palette of every odd bank sat at an address 2 mod 4 and the BIOS
// word-mode swiCopy in glLoadIcon read from the word below it: cache[1..15]
// held palette[0..14]. Two rules now hold: every palette payload is
// word-aligned by construction (checked at compile time), and palettes are
// copied halfword by halfword so no transfer ever depends on alignment.
#include <cstddef>
#include <cstdint>

struct alignas(4) PendingIcon {
    uint8_t tiles[4096];
    alignas(4) uint16_t palette[16];
    bool twl, ready;
#ifndef HG_PAINTED
    uint32_t owner;      // the tile this picture was queued for (iconTitle.cpp, iconOwner())
#endif
};
static_assert(sizeof(PendingIcon) % 4 == 0, "PendingIcon must tile word-aligned in an array");
static_assert(offsetof(PendingIcon, palette) % 4 == 0, "PendingIcon palette must be word-aligned");
static_assert(alignof(PendingIcon) >= 4, "PendingIcon must be word-aligned");

// Byte-safe 16-entry palette copy: plain halfword stores, valid for any source
// alignment (banner palettes inside sNDSBannerExt arrays are only 2-aligned).
static inline void iconCopyPalette(uint16_t *dst, const uint16_t *src) {
    for (int i = 0; i < 16; ++i) dst[i] = src[i];
}
