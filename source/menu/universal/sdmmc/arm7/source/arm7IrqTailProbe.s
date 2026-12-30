// SPDX-License-Identifier: ZPL-2.1
//---------------------------------------------------------------------------------
// Verbatim reproduction of Calico v1.2.0's real __irq_handler (source/nds/
// irq_handler.32.s, ARM7 branch only - this project never builds the ARM9
// variant of this file; fetched fresh this pass from the local upstream
// clone at .../ds/research/direct-wireless-20260915/upstream-calico, and
// cross-checked against the installed devkitPro package, confirmed
// "calico 1.2.0-1" via `dkp-pacman -Qi calico`, matching this project's
// own linked libcalico_ds7.a), with ONE addition: a probe on the "save old
// thread's context" inline sequence. This function REPLACES Calico's own
// real __irq_handler via standard linker symbol interposition - the same
// technique arm7SchedulerProbe.s already uses for armContextSave/
// armContextLoad/armContextLoadFromSvc. Confirmed via `nm` on the real
// archive's own irq_handler.32.o (extracted this pass, not assumed) that
// this object defines ONLY __irq_handler - no other symbol shares this
// compiled unit, so no multiple-definition risk from providing just this
// one function, unlike the three-symbols-sharing-one-object case that
// arm-context.32.s required.
//
// Why this file exists (lead's own direct instruction, v8 review): the
// existing save-probe (inside armContextSave itself, arm7SchedulerProbe.s)
// recorded ZERO idle-thread saves across its 4 retained slots, even though
// idle's own saved context visibly changed between successive restores
// (v7/v8 ring evidence). Reading this exact real source explains why:
// Calico has TWO structurally different context-save writers.
// threadBlock()'s ordinary path calls armContextSave() as a real function
// call (already instrumented). But the deferred-IRQ-tail path - taken
// whenever a hardware IRQ wakes a blocked thread while a different thread
// is currently running, the expected common case for an otherwise-idle
// system waiting in swiIntrWait() - saves the OLD (preempted) thread's
// context via a SEPARATE, fully inlined sequence right here in
// __irq_handler's own tail (labelled "Save old thread's context" in the
// real source, unchanged below), never calling armContextSave() at all.
// The prior probe structurally cannot see this path's saves; this file
// targets it directly, closing the exact gap the lead named.
//
// Direct match already found in existing evidence, not yet proven
// causal but concrete enough to test directly: this inline sequence's
// first two real instructions are `mrs r2, spsr` / `str r2, [r1, #16*4]`
// - i.e. it writes SPSR (the CPU's own hardware-banked "mode that was
// interrupted" register) directly into the saved thread's own psr field,
// unconditionally, no validation, no alternative code path. The lead's
// own v8 native capture (scheduler-state.json) shows the ARM7's live
// R_IRQ bank holding SPSR_irq = 0x17 (Abort-mode PSR bits) at the moment
// of the freeze - the exact same value idle's own saved_psr held at ring
// sequence 34/36 in both v7 and v8. If SPSR_irq really was 0x17 at the
// instant THIS instruction ran for idle, that is direct, unambiguous
// proof idle had already taken a real hardware exception into Abort mode
// before this specific IRQ (and the context save it triggers) occurred -
// "earlier bad execution", not a stomp, and this exact inline code is
// simply, correctly recording that fact. This probe exists to confirm or
// refute that directly, by recording the context pointer, the SPSR value
// actually written, and the live SP_irq at that same instant, every time
// this inline path runs (not just for idle - for whichever thread is
// preempted, useful cross-reference against the six-thread table v8's
// own RESULT.md already established).
//
// Register safety, reasoned from the real source above and re-verified
// by disassembling this exact project's own prior v7/v8 ELF at this
// address before writing this file (not assumed): immediately after
// `str r2,[r1,#16*4]`, the real, unmodified algorithm does `pop {r2,r3}`
// and then (after further work) `pop {r2,r3,r12,lr}` - i.e. r2, r3, and
// r12(ip) are ALL about to be unconditionally overwritten with freshly
// popped values the real algorithm needs; their contents right after the
// SPSR store are therefore genuinely dead, and this probe's use of them
// needs no restore, because the real code's very next use of each is an
// overwrite, never a read of what was there before. r1 (old thread's
// context pointer) is read-only both here and for the remainder of the
// real function - reading it again for the ring entry disturbs nothing.
// r0 (holds s_deferredThread, needed intact when this function later
// falls through to armContextLoadFromSvc) and lr are untouched by this
// probe entirely. sp itself is only ever READ here (`str sp, [ip, #8]`,
// a plain STR with sp as an ordinary source operand, not a stack
// push/pop), matching real ARM assembler semantics.
//
// Zero added stack use, and this time genuinely zero, not "mostly
// zero" - unlike an earlier draft of this file that needed a one-word
// spill, this final version fits entirely in r2/r3/ip (all three
// independently confirmed dead in this exact window above) with no
// stack push/pop anywhere in the added code. This matters directly:
// the v8 lead's own capture showed this project's live SP_irq sitting
// at 0x0380fea0 - exactly this project's own diagnostic canary address
// (native-sdk-arm7-checkpoint-v6-20260917's fixed-boundary canary,
// &__sp_usr[8]) - meaning IRQ-mode stack depth in real execution reaches
// further than this session's earlier static analysis (which only
// checked _threadInit()'s known static addresses, not IRQ-mode's actual
// dynamic depth) had verified. Adding any push/pop here would deepen
// IRQ-mode stack usage at exactly the most sensitive point this
// session's own evidence has flagged; this file adds none.
//
// Fixed addresses (re-verified against both freshly-built ELFs' real
// readelf -l LOAD segments after this file was added, not assumed clear
// - see this pass's own RESULT.md): ring entries at
// 0x02FF9410-0x02FF944F (4 slots x 16 bytes), writeIndex at 0x02FF9404,
// magic at 0x02FF9400 ('IRQT' = 0x49525154). Clear of the existing
// C-level ring (0x02FF9000-0x02FF908B), the restore-probe ring
// (0x02FF9100-0x02FF9207), the armContextSave-probe ring
// (0x02FF9300-0x02FF9347), and the 0x02FFFA00+ shared-RAM IPC window -
// this file does not touch, extend, or reinterpret that alias protocol
// in any way.
//
// Entry layout (4 words, 16 bytes/slot):
//   [0] old (preempted) thread's context pointer (r1 at the save point -
//       Thread's own first member, offset 0, so directly comparable to a
//       Thread* - cross-reference against v8's own six-thread table,
//       re-nm'd for whichever exact ELF is actually running)
//   [1] the SPSR value this exact instant wrote into that context's own
//       psr field (mask with 0x1f for mode: 0x17=Abort, 0x12=IRQ,
//       0x13=SVC, 0x1f=System/User - the exact set of values already
//       seen across this whole investigation's evidence)
//   [2] live SP_irq (this function's own banked r13) at this exact
//       instant - direct test of the canary-collision concern above
//   [3] shared global event sequence stamp (v10 addition - was unused
//       padding through v9; same shared counter arm7SchedulerProbe.s's
//       save- and restore-probe rings now also stamp, letting all three
//       rings be interleaved into one true chronological order)
//---------------------------------------------------------------------------------
// This project's arm7/Makefile passes -DARM7 to its C compiles (CFLAGS)
// but not to its assembler preprocess pass (ASFLAGS lacks it) - a real
// gap this file is the first to expose, since it's the first .s file in
// this project needing calico/nds/io.h's ARM7-gated constants (IO_IE2/
// IO_IF2/etc). Defining it locally here, scoped to only this file, is
// lower-risk than editing the shared Makefile's ASFLAGS (which would
// affect every .s file in the build, out of this diagnostic's scope) -
// this is the exact same value (ARM7, no numeric payload needed - the
// header only tests #ifdef) the Makefile already passes for C sources.
#define ARM7 1

#include <calico/asm.inc>
#include <calico/arm/psr.h>
#include <calico/nds/mm.h>
#include <calico/nds/io.h>

	.extern __irq_table
	.extern __irq_flags
	.extern __irq_flags2
	.extern __sched_state
	.extern threadUnblockAllByMask
	.extern armContextLoadFromSvc

FUNC_START32 __irq_handler

	@ ---- verbatim from here: real Calico v1.2.0 ARM7 __irq_handler body,
	@ unchanged except the probe block explicitly marked below ----
	ldr   r12, =MM_IO + IO_IE
	ldm   r12, {r0, r1}
	ands  r0, r0, r1
	bne   1f

	add   r12, r12, #IO_IE2-IO_IE
	ldm   r12, {r0, r1}
	ands  r0, r0, r1
	bxeq  lr
1:
	mov   r3, #1
	mov   r1, #0
1:	ands  r2, r0, r3, lsl r1
	addeq r1, r1, #1
	beq   1b

	tst   r12, #8
	ldreq r3, =__irq_flags
	ldrne r3, =__irq_flags2
	addne r1, r1, #32

	str   r2, [r12, #IO_IF-IO_IE]

	ldr   r0, [r3]
	orr   r0, r0, r2
	str   r0, [r3]

	ldr   r3, =__irq_table
	ldr   r3, [r3, r1, lsl #2]
	push  {r1, lr}
	cmp   r3, #0
	adr   lr, 1f
	moveq r3, lr
	bx    r3
1:
	ldr   r0, [sp, #0]
	mov   r1, #1
	subs  r2, r0, #32
	bhs   .LcheckIrqWait2
	mov   r3, r1, lsl r0
	ldr   r2, =__sched_state
	ldr   r1, [r2, #3*4]
	ands  r3, r3, r1
	beq   .LcheckReschedule

	bic   r1, r1, r3
	str   r1, [r2, #3*4]

	ldr   r12, =__irq_flags
	ldr   r1, [r12]
	bic   r1, r1, r3
	str   r1, [r12]

	add   r0, r2, #4*4
.LcontUnblockIrqWaitThreads:
	mov   r1, r3
	bl    threadUnblockAllByMask

	ldr   r2, =__sched_state
.LcheckReschedule:
	add   sp, sp, #8
	ldr   r0, [r2, #4]
	cmp   r0, #0
	ldreq pc, [sp, #-4]

	mov   r3, #0
	ldr   r1, [r2, #0]
	stm   r2, {r0, r3}

	@ Save old thread's context
	mrs  r2, spsr
	str  r2, [r1, #16*4]
	@ ---- PROBE (new this pass): r2/r3/ip all confirmed dead here (see
	@ rationale above - the real code's own next use of each is an
	@ unconditional pop overwrite). r0/r1/lr untouched. Zero stack use. ----
	ldr   ip, =0x02ff9404          @ &irqTailWriteIndex
	ldr   r3, [ip]
	add   r3, r3, #1
	str   r3, [ip]
	sub   r3, r3, #1
	and   r3, r3, #3               @ slot index (0..3)
	ldr   ip, =0x02ff9410          @ entries base
	add   ip, ip, r3, lsl #4
	str   r1, [ip, #0]             @ old thread's context pointer
	str   r2, [ip, #4]             @ SPSR value just written to ctx->psr
	str   sp, [ip, #8]             @ live SP_irq at this exact instant
	@ v10 addition (lead's own explicit ask, native-sdk-checkpoint-
	@ v9-20260917 review: "independent ring counters do not establish
	@ cross-ring interleaving unless correlated through shared sequence/
	@ timestamp... unused fourth IRQ word could hold restore-index at
	@ save or global event sequence"): stamp the same shared, monotonic
	@ counter arm7SchedulerProbe.s's two rings now also stamp, into what
	@ was this entry's unused padding word - r2 (SPSR value, already
	@ stored above) and r3 (already free) reused, no new registers, no
	@ stack use added.
	ldr   r3, =0x02ff9450          @ &globalEventSeq (shared across all probe rings)
	ldr   r2, [r3]
	add   r2, r2, #1
	str   r2, [r3]
	str   r2, [ip, #12]            @ this entry's own global sequence stamp
	@ ---- original code resumes, verbatim, unchanged from here ----
	pop  {r2,r3}
	stm  r1!, {r2,r3}
	pop  {r2,r3,r12,lr}
	sub  lr, lr, #4
	stm  r1, {r2-r14}^
	str  lr, [r1, #(15-2)*4]
	msr  cpsr_c, #(ARM_PSR_I | ARM_PSR_F | ARM_PSR_MODE_SVC)
	str  sp, [r1, #(17-2)*4]

	@ Load new thread's context
	b    armContextLoadFromSvc

.LcheckIrqWait2:
	@ As above, but for the second IRQ controller
	mov   r3, r1, lsl r2
	ldr   r2, =__sched_state
	ldr   r1, [r2, #6*4]
	ands  r3, r3, r1
	beq   .LcheckReschedule

	bic   r1, r1, r3
	str   r1, [r2, #6*4]

	ldr   r12, =__irq_flags2
	ldr   r1, [r12]
	bic   r1, r1, r3
	str   r1, [r12]

	add   r0, r2, #7*4
	b     .LcontUnblockIrqWaitThreads

FUNC_END
