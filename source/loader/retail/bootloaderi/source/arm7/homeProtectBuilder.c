#include "home_protect_builder.h"

#if !defined(ARM7) || (defined(HOME_GUEST) && defined(HOME_RESIDENT_PROOF))
#include <stddef.h>

/* Loader VRAM also carries its live stack: keep cold validation compact. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("Os")
#endif

/* These reads deliberately bypass my_fat's FAT cache: its FAT_NextCluster()
 * turns read failures into stale links. A read failure must disable writes. */
static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)rd16(p) | ((uint32_t)rd16(p + 2) << 16);
}

/* Four bits a step: bit by bit the map's two sums took five frames of every start. */
static const uint32_t nibble[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
    0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
    0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu,
};
uint32_t hpbCrc32(const HsvProtect *record) {
    const uint8_t *p = (const uint8_t *)record;
    const uint32_t n = (uint32_t)offsetof(HsvProtect, runs) + record->runCount * sizeof(HsvRun);
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; ++i) {
        crc ^= (i >= offsetof(HsvProtect, crc) && i < offsetof(HsvProtect, crc) + 4u) ? 0u : p[i];
        crc = (crc >> 4) ^ nibble[crc & 15u];
        crc = (crc >> 4) ^ nibble[crc & 15u];
    }
    return ~crc;
}

typedef struct HpbReader {
    HpbReadSector readSector;
    void *context;
    uint32_t fatLba;
    HpbWorkspace *workspace;
} HpbReader;

static int fatEntry(const HsvProtect *p, HpbReader *r, uint32_t copy,
                    uint32_t cluster, uint32_t *value) {
    const uint32_t offset = cluster * p->entryBytes;
    const uint32_t lba = p->fatStart + copy * p->fatSectors + offset / 512u;
    if (offset / 512u >= p->fatSectors) return HPB_FS;
    if (r->fatLba != lba) {
        if (!r->readSector(r->context, lba, r->workspace->fatSector)) return HPB_READ;
        r->fatLba = lba;
    }
    const uint8_t *entry = &r->workspace->fatSector[offset & 511u];
    *value = p->entryBytes == 4u ? (rd32(entry) & 0x0FFFFFFFu) : rd16(entry);
    return HPB_OK;
}

/* Most of a file lies in a row: how many clusters behind this one, whose entry fatEntry() has just read, say in the same
 * sector of the table that the next one follows, below cluster `end`. Entry by entry a game took four frames of every start. */
typedef uint32_t __attribute__((may_alias)) HpbWord;
static uint32_t inRow(const HsvProtect *p, const HpbReader *r, uint32_t cluster, uint32_t end) {
    if (p->entryBytes != 4u) return 0;
    const HpbWord *const entry = (const HpbWord *)r->workspace->fatSector;
    uint32_t at = cluster + 1u;
    while ((at & 127u) && at < end && (entry[at & 127u] & 0x0FFFFFFFu) == at + 1u) ++at;
    return at - cluster - 1u;
}

static int addRun(HsvProtect *p, uint32_t capacity, HsvRun run) {
    if (p->runCount >= capacity) return HPB_CAPACITY;
    uint32_t at = 0;
    while (at < p->runCount && p->runs[at].first < run.first) ++at;
    if (at && p->runs[at - 1u].first + p->runs[at - 1u].count > run.first) return HPB_CHAIN;
    if (at < p->runCount && run.first + run.count > p->runs[at].first) return HPB_CHAIN;
    for (uint32_t i = p->runCount; i > at; --i) p->runs[i] = p->runs[i - 1u];
    p->runs[at] = run;
    ++p->runCount;
    return HPB_OK;
}

static int walkFile(HsvProtect *p, uint32_t capacity, HpbReader *r, HpbFile file) {
    if (!file.firstCluster) return file.bytes ? HPB_CHAIN : HPB_OK;
    const uint32_t clusterBytes = p->secPerClus * 512u;
    const uint32_t minClusters = file.bytes ? 1u + (file.bytes - 1u) / clusterBytes : 0u;
    uint32_t current = file.firstCluster, seen = 0;
    HsvRun run = {0, 0, 0};
    for (;;) {
        if (current < 2u || current >= p->clusters + 2u || seen >= p->clusters) return HPB_CHAIN;
        uint32_t next;
        const int error = fatEntry(p, r, 0u, current, &next);
        if (error) return error;
        const uint32_t end = p->entryBytes == 4u ? 0x0FFFFFF8u : 0xFFF8u;
        const int eoc = next >= end;
        if (!eoc && (next < 2u || next >= p->clusters + 2u)) return HPB_CHAIN;
        if (!run.count) { run.first = current; run.count = 1u; }
        else if (current == run.first + run.count) ++run.count;
        else return HPB_CHAIN;
        ++seen;
        if (next == current + 1u) {
            const uint32_t more = inRow(p, r, current, p->clusters + 1u);
            run.count += more;
            seen += more;
            next += more;
        } else {
            run.next = eoc ? HSV_PROTECT_END : next;
            const int inserted = addRun(p, capacity, run);
            if (inserted) return inserted;
            run.count = 0;
        }
        if (eoc) return seen >= minClusters ? HPB_OK : HPB_CHAIN;
        current = next;
    }
}

static int parseVolume(HsvProtect *p, HpbReader *r) {
    uint8_t *sector = r->workspace->bootSector;
    if (!r->readSector(r->context, 0u, sector)) return HPB_READ;
    if (rd16(sector + 510) != 0xAA55u) return HPB_FS;
    uint32_t start = 0, partitionLength = 0;
    const int superfloppy = (sector[0x36] == 'F' && sector[0x37] == 'A' && sector[0x38] == 'T') ||
                            (sector[0x52] == 'F' && sector[0x53] == 'A' && sector[0x54] == 'T');
    if (!superfloppy) {
        int chosen = -1;
        for (int i = 0; i < 4; ++i)
            if (sector[0x1BE + i * 16] == 0x80) { chosen = i; break; }
        if (chosen < 0)
            for (int i = 0; i < 4; ++i)
                if (sector[0x1BE + i * 16 + 4] != 0) { chosen = i; break; }
        if (chosen < 0) return HPB_FS;
        const uint8_t *entry = sector + 0x1BE + chosen * 16;
        start = rd32(entry + 8);
        partitionLength = rd32(entry + 12);
        if (!start || !partitionLength || start > UINT32_MAX - partitionLength) return HPB_FS;
        if (!r->readSector(r->context, start, sector)) return HPB_READ;
        if (rd16(sector + 510) != 0xAA55u) return HPB_FS;
    }
    const uint32_t total = rd16(sector + 19) ? rd16(sector + 19) : rd32(sector + 32);
    const uint32_t reserved = rd16(sector + 14);
    const uint32_t fats = sector[16];
    const uint32_t perFat = rd16(sector + 22) ? rd16(sector + 22) : rd32(sector + 36);
    const uint32_t perClus = sector[13];
    const uint32_t roots = ((uint32_t)rd16(sector + 17) * 32u + 511u) / 512u;
    if (rd16(sector + 11) != 512u || !total || !reserved || !perFat || !fats || fats > 2u ||
        !perClus || (perClus & (perClus - 1u)) || perClus > 128u ||
        (partitionLength && total > partitionLength) ||
        (uint64_t)reserved + (uint64_t)fats * perFat + roots >= total ||
        start > UINT32_MAX - total) return HPB_FS;
    const uint32_t dataSectors = total - reserved - fats * perFat - roots;
    const uint32_t clusters = dataSectors / perClus;
    if (clusters < 4085u || clusters > 0x0FFFFFF5u) return HPB_FS;
    const uint32_t fat32 = clusters >= 65525u;
    if ((fat32 && (rd16(sector + 22) || rd16(sector + 17) || rd32(sector + 44) < 2u)) ||
        (!fat32 && (!rd16(sector + 22) || !rd16(sector + 17)))) return HPB_FS;
    const uint32_t entryBytes = fat32 ? 4u : 2u;
    if ((uint64_t)perFat * (fat32 ? 128u : 256u) < (uint64_t)clusters + 2u) return HPB_FS;
    /* The guard checks every FAT copy. Nonmirrored FAT32 copies can disagree
     * legitimately, so disable writes for that layout until it has a policy. */
    if (fat32 && (rd16(sector + 40) & 0x80u)) return HPB_FS;
    p->partStart = start;
    p->partSectors = total;
    p->fatStart = start + reserved;
    p->fatSectors = perFat;
    p->numFats = fats;
    p->entryBytes = entryBytes;
    p->dataStart = p->fatStart + fats * perFat + roots;
    p->secPerClus = perClus;
    p->clusters = clusters;
    p->rootStart = fat32 ? 0u : p->fatStart + fats * perFat;
    p->rootSectors = fat32 ? 0u : roots;
    const uint32_t fs = fat32 ? rd16(sector + 48) : 0u;
    p->fsInfo = (fs && fs < reserved) ? start + fs : 0u;
    r->fatLba = UINT32_MAX;
    return HPB_OK;
}

static int verifyCopies(const HsvProtect *p, HpbReader *r) {
    for (uint32_t copy = 1; copy < p->numFats; ++copy) {
        r->fatLba = UINT32_MAX;
        for (uint32_t ri = 0; ri < p->runCount; ++ri) {
            const HsvRun *run = &p->runs[ri];
            for (uint32_t ci = 0; ci < run->count; ++ci) {
                uint32_t actual;
                const int error = fatEntry(p, r, copy, run->first + ci, &actual);
                if (error) return error;
                const uint32_t expected = ci + 1u < run->count ? run->first + ci + 1u : run->next;
                const uint32_t end = p->entryBytes == 4u ? 0x0FFFFFF8u : 0xFFF8u;
                if (expected == HSV_PROTECT_END ? actual < end : actual != expected) return HPB_FAT_COPY;
                if (ci + 1u < run->count) ci += inRow(p, r, run->first + ci, run->first + run->count - 1u);
            }
        }
    }
    return HPB_OK;
}

int hpbBuild(HsvProtect *out, uint32_t outBytes, HpbReadSector readSector,
             void *context, const HpbFile *files, uint32_t fileCount,
             HpbWorkspace *workspace) {
    if (!out || outBytes < sizeof(out->magic)) return HPB_CAPACITY;
    out->magic = 0;
    if (!readSector || !files || !workspace || outBytes < offsetof(HsvProtect, runs)) return HPB_CAPACITY;
    out->crc = 0;
    out->runCount = 0;
    HpbReader reader = {readSector, context, UINT32_MAX, workspace};
    int error = parseVolume(out, &reader);
    if (error) return error;
    uint32_t capacity = (outBytes - (uint32_t)offsetof(HsvProtect, runs)) / sizeof(HsvRun);
    if (capacity > HSV_PROTECT_MAX_RUNS) capacity = HSV_PROTECT_MAX_RUNS;
    for (uint32_t i = 0; i < fileCount; ++i) {
        error = walkFile(out, capacity, &reader, files[i]);
        if (error) return error;
    }
    if (!out->runCount) return HPB_CHAIN;
    error = verifyCopies(out, &reader);
    if (error) return error;
    out->magic = HSV_PROTECT_MAGIC;
    out->crc = hpbCrc32(out);
    return HPB_OK;
}

uint32_t hpbSettingsMapCrc(const HsvSettingsMap *map) {
    uint32_t crc = 0xFFFFFFFFu;
    for (unsigned i = 0; i < HGS_STORE_SECTORS; ++i) {
        uint32_t word = map->sectors[i];
        for (unsigned b = 0; b < 4; ++b) {
            crc ^= word & 255u; word >>= 8;
            crc = (crc >> 4) ^ nibble[crc & 15u];
            crc = (crc >> 4) ^ nibble[crc & 15u];
        }
    }
    return ~crc;
}
int hpbMapSettings(const HsvProtect *p, HsvSettingsMap *map, uint32_t cluster,
                  HpbReadSector readSector, void *context, HpbWorkspace *workspace) {
    map->magic = 0;
    if (p->magic != HSV_PROTECT_MAGIC || p->runCount > HSV_PROTECT_MAX_RUNS ||
        p->crc != hpbCrc32(p)) return HPB_CHAIN;
    HpbReader reader = {readSector, context, UINT32_MAX, workspace};
    uint32_t used = 0;
    while (used < HGS_STORE_SECTORS) {
        if (cluster < 2 || cluster >= p->clusters + 2) return HPB_CHAIN;
        for (uint32_t i = 0; i < p->runCount; ++i)
            if (cluster >= p->runs[i].first && cluster - p->runs[i].first < p->runs[i].count)
                return HPB_CHAIN; /* no byte of any busy file can be a settings slot */
        const uint32_t sector = p->dataStart + (cluster - 2) * p->secPerClus;
        for (uint32_t i = 0; i < used; ++i)
            if (map->sectors[i] == sector) return HPB_CHAIN; /* loop or crosslink */
        for (uint32_t i = 0; i < p->secPerClus && used < HGS_STORE_SECTORS; ++i)
            map->sectors[used++] = sector + i;
        uint32_t next;
        int error = fatEntry(p, &reader, 0, cluster, &next);
        if (error) return error;
        for (uint32_t copy = 1; copy < p->numFats; ++copy) {
            uint32_t other;
            error = fatEntry(p, &reader, copy, cluster, &other);
            if (error) return error;
            if (next != other) return HPB_FAT_COPY;
        }
        const uint32_t end = p->entryBytes == 4 ? 0x0FFFFFF8u : 0xFFF8u;
        if (used == HGS_STORE_SECTORS) {
            if (next < end) return HPB_CHAIN; /* exact preallocated length */
        } else if (next >= end) return HPB_CHAIN;
        cluster = next;
    }
    map->crc = hpbSettingsMapCrc(map);
    map->magic = HGS_MAP_MAGIC;
    return HPB_OK;
}
#endif
