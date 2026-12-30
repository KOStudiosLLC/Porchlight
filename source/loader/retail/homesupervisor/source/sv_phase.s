@ Supervisor v2: the ARM9's exact timer phase (HOME_TIMER_PHASE; sv_main.c,
@ "The ARM9's exact timer phase"). Two routines that must land on exact
@ cycles. They are copied into ITCM before use and run from there: ITCM
@ fetches are one cycle each on the console and in melonDS alike, where code
@ from cached main RAM costs extra at every 32-byte line in melonDS (and a
@ line fill on the console), which would make the NOP sled below nonlinear.
@ So the block is position-independent: branches inside it only, no literal
@ pool. Called with IRQs off.
	.syntax unified
	.arm
#if HOME_TIMER_PHASE

	.section .text.hsvPhaseBlock, "ax"
	.align 5
	.global hsvPhaseBlock
	.global hsvPhaseBlockEnd
	.global h9PairRead
	.global h9Timed
hsvPhaseBlock:

@ u32 h9PairRead(u32 addrA, u32 addrB): LDRH A, then LDRH B at once.
@ Returns a | (b << 16).
h9PairRead:
	ldrh  r2, [r0]
	ldrh  r3, [r1]
	orr   r0, r2, r3, lsl #16
	bx    lr

@ u32 h9Timed(H9Timed *t, u32 n, u32 mode)      (t on the supervisor's stack)
@ H9Timed (64 bytes): +0 stopwatch counter address (TMxCNT_L, a running F/1
@ timer), +4 lim (poll until the stopwatch reads >= lim), +8 target (the
@ count at which slot 0 must happen), +12 k (cycles from the exact sample to
@ slot 0, as calibrated; 0 while calibrating), +16 result (written back:
@ v | nops << 16, bit 31 set if the sled had to be clamped), +20 shift
@ (ARM9 cycles per system cycle, log2: 1 at 67 MHz, 2 at 133 MHz),
@ +24 addr0, val0, ..., addr4, val4.
@ mode 0: n entries, one after the other: poll, take one exact sample v, run
@ (target - v - k) << shift NOPs of the sled (0..31), then write the five
@ slots back to back. The path from the sample to slot 0 is the same for
@ every entry and every call except for the NOPs.
@ mode 1: one entry, the same path, but where slot 0 and slot 1 would be
@ written it reads them: LDRH [addr0] then LDRH [addr1]. Returns a | (b << 16).
h9Timed:
	stmfd sp!, {r4-r11, lr}
	stmfd sp!, {r0-r2}             @ [sp] t, [sp+4] n, [sp+8] mode
3:	ldr   r0, [sp]
	ldr   r1, [r0, #0]
	ldr   r2, [r0, #4]
	cmp   r2, #0x10000             @ a count 16 bits do not reach is never waited for: at once, flagged late
	movhs r2, #0
1:	ldrh  r3, [r1]
	cmp   r3, r2
	blo   1b
	ldrh  lr, [r1]                 @ the exact sample: v
	mov   r0, r0                   @ parity: the path from the sample to slot 0 an even number of ARM9
	                               @ cycles, so the write lands v + r + K/2 system cycles on whatever
	                               @ half of a system cycle the sample fell (melonDS reads and writes
	                               @ the timers at ARM9Timestamp >> 1; tp10 Peach 1: +1 with K odd)
	ldr   r2, [r0, #8]             @ target
	ldr   r3, [r0, #12]            @ k
	ldr   r12, [r0, #20]           @ shift
	sub   r2, r2, lr
	subs  r3, r2, r3               @ r = target - v - k (system cycles)
	movlt r3, #0x80000000          @ late: r = 0, flagged
	bic   r4, r3, #0x80000000
	mov   r5, #31
	mov   r5, r5, lsr r12          @ the most whole system cycles the sled holds (15 or 7)
	cmp   r4, r5
	movgt r4, r5                   @ early: clamped, flagged
	orrgt r3, r3, #0x80000000
	mov   r4, r4, lsl r12          @ NOPs = r << shift
	rsb   r12, r4, #31             @ NOPs to skip
	mov   r3, r3, lsr #31          @ the late-or-early flag
	orr   r3, r3, r4, lsl #1       @ r3 = nops << 1 | flag (kept for the result)
	ldr   r5, [sp, #8]
	cmp   r5, #0                   @ mode (the flags survive the LDM)
	add   r0, r0, #24
	ldmia r0, {r1, r2, r4-r11}     @ slot 0 = r1/r2, slots 1-4 = r4..r11
	add   pc, pc, r12, lsl #2
	mov   r0, r0                   @ (never executed: pc reads 8 ahead)
	mov   r0, r0                   @ the sled: 31 NOPs
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	mov   r0, r0
	bne   2f
	strh  r2, [r1]                 @ slot 0
	strh  r5, [r4]                 @ slots 1-4, back to back
	strh  r7, [r6]
	strh  r9, [r8]
	strh  r11, [r10]
	bic   r1, lr, #0xFF000000
	bic   r1, r1, #0x00FF0000      @ v (16 bits)
	bic   r2, r3, #1
	orr   r1, r1, r2, lsl #15      @ nops << 16 (r3 held nops << 1 | flag)
	tst   r3, #1
	orrne r1, r1, #0x80000000
	str   r1, [r0, #-8]            @ the result (+16)
	add   r0, r0, #40              @ the next entry (64 bytes on)
	str   r0, [sp]
	ldr   r12, [sp, #4]
	subs  r12, r12, #1
	str   r12, [sp, #4]
	bne   3b
	mov   r0, #0
	add   sp, sp, #12
	ldmfd sp!, {r4-r11, lr}
	bx    lr
2:	ldrh  r2, [r1]                 @ where slot 0 would be written
	ldrh  r5, [r4]                 @ and at once slot 1's address (the stopwatch)
	bic   r1, lr, #0xFF000000
	bic   r1, r1, #0x00FF0000
	bic   r6, r3, #1
	orr   r1, r1, r6, lsl #15
	tst   r3, #1
	orrne r1, r1, #0x80000000
	str   r1, [r0, #-8]
	orr   r0, r2, r5, lsl #16
	add   sp, sp, #12
	ldmfd sp!, {r4-r11, lr}
	bx    lr
	.align 2
hsvPhaseBlockEnd:
#endif
