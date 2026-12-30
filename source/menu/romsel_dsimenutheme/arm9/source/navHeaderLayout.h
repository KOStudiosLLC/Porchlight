#pragma once
#include <algorithm>
#include <cstdint>

namespace NavHeaderLayout {
// Show the current leaf first. Pause at each end and expose the entire path,
// at fifteen native pixels per second, without a discontinuous loop reset.
inline int pan(int distance, uint32_t age) {
    if (distance<=0 || age<90) return std::max(0,distance);
    const uint32_t travel=uint32_t(distance)*4;
    const uint32_t phase=(age-90)%(2*travel+144);
    if(phase<travel) return distance-phase/4;
    if(phase<travel+72) return 0;
    if(phase<2*travel+72) return (phase-travel-72)/4;
    return distance;
}
}
