#pragma once
#include <cstdint>

// Sidecar authoring policy only. Genuine ROM/DSiWare banners keep their own
// sequence semantics. Flipping one unchanged bitmap/palette is a static icon.
inline bool sidecarBannerChangesImage(const uint16_t *sequence) {
    if (!sequence || !sequence[0] || sequence[1] == 0x0100) return false;
    const uint16_t firstImage = sequence[0] & 0x3F00;
    for (int i = 1; i < 64 && sequence[i] && sequence[i] != 0x0100; ++i)   // 0x0100: stop
        if ((sequence[i] & 0x3F00) != firstImage) return true;
    return false;
}
