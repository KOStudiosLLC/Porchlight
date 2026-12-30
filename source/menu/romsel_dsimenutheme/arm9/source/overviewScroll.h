#pragma once
#include <algorithm>
#include <cstdint>

// Description motion follows display time, independently of expensive artwork
// frames. A tap advances a line; a hold becomes continuous. Release stops a
// continuous hold immediately, while a short tap finishes its line movement.
class OverviewScroll {
public:
    OverviewScroll(int limit, int line, uint32_t now)
        : maximum(std::max(0, limit) * 256), reach(maximum), lineStep(line * 256), lastTick(now) {}
    int update(int direction, uint32_t now) {
        unsigned elapsed = std::min<uint32_t>(6, now - lastTick);
        lastTick = now;
        if (direction != previous) {
            if (direction) target = std::clamp(position + direction * lineStep, 0, maximum);
            else if (heldTicks > 18) target = position;
            heldTicks = 0;
            previous = direction;
        }
        while (elapsed--) {
            if (direction && ++heldTicks > 18)
                target = std::clamp(target + direction * int(std::min(768u, 256 + (heldTicks - 18) * 4)), 0, maximum);   // a dot a refresh, then up to three
            const int delta = target - position;
            position = std::min(reach, position + ((delta > -64 && delta < 64) ? delta : delta / 3));
        }
        return (position + 128) / 256;
    }
    void limit(int dots) { reach = std::clamp(dots * 256, 0, maximum); }   // no further than what is there yet; a press goes on when more is
    int at() const { return (position + 128) / 256; }
    void suspend(uint32_t now) {
        lastTick = now; previous = heldTicks = 0; target = position;
    }
private:
    int maximum, reach, lineStep, position = 0, target = 0, previous = 0;
    unsigned heldTicks = 0;
    uint32_t lastTick;
};
