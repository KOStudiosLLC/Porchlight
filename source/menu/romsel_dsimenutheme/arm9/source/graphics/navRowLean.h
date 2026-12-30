// The end of a row. A press that has no tile to go to pushes the row against its end: the selected tile gives a few dots in
// the direction of the press, its neighbours give less the further they stand (so the row closes up in front of it and
// stretches behind it), and all of it springs back. One push a press; a push that comes while the last one still moves adds
// to where the row is. Drawing only: the selection, its place and every touch zone stay as they are.
#pragma once
#include <algorithm>
#include <cstdlib>
struct NavRowLean {
    static constexpr int Push = 1300, Most = 11 * 256;          // Q8 dots a frame, Q8 dots
    int x = 0, v = 0;                                          // Q8
    void push(int dir) { v = std::clamp(v + dir * Push, -2 * Push, 2 * Push); }
    bool moving() const { return x || v; }
    void stop() { x = v = 0; }
    // Once a VBlank; true while the row is to be drawn again.
    bool tick() {
        if (!moving()) return false;
        x = std::clamp(x + v, -Most, Most);
        v += -(x * 58) / 256 - (v * 92) / 256;
        if (std::abs(x) < 96 && std::abs(v) < 64) stop();
        return true;
    }
    // Dots for the tile `away` places from the selected one.
    int at(int away) const {
        static constexpr int share[] = {256, 170, 104, 56, 24};
        const int a = std::min(std::abs(away), 4), q = x * share[a] / 256;
        return q >= 0 ? (q + 128) >> 8 : -((-q + 128) >> 8);
    }
};
