@   NitroHax -- Cheat tool for the Nintendo DS
@   Copyright (C) 2008  Michael "Chishm" Chisholm
@
@   This program is free software: you can redistribute it and/or modify
@   it under the terms of the GNU General Public License as published by
@   the Free Software Foundation, either version 3 of the License, or
@   (at your option) any later version.
@
@   This program is distributed in the hope that it will be useful,
@   but WITHOUT ANY WARRANTY; without even the implied warranty of
@   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
@   GNU General Public License for more details.
@
@   You should have received a copy of the GNU General Public License
@   along with this program.  If not, see <http://www.gnu.org/licenses/>.

@ Clears ICache and Dcache, and resets the protection units
@ Originally written by Darkain, modified by Chishm

#include "asminc.h"

.arm

BEGIN_ASM_FUNC arm9_clearCache
	@ Clean and flush cache
	mov r1, #0
	outer_loop:
		mov r0, #0
		inner_loop:
			orr r2, r1, r0
			mcr p15, 0, r2, c7, c14, 2
			add r0, r0, #0x20
			cmp r0, #0x400
		bne inner_loop
		add r1, r1, #0x40000000
		cmp r1, #0x0
	bne outer_loop

	mov r3, #0
	mcr p15, 0, r3, c7, c5, 0		@ Flush ICache
	mcr p15, 0, r3, c7, c6, 0		@ Flush DCache
	mcr p15, 0, r3, c7, c10, 4		@ empty write buffer

	mcr p15, 0, r3, c3, c0, 0		@ disable write buffer       (def = 0)

	mcr p15, 0, r3, c2, c0, 0		@ disable DTCM and protection unit

	mcr p15, 0, r3, c6, c0, 0		@ disable protection unit 0  (def = 0)
	mcr p15, 0, r3, c6, c1, 0		@ disable protection unit 1  (def = 0)
	mcr p15, 0, r3, c6, c2, 0 		@ disable protection unit 2  (def = 0)
	mcr p15, 0, r3, c6, c3, 0		@ disable protection unit 3  (def = 0)
	mcr p15, 0, r3, c6, c4, 0		@ disable protection unit 4  (def = ?)
	mcr p15, 0, r3, c6, c5, 0		@ disable protection unit 5  (def = ?)
	mcr p15, 0, r3, c6, c6, 0		@ disable protection unit 6  (def = ?)
	mcr p15, 0, r3, c6, c7, 0		@ disable protection unit 7  (def = ?)

	mcr p15, 0, r3, c5, c0, 3		@ IAccess
	mcr p15, 0, r3, c5, c0, 2		@ DAccess

	mov r3, #0x00800000
	add r3, r3, #0x00A
	mcr p15, 0, r3, c9, c1, 0		@ DTCM base  (def = 0x0080000A) ???

	mov r3, #0x0000000C
	mcr p15, 0, r3, c9, c1, 1		@ ITCM base  (def = 0x0000000C) ???

	bx lr

@ The TCMs on or off: r0 bit 16 the DTCM, bit 18 the ITCM; gives how they were. The BIOS's soft reset before this
@ program can leave them off.
BEGIN_ASM_FUNC arm9_tcm
	mrc p15, 0, r2, c1, c0, 0
	bic r1, r2, #0x50000
	orr r1, r1, r0
	mcr p15, 0, r1, c1, c0, 0
	and r0, r2, #0x50000
	bx lr

@ The wait's scene (../waitscene/waitscene.h): the TCMs where the first program had them, the exception vectors in the
@ ITCM instead of the BIOS (which the ARM7 changes meanwhile), the interrupt handler there (r0) and a stack for that;
@ and back to where arm9_clearCache puts them.
BEGIN_ASM_FUNC arm9_sceneOn
	mov r12, r0
	mov r0, #0x0B000000
	orr r1, r0, #0x00A
	mcr p15, 0, r1, c9, c1, 0		@ DTCM: 16 KB at 0x0B000000
	mov r1, #0x20
	mcr p15, 0, r1, c9, c1, 1		@ ITCM: again and again up to 0x02000000
	mov r3, #0x01000000
	ldr r2, =0xE51FF004				@ ldr pc, [pc, #-4]
	str r2, [r3, #0x18]
	str r12, [r3, #0x1C]
	mrc p15, 0, r1, c1, c0, 0
	bic r1, r1, #0x2000				@ the vectors at 0
	mcr p15, 0, r1, c1, c0, 0
	add r0, r0, #0x4000
	mov r1, #0xD2
	msr cpsr_c, r1
	sub sp, r0, #0x40
	mov r1, #0x1F
	msr cpsr_c, r1
	mov r0, #0x04000000
	mov r1, #1
	str r1, [r0, #0x208]			@ IME
	bx lr

BEGIN_ASM_FUNC arm9_sceneOff
	mov r0, #0xDF					@ by the processor's own mask: IME takes a few cycles
	msr cpsr_c, r0
	mov r0, #0x04000000
	str r0, [r0, #0x208]			@ IME = 0
	mrc p15, 0, r0, c1, c0, 0
	orr r0, r0, #0x2000				@ the vectors in the BIOS
	mcr p15, 0, r0, c1, c0, 0
	ldr r0, =0x0080000A
	mcr p15, 0, r0, c9, c1, 0
	mov r0, #0x0000000C
	mcr p15, 0, r0, c9, c1, 1
	mov r0, #0x1F
	msr cpsr_c, r0
	bx lr
	.pool

BEGIN_ASM_FUNC arm9code
	mov r1, #0
	mov r2, #0
	mov r3, #0
	mov r4, #0
	mov r5, #0
	mov r6, #0
	mov r7, #0
	mov r8, #0
	mov r9, #0
	mov r10, #0
	mov r11, #0

	bx	r0
