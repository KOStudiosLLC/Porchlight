@ The hardware session's stand-in: the HGI1 header (homeGuestAbi.h, ABI 2.5)
@ and the interrupt entry. The rest is hwstandin.c.
	.syntax unified
	.arm

	.section .hgiheader, "ax"
	.align 2
	.global hgiHeader
hgiHeader:
	.word 0x31494748          @ 'HGI1'
	.hword 2                  @ abiMajor
#if HWSTANDIN_KEEP
	.hword 7                  @ abiMinor
#else
	.hword 5                  @ abiMinor
#endif
	.word 64                  @ headerBytes
	.word 0                   @ imageBytes  (sealed by tools/hgi_seal.py)
	.word 0                   @ imageCrc32  (sealed)
	.word hwstandinMain       @ entry (ARM)
	.word hwstandinIrq        @ irqEntry (ARM)
#if HWSTANDIN_KEEP
	.word 0x19000             @ lentHiBytes: its counts, and 96 KiB for the photo's rows
#else
	.word 0x1000              @ lentHiBytes: its counts at HGA_LENT_HI_BASE
#endif
	.word 0                   @ minHeapBytes
#if HWSTANDIN_SLEEP
	.word 0x18                @ flags: HGA_GUEST_F_HARDWARE | HGA_GUEST_F_LID_SLEEP
#else
	.word 8                   @ flags: HGA_GUEST_F_HARDWARE
#endif
#if HWSTANDIN_KEEP
	.space 8, 0               @ heapBudgetBytes, firstFrame
	.word hwstandinKeep - hgiHeader   @ keep: its HomeGuestKeep (section 6d)
	.space 12, 0
#else
	.space 24, 0
#endif

@ The interrupt entry, called exactly as the BIOS calls [DTCM+3FFCh] (through
@ the supervisor's tail dispatcher): IRQ mode, lr = the BIOS return, r0-r3 and
@ r12 free. Only the vertical blank is ours.
	.text
	.align 2
	.global hwstandinIrq
	.type hwstandinIrq, %function
hwstandinIrq:
	push  {r4, lr}
	bl    hwstandinVblank
	pop   {r4, lr}
	mov   r0, #0x04000000
	mov   r1, #1
	str   r1, [r0, #0x214]        @ acknowledge the vertical blank
	bx    lr
	.size hwstandinIrq, .-hwstandinIrq
