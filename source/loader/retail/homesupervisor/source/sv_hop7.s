@ sv_hop7.s - HOME_HOP=1 (home_hop.h): the SECOND processor reads the hop's own file to HOP_CODE_AT, if this card has it. Lent to ce7's service loop (romReq.pad); r0 = the box. No blx: this processor has none.
#if HOME_HOP
	.equ  HOP_LENT, 0x02AE80D4       @ HsvLink romReq.pad[0]
	.arm
	.section .text.hop7Look, "ax", %progbits
	.align 2
	.macro call reg
	mov   lr, pc
	bx    \reg
	.endm
	.global hop7Look
	.type hop7Look, %function
hop7Look:
	push  {r4-r6, lr}
	mov   r4, r0
	ldr   r1, [r4, #4]               @ state: idle?
	ldr   r0, [r4, #0]
	cmp   r0, #6                     @ HOP_OP_AHEAD
	cmpeq r1, #0
	bne   9f
	mov   r1, #1
	str   r1, [r4, #4]
	ldr   r5, =0x02AE81F0            @ HopDriver
	ldr   r0, [r5]
	ldr   r1, =0x37504F48
	cmp   r0, r1
	bne   8f
	ldr   r0, =0x02AE8648            @ HOP_CODE_WORD: where the code is on the card
	ldr   r0, [r0]
	cmp   r0, #0
	beq   8f
	mov   r1, #0x40
	ldr   r6, =0x02478000
	mov   r2, r6
	ldr   r3, [r5, #4]
	call  r3
	cmp   r0, #0
	bne   8f
	ldr   r0, [r6]
	ldr   r1, =0x43504F48            @ HOP_CODE_MAGIC
	cmp   r0, r1
	moveq r1, #5                     @ HOP_MODE_HOME
	streq r1, [r4, #12]
	ldreq r0, [r6, #16]              @ HopCode main7: from the next turn on this is called
	beq   7f
8:	mov   r0, #0                     @ nothing here: nobody answers a wish to hop
7:	ldr   r1, =HOP_LENT
	str   r0, [r1]
	mov   r1, #2                     @ HOP_ST_DONE
	str   r1, [r4, #4]
9:	pop   {r4-r6, lr}
	bx    lr
	.pool
	.size hop7Look, .-hop7Look

	.global hopAskFor                @ the first processor's: all of the memory as it is, then the request; how it ended (box->state)
	.type hopAskFor, %function
hopAskFor:
	mov   r3, r1
	mov   r1, #0
1:	mov   r2, #0
2:	orr   r2, r2, r1
	.word 0xEE072F5E                 @ mcr p15, 0, r2, c7, c14, 2
	bic   r2, r2, #0xC0000000
	add   r2, r2, #32
	cmp   r2, #1024
	bne   2b
	adds  r1, r1, #0x40000000
	bne   1b
	mov   r2, #0
	.word 0xEE072F9A                 @ mcr p15, 0, r2, c7, c10, 4
	str   r2, [r0, #4]
	.word 0xEE072F15                 @ mcr p15, 0, r2, c7, c5, 0: code may have come
	cmp   r3, #0                     @ HOP_OP_NONE: only the memory
	bxeq  lr
	str   r3, [r0, #0]
1:	ldr   r1, [r0, #4]
	cmp   r1, #2
	blo   1b
	str   r2, [r0, #0]
	.word 0xEE072F15                 @ mcr p15, 0, r2, c7, c5, 0: code may have come
	mov   r0, r1
	bx    lr
	.size hopAskFor, .-hopAskFor
#endif
