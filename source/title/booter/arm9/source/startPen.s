@ START_PEN: a piece of ARM7 code for the boot helper (startHand.cpp puts it there, and calls it from the helper's waiting loop for
@ the card). Once a refresh, at line PEN_LINE, it asks the touch controller and leaves one word for the ARM9 (start_pen in startHand.h).
@ It runs at 0x0600A100, thumb, but for its own words it does not care where. Called with: r2 = the place of the card's state, r4 its data
@ register's, fp = the "busy" bit. It has to come back with r1 = fp and r0 = the state, the two instructions it stands in for;
@ r0, r1, r5, r6 and the flags are free there, and lr is.
	.syntax	unified
	.set	PEN_LINE, 128		@ 64 lines before the blank in which the ARM9 looks: 4 ms
	.set	PEN_WORDS, 0x02003F00
	.section .rodata.startPen, "a", %progbits
	.balign	4
	.global	startPenCode
	.global	startPenCodeEnd
	.thumb
startPenCode:
	movs	r1, #1
	lsls	r1, #26			@ 0x04000000
	ldrh	r0, [r1, #6]		@ the line
	adds	r0, #256 - PEN_LINE
	lsrs	r0, #8			@ 1 from PEN_LINE to the end of the refresh, 0 before it
	adr	r5, side
	ldrh	r6, [r5]
	cmp	r0, r6
	bne	cross
back:	mov	r1, fp
	ldrh	r0, [r2]
	bx	lr
cross:	strh	r0, [r5]
	cmp	r0, #0
	beq	back

	push	{r2, r3, r4, r7, lr}
	ldr	r7, =0x040001C0		@ SPI
	movs	r0, #0			@ page 3: is the pen down? As libnds, cdcTouchPenDown
	movs	r1, #3
	bl	two
	movs	r0, #9 << 1 | 1
	bl	two
	movs	r1, #0xC0
	ands	r0, r1
	cmp	r0, #0x40
	beq	up
	movs	r0, #14 << 1 | 1
	movs	r1, #0
	bl	two
	lsrs	r0, #2			@ bit 1
	bcs	up
	movs	r0, #0			@ page 0xFC: where? As cdcTouchRead: five times x, five times y, their middle
	movs	r1, #0xFC
	bl	two
	movs	r0, #1 << 1 | 1
	ldr	r1, =0x8A00
	bl	one
	movs	r3, #0			@ all of them together
	movs	r4, #20
	movs	r5, #0
next:	movs	r0, #0
	ldr	r1, =0x8A00		@ and the line stays held
	cmp	r4, #1
	bne	1f
	ldr	r1, =0x8200		@ but for the last
1:	bl	one
	lsrs	r2, r4, #1
	bcs	2f
	lsls	r0, #8			@ the upper half first
2:	adds	r5, r0
	orrs	r3, r0
	subs	r4, #1
	cmp	r4, #10
	bne	3f
	movs	r6, r5			@ x
	movs	r5, #0
3:	cmp	r4, #0
	bne	next
	lsrs	r3, #12			@ not a place: just landed, or just lifted
	bne	up
	ldr	r1, =0xCCCD		@ / 5
	muls	r6, r1
	lsrs	r6, #18
	muls	r5, r1
	lsrs	r5, #18
	lsls	r5, #12
	orrs	r5, r6
	movs	r1, #3			@ written, down
	lsls	r1, #30
	orrs	r5, r1
	b	say
up:	movs	r5, #1			@ written
	lsls	r5, #31
say:	movs	r0, #0			@ SPI as the helper had left it
	strh	r0, [r7]
	ldr	r1, =PEN_WORDS
	str	r5, [r1]

	ldr	r0, [r1, #4]		@ and a sound the ARM9 wants (handSound): only the ARM7 can begin one
	cmp	r0, #0
	beq	quiet
	ldr	r3, =0x040003F0
	lsls	r0, #4
	adds	r3, r0
	ldr	r0, [r1, #8]
	str	r0, [r3, #4]		@ SOUNDxSAD
	ldr	r0, [r1, #12]
	str	r0, [r3, #8]		@ SOUNDxTMR, SOUNDxPNT
	ldr	r0, [r1, #16]
	str	r0, [r3, #12]		@ SOUNDxLEN
	ldr	r0, [r1, #20]
	movs	r2, #1
	lsls	r2, #31
	orrs	r0, r2
	str	r0, [r3]		@ SOUNDxCNT
	movs	r0, #0
	str	r0, [r1, #4]		@ taken
quiet:
	pop	{r2, r3, r4, r7}
	pop	{r6}
	mov	lr, r6
	b	back

two:	push	{r1, lr}		@ r0, then r1 (0 when it is to be read): the answer to the second
	ldr	r1, =0x8A00
	bl	one
	pop	{r0}
	ldr	r1, =0x8200
	bl	one
	movs	r1, #0
	pop	{pc}
one:	strh	r1, [r7]
	strh	r0, [r7, #2]
1:	ldrh	r0, [r7]
	lsrs	r0, #8			@ busy
	bcs	1b
	ldrb	r0, [r7, #2]
	bx	lr

	.balign	4
side:	.word	0
	.pool
	.balign	4
startPenCodeEnd:
