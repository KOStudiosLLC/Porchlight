@ This program's first instructions: both screens black, whatever was on them, until a logo or a page comes up out of it.
@ A DS screen whose engine shows nothing ("display off", 0 in the display word) is white, not black, and libnds sets that in
@ initSystem. As in boot.nds (booter/arm9/source/startBlack.s), but only by the first colour, not by the brightness: a page of text
@ that comes before runGraphicIrq (lastRunROM has some) is there at once, and a game started from there finds the brightness at 0.
	.arm
	.section .text.startBlack, "ax", %progbits
	.align	2
	.global	startBlack
	.type	startBlack, %function
startBlack:				@ the link's entry point (Makefile); the ordinary one is _start
	ldr	r0, =0x02000200		@ the porch comes along from boot.nds ('THRU' and its complement, start_picture.h): it stays on
	ldmia	r0, {r1, r2}
	ldr	r0, =0x55524854
	cmp	r1, r0
	mvneq	r0, r0
	cmpeq	r2, r0
	bne	2f
	mov	r4, #0x04000000		@ in the blank: the library's first word swaps the two screens (__wrap___libnds_mpu_setup)
1:	ldrh	r0, [r4, #6]
	cmp	r0, #192
	blo	1b
	cmp	r0, #240
	bhs	1b
	ldr	r0, =_start
	bx	r0
2:
	mov	r4, #0x04000000
	add	r5, r4, #0x1000
	add	r6, r4, #0x300
	mov	r7, #0x05000000
	add	r9, r7, #0x400
	ldrh	r1, [r6, #4]
	orr	r1, r1, #0x200		@ REG_POWERCNT: the screens and both engines
	orr	r1, r1, #3
	strh	r1, [r6, #4]
	mov	r0, #0
	strh	r0, [r4, #0x6C]		@ REG_MASTER_BRIGHT: neither way
	strh	r0, [r5, #0x6C]
	strh	r0, [r7]
	strh	r0, [r9]
	mov	r1, #0x10000		@ on, without a layer: the first colour
	str	r1, [r4]
	str	r1, [r5]
	ldr	r0, =_start
	bx	r0
	.pool

@ libnds clears the display words and then all of video memory, which takes longer than a line. The words are gone only between
@ two lines, and on again before the rest.
	.section .text.startBlackWraps, "ax", %progbits
	.align	2
	.global	__wrap___libnds_mpu_setup
	.type	__wrap___libnds_mpu_setup, %function
__wrap___libnds_mpu_setup:		@ gives r8 back, and leaves ip alone
	mov	ip, lr
	ldr	r3, =__real___libnds_mpu_setup
	mov	lr, pc
	bx	r3
	ldr	r0, =0x02000200
	ldr	r0, [r0]
	ldr	r1, =0x55524854
	cmp	r0, r1
	ldreq	r1, =0x04000304
	moveq	r0, #0x200		@ REG_POWERCNT: the first engine below, as the porch has it
	addeq	r0, r0, #3
	streqh	r0, [r1]
	bx	ip
	.pool
	.global	__wrap_initSystem
	.type	__wrap_initSystem, %function
__wrap_initSystem:
	push	{r4, lr}
	ldr	r3, =startPorchComes
	mov	lr, pc
	bx	r3
	cmp	r0, #0
	pop	{r4, lr}
	ldrne	r3, =startPorchSystem
	bxne	r3
	mov	r1, #0x04000000
1:	ldrh	r0, [r1, #4]
	tst	r0, #2
	bne	1b
2:	ldrh	r0, [r1, #4]
	tst	r0, #2
	beq	2b
	ldr	r3, =__real_initSystem
	bx	r3
	.global	__wrap_vramDefault
	.type	__wrap_vramDefault, %function
__wrap_vramDefault:
	push	{r4, lr}
	ldr	r3, =startPorchKeeps
	mov	lr, pc
	bx	r3
	cmp	r0, #0
	pop	{r4, lr}
	bxne	lr
	mov	r1, #0x04000000
	mov	r2, #0x10000
	str	r2, [r1]
	add	r1, r1, #0x1000
	str	r2, [r1]
	ldr	r3, =__real_vramDefault
	bx	r3
	.pool
