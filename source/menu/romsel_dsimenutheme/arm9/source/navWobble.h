#pragma once
// The family's one spring. It lived inside navObjectMotion.h, which only the
// top-screen objects include; the bottom row's carry (navCarryMotion.h) needs
// the very same spring, so it is here and navObjectMotion.h includes it. Same
// namespace, same names, same numbers: nothing that used it changes.
#include <algorithm>
#include <cstdlib>

namespace NavObject {
constexpr int WobbleStiff = 4, WobbleDamp = 3;  // shared shape: one soft overshoot, settled in about 12 ticks
// A kicked wobble. Target is always rest, so it decays from wherever it is and
// a new kick adds to the CURRENT velocity rather than restarting.
inline void wobble(int &p, int &v, int limit) {
    v += -p / WobbleStiff - v / WobbleDamp;
    p = std::clamp(p + v, -limit, limit);
    if (std::abs(p) < 4 && std::abs(v) < 3) { p = 0; v = 0; }
}
}  // namespace NavObject
