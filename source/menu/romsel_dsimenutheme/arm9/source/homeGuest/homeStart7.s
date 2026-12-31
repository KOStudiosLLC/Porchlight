@ The first thing the second processor does when Home starts a program without the console's restart (homeStart.cpp): what the loader
@ switches off before a restart (cardengine.c, rebootConsole), for here nothing else ends it. Then the menu's boot helper, which does the
@ rest. ARM code for the ARM7 (v4), and it may lie anywhere.
#ifdef HOME_GUEST
	.section .rodata
	.arch	armv4t
	.arm
	.align	2
	.global	homeStartArm7, homeStartRing7, homeStartArm7End
homeStartArm7:
	mov	r4, #0x04000000
	mov	r0, #0
	str	r0, [r4, #0x208]		@ IME
	str	r0, [r4, #0x210]		@ IE
	str	r0, [r4, #0x218]		@ the DSi's own
	strh	r0, [r4, #4]			@ DISPSTAT: no line's interrupt goes on coming
	adr	r5, homeStartRing7
	ldr	r6, [r5]			@ 1: the launch voice rings since the click (hgVoice7.h): its channel and the mixer stay as they are
	add	r7, r4, #0x300
	add	r1, r4, #0x500
	cmp	r6, #1
	strneh	r0, [r1]			@ (as below, for a chip whose power is on)
	ldrneh	r3, [r7, #4]			@ its power on first: a held game's chip is off, and then it hears nothing. Its voices would still be there, and
	orrne	r3, r3, #1			@ sound for a moment, when the power comes on for the launch voice
	strneh	r3, [r7, #4]
	strneh	r0, [r1]
	add	r1, r4, #0x400
	mov	r2, #16
1:	cmp	r6, #1
	cmpeq	r2, #13				@ channel 3
	strne	r0, [r1]			@ the sixteen voices: off, and then where the last game's notes went round, which nothing else clears
	strne	r0, [r1, #8]
	add	r1, r1, #16
	subs	r2, r2, #1
	bne	1b
	cmp	r6, #1
	strneh	r0, [r1]			@ SOUNDCNT
	strh	r0, [r1, #8]			@ both captures
	add	r1, r4, #0xB8
	mov	r2, #4
2:	str	r0, [r1], #12			@ DMA
	subs	r2, r2, #1
	bne	2b
	add	r1, r4, #0x4100
	add	r1, r1, #0x1C
	mov	r2, #4
3:	str	r0, [r1], #28			@ the DSi's DMA
	subs	r2, r2, #1
	bne	3b
	add	r1, r4, #0x4800
	str	r0, [r1, #0x1C]			@ the card's interrupts
	str	r0, [r1, #0x20]
	mvn	r1, #0
	str	r1, [r4, #0x214]		@ IF
	str	r1, [r4, #0x21C]
	ldmia	r5, {r0-r3}			@ the launch voice's channel (homeStart.cpp), 3 as in the menu: it rings by itself from here on
	cmp	r0, #1
	bls	4f
	mov	r6, #1
	strh	r6, [r7, #4]			@ the sound unit has its power
	mov	r6, #0x8000
	orr	r6, r6, #0x7F
	add	r7, r4, #0x500
	strh	r6, [r7]			@ SOUNDCNT
	add	r7, r4, #0x430
	str	r1, [r7, #4]
	str	r2, [r7, #8]
	str	r3, [r7, #12]
	str	r0, [r7]
4:	mov	r0, #0x06000000
	add	r0, r0, #0x8000
	bx	r0
homeStartRing7:
	.word	0, 0, 0, 0
homeStartArm7End:
#endif
