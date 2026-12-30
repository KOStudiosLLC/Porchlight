/* HOME_THEMED: load the staged HPK1 Home pack into the reserved arena once,
 * after the resident canary fill and before the game starts. Verifies the
 * whole-file CRC-32 and publishes a descriptor the in-game menu trusts. Any
 * failure leaves the pack absent; the game still boots. */
#if defined(HOME_THEMED) && defined(HOME_RESIDENT_PROOF)
#include <nds/ndstypes.h>
#include "my_fat.h"
#include "home_pack.h"

extern u32 homePackCluster, homePackBytes;
extern bool homeResidentReserved;
extern u8 bootstrapOnFlashcard;

/* Fixed arena addresses on the target; the host regression maps them. */
#ifdef HOME_PACK_HOST_TEST
uintptr_t hostAddress(uintptr_t address);
#define HPK_PTR(type, address) ((type *)hostAddress((uintptr_t)(address)))
#else
#define HPK_PTR(type, address) ((type *)(uintptr_t)(address))
#endif

static u32 crcTable[256];

static void crcInit(void) {
    for (u32 n = 0; n < 256; ++n) {
        u32 c = n;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crcTable[n] = c;
    }
}

static u32 crcRange(u32 crc, const volatile u8 *p, u32 n, u32 skipStart, u32 skipEnd) {
    for (u32 i = 0; i < n; ++i) {
        const u8 b = (i >= skipStart && i < skipEnd) ? 0 : p[i];
        crc = crcTable[(crc ^ b) & 0xFF] ^ (crc >> 8);
    }
    return crc;
}

void homePackLoad(void) {
    volatile HomePackDescriptor *d = HPK_PTR(volatile HomePackDescriptor, HOME_PACK_DESCRIPTOR_BASE);
    d->magic = 0;
    d->version = 1; d->status = HOME_PACK_ABSENT; d->bytes = 0; d->crc32 = 0; d->base = HOME_PACK_BASE;
    d->reserved[0] = 0; d->reserved[1] = 0;
    if (homeResidentReserved && homePackCluster != 0 && homePackCluster != 0xFFFFFFFF) {
        /* fileRead (retail/common/source/my_fat.c, final partial-chunk branch)
         * reports dataPos + length instead of length when the request ends
         * inside a sector, so its count is only exact for whole sectors. Packs
         * are generated sector-aligned; anything else is refused unread. */
        if (homePackBytes < HOME_PACK_PAYLOAD_OFFSET + 64 || homePackBytes > HOME_PACK_MAX_BYTES ||
            (homePackBytes & (HOME_PACK_SECTOR_BYTES - 1)) != 0) {
            d->status = HOME_PACK_BAD_SIZE;
        } else {
            aFile pack;
#ifdef HOME_PACK_TRACE
            volatile HomePackTrace *tr = HPK_PTR(volatile HomePackTrace, HOME_PACK_TRACE_BASE);
            tr->magic = 0;
            tr->version = 1;
            tr->reserved_flag = homeResidentReserved ? 1u : 0u;
            tr->onFlashcard = bootstrapOnFlashcard;
            tr->cluster = homePackCluster;
            tr->bytes = homePackBytes;
            /* The region holds the canary until the read writes it. Recording it
             * first separates "the read wrote zeros" from "nothing wrote here". */
            tr->canaryBefore = *HPK_PTR(const volatile u32, HOME_PACK_BASE);
#endif
            getFileFromCluster(&pack, homePackCluster, bootstrapOnFlashcard);
#ifdef HOME_PACK_TRACE
            tr->fileFirstCluster = pack.firstCluster;
            tr->fileCurrentCluster = pack.currentCluster;
            tr->fileCurrentOffset = pack.currentOffset;
            tr->fileFatSettings = pack.fatTableSettings;
#endif
            d->bytes = homePackBytes; /* the region written, even if the read fails */
            const u32 got = fileRead(HPK_PTR(char, HOME_PACK_BASE), &pack, 0, homePackBytes);
            const volatile u8 *p = HPK_PTR(const volatile u8, HOME_PACK_BASE);
#ifdef HOME_PACK_TRACE
            tr->got = got;
            for (unsigned i = 0; i < 8; ++i) tr->firstWordsAfter[i] = *HPK_PTR(const volatile u32, HOME_PACK_BASE + i*4);
            {   u32 nz = 0;
                for (u32 i = 0; i < 4096u; ++i) if (p[i]) ++nz;
                tr->nonZeroIn4K = nz;
            }
            /* One independent retry of sector 0 into the trace itself: if the
             * bytes arrive the second time, the first read was not given what it
             * asked for, which is a different fault from a wrong cluster. */
            {   aFile again;
                getFileFromCluster(&again, homePackCluster, bootstrapOnFlashcard);
                tr->retryGot = fileRead((char *)tr->retryWords, &again, 0, 32);
                (void)0;
            }
#endif
            if (got != homePackBytes) {
                d->status = HOME_PACK_READ_FAILED;
            } else if (*(const volatile u32 *)p != HOME_PACK_MAGIC || p[4] != 1 || p[6] != 64 ||
                       *(const volatile u32 *)(p + 8) != homePackBytes) {
                d->status = HOME_PACK_BAD_HEADER;
            } else {
                crcInit();
                const u32 stored = *(const volatile u32 *)(p + 20);
                const u32 crc = ~crcRange(0xFFFFFFFFu, p, homePackBytes, 20, 24);
                d->crc32 = crc;
                d->status = (crc == stored) ? HOME_PACK_LOADED : HOME_PACK_BAD_CRC;
            }
        }
    }
#ifdef HOME_PACK_TRACE
    {   volatile HomePackTrace *tr = HPK_PTR(volatile HomePackTrace, HOME_PACK_TRACE_BASE);
        tr->status = d->status;
        tr->magic = HOME_PACK_TRACE_MAGIC;   /* magic last: a torn trace is not valid */
    }
#endif
    d->magic = HOME_PACK_DESCRIPTOR_MAGIC; /* publish last */
}
#endif
