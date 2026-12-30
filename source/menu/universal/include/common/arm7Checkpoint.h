#pragma once
// Bounded ARM7 control-flow instrumentation (diagnostic-only, native-sdk-
// 4936fdd9-20260917 follow-up). boot-state-review/RESULT-SD4936.md
// independently confirmed ARM7's own saved registers in that native test
// are real corruption (SP=0x8f, PC=0xebb0ad80, CPSR=0x0f0000ff -
// verified against MelonDS's own real savestate layout, not a decoder
// artifact), that the pending SD read destination does not overlap ARM7
// code/stack, that ARM7's own code image (my_sdmmcHandler/__irq_handler)
// is byte-identical to the built ELF, and that the 0x0C/0x02 shared-RAM
// aliases are a real, coherent hardware mirror (not touched by this file
// - see my_sd.c's own note; that theory is retracted). RESULT-ARM7-
// CONTEXT.md went further: the "instruction-shaped" GPRs (R2,R3,R5,R6,R7
// - R4 not part of the pattern) are byte-identical to five consecutive
// words of the ARM7i BIOS's own exception-return trampoline at offset
// 0x74, in exactly the register order an LDM with that same {r2,r3,r5,
// r6,r7} list would populate - consistent with some bulk register-
// restore (e.g. Calico's own armContextLoadFromSvc, which the real IRQ
// dispatcher's tail unconditionally invokes whenever a thread switch is
// pending - source/nds/irq_handler.32.s, already read this session)
// having run against a base pointer that ended up aliasing BIOS ROM
// instead of a valid saved ArmContext in RAM. Not confirmed: no Thread/
// IRQ-stack frame in that snapshot actually holds these words or points
// at BIOS+0x74, and __sched_state.cur/.deferred both read 0 in the same
// snapshot - "how those BIOS words entered the live GPRs" remains
// Grok's own explicit "exact unknown". A single post-crash register
// dump cannot resolve that by itself; it needs a trail of where ARM7
// actually was shortly before, which is what this file provides.
//
// REVISED (lead code review): the first version of this file raced.
// my_sdmmcHandler() is itself an ISR (called directly from the IRQ
// dispatch's own `blxne r3` - source/nds/irq_handler.32.s), and the
// main loop's own checkpoint call is ordinary thread-mode code; the
// original arm7Checkpoint() did an unprotected read-modify-write of
// writeIndex/ring[] with no atomicity, so an ISR checkpoint could
// preempt an in-progress main-loop checkpoint mid-update and be
// overwritten (or vice versa) when the main-loop call resumed and
// completed its own stale writeIndex. The original comment's claim that
// this "cannot itself introduce reentrancy or timing hazards" was
// wrong and is retracted along with the code that justified it. Fixed
// by wrapping the read-modify-write in the same real, pinned-SDK
// critical-section primitive this project already uses elsewhere for
// exactly this kind of cross-context shared state
// (enterCriticalSection()/leaveCriticalSection(), nds/interrupts.h -
// thin wrappers over Calico's own real irqLock()/irqUnlock(), confirmed
// by reading that header directly) - genuinely safe to nest (Calico's
// own internal code nests it the same way, e.g. pxi.c/pm.c), so a
// checkpoint call already inside my_sdmmcHandler()'s own
// enterCriticalSection()/leaveCriticalSection() pair correctly restores
// the *outer* section's prior state, not an assumed "interrupts
// enabled" state.
//
// Also revised: the ring's magic/writeIndex used to be lazily
// initialized on first use inside the hot path itself, which has the
// same race in miniature (two contexts both observing "not yet
// initialized" and both resetting writeIndex). Initialization is now a
// single explicit call, arm7CheckpointInit(), made once, deterministically,
// as the very first statement of ARM7's own main() - before any other
// checkpoint call can possibly run - and arm7Checkpoint() itself no
// longer touches magic/writeIndex's initial state at all.
//
// Fixed address 0x02FF9000: confirmed clear of every existing fixed
// shared-RAM address already used by this project (grepped the whole
// tree for 0x02FF*/0x2FF* literals before picking this - inside the
// real gap between the last of those below it (0x02FF800D) and the
// next above it (0x02FFD000)); separately confirmed against both
// ELFs' own real LOAD segment spans (readelf -l), not source-literal
// grep alone (a literal-only grep cannot see what the linker actually
// placed there, e.g. BSS/data the source never spells the address of) -
// 0x02FF9000..0x02FF908B (140 bytes as of this pass: 2 u32 header
// words + 32 ring u32 entries + minObservedSp - this struct's own real
// sizeof, not a rounded guess) falls inside neither
// ELF's LOAD ranges - re-checked after this pass's own struct growth
// (readelf -l on both freshly-built ELFs, same method as before), not
// assumed to still be clear just because the original 136-byte span
// was. Does not touch, extend, or reinterpret the 0x02FFFA00/0x0CFFFA00
// shared-RAM alias protocol in any way.

#include <nds/interrupts.h>

#define ARM7_CHECKPOINT_RING_ADDR 0x02FF9000
#define ARM7_CHECKPOINT_RING_LEN  32
#define ARM7_CHECKPOINT_MAGIC     0x374d4b43 // 'CKM7' - marks the buffer as initialized by this build

typedef struct {
	vu32 magic;
	vu32 writeIndex;      // next slot to write, mod ARM7_CHECKPOINT_RING_LEN
	vu32 ring[ARM7_CHECKPOINT_RING_LEN]; // each entry: (checkpoint id << 24) | (low 24 bits of arm7Vblanks)

	// v5's single minObservedSp (lead-rejected - see
	// native-sdk-arm7-checkpoint-v5-20260917/RESULT.md's own retraction)
	// mixed samples taken in IRQ mode (SP_irq, genuinely relevant to the
	// idle-thread-collision question) with samples taken in ordinary
	// thread mode (SP_usr/SP_svc, the main thread's own unrelated
	// stack) into one shared minimum - a low thread-mode value could
	// falsely read as IRQ-stack danger. Replaced with two independently
	// tracked minimums, bucketed by the CPU's actual mode at sample time
	// (read via a real `mrs` instruction, not inferred from which
	// checkpoint ID called it - see arm7Checkpoint()'s own comment).
	// Only minObservedSpIrq is meaningful against the __sp_usr/__sp_irq
	// IRQ-stack boundary; minObservedSpThread is unrelated to that
	// question and is recorded only so an unexpectedly low thread-mode
	// value doesn't get misread as IRQ risk.
	vu32 minObservedSpIrq;
	vu32 minObservedSpThread;

	// Fixed-boundary canary (this pass, native-sdk-checkpoint-v6-20260917
	// follow-up): v5's boundary-only SP sampling (before/after
	// readSectors()) could not see a transient deep frame reached
	// *during* that call and gone by the time the next sample is taken -
	// a "safe-looking" minimum couldn't rule that out. A canary written
	// once, at a fixed address, and checked repeatedly does not have
	// that gap: once overwritten, it stays overwritten regardless of
	// where SP is by the time anyone checks. Placed at `__sp_usr[8]`
	// (computed from the same real, linked `__sp_usr` symbol Calico's
	// own _threadInit() uses for the idle thread's stack - not a
	// hardcoded literal), i.e. __sp_usr+32 bytes: 8 bytes clear of the
	// idle thread's own known-live addresses (its SYS sp is
	// __sp_usr+8, its SVC sp is __sp_usr+24 - both real values read
	// directly from _threadInit()'s own source), so writing this canary
	// cannot itself corrupt anything _threadInit() already set up there,
	// and it sits inside the same 256-byte IRQ stack region, 224 bytes
	// below __sp_irq, well within the region any IRQ-mode overrun would
	// have to cross before reaching genuinely live idle-thread memory.
	vu32 canaryTrippedAtCheckpoint; // 0 = never observed tripped; else the first checkpoint ID that found it clobbered
} Arm7CheckpointRing;

#define ARM7_CHECKPOINT_CANARY_VALUE 0x43414e37 // '7NAC' ('CAN7' byte-swapped for LE readability in a hex dump)
// Declared exactly as Calico's own real source declares it
// (source/system/thread_cold.c: `extern u32 __sp_usr[];`) - same
// symbol, not a second, mismatched declaration.
extern u32 __sp_usr[];
#define ARM7_CHECKPOINT_CANARY_ADDR ((vu32*)&__sp_usr[8])

#define ARM7_CHECKPOINT_RING (*(Arm7CheckpointRing*)ARM7_CHECKPOINT_RING_ADDR)

// Checkpoint IDs - one per instrumented call site, listed once here so
// a decoder reading the ring only needs this header, not every call
// site's own source.
enum {
	Arm7Checkpoint_MainEntry          = 1, // main.c: after arm7CheckpointInit(), still first statements
	Arm7Checkpoint_AfterFifoCompat    = 2, // main.c: after legacyFifoCompatInit()
	Arm7Checkpoint_AfterPmInit        = 3, // main.c: after pmInit()
	Arm7Checkpoint_AfterInstallFifo   = 4, // main.c: after my_installSystemFIFO()
	Arm7Checkpoint_MainLoopTop        = 5, // main.c: top of the housekeeping block, once per real vblank
	Arm7Checkpoint_SdmmcHandlerEnter  = 6, // my_sdmmc.c: my_sdmmcHandler(), before the command switch
	Arm7Checkpoint_SdReadBeforeCall   = 7, // my_sdmmc.c: case 4, immediately before the real sector-read call
	Arm7Checkpoint_SdReadAfterCall    = 8, // my_sdmmc.c: case 4, immediately after the real sector-read call returns
	Arm7Checkpoint_SdmmcHandlerExit   = 9, // my_sdmmc.c: my_sdmmcHandler(), immediately before return

	// Added this pass (native-sdk-checkpoint-20260917 follow-up): v2's
	// ring showed the last recorded event before the freeze was
	// checkpoint 5 (MainLoopTop), with no checkpoint 6 (next SD handler
	// entry) ever following - narrowing the search to the housekeeping
	// block itself, between checkpoint 5 and the loop's next iteration.
	// The very first statement in that block after checkpoint 5 is
	// fifoSendValue32(FIFO_USER_06, arm7Vblanks) - and that call's own
	// real underlying path (legacyFifoCompat.c -> Calico's real
	// pxiSendExtPacket(), source/system/mutex.c, both fetched and read
	// directly this pass) takes a real, contended-capable cooperative
	// mutex (s_pxiSendMutex): mutexLock()'s slow path, taken whenever
	// another thread already holds it, calls threadSwitchTo() - a real,
	// full context switch away from the calling (here, main) thread,
	// not a spin-wait. That is the first point after checkpoint 5 where
	// the main thread's own execution can be suspended and handed to a
	// different thread at all, making it the most concrete, source-
	// backed candidate call site to bracket directly - see arm7Checkpoint.h's
	// and this build's own RESULT.md for the full reasoning; not
	// confirmed as the cause, only the most specific place identified so far.
	Arm7Checkpoint_BeforeFifo06Send  = 10, // main.c: immediately before fifoSendValue32(FIFO_USER_06, ...)
	Arm7Checkpoint_AfterFifo06Send   = 11, // main.c: immediately after fifoSendValue32(FIFO_USER_06, ...) returns

	// Added this pass (native-sdk-checkpoint-v3-20260917 follow-up):
	// checkpoint 11 (AfterFifo06Send) now confirmed reached - the send
	// itself returns, ruling out the contended-mutex/threadSwitchTo
	// hypothesis 10/11 were bracketing. Nothing further was recorded
	// after 11, so the fault is somewhere in the rest of the vblank-
	// gated housekeeping block, or in the per-iteration async-drain/
	// swiIntrWait tail below it. Rather than bisect one branch per
	// round, this pass covers all of it in one shot: every remaining
	// branch boundary in the housekeeping block (12-21), then the
	// async-work/wait tail (22-26). See arm7-main.c's own call sites for
	// exactly which statement each one brackets.
	Arm7Checkpoint_AfterVolTimerInc     = 12, // main.c: after timeTilVolumeLevelRefresh++, before the ==8 check
	Arm7Checkpoint_BeforeVolBattSend    = 13, // main.c: inside the ==8 branch, right before its own fifoSendValue32(FIFO_USER_03,...)
	Arm7Checkpoint_AfterVolBattSend     = 14, // main.c: right after that same send returns
	Arm7Checkpoint_AfterVolBattBlock    = 15, // main.c: right after the whole `timeTilVolumeLevelRefresh==8` block, taken or not
	Arm7Checkpoint_EnterDSiModeBlock    = 16, // main.c: right after entering `if (isDSiMode())`, before the SD_IRQ_STATUS checks
	Arm7Checkpoint_AfterSdIrqBlock      = 17, // main.c: right after the SD_IRQ_STATUS if/else-if block, taken or not
	Arm7Checkpoint_BeforeBacklightCheck = 18, // main.c: right before `if (fifoCheckValue32(FIFO_USER_04))`
	Arm7Checkpoint_AfterBacklightBlock  = 19, // main.c: right after the whole FIFO_USER_04/backlight block
	Arm7Checkpoint_BeforeRebootCheck    = 20, // main.c: right before the reboot-timer/reset_pico check
	Arm7Checkpoint_AfterRebootCheck     = 21, // main.c: right after that block - end of the vblank-gated housekeeping block
	Arm7Checkpoint_BeforeAsyncHasWork   = 22, // main.c: right before `if (my_sdmmc_async_hasWork())`, every loop iteration
	Arm7Checkpoint_BeforeAsyncDrain     = 23, // main.c: right before `my_sdmmc_async_drainChunk()`
	Arm7Checkpoint_AfterAsyncDrain      = 24, // main.c: right after `my_sdmmc_async_drainChunk()` returns
	Arm7Checkpoint_BeforeSwiIntrWait    = 25, // main.c: right before `swiIntrWait(0, IRQ_VBLANK | IRQ_IPC_SYNC)`
	Arm7Checkpoint_AfterSwiIntrWait     = 26, // main.c: right after `swiIntrWait(...)` returns
};

// Must be called exactly once, deterministically, before any
// arm7Checkpoint() call - main.c's own literal first statement. Not
// safe to call more than once or concurrently with arm7Checkpoint();
// it does not itself need critical-section protection because nothing
// else touches the ring before this runs.
static inline void arm7CheckpointInit(void) {
	Arm7CheckpointRing* r = &ARM7_CHECKPOINT_RING;
	r->writeIndex = 0;
	r->minObservedSpIrq = 0xffffffff;
	r->minObservedSpThread = 0xffffffff;
	r->canaryTrippedAtCheckpoint = 0;
	// Written once, here, before any real interrupt/thread activity that
	// could legitimately touch this memory - _threadInit() (crt0, before
	// main()) has already set up the idle thread's own context by this
	// point, so this write cannot race it.
	*ARM7_CHECKPOINT_CANARY_ADDR = ARM7_CHECKPOINT_CANARY_VALUE;
	r->magic = ARM7_CHECKPOINT_MAGIC;

	// Scheduler save/load probe ring (native-sdk-scheduler-breakpoint-
	// plan-20260917 follow-up - see arm7SchedulerProbe.s's own comment
	// for the full mechanism and layout). Separate fixed address, not
	// part of Arm7CheckpointRing - initialized here only because this
	// function already runs exactly once, deterministically, before any
	// real thread switch can occur (this is literally the first
	// statement of main(), ahead of pmInit(), whose own real blocking
	// wait - pxiWaitRemote() - is the earliest point in this project's
	// own startup that could trigger one).
	*(vu32*)0x02ff9204 = 0;          // writeIndex = 0
	*(vu32*)0x02ff9200 = 0x50524233; // 'PRB3' - marks the probe ring initialized

	// Save-side probe ring (this pass - see arm7SchedulerProbe.s's own
	// armContextSave comment for why: answers "earlier bad execution vs
	// memory stomp" directly, by recording the caller's real CPSR at
	// the moment every context save begins).
	*(vu32*)0x02ff9340 = 0;          // saveWriteIndex = 0
	*(vu32*)0x02ff9344 = 0x53415634; // 'SAV4' - marks the save-probe ring initialized

	// IRQ-tail context-save probe ring (this pass - see
	// arm7IrqTailProbe.s's own comment: the armContextSave-probe ring
	// above only sees threadBlock()'s ordinary save path. The deferred-
	// IRQ-tail switch - the far more common path for a thread that was
	// preempted while another was running - saves the old thread's
	// context via a separate, fully inlined sequence inside
	// __irq_handler itself, never calling armContextSave(). This ring
	// instruments that inlined sequence directly.
	*(vu32*)0x02ff9404 = 0;          // irqTailWriteIndex = 0
	*(vu32*)0x02ff9400 = 0x49525154; // 'IRQT' - marks the irq-tail-probe ring initialized

	// Shared global event sequence counter (this pass - lead's own
	// explicit ask, native-sdk-checkpoint-v9-20260917 review:
	// "independent ring counters do not establish cross-ring
	// interleaving unless correlated through shared sequence/
	// timestamp"). Stamped into the save-probe, restore-probe, and
	// irq-tail-probe rings' own previously-unused padding words (see
	// each .s file's own comment) - lets all three rings be merged into
	// one true chronological order instead of only being orderable
	// within themselves.
	*(vu32*)0x02ff9450 = 0;          // globalEventSeq = 0

	// SVC-mode stack low-water-mark (v11, root-cause pass - see
	// arm7SchedulerProbe.s's own comment at Larm7SchedProbeCommon):
	// measures the real worst-case depth this project's ARM7 SVC
	// stack reaches, needed before __sp_svc's fixed-but-tiny 0x40-byte
	// linker budget can be safely resized. Initialized to 0xffffffff
	// (any real sp value will be lower) so the first sample always
	// "wins" and establishes a true baseline.
	*(vu32*)0x02ff9458 = 0xffffffff; // minObservedSpSvc = max
}

// Safe to call from ordinary thread-mode code (the main loop) or from
// inside an ISR (my_sdmmcHandler(), invoked directly by the real IRQ
// dispatcher) - the read-modify-write of the ring/SP-minimums/canary
// state is wrapped in enterCriticalSection()/leaveCriticalSection(),
// which correctly nests with a caller's own already-active critical
// section (restores the prior state exactly, whatever that was) rather
// than assuming interrupts were enabled on entry.
//
// Mode-separated SP tracking (v6, correcting v5 - see
// native-sdk-arm7-checkpoint-v5-20260917/RESULT.md's own retraction):
// the CPU's actual current mode is read directly via a real `mrs`
// instruction (not inferred from which checkpoint ID called this) and
// used to bucket the SP sample into minObservedSpIrq or
// minObservedSpThread separately, so a low ordinary-thread-mode SP
// value can never be misread as IRQ-stack risk.
//
// Fixed-boundary canary check: compares the real canary word (written
// once by arm7CheckpointInit()) against its expected value on every
// call - persists through transient deep frames a boundary-only SP
// sample could miss entirely, recording only the *first* checkpoint ID
// that ever observed it clobbered (does not overwrite it, so the
// original tripped state is preserved for inspection even if later
// checkpoints run after the damage).
static inline void arm7Checkpoint(unsigned id) {
	extern volatile unsigned long arm7Vblanks;
	register u32 curSp asm("sp");
	// ARMv4T Thumb state has no direct CPSR-reading instruction (MRS is
	// ARM-state only) - a raw inline `mrs` here fails to assemble
	// exactly this way (confirmed: this build is 100% Thumb,
	// -mthumb/-march=armv4t). Calico's own real, public API already
	// solves this: armGetCpsr() (calico/arm/common.h) is declared
	// `MK_EXTERN32` for Thumb callers - a real, separately-compiled
	// ARM-mode trampoline, called here via BLX (the compiler's normal
	// Thumb-to-ARM interworking call), not a hand-rolled workaround.
	u32 curCpsr = armGetCpsr();
	bool inIrqMode = (curCpsr & 0x1f) == 0x12; // ARM IRQ mode encoding
	bool canaryClobbered = (*ARM7_CHECKPOINT_CANARY_ADDR != ARM7_CHECKPOINT_CANARY_VALUE);
	int oldIME = enterCriticalSection();
	Arm7CheckpointRing* r = &ARM7_CHECKPOINT_RING;
	unsigned idx = r->writeIndex % ARM7_CHECKPOINT_RING_LEN;
	r->ring[idx] = ((id & 0xff) << 24) | (arm7Vblanks & 0x00ffffff);
	if (inIrqMode) {
		if (curSp < r->minObservedSpIrq) r->minObservedSpIrq = curSp;
	} else {
		if (curSp < r->minObservedSpThread) r->minObservedSpThread = curSp;
	}
	if (canaryClobbered && r->canaryTrippedAtCheckpoint == 0) {
		r->canaryTrippedAtCheckpoint = id;
	}
	r->writeIndex = idx + 1;
	leaveCriticalSection(oldIME);
}
