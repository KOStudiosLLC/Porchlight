#pragma once
// The sound chip's 4-bit format (IMA ADPCM), one sample after the other, for the Home inside a game: there the chip is
// the paused game's and Home mixes its sounds itself. The same arithmetic as the chip and tools/menu-sounds/ima.py
// (host test nav_adpcm_test.py). A sound is a 4-byte header (first value, first step), then two samples a byte, low
// half first. Forward only: a voice plays once from its start, at any speed.
#include <stdint.h>

struct NavAdpcm {
    const uint8_t *data = nullptr;
    uint32_t made = 0;                 // samples decoded so far
    int value = 0, step = 0;
    static constexpr uint32_t samples(uint32_t bytes) { return bytes > 4 ? (bytes - 4) * 2 : 0; }
    void start(const uint8_t *sound) {
        data = sound + 4; made = 0;
        value = int16_t(sound[0] | sound[1] << 8);
        step = sound[2] & 127; if (step > 88) step = 88;
    }
    static constexpr uint16_t Steps[89] = {
            7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
            130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
            1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484,
            7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
    static constexpr int8_t Moves[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    __attribute__((always_inline)) int at(uint32_t index) {
        for (; made <= index; ++made) {
            const unsigned half = data[made >> 1] >> ((made & 1) * 4) & 15;
            const int s = Steps[step];
            int d = s >> 3;
            if (half & 1) d += s >> 2;
            if (half & 2) d += s >> 1;
            if (half & 4) d += s;
            value += half & 8 ? -d : d;
            if (value > 32767) value = 32767; else if (value < -32767) value = -32767;
            step += Moves[half & 7];
            if (step < 0) step = 0; else if (step > 88) step = 88;
        }
        return value;
    }
};

// The other way, for the launch voice where its place is too small for all of it (homeGuest/homeAhead.cpp): each sample takes the step nearest to it,
// and goes on from what the chip will have there. Behind the header, which begin() gives. (host test launch_voice_four_test.py)
struct NavAdpcmMaker {
    int value = 0, step = 0;
    static uint32_t begin(NavAdpcmMaker &m, const int16_t *from, uint32_t count) {
        int most = 0;
        for (uint32_t i = 1; i < count && i < 32; ++i) { const int d = from[i] - from[i - 1]; if (d > most) most = d; else if (-d > most) most = -d; }
        m.value = from[0] < -32767 ? -32767 : from[0]; m.step = 0;
        while (m.step < 88 && NavAdpcm::Steps[m.step] < most) ++m.step;
        return uint16_t(m.value) | uint32_t(m.step) << 16;
    }
    __attribute__((always_inline)) unsigned put(int sample) {
        const int s = NavAdpcm::Steps[step];
        int left = sample - value, by = s >> 3; unsigned half = 0;
        if (left < 0) { half = 8; left = -left; }
        if (left >= s) { half |= 4; left -= s; by += s; }
        if (left >= s >> 1) { half |= 2; left -= s >> 1; by += s >> 1; }
        if (left >= s >> 2) { half |= 1; by += s >> 2; }
        value += half & 8 ? -by : by;
        if (value > 32767) value = 32767; else if (value < -32767) value = -32767;
        step += NavAdpcm::Moves[half & 7];
        if (step < 0) step = 0; else if (step > 88) step = 88;
        return half;
    }
};
