#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO && !defined(B4DS) && !defined(HOME_SERVED_READ)   /* the payload is the client there */
#include <nds/ndstypes.h>
#include "home_catalogue_io.h"
#include "homeCatalogueClient.h"
#include "locations.h"
extern vu32 *volatile sharedAddr;
void DC_InvalidateRange(const void *, u32);
void DC_FlushRange(const void *, u32);
#define MENU_COMMAND 0x554E454Du
#define IO_ADDRESS (INGAME_MENU_LOCATION + HOME_CATALOGUE_IO_OFFSET)
#define CACHE_START (IO_ADDRESS & ~31u)
#define CACHE_BYTES ((INGAME_MENU_LOCATION + 0xA000u) - CACHE_START)
static uint32_t pendingSequence;
static uint16_t pendingLength;

bool homeCatalogueReadStart(uint32_t offset, uint16_t length) {
    if (pendingSequence || sharedAddr[4] != MENU_COMMAND ||
        !length || length > HOME_CATALOGUE_IO_CAPACITY) return false;
    DC_InvalidateRange((void *)CACHE_START, CACHE_BYTES);
    volatile HomeCatalogueIo *p = (void *)IO_ADDRESS;
    uint32_t sequence = p->completedSequence + 1;
    if (!sequence) sequence = 1;
    p->offset = offset;
    p->requested = length;
    p->sequence = sequence;
    pendingSequence = sequence;
    pendingLength = length;
    DC_FlushRange((void *)CACHE_START, CACHE_BYTES);
    sharedAddr[4] = HOME_CATALOGUE_IO_COMMAND;
    return true;
}

int homeCatalogueReadPoll(void *destination, uint16_t capacity, uint16_t *copied) {
    if (copied) *copied = 0;
    if (!pendingSequence) return HOME_CATALOGUE_IO_BAD_REQUEST;
    if (sharedAddr[4] != MENU_COMMAND) return HOME_CATALOGUE_PENDING;
    DC_InvalidateRange((void *)CACHE_START, CACHE_BYTES);
    const volatile HomeCatalogueIo *p = (void *)IO_ADDRESS;
    if (p->completedSequence != pendingSequence) return HOME_CATALOGUE_PENDING;
    pendingSequence = 0;
    const uint16_t count = p->transferred;
    const uint32_t status = p->status;
    if (count > pendingLength || count > capacity ||
        (count && !destination) || status > HOME_CATALOGUE_IO_READ_ERROR ||
        status < HOME_CATALOGUE_IO_OK ||
        (status == HOME_CATALOGUE_IO_OK && count != pendingLength) ||
        (status != HOME_CATALOGUE_IO_OK && status != HOME_CATALOGUE_IO_EOF && count))
        return HOME_CATALOGUE_IO_BAD_ABI;
    for (uint16_t i = 0; i < count; ++i) ((uint8_t *)destination)[i] = p->response[i];
    if (copied) *copied = count;
    return status;
}
#endif
