#pragma once
#ifdef WHOLE_NDS
#include_next <nds/ndstypes.h>
#else
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef unsigned int uint;
typedef uint8_t u8;   typedef int8_t s8;   typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64;
typedef volatile u8 vu8; typedef volatile u16 vu16; typedef volatile u32 vu32; typedef volatile s16 vs16; typedef volatile s32 vs32;
typedef uint8_t byte;
#ifndef BIT
#define BIT(n) (1u << (n))
#endif
#define ALIGN(n) __attribute__((aligned(n)))
#define PACKED __attribute__((packed))
#define ITCM_CODE
#define DTCM_BSS
#define DTCM_DATA
#endif
