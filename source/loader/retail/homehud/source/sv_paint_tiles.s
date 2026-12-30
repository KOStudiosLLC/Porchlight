@ sv_paint_tiles.s - the painter's inner loops (sv_paint.c; the same in C there for a computer). They run in the instruction
@ memory and work in the data memory; the tiles are read from video memory, where a word alone costs five cycles of a bus
@ four times slower than the processor and every further word of the same LDM two: so all rows of a tile at once. Most rows
@ have either no dot or all eight: those with all are laid down without a question, three cycles a dot.
	.syntax unified
	.arch armv5te
	.arm
	.equ LINE, 544                  @ from a line to the next one: 272 dots (sv_paint.h)

@ four dots of \a: \m the mask, \s the bits of a dot, \o the first one's place, \d the step to the next one's
	.macro DOTS a, k, s, o, d
	.if \k == 0
	and   r8, r12, \a, lsl #1
	.else
	and   r8, r12, \a, lsr #(\k * \s - 1)
	.endif
	and   r9, r12, \a, lsr #((\k + 1) * \s - 1)
	and   r10, r12, \a, lsr #((\k + 2) * \s - 1)
	and   r11, r12, \a, lsr #((\k + 3) * \s - 1)
	ldrh  r8, [r3, r8]
	ldrh  r9, [r3, r9]
	ldrh  r10, [r3, r10]
	ldrh  r11, [r3, r11]
	strh  r8, [r0, #(\o)]
	strh  r9, [r0, #(\o + \d)]
	strh  r10, [r0, #(\o + 2 * \d)]
	strh  r11, [r0, #(\o + 3 * \d)]
	.endm
@ one dot of \a, if it is one
	.macro DOT a, k, s, o
	.if \k == 0
	ands  r8, r12, \a, lsl #1
	.else
	ands  r8, r12, \a, lsr #(\k * \s - 1)
	.endif
	ldrhne r8, [r3, r8]
	strhne r8, [r0, #(\o)]
	.endm

@ void svpRun4(const SvPaintRun *): tiles of 16 colours
@ r0 to, r1 map, r2 tiles, r3 the tile's colours, r4-r7 its rows, r8-r11 dots, r12 0x1E, lr 0x11111111
@ sp: 0 a tile without a dot, 4 the map's end, 8 rows missing to four, 12 to a mirrored tile's rows, 16 colours
	.macro ROW4 a, back
	cmp   \a, #0
	beq   3f
	sub   r8, \a, lr
	bic   r8, r8, \a
	tst   r8, lr, lsl #3
	bne   2f
	.if \back
	DOTS  \a, 0, 4, 14, -2
	DOTS  \a, 4, 4, 6, -2
	.else
	DOTS  \a, 0, 4, 0, 2
	DOTS  \a, 4, 4, 8, 2
	.endif
3:	add   r0, r0, #LINE
	.subsection 1
2:	mov   r9, \a
	adrl  r10, 3b
	.if \back
	b     mixed4Back
	.else
	b     mixed4
	.endif
	.previous
	.endm
	.section .text.svpRun4, "ax", %progbits
	.align 5
	.global svpRun4
	.type svpRun4, %function
svpRun4:
	push  {r4-r11, lr}
	sub   sp, sp, #20
	ldmia r0, {r0-r6}               @ to, map, tiles, pal, count, rows, turn
	add   r4, r1, r4, lsl #1
	rsb   r5, r5, #4
	mvn   r7, #0                   @ (no entry of a map)
	stmia sp, {r7}
	str   r4, [sp, #4]
	str   r5, [sp, #8]
	str   r6, [sp, #12]
	str   r3, [sp, #16]
	mov   r12, #0x1E
	ldr   lr, =0x11111111
	sub   r0, r0, r5, lsl #9        @ (the missing rows are the first ones)
	sub   r0, r0, r5, lsl #5
.Ltile4:
	ldrh  r8, [r1], #2
	ldr   r9, [sp]
	ldr   r11, [sp, #8]
	cmp   r9, r8
	beq   .Lnext4
	mov   r10, r8, lsl #22
	and   r9, r8, #0x800
	orrs  r9, r9, r11
	add   r10, r2, r10, lsr #17
	bne   .Lodd4
	ldmia r10, {r4-r7}
.Lrows4:
	orr   r9, r4, r5
	orr   r9, r9, r6
	orrs  r9, r9, r7
	ldr   r3, [sp, #16]
	streq r8, [sp]
	beq   .Lnext4
	and   r9, r8, #0xF000
	add   r3, r3, r9, lsr #7
	tst   r8, #0x400
	bne   .Lback4
	ROW4  r4, 0
	ROW4  r5, 0
	ROW4  r6, 0
	ROW4  r7, 0
	sub   r0, r0, #(4 * LINE)
.Lnext4:
	ldr   r9, [sp, #4]
	add   r0, r0, #16
	cmp   r1, r9
	blo   .Ltile4
	add   sp, sp, #20
	pop   {r4-r11, pc}
.Lback4:
1:	ROW4  r4, 1
	ROW4  r5, 1
	eor   r2, r2, #1                @ (a tile's place is even: this bit says that two rows are done)
	tst   r2, #1
	movne r4, r6
	movne r5, r7
	bne   1b
	sub   r0, r0, #(4 * LINE)
	b     .Lnext4
.Lodd4:                                 @ fewer rows, or upside down
	mov   r4, #0
	mov   r5, #0
	mov   r6, #0
	mov   r7, #0
	tst   r8, #0x800
	bne   1f
	add   pc, pc, r11, lsl #3
	nop
	ldmia r10, {r4-r7}
	b     .Lrows4
	ldmia r10, {r5-r7}
	b     .Lrows4
	ldmia r10, {r6-r7}
	b     .Lrows4
	ldr   r7, [r10]
	b     .Lrows4
1:	ldr   r9, [sp, #12]
	add   r10, r10, r9
	add   pc, pc, r11, lsl #3
	nop
	ldmia r10, {r4-r7}
	b     2f
	ldmia r10, {r4-r6}
	b     2f
	ldmia r10, {r4-r5}
	b     2f
	ldr   r4, [r10]
	nop
2:	mov   r9, r4
	mov   r4, r7
	mov   r7, r9
	mov   r9, r5
	mov   r5, r6
	mov   r6, r9
	b     .Lrows4
mixed4:
	DOT   r9, 0, 4, 0
	DOT   r9, 1, 4, 2
	DOT   r9, 2, 4, 4
	DOT   r9, 3, 4, 6
	DOT   r9, 4, 4, 8
	DOT   r9, 5, 4, 10
	DOT   r9, 6, 4, 12
	DOT   r9, 7, 4, 14
	bx    r10
mixed4Back:
	DOT   r9, 0, 4, 14
	DOT   r9, 1, 4, 12
	DOT   r9, 2, 4, 10
	DOT   r9, 3, 4, 8
	DOT   r9, 4, 4, 6
	DOT   r9, 5, 4, 4
	DOT   r9, 6, 4, 2
	DOT   r9, 7, 4, 0
	bx    r10
	.ltorg
	.size svpRun4, .-svpRun4

@ eight dots of 256 colours, r4 and r5; then \step on
	.macro ROW8 a, b, back, step
	orrs  r8, \a, \b
	beq   3f
	sub   r8, \a, lr
	bic   r8, r8, \a
	sub   r9, \b, lr
	bic   r9, r9, \b
	orr   r8, r8, r9
	tst   r8, lr, lsl #7
	bne   2f
	.if \back
	DOTS  \a, 0, 8, 14, -2
	DOTS  \b, 0, 8, 6, -2
	.else
	DOTS  \a, 0, 8, 0, 2
	DOTS  \b, 0, 8, 8, 2
	.endif
3:	add   r0, r0, #\step
	.subsection 1
2:
	.if \back
	DOT   \a, 0, 8, 14
	DOT   \a, 1, 8, 12
	DOT   \a, 2, 8, 10
	DOT   \a, 3, 8, 8
	DOT   \b, 0, 8, 6
	DOT   \b, 1, 8, 4
	DOT   \b, 2, 8, 2
	DOT   \b, 3, 8, 0
	.else
	DOT   \a, 0, 8, 0
	DOT   \a, 1, 8, 2
	DOT   \a, 2, 8, 4
	DOT   \a, 3, 8, 6
	DOT   \b, 0, 8, 8
	DOT   \b, 1, 8, 10
	DOT   \b, 2, 8, 12
	DOT   \b, 3, 8, 14
	.endif
	b     3b
	.previous
	.endm

@ void svpRun8(const SvPaintRun *): tiles of 256 colours
@ r0 to, r1 map, r2 tiles, r3 the tile's colours, r4 r5 a row, r6 the rows, r7 how many, r8-r11 dots, r12 0x1FE, lr 0x01010101
@ sp: 0 a tile without a dot, 4 the map's end, 8 rows, 12 to a mirrored tile's rows, 16 colours, 20 0xF000 when the map
@ chooses among sixteen times 256, 24 the entry, 28 0x1FE, 32 0x01010101, 40 the rows
	.section .text.svpRun8, "ax", %progbits
	.align 5
	.global svpRun8
	.type svpRun8, %function
svpRun8:
	push  {r4-r11, lr}
	sub   sp, sp, #76
	ldmia r0, {r0-r7}               @ to, map, tiles, pal, count, rows, turn, ext
	add   r4, r1, r4, lsl #1
	mvn   r8, #0                   @ (no entry of a map)
	str   r8, [sp]
	str   r4, [sp, #4]
	str   r5, [sp, #8]
	str   r6, [sp, #12]
	str   r3, [sp, #16]
	str   r7, [sp, #20]
	ldr   r12, =0x1FE
	ldr   lr, =0x01010101
	str   r12, [sp, #28]
	str   lr, [sp, #32]
.Ltile8:
	ldrh  r8, [r1], #2
	ldr   r9, [sp]
	ldr   r7, [sp, #8]
	cmp   r9, r8
	beq   .Lnext8
	mov   r10, r8, lsl #22
	str   r8, [sp, #24]
	add   r10, r2, r10, lsr #16
	cmp   r7, #4
	bne   .Lfew8
	tst   r8, #0x800
	bne   .Lover8
	ldmia r10, {r4-r11}
	orr   r3, r4, r5
	orr   r3, r3, r6
	orr   r3, r3, r7
	orr   r3, r3, r8
	orr   r3, r3, r9
	orr   r3, r3, r10
	orrs  r3, r3, r11
	add   r12, sp, #40
	beq   .Lnone8
	stmia r12, {r4-r11}
.Lrows8:
	ldr   r8, [sp, #24]
	ldr   r9, [sp, #20]
	ldr   r3, [sp, #16]
	ldr   r7, [sp, #8]
	and   r9, r9, r8
	add   r3, r3, r9, lsr #3
	ldr   r12, [sp, #28]
	add   r6, sp, #40
	tst   r8, #0x400
	bne   .Lback8
1:	ldmia r6!, {r4, r5}
	ROW8  r4, r5, 0, LINE
	subs  r7, r7, #1
	bne   1b
.Lend8:
	ldr   r7, [sp, #8]
	sub   r0, r0, r7, lsl #9
	sub   r0, r0, r7, lsl #5
.Lnext8:
	ldr   r9, [sp, #4]
	add   r0, r0, #16
	cmp   r1, r9
	blo   .Ltile8
	add   sp, sp, #76
	pop   {r4-r11, pc}
.Lback8:
1:	ldmia r6!, {r4, r5}
	ROW8  r4, r5, 1, LINE
	subs  r7, r7, #1
	bne   1b
	b     .Lend8
.Lnone8:
	ldr   r8, [sp, #24]
	ldr   r12, [sp, #28]
	str   r8, [sp]
	b     .Lnext8
.Lover8:                                @ upside down
	ldr   r9, [sp, #12]
	add   r10, r10, r9
	ldmia r10, {r4-r11}
	orr   r3, r4, r5
	orr   r3, r3, r6
	orr   r3, r3, r7
	orr   r3, r3, r8
	orr   r3, r3, r9
	orr   r3, r3, r10
	orrs  r3, r3, r11
	beq   .Lnone8
	strd  r10, [sp, #40]
	strd  r8, [sp, #48]
	strd  r6, [sp, #56]
	strd  r4, [sp, #64]
	b     .Lrows8
.Lfew8:                                 @ fewer than four rows
	tst   r8, #0x800
	mov   r9, #8
	ldrne r11, [sp, #12]
	addne r10, r10, r11
	addne r10, r10, r7, lsl #3
	subne r10, r10, #8
	rsbne r9, r9, #0
	add   r6, sp, #40
	mov   r11, #0
1:	ldrd  r4, [r10], r9
	orr   r11, r11, r4
	orr   r11, r11, r5
	strd  r4, [r6], #8
	subs  r7, r7, #1
	bne   1b
	cmp   r11, #0
	beq   .Lnone8
	b     .Lrows8
	.ltorg
	.size svpRun8, .-svpRun8

@ void svpRow8(uint16_t *to, const void *from, const uint16_t *pal, uint32_t dots): dots of 256 colours as they lie there, 16 at a time
	.section .text.svpRow8, "ax", %progbits
	.align 5
	.global svpRow8
	.type svpRow8, %function
svpRow8:
	push  {r4-r11, lr}
	ldr   r12, =0x1FE
	ldr   lr, =0x01010101
	add   r3, r3, #15
	bic   r3, r3, #15
	mov   r3, r3, lsr #3            @ in eights
	push  {r3}
	mov   r3, r2
	mov   r2, r1
1:	ldmia r2!, {r4-r7}
4:	ROW8  r4, r5, 0, 16
	ldr   r8, [sp]
	mov   r4, r6
	mov   r5, r7
	subs  r8, r8, #1
	str   r8, [sp]
	tst   r8, #1
	bne   4b
	cmp   r8, #0
	bne   1b
	add   sp, sp, #4
	pop   {r4-r11, pc}
	.ltorg
	.size svpRow8, .-svpRow8

@ void svpRow16(uint16_t *to, const uint16_t *from, uint32_t dots): colours as they lie there, those with bit 15; dots: a multiple of 8, from on a word
	.section .text.svpRow16, "ax", %progbits
	.align 5
	.global svpRow16
	.type svpRow16, %function
svpRow16:
	push  {r4-r11, lr}
	mov   lr, #0x80000000
	orr   lr, lr, #0x8000
	tst   r0, #2
	bne   4f
1:	ldmia r1!, {r4-r7}
	and   r8, r4, r5
	and   r8, r8, r6
	and   r8, r8, r7
	and   r8, r8, lr
	cmp   r8, lr
	bne   3f
	stmia r0!, {r4-r7}
2:	subs  r2, r2, #8
	bgt   1b
	pop   {r4-r11, pc}
4:	ldmia r1!, {r4-r7}
3:	orr   r8, r4, r5                @ not all of them
	orr   r8, r8, r6
	orr   r8, r8, r7
	tst   r8, lr
	add   r0, r0, #16
	beq   5f
	.irp  r, 4, 5, 6, 7
	tst   r\r, #0x8000
	strhne r\r, [r0, #((\r - 4) * 4 - 16)]
	movs  r8, r\r, lsr #16
	tst   r8, #0x8000
	strhne r8, [r0, #((\r - 4) * 4 - 14)]
	.endr
5:	subs  r2, r2, #8
	pople {r4-r11, pc}
	tst   r0, #2
	bne   4b
	b     1b
	.size svpRow16, .-svpRow16

@ void svpFill(uint16_t *to, uint32_t twoDots, uint32_t lines): lines of 256 dots
	.section .text.svpFill, "ax", %progbits
	.align 5
	.global svpFill
	.type svpFill, %function
svpFill:
	push  {r4-r9, lr}
	mov   r3, r1
	mov   r4, r1
	mov   r5, r1
	mov   r6, r1
	mov   r7, r1
	mov   r8, r1
	mov   r9, r1
1:	mov   r12, #4
2:	stmia r0!, {r1, r3-r9}
	stmia r0!, {r1, r3-r9}
	stmia r0!, {r1, r3-r9}
	stmia r0!, {r1, r3-r9}
	subs  r12, r12, #1
	bne   2b
	add   r0, r0, #(LINE - 512)
	subs  r2, r2, #1
	bne   1b
	pop   {r4-r9, pc}
	.size svpFill, .-svpFill

@ void svpOut(uint16_t *out, const uint16_t *band, uint32_t lines): the finished lines to their place, bit 15 set
	.section .text.svpOut, "ax", %progbits
	.align 5
	.global svpOut
	.type svpOut, %function
svpOut:
	push  {r4-r11, lr}
	mov   lr, #0x80000000
	orr   lr, lr, #0x8000
1:	mov   r12, #16
2:	ldmia r1!, {r4-r11}
	orr   r4, r4, lr
	orr   r5, r5, lr
	orr   r6, r6, lr
	orr   r7, r7, lr
	orr   r8, r8, lr
	orr   r9, r9, lr
	orr   r10, r10, lr
	orr   r11, r11, lr
	stmia r0!, {r4-r11}
	subs  r12, r12, #1
	bne   2b
	add   r1, r1, #(LINE - 512)
	subs  r2, r2, #1
	bne   1b
	pop   {r4-r11, pc}
	.size svpOut, .-svpOut

@ void svpMap(uint16_t *to, const volatile void *from, uint32_t words): a row of a map out of video memory
	.section .text.svpMap, "ax", %progbits
	.align 2
	.global svpMap
	.type svpMap, %function
svpMap:
	push  {r4-r9, lr}
1:	subs  r2, r2, #8
	ldmiahs r1!, {r3-r9, r12}
	stmiahs r0!, {r3-r9, r12}
	bhi   1b
	popeq {r4-r9, pc}
	tst   r2, #4
	ldmiane r1!, {r3-r5, r12}
	stmiane r0!, {r3-r5, r12}
	tst   r2, #2
	ldmiane r1!, {r3, r12}
	stmiane r0!, {r3, r12}
	tst   r2, #1
	ldrne r3, [r1]
	strne r3, [r0]
	pop   {r4-r9, pc}
	.size svpMap, .-svpMap

@ void svpMix(uint16_t *to, uint16_t *over, uint32_t words, const SvPaintShare *s, uint32_t mark, uint32_t always): the dots of "over" (bit 15)
@ in shares of sixteen with those below that carry bit 15 (always: with all), over the others as they are; "over" is empty afterwards. The
@ three parts of a colour lie ten bits apart in one word (green in the upper half): one multiplication for all of them.
	.section .text.svpMix, "ax", %progbits
	.align 5
	.global svpMix
	.type svpMix, %function
	.macro MIX half
	ldrh  r8, [r0, #(\half * 2)]
	.if \half
	mov   r7, r6, lsr #16
	orr   r7, r7, r7, lsl #16
	.else
	mov   r7, r6, lsl #16
	orr   r7, r7, r7, lsr #16
	.endif
	and   r7, r7, lr
	orr   r9, r8, r11
	tst   r9, #0x8000
	beq   5f
	orr   r8, r8, r8, lsl #16
	and   r8, r8, lr
	mla   r9, r7, r3, r4
	mla   r7, r8, r12, r9
	ands  r9, r7, r5
	subne r9, r9, r9, lsr #5
	orrne r7, r7, r9
	and   r7, lr, r7, lsr #4
5:	orr   r7, r7, r7, lsr #16
	orr   r7, r7, r10
	strh  r7, [r0, #(\half * 2)]
	.endm
svpMix:
	push  {r4-r11, lr}
	add   r10, sp, #36
	ldmia r10, {r10, r11}           @ mark, always: for both dots of a word
	orr   r10, r10, r10, lsl #16
	orr   r11, r11, r11, lsl #16
	ldmia r3, {r3, r4, r5}          @ above, below, add
	mov   r12, r4
	mov   r4, r5
	cmp   r3, #16
	cmpeq r12, #0
	beq   7f
	ldr   lr, =0x03E07C1F
	ldr   r5, =0x40080200
1:	ldr   r6, [r1], #4
	cmp   r6, #0
	beq   4f
	ldr   r8, [r0]
	mov   r9, #0
	str   r9, [r1, #-4]
	orr   r9, r8, r11
	ands  r9, r9, r6
	bpl   6f
	tst   r9, #0x8000
	beq   6f
	and   r7, lr, r6                @ both dots are mixed: red and blue of the first with the second's green, then the others
	mla   r7, r3, r7, r4
	and   r9, lr, r8
	mla   r7, r12, r9, r7
	and   r6, lr, r6, ror #16
	ands  r9, r7, r5
	subne r9, r9, r9, lsr #5
	orrne r7, r7, r9
	mla   r6, r3, r6, r4
	and   r8, lr, r8, ror #16
	and   r7, lr, r7, lsr #4
	mla   r6, r12, r8, r6
	orr   r7, r7, r10
	ands  r9, r6, r5
	subne r9, r9, r9, lsr #5
	orrne r6, r6, r9
	and   r6, lr, r6, lsr #4
	orr   r7, r7, r6, ror #16
	str   r7, [r0], #4
	subs  r2, r2, #1
	bne   1b
	pop   {r4-r11, pc}
6:	tst   r6, #0x8000
	beq   2f
	MIX   0
2:	tst   r6, #0x80000000
	beq   4f
	MIX   1
4:	add   r0, r0, #4
	subs  r2, r2, #1
	bne   1b
	pop   {r4-r11, pc}
7:	ldr   r5, =0x7FFF7FFF           @ nothing of what is below: laid over as they are
	mov   r9, #0
1:	ldr   r6, [r1], #4
	cmp   r6, #0
	beq   4f
	str   r9, [r1, #-4]
	and   r7, r5, r6
	orr   r7, r7, r10
	tst   r6, #0x8000
	beq   2f
	tst   r6, #0x80000000
	strne r7, [r0]
	strheq r7, [r0]
4:	add   r0, r0, #4
	subs  r2, r2, #1
	bne   1b
	pop   {r4-r11, pc}
2:	mov   r7, r7, lsr #16
	strh  r7, [r0, #2]
	b     4b
	.ltorg
	.size svpMix, .-svpMix

@ void svpTurn(const SvPaintTurn *): dots to .. end - 1 of a turned layer of tiles, and up to one more; tile by tile.
@ r0 to, r1 where in the tile: across in the lower half, down in the upper one, 1/256 dots; r2 its step, r3 the bits that say it is out,
@ r4 the bits that choose the dot, r5 those turned round, r6 which word r7 is, r8 the tile, r9 its colours, r10 255, r11 r12 the dot, lr end
@ sp: 0 the table, 4 where the tile began, 8 X, 12 Y there
	.section .text.svpTurn, "ax", %progbits
	.align 5
	.global svpTurn
	.type svpTurn, %function
	.macro TURN o
	eor   r11, r1, r5
	and   r11, r11, r4
	orr   r11, r11, r11, lsl #13    @ row and dot side by side from bit 21 on
	cmp   r6, r11, lsr #23
	movne r6, r11, lsr #23
	ldrne r7, [r8, r6, lsl #2]
	mov   r11, r11, lsr #18
	ands  r12, r10, r7, ror r11
	ldrne r12, [r9, r12, lsl #1]    @ (a word from an odd half: turned round, its lower half is the colour)
	add   r1, r1, r2
	strhne r12, [r0, #(\o * 2)]
	tst   r1, r3
	bne   .Lgone\o
	.endm
svpTurn:
	push  {r4-r11, lr}
	sub   sp, sp, #20
	ldmia r0, {r1, r2, r4-r7}       @ to, end, X, Y, pa, pc
	str   r0, [sp]
	mov   r0, r1
	mov   lr, r2
	str   r4, [sp, #8]
	str   r5, [sp, #12]
	add   r2, r6, r7, lsl #16
	ldr   r3, =0xF800F800
	ldr   r4, =0x07000700
	mov   r10, #255
.Lturn:
	ldr   r12, [sp]
	ldrd  r6, [sp, #8]              @ X, Y
	str   r0, [sp, #4]
	ldr   r5, [r12, #24]            @ beyond the layer
	orr   r8, r6, r7
	tst   r8, r5
	bne   .Lbeyond
	ldr   r5, [r12, #28]            @ within it
	ldr   r9, [r12, #32]            @ how far a row of the map is
	and   r11, r5, r6, lsr #11
	and   r5, r5, r7, lsr #11
	orr   r11, r11, r5, lsl r9
	ldr   r9, [r12, #36]            @ the map
	ldr   r5, [r12, #40]            @ entries of two bytes
	mov   r1, r6, lsl #21
	cmp   r5, #0
	ldrbeq r5, [r9, r11]
	addne r11, r11, r11
	ldrhne r5, [r9, r11]
	mov   r1, r1, lsr #21
	mov   r7, r7, lsl #21
	orr   r1, r1, r7, lsr #5
	add   r12, r12, #44
	ldmia r12, {r8, r9, r12}        @ tiles, colours, 0xF000 when the entry chooses among sixteen times 256
	mov   r11, r5, lsl #22
	add   r8, r8, r11, lsr #16
	and   r12, r12, r5
	add   r9, r9, r12, lsr #3
	and   r11, r5, #0x400
	and   r5, r5, #0x800
	orr   r5, r11, r5, lsl #15
	orr   r5, r5, r5, lsr #1
	orr   r5, r5, r5, lsr #1
	mvn   r6, #0
1:	TURN  0
	TURN  1
	add   r0, r0, #4
	cmp   r0, lr
	blo   1b
	b     .Lturned
.Lgone1:
	add   r0, r0, #2
.Lgone0:
	add   r0, r0, #2
	cmp   r0, lr
	bhs   .Lturned
	ldr   r12, [sp]
	ldr   r5, [sp, #4]
	ldrd  r6, [sp, #8]
	ldrd  r8, [r12, #16]            @ pa, pc
	sub   r5, r0, r5
	mov   r5, r5, asr #1
	mla   r6, r5, r8, r6
	mla   r7, r5, r9, r7
	strd  r6, [sp, #8]
	b     .Lturn
.Lbeyond:
	ldrd  r8, [r12, #16]
1:	add   r0, r0, #2
	cmp   r0, lr
	bhs   .Lturned
	add   r6, r6, r8
	add   r7, r7, r9
	orr   r11, r6, r7
	tst   r11, r5
	bne   1b
	strd  r6, [sp, #8]
	b     .Lturn
.Lturned:
	add   sp, sp, #20
	pop   {r4-r11, pc}
	.ltorg
	.size svpTurn, .-svpTurn

@ void svpFade(uint16_t *line, uint32_t words, const SvPaintShare *s): the dots with bit 15 in their share, and what is added; no other is looked at.
@ Red and blue of the first dot of a word with the second's green, and the others, as in svpMix
	.section .text.svpFade, "ax", %progbits
	.align 5
	.global svpFade
	.type svpFade, %function
svpFade:
	push  {r4-r9, lr}
	ldr   r3, [r2, #8]
	ldr   r2, [r2]
	ldr   lr, =0x03E07C1F
	mov   r8, #0                    @ r8 the word before, r9 what became of it
	mov   r9, #0
1:	ldr   r5, [r0], #4
	cmp   r5, r8
	beq   3f
	tst   r5, #0x8000
	tsteq r5, #0x80000000
	beq   4f
	mov   r8, r5
	and   r6, lr, r5
	mla   r6, r2, r6, r3
	and   r7, lr, r5, ror #16
	mla   r7, r2, r7, r3
	and   r6, lr, r6, lsr #4
	and   r7, lr, r7, lsr #4
	orr   r9, r6, r7, ror #16
	tst   r5, #0x8000               @ only one of the two?
	beq   5f
	tst   r5, #0x80000000
	beq   6f
3:	str   r9, [r0, #-4]
4:	subs  r1, r1, #1
	bne   1b
	pop   {r4-r9, pc}
5:	mov   r9, r9, lsr #16           @ the second one
	mov   r9, r9, lsl #16
	mov   r5, r5, lsl #16
	orr   r9, r9, r5, lsr #16
	b     3b
6:	mov   r9, r9, lsl #16           @ the first one
	mov   r9, r9, lsr #16
	mov   r5, r5, lsr #16
	orr   r9, r9, r5, lsl #16
	b     3b
	.ltorg
	.size svpFade, .-svpFade
