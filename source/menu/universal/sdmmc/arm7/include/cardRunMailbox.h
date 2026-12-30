#pragma once
#ifndef __CARDRUN_MAILBOX_H__
#define __CARDRUN_MAILBOX_H__

#include <nds/ndstypes.h>

/*
 * The one structure the ARM9 and the ARM7 both see, for the asynchronous card reader
 * (round 18b of ds/async_card_design.md, section 2.5).
 *
 * It lives in the ARM9's BSS and the ARM9 hands its address to the ARM7 once, through the
 * sdmmc driver's own IPC_SYNC doorbell. Deliberately NOT in the 0x02FFFA00 block: the ARM9
 * reaches that at 0x0CFFFA00 on a DSi while the ARM7 hardcodes 0x02FFFA00 (my_sd.c:29,
 * my_sdmmc.c:637), the DLDI marker lives at 0x02FFFA04, and the rest of that page is
 * shared-work-area territory this codebase does not own.
 *
 * CACHE RULE, and it is the whole reason for the layout:
 *
 *   bytes [0, CARDRUN_MB_SPLIT)     ARM9 writes, ARM7 reads   - ARM9 DC_FlushRange()s it
 *   bytes [CARDRUN_MB_SPLIT, end)   ARM7 writes, ARM9 reads   - ARM9 DC_InvalidateRange()s it
 *
 * The split is 32-byte aligned and the struct is 32-byte aligned, so the two directions
 * never share an ARM9 cache line and no invalidate can ever throw away a write. The ARM7
 * has no data cache, so it needs no maintenance of its own.
 *
 * Ordering is strictly FIFO and sequence numbers are monotonic, so "is request h done" is
 * "h <= completedSeq" and there is no slot-reuse hazard.
 */

// Request slots. One ARM9-level read of a fragmented file becomes one entry per run, so
// this also bounds how fragmented a single read may be before it is refused.
#define CARDRUN_MB_SLOTS 16

// Sectors per driver call = the ARM7's longest interrupts-off window. See cardRun.h.
#define CARDRUN_MB_CHUNK_MIN 8
#define CARDRUN_MB_CHUNK_MAX 32

#define CARDRUN_MB_MAGIC 0x43524E31   // 'CRN1'

// Error codes the ARM7 publishes in errorCode.
#define CARDRUN_MB_ERR_CARD 1
#define CARDRUN_MB_ERR_BADREQ 2

typedef struct {
	u32 seq;         // monotonic; the ARM9 fills this last
	u32 lba;         // absolute first sector
	u32 sectors;     // sectors in this entry (one contiguous run segment)
	u32 dst;         // main-RAM destination, 32-byte aligned
} CardRunMbReq;

typedef struct {
	/* ---- ARM9 writes, ARM7 reads ---------------------------------------------- */
	vu32 magic;              // CARDRUN_MB_MAGIC once the ARM9 has initialised it
	vu32 armed;              // 0 = the ARM7 must not start anything new
	vu32 head;               // requests published (index into req[], free-running)
	vu32 cancelSeq;          // drop every request whose seq <= this
	vu32 chunkSectors;       // sectors per driver call
	vu32 pad0[3];            // -> 32 bytes
	CardRunMbReq req[CARDRUN_MB_SLOTS];

	/* ---- ARM7 writes, ARM9 reads ---------------------------------------------- */
	vu32 completedSeq;       // every seq <= this has been fully transferred
	vu32 tail;               // requests the ARM7 has finished with (head - tail = depth)
	vu32 curDone;            // sectors of the current entry already transferred
	vu32 busy;               // 1 while a chunk is actually in flight on the card
	vu32 errorSeq;           // the request that failed, 0 if none
	vu32 errorCode;          // CARDRUN_MB_ERR_*
	vu32 chunksDone;         // CMD18s the engine has issued
	vu32 sectorsDone;        // sectors those moved. The ARM9's own counters cannot see
	                         // these, because the engine never goes through my_sd.c.
	vu32 ack;                // the ARM7 stamps CARDRUN_MB_MAGIC here when it takes the arm;
	                         // without it a refused arm would look exactly like a wedged
	                         // ARM7 and cost the watchdog's half second to notice
	vu32 pad1[7];            // -> 64 bytes, and room for the next round
} CardRunMailbox;

// Offset of the first byte the ARM7 writes. Must stay a multiple of 32.
#define CARDRUN_MB_SPLIT (32 + CARDRUN_MB_SLOTS * 16)

#endif
