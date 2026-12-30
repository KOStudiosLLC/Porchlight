@ Stage 1 stand-in guest: the HGI1 header (homeGuestAbi.h, ABI 2.0) and the
@ IRQ entry. The rest is standin.c.
	.syntax unified
	.arm

	.section .hgiheader, "ax"
	.align 2
	.global hgiHeader
hgiHeader:
	.word 0x31494748          @ 'HGI1'
	.hword 2                  @ abiMajor
	.hword 0                  @ abiMinor
	.word 64                  @ headerBytes
	.word 0                   @ imageBytes  (sealed by tools/hgi_seal.py)
	.word 0                   @ imageCrc32  (sealed)
	.word standinMain         @ entry (ARM)
	.word standinIrq          @ irqEntry (ARM)
	.word 0x30000             @ lentHiBytes: two frames at HGA_LENT_HI_BASE
	.word 0                   @ minHeapBytes
	.word 0                   @ flags
	.space 24, 0

@ The IRQ entry, called exactly as the BIOS calls [DTCM+3FFCh] (via the
@ supervisor's tail dispatcher): IRQ mode, lr = the BIOS return, r0-r3/r12
@ free. Only VBlank is ours.
	.text
	.align 2
	.global standinIrq
	.type standinIrq, %function
standinIrq:
	mov   r0, #0x04000000
	mov   r1, #1
	str   r1, [r0, #0x214]        @ acknowledge VBlank
	bx    lr
	.size standinIrq, .-standinIrq
