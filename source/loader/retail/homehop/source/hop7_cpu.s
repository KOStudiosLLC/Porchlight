@ sv_hop7_cpu.s - HOME_HOP=1, a trial (home_hop.h): the SECOND processor's registers for a game that is written to the card, and the last step
@ back, in which its own memory, ce7 and the stack we came in on included, becomes the other game's. Runs from main memory. No blx here.
	.arm
	.section .text.hop7Cpu, "ax", %progbits
	.align 2
#define NO_INT 0xC0
	.macro modes op                  @ FIQ r8-r14 spsr, then IRQ SVC ABT UND: sp lr spsr, then SYS: sp lr. r0 walks
	msr   cpsr_c, #(0x11 | NO_INT)
	.if \op
	ldmia r0!, {r8-r12}
	ldr   sp, [r0], #4
	ldr   lr, [r0], #4
	ldr   r1, [r0], #4
	msr   spsr_cxsf, r1
	.else
	stmia r0!, {r8-r12}
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	.endif
	.irp  m, 0x12, 0x13, 0x17, 0x1B
	msr   cpsr_c, #(\m | NO_INT)
	.if \op
	ldr   sp, [r0], #4
	ldr   lr, [r0], #4
	ldr   r1, [r0], #4
	msr   spsr_cxsf, r1
	.else
	str   sp, [r0], #4
	str   lr, [r0], #4
	mrs   r1, spsr
	str   r1, [r0], #4
	.endif
	.endr
	msr   cpsr_c, #(0x1F | NO_INT)
	.if \op
	ldr   sp, [r0], #4
	ldr   lr, [r0], #4
	.else
	str   sp, [r0], #4
	str   lr, [r0], #4
	.endif
	.endm

@ void hsvHop7(HopBox *box): what ce7's service loop calls (romReq.pad lends it)
	.global hsvHop7
	.type hsvHop7, %function
hsvHop7:
	push  {r4-r11, lr}
	sub   sp, sp, #4
	ldr   r3, =hop7Main
	mov   lr, pc
	bx    r3
	add   sp, sp, #4
	pop   {r4-r11, lr}
	bx    lr
	.pool
	.size hsvHop7, .-hsvHop7

@ uint32_t hop7Take(uint32_t *where): 0; and once more, 1, when hop7Come has gone back to it
	.global hop7Take
	.type hop7Take, %function
	.thumb
	.thumb_func
hop7Take:
	bx    pc                         @ (called from Thumb code; this processor has no blx)
	nop
	.arm
	stmia r0!, {r4-r11, sp, lr}
	mrs   r2, cpsr
	str   r2, [r0], #4
	modes 0
	msr   cpsr_c, r2
	mov   r0, #0
	bx    lr
	.size hop7Take, .-hop7Take

@ void hop7Copy(uint32_t to, uint32_t from, uint32_t bytes): whole blocks of 32
	.global hop7Copy
	.type hop7Copy, %function
	.thumb
	.thumb_func
hop7Copy:
	bx    pc                         @ (called from Thumb code; this processor has no blx)
	nop
	.arm
	push  {r4-r10}
1:	ldmia r1!, {r3-r10}
	stmia r0!, {r3-r10}
	subs  r2, r2, #32
	bne   1b
	pop   {r4-r10}
	bx    lr
	.size hop7Copy, .-hop7Copy

@ uint32_t hop7Same(uint32_t at, uint32_t bytes): one word over and over? whole blocks of 32
	.global hop7Same
	.type hop7Same, %function
	.thumb
	.thumb_func
hop7Same:
	bx    pc
	nop
	.arm
	push  {r4-r10}
	ldr   r12, [r0]
1:	ldmia r0!, {r2-r9}
	cmp   r2, r12
	cmpeq r3, r12
	cmpeq r4, r12
	cmpeq r5, r12
	cmpeq r6, r12
	cmpeq r7, r12
	cmpeq r8, r12
	cmpeq r9, r12
	bne   2f
	subs  r1, r1, #32
	bne   1b
	mov   r0, #1
	pop   {r4-r10}
	bx    lr
2:	mov   r0, #0
	pop   {r4-r10}
	bx    lr
	.size hop7Same, .-hop7Same

@ void hop7Fill(uint32_t at, uint32_t word, uint32_t bytes): whole blocks of 32
	.global hop7Fill
	.type hop7Fill, %function
	.thumb
	.thumb_func
hop7Fill:
	bx    pc
	nop
	.arm
	push  {r4-r10}
	mov   r3, r1
	mov   r4, r1
	mov   r5, r1
	mov   r6, r1
	mov   r7, r1
	mov   r8, r1
	mov   r9, r1
1:	stmia r0!, {r1, r3-r9}
	subs  r2, r2, #32
	bne   1b
	pop   {r4-r10}
	bx    lr
	.size hop7Fill, .-hop7Fill

@ void hop7Come(const uint32_t *where, uint32_t from): its own memory from main memory (home_hop.h HOP_A7_AT: 256 KiB, 64, 32), then hop7Take's second return
	.global hop7Come
	.type hop7Come, %function
	.thumb
	.thumb_func
hop7Come:
	bx    pc                         @ (called from Thumb code; this processor has no blx)
	nop
	.arm
	mov   r11, r0
	ldr   r0, =0x037C0000
	mov   r2, #0x40000
	adr   lr, 2f
	b     1f
2:	mov   r0, #0x03800000
	mov   r2, #0x10000
	adr   lr, 3f
	b     1f
3:	mov   r0, #0x03000000
	mov   r2, #0x8000
	adr   lr, 4f
1:	ldmia r1!, {r3-r10}
	stmia r0!, {r3-r10}
	subs  r2, r2, #32
	bne   1b
	bx    lr
4:	mov   r3, r11
	add   r0, r3, #44
	modes 1
	ldr   r2, [r3, #40]
	msr   cpsr_c, r2
	ldmia r3, {r4-r11, sp, lr}
	mov   r0, #1
	bx    lr
	.pool
	.size hop7Come, .-hop7Come

