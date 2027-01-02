@ What stays in memory with a homebrew program (home_brew.h): the header, and the first processor's few instructions.
	.syntax unified
	.arm
	.section .brewheader, "ax"
	.global brewHeader
brewHeader:
	.word 0x57455242                @ BREW_MAGIC
	.word __brew_image_end - brewHeader
	.word __brew_bss_end
	.word brewHand
	.word brewStart9
	.word brewEnd9
	.word brewVector9
	.word brewDevice
	.word brewWay
brewEntry9:     .word 0
brewInstall9:   .word 0
brewHandler9:   .word 0                 @ its address
brewTable9:     .word 0
	.global brewHotkey, brewFrontId, brewBricked
brewHotkey:     .word 0
brewFrontId:    .word 0, 0
                .word brewRights9
brewBricked:    .word 0
                .word brewSide9
                .word brewWait9
                .word brewOther9
brewTaken9:     .word 0, 0
                .word brewSay
                .word brewSave
                .word brewAround9
                .word brewFiled
                .word brewTickGame
brewTicks9:     .word 0
	.global brewPause
brewPause:      .word 0

@ In place of the program's entry: no caches, no protection unit, interrupts off. The hold's entry goes to the BIOS's
@ interrupt pointer in the DTCM, wherever the program puts that later: its contents stay. Until the program has a handler
@ of its own (it writes it into the hold's word, hbPatch.c) there is one that does nothing.
	.section .text.brewStart9, "ax"
	.balign 4
brewStart9:
	mrc   p15, 0, r4, c1, c0, 0
	mrc   p15, 0, r5, c9, c1, 0
	orr   r0, r4, #0x12000          @ DTCM on, the BIOS's vectors
	ldr   r1, =0x0080000A           @ 16 KB at 0x00800000
	mcr   p15, 0, r1, c9, c1, 0
	mcr   p15, 0, r0, c1, c0, 0
	ldr   sp, =0x00803F00
	ldr   r1, =0x00803FFC
	adr   r0, brewNothing9
	str   r0, [r1]
	mov   r0, #0                    @ no game card
	mov   r1, #0                    @ and no interrupt that is being switched on
	ldr   r2, brewInstall9At
	ldr   r2, [r2]
	mov   lr, pc
	bx    r2
	ldr   r1, =0x00803FFC           @ the hold's entry, now that it is in place
	ldr   r1, [r1]
	str   r1, brewHold9
	ldr   r1, brewTable9At
	ldr   r1, [r1]
	str   r1, brewGame9
	cmp   r1, #0
	ldrne r1, brewHandler9At        @ a program with a vector table of its own: from the hold back to it
	ldrne r1, [r1]
	adrne r2, brewBack9
	strne r2, [r1]
	ldr   r1, brewTicks9At          @ a save to look after: each interrupt comes by here before the program's handler, which has a word of ours for its own
	ldr   r1, [r1]
	cmp   r1, #0
	ldrne r1, brewHandler9At
	ldrne r1, [r1]
	ldrne r2, [r1]
	strne r2, brewTickGame
	adrne r2, brewTick9
	strne r2, [r1]
	mov   r0, #0                    @ the rest of our stack
	ldr   r1, =0x00803E00
	ldr   r2, =0x00803F00
1:	str   r0, [r1], #4
	cmp   r1, r2
	blo   1b
	mcr   p15, 0, r4, c1, c0, 0
	mcr   p15, 0, r5, c9, c1, 0
	ldr   r1, =0x023BF000           @ where the boot code's first-processor half was
	add   r2, r1, #0x1000
2:	str   r0, [r1], #4
	cmp   r1, r2
	blo   2b
	mov   r1, #0
	mov   r3, #0
	mov   r4, #0
	mov   r5, #0
	mov   sp, #0
	ldr   r12, brewEntry9At
	ldr   r12, [r12]
	mov   lr, #0
	mov   r2, #0
	bx    r12
brewNothing9:
	bx    lr
brewInstall9At: .word brewInstall9
brewEntry9At:   .word brewEntry9
brewHandler9At: .word brewHandler9
brewTable9At:   .word brewTable9
brewTicks9At:   .word brewTicks9
@ The hold's way to the program's handler, only in an emulator whose game has a save (self9.c): at the vertical blank a small piece of work first, on the
@ hold's own stack. Any other interrupt pays for two loads.
brewTick9:
	mov   r12, #0x04000000
	ldr   r12, [r12, #0x214]        @ IF
	tst   r12, #1
	ldreq pc, brewTickGame
	stmfd sp!, {r0-r3, lr}
	mov   r1, sp
	ldr   r2, brewTicks9Stack
	ldr   sp, [r2, #4]              @ (brewTaken9: the visit, and the stack for it)
	stmfd sp!, {r1, lr}
	bl    brewSelfTick
	ldmfd sp!, {r1, lr}
	mov   sp, r1
	ldmfd sp!, {r0-r3, lr}
	ldr   pc, brewTickGame
	.global brewTickGame            @ (lines9.c calls the program's handler in a visit: that one, never brewTick9)
brewTickGame:   .word 0
brewTicks9Stack: .word brewTaken9
	.pool

@ In place of "sub r8, r8, #0xC000" in the start code of the libraries before the newest: the memory's end for the
@ program, but not above the resident part. Only r8 and the flags.
	.section .text.brewEnd9, "ax"
	.balign 4
brewEnd9:
	sub   r8, r8, #0xC000
	sub   r8, r8, #0x02F00000
	cmp   r8, #(KPR_AT - 0x02F00000)        @ (home_brew.h BREW_BASE, by way of the Makefile)
	movgt r8, #(KPR_AT - 0x02F00000)
	add   r8, r8, #0x02F00000
	bx    lr

@ An interrupt of a program with a vector table of its own: the BIOS's six words, then the hold's entry, as if it came from
@ there. Back from it, the program's handler gets everything as it was at the interrupt.
	.section .text.brewStart9, "ax"
brewVector9:
	stmfd sp!, {r0-r3, r12, lr}
	ldr   pc, brewHold9
@ The same from the stub in the program's fast memory: r0 = its protection map, which is open now.
brewRights9:
	str   r0, brewMap9
	ldr   pc, brewHold9
brewBack9:
	ldr   r0, brewMap9
	cmp   r0, #0
	beq   1f
@ Such a program may run code of a file from a page of the cartridge's place that is nowhere but in the code cache, put there
@ by hand and let in by its protection region 3. A visit empties that cache: the region is taken away then, and the program's
@ own abort handler brings the page again. (HsvLinkA7.seq: another request than the last time. homeVector has just read that
@ line anew.)
	ldr   r1, =0x02F7A000           @ KPR_LINK
	ldr   r1, [r1, #4]
	ldr   r2, brewSeq9
	cmp   r1, r2
	beq   2f
	str   r1, brewSeq9
	mrc   p15, 0, r1, c6, c3, 0
	and   r1, r1, #0x0C000000
	cmp   r1, #0x08000000
	moveq r1, #0
	mcreq p15, 0, r1, c6, c3, 0
2:	mcr   p15, 0, r0, c5, c0, 2
1:	ldmfd sp!, {r0-r3, r12, lr}
	ldr   pc, brewGame9
@ void brewLine9(uint32_t handler, uint32_t stack): an interrupt's handler, called as the console's code calls it: its mode, interrupts off, on the
@ program's interrupt stack. (lines9.c; we are in that mode already, on the hold's own stack.)
	.global brewLine9
	.type brewLine9, %function      @ (or a call out of Thumb code comes in Thumb state)
brewLine9:
	stmfd sp!, {r4-r11, lr}
	mrs   r4, cpsr
	mrs   r5, spsr
	mov   r6, sp
	mov   sp, r1
	mov   r2, r0
	mov   r0, #0x04000000
	mov   lr, pc
	bx    r2
	msr   cpsr_c, r4
	mov   sp, r6
	msr   spsr_cxsf, r5
	ldmfd sp!, {r4-r11, pc}
@ In place of a loop that waits for the vertical blank by looking: "ldrh rX, [rY, #4]; tst rX, #1; beq" is "mov rX, pc; ldr pc,
@ [pc, #-4]" and the address of rX's piece here now (hbPatch.c waits). The blank is waited for; a request is taken in it. rX,
@ which held the last look, is lost.
	.balign 4
brewWait9:
	.irp  r, r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12
	stmfd sp!, {r0-r3, r12, lr, pc}
	mov   r0, \r
	b     1f
	.endr
1:	add   r0, r0, #4                @ behind the three words
	str   r0, [sp, #24]
	mov   r3, #0x04000000
2:	ldrh  r1, [r3, #4]
	tst   r1, #1
	beq   2b
	ldr   r12, =0x02F7A000          @ KPR_LINK: HsvLinkA7.phase, written by the other processor
	mcr   p15, 0, r12, c7, c6, 1
	ldr   r1, [r12, #12]
	cmp   r1, #1                    @ HSV_A7_REQUEST
	ldmfdne sp!, {r0-r3, r12, lr, pc}
	mrs   r0, cpsr                  @ as if an interrupt came: its mode, interrupts off, the BIOS's six words (what was
	msr   cpsr_c, #0x92             @ interrupted: nothing that could be looked at), the hold's own stack
	ldr   r3, brewTaken9At
	ldmia r3, {r2, r3}
	mov   r1, sp
	mov   sp, r3
	mov   r3, #0
	stmfd sp!, {r0, r1, r3, lr}
	sub   sp, sp, #24
	str   r3, [sp, #20]
	mov   r0, sp
	blx   r2
	add   sp, sp, #24
	ldmfd sp!, {r0, r1, r3, lr}
	mov   sp, r1
	msr   cpsr_c, r0
	ldmfd sp!, {r0-r3, r12, lr, pc}
brewTaken9At:   .word brewTaken9
	.pool
@ Around what an emulator does with its save memory (home_brewsave.h BSV_AT_*, BSV_AROUND words each): its instruction there is a branch to the
@ piece now (hbPatch.c hbSave) and stands in it. Each is a function's first instruction or the one that puts lr away, and none has arguments on the stack.
	.balign 4
	.macro AROUND before, after
	stmfd sp!, {r0-r3, r12, lr}
	bl    \before
	ldmfd sp!, {r0-r3, r12, lr}
	stmfd sp!, {r12, lr}
	adr   lr, 1f
	.word 0                         @ BSV_AROUND_WAS
	ldr   pc, [pc, #-4]
	.word 0                         @ BSV_AROUND_GO
1:	stmfd sp!, {r0, r1}
	bl    \after
	ldmfd sp!, {r0, r1, r12, lr}
	bx    lr
	.endm
brewAround9:
	AROUND brewBusy, brewLoaded
	AROUND brewStart, brewStarted
	AROUND brewBusy, brewIdle
	AROUND brewBusy, brewIdle
	.pool
	.section .text.brewStart9, "ax"
brewSide9:      .space 8 * 12           @ HB_SIDE pieces (hbPatch.c mirrorsAside)
brewMap9:       .word 0
brewSeq9:       .word 0
brewHold9:      .word 0
brewGame9:      .word 0
	.pool

@ uint32_t brewQuick(uint32_t at, uint32_t bytes, uint32_t sum): has the save memory changed? No cache helps here, so each word gets one instruction.
@ (Each step gives another sum for each other sum: a single word that differs always shows. A turn alone comes round after 32 words, and two records
@ of 128 bytes that change places would not show: so times 33 behind every 16 words, and once more for the rest.)
	.section .text.brewQuick, "ax"
	.global brewQuick
	.type brewQuick, %function
	.balign 4
brewQuick:
	stmfd sp!, {r4-r11, lr}
	subs  r1, r1, #64
	blo   2f
1:	ldmia r0!, {r3-r10}
	add   r2, r3, r2, ror #5
	add   r2, r4, r2, ror #5
	add   r2, r5, r2, ror #5
	add   r2, r6, r2, ror #5
	add   r2, r7, r2, ror #5
	add   r2, r8, r2, ror #5
	add   r2, r9, r2, ror #5
	add   r2, r10, r2, ror #5
	ldmia r0!, {r3-r10}
	add   r2, r3, r2, ror #5
	add   r2, r4, r2, ror #5
	add   r2, r5, r2, ror #5
	add   r2, r6, r2, ror #5
	add   r2, r7, r2, ror #5
	add   r2, r8, r2, ror #5
	add   r2, r9, r2, ror #5
	add   r2, r10, r2, ror #5
	add   r2, r2, r2, lsl #5
	subs  r1, r1, #64
	bhs   1b
2:	adds  r1, r1, #64
	beq   4f
3:	ldr   r3, [r0], #4
	add   r2, r3, r2, ror #5
	add   r2, r2, r2, lsl #5
	subs  r1, r1, #4
	bhi   3b
4:	mov   r0, r2
	ldmfd sp!, {r4-r11, pc}
