/*
 * crt0.S - ARM9 start for the Home guest harness.
 *
 * melonDS's direct boot overwrites the first 0x800 bytes of an ARM9 binary
 * loaded from ROM offset 0x4000 (the secure area) with 0xE7FFDEFF, so the
 * binary starts with 0x800 bytes of padding and the entry is 0x02004800.
 *
 * Sets up CP15 the way a DS-mode game does: DTCM 16 KiB at 0x027E0000, ITCM
 * 32 KiB at 0, high vectors (exceptions go to the BIOS), the game MPU region
 * set below, caches on. Then stacks, .svtext/.svdata copy, BSS, main().
 */
    .syntax unified
    .arm

    .section .secure, "ax"
    .space 0x800, 0

    .section .crt0, "ax"
    .global _start
_start:
    mov r0, #0x04000000
    mov r1, #0
    str r1, [r0, #0x208]            @ IME = 0
    msr cpsr_c, #0xDF               @ SYS, I=1 F=1

    @ MPU and caches off, caches invalidated
    mrc p15, 0, r0, c1, c0, 0
    ldr r1, =0x1005
    bic r0, r0, r1
    mcr p15, 0, r0, c1, c0, 0
    mov r0, #0
    mcr p15, 0, r0, c7, c5, 0       @ invalidate I-cache
    mcr p15, 0, r0, c7, c6, 0       @ invalidate D-cache
    mcr p15, 0, r0, c7, c10, 4      @ drain write buffer

    @ with the caches still off: copy the supervisor-reserve sections to their
    @ run address and clear BSS
    ldr r0, =__sv_lma
    ldr r1, =__sv_start
    ldr r2, =__sv_end
1:  cmp r1, r2
    ldrlo r3, [r0], #4
    strlo r3, [r1], #4
    blo 1b

    @ clear BSS
    ldr r1, =__bss_start
    ldr r2, =__bss_end
    mov r3, #0
2:  cmp r1, r2
    strlo r3, [r1], #4
    blo 2b

    @ TCMs: DTCM 0x027E0000 16 KiB, ITCM 0 32 KiB
    ldr r0, =0x027E000A
    mcr p15, 0, r0, c9, c1, 0
    mov r0, #0x0C
    mcr p15, 0, r0, c9, c1, 1

    @ The game's regions (region = base | size<<1 | enable; size n = 2^(n+1) bytes)
    ldr r0, =0x04000033             @ 0: I/O, VRAM, palettes, OAM: 64 MiB
    mcr p15, 0, r0, c6, c0, 0
    ldr r0, =0x0200002F             @ 1: main RAM 16 MiB
    mcr p15, 0, r0, c6, c1, 0
    ldr r0, =0x0C00002F             @ 2: uncached main RAM mirror 16 MiB (ARM7 mailbox)
    mcr p15, 0, r0, c6, c2, 0
    ldr r0, =0xFFFF001D             @ 3: BIOS 32 KiB
    mcr p15, 0, r0, c6, c3, 0
    ldr r0, =0x027E001B             @ 4: DTCM 16 KiB
    mcr p15, 0, r0, c6, c4, 0
    ldr r0, =0x0000001D             @ 5: ITCM 32 KiB
    mcr p15, 0, r0, c6, c5, 0
    mov r0, #0
    mcr p15, 0, r0, c6, c6, 0       @ 6, 7: off
    mcr p15, 0, r0, c6, c7, 0
    @ data perms: 0 RW, 1 RW, 2 RW, 3 RO, 4 RW, 5 RW (1 = privileged RW, 5 = privileged RO)
    ldr r0, =0x00115111
    mcr p15, 0, r0, c5, c0, 2
    @ code perms: 1 X, 3 X, 5 X
    ldr r0, =0x00105010
    mcr p15, 0, r0, c5, c0, 3
    mov r0, #0x0A                   @ D-cacheable: 1 (main RAM), 3 (BIOS)
    mcr p15, 0, r0, c2, c0, 0
    mcr p15, 0, r0, c2, c0, 1       @ I-cacheable: 1, 3
    mov r0, #0x02                   @ write buffer: 1
    mcr p15, 0, r0, c3, c0, 0

    @ control: MPU, D-cache, I-cache, high vectors, DTCM, ITCM on; TCM load modes off
    mrc p15, 0, r0, c1, c0, 0
    ldr r1, =(0x1 | 0x4 | 0x1000 | 0x2000 | 0x10000 | 0x40000)
    orr r0, r0, r1
    bic r0, r0, #0xA0000
    mcr p15, 0, r0, c1, c0, 0

    @ stacks (main RAM, below the game's 1 MiB at 0x02100000)
    msr cpsr_c, #0xD2
    ldr sp, =__stack_irq
    msr cpsr_c, #0xD3
    ldr sp, =__stack_svc
    msr cpsr_c, #0xD7
    ldr sp, =__stack_abt
    msr cpsr_c, #0xDB
    ldr sp, =__stack_und
    msr cpsr_c, #0xDF
    ldr sp, =__stack_sys

    bl main
3:  b 3b
    .ltorg
