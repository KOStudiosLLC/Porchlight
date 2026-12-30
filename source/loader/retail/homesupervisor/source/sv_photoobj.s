@ sv_photoobj.s - void hsvPhotoOver(volatile void *dots, const void *base, uint32_t none): 4 KiB of the second picture of a pair (sv_photoobj.h;
@ 4-byte aligned): each dot that is `none` (two dots a word, bit 15 aside) becomes the one of `base` at its place.
	.syntax unified
	.arch armv5te
	.arm
	.macro twoOver w, b
	eor   r12, \w, r2
	bics  r12, r12, lr                      @ both: the commonest
	moveq \w, \b
	beq   9f
	movs  r3, r12, lsl #16                  @ the first of the two only
	moveq r3, \b, lsl #16
	orreq \w, r3, \w, lsr #16
	moveq \w, \w, ror #16
	movs  r3, r12, lsr #16                  @ the second
	moveq r3, \b, lsr #16
	orreq \w, r3, \w, lsl #16
	moveq \w, \w, ror #16
9:
	.endm
	.section .text.hsvPhotoOver, "ax", %progbits
	.align 2
	.global hsvPhotoOver
	.type hsvPhotoOver, %function
hsvPhotoOver:
	push  {r4-r11, lr}
	add   r3, r0, #0x1000
	str   r3, [sp, #-8]!                    @ its end
	mov   lr, #0x80000000
	orr   lr, lr, #0x8000
1:	ldmia r0, {r4-r7}
	ldmia r1!, {r8-r11}
	twoOver r4, r8
	twoOver r5, r9
	twoOver r6, r10
	twoOver r7, r11
	stmia r0!, {r4-r7}
	ldr   r3, [sp]
	cmp   r0, r3
	blo   1b
	add   sp, sp, #8
	pop   {r4-r11, pc}
	.size hsvPhotoOver, .-hsvPhotoOver

@ uint32_t hsvAllZero(const volatile void *at, uint32_t bytes): 1 when nothing but 0 stands there (4-byte aligned, a multiple of 32), else 0 (sv_photo3d.h)
	.section .text.hsvAllZero, "ax", %progbits
	.align 2
	.global hsvAllZero
	.type hsvAllZero, %function
hsvAllZero:
	push  {r4-r9}
1:	ldmia r0!, {r2-r9}
	orr   r2, r2, r3
	orr   r4, r4, r5
	orr   r6, r6, r7
	orr   r8, r8, r9
	orr   r2, r2, r4
	orr   r6, r6, r8
	orrs  r2, r2, r6
	bne   2f
	subs  r1, r1, #32
	bhi   1b
2:	moveq r0, #1
	movne r0, #0
	pop   {r4-r9}
	bx    lr
	.size hsvAllZero, .-hsvAllZero
