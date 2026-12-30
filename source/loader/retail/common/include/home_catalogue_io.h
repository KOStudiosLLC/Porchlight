#ifndef HOME_CATALOGUE_IO_H
#define HOME_CATALOGUE_IO_H
#include <stdint.h>
#include <stddef.h>
#include "home_data.h"

/* Normal SD/NTR IGM only; the existing full 40KiB swap owns this final tail.
 * Loader writes cluster/length once before launch. ARM9 owns offset/requested/
 * sequence while idle; ARM7 owns status/transferred/response/completedSequence.
 * No request contains a destination address. One request may be outstanding.
 * On entry ARM9 must wait until ARM7 replaces sharedAddr[5]=REDY with keys
 * before posting HCIO, so ARM7 first enters its MENU command loop.
 * Flush enclosing ARM9 cache lines before HCIO and invalidate after MENU;
 * do not modify this record or the shared HomeData cache line while pending. */
#define HOME_CATALOGUE_IO_OFFSET (HOME_DATA_OFFSET + sizeof(HomeData))
#define HOME_CATALOGUE_IO_MAGIC 0x31494348u /* HCI1 */
#define HOME_CATALOGUE_IO_VERSION 1u
#define HOME_CATALOGUE_IO_COMMAND 0x4F494348u /* HCIO, sharedAddr[4] */
#define HOME_CATALOGUE_IO_CAPACITY 128u
#define HOME_CATALOGUE_IO_MAX_FILE_BYTES 2195520u /* SHC1 maximum */

enum HomeCatalogueIoStatus {
    HOME_CATALOGUE_IO_IDLE = 0,
    HOME_CATALOGUE_IO_BUSY = 1,
    HOME_CATALOGUE_IO_OK = 2,
    HOME_CATALOGUE_IO_EOF = 3, /* Valid prefix of requested bytes, possibly zero. */
    HOME_CATALOGUE_IO_BAD_ABI = 4,
    HOME_CATALOGUE_IO_UNAVAILABLE = 5,
    HOME_CATALOGUE_IO_BAD_REQUEST = 6,
    HOME_CATALOGUE_IO_RANGE = 7,
    HOME_CATALOGUE_IO_READ_ERROR = 8
};
typedef struct HomeCatalogueIo {
    uint32_t magic;
    uint16_t version, bytes;
    uint32_t fileCluster, fileBytes;
    uint32_t offset, sequence, completedSequence, status;
    uint16_t requested, transferred;
    uint32_t reserved;
    uint8_t response[HOME_CATALOGUE_IO_CAPACITY];
} HomeCatalogueIo;

typedef char HomeCatalogueIoSizeCheck[(sizeof(HomeCatalogueIo)==168)?1:-1];
typedef char HomeCatalogueIoTailCheck[(HOME_CATALOGUE_IO_OFFSET+sizeof(HomeCatalogueIo)==40u*1024u)?1:-1];
typedef char HomeCatalogueIoPayloadCheck[(offsetof(HomeCatalogueIo,response)==40)?1:-1];

/* ARM9 uses a nonzero sequence different from completedSequence. Completion
 * stores payload/count/status first, completedSequence last, then the existing
 * ARM7 command loop restores MENU. Errors always complete without changing
 * Resume commands. READ_ERROR exposes no partial payload; EOF does. */
void homeCatalogueIoBegin(void);
void homeCatalogueIoHandle(void);
#endif
