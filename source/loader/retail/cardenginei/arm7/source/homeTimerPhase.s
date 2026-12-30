@ Guest Home (HOME_GUEST=1, HOME_TIMER_PHASE=1): ce7's timing-critical steps for
@ freezing the game's ARM7 timers for exactly the display's shift. The C side and
@ the reasoning are in homeGuestService.c ("Exact timer phase"). ARM code, run
@ from ce7's ARM7-only WRAM with IRQs off; it touches only registers, the I/O
@ ports, the caller's stack and the descriptors the C side hands it (ce7's
@ htpScratch, cleared by htpZero120 before a request ends, so ce7's memory
@ reads the same after a request as before it). Every step that must land on an exact cycle is
@ straight-line code; the one data-dependent step (the sled in htpTimedWrite) is
@ measured on the running console at entry, never assumed.
#if defined(HOME_GUEST) && !defined(TWLSDK) && HOME_TIMER_PHASE

	.arm
	.text
	.align 2

@ void htpBurst5(const u32 *pairs)
@ pairs = {addr0, val0, ..., addr4, val4}: five STRH, back to back. The pause
@ burst at the request. The resume burst is the same five STRH at the end of
@ htpTimedWrite, so every slot is written the same number of cycles after
@ slot 0 in both.
	.global htpBurst5
	.type htpBurst5, %function
htpBurst5:
	stmfd sp!, {r4-r11}
	ldmia r0, {r1-r10}
	strh r2, [r1]
	strh r4, [r3]
	strh r6, [r5]
	strh r8, [r7]
	strh r10, [r9]
	ldmfd sp!, {r4-r11}
	bx lr

@ u32 htpPairRead(u32 addrA, u32 addrB): LDRH A, then LDRH B at once.
@ Returns a | (b << 16).
	.global htpPairRead
	.type htpPairRead, %function
htpPairRead:
	ldrh r2, [r0]
	ldrh r3, [r1]
	orr r0, r2, r3, lsl #16
	bx lr

@ u32 htpVernier(u32 tm0, u32 sw, u16 *out, u32 n)
@ Samples TM0 and the stopwatch in pairs (LDRH TM0, then LDRH stopwatch at
@ once) until TM0's count has changed n times. For each change: the stopwatch
@ read of the last sample before it, the one of the first sample after it, and
@ TM0's new count (3 halfwords). After each change a varying delay (0-7 NOPs)
@ keeps the samples from locking to TM0's 64-cycle tick; every sample is
@ timed by the stopwatch, so the loop's own length never matters.
@ Returns the first sample: TM0 count | stopwatch read << 16.
	.global htpVernier
	.type htpVernier, %function
htpVernier:
	stmfd sp!, {r4-r9, lr}
	ldrh r4, [r0]                  @ a_prev
	ldrh r5, [r1]                  @ b_prev
	orr r9, r4, r5, lsl #16
	mov r8, #0
1:	ldrh r6, [r0]
	ldrh r7, [r1]
	cmp r6, r4
	bne 2f
	mov r5, r7
	b 1b
2:	strh r5, [r2], #2
	strh r7, [r2], #2
	strh r6, [r2], #2
	mov r4, r6
	mov r5, r7
	and r12, r8, #7
	rsb r12, r12, #7
	add pc, pc, r12, lsl #2
	mov r0, r0                     @ (never executed)
	mov r0, r0                     @ 7 NOPs
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	add r8, r8, #1
	subs r3, r3, #1
	bne 1b
	mov r0, r9
	ldmfd sp!, {r4-r9, lr}
	bx lr

@ void htpTimedWrites(HtpTimed *t, u32 n)     (t on the caller's stack: ARM7 WRAM)
@ n timed writes, one after the other; each HtpTimed (60 bytes):
@   +0   the running F/1 stopwatch's counter address (TMxCNT_L)
@   +4   lim: poll until the stopwatch reads >= lim
@   +8   target: the count at which slot 0 must be written
@   +12  k: cycles from the exact sample to slot 0's write, as calibrated (0 while calibrating)
@   +16  result, written back: v | (r << 16), bit 31 set if r had to be clamped (not exact)
@   +20  addr0, val0, ..., addr4, val4
@ For each: polls, takes one exact sample v, computes r = target - v - k,
@ clamps r to [0, 15] without a branch, runs r NOPs of the sled and writes the
@ five slots back to back, as htpBurst5 does. The path from the sample to
@ slot 0 is the same for every entry and every call, except for the r NOPs.
	.global htpTimedWrites
	.type htpTimedWrites, %function
htpTimedWrites:
	stmfd sp!, {r4-r11, lr}
	mov r12, r1                    @ entries left
	stmfd sp!, {r0, r12}           @ [sp] = t, [sp+4] = n
3:	ldr r0, [sp]
	ldr r1, [r0, #0]
	ldr r2, [r0, #4]
1:	ldrh r3, [r1]
	cmp r3, r2
	blo 1b
	ldrh lr, [r1]                  @ the exact sample: v
	ldr r2, [r0, #8]               @ target
	ldr r3, [r0, #12]              @ k
	sub r2, r2, lr
	subs r3, r2, r3                @ r = target - v - k
	movlt r3, #0x80000000          @ late: r = 0, flagged
	bic r12, r3, #0x80000000
	cmp r12, #15
	movgt r3, #0x8000000F          @ early: r = 15, flagged
	bic r12, r3, #0x80000000
	rsb r12, r12, #15              @ NOPs to skip
	add r0, r0, #20
	ldmia r0, {r1, r2, r4-r11}     @ slot 0 = r1/r2, slots 1-4 = r4..r11
	add pc, pc, r12, lsl #2
	mov r0, r0                     @ (never executed: pc reads 8 ahead)
	mov r0, r0                     @ the sled: 15 NOPs
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	strh r2, [r1]                  @ slot 0
	strh r5, [r4]                  @ slots 1-4, back to back as in htpBurst5
	strh r7, [r6]                  @ (a caller that needs only slot 0 fills them
	strh r9, [r8]                  @  with writes that change nothing)
	strh r11, [r10]
	bic r1, lr, #0xFF000000
	bic r1, r1, #0x00FF0000        @ v (16 bits)
	and r2, r3, #0x0F
	orr r1, r1, r2, lsl #16        @ r
	tst r3, #0x80000000
	orrne r1, r1, #0x80000000
	str r1, [r0, #-4]              @ the result (+16)
	add r0, r0, #40                @ the next entry
	str r0, [sp]
	ldr r12, [sp, #4]
	subs r12, r12, #1
	str r12, [sp, #4]
	bne 3b
	add sp, sp, #8
	ldmfd sp!, {r4-r11, lr}
	bx lr

@ u32 htpTimedPair(HtpTimed *t)     (t on the caller's stack: ARM7 WRAM)
@ htpTimedWrites' path exactly, one entry, but where it writes slot 0 and slot 1
@ it reads them: LDRH [addr0] (TM0) then LDRH [addr1] (the stopwatch), back to
@ back (slots 2-4 are not used). So TM0 is sampled where a timed write would
@ land, and the stopwatch read beside it says exactly where that was.
@ Returns a | (b << 16); t->result gets v | (r << 16) as in htpTimedWrites.
	.global htpTimedPair
	.type htpTimedPair, %function
htpTimedPair:
	stmfd sp!, {r4-r11, lr}
	mov r12, #1
	stmfd sp!, {r0, r12}
	ldr r0, [sp]
	ldr r1, [r0, #0]
	ldr r2, [r0, #4]
1:	ldrh r3, [r1]
	cmp r3, r2
	blo 1b
	ldrh lr, [r1]                  @ the exact sample: v
	ldr r2, [r0, #8]
	ldr r3, [r0, #12]
	sub r2, r2, lr
	subs r3, r2, r3
	movlt r3, #0x80000000
	bic r12, r3, #0x80000000
	cmp r12, #15
	movgt r3, #0x8000000F
	bic r12, r3, #0x80000000
	rsb r12, r12, #15
	add r0, r0, #20
	ldmia r0, {r1, r2, r4-r11}
	add pc, pc, r12, lsl #2
	mov r0, r0                     @ (never executed)
	mov r0, r0                     @ the sled: 15 NOPs
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	mov r0, r0
	ldrh r2, [r1]                  @ where slot 0 would be written: TM0
	ldrh r5, [r4]                  @ and at once the stopwatch
	bic r1, lr, #0xFF000000
	bic r1, r1, #0x00FF0000
	and r6, r3, #0x0F
	orr r1, r1, r6, lsl #16
	tst r3, #0x80000000
	orrne r1, r1, #0x80000000
	str r1, [r0, #-4]
	orr r0, r2, r5, lsl #16
	add sp, sp, #8
	ldmfd sp!, {r4-r11, lr}
	bx lr

	.global htpEnd
htpEnd:                                @ (homekeeper/ copies everything up to here into fast memory)

@ void htpZero120(u32 *p): 30 words of zeros (the descriptors' scratch). On
@ the way out of a resume the game's timers already run, so this is short:
@ eight stores of four registers (with a C loop, build tp5's resume left the
@ game 175 cycles later than tp3's).
	.global htpZero120
	.type htpZero120, %function
htpZero120:
	mov r1, #0
	mov r2, #0
	mov r3, #0
	mov r12, #0
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r3, r12}
	stmia r0!, {r1-r2}
	bx lr
#endif
