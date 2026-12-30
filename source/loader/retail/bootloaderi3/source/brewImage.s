/* The part that stays in memory (../resident), built before this. */
	.section .rodata.brewImage, "a", %progbits
	.balign 4
	.global brewImage, brewImageEnd
brewImage:
	.incbin "../resident/brew.bin"
	.balign 4
brewImageEnd:

@ The second processor's interrupts, in fast memory of this console that a program with the oldest library does not know (main.brew.c
@ quick7). An interrupt a display line is common in emulators, and their two processors meet in it: this one, held up in slow memory by
@ the resident part's entry (homekeeper/source7/k7_start.s, the same question), came too late and lost the line. What that entry has no
@ interest in goes to the program from here; for all else it is as if the BIOS had come to it. Runs wherever it is copied to.
	.section .rodata.brewQuick7, "a"
	.arm
	.balign 4
	.global brewQuick7, brewQuick7To, brewQuick7End
brewQuick7:
	mov   r3, #0x04000000
	add   r3, r3, #0x210
	ldmia r3, {r1, r2, r3, r12}     @ IE, IF, IE2, IF2
	and   r1, r1, r2
	and   r2, r3, r12
	tst   r1, #0x00010000           @ the other processor's call
	tsteq r1, #1                    @ the vertical blank
	tsteq r2, #0x40                 @ the power chip
	ldreq r3, brewQuick7To
	ldreq pc, [r3]
	ldr   pc, brewQuick7To + 4
brewQuick7To:
	.word 0, 0                      @ the place of the program's own handler (KprHeader.handler); the entry
brewQuick7End:
