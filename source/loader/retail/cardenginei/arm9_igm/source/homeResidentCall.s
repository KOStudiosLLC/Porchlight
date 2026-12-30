@ int hdpCallResident(uint32_t entry, HomeThemedContext *ctx, uint32_t stackTop)
@ Calls a resident payload entry on the reserved resident stack. The payload is
@ Thumb; blx honours the address bit. IME is already 0 in the paused menu.
#if defined(HOME_THEMED) && defined(HOME_DISPLAY_PROOF) && defined(HOME_RESIDENT_PROOF) && !defined(B4DS)
	.section .text
	.arm
	.align 2
	.global hdpCallResident
	.type hdpCallResident, %function
hdpCallResident:
	stmfd sp!, {r4, lr}
	mov r4, sp
	mov sp, r2
	mov r12, r0
	mov r0, r1
	blx r12
	mov sp, r4
	ldmfd sp!, {r4, pc}
	.size hdpCallResident, .-hdpCallResident

@ Every word in [begin,end) is still compared. Eight-word bursts save branch
@ and bus setup overhead; the scalar tail handles every4-byte-aligned end.
	.global homeArenaSpanNative
	.type homeArenaSpanNative, %function
homeArenaSpanNative:
	stmfd sp!, {r4-r10, lr}
1:
	cmp r0, r1
	bhs 3f
	sub r12, r1, r0
	cmp r12, #32
	blo 2f
	ldmia r0!, {r3-r10}
	cmp r3, r2
	cmpeq r4, r2
	cmpeq r5, r2
	cmpeq r6, r2
	cmpeq r7, r2
	cmpeq r8, r2
	cmpeq r9, r2
	cmpeq r10, r2
	bne 4f
	b 1b
2:
	cmp r0, r1
	bhs 3f
	ldr r3, [r0], #4
	cmp r3, r2
	bne 4f
	b 2b
3:
	mov r0, #1
	ldmfd sp!, {r4-r10, pc}
4:
	mov r0, #0
	ldmfd sp!, {r4-r10, pc}
	.size homeArenaSpanNative, .-homeArenaSpanNative

@ void hdpCopyRows(uint32_t dst, const void *src, uint32_t rows)
@ Publishes whole 512-byte frame rows into VRAM with 32-bit stores, 32 bytes
@ per iteration. Both addresses are word aligned (rows start on 512-byte
@ boundaries); VRAM accepts 16- and 32-bit writes.
	.global hdpCopyRows
hdpCopyRows:
	stmfd sp!, {r4-r10}
	mov r2, r2, lsl #4
1:
	ldmia r1!, {r3-r10}
	stmia r0!, {r3-r10}
	subs r2, r2, #1
	bne 1b
	ldmfd sp!, {r4-r10}
	bx lr
#endif
