#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <algorithm>
typedef uint8_t u8; typedef uint16_t u16; typedef int16_t s16; typedef int8_t s8; typedef uint32_t u32; typedef int32_t s32; typedef volatile uint32_t vu32; typedef volatile uint16_t vu16;
inline int16_t sinLerp(int16_t a) { return int16_t(std::lround(std::sin(a * 6.283185307179586 / 32768) * 4096)); }
inline int16_t cosLerp(int16_t a) { return int16_t(std::lround(std::cos(a * 6.283185307179586 / 32768) * 4096)); }
// the lower screen's sprites, as far as navFolderFall.h needs them
#define KEY_A 1
#define KEY_B 2
#define KEY_SELECT 4
#define KEY_LEFT 32
#define KEY_RIGHT 16
extern u16 oamStore[512], gfxStore[65536], paletteStore[256];
#define OAM (reinterpret_cast<vu16 *>(oamStore))
#define SPRITE_GFX (gfxStore)
#define SPRITE_PALETTE (paletteStore)
#define ATTR0_DISABLED (2 << 8)
#define ATTR0_ROTSCALE_DOUBLE (3 << 8)
#define ATTR0_COLOR_16 0
#define ATTR0_SQUARE 0
#define ATTR0_TALL (2 << 14)
#define ATTR1_SIZE_32 (2 << 14)
#define ATTR1_SIZE_64 (3 << 14)
#define ATTR2_PRIORITY(n) ((n) << 10)
#define ATTR2_PALETTE(n) ((n) << 12)
u32 keysCurrent();
inline int enterCriticalSection() { return 0; }
inline void leaveCriticalSection(int) {}
extern int lineNow; 
#define REG_VCOUNT (lineNow = (lineNow * 73 + 41) % 263)
