#ifndef HOME_PROTECTION_H
#define HOME_PROTECTION_H
#include <stddef.h>
#include "homeGuestAbi.h"
#include "home_settings_store.h"
#define HSV_PROTECT_MAGIC 0x54525048u
#define HSV_PROTECT_MAX_RUNS 2048u
#define HSV_PROTECT_END 0x0FFFFFFFu
#define HSV_GAME_INFO_MAGIC HGA_GAME_INFO_MAGIC
#define HSV_GAME_INFO_PATHS HGA_GAME_INFO_PATHS
typedef struct HsvRun { uint32_t first, count, next; } HsvRun;
typedef struct HsvProtect {
    uint32_t magic, crc; /* CRC-32 over used bytes, this word zeroed */
    uint32_t partStart, partSectors, fatStart, fatSectors, numFats, entryBytes;
    uint32_t dataStart, secPerClus, clusters, fsInfo, rootStart, rootSectors, runCount;
    HsvRun runs[];
} HsvProtect;
#define HSV_PROTECT_ADDR (HGA_SCRATCH_BASE + 0x1A400u)
#define HSV_PROTECT_BYTES (offsetof(HsvProtect, runs) + HSV_PROTECT_MAX_RUNS * sizeof(HsvRun))
#define HSV_GAME_INFO_ADDR ((HSV_PROTECT_ADDR + HSV_PROTECT_BYTES + 31u) & ~31u)
#define HSV_MENU_PATH_ADDR ((HSV_GAME_INFO_ADDR + sizeof(HomeGuestGameInfo) + 31u) & ~31u)
#define HSV_BUILDER_WORK_ADDR ((HSV_MENU_PATH_ADDR + 128u + 31u) & ~31u)
/* Prepared before the game starts, outside every guest-writable range. */
#define HSV_SETTINGS_MAP_ADDR ((HSV_BUILDER_WORK_ADDR + 1024u + 31u) & ~31u)
typedef struct HsvSettingsMap { uint32_t magic, crc; uint32_t sectors[HGS_STORE_SECTORS]; } HsvSettingsMap;
HGA_STATIC_ASSERT(HSV_SETTINGS_MAP_ADDR + sizeof(HsvSettingsMap) <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES, "settings map fits");
HGA_STATIC_ASSERT(sizeof(HsvRun) == 12 && offsetof(HsvProtect, runs) == 60, "protection layout");
HGA_STATIC_ASSERT(HSV_BUILDER_WORK_ADDR + 1024u <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES, "protection scratch fits");
#endif
