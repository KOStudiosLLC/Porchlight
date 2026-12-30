#pragma once
// Host shim: the integer types and the one macro navCatalogue.h needs from
// libnds, and nothing else. It exists so a host proof can run the CONSOLE'S OWN
// NavCatalogueFormat::headerSane()/entrySane() over a real .idx file instead of
// a second implementation of them - see tools/host-tests/folder_tile_preview_test.cpp.
#include <stdint.h>

typedef uint8_t u8;   typedef int8_t s8;
typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32;
typedef uint64_t u64; typedef int64_t s64;
typedef volatile u8 vu8;
typedef volatile u16 vu16;
typedef volatile u32 vu32;

#ifndef BIT
#define BIT(n) (1u << (n))
#endif
