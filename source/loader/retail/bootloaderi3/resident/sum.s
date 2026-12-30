@ sum.s - the sum of a page that was read from the card (home_keeper.h KprFiled): once in the resident part, for the first processor, and once in the card's
@ driver (../dldi/noted.c), which lies in the second one's own memory.
@ u64 brewSum(u32 start, u32 end, u64 sum): of whole multiples of 32 bytes. Two halves that take turns: each
@ word goes into one of them together with the other as the last word left it. So what differs in one word stays in one half for good, unless the two
@ words after it take it back out in just one way. (One half alone: bit 31 of a word goes out again with bit 16 of the next.) home_brew.h brewSumEnd
@ makes one word of the two.
	.arm
	.section .text.brewSum, "ax"
	.balign 4
	.global brewSum
	.type brewSum, %function
brewSum:
	stmfd sp!, {r4-r11, lr}
	mov   r11, r3
	ldr   lr, =0xFB15
	.macro WORD w, one, two
	eor   \w, \w, \two, ror #15
	mul   r12, \w, lr
	add   \one, r12, \one, ror #5
	.endm
1:	ldmia r0!, {r3-r10}
	WORD  r3, r2, r11
	WORD  r4, r11, r2
	WORD  r5, r2, r11
	WORD  r6, r11, r2
	WORD  r7, r2, r11
	WORD  r8, r11, r2
	WORD  r9, r2, r11
	WORD  r10, r11, r2
	cmp   r0, r1
	blo   1b
	mov   r0, r2
	mov   r1, r11
	ldmfd sp!, {r4-r11, lr}
	bx    lr
	.pool
	.end
