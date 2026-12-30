@ Guest Home: the image header, entry() and the way back to the supervisor.
@
@ Contract: homeGuestAbi.h (ABI 2.2) sections 2 and 4.
@  - The header is the first 64 bytes of the image, at HGA_ASM_GUEST_BASE.
@  - entry(boot) is reached with BLX in SYS mode, CPSR I=1 F=1, IME=0, IE=0,
@    on supervisor stacks. It checks the boot block before touching lent
@    memory, keeps the caller frame, moves SYS, SVC and IRQ onto the guest
@    stacks in lent memory, and runs the start-up (hgStartup.c).
@  - __hg_leave(code) returns from entry() with r0 = code, from anywhere:
@    main() returning, exit(), abort(), assert(), a fault. It puts back the
@    SYS/SVC/IRQ banked registers and CPSR the caller had, so the supervisor
@    gets its own frame back exactly (the ABI does not ask for the banked
@    ones; keeping them costs nothing).
@
@ In a guest link this file takes the place of Calico bootstub_arm9.s: no CP15
@ control-register write, no TCM setup, no exception vectors, no ARM7
@ handshake, no clock change, no crt0 copy.

#include <calico/asm.inc>
#include <calico/arm/psr.h>
#include "hgAbiAsm.h"

#ifndef HG_MIN_HEAP_BYTES
#error "HG_MIN_HEAP_BYTES must be set by the guest build"
#endif
#ifndef HG_GUEST_FLAGS
#error "HG_GUEST_FLAGS must be set by the guest build"
#endif
#ifndef HG_HEAP_BUDGET_BYTES
#error "HG_HEAP_BUDGET_BYTES must be set by the guest build"
#endif
#ifndef HG_HEAP_FIRST_BYTES
#define HG_HEAP_FIRST_BYTES 0
#endif

#define MODE_BITS          (ARM_PSR_I | ARM_PSR_F)

@------------------------------------------------------------------------------
@ The image header (HomeGuestHeader, 64 bytes)
@------------------------------------------------------------------------------
	.section .hg_header, "a", %progbits
	.align 5
	.global __hg_image_header
	.type   __hg_image_header, %object
__hg_image_header:
	.word  HGA_ASM_GUEST_MAGIC
	.hword HGA_ASM_ABI_MAJOR
	.hword HGA_ASM_ABI_MINOR
	.word  64                                  @ headerBytes
	.word  __hg_image_end - HGA_ASM_GUEST_BASE     @ imageBytes
	.word  0                                   @ imageCrc32: set in the .hgi by pack_guest.py
	.word  __hg_entry                          @ entry (ARM)
	.word  __hg_irq_entry                      @ irqEntry (ARM)
	.word  __hg_lent_end - HGA_ASM_LENT_HI_BASE    @ lentHiBytes
	.word  HG_MIN_HEAP_BYTES                   @ minHeapBytes
	#ifdef HOME_GUEST_MENU
	.word  HG_GUEST_FLAGS | 4                  @ request independent audio
#else
	.word  HG_GUEST_FLAGS
#endif
	.word  HG_HEAP_BUDGET_BYTES                @ heapBudgetBytes (2.2)
	.word  __hg_first_frame_offset             @ firstFrame (2.2): ds9_guest.ld, 0 without hgGuestFirstFrame
#if HG_SAYS_ABI_MINOR >= 6
	.word  __hg_keep_plan - HGA_ASM_GUEST_BASE @ keep (2.6, section 6d): the photo plans, goOn, the aside block
	.word  0                                   @ imageSum (2.8): set in the .hgi by pack_guest.py
	.word  HG_HEAP_FIRST_BYTES                 @ heapFirstBytes (2.8, section 3c)
	.word  hgPen7                              @ pen7: the ARM7's routine for the pen (hgPen7.c)
#else
	.word  0, 0, 0, 0                          @ reserved
#endif
	.size  __hg_image_header, . - __hg_image_header

@------------------------------------------------------------------------------
@ The caller frame, in lent memory outside the BSS the start-up clears
@ (section .hg_keep, right above the stacks in lent_hi).
@------------------------------------------------------------------------------
	.section .hg_keep, "aw", %nobits
	.align 5
	.global __hg_keep
	.type   __hg_keep, %object
__hg_keep:
	.space 192
	.size  __hg_keep, 192

#define K_SUPER_SP    0
#define K_SUPER_CPSR  4
#define K_SYS_SP      8
#define K_SYS_LR      12
#define K_SVC_SP      16
#define K_SVC_LR      20
#define K_SVC_SPSR    24
#define K_IRQ_SP      28
#define K_IRQ_LR      32
#define K_IRQ_SPSR    36
@ 2.6, the kept guest. K_VIA_GOON: this call came through __hg_go_on, whose caller frame is in K_GO_*
@ (nothing of it is on the caller's stack). G_*: the guest's own registers while it is put aside.
#define K_VIA_GOON    40
#define K_GO_R4       44      /* r4-r11, lr: nine words */
#define G_R4          80      /* r4-r11: eight words */
#define G_SP          112
#define G_LR          116
#define G_CPSR        120
#define G_SVC_SP      124
#define G_SVC_LR      128
#define G_SVC_SPSR    132
#define G_IRQ_SP      136
#define G_IRQ_LR      140
#define G_IRQ_SPSR    144

@------------------------------------------------------------------------------
@ uint32_t __hg_entry(const HomeGuestBoot *boot)
@------------------------------------------------------------------------------
FUNC_START32 __hg_entry
	push  {r4-r11, lr}                  @ the caller frame, on the caller stack

	@ Nothing is written until the boot block says lent_hi holds our span.
	cmp   r0, #0
	beq   .Lbad_boot
	ldr   r1, [r0, #HGA_ASM_BOOT_OFF_MAGIC]
	ldr   r2, =HGA_ASM_BOOT_MAGIC
	cmp   r1, r2
	bne   .Lbad_boot
	ldrh  r1, [r0, #HGA_ASM_BOOT_OFF_ABI_MAJOR]
	cmp   r1, #HGA_ASM_ABI_MAJOR
	bne   .Lbad_boot
	ldr   r1, [r0, #HGA_ASM_BOOT_OFF_LENT_COUNT]
	cmp   r1, #0
	beq   .Lbad_boot
	ldr   r1, [r0, #HGA_ASM_BOOT_OFF_LENT0]
	ldr   r2, =HGA_ASM_LENT_HI_BASE
	cmp   r1, r2
	bne   .Lbad_boot
	ldr   r1, [r0, #HGA_ASM_BOOT_OFF_LENT0 + 4]
	ldr   r2, =__hg_lent_end
	cmp   r1, r2
	blo   .Lbad_boot

	mrs   r12, cpsr
	orr   r1, r12, #MODE_BITS
	msr   cpsr_c, r1                    @ same mode, IRQ/FIQ masked (the ABI says they are)
	ldr   r2, =__hg_keep
	str   sp,  [r2, #K_SUPER_SP]
	str   r12, [r2, #K_SUPER_CPSR]
	mov   r1, #0
	str   r1,  [r2, #K_VIA_GOON]        @ this call's frame is on the caller's stack (lent memory holds leftovers)

	@ Keep the banked registers the guest is about to change.
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SYS)
	str   sp, [r2, #K_SYS_SP]
	str   lr, [r2, #K_SYS_LR]
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SVC)
	mrs   r3, spsr
	str   sp, [r2, #K_SVC_SP]
	str   lr, [r2, #K_SVC_LR]
	str   r3, [r2, #K_SVC_SPSR]
	ldr   sp, =__hg_sp_svc
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_IRQ)
	mrs   r3, spsr
	str   sp, [r2, #K_IRQ_SP]
	str   lr, [r2, #K_IRQ_LR]
	str   r3, [r2, #K_IRQ_SPSR]
	ldr   sp, =__hg_sp_irq

	@ The guest main thread runs in SYS mode on its own stack.
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SYS)
	ldr   sp, =__hg_sp_usr
	mov   lr, #0
	ldr   r1, =__hg_start               @ r0 = boot, still intact
	blx   r1                            @ never returns
1:	b     1b

.Lbad_boot:
	ldr   r0, =HG_ASM_FAULT_BAD_BOOT        @ nothing was touched: plain return
	pop   {r4-r11, pc}
FUNC_END

@ The caller is already saved in __hg_keep. Re-entering __hg_entry here
@ would save ourselves over the supervisor, in particular after goOn.
@ No IRQ, SVC or other guest thread runs across this boundary.
FUNC_START32 __hg_reopen
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SVC)
	ldr   sp, =__hg_sp_svc
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_IRQ)
	ldr   sp, =__hg_sp_irq
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SYS)
	ldr   sp, =__hg_sp_usr
	mov   lr, #0
	ldr   r1, =__hg_start
	bx    r1
FUNC_END

@------------------------------------------------------------------------------
@ void __hg_leave(uint32_t code): back to the supervisor from any mode/stack.
@ The C side (hgExit) has already put the guest hardware state back.
@------------------------------------------------------------------------------
FUNC_START32 __hg_leave
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SYS)
	ldr   r2, =__hg_keep
	ldr   sp, [r2, #K_SYS_SP]
	ldr   lr, [r2, #K_SYS_LR]
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SVC)
	ldr   r3, [r2, #K_SVC_SPSR]
	ldr   sp, [r2, #K_SVC_SP]
	ldr   lr, [r2, #K_SVC_LR]
	msr   spsr_fsxc, r3
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_IRQ)
	ldr   r3, [r2, #K_IRQ_SPSR]
	ldr   sp, [r2, #K_IRQ_SP]
	ldr   lr, [r2, #K_IRQ_LR]
	msr   spsr_fsxc, r3

	@ The caller mode and stack, then its exact CPSR.
	ldr   r3, [r2, #K_SUPER_CPSR]
	orr   r1, r3, #MODE_BITS
	msr   cpsr_c, r1
	ldr   sp, [r2, #K_SUPER_SP]
	ldr   r1, [r2, #K_VIA_GOON]
	cmp   r1, #0
	bne   .Lvia_go_on
	msr   cpsr_fsxc, r3
	pop   {r4-r11, pc}                  @ r0 = code
.Lvia_go_on:                            @ the call was goOn: its caller's frame is in the keep area
	mov   r1, #0
	str   r1, [r2, #K_VIA_GOON]
	add   r1, r2, #K_GO_R4
	ldmia r1, {r4-r11, lr}
	msr   cpsr_fsxc, r3
	bx    lr                            @ r0 = code
FUNC_END

@------------------------------------------------------------------------------
@ const HomeGuestBoot *__hg_aside(uint32_t code): the guest is put aside (2.6,
@ section 6d). Called in SYS mode with interrupts masked, the hardware state
@ already given back (hgAside, hgStartup.c). Keeps the guest's own registers of
@ all three modes and returns `code` to the supervisor as __hg_leave does. It
@ comes back, much later, as the return of this call, with the boot block of
@ the next visit: __hg_go_on below.
@------------------------------------------------------------------------------
FUNC_START32 __hg_aside
	ldr   r2, =__hg_keep
	add   r3, r2, #G_R4
	stmia r3, {r4-r11}
	str   sp, [r2, #G_SP]
	str   lr, [r2, #G_LR]
	mrs   r1, cpsr
	str   r1, [r2, #G_CPSR]
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SVC)
	mrs   r1, spsr
	str   sp, [r2, #G_SVC_SP]
	str   lr, [r2, #G_SVC_LR]
	str   r1, [r2, #G_SVC_SPSR]
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_IRQ)
	mrs   r1, spsr
	str   sp, [r2, #G_IRQ_SP]
	str   lr, [r2, #G_IRQ_LR]
	str   r1, [r2, #G_IRQ_SPSR]
	b     __hg_leave                    @ r0 = code, untouched
FUNC_END

@------------------------------------------------------------------------------
@ uint32_t __hg_go_on(const HomeGuestBoot *boot): HomeGuestKeep.goOn. Entered as
@ entry() is, on the stack pointer entry() was entered on; nothing is pushed
@ there. The caller's frame goes into the keep area, the supervisor's banked
@ registers are kept as entry() keeps them, the guest's own come back, and
@ the guest goes on as the return of __hg_aside with r0 = boot.
@------------------------------------------------------------------------------
FUNC_START32 __hg_go_on
	mrs   r12, cpsr
	orr   r1, r12, #MODE_BITS
	msr   cpsr_c, r1
	ldr   r2, =__hg_keep
	str   sp,  [r2, #K_SUPER_SP]
	str   r12, [r2, #K_SUPER_CPSR]
	add   r1, r2, #K_GO_R4
	stmia r1, {r4-r11, lr}
	mov   r1, #1
	str   r1, [r2, #K_VIA_GOON]

	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SYS)
	str   sp, [r2, #K_SYS_SP]
	str   lr, [r2, #K_SYS_LR]
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SVC)
	mrs   r3, spsr
	str   sp, [r2, #K_SVC_SP]
	str   lr, [r2, #K_SVC_LR]
	str   r3, [r2, #K_SVC_SPSR]
	ldr   sp, [r2, #G_SVC_SP]
	ldr   lr, [r2, #G_SVC_LR]
	ldr   r3, [r2, #G_SVC_SPSR]
	msr   spsr_fsxc, r3
	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_IRQ)
	mrs   r3, spsr
	str   sp, [r2, #K_IRQ_SP]
	str   lr, [r2, #K_IRQ_LR]
	str   r3, [r2, #K_IRQ_SPSR]
	ldr   sp, [r2, #G_IRQ_SP]
	ldr   lr, [r2, #G_IRQ_LR]
	ldr   r3, [r2, #G_IRQ_SPSR]
	msr   spsr_fsxc, r3

	msr   cpsr_c, #(MODE_BITS | ARM_PSR_MODE_SYS)
	add   r1, r2, #G_R4
	ldmia r1, {r4-r11}
	ldr   sp, [r2, #G_SP]
	ldr   lr, [r2, #G_LR]
	ldr   r3, [r2, #G_CPSR]
	msr   cpsr_fsxc, r3                 @ the guest's own (SYS, interrupts masked as hgAside had them)
	bx    lr                            @ r0 = boot: the return of __hg_aside
FUNC_END
