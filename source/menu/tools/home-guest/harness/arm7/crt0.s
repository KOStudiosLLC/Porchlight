@ crt0.s - ARM7 start for the Home guest harness (bare metal, no IRQs).
    .syntax unified
    .arm
    .section .crt0, "ax"
    .global _start7
_start7:
    mov r0, #0x04000000
    mov r1, #0
    str r1, [r0, #0x208]        @ IME = 0
    msr cpsr_c, #0xDF           @ SYS, I=1 F=1
    ldr sp, =__stack7
    ldr r1, =__bss7_start
    ldr r2, =__bss7_end
    mov r3, #0
1:  cmp r1, r2
    strlo r3, [r1], #4
    blo 1b
    bl arm7_main
2:  b 2b
    .ltorg
