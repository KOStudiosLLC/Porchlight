#pragma once
// The screen's own lines as a clock: 63.6 us each, 263 a refresh. For Home, which starts no timer: navTicks() stands still there, and
// what was to take a piece of a refresh ran to its end in one pass.
#include <nds.h>
extern volatile u32 vblankCount;
namespace ScreenClock {
inline u32 now() { const u32 v = vblankCount, l = REG_VCOUNT, w = vblankCount, n = w != v ? REG_VCOUNT : l; return w * 263 + (n < 192 ? n + 71 : n - 192); }
inline u32 us(u32 from) { return (now() - from) * 636 / 10; }
}
