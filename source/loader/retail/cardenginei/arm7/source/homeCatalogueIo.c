#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO && !defined(TWLSDK) && !defined(B4DS)
#include <nds/ndstypes.h>
#include "locations.h"
#include "home_catalogue_io.h"
#include "my_fat.h"

extern u32 valueBits;
extern u8 consoleModel;
static aFile catalogueFile;
static u32 catalogueCluster, catalogueBytes, beginStatus;
// Four guard words followed by a 1KiB owned stack. The assembly entry switches
// before any push, so catalogue FAT/SD calls never extend the game IRQ stack.
u32 homeCatalogueIoStack[260] __attribute__((aligned(8)));

static volatile HomeCatalogueIo* catalogueRecord(void) {
    return (volatile HomeCatalogueIo*)(INGAME_MENU_LOCATION + HOME_CATALOGUE_IO_OFFSET);
}
static bool validAbi(const volatile HomeCatalogueIo* io) {
    return io->magic == HOME_CATALOGUE_IO_MAGIC && io->version == HOME_CATALOGUE_IO_VERSION
        && io->bytes == sizeof(HomeCatalogueIo) && io->reserved == 0;
}
void homeCatalogueIoBegin(void) {
    volatile HomeCatalogueIo* io = catalogueRecord();
    for (unsigned i=0;i<260;++i)
        homeCatalogueIoStack[i] = i<4 ? 0x43415453u : 0xA5A5A5A5u;
    catalogueCluster = catalogueBytes = 0;
    beginStatus = HOME_CATALOGUE_IO_UNAVAILABLE;
    // Existing normal CE7 flags: game/save flashcart bits0/1, DSiSD bit5,
    // bootstrap flashcart bit19. No second-card filesystem is selected.
    if (consoleModel != 0 || !(valueBits & (1u<<5))
        || (valueBits & ((1u<<0)|(1u<<1)|(1u<<19)))) return;
    if (!validAbi(io)) { beginStatus = HOME_CATALOGUE_IO_BAD_ABI; return; }
    if (io->fileCluster < 2 || io->fileCluster >= 0x0FFFFFF0u
        || io->fileBytes < 64 || io->fileBytes > HOME_CATALOGUE_IO_MAX_FILE_BYTES) return;
    catalogueCluster = io->fileCluster;
    catalogueBytes = io->fileBytes;
    getFileFromCluster(&catalogueFile,catalogueCluster,false);
    beginStatus = HOME_CATALOGUE_IO_OK;
}
void homeCatalogueIoHandleBody(void) {
    volatile HomeCatalogueIo* io = catalogueRecord();
    const u32 sequence = io->sequence, offset = io->offset;
    const u16 requested = io->requested;
    const u32 previous = io->completedSequence;
    u32 status = beginStatus;
    io->status = HOME_CATALOGUE_IO_BUSY;
    io->transferred = 0;
    for (unsigned i=0;i<HOME_CATALOGUE_IO_CAPACITY;++i) io->response[i]=0;
    if (!validAbi(io)) status = HOME_CATALOGUE_IO_BAD_ABI;
    else if (status == HOME_CATALOGUE_IO_OK) {
        if (io->fileCluster != catalogueCluster || io->fileBytes != catalogueBytes)
            status = HOME_CATALOGUE_IO_UNAVAILABLE;
        else if (!sequence || sequence == previous || !requested || requested > HOME_CATALOGUE_IO_CAPACITY)
            status = HOME_CATALOGUE_IO_BAD_REQUEST;
        else if (offset > catalogueBytes) status = HOME_CATALOGUE_IO_RANGE;
        else {
            const u32 remaining = catalogueBytes-offset;
            const u32 count = requested < remaining ? requested : remaining;
            status = count < requested ? HOME_CATALOGUE_IO_EOF : HOME_CATALOGUE_IO_OK;
            if (count) {
                // ARM7 owns this fixed response until status/sequence and MENU
                // are published. Avoid borrowing 128 more bytes of game stack.
                const u32 read = fileRead((char*)io->response,&catalogueFile,offset,count);
                if (read != count) {
                    for (unsigned i=0;i<HOME_CATALOGUE_IO_CAPACITY;++i) io->response[i]=0;
                    status = HOME_CATALOGUE_IO_READ_ERROR;
                } else io->transferred=count;
            }
        }
    }
    io->status = status;
    io->completedSequence = sequence;
}
#endif
