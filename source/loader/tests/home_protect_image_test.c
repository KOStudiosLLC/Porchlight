#include "home_protect_builder.h"
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

typedef struct Disk { int fd; uint32_t failLba; } Disk;

static int readSector(void *context, uint32_t lba, uint8_t *sector) {
    Disk *disk = context;
    if (lba == disk->failLba) return 0;
    return pread(disk->fd, sector, 512, (off_t)lba * 512) == 512;
}

int main(int argc, char **argv) {
    if (argc < 4 || argc > 5) {
        fprintf(stderr, "usage: %s image game-cluster save-cluster [fail-lba]\n", argv[0]);
        return 2;
    }
    Disk disk = {open(argv[1], O_RDONLY), argc == 5 ? (uint32_t)strtoul(argv[4], 0, 0) : UINT32_MAX};
    if (disk.fd < 0) { perror("open"); return 2; }
    const HpbFile files[] = {{(uint32_t)strtoul(argv[2], 0, 0), 3u * 32768u - 1u},
                             {(uint32_t)strtoul(argv[3], 0, 0), 2u * 32768u}};
    const size_t bytes = offsetof(HsvProtect, runs) + HSV_PROTECT_MAX_RUNS * sizeof(HsvRun);
    HsvProtect *p = calloc(1, bytes);
    if (!p) return 2;
    HpbWorkspace workspace;
    const int result = hpbBuild(p, (uint32_t)bytes, readSector, &disk, files, 2u, &workspace);
    if (result) { printf("ERROR %d MAGIC %u\n", result, p->magic); return result + 10; }
    if (hpbCrc32(p) != p->crc) { fprintf(stderr, "bad CRC\n"); return 2; }
    printf("GEOM %u %u %u %u %u %u %u %u %u %u %u %u %u\n",
           p->partStart, p->partSectors, p->fatStart, p->fatSectors,
           p->numFats, p->entryBytes, p->dataStart, p->secPerClus,
           p->clusters, p->fsInfo, p->rootStart, p->rootSectors, p->runCount);
    for (uint32_t i = 0; i < p->runCount; ++i)
        printf("RUN %u %u %u\n", p->runs[i].first, p->runs[i].count, p->runs[i].next);
    printf("CRC %08" PRIx32 "\n", p->crc);
    return 0;
}
