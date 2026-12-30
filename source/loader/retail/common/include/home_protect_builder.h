/* Loader-side preparation of the read-only Home SD protection record.
 * Plain C so the host image test runs the same code as the ARM7 loader.
 * The Stage 3 ABI 2.4 header owns these layout types when it lands. */
#ifndef HOME_PROTECT_BUILDER_H
#define HOME_PROTECT_BUILDER_H

#include <stdint.h>
#include <stddef.h>
#include "homeGuestAbi.h"

#include "home_protection.h"

typedef struct HpbFile {
    uint32_t firstCluster;
    uint32_t bytes; /* 0 means that the file's length is not known here. */
} HpbFile;

typedef struct HpbWorkspace {
    uint8_t fatSector[512], bootSector[512];
} HpbWorkspace;
HGA_STATIC_ASSERT(HSV_BUILDER_WORK_ADDR + sizeof(HpbWorkspace) <= HGA_SCRATCH_BASE + HGA_SCRATCH_BYTES,
                  "Home builder workspace fits the arena scratch");

typedef int (*HpbReadSector)(void *context, uint32_t lba, uint8_t *sector);

enum {
    HPB_OK = 0,
    HPB_READ = 1,
    HPB_FS = 2,
    HPB_CHAIN = 3,
    HPB_CAPACITY = 4,
    HPB_FAT_COPY = 5
};

/* outBytes includes sizeof(HsvProtect) and space for the runs. On any error,
 * magic remains zero, so a partially built record can never enable writes.
 * CRC-32 covers the used bytes with the crc word zeroed. */
int hpbBuild(HsvProtect *out, uint32_t outBytes, HpbReadSector readSector,
             void *context, const HpbFile *files, uint32_t fileCount,
             HpbWorkspace *workspace);
uint32_t hpbCrc32(const HsvProtect *record);

int hpbMapSettings(const HsvProtect *protect, HsvSettingsMap *map, uint32_t cluster,
                  HpbReadSector readSector, void *context, HpbWorkspace *workspace);
uint32_t hpbSettingsMapCrc(const HsvSettingsMap *map);
#endif
