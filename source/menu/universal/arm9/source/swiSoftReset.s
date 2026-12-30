@---------------------------------------------------------------------------------
@ Modern-toolchain port: swiSoftReset() is gone from modern libnds
@ (confirmed absent). Its real implementation (libnds 1.8.3's own
@ source/common/swiSoftReset.s) is fixed ARM946E-S CPU/CP15 semantics,
@ not a libnds-version-dependent API - CP15 register numbers and their
@ meaning are defined by the CPU itself and cannot change between
@ toolchain versions. This is the ARM9 branch of that file, ported
@ verbatim (the ARM7 branch is not needed - both real call sites in this
@ project, nds_bootstrap_loader.c/nds_loader_arm9.c, are ARM9-side code),
@ with libnds's own asminc.h REG_IME macro replaced by its literal
@ address (0x04000208) to avoid depending on that header.
@
@ What it does: disables interrupts, disables the ARM9's TCM/protection
@ unit and both caches via CP15, waits for the write buffer to drain,
@ then jumps to whatever address this project has already written to
@ 0x02FFFE24 (both call sites set that up themselves immediately before
@ calling this - see reset_compat.c's own comment on resetARM7() for the
@ full launch-sequence rationale). This is the last thing this program
@ ever does before a freshly loaded ROM takes over, so - like
@ resetARM7() - it deliberately does not go through any higher-level
@ Calico API.
@---------------------------------------------------------------------------------

	.text
	.align 4
	.arm

	.global swiSoftReset
	.type swiSoftReset, %function
swiSoftReset:
	@ REG_IME = 0
	ldr	r2, =0x04000208
	mov	r3, #0
	strh	r3, [r2]

	.arch	armv5te
	.cpu	arm946e-s
	ldr	r1, =0x00002078			@ disable TCM and protection unit
	mcr	p15, 0, r1, c1, c0
	@ Disable cache
	mov	r0, #0
	mcr	p15, 0, r0, c7, c5, 0		@ Instruction cache
	mcr	p15, 0, r0, c7, c6, 0		@ Data cache

	@ Wait for write buffer to empty
	mcr	p15, 0, r0, c7, c10, 4

	ldr	r0, =0x2FFFE24
	ldr	r0, [r0]
	bx	r0

	.pool

@---------------------------------------------------------------------------------
@ void sceneSoftReset(const void* player, u32 bytes, const void* sound) - the same, but the ARM9
@ waits for the next program in the ITCM with a scene on (waitscene.h,
@ WaitPlayer.host), not at 0x02FFFE24. The player is copied to its place only
@ here: until now that part of the ITCM was the menu's. Both TCMs on, the
@ exception vectors in the ITCM. The scene's sound, if there is one, comes to
@ its place in main memory the same way: that was the menu's as well, and the
@ sound may lie across it.
@---------------------------------------------------------------------------------
	.global sceneSoftReset
	.type sceneSoftReset, %function
sceneSoftReset:
	mov	r12, r2
	ldr	r2, =0x04000208
	mov	r3, #0
	strh	r3, [r2]
	msr	cpsr_c, #0xDF
	ldr	r2, =0x00002078
	mcr	p15, 0, r2, c1, c0
	mcr	p15, 0, r3, c7, c5, 0
	mcr	p15, 0, r3, c7, c6, 0
	mcr	p15, 0, r3, c7, c10, 4
	ldr	r2, =0x0B00000A			@ the DTCM: 16 KB
	mcr	p15, 0, r2, c9, c1, 0
	mov	r2, #0x20			@ the ITCM: again and again up to 0x02000000
	mcr	p15, 0, r2, c9, c1, 1
	ldr	r2, =0x00050078
	mcr	p15, 0, r2, c1, c0
	mov	r3, r12				@ the sound
	ldr	r2, =0x01002000			@ WAIT_CODE
	mov	r4, r2
1:	ldmia	r0!, {r5-r12}
	stmia	r2!, {r5-r12}
	subs	r1, r1, #32
	bhi	1b
	cmp	r3, #0
	beq	4f
	ldr	r0, =0x02478000			@ VOICE_AT
	ldr	r1, [r3, #4]			@ Voice.bytes, 32 at a time
	cmp	r3, r0
	bcc	3f
2:	ldmia	r3!, {r5-r12}			@ it lies above: from the front
	stmia	r0!, {r5-r12}
	subs	r1, r1, #32
	bhi	2b
	b	4f
3:	add	r3, r3, r1			@ below: from the back
	add	r0, r0, r1
5:	ldmdb	r3!, {r5-r12}
	stmdb	r0!, {r5-r12}
	subs	r1, r1, #32
	bhi	5b
4:	mov	r3, #0
	mcr	p15, 0, r3, c7, c10, 4
	ldr	r0, [r4, #40]			@ WaitPlayer.host
	bx	r0

	.pool
