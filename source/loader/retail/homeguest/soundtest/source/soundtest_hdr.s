@ The sound route's test program: the HGI1 header (homeGuestAbi.h), the place
@ of its music, and the interrupt entry. The rest is soundtest.c.
	.syntax unified
	.arm

	.section .hgiheader, "ax"
	.align 2
	.global hgiHeader
	.global soundtestMusicAt
hgiHeader:
	.word 0x31494748          @ 'HGI1'
	.hword 2                  @ abiMajor
	.hword 4                  @ abiMinor
	.word 64                  @ headerBytes
	.word 0                   @ imageBytes  (sealed by tools/soundtest_pack.py)
	.word 0                   @ imageCrc32  (sealed)
	.word soundtestMain       @ entry (ARM)
	.word soundtestIrq        @ irqEntry (ARM)
	.word 0x30000             @ lentHiBytes: one frame and the counts at HGA_LENT_HI_BASE
	.word 0                   @ minHeapBytes
	.word 4                   @ flags: HGA_GUEST_F_MUSIC, the second sound processor
	.space 24, 0
soundtestMusicAt:
	.word __music - hgiHeader @ offset 64: where the music starts in the image

@ The interrupt entry, called exactly as the BIOS calls [DTCM+3FFCh] (through
@ the supervisor's tail dispatcher): IRQ mode, lr = the BIOS return, r0-r3 and
@ r12 free. Only the vertical blank is ours: the feeder runs here.
	.text
	.align 2
	.global soundtestIrq
	.type soundtestIrq, %function
soundtestIrq:
	push  {r4, lr}
	bl    soundtestVblank
	pop   {r4, lr}
	mov   r0, #0x04000000
	mov   r1, #1
	str   r1, [r0, #0x214]        @ acknowledge the vertical blank
	bx    lr
	.size soundtestIrq, .-soundtestIrq
