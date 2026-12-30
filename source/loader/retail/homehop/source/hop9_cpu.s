@ sv_hop_cpu.s - HOME_HOP=1, a trial (home_hop.h): this processor's registers for a game that is written to the card, and the wait in which
@ all of its memory, this supervisor's stack and data included, is exchanged under it.
	.arm
	.section .text.hopCpu, "ax", %progbits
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

@ uint32_t hopCpuTake(uint32_t *where): 0; and once more, 1, when hopCpuCome has gone back to it. where is not cached
	.global hopCpuTake
	.type hopCpuTake, %function
hopCpuTake:
	stmia r0!, {r4-r11, sp, lr}
	mrs   r2, cpsr
	str   r2, [r0], #4
	modes 0
	msr   cpsr_c, r2
	mov   r0, #0
	bx    lr
	.size hopCpuTake, .-hopCpuTake

	.macro emptyCache                @ written back and dropped (r1, r2)
	mov   r1, #0
1:	mov   r2, #0
2:	orr   r2, r2, r1
	mcr   p15, 0, r2, c7, c14, 2
	bic   r2, r2, #0xC0000000
	add   r2, r2, #32
	cmp   r2, #1024
	bne   2b
	adds  r1, r1, #0x40000000
	bne   1b
	mov   r2, #0
	mcr   p15, 0, r2, c7, c10, 4
	.endm

@ void hopAsk(volatile HopBox *box, uint32_t op): all of the memory as it is, then the request. Nobody waits here
	.global hopAsk
	.type hopAsk, %function
hopAsk:
	mov   r3, r1
	emptyCache
	str   r2, [r0, #4]               @ state: idle (r2 is 0)
	str   r3, [r0, #0]
	bx    lr
	.size hopAsk, .-hopAsk

@ void hopCpuCome(volatile HopBox *box, const uint32_t *where, bool lit): asks for the game that waits; its memory comes under our feet, and we go on
@ in it, out of its hopCpuTake. lit: Home's last pictures stand. Nothing here touches the stack or a cached word after the request. Comes back only when reading failed.
	.global hopCpuCome
	.type hopCpuCome, %function
hopCpuCome:
	mov   r12, r0
	mov   r3, r1
	mov   r4, r2                     @ (whoever comes back from here comes back to nothing)
	emptyCache
	str   r2, [r12, #4]
	mov   r1, #4                     @ HOP_OP_GET
	str   r1, [r12, #0]
	mov   r0, #0x04000000
1:	ldr   r2, [r12, #140]            @ HopBox.fall: both screens go down to black over the last pieces, unless Home's last pictures stand
	cmp   r4, #0
	movne r2, #0
	cmp   r2, #0
	beq   2f
	orr   r2, r2, #0x8000
	add   r1, r0, #0x1000
	ldrh  r5, [r0, #0x6C]            @ (never brighter than they are)
	cmp   r5, r2
	strloh r2, [r0, #0x6C]
	ldrh  r5, [r1, #0x6C]
	cmp   r5, r2
	strloh r2, [r1, #0x6C]
2:	ldr   r1, [r12, #4]
	cmp   r1, #3                     @ HOP_ST_MEMORY
	blo   1b
	cmp   r1, #4                     @ HOP_ST_FAILED
	bxeq  lr
	mov   r1, #0
	mcr   p15, 0, r1, c7, c6, 0      @ whatever the cache holds is the other game's
	mcr   p15, 0, r1, c7, c5, 0
	add   r0, r3, #44
	modes 1
	ldr   r2, [r3, #40]
	orr   r2, r2, #NO_INT
	msr   cpsr_c, r2
	ldmia r3, {r4-r11, sp, lr}
	mov   r0, #1
	bx    lr
	.size hopCpuCome, .-hopCpuCome

