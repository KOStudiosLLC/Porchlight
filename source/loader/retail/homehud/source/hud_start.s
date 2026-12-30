@ The level pill over a running game: image header (home_hud.h HsvHudImage), the ARM9's entry, two cache primitives.
	.syntax unified
	.arm
	.section .hudheader, "ax"
	.align 2
	.global hudHeader
hudHeader:
	.word 0x4C495048                 @ 'HPIL' HSV_HUD_MAGIC
	.word 5                          @ HSV_HUD_VERSION
	.word __hud_image_end - hudHeader
	.word __hud_bss_start
	.word __hud_bss_end
	.word hsvHudEntry
	.word hsvHud7
	.word 0                          @ check: tools/home-hud/seal.py
	.word hsvWatch, hsvWatchAbort, hsvTop      @ the top screen's picture (sv_watch.h)
	.word 0                          @ the file's bytes: tools/home-hud/seal.py

@ ---------------------------------------------------------------------------
@ void hsvHudEntry(void): hsvHud(the interrupt stack)
@ From ce9's stub inside a game's interrupt while the level pill is up. The
@ game's interrupt stack may be a kilobyte in all: ours is used.
@ ---------------------------------------------------------------------------
	.section .text.hsvHudEntry, "ax"
	.align 2
	.global hsvHudEntry
	.type hsvHudEntry, %function
hsvHudEntry:
	mov   r12, sp
	mov   r0, sp
	ldr   sp, =hsvHudStack + 1536
	stmfd sp!, {r12, lr}
	bl    hsvHud
	ldmfd sp!, {r12, lr}
	mov   sp, r12
	bx    lr
	.ltorg

@ void hsvDcInvalidateLine(const void *p): drop the line (ARM7-written data).
	.section .text.hsvDcInvalidateLine, "ax"
	.align 2
	.global hsvDcInvalidateLine
	.type hsvDcInvalidateLine, %function
hsvDcInvalidateLine:
	bic   r0, r0, #31
	mcr   p15, 0, r0, c7, c6, 1
	bx    lr

@ void hsvDcCleanLine(const void *p): write the line back (ARM9-written data).
	.section .text.hsvDcCleanLine, "ax"
	.align 2
	.global hsvDcCleanLine
	.type hsvDcCleanLine, %function
hsvDcCleanLine:
	bic   r0, r0, #31
	mcr   p15, 0, r0, c7, c10, 1
	mov   r0, #0
	mcr   p15, 0, r0, c7, c10, 4
	bx    lr
