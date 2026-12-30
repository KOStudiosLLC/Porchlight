@ The keeper's first-processor part (home_keeper.h): header, the entry at the
@ BIOS's interrupt pointer, its own stack, and the page loops.
	.syntax unified
	.arm

	.section .kprheader, "ax"
	.global kprHeader
kprHeader:
	.word 0x3952504B                @ KPR_MAGIC9
	.word __kpr_image_end - kprHeader
	.word __kpr_bss_start
	.word __kpr_bss_end
	.word kpr9Install
	.word 0, 0, 0                   @ KprHeader.arena: the loader's
	.word homeVectorGame
	.word homeGuestIpcPre9
	.global kprOther
kprOther:
	.word 0                         @ KprHeader.other, below, vector: homebrew's loader
	.global kprBelow, kprVector
kprBelow:
	.word 0
kprVector:
	.word 0
	.word kprFile                   @ KprHeader.card, poll
	.word kprPoll
	.word kprLinesReady             @ KprHeader.lines, page
	.word linesPage
	.global kprFiled
kprFiled:
	.word 0                         @ KprHeader.filed: homebrew's loader
	.word kprWaits                  @ KprHeader.waits

@ The BIOS leaves every interrupt through the pointer at [DTCM+0x3FFC];
@ homeVectorInstall (homeGuestHook.c) puts this stub there and keeps the
@ program's own handler in homeVectorGame. The same stub as the card engine's of
@ a DS-mode game (card_engine_header.s), on the keeper's own link page.
	.section .text.homeVector, "ax"
	.balign 32
	.global homeVector
	.type homeVector, %function
	.global homeVectorGame
homeVector:
	ldr   r12, homeVectorLink
	mcr   p15, 0, r12, c7, c6, 1    @ written by the other processor: never the cached copy
	ldr   r12, [r12, #12]           @ HsvLinkA7.phase
	cmp   r12, #1                   @ HSV_A7_REQUEST
	ldrne pc, homeVectorGame
	stmfd sp!, {r0-r3, lr}
	add   r0, sp, #20               @ the BIOS's own six words: r0-r3, r12, lr
	mov   r1, sp                    @ on the keeper's own stack from here on: the program's may be small, with memory of
	ldr   sp, =__kpr_stack_top      @ its own right below (seen: 160 bytes, and the main program's variables)
	stmfd sp!, {r1, lr}
	bl    homeGuestIpcPre9          @ holds the machine for the whole visit
	ldmfd sp!, {r1, lr}
	mov   sp, r1
	ldmfd sp!, {r0-r3, lr}
	ldr   pc, homeVectorGame        @ the interrupt itself is the program's, as it was
homeVectorGame:
	.word 0
homeVectorLink:
	.word 0x02F7A000                @ KPR_LINK
	.pool

@ What the watch of the second engine's registers (sv_watch.h) puts into the exception pointer: to its handler, and to the program's own
@ for every other exception.
	.section .data.kprWatchEntry, "aw"
	.balign 8
	.global kprWatchEntry
kprWatchEntry:
	.word 0xE51FF004                @ ldr pc, [pc, #-4]
	.word 0

@ u32 kprSame(const void *page): 1 if the page's 4096 bytes are one word
@ repeated (its first).
	.section .text.kprSame, "ax"
	.balign 4
	.global kprSame
	.type kprSame, %function
kprSame:
	stmfd sp!, {r4-r10}
	add   r2, r0, #0x1000
	ldr   r1, [r0]
1:	ldmia r0!, {r3-r10}
	cmp   r3, r1
	cmpeq r4, r1
	cmpeq r5, r1
	cmpeq r6, r1
	cmpeq r7, r1
	cmpeq r8, r1
	cmpeq r9, r1
	cmpeq r10, r1
	bne   2f
	cmp   r0, r2
	bne   1b
	mov   r0, #1
	ldmfd sp!, {r4-r10}
	bx    lr
2:	mov   r0, #0
	ldmfd sp!, {r4-r10}
	bx    lr

@ void kprFill(void *page, u32 word): the page's 4096 bytes.
	.section .text.kprFill, "ax"
	.balign 4
	.global kprFill
	.type kprFill, %function
kprFill:
	stmfd sp!, {r4-r9}
	mov   r2, r1
	mov   r3, r1
	mov   r4, r1
	mov   r5, r1
	mov   r6, r1
	mov   r7, r1
	mov   r8, r1
	add   r9, r0, #0x1000
1:	stmia r0!, {r1-r8}
	cmp   r0, r9
	bne   1b
	ldmfd sp!, {r4-r9}
	bx    lr

@ The division of two words, for the compiler: libgcc's own takes 280 bytes of this part, and nothing here divides in a
@ hurry. r0 = r0 / r1, r1 = the rest; r2, r3 are used up. By 0: ends, the answer means nothing.
	.section .text.division, "ax"
	.balign 4
	.global __aeabi_uidiv
	.type __aeabi_uidiv, %function
	.global __aeabi_uidivmod
	.type __aeabi_uidivmod, %function
__aeabi_uidiv:
__aeabi_uidivmod:
	cmp   r0, r1
	movlo r1, r0
	movlo r0, #0
	bxlo  lr
	clz   r2, r0
	clz   r3, r1
	sub   r3, r3, r2             @ how far the divisor can go up
	mov   r2, #0
1:	cmp   r0, r1, lsl r3
	subhs r0, r0, r1, lsl r3
	adc   r2, r2, r2
	subs  r3, r3, #1
	bpl   1b
	mov   r1, r0
	mov   r0, r2
	bx    lr

@ u32 kprSum(const void *start, const void *end, u32 sum): a sum every word's
@ place and value counts in (tests).
	.section .text.kprSum, "ax"
	.balign 4
	.global kprSum
	.type kprSum, %function
kprSum:
	stmfd sp!, {r4-r7}
1:	ldmia r0!, {r3-r6}
	add   r2, r3, r2, ror #1
	add   r2, r4, r2, ror #1
	add   r2, r5, r2, ror #1
	add   r2, r6, r2, ror #1
	cmp   r0, r1
	blo   1b
	mov   r0, r2
	ldmfd sp!, {r4-r7}
	bx    lr
