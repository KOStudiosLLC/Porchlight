@ sv_look7.s - the ARM7's part of the look at Home's image (home_guard.h, sv_main.c guardBegin).
@
@ void hsvLook7(uint32_t *box)   ARM7, called by ce7 from its service loop as long as the supervisor lends it (romReq.pad),
@ in ARM state, from main memory; its loop runs from the stack, which is the ARM7's own memory. Position independent.
@ It sums whole blocks from the image's end downwards while the ARM9 comes up from the beginning, at most eight a call (some
@ twenty screen lines). A block that differs is never called done: the ARM9 then comes to it, finds it itself and mends it.
@ With nothing left to do it stays off the main memory for two screen lines instead: every word the ARM7 takes there, ce7's own
@ loop included, makes the ARM9 wait, which paints and moves pictures meanwhile.
@   box[0]  the block the ARM9 is at (its word)      box[1]  from this one on all are whole (this side's word)
@   box[2]  1: a block differs, nothing more is done here      box[3]  1: not now (the ARM9's word)
@   box[4]  the image      box[5]  its sums (HsvGuard.sum)
	.arm
	.section .text.hsvLook7, "ax", %progbits
	.align 5
	.global hsvLook7
	.type hsvLook7, %function
hsvLook7:
	push  {r4-r11, lr}
	mov   r11, r0
	adr   r12, look7Loop
	add   r12, r12, #32
	ldmia r12, {r0-r6}
	push  {r0-r6}
	ldmdb r12, {r0-r7}
	push  {r0-r7}
	mov   r0, #8
	push  {r0}                       @ sp: blocks left in this call, then the loop
1:	ldmia r11, {r0-r3}
	sub   r10, r1, #1                @ the next one down
	orr   r2, r2, r3
	cmp   r2, #0
	cmpeq r0, r10
	bge   2f                         @ something is wrong, it is not the time, or the ARM9 is there already
	ldr   r0, [r11, #16]
	add   r0, r0, r10, lsl #12
	ldr   r1, [r11, #20]
	add   r1, r1, r10, lsl #2
	ldr   r1, [r1, #-4]              @ the sum goes on from the block before (there is one: r10 > box[0] >= 1)
	mov   r2, #128
	add   r12, sp, #4
	mov   lr, pc
	bx    r12
	ldr   r0, [r11, #20]
	ldr   r0, [r0, r10, lsl #2]
	cmp   r0, r1
	streq r10, [r11, #4]
	movne r0, #1
	strne r0, [r11, #8]
	ldr   r0, [sp]
	subs  r0, r0, #1
	str   r0, [sp]
	bne   1b
	b     3f
2:	mov   r2, #1088                  @ four cycles each
	add   r12, sp, #(4 + look7Wait - look7Loop)
	mov   lr, pc
	bx    r12
3:	add   sp, sp, #64
	pop   {r4-r11, lr}
	bx    lr
@ r0 words, r1 sum, r2 eights
look7Loop:                               @ fifteen words, which run elsewhere
	ldmia r0!, {r3-r9, r12}
	add   r1, r3, r1, ror #31
	add   r1, r4, r1, ror #31
	add   r1, r5, r1, ror #31
	add   r1, r6, r1, ror #31
	add   r1, r7, r1, ror #31
	add   r1, r8, r1, ror #31
	add   r1, r9, r1, ror #31
	add   r1, r12, r1, ror #31
	subs  r2, r2, #1
	bne   look7Loop
	bx    lr
look7Wait:
	subs  r2, r2, #1
	bne   look7Wait
	bx    lr
	.size hsvLook7, .-hsvLook7
