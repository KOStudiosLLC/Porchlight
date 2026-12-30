@ boot.nds's first instructions: both screens black, whatever was on them, until the lamp comes up out of it (START_PICTURE).
@ A DS screen whose engine shows nothing ("display off", 0 in the display word) is white, not black. libnds sets that in
@ initSystem, and the text of this program used to begin all white (graphics.cpp).
	.arm
	.section .text.startBlack, "ax", %progbits
	.align	2
	.global	startBlack
	.type	startBlack, %function
startBlack:				@ the link's entry point (Makefile); the ordinary one is _start
	mov	r4, #0x04000000
	add	r5, r4, #0x1000
	add	r6, r4, #0x300
	mov	r7, #0x05000000
	add	r9, r7, #0x400
	ldr	r8, =startFound		@ what stood there: StartScreens in start_direct.h
	ldr	r0, [r4]
	ldr	r1, [r5]
	stmia	r8, {r0, r1}
	ldrh	r0, [r4, #0x6C]
	strh	r0, [r8, #8]
	ldrh	r0, [r5, #0x6C]
	strh	r0, [r8, #10]
	ldrh	r1, [r6, #4]
	strh	r1, [r8, #12]
	ldrh	r0, [r4, #6]
	strh	r0, [r8, #14]
	orr	r1, r1, #0x200		@ REG_POWERCNT: the screens and both engines
	orr	r1, r1, #3
	strh	r1, [r6, #4]
	ldr	r0, =0x8010		@ all the way down to black
	strh	r0, [r4, #0x6C]
	strh	r0, [r5, #0x6C]
	ldrh	r0, [r7]
	strh	r0, [r8, #16]
	ldrh	r0, [r9]
	strh	r0, [r8, #18]
	mov	r0, #0
	strh	r0, [r7]
	strh	r0, [r9]
	mov	r1, #0x10000		@ on, without a layer: the first colour
	str	r1, [r4]
	str	r1, [r5]
	mcr	p15, 0, r8, c7, c10, 1	@ into memory: the start-up code throws the data cache away
	mcr	p15, 0, r0, c7, c10, 4
	ldr	r0, =_start
	bx	r0
	.pool

@ libnds clears the display words and then all of video memory, which takes longer than a line. The words are gone only between
@ two lines, and on again before the rest.
	.section .text.startBlackWraps, "ax", %progbits
	.align	2
	.global	__wrap_initSystem
	.type	__wrap_initSystem, %function
__wrap_initSystem:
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
	mov	r1, #0x04000000
	mov	r2, #0x10000
	str	r2, [r1]
	add	r1, r1, #0x1000
	str	r2, [r1]
	ldr	r3, =__real_vramDefault
	bx	r3
	.pool

	.section .data.startFound, "aw", %progbits
	.align	5
	.global	startFound
startFound:
	.space	32
