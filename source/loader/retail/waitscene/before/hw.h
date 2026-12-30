#pragma once
typedef volatile uint8_t vu8; typedef volatile uint16_t vu16; typedef volatile uint32_t vu32; typedef int16_t s16; typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#ifdef WAIT_HOST                        /* tools/look.c draws what the hardware would */
uint8_t *hostAt(uint32_t address);
#define VRAM(a) hostAt(a)
#undef waitPlayer
extern WaitPlayer hostPlayer;
#define waitPlayer (&hostPlayer)
#else
#define VRAM(a) (a)
#endif
#define REG8(a)  (*(vu8 *)VRAM(a))
#define REG16(a) (*(vu16 *)VRAM(a))
#define REG32(a) (*(vu32 *)VRAM(a))
