@ sv_again.s - the write watch's short way (sv_watch.h; sv_lines.c again).
@
@ A store that comes again and again down a picture, one at each line's end, cost the game some 1,300 cycles each time. Nearly all of it went into
@ fetching the code that decodes and notes it, from the memory, anew for each line. The first ones of a picture still go that way. If then all is
@ as it was at such a store (the instruction, the address it goes to, the picture, the engines' switches; a line is being drawn), only the value
@ can be another one: it is stored and noted here. With anything else the handler goes on as ever.
@
@ From hsvWatchAbort (sv_watch_abort.s): the unit is on, r9 = the game's status word, r10 = lr of the abort, r11 -> the console's {control word, saved
@ status, r12, lr of the abort}, r12 -> the game's r0-r11 (hsvWatchSave; at 68 where the handler goes on), sp as it came. r0-r8 are free, and lr.
@ What it costs is mostly lines fetched: eleven of code, two of the table (sv_lines.c Again: all the numbers needed lie there), and the notes'.
@ The store is not counted (HsvWatch.count): that would be one more.
@ (sv_lines.c checks these)
#define W_TOPRUN 60
#define W_IN     68
#define W_RESET  77
#define TOPRUN   8192
#define W_ON     4
#define W_REGION 8
#define W_WORD   12
#define W_KNOWN  80
#define W_HOT    492
#define SAVE     72
#define L_HOT    12
#define L_NOTED  4
#define W_RECENT 76
#define W_COUNT  44
#define FEW      64
#define MANY     256
#define SPLIT    0x80
#define MAIN     0x100
	.arch armv5te
	.arm
	.section .text.hsvAgain, "ax"
	.align 5
	.global hsvAgain
	.type hsvAgain, %function
hsvAgain:
	eor   r0, r10, r10, lsr #2       @ one of four places, by the instruction's address
	ldr   r8, =hsvAgainAt
	and   r0, r0, #6
	add   r8, r8, r0, lsl #5
	ldmia r8!, {r0-r7}               @ lr, instruction, picture, switches, address; where the base, the offset and the value lie
	cmp   r0, r10
	ldreq r0, [r10, #-8]
	cmpeq r0, r1
	bne   slow
	ldr   r5, [r5]
	ldr   r6, [r6]
	ldr   r7, [r7]                   @ r7: the value
	mrs   r0, cpsr
	add   r5, r5, r6
	and   r0, r0, #0x1F
	cmp   r5, r4
	cmpeq r0, #0x17                  @ (an abort, no undefined instruction)
	bne   slow
	mov   r6, #0x04000000
	ldrh  r1, [r6, #6]
	add   r6, r6, #0x300
	ldrh  r0, [r6, #4]
	mov   r5, r7, lsl #16
	cmp   r1, #191                   @ a line is being drawn
	cmpls r0, r3
	bne   slow
	cmp   r5, #0x01000000            @ 1.0 may be of the library's reset (hsvWatchNote)
	beq   slow
	ldmib r8, {r0, r1}               @ where the ARM7 counts the pictures; the watch
	mcr   p15, 0, r0, c7, c6, 1
	ldr   r0, [r0]
	ldrh  r5, [r1, #W_IN]
	cmp   r0, r2
	bne   slow
	cmp   r5, #FEW                   @ at the 65th and the 257th the long way decides what becomes of the watch
	cmpne r5, #MANY
	beq   slow
	add   r8, r8, #12
	ldmia r8, {r0, r2, r6, r8, lr}   @ its note, how many bytes, the region (2 or 3) with SPLIT and MAIN, the region's word, "known" four times
	cmp   r2, #4
	ldreq r9, [r0, #88]
	ldreq r3, [r0]
	ldrneh r9, [r0, #88]
	ldrneh r3, [r0]
	eor   r9, r9, r7
	eor   r3, r3, lr
	orr   r9, r9, r3
	movne r9, r9, lsl #16
	cmp   r9, #0                     @ what stands there already changes nothing
	beq   1f
	tst   r6, #SPLIT                 @ anything else: only if it is known already that this picture has more than one value
	beq   slow
1:	add   r9, r5, #1
	strh  r9, [r1, #W_IN]
	tst   r6, #MAIN                  @ the main engine on top: how long that has been so is counted, as on the long way
	beq   1f
	cmp   r5, #FEW
	ldrlo r9, [r1, #W_TOPRUN]
	addlo r9, r9, #1
	strlo r9, [r1, #W_TOPRUN]
1:	mov   r9, #0
	strb  r9, [r1, #W_RESET]
	tst   r6, #1
	mcreq p15, 0, r9, c6, c2, 0
	mcrne p15, 0, r9, c6, c3, 0
	cmp   r2, #4
	streq r7, [r4]
	streq lr, [r0]
	streq r7, [r0, #88]
	strneh r7, [r4]
	strneh lr, [r0]
	strneh r7, [r0, #88]
	tst   r6, #1
	mcreq p15, 0, r8, c6, c2, 0
	mcrne p15, 0, r8, c6, c3, 0
	ldr   r9, [r11, #4]
	tst   r9, #0x20
	subne r10, r10, #2               @ Thumb: back to (this - 4) = the next instruction
	strne r10, [r11, #12]
	ldmia r12, {r0-r11}              @ and as the handler ends (away)
	ldmfd sp!, {r12, lr}
	mcr   p15, 0, r12, c1, c0, 0
	msr   spsr_cxsf, lr
	ldmfd sp!, {r12, lr}
	subs  pc, lr, #4
slow:
	ldr   r9, [r11, #4]
@ Where the handler goes first when no store has its short way (HsvLines.first). The long way (hsvWatchNote) has much to ask of a store on the way down a
@ picture. Of one in the blank only this is left: what stands there from now on, if the engine is on (it takes nothing otherwise). If a word has changed
@ on the way down not long ago (HsvWatch.recent) there is more to it: then only a store that changes nothing is done here. So is one behind the words
@ that are noted (the brightness). 1.0 in a half word may be of the library's reset: not here. Decoded: str and strh with a number or a register,
@ ARM and Thumb, none that writes its base back.
@
@ And the library's 32-bit copy, a word a round: how many a game sends what it keeps of the page, in every blank. The rest of such a copy is done in one
@ go by the same rules, on the way down a picture too, as long as the words change nothing. A word that cannot be done here goes the long way, as if the
@ exception were its own; the copy's next one comes here again. The game cannot tell: r0, r1, r2 and the flags are as its loop would have them.
@
@ r4 the address, r5 what goes there, r7 the watch, r8 the address within the page, r9 bytes; r6 (the copy): MAY what is noted may change, TOLD sv_lines.c knows
#define MAY  1
#define TOLD 2
	.global hsvFirst
	.type hsvFirst, %function
hsvFirst:
	mrs   r0, cpsr
	mov   r6, #0x04000000
	and   r0, r0, #0x1F
	ldrh  r6, [r6, #6]               @ the line
	cmp   r0, #0x17                  @ an abort
	bne   long
	mov   sp, r12                    @ the watch's own stack ends where what it puts aside begins (homehud.ld)
	add   r7, r12, #SAVE
	tst   r9, #0x20
	bne   thumb
	ldr   r1, [r10, #-8]             @ (whatever its condition: it was met)
	mov   r2, r1, lsl #4
	mov   r2, r2, lsr #24
	cmp   r2, #0x8A
	beq   list
	mov   r0, r1, lsr #16
	mov   r3, r1, lsr #12
	and   r0, r0, #15
	and   r3, r3, #15
	cmp   r0, #12
	cmpls r3, #12
	bhi   long
	ldr   r4, [r12, r0, lsl #2]
	ldr   r5, [r12, r3, lsl #2]
	mov   r9, #4
	cmp   r2, #0x58                  @ str rd, [rb, #]
	beq   word
	mov   r3, r1, lsl #20
	mov   r3, r3, lsr #24
	cmp   r2, #0x78                  @ str rd, [rb, rm]
	cmpeq r3, #0
	beq   register
	mov   r9, #2
	cmp   r2, #0x18                  @ strh rd, [rb, rm]: the library's 16-bit copy
	cmpeq r3, #0x0B
	beq   register
	and   r3, r3, #15
	cmp   r2, #0x1C                  @ strh rd, [rb, #]
	cmpeq r3, #0x0B
	bne   long
	and   r0, r1, #15
	and   r1, r1, #0xF00
	add   r4, r4, r0
	add   r4, r4, r1, lsr #4
	b     one
word:
	mov   r0, r1, lsl #20
	add   r4, r4, r0, lsr #20
	b     one
register:
	and   r0, r1, #15
	cmp   r0, #12
	bhi   long
	ldr   r0, [r12, r0, lsl #2]
	add   r4, r4, r0
	b     one
thumb:
	ldrh  r1, [r10, #-8]
	and   r0, r1, #0x38
	ldr   r4, [r12, r0, lsr #1]
	and   r0, r1, #7
	ldr   r5, [r12, r0, lsl #2]
	mov   r2, r1, lsr #11
	and   r0, r1, #0x7C0
	mov   r9, #2
	cmp   r2, #0x10                  @ strh rd, [rb, #]
	addeq r4, r4, r0, lsr #5
	beq   one
	mov   r9, #4
	cmp   r2, #0x0C                  @ str rd, [rb, #]
	addeq r4, r4, r0, lsr #4
	beq   one
	mov   r2, r1, lsr #9
	cmp   r2, #0x29                  @ strh rd, [rb, rm]
	moveq r9, #2
	cmpne r2, #0x28                  @ str rd, [rb, rm]
	bne   long
	and   r0, r1, #0x1C0
	ldr   r0, [r12, r0, lsr #4]
	add   r4, r4, r0
one:                                 @ straight on, nothing called: what costs here is the code fetched, 32 bytes at a time
	sub   r8, r4, #0x04000000
	sub   r8, r8, #0x1000
	sub   r0, r9, #1
	cmp   r8, #0x1000
	bhs   long
	tst   r4, r0
	bne   long
	cmp   r8, #0x6C                  @ the brightness can be read back and is no line effect: as if in the blank. Is it written on and on (hsvBright)?
	bne   1f
	cmp   r6, #192
	movlo r6, #192
	movhs r8, #0x70                  @ (in the blank nobody asks)
1:	cmp   r6, #192
	ldmhsib r7, {r0, r1, r2}         @ does it stand; the region (2 or 3), its word
	cmphs r0, #1
	bne   long
	mov   r3, #0x04000000
	add   r3, r3, #0x300
	ldrh  r6, [r3, #4]               @ the engines' switches
	ldr   r0, [r7, #W_TOPRUN]        @ the main engine on top: how long that has been so is counted, as on the long way, which looks at it
	ldr   r3, [r7, #W_COUNT]
	tst   r6, #0x8000
	moveq r0, #-1                    @ (none in a row)
	beq   1f
	cmp   r0, #TOPRUN
	bhs   long
1:	add   r0, r0, #1
	add   r3, r3, #1
	str   r0, [r7, #W_TOPRUN]
	str   r3, [r7, #W_COUNT]
	cmp   r8, #0x58                  @ behind the words that are noted (the brightness): nothing to note
	bhs   4f
	cmp   r9, #4
	beq   1f
	mov   r5, r5, lsl #16
	mov   r5, r5, lsr #16
	cmp   r5, #0x100
	beq   long
1:	ldrb  r0, [r7, #W_RECENT]
	tst   r6, #0x200
	beq   asks
	cmp   r0, #0
	bne   asks
2:	ldrb  r0, [r7, #W_HOT]
	cmp   r0, #0
	bne   tell
3:	add   r0, r7, r8
	mov   r3, #1
	orr   r3, r3, r3, lsl #8
	orr   r3, r3, r3, lsl #16
	mov   r6, #0
	strb  r6, [r7, #W_RESET]
	cmp   r9, #4
	streq r3, [r0, #W_KNOWN]
	streq r5, [r0, #W_KNOWN + 88]
	strneh r3, [r0, #W_KNOWN]
	strneh r5, [r0, #W_KNOWN + 88]
4:	mov   r6, #0
	tst   r1, #1
	mcreq p15, 0, r6, c6, c2, 0
	mcrne p15, 0, r6, c6, c3, 0
	cmp   r9, #4
	streq r5, [r4]
	strneh r5, [r4]
	tst   r1, #1
	mcreq p15, 0, r2, c6, c2, 0
	mcrne p15, 0, r2, c6, c3, 0
	cmp   r8, #0x6C
	bne   1f
	mov   r9, r12
	mov   r0, r5
	mov   r1, r11
	bl    hsvBright                  @ (sv_lines.c)
	mov   r12, r9
1:	ldr   r0, [r11, #4]
	tst   r0, #0x20
	subne r10, r10, #2               @ Thumb: back to (this - 4) = the next instruction
	strne r10, [r11, #12]
back:
	orr   sp, r11, #1                @ as the handler ends (away)
	ldmia r12, {r0-r11}
	ldmfd sp!, {r12, lr}
	mcr   p15, 0, r12, c1, c0, 0
	msr   spsr_cxsf, lr
	ldmfd sp!, {r12, lr}
	subs  pc, lr, #4
long:
	orr   sp, r11, #1
	ldr   r9, [r11, #4]
	ldr   pc, [r12, #68]
asks:                                @ only if it changes nothing
	add   r0, r7, r8
	mov   r3, #1
	orr   r3, r3, r3, lsl #8
	orr   r3, r3, r3, lsl #16
	cmp   r9, #4
	ldreq r6, [r0, #W_KNOWN]
	ldreq r0, [r0, #W_KNOWN + 88]
	ldrneh r6, [r0, #W_KNOWN]
	ldrneh r0, [r0, #W_KNOWN + 88]
	movne r3, r3, lsr #16
	cmp   r6, r3
	cmpeq r0, r5
	ldreq r3, [r7, #W_COUNT]
	beq   2b
	b     long
tell:                                @ a line effect is looked after: sv_lines.c hears of each word its routines store too, and of each eighth of the others (does it go on?)
	ldr   r6, =hsvLines
	ldr   r0, [r6, #L_HOT]
	tst   r3, #7
	ldrneb r3, [r0, r8, lsr #1]!
	beq   1f
	cmp   r9, #4
	ldreqb r0, [r0, #1]
	orreq r3, r3, r0
	cmp   r3, #0
	beq   3b
1:	stmfd sp!, {r12, lr}
	mov   r0, r8
	mov   r1, r9
	ldr   r2, [r6, #L_NOTED]
	blx   r2
	ldmfd sp!, {r12, lr}
	ldmib r7, {r0, r1, r2}
	b     3b

list:                                @ stmia r1!, {r2}, and is it that loop? Its jump back says which of the two ways to write it
	ldr   r0, [r10, #-4]
	adr   r1, loop4
	ldr   r3, [r1, #12]
	mov   r2, #4
	cmp   r0, r3
	movne r2, #8
	subne r1, r1, #32
	sub   r0, r10, r2, lsl #2
1:	ldr   r3, [r0], #4
	ldr   r4, [r1], #4
	cmp   r3, r4
	bne   long
	subs  r2, r2, #1
	bne   1b
	ldmib r12, {r4, r5}
	ldr   r0, [r12]                  @ where the next word comes from
	mov   r9, #4
	sub   r8, r4, #0x04000000
	sub   r8, r8, #0x1000
	orr   r1, r0, r4
	cmp   r8, #0x58
	bhs   long
	ldr   r0, [r7, #W_ON]
	tst   r1, #3
	bne   long
	cmp   r0, #1
	bne   long
	mov   r2, #0x04000000
	add   r2, r2, #0x300
	ldrh  r2, [r2, #4]               @ the engines' switches
	ldrb  r1, [r7, #W_RECENT]
	cmp   r6, #192
	mov   r6, #0
	blo   1f
	cmp   r1, #0
	bne   1f
	tst   r2, #0x200
	movne r6, #MAY
1:	ldr   r1, [r7, #W_TOPRUN]        @ (as above)
	ldr   r3, [r7, #W_COUNT]
	tst   r2, #0x8000
	moveq r1, #-1
	beq   1f
	cmp   r1, #TOPRUN
	bhs   long
1:	add   r1, r1, #1
	add   r3, r3, #1
	str   r1, [r7, #W_TOPRUN]
	str   r3, [r7, #W_COUNT]
	bl    open
1:	cmp   r8, #0x58
	bhs   other
	bl    note
	bne   other
	str   r5, [r4], #4
	add   r8, r8, #4
	ldr   r0, [r12, #48]             @ as its own loop asks
	cmp   r4, r0
	bge   2f
	ldr   r0, [r12]                  @ (from the same 4 KB as the word before: what the game may read there, it may read here)
	sub   r1, r0, #4
	eor   r1, r1, r0
	movs  r1, r1, lsr #12
	bne   2f
	ldr   r5, [r0], #4
	str   r0, [r12]
	b     1b
2:	stmib r12, {r4, r5}
	bl    close
	b     back
other:
	stmib r12, {r4, r5}
	bl    close
	b     long

note:                                @ "equal": it stands in the notes. Else nothing has been done. Changes r0-r3
	add   r0, r7, r8
	ldr   r3, =0x01010101
	cmp   r9, #4
	ldreq r1, [r0, #W_KNOWN]
	ldreq r2, [r0, #W_KNOWN + 88]
	ldrneh r1, [r0, #W_KNOWN]
	ldrneh r2, [r0, #W_KNOWN + 88]
	movne r3, r3, lsr #16
	cmp   r1, r3
	cmpeq r2, r5
	beq   1f
	tst   r6, #MAY
	bne   1f
	cmp   r7, #0                     @ ("not equal")
	bx    lr
1:	ldrb  r1, [r7, #W_HOT]           @ a line effect is looked after: sv_lines.c hears of each word its routines store too, and of one in each exception
	cmp   r1, #0
	beq   3f
	ldr   r2, =hsvLines
	tst   r6, #TOLD
	beq   2f
	ldr   r1, [r2, #L_HOT]
	ldrb  r0, [r1, r8, lsr #1]!
	cmp   r9, #4
	ldreqb r1, [r1, #1]
	orreq r0, r0, r1
	cmp   r0, #0
	beq   3f
2:	stmfd sp!, {r12, lr}
	orr   r6, r6, #TOLD
	mov   r0, r8
	mov   r1, r9
	ldr   r2, [r2, #L_NOTED]
	blx   r2
	ldmfd sp!, {r12, lr}
3:	add   r0, r7, r8
	ldr   r3, =0x01010101
	mov   r1, #0
	strb  r1, [r7, #W_RESET]
	cmp   r9, #4
	streq r3, [r0, #W_KNOWN]
	streq r5, [r0, #W_KNOWN + 88]
	strneh r3, [r0, #W_KNOWN]
	strneh r5, [r0, #W_KNOWN + 88]
	cmp   r0, r0
	bx    lr

open:                                @ the region off / on again around a store. Changes r0-r2
	mov   r1, #0
	b     1f
close:
	ldr   r1, [r7, #W_WORD]
1:	ldr   r2, [r7, #W_REGION]        @ 2 or 3
	tst   r2, #1
	mcreq p15, 0, r1, c6, c2, 0
	mcrne p15, 0, r1, c6, c3, 0
	bx    lr
	.word 0xE151000C, 0xBA000000, 0xEA000000, 0xE8B00004, 0xBA000000, 0xEA000000, 0xE8A10004, 0xBAFFFFF7     @ (its conditions as jumps: Mega Man Star Force 2)
loop4:
	.word 0xE151000C, 0xB8B00004, 0xB8A10004, 0xBAFFFFFB     @ cmp r1, r12; ldmltia r0!, {r2}; stmltia r1!, {r2}; blt
	.pool
