@ The first instructions of this program, before the SDK's own. The SDK asks the boot ROM that is switched in whether it runs on a DSi.
@ When Home starts it without a restart after a game in DS mode (home_switch.h, HomeStartFile) that is the DS's, and only a reset
@ brings the other one back, although all the rest of the DSi is there: this program would do without its DSi part, and without POWER
@ and Home for the next game. So for that one start the question is answered here. Both processors get the answer from this one place.
@ Caches are off, as at every start. Any other start is as it was.
	.section .text.homeEntry, "ax", %progbits
	.arch	armv5te
	.arm
	.align	2
	.global	homeEntry
	.type	homeEntry, %function
homeEntry:
	@ Unlaunch clears the palettes right before it starts a program: black. Where the restart has opened this one for a game (home_next.h) the two
	@ colours of its scene were on the screens until now and must stay: here, before the SDK's start; waitScene.c, paperStands, looks more closely.
	mov	r3, #0x02000000			@ the reboot area: a Switch's bit, 'RSET', the request
	ldmia	r3, {r0, r1}
	ldr	r2, =0x54455352
	cmp	r1, r2
	bne	2f
	tst	r0, #0x20
	beq	2f
	ldr	r0, [r3, #0x100]!
	ldr	r1, =0x31575348			@ HOME_SWITCH_MAGIC
	cmp	r0, r1
	bne	2f
	ldrh	r0, [r3, #36]			@ pathBytes: the mark and the colours lie behind the path
	cmp	r0, #200
	bhs	2f
	ldrb	r0, [r3, #0xF2]			@ HOME_NEXT_AT: which loader, and its complement
	ldrb	r1, [r3, #0xF3]
	eor	r0, r0, r1
	cmp	r0, #0xFF
	bne	2f
	ldrh	r0, [r3, #0xF8]			@ HOME_SWITCH_PAPER_AT
	ldrh	r1, [r3, #0xFA]
	and	r2, r0, r1
	tst	r2, #0x8000
	beq	2f
	mov	r3, #0x04000000
	add	r12, r3, #0x300
	ldr	r2, =0x8203
	strh	r2, [r12, #4]			@ REG_POWERCNT: both engines, the first above
	mov	r2, #0x05000000
	strh	r0, [r2]
	add	r2, r2, #0x400
	strh	r1, [r2]
	add	r12, r3, #0x1000
	mov	r0, #0x10000			@ on, without a layer
	str	r0, [r3]
	str	r0, [r12]
	mov	r0, #0
	strh	r0, [r3, #0x6C]			@ REG_MASTER_BRIGHT
	strh	r0, [r12, #0x6C]
2:
	ldr	r0, =0x02002000			@ HOME_START_AT
	ldr	r0, [r0]
	ldr	r1, =0x31494E48			@ HOME_START_MAGIC
	cmp	r0, r1
	bne	1f
	ldr	r0, =_start + 0x5C		@ ldrb r11, [r12, r12, lsr #12]: the word at 0x04004000
	ldr	r1, [r0]
	ldr	r2, =0xE7DCB62C
	cmp	r1, r2
	ldreq	r1, =0xE3A0B001			@ mov r11, #1: a DSi
	streq	r1, [r0]
	mov	r1, #0
	mcr	p15, 0, r1, c7, c10, 4		@ written before it is read
	mcr	p15, 0, r1, c7, c5, 0
1:	ldr	r0, =_start
	bx	r0
	.pool
