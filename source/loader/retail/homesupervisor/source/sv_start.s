@ Supervisor v2 ("guest Home"): image header, entry, CPU-context handoff,
@ CP15 and cache primitives. ARM code, linked at HSV_BASE (0x02AD0000).
@ Contract: retail/common/include/home_supervisor.h and homeGuestAbi.h.
@
@ Nothing here may use a stack that belongs to the paused game. hsvEnter
@ moves to the supervisor stack before calling C; hsvCallGuest saves every
@ banked register, points each mode at a supervisor stack in lent memory,
@ and puts the game's values back after the guest returns.

	.syntax unified
	.arm

#include "home_supervisor_asm.h"
#define HSV_RES_STACK_SYS   HSV_ASM_RES_STACK_SYS
#define HSV_RES_STACK_IRQ   HSV_ASM_RES_STACK_IRQ
#define HSV_RES_STACK_SVC   HSV_ASM_RES_STACK_SVC
#define HSV_RES_STACK_FAULT HSV_ASM_RES_STACK_FAULT
#define HSV_RES_PRESENT     HSV_ASM_RES_PRESENT
#define HSV_RES_FAULT       HSV_ASM_RES_FAULT
#define HGA_EXIT_FAULT      0x80000000
#define HGA_EXIT_FORCED     0x80000001   /* homeGuestAbi.h */

#define MODE_FIQ 0x11
#define MODE_IRQ 0x12
#define MODE_SVC 0x13
#define MODE_ABT 0x17
#define MODE_UND 0x1B
#define MODE_SYS 0x1F
#define NO_INT   0xC0

@ ---------------------------------------------------------------------------
@ Image header: the first bytes at HSV_BASE (HsvImageHeader).
@ ---------------------------------------------------------------------------
	.section .svheader, "ax"
	.align 2
	.global hsvImageHeader
hsvImageHeader:
	.word 0x32565348                 @ 'HSV2'
	.word 1                          @ HSV_IMAGE_VERSION
	.word __sv_image_end - hsvImageHeader
	.word hsvEnter
	.word hsvOracleEntry
	.word hsvOracleExit
	.word __sv_bss_start
	.word __sv_bss_end
	.word hsvWanted
	.word hsvSeal
#ifdef HOME_HUD
	.word hsvNoHud, hsvNoHud         @ the level pill (home_hud.h): the loader puts its two entries here
#else
	.word 0, 0
#endif
#ifdef HSV_KEPT
	.word 0, 0, hsvTop, 0, 0         @ for a visit in a DSi-mode program the painter is part of this image (homekeeper/homekept.ld)
#else
	.space 12, 0                     @ the write watch (sv_watch.h): the loader puts its words here, out of the pill's file
	.word hsvLines                   @ line effects the game makes itself (sv_lines.h)
	.word hsvRead                    @ before a card read
#endif
#ifdef HOME_HUD
hsvNoHud:
	bx    lr
#endif

@ ---------------------------------------------------------------------------
@ uint32_t hsvSeal(void)
@ At install, before the game runs: the loader's ARM9 program, which only
@ waits then, calls this when the loader's ARM7 has the guest's image in
@ place. home_guard.h hsgSeal: the image's CRC-32 and its guard. Nothing is
@ cached there, so the loop runs from ITCM with its tables and its stack in
@ DTCM (the loader put them at 0 and 0x00800000 and cleared them; so they
@ are left).
@ ---------------------------------------------------------------------------
	.section .text.hsvSeal, "ax"
	.align 2
	.global hsvSeal
hsvSeal:
	stmfd sp!, {r4-r6, lr}
	mrc   p15, 0, r4, c1, c0, 0
	orr   r0, r4, #0x50000           @ both on
	bic   r0, r0, #0xA0000           @ and readable
	mcr   p15, 0, r0, c1, c0, 0
	mov   r5, sp
	ldr   r0, =__sv_seal
	ldr   r1, =__sv_seal_end
	sub   r1, r1, r0
	mov   r2, #0
1:	ldr   r3, [r0, r2]
	str   r3, [r2], #4
	cmp   r2, r1
	blo   1b
	mov   r0, #0x00800000
	add   sp, r0, #0x4000
	mov   r12, #0
	blx   r12
	mov   r6, r0
	mov   sp, r5
	mov   r0, #0
	mov   r1, #0x00800000
	mov   r2, #0
2:	str   r2, [r0], #4
	str   r2, [r1], #4
	cmp   r0, #0x4000
	blo   2b
	mcr   p15, 0, r4, c1, c0, 0
	mov   r0, r6
	ldmfd sp!, {r4-r6, pc}
	.ltorg

@ ---------------------------------------------------------------------------
@ uint32_t hsvEnter(const HsvCe9Link *link)
@ Called by ce9 on IPC sync 9, from inside the paused game's IRQ handling, in a
@ privileged mode. Saves the caller's callee-saved registers, SP, LR and CPSR
@ in hsvCaller, runs hsvMain on the supervisor stack, and returns with all of
@ them exactly as they were (r0 = HSV_RET_*; r1-r3, r12 and the flags are
@ scratch per AAPCS).
@ The two labels are the state oracle's breakpoints: at hsvOracleEntry nothing
@ has been modified yet; at hsvOracleExit everything has been put back.
@ ---------------------------------------------------------------------------
	.section .text.hsvEnter, "ax"
	.align 5
	.global hsvEnter
	.global hsvOracleEntry
	.global hsvOracleExit
	.type hsvEnter, %function
hsvEnter:
hsvOracleEntry:
	ldr   r12, =hsvCaller
	stmia r12, {r4-r11, sp, lr}
	mrs   r1, cpsr
	str   r1, [r12, #40]
	ldr   sp, =__sv_stack_top
	bl    hsvMain
	ldr   r12, =hsvCaller
	ldr   r1, [r12, #40]
	msr   cpsr_c, r1                 @ the caller's mode and I/F bits
	ldmia r12, {r4-r11, sp, lr}
hsvOracleExit:
	bx    lr
	.pool
	.size hsvEnter, .-hsvEnter

@ ---------------------------------------------------------------------------
@ uint32_t hsvCallGuest(uint32_t entry, const HomeGuestBoot *boot,
@                       const uint32_t *guestMpu, const uint32_t *svMpu)
@ Called by hsvMain with IRQs masked (CPSR I/F set, IME=0).
@   1. saves the banked SP/LR/SPSR of FIQ (plus r8-r12), IRQ, SVC, ABT, UND and
@      SYS into hsvBanked and points each mode at a supervisor stack;
@   2. switches the MPU to the guest map (guestMpu, 13 words);
@   3. calls entry(boot) in SYS mode with I/F set, on the default SYS stack;
@   4. on return: I/F set, IME=0, MPU back to the supervisor map (svMpu),
@      every banked register put back, back to the calling mode on the
@      supervisor stack. Returns the guest's r0.
@ The calling mode's own SP and LR are the supervisor's here (hsvEnter keeps
@ the game's in hsvCaller), so they are neither saved nor restored below.
@ ---------------------------------------------------------------------------
	.section .text.hsvCallGuest, "ax"
	.align 2
	.global hsvCallGuest
	.type hsvCallGuest, %function
hsvCallGuest:
	stmfd sp!, {r4-r11, lr}
	ldr   r12, =hsvGuestCall
	str   sp, [r12, #0]              @ supervisor SP
	str   r3, [r12, #4]              @ supervisor MPU table
	mrs   r4, cpsr
	str   r4, [r12, #8]              @ calling mode + I/F
	str   r2, [r12, #16]             @ guest MPU table
	mov   r5, r0                     @ entry
	mov   r6, r1                     @ boot
	and   r7, r4, #0x1F              @ calling mode

	ldr   r0, =hsvBanked             @ r0-r3 are not banked in any mode
	@ FIQ: r8-r12, SP, LR, SPSR
	msr   cpsr_c, #(MODE_FIQ | NO_INT)
	stmia r0!, {r8-r12}
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	ldr   sp, =HSV_RES_STACK_FAULT
	@ IRQ
	msr   cpsr_c, #(MODE_IRQ | NO_INT)
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	ldr   sp, =HSV_RES_STACK_IRQ
	@ SVC
	msr   cpsr_c, #(MODE_SVC | NO_INT)
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	ldr   sp, =HSV_RES_STACK_SVC
	@ ABT
	msr   cpsr_c, #(MODE_ABT | NO_INT)
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	ldr   sp, =HSV_RES_STACK_FAULT
	@ UND
	msr   cpsr_c, #(MODE_UND | NO_INT)
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	ldr   sp, =HSV_RES_STACK_FAULT
	@ SYS (shares SP/LR with USR)
	msr   cpsr_c, #(MODE_SYS | NO_INT)
	str   sp, [r0], #4
	str   lr, [r0], #4
	ldr   sp, =HSV_RES_STACK_SYS

	@ guest MPU map (leaf, no stack)
	ldr   r12, =hsvGuestCall
	ldr   r0, [r12, #16]
	bl    hsvMpuLoadTable

	@ the guest: SYS mode, IRQs masked, r0 = boot
	mov   r0, r6
	blx   r5

	@ --- back from the guest (any register but the static slots is suspect) ---
	@ Also reached from hsvFaultCatch, in the exception's mode with the guest
	@ map loaded and r0 = HGA_EXIT_FAULT.
	@ The arena is still read-only here (guest map): no store to it until the
	@ supervisor map is back. hsvMpuLoadTable leaves r8 alone.
	.global hsvGuestReturned
hsvGuestReturned:
	msr   cpsr_c, #(MODE_SYS | NO_INT)
	mov   r8, r0                     @ exit code
	mov   r1, #0x04000000
	mov   r2, #0
	str   r2, [r1, #0x208]           @ IME = 0 (I/O is writable in both maps)
	ldr   r12, =hsvGuestCall
	ldr   r0, [r12, #4]
	bl    hsvMpuLoadTable            @ supervisor MPU map (cleans and invalidates the D-cache first)
	ldr   r12, =hsvGuestCall
	str   r8, [r12, #12]             @ exit code

	ldr   r12, =hsvGuestCall
	ldr   r4, [r12, #8]
	and   r7, r4, #0x1F              @ calling mode
	ldr   r0, =hsvBanked
	@ FIQ
	msr   cpsr_c, #(MODE_FIQ | NO_INT)
	ldmia r0!, {r8-r12}
	ldr   r1, [r0], #4
	ldr   r2, [r0], #4
	ldr   r3, [r0], #4
	cmp   r7, #MODE_FIQ
	movne sp, r1
	movne lr, r2
	msr   spsr_cxsf, r3
	@ IRQ
	msr   cpsr_c, #(MODE_IRQ | NO_INT)
	ldr   r1, [r0], #4
	ldr   r2, [r0], #4
	ldr   r3, [r0], #4
	cmp   r7, #MODE_IRQ
	movne sp, r1
	movne lr, r2
	msr   spsr_cxsf, r3
	@ SVC
	msr   cpsr_c, #(MODE_SVC | NO_INT)
	ldr   r1, [r0], #4
	ldr   r2, [r0], #4
	ldr   r3, [r0], #4
	cmp   r7, #MODE_SVC
	movne sp, r1
	movne lr, r2
	msr   spsr_cxsf, r3
	@ ABT
	msr   cpsr_c, #(MODE_ABT | NO_INT)
	ldr   r1, [r0], #4
	ldr   r2, [r0], #4
	ldr   r3, [r0], #4
	cmp   r7, #MODE_ABT
	movne sp, r1
	movne lr, r2
	msr   spsr_cxsf, r3
	@ UND
	msr   cpsr_c, #(MODE_UND | NO_INT)
	ldr   r1, [r0], #4
	ldr   r2, [r0], #4
	ldr   r3, [r0], #4
	cmp   r7, #MODE_UND
	movne sp, r1
	movne lr, r2
	msr   spsr_cxsf, r3
	@ SYS
	msr   cpsr_c, #(MODE_SYS | NO_INT)
	ldr   r1, [r0], #4
	ldr   r2, [r0], #4
	cmp   r7, #MODE_SYS
	movne sp, r1
	movne lr, r2

	@ back to the calling mode, supervisor stack
	ldr   r12, =hsvGuestCall
	ldr   r4, [r12, #8]
	orr   r4, r4, #NO_INT
	msr   cpsr_c, r4
	ldr   sp, [r12, #0]
	ldr   r0, [r12, #12]
	ldmfd sp!, {r4-r11, lr}
	bx    lr
	.pool
	.size hsvCallGuest, .-hsvCallGuest

@ ---------------------------------------------------------------------------
@ hsvFaultCatch: the NDS BIOS debug vector ([0x027FFD9C]) while the guest runs.
@ The BIOS enters it on a data or prefetch abort, an undefined instruction or
@ an FIQ: in that exception's mode, ARM state, IRQ and FIQ masked, MPU off,
@ SP = 0x027FFD8D with {c1, SPSR, r12, lr} of the exception at SP & ~3 and
@ lr = the BIOS return. It never goes back to the BIOS: it turns the MPU on
@ again (the guest map is still loaded, so the record below is writable and
@ coherent), records the fault in HsvFaultRecord (HSV_RES_FAULT), and ends the
@ session through hsvGuestReturned as if the guest had returned
@ HGA_EXIT_FAULT. That path loads the supervisor map (cleaning the D-cache)
@ and puts back every banked register of every mode.
@ ---------------------------------------------------------------------------
	.section .text.hsvFaultCatch, "ax"
	.align 2
	.global hsvFaultCatch
	.type hsvFaultCatch, %function
hsvFaultCatch:
	mrc   p15, 0, r12, c1, c0, 0
	orr   r12, r12, #1
	mcr   p15, 0, r12, c1, c0, 0     @ MPU on: the guest map
	ldr   r12, =HSV_RES_FAULT
	stmia r12, {r0-r11}              @ the guest's r0-r11
	bic   r0, sp, #3                 @ the BIOS's stack
	ldmia r0, {r1-r4}                @ c1, SPSR, r12, lr of the exception
	str   r3, [r12, #48]             @ r12
	str   r4, [r12, #52]             @ the exception's lr
	str   r2, [r12, #56]             @ SPSR: the guest's CPSR
	mrs   r5, cpsr
	str   r5, [r12, #60]             @ the exception's mode
	and   r6, r2, #0x1F              @ the faulting mode's SP and LR (USR reads as SYS)
	cmp   r6, #0x10
	moveq r6, #0x1F
	orr   r6, r6, #NO_INT
	msr   cpsr_c, r6
	mov   r7, sp
	mov   r8, lr
	msr   cpsr_c, r5
	str   r7, [r12, #64]
	str   r8, [r12, #68]
	ldr   r0, [r12, #72]
	add   r0, r0, #1
	str   r0, [r12, #72]             @ faults caught
	mov   r0, #HGA_EXIT_FAULT
	b     hsvGuestReturned
	.pool
	.size hsvFaultCatch, .-hsvFaultCatch

@ ---------------------------------------------------------------------------
@ Block copies for present() and the gameFrame bank (ldm/stm, 32 bytes a step).
@ void hsvCopyBlocks(volatile void *dst, const volatile void *src, uint32_t bytes)
@ void hsvSaveCopyBlocks(volatile void *bank, const volatile void *src,
@                        volatile void *save, uint32_t bytes)
@   each 32-byte block of bank goes to save, then src's block into bank
@ bytes: a non-zero multiple of 32; 4-byte aligned pointers.
@ ---------------------------------------------------------------------------
	.section .text.hsvCopy, "ax"
	.align 2
	.global hsvCopyBlocks
	.type hsvCopyBlocks, %function
hsvCopyBlocks:
	stmfd sp!, {r4-r10}
1:	ldmia r1!, {r3-r10}
	stmia r0!, {r3-r10}
	subs  r2, r2, #32
	bhi   1b
	ldmfd sp!, {r4-r10}
	bx    lr
	.size hsvCopyBlocks, .-hsvCopyBlocks

@ void hsvCopyBlocksOr(volatile void *dst, const volatile void *src, uint32_t bytes, uint32_t orWord)
@   hsvCopyBlocks with every word ORed with orWord (dst may be src)
	.global hsvCopyBlocksOr
	.type hsvCopyBlocksOr, %function
hsvCopyBlocksOr:
	stmfd sp!, {r4-r11}
1:	ldmia r1!, {r4-r11}
	orr   r4, r4, r3
	orr   r5, r5, r3
	orr   r6, r6, r3
	orr   r7, r7, r3
	orr   r8, r8, r3
	orr   r9, r9, r3
	orr   r10, r10, r3
	orr   r11, r11, r3
	stmia r0!, {r4-r11}
	subs  r2, r2, #32
	bhi   1b
	ldmfd sp!, {r4-r11}
	bx    lr
	.size hsvCopyBlocksOr, .-hsvCopyBlocksOr

@ void hsvSwapBlocks(volatile void *a, volatile void *b, uint32_t bytes)
@   the two stretches change places, 16 bytes a step; bytes: a non-zero multiple of 16
	.global hsvSwapBlocks
	.type hsvSwapBlocks, %function
hsvSwapBlocks:
	stmfd sp!, {r4-r10}
1:	ldmia r0, {r3-r6}
	ldmia r1, {r7-r10}
	stmia r0!, {r7-r10}
	stmia r1!, {r3-r6}
	subs  r2, r2, #16
	bhi   1b
	ldmfd sp!, {r4-r10}
	bx    lr
	.size hsvSwapBlocks, .-hsvSwapBlocks

	.global hsvSaveCopyBlocks
	.type hsvSaveCopyBlocks, %function
hsvSaveCopyBlocks:
	stmfd sp!, {r4-r11}
1:	ldmia r0, {r4-r11}
	stmia r2!, {r4-r11}
	ldmia r1!, {r4-r11}
	stmia r0!, {r4-r11}
	subs  r3, r3, #32
	bhi   1b
	ldmfd sp!, {r4-r11}
	bx    lr
	.size hsvSaveCopyBlocks, .-hsvSaveCopyBlocks

@ ---------------------------------------------------------------------------
@ hsvIrqTail: the BIOS IRQ handler ([DTCM+3FFCh]) while a guest with an IRQ
@ entry runs. Called by the BIOS in IRQ mode with {r0-r3,r12,lr} already on
@ SP_irq; uses only those registers, pushes nothing and never writes IF. On a
@ VBlank (IE&IF bit 0, VCOUNT >= 192) it re-arms the paused game's repeating
@ raster DMAs (HsvPresentState.rearm: engine B's all session, the others until
@ the takeover), so the game's pictures on screen stay intact; then it
@ branches to the guest's IRQ entry with lr and SP_irq untouched.
@ HsvPresentState (home_supervisor.h): switched +0, guestIrq +8, rearm +32
@ ({cntHigh, value, engineB} x 5, cntHigh 0 ends), vblanks +96,
@ tailCalls +100, rearmPasses +104, switchedB +152 (2.3: engine B's entries
@ stop once present2() has the other screen).
@ ---------------------------------------------------------------------------
	.section .text.hsvIrqTail, "ax"
	.align 2
	.global hsvIrqTail
	.type hsvIrqTail, %function
hsvIrqTail:
	ldr   r12, =HSV_RES_PRESENT
	ldr   r0, [r12, #100]
	add   r0, r0, #1
	str   r0, [r12, #100]            @ tailCalls
	mov   r0, #0x04000000
	ldr   r1, [r0, #0x210]           @ IE
	ldr   r2, [r0, #0x214]           @ IF
	and   r1, r1, r2
	tst   r1, #1
	beq   3f
	ldrh  r1, [r0, #6]               @ VCOUNT
	cmp   r1, #192
	blo   3f
	ldr   r0, [r12, #96]
	add   r0, r0, #1
	str   r0, [r12, #96]             @ vblanks
	ldr   r0, [r12, #104]
	add   r0, r0, #1
	str   r0, [r12, #104]            @ rearmPasses
	ldr   r3, [r12, #0]              @ switched (0 or 1)
	ldr   r0, [r12, #152]            @ switchedB (2.3: present2 has the other screen)
	cmp   r0, #0
	orrne r3, r3, #2
	add   r12, r12, #32              @ rearm list
1:	ldr   r0, [r12], #4              @ cntHigh
	cmp   r0, #0
#if HOME_HARDWARE
	beq   5f
#else
	beq   3f
#endif
	ldr   r1, [r12], #4              @ value
	ldr   r2, [r12], #4              @ engineB
	cmp   r2, #0
	beq   4f
	tst   r3, #2                     @ engine B: until present2() took the other screen
	bne   1b
	b     2f
4:	tst   r3, #1                     @ engine A or other: only before the takeover
	bne   1b
2:	bic   r2, r1, #0x8000
	strh  r2, [r0]                   @ off ...
	strh  r1, [r0]                   @ ... and on: the source reloads from DMAxSAD
	b     1b
#if HOME_HARDWARE
	@ a hardware session (2.5): POWER or the lid not answered in time ends it
	@ here, as a fault would (hsvGuestReturned puts every mode's registers back)
5:	ldr   r12, =HSV_RES_PRESENT
	ldr   r0, [r12, #204]            @ hwForce
	cmp   r0, #0
	beq   3f
	stmfd sp!, {r4, lr}
	bl    hsvHwForce
	ldmfd sp!, {r4, lr}
	cmp   r0, #0
	beq   3f
	ldr   r0, =HGA_EXIT_FORCED
	b     hsvGuestReturned
#endif
3:	ldr   r12, =HSV_RES_PRESENT
	ldr   r12, [r12, #8]             @ the guest's IRQ entry (ARM or Thumb)
	bx    r12
	.pool
	.size hsvIrqTail, .-hsvIrqTail

@ ---------------------------------------------------------------------------
@ void hsvMpuLoadTable(const uint32_t t[13])
@ t = region 0..7 (c6), DC cacheable (c2,0), IC cacheable (c2,1), write buffer
@ (c3), data permissions (c5,2), instruction permissions (c5,3).
@ Cleans and invalidates the whole D-cache, drains the write buffer, turns the
@ MPU off, loads the map, turns it back on (other c1 bits unchanged) and
@ invalidates the I-cache. With the MPU off no intermediate map can fault the
@ running code. Leaf: r0-r3 and r12 only, no stack.
@ ---------------------------------------------------------------------------
	.section .text.hsvMpu, "ax"
	.align 2
	.global hsvMpuLoadTable
	.type hsvMpuLoadTable, %function
hsvMpuLoadTable:
	mov   r12, lr
	bl    hsvDcFlushAllLeaf
	mov   lr, r12
#if HOME_TIMER_PHASE
hsvMpuLoadTableQuick:                @ the same without the D-cache write-back (done before, see sv_main.c)
#endif
	mov   r2, #0
	mcr   p15, 0, r2, c7, c10, 4     @ drain write buffer
	mrc   p15, 0, r3, c1, c0, 0
	bic   r2, r3, #1
	mcr   p15, 0, r2, c1, c0, 0      @ MPU off
	ldr   r2, [r0, #0]
	mcr   p15, 0, r2, c6, c0, 0
	ldr   r2, [r0, #4]
	mcr   p15, 0, r2, c6, c1, 0
	ldr   r2, [r0, #8]
	mcr   p15, 0, r2, c6, c2, 0
	ldr   r2, [r0, #12]
	mcr   p15, 0, r2, c6, c3, 0
	ldr   r2, [r0, #16]
	mcr   p15, 0, r2, c6, c4, 0
	ldr   r2, [r0, #20]
	mcr   p15, 0, r2, c6, c5, 0
	ldr   r2, [r0, #24]
	mcr   p15, 0, r2, c6, c6, 0
	ldr   r2, [r0, #28]
	mcr   p15, 0, r2, c6, c7, 0
	ldr   r2, [r0, #32]
	mcr   p15, 0, r2, c2, c0, 0
	ldr   r2, [r0, #36]
	mcr   p15, 0, r2, c2, c0, 1
	ldr   r2, [r0, #40]
	mcr   p15, 0, r2, c3, c0, 0
	ldr   r2, [r0, #44]
	mcr   p15, 0, r2, c5, c0, 2
	ldr   r2, [r0, #48]
	mcr   p15, 0, r2, c5, c0, 3
	orr   r3, r3, #1
	mcr   p15, 0, r3, c1, c0, 0      @ MPU on, everything else as it was
	mov   r2, #0
	mcr   p15, 0, r2, c7, c5, 0      @ invalidate I-cache
	bx    lr
	.size hsvMpuLoadTable, .-hsvMpuLoadTable

@ void hsvCp15Read(uint32_t out[17])
@ c1, then the 13-word map (as hsvMpuLoadTable), then c9 DTCM, c9 ITCM, c13.
	.global hsvCp15Read
	.type hsvCp15Read, %function
hsvCp15Read:
	mrc   p15, 0, r1, c1, c0, 0
	str   r1, [r0, #0]
	mrc   p15, 0, r1, c6, c0, 0
	str   r1, [r0, #4]
	mrc   p15, 0, r1, c6, c1, 0
	str   r1, [r0, #8]
	mrc   p15, 0, r1, c6, c2, 0
	str   r1, [r0, #12]
	mrc   p15, 0, r1, c6, c3, 0
	str   r1, [r0, #16]
	mrc   p15, 0, r1, c6, c4, 0
	str   r1, [r0, #20]
	mrc   p15, 0, r1, c6, c5, 0
	str   r1, [r0, #24]
	mrc   p15, 0, r1, c6, c6, 0
	str   r1, [r0, #28]
	mrc   p15, 0, r1, c6, c7, 0
	str   r1, [r0, #32]
	mrc   p15, 0, r1, c2, c0, 0
	str   r1, [r0, #36]
	mrc   p15, 0, r1, c2, c0, 1
	str   r1, [r0, #40]
	mrc   p15, 0, r1, c3, c0, 0
	str   r1, [r0, #44]
	mrc   p15, 0, r1, c5, c0, 2
	str   r1, [r0, #48]
	mrc   p15, 0, r1, c5, c0, 3
	str   r1, [r0, #52]
	mrc   p15, 0, r1, c9, c1, 0
	str   r1, [r0, #56]
	mrc   p15, 0, r1, c9, c1, 1
	str   r1, [r0, #60]
	mrc   p15, 0, r1, c13, c0, 1
	str   r1, [r0, #64]
	bx    lr
	.size hsvCp15Read, .-hsvCp15Read

@ void hsvCp15RestoreGame(const uint32_t saved[17])
@ Puts back what hsvCp15Read saved: the MPU map (via the MPU-off sequence),
@ c13, then c1 exactly; and the data memory where the game has it (hsvDtcmAt).
	.global hsvCp15RestoreGame
	.type hsvCp15RestoreGame, %function
hsvCp15RestoreGame:
	stmfd sp!, {r4, lr}
	mov   r4, r0
	add   r0, r4, #4
	bl    hsvMpuLoadTable
	ldr   r1, [r4, #56]
	mcr   p15, 0, r1, c9, c1, 0
	ldr   r1, [r4, #64]
	mcr   p15, 0, r1, c13, c0, 1
	ldr   r1, [r4, #0]
	mcr   p15, 0, r1, c1, c0, 0
	mov   r1, #0
	mcr   p15, 0, r1, c7, c5, 0
	ldmfd sp!, {r4, lr}
	bx    lr
	.size hsvCp15RestoreGame, .-hsvCp15RestoreGame

#if HOME_TIMER_PHASE
@ void hsvCp15RestoreGameQuick(const uint32_t saved[17])
@ hsvCp15RestoreGame without the whole-D-cache write-back: the caller did it
@ (hsvDcFlushAll) before its timing-critical part, which touched only the
@ supervisor's own memory since. Leaves the resume path short.
	.global hsvCp15RestoreGameQuick
	.type hsvCp15RestoreGameQuick, %function
hsvCp15RestoreGameQuick:
	stmfd sp!, {r4, lr}
	mov   r4, r0
	add   r0, r4, #4
	bl    hsvMpuLoadTableQuick
	ldr   r1, [r4, #56]
	mcr   p15, 0, r1, c9, c1, 0
	ldr   r1, [r4, #64]
	mcr   p15, 0, r1, c13, c0, 1
	ldr   r1, [r4, #0]
	mcr   p15, 0, r1, c1, c0, 0
	mov   r1, #0
	mcr   p15, 0, r1, c7, c5, 0
	ldmfd sp!, {r4, lr}
	bx    lr
	.size hsvCp15RestoreGameQuick, .-hsvCp15RestoreGameQuick
#endif

@ void hsvDtcmAt(uint32_t region): the data memory answers there from now on,
@ with what is in it.
	.global hsvDtcmAt
	.type hsvDtcmAt, %function
hsvDtcmAt:
	mcr   p15, 0, r0, c9, c1, 0
	bx    lr

@ void hsvSetC13(uint32_t v)
	.global hsvSetC13
	.type hsvSetC13, %function
hsvSetC13:
	mcr   p15, 0, r0, c13, c0, 1
	bx    lr

@ ---------------------------------------------------------------------------
@ Cache primitives (ARM946E-S: 4 KiB D-cache, 4 ways x 32 lines of 32 bytes).
@ ---------------------------------------------------------------------------
@ void hsvDcFlushAll(void): clean and invalidate every D-cache line, drain.
	.global hsvDcFlushAll
	.type hsvDcFlushAll, %function
hsvDcFlushAll:
hsvDcFlushAllLeaf:                   @ uses r1, r2 only (callers rely on r0, r3, r12)
	mov   r1, #0
1:	mov   r2, #0
2:	orr   r2, r2, r1
	mcr   p15, 0, r2, c7, c14, 2     @ clean and invalidate by set/way
	bic   r2, r2, #0xC0000000
	add   r2, r2, #32
	cmp   r2, #1024
	bne   2b
	adds  r1, r1, #0x40000000
	bne   1b
	mov   r2, #0
	mcr   p15, 0, r2, c7, c10, 4     @ drain write buffer
	bx    lr
	.size hsvDcFlushAll, .-hsvDcFlushAll

@ void hsvDcInvalidateLine(const void *p): drop the line (ARM7-written data).
	.global hsvDcInvalidateLine
	.type hsvDcInvalidateLine, %function
hsvDcInvalidateLine:
	bic   r0, r0, #31
	mcr   p15, 0, r0, c7, c6, 1
	bx    lr

@ void hsvDcCleanLine(const void *p): write the line back (ARM9-written data).
	.global hsvDcCleanLine
	.type hsvDcCleanLine, %function
hsvDcCleanLine:
	bic   r0, r0, #31
	mcr   p15, 0, r0, c7, c10, 1
	mov   r0, #0
	mcr   p15, 0, r0, c7, c10, 4
	bx    lr

@ void hsvIcInvalidateAll(void)
	.global hsvIcInvalidateAll
	.type hsvIcInvalidateAll, %function
hsvIcInvalidateAll:
	mov   r0, #0
	mcr   p15, 0, r0, c7, c5, 0
	bx    lr

@ ---------------------------------------------------------------------------
@ The ARM9 clock switch, copied into ITCM for the switch (GBATEK: "change the
@ ARM9 clock only from code within ITCM, and wait at least 8 cycles before
@ accessing any non-ITCM memory"). Called as fn(&SCFG_CLK, value).
@ 12 words; the supervisor saves and restores the 64 bytes of ITCM it uses.
@ ---------------------------------------------------------------------------
	.section .rodata.hsvClockStub, "a"
	.align 5
	.global hsvClockStub
	.global hsvClockStubEnd
hsvClockStub:
	strh  r1, [r0]
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	bx    lr
hsvClockStubEnd:

@ ---------------------------------------------------------------------------
@ Save areas (supervisor BSS: persistent across sessions, zeroed at install).
@ ---------------------------------------------------------------------------
	.section .bss.hsvSave, "aw", %nobits
	.align 5
	.global hsvCaller
	.global hsvGuestCall
	.global hsvBanked
hsvCaller:      .space 48    @ r4-r11, sp, lr, cpsr (+pad)
hsvGuestCall:   .space 32    @ sv sp, sv MPU table, calling cpsr, exit code, guest MPU table
hsvBanked:      .space 96    @ FIQ r8-r12 sp lr spsr (8), IRQ/SVC/ABT/UND sp lr spsr (12), SYS sp lr (2)
