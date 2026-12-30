@ sv_photo3d.s - uint32_t hsvPhotoDots(volatile void *dots, const volatile void *same, uint32_t one, const void *way): 4 KiB of a photo
@ (4-byte aligned), each dot through the tables of hwDotsWay (sv_photo3d.h).
@ same: where they must be the very same as they were, or 0. one: the two dots all of them may be, or 0.
@ Returns 1 at the first that is not as in `same` (the rest is as it was); else `one`, or 0 when they are not all that.
	.syntax unified
	.arch armv5te
	.arm
	.macro twoDots w
	and   r9, r8, \w, lsl #1                @ red and green of the first, and what is above them
	mov   r10, \w, lsl #16
	mov   r10, r10, lsr #26
	and   r11, r8, \w, lsr #15              @ and of the second
	mov   r12, \w, lsr #26
	ldrh  r9, [r3, r9]
	ldr   r10, [lr, r10, lsl #2]
	ldrh  r11, [r3, r11]
	ldr   r12, [lr, r12, lsl #2]
	orr   r9, r9, r10
	orr   r11, r11, r12
	orr   \w, r9, r11, lsl #16
	.endm
	.section .text.hsvPhotoDots, "ax", %progbits
	.align 2
	.global hsvPhotoDots
	.type hsvPhotoDots, %function
hsvPhotoDots:
	push  {r4-r12, lr}
	add   r9, r0, #0x1000
	str   r9, [sp, #-8]!                    @ its end
	ldr   r8, =0x7FE
	add   lr, r3, #0x800
1:	ldmia r0, {r4-r7}
	cmp   r1, #0
	beq   2f
	ldmia r1!, {r9-r12}
	cmp   r4, r9
	cmpeq r5, r10
	cmpeq r6, r11
	cmpeq r7, r12
	movne r0, #1
	bne   9f
2:	cmp   r4, r2
	cmpeq r5, r2
	cmpeq r6, r2
	cmpeq r7, r2
	movne r2, #0
	twoDots r4
	twoDots r5
	twoDots r6
	twoDots r7
	stmia r0!, {r4-r7}
	ldr   r9, [sp]
	cmp   r0, r9
	blo   1b
	mov   r0, r2
9:	add   sp, sp, #8
	pop   {r4-r12, pc}
	.pool
	.size hsvPhotoDots, .-hsvPhotoDots
