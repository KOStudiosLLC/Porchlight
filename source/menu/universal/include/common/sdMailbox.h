#pragma once
#ifndef SD_MAILBOX_H
#define SD_MAILBOX_H

// The legacy shared-mailbox SD driver's request protocol, in the one place both
// CPUs read it from.
//
// WHAT WAS WRONG
// --------------
// The ARM9 published a request by writing sector/count/buffer/tag into the
// 0x02FFFA00 block and then calling IPC_SendSync(cmd). IPC_SendSync puts `cmd`
// in the low 4 bits of the inter-CPU sync register AND raises that register's
// interrupt on the ARM7. The ARM7's handler then did `switch (IPC_GetSync())` -
// it dispatched on those 4 bits and on nothing else.
//
// Those 4 bits are sticky: they keep the last command forever, and every other
// user of the same inter-CPU sync line raises the same interrupt WITHOUT
// changing them. Calico's cross-CPU mutex does this on every release, which the
// Wi-Fi packet path does constantly; the sleep/wake handshake and PXI
// handler-mask changes do it too. So any of those made the ARM7 re-run the last
// SD command, into or out of a buffer the ARM9's filesystem cache had long
// since handed to a different file.
//
// A second, worse window existed in any fix that leaves the command in the sync
// register: the ARM9 writes the parameters BEFORE IPC_SendSync sets the command
// bits, so a stray interrupt in between would run the PREVIOUS command with the
// NEW parameters - a read turning into a write of its own destination buffer.
//
// THE REQUEST PROTOCOL
// --------------------
// One word carries the command and doubles as the "a request is waiting" marker:
//
//     bits 31..16   0x5344 ('SD') - marks the word as a live request
//     bits 15.. 8   an 8-bit tag, diagnostic only (see below)
//     bits  7.. 0   the command, 0..9, the same value IPC_SendSync is given
//
//   ARM9: take ownership of the mailbox, write the parameters, then this word,
//         then ring IPC_SendSync, all in one critical section.
//   ARM7: inside the critical section its handler already takes, read this word.
//         Not a live request  -> count it as an ignored sync interrupt, restore
//                                interrupts, return, touch nothing else.
//         A live request      -> set the word back to idle (so it can never be
//                                executed twice), then dispatch on the command
//                                FROM THE WORD, never from the sync register.
//         Publish the result before restoring interrupts.
//
// Why that is enough:
//   * Nothing runs without a request, because a stray interrupt changes no
//     memory and the word is idle.
//   * A request runs exactly once, because the claim and the reset happen
//     together with interrupts off on the ARM7.
//   * No request is lost if the ARM7 is interrupted, because it cannot be
//     interrupted between the claim and the reset, and a request that arrives
//     while it is busy simply leaves the interrupt pending.
//   * The command is in the same word as the marker, so the parameters, the
//     command and the marker all become visible together.
//   * Only one ARM9 caller can have a request outstanding, because ownership is
//     a real test-and-set, not an assumption (see OWNERSHIP below). A second
//     publisher therefore cannot overwrite an unconsumed request and have its
//     result handed to the first caller.
//
// The 8-bit tag is NOT load-bearing. It exists so a log line or a debugger can
// say which request the ARM7 last ran. Nothing compares tags, so its wrap at
// 256 is harmless.
//
// OWNERSHIP AND WAITING (ARM9)
// ----------------------------
// my_sd.c holds the mailbox from before it writes the parameters until after it
// has read the result. A second caller waits a bounded time and is then refused
// and counted, rather than publishing over a live request.
//
// WORD 4 HAS EXACTLY ONE ARM9 WRITE PER REQUEST, AND THE ARM9 NEVER TAKES A
// REQUEST BACK. This is the rule the whole protocol now rests on, so it is
// worth saying plainly why. The ARM9 cannot tell whether the ARM7 is about to
// claim: any test of word 4 is stale the instant it is made, because the ARM9's
// critical section masks ARM9 interrupts and nothing else. An ARM9 that reads
// "still live" and then writes "idle" can be beaten to the claim by the ARM7
// between those two instructions, and the caller's buffer would then be handed
// back to the filesystem while the ARM7 is writing into it. There is no way to
// close that from this core, so the ARM9 does not try:
//
//   * the ARM9 writes word 4 once, inside the publish, and never again;
//   * the completion wait therefore has only two outcomes - the ARM7 answered,
//     or the driver stops for good. It never returns a failure to the caller,
//     because returning is what releases the buffer;
//   * when a deadline passes the ARM9 RE-RINGS the doorbell and keeps waiting.
//     That is safe by construction: the ARM7 acts on a doorbell only when word
//     4 is live, and claims by zeroing it with its own interrupts off, so an
//     extra doorbell can only ever start a request that is already fully
//     published - it can never run one twice and never pair a command with
//     another request's parameters. It also heals a doorbell that was genuinely
//     lost, which taking the request back never did;
//   * after a bounded number of re-rings with no answer the driver records the
//     state, says so on screen, and halts. No buffer is released.
//
// The ARM7's side of that guarantee is in my_sdmmc.c: a doorbell that arrives
// with no live request is counted as ignored and returns WITHOUT writing the
// result word, so extra doorbells cannot release a wait either.
//
// ASYNC ENGINE HANDOVER
// ---------------------
// The card's asynchronous read engine gives the ARM7 a pointer to a structure
// in the ARM9's own memory. The ARM9 may not reuse or release that memory while
// the ARM7 might still write to it - and at a game launch the loader is copied
// straight over it, so a late write lands on the next program.
//
// Word 11 is how the ARM7 says whether it is holding that pointer. It is the
// ARM7's word alone:
//
//     SDMB_ASYNC_DISOWNED  the ARM7 holds no pointer and no chunk is in flight
//     SDMB_ASYNC_HELD      the ARM7 holds the ARM9's mailbox
//
// The ARM7 publishes DISOWNED from inside its interrupts-off handler, and a
// chunk now runs entirely with interrupts off, so the handler can only run
// between chunks. DISOWNED therefore means what it says: no write into the
// ARM9's memory can follow it. The ARM9 asks for a disarm, waits a bounded time
// for DISOWNED, and only then treats the memory as its own again. If DISOWNED
// never arrives, the ARM9 keeps the memory reserved and refuses the async
// engine for the rest of the session rather than handing it on.
//
// IDLE STATE
// ----------
// The ARM7 writes the idle values before it enables the sync interrupt
// (my_system.c), which is provably before the ARM9 can publish anything: the
// ARM9's SystemDetails constructor blocks on the ARM7's one-shot FIFO_USER_03
// status word, and the ARM7 only sends that after installing this handler. That
// holds on a cold boot and on every return from a launched title.
//
// ADDRESS SAFETY AND CACHE
// ------------------------
// Words 4 and 8..11 (0x02FFFA10, and 0x02FFFA20..0x02FFFA2F) were free: no
// source file in the tree names them, no shipped binary contains them as a
// literal, and they are outside both ELFs' loaded ranges. The ARM9 must reach
// them through the driver's own `sharedAddr` pointer, never a hardcoded
// address, because my_sd.c relocates that pointer to the uncached 0x0CFFFA00
// mirror on a DSi.
//
// The direction split follows cardRunMailbox.h's rule, and for the same reason:
//
//     0x02FFFA00..0x02FFFA1F   words 0..4    the ARM9 writes (except word 3)
//     0x02FFFA20..0x02FFFA3F   words 8..11   the ARM7 writes, the ARM9 reads
//
// Words 5..7 are free: V47 used them for the ARM7's counters and V47b moved
// those onto the ARM7's own line, so nothing writes them now. They are named
// here only because they share the first cache line.
//
// Those are two separate 32-byte cache lines, so an ARM9 invalidate of the
// second can never discard an ARM9 write in the first. Word 3, the legacy
// completion word, is the one exception: it is ARM7-written but sits in the
// first line, which is how this driver has always been, and is why the ARM9's
// view of this block wants to be uncached. On a DSi that is exactly what the
// 0x0CFFFA00 redirect provides, and the only configurations this driver mounts
// on are DSi ones (systemdetails.cpp only hands it to libfat under isDSiMode()
// or !isRegularDS()), so in practice the redirect is always there.
//
// Where the redirect did NOT happen - an emulator with no 0x0C000000 alias, or
// a build that took MPU region 3 for something else - my_sd.c maintains both
// lines by hand rather than refusing to run, because refusing would take the
// card away from exactly the emulator runs this driver is verified in. Line 2
// is invalidated before it is read. Line 1 is flushed at the end of every
// publish, below, which does two things at once: it makes the request visible
// to a core that has no data cache, and it leaves the line clean, so the
// invalidate the completion wait does before each read of word 3 can never
// discard an ARM9 write. That second half is only sound because the ARM9 makes
// no writes to line 1 between the publish and the end of the wait - which is
// precisely what "never take a request back" buys.

#include <nds/ndstypes.h>
#if defined(ARM9) || defined(ARM7)
#include <nds/interrupts.h>
#include <nds/ipc.h>
#endif

// ---- first cache line: the ARM9 writes (word 3 excepted) --------------------
#define SDMB_WORD_SECTOR    0   // ARM9 -> ARM7: first sector
#define SDMB_WORD_COUNT     1   // ARM9 -> ARM7: sector count (also the DLDI marker at startup)
#define SDMB_WORD_BUFFER    2   // ARM9 -> ARM7: main-RAM address
#define SDMB_WORD_RESULT    3   // ARM9 writes a command fourCC, ARM7 overwrites it with the result
#define SDMB_WORD_REQUEST   4   // ARM9 -> ARM7: the request word described above

// ---- second cache line: the ARM7 writes, the ARM9 reads ---------------------
#define SDMB_WORD_EXECUTED  8   // requests actually executed
#define SDMB_WORD_IGNORED   9   // sync interrupts that carried no request
#define SDMB_WORD_LASTREQ  10   // the last request word consumed
#define SDMB_WORD_ASYNC    11   // whether the ARM7 holds the async engine's mailbox

#define SDMB_ARM9_LINE1_WORD  0                 // first word of the ARM9-written line
#define SDMB_ARM9_LINE1_BYTES 32                // one cache line
#define SDMB_ARM7_LINE2_WORD  8                 // first word of the ARM7-written line
#define SDMB_ARM7_LINE2_BYTES 32                // one cache line

#define SDMB_ASYNC_DISOWNED 0u
#define SDMB_ASYNC_HELD     1u

// The ARM7 has no data cache and no mirror to choose between, so it uses the
// literal address, exactly as the rest of its handler already does.
#define SDMB_ARM7_BASE      0x02FFFA00
#define SDMB_ARM7_WORD(n)   (*(vu32 *)(SDMB_ARM7_BASE + ((n) * 4)))

#define SDMB_REQ_MAGIC      0x53440000u   // 'SD' in the top half-word
#define SDMB_REQ_MAGIC_MASK 0xFFFF0000u
#define SDMB_REQ_IDLE       0u            // no request outstanding

#define SDMB_REQ_MAKE(tag, cmd) \
	(SDMB_REQ_MAGIC | ((((u32)(tag)) & 0xFFu) << 8) | (((u32)(cmd)) & 0xFFu))
#define SDMB_REQ_LIVE(w)        ((((u32)(w)) & SDMB_REQ_MAGIC_MASK) == SDMB_REQ_MAGIC)
#define SDMB_REQ_CMD(w)         (((u32)(w)) & 0xFFu)
#define SDMB_REQ_TAG(w)         ((((u32)(w)) >> 8) & 0xFFu)

// The doorbell is the ARM9's to ring. The ARM7 includes this header for the word
// map and the request-word accessors only; it must never send on this line, so
// the publish helpers are not compiled for it at all.
#ifndef ARM7

#ifdef ARM9
#include <nds/arm9/cache.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Non-zero when my_sd.c ended up on the plain, possibly cached mapping instead
// of the 0x0CFFFA00 mirror. Defined in my_sd.c, which is the only thing that can
// know. See ADDRESS SAFETY AND CACHE above.
extern u32 sdMailboxArm9Cached;

// `shared` is my_sd.c's own `sharedAddr`, never a literal address. The caller
// already owns the mailbox and is already inside its own critical section; this
// takes one too, because it nests safely and because it keeps the marker and the
// doorbell one step even for the callers that have nothing else to publish.
static inline void sdMailboxRing(vu32 *shared, u32 cmd) {
	// Diagnostic tag only. One counter per source file that publishes is fine
	// precisely because nothing ever compares two tags.
	static u32 sdmbTag = 0;
#ifdef ARM9
	int oldIme = enterCriticalSection();
#endif
	shared[SDMB_WORD_REQUEST] = SDMB_REQ_MAKE(++sdmbTag, cmd);
#ifdef ARM9
	// Between the last write of the request and the doorbell, so the ARM7 can
	// never be woken to look at a line this core is still holding. Also leaves
	// the line clean for the completion wait's invalidate. No-op on the mirror.
	if (sdMailboxArm9Cached)
		DC_FlushRange((void *)&shared[SDMB_ARM9_LINE1_WORD], SDMB_ARM9_LINE1_BYTES);
#endif
	IPC_SendSync(cmd);
#ifdef ARM9
	leaveCriticalSection(oldIme);
#endif
}

// The same, for the two commands whose only parameter is word 0 (the async
// engine's arm/disarm doorbell). Keeps that parameter inside the same step.
static inline void sdMailboxRingArg0(vu32 *shared, u32 cmd, u32 word0) {
#ifdef ARM9
	int oldIme = enterCriticalSection();
#endif
	shared[SDMB_WORD_SECTOR] = word0;
	sdMailboxRing(shared, cmd);
#ifdef ARM9
	leaveCriticalSection(oldIme);
#endif
}

#ifdef __cplusplus
}
#endif

#endif  // !ARM7

#endif
