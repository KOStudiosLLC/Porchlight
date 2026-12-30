#pragma once
// How loud the folder's click is beside the theme's own step along the row: it follows that sound a third of the way (their loudness differs by 21 dB
// between themes, the click's by 4), from Least, beside the quietest steps, up to all of what the bank holds. Least goes with the bank's own loudness of it
// (tools/menu-sounds/build_sounds.py, FolderClick=.25): the two together are what the owner chose beside Cinnamoroll's step. The step is measured as that
// script measures (WANT): its loudest 20 ms. Host test: tools/host-tests/nav_step_loud_test.py.
#include <stdint.h>
#include <math.h>
#include "navAdpcm.h"

namespace NavStepLoud {
constexpr int Least = 160, Most = 255;
constexpr float Quiet = .025f;                                    // a step as loud as this, or less: Least

// The loudest 20 ms, 1 = full scale; in twenty pieces, each the whole of a millisecond. format, as the bank has it: 0 8 bits, 1 16, 2 4 (navAdpcm.h).
inline float loudest(const uint8_t *data, uint32_t bytes, int format, uint32_t hz) {
    const uint32_t samples = format == 2 ? NavAdpcm::samples(bytes) : format ? bytes / 2 : bytes, piece = hz / 1000;
    if (!piece) return 0;
    NavAdpcm four; if (format == 2 && samples) four.start(data);
    uint64_t part[20] = {}, sum = 0, most = 0;
    for (uint32_t i = 0, k = 0; i < samples; k = (k + 1) % 20) {
        uint64_t now = 0;
        for (const uint32_t end = i + piece < samples ? i + piece : samples; i < end; ++i) {
            const int v = format == 2 ? four.at(i) : format ? int16_t(data[2 * i] | data[2 * i + 1] << 8) : int8_t(data[i]) * 256;
            now += uint32_t(v * v);
        }
        sum += now - part[k]; part[k] = now; if (sum > most) most = sum;
    }
    return sqrtf(float(most) / float(piece * 20)) / 32768;
}
inline int click(float step) {
    const int v = int(Least * cbrtf(step / Quiet) + .5f);
    return v < Least ? Least : v > Most ? Most : v;
}
}
