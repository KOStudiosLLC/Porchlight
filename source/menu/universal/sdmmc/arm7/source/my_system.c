/*---------------------------------------------------------------------------------

  Copyright (C) 2005 - 2010
    Michael Noland (joat)
	Jason Rogers (Dovoto)
	Dave Murphy (WinterMute)

  This software is provided 'as-is', without any express or implied
  warranty.  In no event will the authors be held liable for any
  damages arising from the use of this software.

  Permission is granted to anyone to use this software for any
  purpose, including commercial applications, and to alter it and
  redistribute it freely, subject to the following restrictions:

  1.  The origin of this software must not be misrepresented; you
      must not claim that you wrote the original software. If you use
      this software in a product, an acknowledgment in the product
      documentation would be appreciated but is not required.
  2.  Altered source versions must be plainly marked as such, and
      must not be misrepresented as being the original software.
  3.  This notice may not be removed or altered from any source
      distribution.

---------------------------------------------------------------------------------*/
#include <nds/ndstypes.h>
#include <nds/system.h>
#include <nds/interrupts.h>
#include <nds/bios.h>
// nds/arm7/clock.h genuinely does not exist in modern libnds (confirmed
// absent). This file never actually used anything from it (confirmed by
// grep - no "clock"/"Clock" identifier anywhere else in this file); its
// only real callers (resyncClock()/initClockIRQ(), now rtcSyncTime()/
// rtcInit()) live in arm7/source/main.c, already fixed there. Removed as
// dead weight, not replaced.
#include "common/legacyFifoCompat.h"
#include "common/sdMailbox.h"
#include <nds/arm7/i2c.h>

#ifdef SDMMC_USE_FIFO
void my_sdmmcMsgHandler(int bytes, void *user_data);
void my_sdmmcValueHandler(u32 value, void* user_data);
#else
void my_sdmmcHandler();
#endif

// powerValueHandler/firmwareMsgHandler (FIFO_PM/FIFO_FIRMWARE) removed:
// both were forward-declared here but never DEFINED anywhere in this
// project - they relied on stock libnds's own internal implementations
// (part of the classic installSystemFIFO()), which are gone entirely in
// modern libnds/Calico along with the FIFO_PM/FIFO_FIRMWARE protocol
// itself. FIFO_PM's only real sender (ARM9's sleep-disable request) now
// calls calico/nds/pm.h's pmSetSleepAllowed() directly instead (see
// mainAll.cpp) - no ARM7-side relay needed any more. FIFO_FIRMWARE had NO
// sender anywhere in this project (confirmed by grep) - it only ever
// served the OLD stock ARM9 readFirmware()'s own internal FIFO relay,
// which modern ARM9 readFirmware() no longer uses either (it now calls
// pmReadNvram() directly - nds/system.h). Removed as genuinely dead
// infrastructure on both counts, not replaced.
//---------------------------------------------------------------------------------
void my_installSystemFIFO(void) {
//---------------------------------------------------------------------------------

	//if (isDSiMode() || (REG_SCFG_EXT & BIT(18))) {
	#ifdef SDMMC_USE_FIFO
	fifoSetValue32Handler(FIFO_SDMMC, my_sdmmcValueHandler, 0);
	fifoSetDatamsgHandler(FIFO_SDMMC, my_sdmmcMsgHandler, 0);
	#else
	// Start from a clean, known mailbox BEFORE the doorbell interrupt can be
	// taken. Shared RAM survives a title launch and the return from it, so
	// without this the very first stray sync interrupt after a warm boot could
	// find a leftover word that happens to look like a request. This runs
	// before the ARM7 sends its one-shot FIFO_USER_03 status word, which is
	// what the ARM9 blocks on before it can publish anything, so it can never
	// erase a real request.
	SDMB_ARM7_WORD(SDMB_WORD_REQUEST) = SDMB_REQ_IDLE;
	SDMB_ARM7_WORD(SDMB_WORD_EXECUTED) = 0;
	SDMB_ARM7_WORD(SDMB_WORD_IGNORED) = 0;
	SDMB_ARM7_WORD(SDMB_WORD_LASTREQ) = 0;
	// This core holds no async-engine mailbox until it is handed one.
	SDMB_ARM7_WORD(SDMB_WORD_ASYNC) = SDMB_ASYNC_DISOWNED;

	irqSet(IRQ_IPC_SYNC, my_sdmmcHandler);
	irqEnable(IRQ_IPC_SYNC);
	#endif
	//}
}


