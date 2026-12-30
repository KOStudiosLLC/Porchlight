@---------------------------------------------------------------------------------
@ Bounded scheduler save/load instrumentation (diagnostic-only,
@ native-sdk-scheduler-breakpoint-plan-20260917 follow-up - see that
@ document's own evidence chain for why this exact boundary is being
@ watched). Not a fix. Produces the "executable context-save/restore
@ evidence" a manual debugger session could not be relied on to provide
@ (GDB-stub availability in the lead's actual melonDS-audio build could
@ not be independently confirmed from this side - see this pass's own
@ RESULT.md).
@
@ This file REPLACES three real Calico ARM7 functions -
@ armContextSave, armContextLoad, armContextLoadFromSvc - with a
@ verbatim copy of their real implementation
@ (source/arm/arm-context.32.s, Calico v1.2.0, fetched and read
@ directly), with one addition: armContextLoad/armContextLoadFromSvc
@ record the restore they are about to perform into a small, fixed-
@ address ring BEFORE performing it, using only registers Calico's own
@ real implementation does not need preserved at this point (see below)
@ - then fall through to the exact original restore sequence, unchanged
@ instruction-for-instruction. armContextSave is reproduced completely
@ unmodified; it must be provided here too, because all three symbols
@ live in the same object file inside libcalico_ds7.a - defining only
@ two of the three here would still pull in the archive's own copy of
@ that whole object to resolve the third, causing a genuine multiple-
@ definition link error. Reproducing all three from real source avoids
@ that without touching Calico's own archive or build.
@
@ Why this exact boundary, not the IRQ dispatcher's own tail alone:
@ threadSwitchTo()'s real C source (source/system/thread_hot.32.c,
@ fetched directly) shows TWO different restore paths depending on the
@ caller's own CPU mode at the time: called from ordinary thread-mode
@ code (e.g. this project's own swiIntrWait()==threadIrqWait()'s
@ threadBlock() path, going idle) it calls armContextLoad() directly;
@ called from IRQ context (e.g. the real IRQ dispatcher's own tail,
@ after threadUnblockAllByMask() wakes a thread) it only *defers* the
@ switch (sets __sched_state.deferred) and lets the dispatcher's own
@ tail assembly (source/nds/irq_handler.32.s, already read this
@ session) perform the actual restore via a plain branch to
@ armContextLoadFromSvc. Both entry points end up running the identical
@ bulk restore (`ldm r0, {r0-r14}^`) - the one instruction that turns a
@ bad pointer or a corrupted saved context directly into exactly the
@ "BIOS-trampoline-shaped register" symptom seen in every native
@ capture so far. Instrumenting only one entry point would miss half
@ of every real thread switch in this project (the "go idle" side, or
@ the "wake up" side, depending on which was skipped) - this file
@ covers both, and records which one fired.
@
@ Register safety, checked against the real instruction sequence this
@ file reproduces, not assumed: the final `ldm r0, {r0-r14}^` loads
@ r0-r14 unconditionally from memory at [r0] - none of their INCOMING
@ values matter except r0 itself (the base address, read but not
@ auto-incremented, since this LDM has no `!`). This probe therefore
@ preserves r0 untouched from function entry through to that
@ instruction, and freely uses r1 (already repurposed here as an entry-
@ point marker, itself irrelevant to the restore), r2, r3 and r12 as
@ scratch. It does not touch sp before `ldr sp, [r0, #0x44]` runs (the
@ original's own first stack-pointer write, unchanged in position) -
@ the probe itself never pushes or pops, so it never risks writing
@ through a not-yet-switched-over stack pointer, addressing the same
@ "no speculative stack enlargement / do not overwrite live idle-stack
@ data" concern the earlier canary was built around, by a different
@ means (no stack use at all here, not just a careful address choice).
@
@ Fixed addresses (re-verified against both freshly-built ELFs' real
@ readelf -l LOAD segments after this file was added, not assumed clear
@ from the address alone - see this pass's own RESULT.md): entries at
@ 0x02FF9100-0x02FF91FF (8 slots x 32 bytes, deliberately power-of-two
@ sized so the slot address is a single shift, not a multiply - lower
@ risk in hand-written assembly than computing idx*28), magic at
@ 0x02FF9200, writeIndex at 0x02FF9204. Comfortably clear of the
@ existing C-level checkpoint ring (0x02FF9000-0x02FF908B) with margin,
@ and of the 0x02FFFA00+ shared-RAM IPC window - this file does not
@ touch, extend, or reinterpret that alias protocol in any way.
@
@ Entry layout (8 words, index 7 unused/padding):
@   [0] entry marker: 1 = armContextLoad (direct/immediate switch),
@                      2 = armContextLoadFromSvc (deferred/IRQ-tail switch)
@   [1] restore pointer (r0 on entry - the Thread*/ArmContext* about to
@       be restored; ArmContext is struct Thread's own first member,
@       offset 0 - confirmed by reading calico/system/thread.h directly
@       - so this is directly comparable to a real Thread* address)
@   [2] __sched_state.cur at this exact moment
@   [3] __sched_state.deferred at this exact moment
@   [4] saved PC about to be restored ([restore pointer + 0x3c])
@   [5] saved SP about to be restored ([restore pointer + 0x44], sp_svc)
@   [6] saved PSR about to be restored ([restore pointer + 0x40])
@   [7] shared global event sequence stamp (v10 addition - see below;
@       was unused padding through v9)
@---------------------------------------------------------------------------------

	.text
	.align 4
	.arm

	.extern __sched_state           @ real Calico symbol (source/system/thread_hot.32.c) - referenced symbolically below, not by hardcoded address

	.global armContextSave
armContextSave:
	@ Added this pass (native-sdk-checkpoint-v7-20260917 follow-up - see
	@ this pass's own RESULT.md): the restore-side probe alone can show
	@ THAT a thread's saved context changed between two restores (real
	@ evidence: the idle thread's own saved PC/PSR changed from a stable,
	@ repeated 0xeac/0x1f to 0x0/0x17 - Abort mode - between two
	@ observed restores) but not WHY. This save-side addition answers
	@ the question the lead's own review raised directly: is that an
	@ armContextSave() call legitimately recording an *already*-faulted
	@ live CPU state (earlier bad execution), or is the saved memory
	@ being overwritten by something else entirely (a stomp)? The
	@ caller's own real CPSR at the exact moment this function is
	@ entered - captured here, before anything else runs, including the
	@ original code's own `mrs r12,cpsr` a few instructions down - is
	@ direct evidence either way: if it ever shows Abort mode, this call
	@ itself is happening after a real exception, which the save then
	@ faithfully records; if it never does, a bad saved context has to
	@ be explained some other way.
	@
	@ Uses the caller's own real stack (`stmfd sp!`/`ldmfd sp!`) -
	@ genuinely safe here, unlike the restore side: armContextSave never
	@ reassigns sp mid-function (that only happens in the restore path),
	@ so this is the same push/pop an ordinary C function prologue would
	@ do, not a risk to any not-yet-switched-over stack. r0 (the context
	@ pointer being saved - Thread's own first member, so this is the
	@ Thread* itself) and r1 (the real `ArmIrqState st` parameter) are
	@ only read here, never written, so the original logic immediately
	@ below sees them completely unchanged.
	stmfd sp!, {r4, r5, r6, lr}
	mrs   r4, cpsr                  @ caller's real CPSR at entry - the key evidence
	ldr   r5, =0x02ff9340           @ &saveWriteIndex
	ldr   r6, [r5]
	and   lr, r6, #3                @ 4 slots
	add   r6, r6, #1
	str   r6, [r5]
	ldr   r5, =0x02ff9300           @ save-probe entries base
	add   lr, r5, lr, lsl #4        @ 16 bytes/entry
	str   r0, [lr, #0]              @ context pointer (Thread* itself)
	str   r4, [lr, #4]              @ caller's real CPSR at entry
	str   r1, [lr, #8]              @ ArmIrqState st parameter
	@ v10 addition (lead's own explicit ask: "independent ring counters
	@ do not establish cross-ring interleaving unless correlated through
	@ shared sequence/timestamp" - native-sdk-checkpoint-v9-20260917
	@ review): stamp a single shared, monotonic global counter - common
	@ to this ring, the restore-probe ring, and the new irq-tail-probe
	@ ring - into what was this entry's unused padding word, so all
	@ three rings' entries can be interleaved into one true chronological
	@ order instead of only being orderable within themselves. r4/r5
	@ already pushed/free here (their real values restored by the same
	@ `ldmfd` below, unchanged from before this addition) - no new stack
	@ use.
	ldr   r4, =0x02ff9450           @ &globalEventSeq (shared across all probe rings)
	ldr   r5, [r4]
	add   r5, r5, #1
	str   r5, [r4]
	str   r5, [lr, #12]             @ this entry's own global sequence stamp
	ldmfd sp!, {r4, r5, r6, lr}

	@ ---- original armContextSave logic (source/arm/arm-context.32.s), verbatim from here ----
	mrs   r12, cpsr
	str   r2, [r0], #60            @ 15*4 - store a non-null value into r0 (r1-r3 never saved)
	bic   r3, r12, #0xc0           @ ARM_PSR_I(0x80) | ARM_PSR_F(0x40)
	add   r2, pc, #20
	orr   r3, r3, r1
	msr   cpsr_c, #0xd3            @ ARM_PSR_I | ARM_PSR_F | ARM_PSR_MODE_SVC
	stmdb r0, {r4-r14}^
	stmia r0, {r2, r3, sp}
	msr   cpsr_c, r12
	mov   r0, #0
	bx    lr

	.global armContextLoad
armContextLoad:
	mov   r1, #1
	b     Larm7SchedProbeCommon

	.global armContextLoadFromSvc
armContextLoadFromSvc:
	mov   r1, #2

Larm7SchedProbeCommon:
	@ Ensure SVC mode, IRQ/FIQ masked - matches armContextLoad's own
	@ leading instruction; harmless (idempotent) when reached via
	@ armContextLoadFromSvc, whose real caller (the IRQ dispatcher's own
	@ tail) has already done exactly this immediately before branching
	@ here (source/nds/irq_handler.32.s, confirmed by direct
	@ disassembly of this project's own linked ELF this pass).
	msr   cpsr_c, #0xd3

	@ v11 addition (root-cause pass, native-sdk-checkpoint-v10-20260917
	@ follow-up): the lead's own debugger trace proved the exact
	@ mechanism - a real BIOS SWI dispatcher (svcWaitByLoop, SWI 3)
	@ briefly switches SVC->System->SVC, and this project's ARM7 SVC
	@ stack had already descended to 0x0380fe78 at that moment - only
	@ 8 bytes below System/User's own live sp (0x0380fe80) - so the
	@ System-mode dispatcher's own `push {r2,lr}` clobbered the SVC-mode
	@ value the BIOS had just saved, and the garbage that came back
	@ (0x7, an ordinary register value with no mode-bit shape at all)
	@ became CPSR 0x17 on return. SVC's own nominal linker budget
	@ (source/nds/../../share/ds7.ld: __sp_svc = __sp_irq + 0x40, only
	@ 64 bytes) is nowhere near enough for this observed ~0x348-byte
	@ live depth - but the reserved stack region is already a fully-
	@ packed 4KB page (0xe80+0x100+0x40+0x40 bytes, no slack), and
	@ __sp_svc's own address is pinned by the real, hardware-fixed
	@ __irq_vector location (__sp_svc+0x3c = 0x0380fffc) - resizing it
	@ safely needs a real measurement of both SVC's actual worst-case
	@ depth AND how much genuine slack System/User's own much larger
	@ budget has, neither of which this session has yet measured.
	@ This point - right after every real mode switch into SVC, on
	@ every single restore (both armContextLoad and the far more common
	@ armContextLoadFromSvc path) - is the most frequent, lowest-risk
	@ place to sample live SVC sp toward that missing measurement: r2
	@ is free here (not yet claimed by anything below), a persistent
	@ running minimum needs no stack use, and this runs on every
	@ scheduler event rather than only at sparse C-level checkpoints
	@ (the exact "sparse sampling" flaw v5 was rejected for).
	ldr   r2, =0x02ff9458          @ &minObservedSpSvc (new this pass)
	ldr   r3, [r2]                 @ r3 = current running minimum
	cmp   sp, r3
	strlo sp, [r2]                 @ new minimum if sp < current minimum

	@ ---- probe: r0 preserved throughout; r1/r2/r3/r12 scratch ----
	ldr   r2, =0x02ff9204          @ &writeIndex
	ldr   r3, [r2]                 @ r3 = writeIndex
	and   r12, r3, #7              @ r12 = slot index (0..7)
	add   r3, r3, #1
	str   r3, [r2]                 @ writeIndex++

	ldr   r2, =0x02ff9100          @ entries base
	add   r12, r2, r12, lsl #5     @ r12 = entries base + idx*32 = this slot's address

	str   r1, [r12, #0]            @ entry marker
	str   r0, [r12, #4]            @ restore pointer

	ldr   r2, =__sched_state       @ real linker symbol, not a hardcoded address - adding
	                                @ this file's own code/data shifts everything after it,
	                                @ including __sched_state itself (caught by re-checking
	                                @ nm output after the first build of this file: it moved
	                                @ from 0x03803804 to 0x03803884 - a hardcoded literal
	                                @ would have silently read the wrong, stale address)
	ldr   r3, [r2, #0]             @ .cur
	str   r3, [r12, #8]
	ldr   r3, [r2, #4]             @ .deferred
	str   r3, [r12, #12]

	ldr   r2, [r0, #0x3c]          @ saved PC - r0 read as a base, not modified
	str   r2, [r12, #16]
	ldr   r2, [r0, #0x44]          @ saved SP (sp_svc)
	str   r2, [r12, #20]
	ldr   r2, [r0, #0x40]          @ saved PSR
	str   r2, [r12, #24]

	@ v10 addition, same shared-sequence rationale as armContextSave's
	@ own prefix above. r2/r3 both confirmed free here (the real restore
	@ logic below reloads r3 fresh via `ldr r3,[r0,#0x40]` and never
	@ reads r2 again) - reused, not new registers; r12 (this slot's
	@ address, unchanged) still valid for the final store; word[7]
	@ (offset 28) was this entry's own unused padding.
	ldr   r3, =0x02ff9450          @ &globalEventSeq (shared across all probe rings)
	ldr   r2, [r3]
	add   r2, r2, #1
	str   r2, [r3]
	str   r2, [r12, #28]           @ this entry's own global sequence stamp

	@ ---- original restore logic (armContextLoadFromSvc), verbatim ----
	ldr   lr, [r0, #0x3c]
	ldr   r3, [r0, #0x40]
	ldr   sp, [r0, #0x44]
	msr   SPSR_fc, r3
	ldm   r0, {r0-r14}^
	nop
	movs  pc, lr

	.pool
