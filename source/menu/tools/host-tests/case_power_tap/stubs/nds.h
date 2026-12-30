#pragma once
// Host stub (tools/host-tests/case_power_tap): what gameCase.cpp takes from libnds.
#include "nds/ndstypes.h"
#include <cmath>
// libnds: 32768 units a turn, 4.12 fixed point.
inline s16 sinLerp(s16 angle) { return s16(std::lround(std::sin(double(uint16_t(angle) & 32767) * 2.0 * M_PI / 32768.0) * 4096.0)); }
inline s16 cosLerp(s16 angle) { return s16(std::lround(std::cos(double(uint16_t(angle) & 32767) * 2.0 * M_PI / 32768.0) * 4096.0)); }
inline u16 BG_PALETTE[256];   // the lower screen's colours
#define RGB15(r, g, b) ((r) | ((g) << 5) | ((b) << 10))
constexpr u32 KEY_RIGHT = 1 << 4, KEY_LEFT = 1 << 5;
inline u32 keysHeld() { return 0; }
extern volatile u32 vblankCount;
inline void swiWaitForVBlank() { ++vblankCount; }
