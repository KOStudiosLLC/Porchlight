@ sv_watch_abort.s - the handler of the write watch (sv_watch.h).
@
@ The console's own exception code calls it for every exception but interrupts: abort mode, protection unit and caches
@ off, sp (bit 0 set) -> {control word, saved status, r12, lr of the abort}, lr = the way back into that code, which then
@ returns to (lr of the abort - 4) and puts the control word back. An older library's own handler may stand in between: it has
@ changed r12 and lr by then, and hangs if it is returned to (game 360). So the end of that code is done here instead (away).
@
@ A store to the second engine's page of registers (0x04001000) by the game is done here as the game meant it and noted
@ (hsvWatchNote). Decoded: str, strb, strh, swp and register lists, ARM and Thumb. A store this code does not decode (a shifted
@ index other than a left shift, r15 anywhere, r13 or r14 written back) is not guessed at: the watch goes, and the
@ instruction runs again. Anything that is no store to the page goes to the handler that was there before, with every
@ register as it arrived.
/* HsvWatch, as sv_watch.c checks */
#define HWT_AT_ON      4
#define HWT_AT_REGION  8
#define HWT_AT_WORD    12
#define HWT_AT_BEFORE  36
#define HWT_AT_BOTH    494
#ifdef KPR_PART
#define STACK          256
#else
#define STACK          208            /* as sv_watch.c has it */
#endif
@ is the address in the watched page? (page = address >> 12.) Inside the hold it covers the first engine's page too, for one picture (kept_lines.h)
	.macro in_page page, scratch
#ifdef KPR_PART
	ldr   \scratch, =hsvWatchState
	ldrb  \scratch, [\scratch, #HWT_AT_BOTH]
	orr   \page, \page, \scratch
#endif
	ldr   \scratch, =0x04001
	cmp   \page, \scratch
	.endm
@ the same of a transfer's destination: page = (address >> 12) ^ 0x4001, 0 being the page; the flags stay
	.macro to_page page, scratch
#ifdef KPR_PART
	ldr   \scratch, =hsvWatchState
	ldrb  \scratch, [\scratch, #HWT_AT_BOTH]
	bic   \page, \page, \scratch
#endif
	.endm
	.arch armv5te
	.arm

	.section .text.hsvWatchAbort, "ax"
	.align 5
	.global hsvWatchAbort
	.type hsvWatchAbort, %function
hsvWatchAbort:
	mrc   p15, 0, r12, c1, c0, 0     @ the unit back on (and with it the caches): r12 is the console's to give
	orr   r12, r12, #1
	mcr   p15, 0, r12, c1, c0, 0
	ldr   r12, =hsvWatchSave
	stmia r12, {r0-r11}
	str   lr, [r12, #60]
#ifndef KPR_PART
	bic   r11, sp, #1
#else
	bic   r11, sp, #3                @ (the console's code stores these four words before it turns the unit off: where a homebrew program's map
                                     @ has this place cached, as the newest BlocksDS does, they are in the cache and nowhere else. Never drop that line)
#endif
	ldr   r0, [r11, #8]
	str   r0, [r12, #48]             @ the game's r12, beside r0-r11
	ldr   r10, [r11, #12]            @ lr of the abort = store + 8
#ifdef KPR_PART
	tst   sp, #2                     @ from the newest library's own code, which does what the console's does (hbPatch.c table): it has taken these 8 off
	addne r10, r10, #8
	strne r10, [r11, #12]
#endif
	ldr   r9, [r11, #4]              @ the game's status word (later: the new base)
	ldr   r0, [r12, #64]             @ is there a short way for some store of this picture? (homesupervisor sv_again.s)
	cmp   r0, #0
	bxne  r0
	.global hsvWatchLong
hsvWatchLong:
	mrs   r0, cpsr
	and   r1, r0, #0x1F
	cmp   r1, #0x1B
	beq   undefined
	cmp   r1, #0x17
	bne   pass                       @ not an abort
	and   r1, r9, #0x1F              @ the game's own r13 and r14: a look from its mode (system for user)
	cmp   r1, #0x10
	moveq r1, #0x1F
	bic   r2, r0, #0x1F
	orr   r2, r2, r1
	msr   cpsr_c, r2
	mov   r3, r13
	mov   r4, r14
	msr   cpsr_c, r0
	str   r3, [r12, #52]
	str   r4, [r12, #56]
	mov   r7, #0                     @ r7: bit 0 = write the base back, bit 1 = Thumb
	tst   r9, #0x20
	bne   thumb

	ldr   r8, [r10, #-8]             @ the ARM instruction
	mov   r1, r8, lsr #16
	and   r1, r1, #15                @ base register
	and   r0, r8, #0x0E100000
	cmp   r0, #0x08000000
	beq   a_stm
	mov   r2, r8, lsr #12
	and   r2, r2, #15                @ value register
	cmp   r1, #14
	cmpls r2, #14
	bhi   bail
	and   r0, r8, #0x0C100000
	cmp   r0, #0x04000000
	beq   a_word
	ldr   r0, =0x0E1000F0
	and   r0, r0, r8
	cmp   r0, #0x000000B0
	bne   a_swap
	mov   r5, #2                     @ strh: offset = 8 immediate bits (bit 22) or a register
	tst   r8, #0x00400000
	andne r3, r8, #0x0F
	andne r0, r8, #0xF00
	orrne r3, r3, r0, lsr #4
	bne   a_ea
	and   r0, r8, #15
	cmp   r0, #14
	bhi   bail
	ldr   r3, [r12, r0, lsl #2]
	b     a_ea
a_swap:                              @ swp / swpb: how the oldest library writes a byte (game 263, the mosaic)
	ldr   r0, =0x0FB00FF0
	and   r0, r0, r8
	ldr   r3, =0x01000090
	cmp   r0, r3
	bne   bail
	cmp   r2, #12
	and   r0, r8, #15
	cmpls r0, #14
	bhi   bail
	ldr   r4, [r12, r1, lsl #2]
	mov   r1, r4, lsr #12
	in_page r1, r3
	bne   chain                      @ not the page: not ours
	tst   r8, #0x00400000
	movne r5, #1
	moveq r5, #4
	ldrneb r9, [r4]                  @ what stood there goes into the register, as a written-back base does
	ldreq r9, [r4]
	orr   r7, r7, #1
	orr   r7, r7, r2, lsl #8
	ldr   r2, [r12, r0, lsl #2]
	b     common
a_word:                              @ str / strb: 12 immediate bits or a register shifted left
	tst   r8, #0x00400000
	movne r5, #1
	moveq r5, #4
	tst   r8, #0x02000000
	moveq r3, r8, lsl #20
	moveq r3, r3, lsr #20
	beq   a_ea
	tst   r8, #0x00000070            @ only "register, lsl #n"
	bne   bail
	and   r0, r8, #15
	cmp   r0, #14
	bhi   bail
	ldr   r3, [r12, r0, lsl #2]
	mov   r0, r8, lsr #7
	and   r0, r0, #31
	mov   r3, r3, lsl r0
a_ea:
	ldr   r4, [r12, r1, lsl #2]      @ base
	tst   r8, #0x00800000
	rsbeq r3, r3, #0
	add   r9, r4, r3                 @ base with the offset
	tst   r8, #0x01000000
	movne r4, r9                     @ pre-indexed: the address is the offset one
	orreq r7, r7, #1                 @ post-indexed: always written back
	tst   r8, #0x00200000
	orrne r7, r7, #1
	tst   r7, #1
	beq   4f
	cmp   r1, #13
	bhs   bail                       @ r13 or r14 written back: not done here
4:	orr   r7, r7, r1, lsl #8         @ (the base register's number, for the write-back)
	ldr   r2, [r12, r2, lsl #2]      @ value
	b     common

thumb:
	orr   r7, r7, #2
	ldrh  r8, [r10, #-8]
	mov   r0, r8, lsr #11
	cmp   r0, #0x18                  @ stmia rb!, {list}: as the ARM instruction it stands for
	bne   t_plain
	and   r1, r8, #0x700
	mov   r1, r1, lsr #8
	and   r0, r8, #0xFF
	mov   r8, #0xE8000000
	orr   r8, r8, #0x00A00000
	orr   r8, r8, r0
	orr   r8, r8, r1, lsl #16
	b     a_stm
t_plain:
	and   r1, r8, #0x38
	ldr   r4, [r12, r1, lsr #1]      @ base = register (bits 3-5)
	and   r2, r8, #7
	ldr   r2, [r12, r2, lsl #2]      @ value = register (bits 0-2)
	mov   r0, r8, lsr #11
	mov   r3, r8, lsr #6
	and   r3, r3, #31
	cmp   r0, #0x0C                  @ str  rd,[rb,#imm*4]
	moveq r5, #4
	moveq r3, r3, lsl #2
	beq   t_ea
	cmp   r0, #0x0E                  @ strb rd,[rb,#imm]
	moveq r5, #1
	beq   t_ea
	cmp   r0, #0x10                  @ strh rd,[rb,#imm*2]
	moveq r5, #2
	moveq r3, r3, lsl #1
	beq   t_ea
	mov   r0, r8, lsr #9             @ register offset: 0x28 str, 0x29 strh, 0x2A strb
	sub   r0, r0, #0x28
	cmp   r0, #2
	bhi   bail
	and   r3, r3, #7
	ldr   r3, [r12, r3, lsl #2]
	cmp   r0, #1
	movlo r5, #4
	moveq r5, #2
	movhi r5, #1
t_ea:
	add   r4, r4, r3

common:                              @ r4 address, r2 value, r5 size, r9 new base, r7 flags and the base register
	mov   r0, r4, lsr #12
	in_page r0, r3
	bne   chain                      @ not the page: not ours
	mov   r8, r2
	bl    page_open
	cmp   r5, #2
	bichi r4, r4, #3
	strhi r8, [r4]
	biceq r4, r4, #1
	streqh r8, [r4]
	strlob r8, [r4]
	bl    page_close
	ldr   sp, =hsvWatchStack + STACK
	mov   r0, r4
	mov   r1, r8
	mov   r2, r5
	mov   r3, r11
	bl    hsvWatchNote
noted:
	orr   sp, r11, #1                @ (the console leaves that bit set)
	ldr   r12, =hsvWatchSave
	tst   r7, #1
	movne r1, r7, lsr #8             @ (nothing stands above that number)
	strne r9, [r12, r1, lsl #2]      @ (ARM only) the base register gets the offset address
	ldrne r0, [r12, #48]
	strne r0, [r11, #8]              @ (r12 goes back through the console's stack)
	tst   r7, #2
	ldrne r10, [r11, #12]            @ (sv_lines.c seenIn may have led it into its copy)
	subne r10, r10, #2               @ Thumb: back to (this - 4) = the next instruction
	strne r10, [r11, #12]
	b     away

a_stm:                               @ a register list without r15, base up to r12, not the user-bank form
	cmp   r1, #12
	bhi   bail
	tst   r8, #0x00400000
	bne   bail
	tst   r8, #0x00008000
	bne   bail
	mov   r0, r8, lsl #17
	mov   r3, #0
1:	movs  r0, r0, lsl #1
	addcs r3, r3, #1
	bne   1b
	cmp   r3, #0
	beq   bail
	ldr   r4, [r12, r1, lsl #2]      @ base
	tst   r8, #0x00800000
	addne r9, r4, r3, lsl #2         @ the base afterwards
	subeq r9, r4, r3, lsl #2
	moveq r4, r9                     @ downwards: the words start at the new base ...
	and   r0, r8, #0x01800000
	cmp   r0, #0x01800000            @ ... one word higher for "increment before" and "decrement after"
	addeq r4, r4, #4
	cmp   r0, #0
	addeq r4, r4, #4
	bic   r4, r4, #3
	mov   r0, r4, lsr #12
	in_page r0, r3
	bne   chain                      @ not the page: not ours
	orr   r7, r7, r1, lsl #8
	tst   r8, #0x00200000
	orrne r7, r7, #1
	mov   r5, #0                     @ the register's number
2:	mov   r3, #1
	tst   r8, r3, lsl r5
	beq   3f
	bl    page_open
	ldr   r12, =hsvWatchSave
	ldr   r6, [r12, r5, lsl #2]
	str   r6, [r4]
	bl    page_close
	ldr   sp, =hsvWatchStack + STACK
	mov   r0, r4
	mov   r1, r6
	mov   r2, #4
	mov   r3, r11
	bl    hsvWatchNote
	orr   sp, r11, #1
	add   r4, r4, #4
3:	add   r5, r5, #1
	cmp   r5, #15
	blo   2b
	b     noted

page_open:                           @ the region off / on again around the handler's own store; uses r0, r1, r3
	mov   r1, #0
	b     5f
page_close:
	ldr   r1, =hsvWatchState
	ldr   r1, [r1, #HWT_AT_WORD]
5:	ldr   r0, =hsvWatchState
	ldr   r3, [r0, #HWT_AT_ON]
	cmp   r3, #0                     @ taken away in the middle of a list: the region is the game's again
	bxeq  lr
	ldr   r0, [r0, #HWT_AT_REGION]
	b     hsvWatchRegion

undefined:                           @ sv_watch.c hook, Thumb: "str r0-7, [r0-7, #8]" of the game's library that starts a transfer: done here, then noted.
	tst   r9, #0x20                  @ (interrupts are off; it is there whether the watch stands or not)
	beq   pass
	ldrh  r8, [r10, #-2]             @ (lr of this exception = that instruction + 2)
	mov   r0, r8, lsr #6
	sub   r0, r0, #0x300
	cmp   r0, #0x7B                  @ THUMB_MARK
	bne   pass
	and   r1, r8, #0x38
	ldr   r0, [r12, r1, lsr #1]
	and   r1, r8, #7
	ldr   r1, [r12, r1, lsl #2]
#ifdef KPR_PART
	mov   r4, r0                     @ (while a picture's line effects are noted this register's page is closed, too)
	mov   r5, r1
	bl    page_open
	str   r5, [r4, #8]
	bl    page_close
	mov   r0, r4
	mov   r1, r5
#else
	str   r1, [r0, #8]
#endif
	add   r10, r10, #4               @ the console returns to (this - 4) = the next instruction
	str   r10, [r11, #12]
	ldr   r2, [r0, #4]
	and   r3, r1, #0x3A000000        @ one for each line, wherever it goes, or into the page?
	cmp   r3, #0x12000000
	mov   r2, r2, lsl #4
	mov   r2, r2, lsr #16
	eor   r2, r2, #1
	to_page r2, r3
	cmpne r2, #0x4000
	bne   away
	ldr   sp, =hsvWatchStack + STACK
	bl    hsvWatchSent
	orr   sp, r11, #1
	b     away

bail:                                @ a store this code does not decode: the watch goes, the instruction runs again
	ldr   r0, =hsvWatchState
	ldr   r0, [r0, #HWT_AT_ON]
	cmp   r0, #0
	beq   pass                       @ it is gone already: not ours after all
away_with_it:
	ldr   sp, =hsvWatchStack + STACK
	bl    hsvWatchUndone
	orr   sp, r11, #1
	sub   r10, r10, #4               @ back to (this - 4) = the same instruction again
	str   r10, [r11, #12]
away:                                @ as the console's exception code ends, both kinds of it
	ldr   r12, =hsvWatchSave
	ldmia r12, {r0-r11}
	ldmfd sp!, {r12, lr}
	mcr   p15, 0, r12, c1, c0, 0
	msr   spsr_cxsf, lr
	ldmfd sp!, {r12, lr}
	subs  pc, lr, #4

chain:                               @ an access elsewhere. The game may have taken the region for itself meanwhile and met the
	ldr   r0, =hsvWatchState         @ rights the watch had left there: then they go, and the instruction runs again
	ldr   r1, [r0, #HWT_AT_ON]
	cmp   r1, #0
	beq   pass
	ldr   r0, [r0, #HWT_AT_REGION]
	bl    hsvWatchRegionRead
	ldr   r1, =hsvWatchState
	ldr   r1, [r1, #HWT_AT_WORD]
	cmp   r0, r1
	bne   away_with_it
pass:                                @ not ours: the earlier handler, every register as it came but the unit, which stays on: what
#ifdef KPR_PART
	tst   sp, #2
	ldrne r0, [r11, #12]
	subne r0, r0, #8
	strne r0, [r11, #12]
#endif
	ldr   lr, [r12, #60]             @ was just put aside lies in the cache (ce9's handler turns it on first thing itself)
	ldmia r12, {r0-r11}
	ldr   r12, =hsvWatchState
	ldr   r12, [r12, #HWT_AT_BEFORE]
	cmp   r12, #0
	bxne  r12
	bx    lr
	.pool

@ From sv_watch.c hookCode, in the middle of the game's library routine: r0-r12, lr and a free word lie on the game's stack, lr points at
@ the store the routine wanted ("str value, [base, #8]", neither of them r13 or r15) and at the address where it goes on. That store, then
@ the note; no interrupt between the two, as its handler might send too. The status word and all registers are as they were afterwards.
	.section .text.hsvWatchHook, "ax"
	.align 2
	.global hsvWatchHook
	.type hsvWatchHook, %function
hsvWatchHook:
	mrs   r4, cpsr
	mov   r5, sp
	ldmia lr, {r2, r3}
	str   r3, [sp, #56]              @ into the free word
	mov   r0, r2, lsr #16
	and   r0, r0, #15
	cmp   r0, #14                    @ (r14 lies right after r12)
	moveq r0, #13
	ldr   r0, [sp, r0, lsl #2]
	mov   r1, r2, lsr #12
	and   r1, r1, #15
	cmp   r1, #14
	moveq r1, #13
	ldr   r1, [sp, r1, lsl #2]
	bic   sp, sp, #7                 @ (what is written in C may want it so)
	orr   r2, r4, #0x80
	msr   cpsr_c, r2
	str   r1, [r0, #8]
	ldr   r2, [r0, #4]
	and   r3, r1, #0x3A000000        @ (as above)
	cmp   r3, #0x12000000
	mov   r2, r2, lsl #4
	mov   r2, r2, lsr #16
	eor   r2, r2, #1
	to_page r2, r3
	cmpne r2, #0x4000
	bleq  hsvWatchSent
	mov   sp, r5
	msr   cpsr_cf, r4
	ldmfd sp!, {r0-r12, lr, pc}
	.pool

@ void hsvWatchRegion(region, word), uint32_t hsvWatchRegionRead(region); 8 data cached, 9 code cached, 10 data buffered (a bit a region), 11 the data's rights
	.section .text.hsvWatchRegion, "ax"
	.align 2
	.global hsvWatchRegion
	.type hsvWatchRegion, %function
hsvWatchRegion:                      @ keeps every register but r0
	add   pc, pc, r0, lsl #3
	nop
	.irp n, 0, 1, 2, 3, 4, 5, 6, 7
	mcr   p15, 0, r1, c6, c\n, 0
	bx    lr
	.endr
	mcr   p15, 0, r1, c2, c0, 0
	bx    lr
	mcr   p15, 0, r1, c2, c0, 1
	bx    lr
	mcr   p15, 0, r1, c3, c0, 0
	bx    lr
	mcr   p15, 0, r1, c5, c0, 2
	bx    lr
	.global hsvWatchRegionRead
	.type hsvWatchRegionRead, %function
hsvWatchRegionRead:
	add   pc, pc, r0, lsl #3
	nop
	.irp n, 0, 1, 2, 3, 4, 5, 6, 7
	mrc   p15, 0, r0, c6, c\n, 0
	bx    lr
	.endr
	mrc   p15, 0, r0, c2, c0, 0
	bx    lr
	mrc   p15, 0, r0, c2, c0, 1
	bx    lr
	mrc   p15, 0, r0, c3, c0, 0
	bx    lr
	mrc   p15, 0, r0, c5, c0, 2
	bx    lr
