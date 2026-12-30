// my_sdmmc.h MUST come before <nds.h>: libnds's own nds/arm7/sdmmc.h uses the same
// __SDMMC_H__ include guard, so including nds.h first silently turns this header into a
// no-op and every call through it becomes an implicit declaration.
#include "my_sdmmc.h"

#include "my_sdmmc_async.h"

#include <nds.h>

#include "cardRunMailbox.h"
#include "common/sdMailbox.h"

static CardRunMailbox *mb = NULL;

// Word 11 of the shared block is how this core tells the ARM9 whether it is
// still holding a pointer into ARM9 memory. It lives in the shared block and
// not in the ARM9's mailbox on purpose: the mailbox is the thing being handed
// back, and at a game launch the loader is copied straight over it, so the
// answer has to survive in memory nobody hands on.
//
// The ARM9 may only reuse or release that memory after it has read DISOWNED
// here. That is a real guarantee rather than a hope because of two things
// together: this word is published from inside my_sdmmcHandler()'s
// interrupts-off section, and a drain chunk now runs entirely with interrupts
// off - so the handler can only ever run BETWEEN chunks, never inside one.
// After it publishes DISOWNED and drops the pointer, no write into the ARM9's
// mailbox can follow, because the only code that writes there reads the pointer
// again at entry and finds it null.
static void publishOwnership(u32 state) { SDMB_ARM7_WORD(SDMB_WORD_ASYNC) = state; }

void my_sdmmc_async_arm(u32 mailboxAddress) {
	if (mailboxAddress == 0) {
		// Disarm. Drop the pointer first, then say so. This runs with interrupts
		// off inside the sdmmc handler, and a chunk cannot be in flight while it
		// does (see publishOwnership), so DISOWNED means exactly what it says.
		mb = NULL;
		publishOwnership(SDMB_ASYNC_DISOWNED);
		return;
	}
	CardRunMailbox *m = (CardRunMailbox *)mailboxAddress;
	// The ARM9 stamps the magic before it sends the doorbell, so a stray or stale value in
	// sharedAddr[0] cannot turn some other page of main RAM into a DMA target.
	if (m->magic != CARDRUN_MB_MAGIC) return;
	if (!my_sdmmc_async_allowed()) return;
	m->tail = m->head;          // start clean: nothing from a previous arm is owed
	m->curDone = 0;
	m->busy = 0;
	m->errorSeq = 0;
	m->errorCode = 0;
	m->chunksDone = 0;
	m->sectorsDone = 0;
	mb = m;
	// Say we hold it before the ARM9 is told the arm succeeded, so the ARM9 can
	// never see an acknowledged arm with this core still reading DISOWNED.
	publishOwnership(SDMB_ASYNC_HELD);
	m->ack = CARDRUN_MB_MAGIC;   // last: the ARM9 treats this as "the engine has it"
}

// `mb` is written from the IPC_SYNC interrupt, which can fire between any two instructions
// of the drain. Every function here takes ONE copy of it and works from that, so the engine
// cannot be handed a null pointer half way through its own bookkeeping.
//
// The magic is checked as well as the pointer, and that is the load-bearing half: the ARM9
// disarms by zeroing magic in memory, because IPC_SendSync's command field is four bits that
// the next send overwrites, so a disarm doorbell can be swallowed before the ARM7 ever takes
// the interrupt. Memory cannot be swallowed. Without this, a swallowed ARM(0) leaves the
// engine holding a live pointer into main RAM across a launch, and a late write lands on top
// of the loader nds-bootstrap has just copied there.
bool my_sdmmc_async_hasWork(void) {
	CardRunMailbox *m = mb;
	return m != NULL && m->magic == CARDRUN_MB_MAGIC && m->armed && m->head != m->tail;
}

void my_sdmmc_async_drainChunk(void) {
	// Interrupts are off for the WHOLE of this function, not just the transfer.
	// That is what makes the ARM9's disarm safe: my_sdmmc_async_arm() runs in the
	// sdmmc interrupt handler, so with this bracket it can only run between
	// chunks, never between the pointer being read here and the last write
	// through it below. The transfer already held interrupts off for its own
	// duration and it dominates by orders of magnitude - the bookkeeping added
	// to that window is a few dozen instructions.
	int oldIME = enterCriticalSection();

	CardRunMailbox *m = mb;
	if (!m || m->magic != CARDRUN_MB_MAGIC || !m->armed || m->head == m->tail) {
		leaveCriticalSection(oldIME);
		return;
	}

	// busy brackets the WHOLE of this function, not just the transfer. The ARM9 cancels by
	// writing cancelSeq and then waiting for busy to clear, and that is only a real
	// guarantee - no write can land in a buffer the ARM9 has since reused - if busy also
	// covers the window between reading cancelSeq and starting the transfer.
	m->busy = 1;

	CardRunMbReq *r = &m->req[m->tail % CARDRUN_MB_SLOTS];

	// Cancelled, or nonsense the ARM9 should never have published: drop it whole. A request
	// that is dropped never reaches completedSeq, so the ARM9 can never mistake it for done.
	if (r->seq <= m->cancelSeq || r->sectors == 0 || r->dst == 0) {
		if (r->sectors == 0 || r->dst == 0) {
			m->errorSeq = r->seq;
			m->errorCode = CARDRUN_MB_ERR_BADREQ;
		}
		m->curDone = 0;
		m->tail = m->tail + 1;
		m->busy = 0;
		leaveCriticalSection(oldIME);
		return;
	}

	u32 chunk = m->chunkSectors;
	if (chunk < CARDRUN_MB_CHUNK_MIN) chunk = CARDRUN_MB_CHUNK_MIN;
	if (chunk > CARDRUN_MB_CHUNK_MAX) chunk = CARDRUN_MB_CHUNK_MAX;

	u32 left = r->sectors - m->curDone;
	if (left > chunk) left = chunk;

	// One complete CMD18 with its auto-CMD12, interrupts off for exactly its duration - the
	// same window libfat's 8-sector page read takes today. Nothing else on the ARM7 is
	// delayed for longer than this, and the card is idle again by the time IME comes back,
	// which is what lets my_sdmmcHandler() serve a synchronous read the instant it does.
	int err = my_sdmmc_sdcard_readsectors(r->lba + m->curDone, left,
	                                      (void *)(r->dst + m->curDone * 512));

	m->chunksDone = m->chunksDone + 1;
	m->sectorsDone = m->sectorsDone + left;

	if (err) {
		m->errorSeq = r->seq;
		m->errorCode = CARDRUN_MB_ERR_CARD;
		m->curDone = 0;
		m->tail = m->tail + 1;    // stop on this entry; the ARM9 disarms on the error
		m->busy = 0;
		leaveCriticalSection(oldIME);
		return;
	}

	m->curDone = m->curDone + left;
	if (m->curDone >= r->sectors) {
		m->curDone = 0;
		m->tail = m->tail + 1;
		m->completedSeq = r->seq;  // last, so the ARM9 never sees done before the bytes
	}
	m->busy = 0;
	leaveCriticalSection(oldIME);
}
