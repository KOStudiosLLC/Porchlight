#pragma once
// THE CARD OF A PAUSED GAME ABOVE THE ROW, what it knows of itself: from which side it comes and how far its white edge has grown. Where it lies
// while the selection moves on is pausedPrint.h, and what it looks like navPrintRow.h.
//   landing   the opening stroke ends on the bare picture (128 x 96, no edge): the white grows out of it, and then the line is written.
//             whole: the quick swap has brought the card to its place, white and all
//   arriving  from the side the selection went to, white and all
// Pure: no platform calls; tools/host-tests compile it as it is.
#include <algorithm>
#include <cstdint>

namespace NavObject {
struct HeldMotion {
    static constexpr int Whole = 64, FrameTicks = 10, RestTicks = 18;
    int dir = 1;                                 // the selection's last step: +1 to the right, or down
    int age = 0, frame = 0;                      // ticks; the white edge, 0 .. Whole
    bool landed = false, whole = false;          // came by the stroke or out of the quick swap, and has only just

    void land(bool all) { *this = HeldMotion{dir}; landed = true; whole = all; if (all) frame = Whole; }
    void arrive() { *this = HeldMotion{dir}; frame = Whole; }
    void tick() {
        ++age; frame = std::min<int>(Whole, frame + (Whole + FrameTicks - 1) / FrameTicks);
        if (age >= RestTicks) landed = false;
    }
    bool settled() const { return frame == Whole && age >= RestTicks; }
};
}
