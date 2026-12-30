// ---- home-guest note begin ----
// Vendored from devkitPro/calico 81b75e314d57ed1784545e28554e567f26f572f1
// (calico 1.2.0-1, the archive the menu links), source/nds/irq_handler.32.s.
// LOCAL CHANGE for guest Home (lane/home-guest-runtime, 2026-09-22): with
// CALICO_GUEST_MODE the file defines __hg_irq_entry instead of
// __arm_excpt_irq. Everything outside the `// home-guest` blocks is the
// upstream file byte for byte (tools/host-tests/home_guest_calico_test.py
// rebuilds it and checks its hash). License: ../../COPYING (ZPL-2.1).
// ---- home-guest note end ----
// SPDX-License-Identifier: ZPL-2.1
// SPDX-FileCopyrightText: Copyright fincs, devkitPro
#include <calico/asm.inc>
#include <calico/arm/psr.h>
#include <calico/nds/mm.h>
#include <calico/nds/io.h>

#if CALICO_GUEST_MODE // home-guest

@ Guest Home IRQ entry (homeGuestAbi.h section 5).
@
@ A guest never installs exception vectors: while it runs, the supervisor puts
@ this function in [DTCM+3FFCh] and the BIOS calls it like any NDS9 IRQ
@ handler: IRQ mode, ARM state, IRQs masked, lr = the BIOS return, and the
@ BIOS frame {r0-r3,r12,lr} on SP_irq. So this is the upstream ARM7 path (the
@ ARM7 is entered the same way) with the single ARM9 IRQ controller and its
@ lowest-bit selection:
@  - only IE & IF & __hg_irq_owned is ever acknowledged; any other pending bit
@    belongs to the paused game and stays set (ABI: ack only what you enabled),
@    and a source enabled without being owned is taken back out of IE;
@  - the mask rides on the IRQ stack next to the BIOS return, where upstream
@    ARM9 parks it in CP15 c13 (a guest writes no CP15 register but c7);
@  - a thread switch rebuilds the interrupted thread's context from the BIOS
@    frame, exactly as the upstream ARM7 path does.

FUNC_START32 __hg_irq_entry

	@ Retrieve active interrupt mask, limited to the sources this guest owns
	ldr   r12, =MM_IO + IO_IE
	ldm   r12, {r0, r1}       @ read both IE and IF at the same time
	and   r1, r0, r1          @ r1 <- IO_IE & IO_IF
	ldr   r2, =__hg_irq_owned
	ldr   r2, [r2]
	bics  r3, r1, r2          @ r3 <- pending sources enabled but not owned
	bne   .Lstray
.Lowned:
	ands  r0, r1, r2          @ r0 <- only what this guest owns
	bxeq  lr                  @ nothing of ours: back to the BIOS

	@ Select an interrupt (LSB has priority)
	neg   r1, r0
	and   r1, r1, r0
	clz   r2, r1
	mov   r3, #1
	rsb   r1, r2, #31
	mov   r2, r3, lsl r1

	@ Acknowledge the interrupt
	str   r2, [r12, #IO_IF-IO_IE]

	@ __irq_flags |= cur_irq_mask; count it for the exit report
	ldr   r3, =__irq_flags
	ldr   r0, [r3]
	orr   r0, r0, r2
	str   r0, [r3]
	ldr   r3, =__hg_irq_count
	ldr   r0, [r3]
	add   r0, r0, #1
	str   r0, [r3]

	@ Load the handler and call it (cur_irq_mask and the BIOS return ride on the stack)
	ldr   r3, =__irq_table
	ldr   r3, [r3, r1, lsl #2]
	push  {r2, lr}
#ifdef HG_PROFILE
	@ Profiling builds only: the interrupted pc for a sampling handler (the BIOS
	@ frame {r0-r3,r12,lr} sits above the two words just pushed; its lr is pc + 4)
	ldr   r0, [sp, #28]
	sub   r0, r0, #4
	ldr   r1, =__hg_irq_pc
	str   r0, [r1]
#endif
	cmp   r3, #0
	blxne r3

	@ Check if thread rescheduling is needed
	ldr   r3, [sp, #0]        @ r3 <- cur_irq_mask
	ldr   r2, =__sched_state
	ldr   r1, [r2, #3*4]      @ r1 <- s_irqWaitMask
	ands  r3, r3, r1          @ cur_irq_mask &= s_irqWaitMask
	beq   .LcheckReschedule   @ if (!cur_irq_mask) -> skip this section

	@ s_irqWaitMask &= ~cur_irq_mask
	bic   r1, r1, r3
	str   r1, [r2, #3*4]

	@ __irq_flags &= ~cur_irq_mask
	ldr   r12, =__irq_flags
	ldr   r1, [r12]
	bic   r1, r1, r3
	str   r1, [r12]

	@ threadUnblock(&irqWaitList, -1, ThrUnblockMode_ByMask, cur_irq_mask)
	add   r0, r2, #4*4
	mov   r1, r3
	bl    threadUnblockAllByMask

	@ Check if we have a pending reschedule
	ldr   r2, =__sched_state
.LcheckReschedule:
	add   sp, sp, #8          @ drop {cur_irq_mask, BIOS return}
	ldr   r0, [r2, #4]        @ r0 <- s_deferredThread
	cmp   r0, #0
	ldreq pc, [sp, #-4]       @ Return to BIOS if not

	@ s_curThread = s_deferredThread; s_deferredThread = NULL;
	mov   r3, #0
	ldr   r1, [r2, #0]
	stm   r2, {r0, r3}

	@ Save old thread's context (from the BIOS frame)
	mrs  r2, spsr
	str  r2, [r1, #16*4]
	pop  {r2,r3}
	stm  r1!, {r2,r3}
	pop  {r2,r3,r12,lr}
	sub  lr, lr, #4           @ the BIOS saved the interrupted pc + 4
	stm  r1, {r2-r14}^
	str  lr, [r1, #(15-2)*4]
	msr  cpsr_c, #(ARM_PSR_I | ARM_PSR_F | ARM_PSR_MODE_SVC)
	str  sp, [r1, #(17-2)*4]

	@ Load new thread's context
	b    armContextLoadFromSvc

.Lstray:
	@ A source some guest code enabled without owning it. Its IF bit belongs to
	@ the paused game and is never acknowledged; it leaves IE instead, so it
	@ cannot hold the IRQ line (the supervisor restores IE at exit).
	bic   r0, r0, r3
	str   r0, [r12]           @ IE &= ~strays
	ldr   r0, =__hg_irq_strays
	ldr   r3, [r0]
	add   r3, r3, #1
	str   r3, [r0]
	b     .Lowned

FUNC_END

#else // home-guest
#if defined(ARM9)

FUNC_START32 __arm_excpt_irq

	sub   lr, lr, #4
	push  {r0-r3,r12,lr}

#elif defined(ARM7)

FUNC_START32 __irq_handler

#endif

	@ Retrieve active interrupt mask
	ldr   r12, =MM_IO + IO_IE
	ldm   r12, {r0, r1}       @ read both IE and IF at the same time
	ands  r0, r0, r1          @ r0 <- IO_IE & IO_IF
#if defined(ARM9)
	ldmeqia sp!, {r0-r3,r12,pc}^ @ GAS doesn't like pop {reglist}^; so use the "real" opcode instead
#elif defined(ARM7)
	bne   1f

	@ Try the second IRQ controller
	add   r12, r12, #IO_IE2-IO_IE
	ldm   r12, {r0, r1}
	ands  r0, r0, r1
	bxeq  lr
1:
#endif

	@ Select an interrupt (LSB has priority)
#if defined(ARM9)
	neg   r1, r0
	and   r1, r1, r0
	clz   r2, r1
	mov   r3, #1
	rsb   r1, r2, #31
	mov   r2, r3, lsl r1

	ldr   r3, =__irq_flags
#elif defined(ARM7)
	mov   r3, #1              @ dummy 1 needed for shifting
	mov   r1, #0              @ bit counter
1:	ands  r2, r0, r3, lsl r1  @ r2 -> cur_irq_mask
	addeq r1, r1, #1          @ r1 -> cur_irq_id
	beq   1b

	@ Adjust for the second IRQ controller
	tst   r12, #8
	ldreq r3, =__irq_flags
	ldrne r3, =__irq_flags2
	addne r1, r1, #32
#endif

	@ Acknowledge the interrupt
	str   r2, [r12, #IO_IF-IO_IE]

	@ __irq_flags{2} |= cur_irq_mask
	ldr   r0, [r3]
	orr   r0, r0, r2
	str   r0, [r3]

	@ Load the handler and call it
	ldr   r3, =__irq_table
	ldr   r3, [r3, r1, lsl #2]
#if defined(ARM7)
	push  {r1, lr} @ save irq_id & BIOS return address
#elif defined(ARM9)
	mcr   p15, 0, r2, c13, c0, 1 @ save irq_mask abusing CP15 "Trace Process ID" to shave off stack usage
#endif
	cmp   r3, #0
#if defined(ARM7)
	adr   lr, 1f
	moveq r3, lr @ avoid crashing if no handler is registered
	bx    r3
1:
#elif defined(ARM9)
	blxne r3
#endif

	@ Check if thread rescheduling is needed
#if defined(ARM7)
	ldr   r0, [sp, #0]       @ r0 <- cur_irq_id
	mov   r1, #1
	subs  r2, r0, #32
	bhs   .LcheckIrqWait2
	mov   r3, r1, lsl r0     @ r3 <- cur_irq_mask
#elif defined(ARM9)
	mrc   p15, 0, r3, c13, c0, 1 @ r3 <- cur_irq_mask
#endif
	ldr   r2, =__sched_state
	ldr   r1, [r2, #3*4]     @ r1 <- s_irqWaitMask
	ands  r3, r3, r1         @ cur_irq_mask &= s_irqWaitMask
	beq   .LcheckReschedule  @ if (!cur_irq_mask) -> skip this section

	@ s_irqWaitMask &= ~cur_irq_mask
	bic   r1, r1, r3
	str   r1, [r2, #3*4]

	@ __irq_flags &= ~cur_irq_mask
	ldr   r12, =__irq_flags
	ldr   r1, [r12]
	bic   r1, r1, r3
	str   r1, [r12]

	@ threadUnblock(&irqWaitList, -1, ThrUnblockMode_ByMask, cur_irq_mask)
	add   r0, r2, #4*4
.LcontUnblockIrqWaitThreads:
	mov   r1, r3
	bl    threadUnblockAllByMask

	@ Check if we have a pending reschedule
	ldr   r2, =__sched_state
.LcheckReschedule:
#if defined(ARM7)
	add   sp, sp, #8
#endif
	ldr   r0, [r2, #4] @ r0 <- s_deferredThread
	cmp   r0, #0
#if defined(ARM7)
	ldreq pc, [sp, #-4] @ Return to BIOS if not
#elif defined(ARM9)
	ldmeqia sp!, {r0-r3,r12,pc}^
#endif

	@ s_curThread = s_deferredThread; s_deferredThread = NULL;
	mov   r3, #0
	ldr   r1, [r2, #0]
	stm   r2, {r0, r3}

	@ Save old thread's context
	mrs  r2, spsr
	str  r2, [r1, #16*4]
	pop  {r2,r3}
	stm  r1!, {r2,r3}
	pop  {r2,r3,r12,lr}
#if defined(ARM7)
	sub  lr, lr, #4
#endif
	stm  r1, {r2-r14}^
	str  lr, [r1, #(15-2)*4]
	msr  cpsr_c, #(ARM_PSR_I | ARM_PSR_F | ARM_PSR_MODE_SVC)
	str  sp, [r1, #(17-2)*4]

	@ Load new thread's context
	b    armContextLoadFromSvc

#if defined(ARM7)
.LcheckIrqWait2:
	@ As above, but for the second IRQ controller
	mov   r3, r1, lsl r2     @ r3 <- cur_irq_mask
	ldr   r2, =__sched_state
	ldr   r1, [r2, #6*4]     @ r1 <- s_irqWaitMask2
	ands  r3, r3, r1         @ cur_irq_mask &= s_irqWaitMask2
	beq   .LcheckReschedule  @ if (!cur_irq_mask) -> skip this section

	@ s_irqWaitMask2 &= ~cur_irq_mask
	bic   r1, r1, r3
	str   r1, [r2, #6*4]

	@ __irq_flags2 &= ~cur_irq_mask
	ldr   r12, =__irq_flags2
	ldr   r1, [r12]
	bic   r1, r1, r3
	str   r1, [r12]

	@ threadUnblock(&irqWaitList2, -1, ThrUnblockMode_ByMask, cur_irq_mask)
	add   r0, r2, #7*4
	b     .LcontUnblockIrqWaitThreads
#endif

FUNC_END
#endif // home-guest
