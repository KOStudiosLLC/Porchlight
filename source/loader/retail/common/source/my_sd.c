#ifndef _NO_SDMMC
#include "my_disc_io.h"
#include "my_sdmmc.h"

#ifdef CARD_AGAIN
extern int home_sdmmc_ready(void), home_sdmmc_wait(void), home_sdmmc_lost(void);
extern void home_sdmmc_stop(void);
extern struct mmcdevice handleSD;

/* A transfer that does not end well is done again. The controller says so; of a write the card itself as well (home_sdmmc_lost). The card may then
 * still be sending, wait for data or be busy with itself: it is stopped and has half a second to be ready; one that does not answer at all has been
 * asked that often in no time, and one that keeps the controller waiting has had that long with the first question. Four tries. From then on a
 * transfer gets one, and only if the card is ready, until one goes well: a card that is gone costs the game hardly more than it did. */
static bool gone = false;
/* The read that goes on beside the game (count 0: none). Controller and handleSD know the last request alone; the read is done again from here. Nothing else
 * begins before it has come to its end: that would take the end from it, and the controller may report it while the channel still fetches the last block. */
static struct { sec_t sector, count; void* to; } beside;
bool my_sdio_check_command(int cmd);
static bool __attribute__((noinline)) cardTransfer(const bool write, const sec_t sector, const sec_t numSectors, void* buffer, const u32 startOffset, const u32 endOffset) {
	while (!my_sdio_check_command(0x33C12));
	if (gone) { home_sdmmc_stop(); if (!home_sdmmc_ready()) return false; }     // (it also sets the controller back)
	for (int tries = 4; tries; tries--) {
		if (!(write ? my_sdmmc_sdcard_writesectors(sector, numSectors, buffer) || home_sdmmc_lost()
				: numSectors ? my_sdmmc_sdcard_readsectors(sector, numSectors, buffer)
				: my_sdmmc_sdcard_readsector(sector, buffer, startOffset, endOffset))) {
			gone = false;
			return true;
		}
		home_sdmmc_stop();
		if (gone) return false;
		(void)home_sdmmc_wait();
	}
	gone = true;
	return false;
}
#endif

/*-----------------------------------------------------------------
startUp
Initialize the interface, geting it into an idle, ready state
returns true if successful, otherwise returns false
-----------------------------------------------------------------*/
bool my_sdio_Startup(void) {
	#ifdef DEBUG
	nocashMessage("startup internal");
	#endif
	sdmmc_init();
	return SD_Init() == 0;
}

/*-----------------------------------------------------------------
isInserted
Is a card inserted?
return true if a card is inserted and usable
-----------------------------------------------------------------*/
bool my_sdio_IsInserted(void) {
	#ifdef DEBUG
	nocashMessage("isInserted internal");
	#endif
	return true;
}

/*-----------------------------------------------------------------
readSector
Read 1 512-byte sized sectors from the card into "buffer", 
starting at "sector". 
The buffer may be unaligned, and the driver must deal with this correctly.
return true if it was successful, false if it failed for any reason
-----------------------------------------------------------------*/
bool my_sdio_ReadSector(sec_t sector, void* buffer, u32 startOffset, u32 endOffset) {
	#ifdef DEBUG
	nocashMessage("readSector internal");
	#endif
	#ifdef CARD_AGAIN
	return cardTransfer(false, sector, 0, buffer, startOffset, endOffset);
	#else
	return my_sdmmc_sdcard_readsector(sector, buffer, startOffset, endOffset) == 0;
	#endif
}

/*-----------------------------------------------------------------
readSectors
Read "numSectors" 512-byte sized sectors from the card into "buffer", 
starting at "sector". 
The buffer may be unaligned, and the driver must deal with this correctly.
return true if it was successful, false if it failed for any reason
-----------------------------------------------------------------*/
bool my_sdio_ReadSectors(sec_t sector, sec_t numSectors, void* buffer) {
	#ifdef DEBUG
	nocashMessage("readSectors internal");
	#endif
	#ifdef CARD_AGAIN
	return cardTransfer(false, sector, numSectors, buffer, 0, 0);
	#else
	return my_sdmmc_sdcard_readsectors(sector, numSectors, buffer) == 0;
	#endif
}

/*-----------------------------------------------------------------
readSectors
Read "numSectors" 512-byte sized sectors from the card into "buffer", 
starting at "sector". 
The buffer may be unaligned, and the driver must deal with this correctly.
return true if it was successful, false if it failed for any reason
-----------------------------------------------------------------*/
int my_sdio_ReadSectors_nonblocking(sec_t sector, sec_t numSectors, void* buffer) {
	#ifdef DEBUG
	nocashMessage("my_sdio_ReadSectors_nonblocking");
	#endif
	#ifdef CARD_AGAIN
	beside.sector = sector;
	beside.count = numSectors;
	beside.to = buffer;
	#endif
	return my_sdmmc_sdcard_readsectors_nonblocking(sector, numSectors, buffer);
}

bool  my_sdio_check_command(int cmd) {
	#ifdef DEBUG
	nocashMessage("my_sdio_check_command");
	#endif
	#ifdef CARD_AGAIN
	/* A read that went on beside the game and broke off is done again here. */
	const sec_t count = beside.count;
	if (!count) return true;                     // (seen to already: something else was to begin)
	if (!my_sdmmc_sdcard_check_command(cmd)) return false;
	beside.count = 0;
	if (handleSD.error & 4) {
		home_sdmmc_stop();
		cardTransfer(false, beside.sector, count, beside.to, 0, 0);
	} else gone = false;
	return true;
	#else
	return my_sdmmc_sdcard_check_command(cmd);
	#endif
}

/*-----------------------------------------------------------------
writeSectors
Write "numSectors" 512-byte sized sectors from "buffer" to the card, 
starting at "sector".
The buffer may be unaligned, and the driver must deal with this correctly.
return true if it was successful, false if it failed for any reason
-----------------------------------------------------------------*/
bool my_sdio_WriteSectors(sec_t sector, sec_t numSectors, const void* buffer) {
	#ifdef DEBUG
	nocashMessage("writeSectors internal");
	#endif
	#ifdef CARD_AGAIN
	return cardTransfer(true, sector, numSectors, (void*)buffer, 0, 0);
	#else
	return my_sdmmc_sdcard_writesectors(sector, numSectors, buffer) == 0;
	#endif
}


/*-----------------------------------------------------------------
clearStatus
Reset the card, clearing any status errors
return true if the card is idle and ready
-----------------------------------------------------------------*/
bool my_sdio_ClearStatus(void) {
	#ifdef DEBUG
	nocashMessage("clearStatus internal");
	#endif
	return true;
}

/*-----------------------------------------------------------------
shutdown
shutdown the card, performing any needed cleanup operations
Don't expect this function to be called before power off, 
it is merely for disabling the card.
return true if the card is no longer active
-----------------------------------------------------------------*/
bool my_sdio_Shutdown(void) {
	#ifdef DEBUG	
	nocashMessage("shutdown internal");
	#endif	
	return true;
}

const NEW_DISC_INTERFACE __myio_dsisd = {
	DEVICE_TYPE_DSI_SD,
	FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE,
	(FN_MEDIUM_STARTUP)&my_sdio_Startup,
	(FN_MEDIUM_ISINSERTED)&my_sdio_IsInserted,
    (FN_MEDIUM_READSECTOR)&my_sdio_ReadSector,
	(FN_MEDIUM_READSECTORS)&my_sdio_ReadSectors,
    (FN_MEDIUM_READSECTORS_NONBLOCKING)&my_sdio_ReadSectors_nonblocking,
    (FN_MEDIUM_CHECK_COMMAND)&my_sdio_check_command,
	(FN_MEDIUM_WRITESECTORS)&my_sdio_WriteSectors,
	(FN_MEDIUM_CLEARSTATUS)&my_sdio_ClearStatus,
	(FN_MEDIUM_SHUTDOWN)&my_sdio_Shutdown
};
#endif