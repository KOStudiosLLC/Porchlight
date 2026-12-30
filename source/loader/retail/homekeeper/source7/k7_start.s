@ The keeper's second-processor part (home_keeper.h): header, the entry at the
@ BIOS's interrupt pointer, its own stack, and the two lock calls.
	.syntax unified
	.arm

	.section .kprheader, "ax"
	.global kprHeader
kprHeader:
	.word 0x3752504B                @ KPR_MAGIC7
	.word __kpr_image_end - kprHeader
	.word __kpr_bss_start
	.word __kpr_bss_end
	.word kpr7Install
	.word 0, 0, 0
	.word kpr7Game

@ The BIOS leaves every interrupt through the pointer at 0x0380FFFC (it reads
@ the mirror at 0x03FFFFFC). kpr7Install keeps this stub there and the
@ program's own handler in kpr7Game. Three interrupts are looked at before the
@ program sees them: the vertical blank (the keeper's work of each frame), the
@ first processor's call (the pause) and the power chip. Any other goes to the
@ program at once. r0-r3 and r12 were saved by the BIOS; lr is its way back.
	.section .text.kpr7Vector, "ax"
	.balign 4
	.global kpr7Vector
	.type kpr7Vector, %function
	.global kpr7Game
kpr7Vector:
	mov   r3, #0x04000000           @ (in slow memory, and some programs have an interrupt a display line: few words, one load)
	add   r3, r3, #0x210
	ldmia r3, {r1, r2, r3, r12}     @ IE, IF, IE2, IF2
	and   r1, r1, r2
	and   r2, r3, r12
	tst   r1, #0x00010000           @ the other processor's call
	tsteq r1, #1                    @ the vertical blank
	tsteq r3, #0x40                 @ the power chip's, enabled by the program: pending or not, it is switched off (kpr7Irq)
	ldreq pc, kpr7Game
	mov   r12, sp
	ldr   sp, =__kpr_stack_top
	stmfd sp!, {r0, r12, lr}
	@ A BIOS call uses the supervisor's stack and the program's own. A program may have room there for its own call only,
	@ which this interrupt may have come into (seen: 16 bytes, with a thread's stack right below): ours for the while.
	ldr   r0, =__kpr_calls
	mrs   r3, cpsr                  @ interrupt mode, interrupts off
	eor   r12, r3, #0x01
	msr   cpsr_c, r12               @ supervisor
	mrs   r12, spsr
	stmia r0, {r12, sp, lr}
	mov   sp, r0
	orr   r12, r3, #0x1F
	msr   cpsr_c, r12               @ system
	str   sp, [r0, #12]
	sub   sp, r0, #0x80
	msr   cpsr_c, r3
	mov   r0, r1
	mov   r1, r2
	ldr   r2, =kpr7Irq
	mov   lr, pc
	bx    r2
	mov   r1, r0
	ldr   r0, =__kpr_calls
	mrs   r3, cpsr
	orr   r12, r3, #0x1F
	msr   cpsr_c, r12
	ldr   sp, [r0, #12]
	eor   r12, r3, #0x01
	msr   cpsr_c, r12
	ldmia r0, {r12, sp, lr}
	msr   spsr_cxsf, r12
	msr   cpsr_c, r3
	ldmfd sp!, {r0, r12, lr}
	mov   sp, r12
	cmp   r1, #0
	bxne  lr                        @ nothing of it is the program's
	ldr   pc, kpr7Game
kpr7Game:
	.word 0
	.pool

@ int tryLockMutex(int *addr), int unlockMutex(int *addr): the card engine's
@ (card_engine_header.s), on its own lock.
	.section .text.kprLocks, "ax"
	.balign 4
	.global tryLockMutex
	.type tryLockMutex, %function
	.global unlockMutex
	.type unlockMutex, %function
tryLockMutex:
	mov   r1, r0
	mov   r2, #1
	swp   r0, r2, [r1]
	cmp   r0, r2
	moveq r0, #0                    @ held by somebody
	movne r0, #1
	bx    lr
unlockMutex:
	mov   r1, r0
	mov   r2, #0
	swp   r0, r2, [r1]
	bx    lr

@ void kprCopy32(u32 *to, const u32 *from, const u32 *fromEnd): 32 bytes at a time
	.section .text.kprCopy32, "ax"
	.balign 4
	.global kprCopy32
	.type kprCopy32, %function
kprCopy32:
	stmfd sp!, {r4-r9}
1:	ldmia r1!, {r3-r9, r12}
	stmia r0!, {r3-r9, r12}
	cmp   r1, r2
	blo   1b
	ldmfd sp!, {r4-r9}
	bx    lr

@ The compiler's own calls, for the few small places that have one (the library's are 420 bytes, and there is no room to spare).
	.section .text.__aeabi_lmul, "ax"
	.balign 4
	.global __aeabi_lmul
	.type __aeabi_lmul, %function
__aeabi_lmul:                           @ r1:r0 = r1:r0 * r3:r2
	mul   r3, r0, r3
	mla   r1, r2, r1, r3
	mov   r12, r0
	umull r0, r3, r2, r12
	add   r1, r1, r3
	bx    lr
@ (the last byte first)
	.section .text.memcpy, "ax"
	.balign 4
	.thumb
	.global memcpy
	.type memcpy, %function
	.thumb_func
memcpy:
	adds  r3, r2, #0
1:	subs  r3, #1
	bmi   2f
	ldrb  r2, [r1, r3]
	strb  r2, [r0, r3]
	b     1b
2:	bx    lr
	.section .text.memset, "ax"
	.balign 4
	.global memset
	.type memset, %function
	.thumb_func
memset:
	adds  r3, r2, #0
1:	subs  r3, #1
	bmi   2f
	strb  r1, [r0, r3]
	b     1b
2:	bx    lr
	.arm
