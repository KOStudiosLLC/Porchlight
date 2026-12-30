#pragma once
#include <algorithm>

namespace NavMotion {
constexpr int Width = 256, Height = 171, RowTop = 80, RowHeight = Height - RowTop, Frames = 10;
// Integer ease-out cubic; one progress drives both views, keeping their seam
// exactly adjacent even at the last subpixel/rounding step.
inline int distance(int frame, int extent) {
    frame = std::clamp(frame, 0, Frames);
    const int remaining = Frames - frame;
    return extent - (extent * remaining * remaining * remaining + 500) / 1000;
}
// Retarget from the visible position. Unlike a fixed pixels/frame speed,
// this settles each step promptly even while a held key advances the target.
inline int follow(int position, int target) {
    const int delta = target - position;
    return position + (delta > 0 ? (delta + 2) / 3 : -((-delta + 2) / 3));
}
struct Clip { int left, top, right, bottom; };
// Two rows side by side (a folder, a page). The tiles stand at 5, 63, 128, 193, 251: 58 apart, 7 more beside the selected one.
// Each row is cut half way to the tile that is not there any more, 24 dots off the screen on both sides, and the next one
// stands that much further on: one row of evenly spaced tiles going by. (Cut at the screen's edges, half a tile went past
// with nothing beside it.)
constexpr int RowOver = 24, RowSpan = Width + 2 * RowOver;
inline Clip clip(int x, int y, int w, int h, int top = 0, int over = 0) {
    return {std::min(w, std::max(0, -over - x)), std::min(h, std::max(0, top - y)),
            std::min(w, std::max(0, x + w - Width - over)),
            std::min(h, std::max(0, y + h - Height))};
}
}
