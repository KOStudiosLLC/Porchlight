#pragma once
#ifndef __MY_SDMMC_ASYNC_H__
#define __MY_SDMMC_ASYNC_H__

#include <nds/ndstypes.h>

/*
 * ARM7 half of the asynchronous card reader (round 18b, ds/async_card_design.md section 2.2).
 *
 * The transfer does NOT run to completion inside the IPC_SYNC interrupt: libnds's ARM7
 * dispatcher does not re-enable nesting, so a multi-chunk drain there would hold maxmod's
 * TIMER0 off for the whole drain. It runs from the ARM7's main loop instead, one bounded
 * chunk at a time, and the doorbell only wakes the halt.
 *
 * Serialisation with libfat's synchronous reads falls out of the hardware rather than out of
 * a priority slot: a chunk runs inside enterCriticalSection(), so IRQ_IPC_SYNC cannot be
 * taken while one is in flight, and the moment the chunk ends the pending doorbell fires and
 * my_sdmmcHandler() serves the synchronous read inline exactly as it does today. So a
 * synchronous read waits at most one chunk, and the card is always idle when the handler
 * runs because every chunk is a complete CMD18 with its auto-CMD12.
 */

// IPC_SYNC values. 0-7 are the existing sdmmc commands (my_sd.c).
#define SDMMC_ASYNC_ARM 8    // sharedAddr[0] = mailbox address, 0 to disarm
#define SDMMC_ASYNC_KICK 9   // nothing to do but wake the main loop

#ifdef __cplusplus
extern "C" {
#endif

// Point the engine at the ARM9's mailbox, or 0 to stop it dead.
void my_sdmmc_async_arm(u32 mailboxAddress);

// Is there a queued entry the main loop should be draining?
bool my_sdmmc_async_hasWork(void);

// Transfer at most one chunk. Bounded; interrupts are only off for that one chunk.
void my_sdmmc_async_drainChunk(void);

// True when the engine may run at all: DSi SD, not a DLDI blob.
bool my_sdmmc_async_allowed(void);
// Does the card that was set up at the start still answer to its address? One taken out does not, nor does one put back in or
// changed (it has none yet). In no interrupt; nothing may be under way.
bool my_sdmmc_sdcard_answers(void);

#ifdef __cplusplus
}
#endif

#endif
