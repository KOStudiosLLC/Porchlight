#pragma once
#ifndef __TWILIGHTMENU_CARDRUN__
#define __TWILIGHTMENU_CARDRUN__

#include <nds/ndstypes.h>
#include <stdio.h>

/*
 * Direct sector-run reads for the preview video and the sound clip.
 *
 * Round 1 of ds/async_card_design.md: the bytes still arrive synchronously, but they no
 * longer go through libfat. libfat never asks the driver for more than one 4KB page and
 * copies every byte out of that page into the caller's buffer, so a 26KB frame read costs
 * seven page-aligned commands, 26KB of memcpy, and seven of the sixteen cache pages - and
 * the FAT and directory pages that get evicted are re-read later on the clip's path. This
 * module resolves a file to a list of contiguous sector runs once, at open, and then reads
 * whole runs straight into the caller's buffer with the same ARM7 driver libfat uses.
 *
 * What it deliberately does NOT do: touch libfat's internals. The first cluster comes from
 * stat().st_ino, which is public API and which nds_loader_arm9.c already relies on for
 * launching; the geometry comes from the MBR and the BPB, which are on-disc structures that
 * no toolchain bump can move. A self-check at every open reads the same bytes both ways and
 * compares them, and anything that disagrees disarms the whole path for that file.
 *
 * Shape: submit / poll, with a synchronous convenience wrapper. Round 18b replaces the body
 * of cardRunSubmit()/cardRunPoll() with the ARM7 queue and nothing above this line changes.
 */

#define CARDRUN_SECTOR 512

// A 4MB clip in 32KB clusters is 128 clusters, so a file that needs more than this many
// runs is fragmented far beyond anything the card has shown - refuse it and use fread.
#define CARDRUN_MAX_RUNS 128

// Sectors per driver call. The ARM7 runs the whole transfer inside one
// enterCriticalSection(), so this IS the ARM7's longest unavailable window:
//   8 = 4KB = exactly what libfat asks for today (~0.6ms) - the window that measures
//       dry 0, stalls 0, loud 99.95% over 80s, and therefore the only one with evidence
//       behind it. It is the default: rule zero is that audio never bends, and the
//       measured gain from doubling it is ~0.1ms a frame (ds/tools/card_read_cost.py).
//  16 = 8KB (~1.2ms) - the design's round-3 value. Halves the commands a frame from
//       ~7.2 to ~3.8; promote to it on an emulator or hardware run with clean audio.
//  32 = 16KB (~2.4ms) - the design's "never exceeded" ceiling, ~2.0 commands a frame.
#define CARDRUN_CHUNK_MIN 8
#define CARDRUN_CHUNK_DEFAULT 8
#define CARDRUN_CHUNK_MAX 32

// cardRunPoll() results. Negative is an error and is terminal for that request.
#define CARDRUN_DONE 0
#define CARDRUN_PENDING 1
#define CARDRUN_ERR_CARD (-1)
#define CARDRUN_ERR_RANGE (-2)
#define CARDRUN_ERR_ALIGN (-3)
#define CARDRUN_ERR_STATE (-4)
#define CARDRUN_ERR_CANCELLED (-5)
#define CARDRUN_ERR_BUSY (-6)     // no free request slot; use cardRunReadSync instead

// ARM9-level requests that may be outstanding at once. Two is the video's double buffer;
// the rest is headroom for the clip and for the prefetch ring nav adds later.
#define CARDRUN_OPS 4

typedef s32 cardRunHandle;   // >= 0 is a live request; < 0 is a refusal

struct CardRunSpan {
	u32 lba;        // absolute first sector of the run
	u32 sectors;    // sectors in the run
};

struct CardRun {
	bool armed;             // resolved and self-checked; false means "use fread"
	u32 size;               // file length in bytes, from stat()
	u32 firstCluster;       // from stat().st_ino
	u32 sectorsTotal;       // sectors the runs cover (>= ceil(size/512))
	int runCount;
	CardRunSpan run[CARDRUN_MAX_RUNS];
	// A large file on a much used card lies in more pieces than that: its owner may lend a longer list before the opening
	// (cardRunMostRuns() says how long is enough for a file of that size).
	CardRunSpan *lent = nullptr; int lentRoom = 0;
	CardRunSpan *spans() { return lent ? lent : run; }
	int room() const { return lent ? lentRoom : CARDRUN_MAX_RUNS; }
};

// True when the direct path is usable at all this session: CARD_DIRECT is on, we are in DSi
// mode running from the SD card, the ARM7 is not wrapping a DLDI blob, and the MBR/BPB
// parsed into a self-consistent FAT32 geometry. Resolves the geometry on the first call and
// caches both the answer and the failure.
bool cardRunAvailable(void);

// The most pieces a file of `bytes` can lie in on this card (0: the card is not known yet).
u32 cardRunMostRuns(u32 bytes);

// Resolve `path` (which must already be open as `f`, and must be on sd:) to a run list.
// Returns true and leaves cr->armed set only if the run list passed the self-check against
// `f`. `f`'s file position is restored before returning. On false the caller must use fread;
// cardRunLastError() says why.
bool cardRunOpen(CardRun *cr, const char *path, FILE *f);

// The same resolution and the same self-check, without the direct path's own conditions (the
// CARD_DIRECT setting, DSi mode, the card the menu runs from): for a caller that only wants the
// file's sectors and makes its own reads. Home inside a game uses it for its music, whose every
// read goes through the game's loader whatever the settings say.
bool cardRunOpenAsSectors(CardRun *cr, const char *path, FILE *f);

// Forget the run list. Safe on an unarmed context.
void cardRunClose(CardRun *cr);

// Give up on the direct path for this file only, after a runtime failure.
void cardRunDisarm(CardRun *cr);

// ---- the primitive ------------------------------------------------------------------
//
// Reads [fileOff, fileOff + bytes) of the file into `dst`, where `dst` is the address the
// byte at `fileOff` belongs at. The transfer is whole sectors, so the buffer must tolerate
// being written from `dst - (fileOff & 511)` to the end of the last sector touched - up to
// 511 bytes before `dst` and 511 after `dst + bytes`. Those bytes are always the file's own
// neighbouring bytes in their natural positions, never garbage, so a caller whose buffer is
// an affine window on the file (buffer address minus file offset constant) can ignore them.
//
// `dst - (fileOff & 511)` must be word aligned: the ARM7's PIO drain has a 5-instruction
// aligned loop and a 13-instruction unaligned one, and silently taking the slow one would
// undo the point of the round. A misaligned request is refused with CARDRUN_ERR_ALIGN.
//
// Returns 0 on any refusal or failure; the caller falls back to fread for that file.
u32 cardRunReadSync(CardRun *cr, void *dst, u32 fileOff, u32 bytes);

// The asynchronous request. It publishes into the ARM7's queue and returns immediately, and
// cardRunPoll() says PENDING until the bytes are there. If the engine could not be armed it
// performs the transfer before returning and reports it done, so a refusal costs the overlap
// and nothing else.
//
// CARD_ASYNC=0 is NOT that fallback and is NOT a same-shape A/B: with it the video reader
// never calls this at all, and reads through cardRunReadSync() one sized chunk an iteration
// exactly as round 18a did. It is a rollback to 18a, which is what makes it a safe control -
// but it means the control differs in read SIZE as well as in concurrency, and any
// comparison drawn from it has to say so.
//
// The destination rules are cardRunReadSync()'s, plus these, and they are not optional:
//   - main RAM only, never DTCM (the ARM7 cannot address it), never ITCM, never VRAM;
//   - the transfer covers whole 512-byte sectors from dst - (fileOff & 511), and that
//     address must be 32-byte aligned for an async request, not merely word aligned, so
//     that no other object can share a cache line with it;
//   - between submit and DONE the ARM9 must not read or write the buffer, INCLUDING from
//     the TIMER0 mixer interrupt - which is why the clip refills through a bounce buffer
//     rather than straight into the ring;
//   - cardRunSubmit() flushes the range and cardRunPoll() invalidates it on the DONE
//     transition, so the caller does no cache maintenance of its own.
cardRunHandle cardRunSubmit(CardRun *cr, void *dst, u32 fileOff, u32 bytes);
int cardRunPoll(cardRunHandle h);
u32 cardRunDelivered(cardRunHandle h);

// Abandon a request. Ordering is strictly FIFO, so this also abandons everything submitted
// before it. Blocks for at most one chunk (~0.6ms), which is what makes "a cancelled
// request never writes into a buffer the caller has reused" true rather than likely.
// There is no cancel-all: cardRunShutdown() is the only caller that ever wanted one, and a
// queued-sector query belongs with the background priority class that will need it.
void cardRunCancel(cardRunHandle h);

// Cancel everything, wait for the engine to go quiet, and disarm it. The only blocking call
// in the API. Must run before anything that reuses main RAM under the ARM7's feet: preview
// release, game launch, sleep, a theme or music change.
void cardRunShutdown(void);

// Once per browse-loop iteration: the watchdog that notices an ARM7 that has stopped making
// progress and takes the whole session back to the synchronous path with a log line.
void cardRunTick(void);

bool cardRunAsyncArmed(void);

// Is the engine still owed anything? True from cardRunSubmit() until the poll that sees the
// bytes land, and false at every other moment - including every case where the engine is not
// running at all: CARD_ASYNC=0, a refused arm, the watchdog's fallback to synchronous, and
// after a cancel or a shutdown, all of which quiesce the ARM7 before they return.
//
// This is what a second reader on the same card needs, and none of the other entry points
// answer it: cardRunAsyncArmed() is a property of the session, the stats counters are
// window-scoped and cardRunStatsReset() can land between a submit and its completion, and
// cardRunPoll() needs a handle only the preview owns.
//
// Free-running and side-effect-free: it reads the request table only, so cardRunStatsReset()
// cannot perturb it and calling it every browse-loop iteration costs four comparisons. It
// does not touch the mailbox either, so a request that has completed but has not been polled
// yet still reads busy. That bias is deliberate. A second reader standing down for one
// iteration longer than it had to costs nothing; the other direction is two readers in one
// iteration, which starved the clip in round 4 and stalled the video for eight seconds in
// round 16.
//
// Cancel, shutdown and the watchdog's disarm all quiesce the ARM7 before they return and all
// run on the main thread, so "cancelled but not yet quiesced" is not a state a caller can
// observe. The one honest edge: if a cancel or a shutdown times out with the ARM7 still
// inside a chunk, this reports idle while that chunk finishes. That is safe rather than
// silent - a synchronous read serialises behind the chunk in the interrupt handler anyway,
// nothing new can be queued because the engine is disarmed by then, and the timeout itself
// is written to log.txt.
bool cardRunBusy(void);

// ---- instrumentation (round 0 of the design) ----------------------------------------
//
// Every read the video and clip paths make is bracketed with a hardware timer, direct or
// fread, so the blocking cost can be read straight out of preview.log instead of estimated.
void cardRunStatsReset(void);
// Close a bracket opened with cardRunTimerTicks(): reads the timer itself, so the caller
// cannot get the 16-bit wrap arithmetic wrong.
void cardRunNoteRead(u32 startTicks, u32 startCalls, u32 bytes);
u32 cardRunTimerTicks(void);                    // free-running, 1 tick = 64 system clocks
#ifdef NAV_TEST_CARD
// TEST IMAGES ONLY (make NAV_TEST_CARD=<KB a second>; emulator, never a card): a preview's and its sound's read
// takes 3.7 ms and its bytes' time at that rate (4000 = the test DSi: its log's longest reads were 5.7 ms for
// 8 KB and 7.8 ms for 16 KB); the emulator's card answers at once.
static inline void cardRunTestWait(u32 t0, u32 bytes) {
	const u32 need = 1937 + bytes * 511 / NAV_TEST_CARD;
	while ((u32)(u16)(cardRunTimerTicks() - t0) < need) {}
}
#endif
u32 cardRunTicksToUs(u32 ticks);

u32 cardRunStatReads(void);
u32 cardRunStatBytes(void);
u32 cardRunStatUsTotal(void);
u32 cardRunStatUsMin(void);
u32 cardRunStatUsMax(void);
u32 cardRunStatCalls(void);       // EVERY CMD18 in this window: libfat's, ours, the engine's
u32 cardRunStatReadCalls(void);   // of those, the ones the video reader's own reads caused
u32 cardRunDriverCalls(void);     // free-running total, for bracketing one read
u32 cardRunStatSectors(void);
u32 cardRunStatErrors(void);
u32 cardRunStatHist(int bucket);  // 0:<1ms 1:<2ms 2:<4ms 3:<8ms 4:<16ms 5:>=16ms
#define CARDRUN_HIST_BUCKETS 6

// Round 18b: what the asynchronous engine did.
//
// `lead` is submit to the poll that saw it land - how far AHEAD of need the prefetch runs,
// NOT how long the transfer took. The video reader submits frame k+1 the moment frame k's
// bytes arrive and does not look again until k+1 is due, so a healthy lead is about one
// frame period and a lead near zero would mean the overlap had been lost.
//
// The honest measure of the transfer itself is chunks per read: the ARM9 cannot timestamp
// the ARM7's completion, and pretending otherwise is what made an earlier build report a
// 50ms "read" that was really 45ms of nobody looking.
//
// `pendingPolls` is polls that had to wait. On a prefetch that runs a frame ahead the
// correct expectation is NEAR ZERO - it means the bytes were always there when wanted. It
// is evidence that the overlap is missing only if the loop rate did not move with it.
u32 cardRunStatSubmits(void);
u32 cardRunStatCompletions(void);
u32 cardRunStatLeadUsAvg(void);
u32 cardRunStatLeadUsMax(void);
u32 cardRunStatPendingPolls(void);   // polls that said PENDING: the overlap actually won
u32 cardRunStatMaxDepth(void);       // deepest the ARM7 queue ever got
u32 cardRunStatCancels(void);
u32 cardRunStatTimeouts(void);
u32 cardRunStatChunks(void);         // driver calls the ARM7 engine made

int cardRunChunkSectors(void);
const char *cardRunLastError(void);
const char *cardRunGeometryLine(void);   // one line for the log, or the refusal reason

#endif
