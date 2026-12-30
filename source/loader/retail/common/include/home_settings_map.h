#ifndef HOME_SETTINGS_MAP_H
#define HOME_SETTINGS_MAP_H
#include "home_protection.h"

/* Keep one compact CRC body in each processor image. The supervisor checks
 * this after capture and before advertising settings; ARM7 rechecks it before
 * every operation. Neither the guest nor game can supply record LBAs. */
#if defined(__GNUC__) && !defined(__clang__)
#define HGS_MAP_COMPACT __attribute__((noinline, optimize("Os")))
#else
#define HGS_MAP_COMPACT __attribute__((noinline))
#endif
static HGS_MAP_COMPACT uint32_t hgsMapCrc(const HsvSettingsMap *map) {
    uint32_t crc = 0xFFFFFFFFu;
    for (unsigned i = 0; i < HGS_STORE_SECTORS; ++i) {
        uint32_t word = map->sectors[i];
        for (unsigned b = 0; b < 4; ++b) {
            crc ^= word & 255u; word >>= 8;
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ ((crc & 1u) ? 0xEDB88320u : 0u);
        }
    }
    return ~crc;
}
#undef HGS_MAP_COMPACT
static inline uint32_t hgsSettingsRecords(int storageLocked, const HsvSettingsMap *map) {
    return storageLocked && map->magic == HGS_MAP_MAGIC && map->crc == hgsMapCrc(map)
        ? HGS_STORE_SLOTS : 0u;
}
#endif
