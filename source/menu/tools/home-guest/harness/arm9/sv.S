/*
 * sv.S - the supervisor double's entry trampoline and abort catcher.
 *
 * Linked into .svtext, which runs from the supervisor reserve (0x02460000):
 * the session MPU makes 0x02000000-0x023FFFFF (the paused game, where the rest
 * of the harness lives) no-access, so everything between the MPU switch and
 * the restore has to execute from here.
 */
#include "svctx.h"
#include "svpresent.h"

    .syntax unified
    .arm

/* CP15 set <-> memory, 17 words at [\base] (order in svctx.h). Uses \tmp. */
.macro CP15_READ base, tmp
    mrc p15, 0, \tmp, c1, c0, 0 ;  str \tmp, [\base, #0]
    mrc p15, 0, \tmp, c2, c0, 0 ;  str \tmp, [\base, #4]
    mrc p15, 0, \tmp, c2, c0, 1 ;  str \tmp, [\base, #8]
    mrc p15, 0, \tmp, c3, c0, 0 ;  str \tmp, [\base, #12]
    mrc p15, 0, \tmp, c5, c0, 2 ;  str \tmp, [\base, #16]
    mrc p15, 0, \tmp, c5, c0, 3 ;  str \tmp, [\base, #20]
    mrc p15, 0, \tmp, c6, c0, 0 ;  str \tmp, [\base, #24]
    mrc p15, 0, \tmp, c6, c1, 0 ;  str \tmp, [\base, #28]
    mrc p15, 0, \tmp, c6, c2, 0 ;  str \tmp, [\base, #32]
    mrc p15, 0, \tmp, c6, c3, 0 ;  str \tmp, [\base, #36]
    mrc p15, 0, \tmp, c6, c4, 0 ;  str \tmp, [\base, #40]
    mrc p15, 0, \tmp, c6, c5, 0 ;  str \tmp, [\base, #44]
    mrc p15, 0, \tmp, c6, c6, 0 ;  str \tmp, [\base, #48]
    mrc p15, 0, \tmp, c6, c7, 0 ;  str \tmp, [\base, #52]
    mrc p15, 0, \tmp, c9, c1, 0 ;  str \tmp, [\base, #56]
    mrc p15, 0, \tmp, c9, c1, 1 ;  str \tmp, [\base, #60]
    mrc p15, 0, \tmp, c13, c0, 1 ; str \tmp, [\base, #64]
.endm

/* Writes everything but c1 with the MPU off, then c1 last. */
.macro CP15_WRITE base, tmp
    mrc p15, 0, \tmp, c1, c0, 0
    bic \tmp, \tmp, #1
    mcr p15, 0, \tmp, c1, c0, 0
    ldr \tmp, [\base, #4] ;  mcr p15, 0, \tmp, c2, c0, 0
    ldr \tmp, [\base, #8] ;  mcr p15, 0, \tmp, c2, c0, 1
    ldr \tmp, [\base, #12] ; mcr p15, 0, \tmp, c3, c0, 0
    ldr \tmp, [\base, #16] ; mcr p15, 0, \tmp, c5, c0, 2
    ldr \tmp, [\base, #20] ; mcr p15, 0, \tmp, c5, c0, 3
    ldr \tmp, [\base, #24] ; mcr p15, 0, \tmp, c6, c0, 0
    ldr \tmp, [\base, #28] ; mcr p15, 0, \tmp, c6, c1, 0
    ldr \tmp, [\base, #32] ; mcr p15, 0, \tmp, c6, c2, 0
    ldr \tmp, [\base, #36] ; mcr p15, 0, \tmp, c6, c3, 0
    ldr \tmp, [\base, #40] ; mcr p15, 0, \tmp, c6, c4, 0
    ldr \tmp, [\base, #44] ; mcr p15, 0, \tmp, c6, c5, 0
    ldr \tmp, [\base, #48] ; mcr p15, 0, \tmp, c6, c6, 0
    ldr \tmp, [\base, #52] ; mcr p15, 0, \tmp, c6, c7, 0
    ldr \tmp, [\base, #56] ; mcr p15, 0, \tmp, c9, c1, 0
    ldr \tmp, [\base, #60] ; mcr p15, 0, \tmp, c9, c1, 1
    ldr \tmp, [\base, #64] ; mcr p15, 0, \tmp, c13, c0, 1
    ldr \tmp, [\base, #0] ;  mcr p15, 0, \tmp, c1, c0, 0
.endm

/* Banked sp/lr/spsr of one mode <-> [\base, #\off]. Leaves the CPU in that mode. */
.macro BANK_SAVE mode, off, base, tmp
    msr cpsr_c, #(\mode | 0xC0)
    str sp, [\base, #(SV_BANKED + \off)]
    str lr, [\base, #(SV_BANKED + \off + 4)]
    mrs \tmp, spsr
    str \tmp, [\base, #(SV_BANKED + \off + 8)]
.endm
.macro BANK_LOAD mode, off, base, tmp
    msr cpsr_c, #(\mode | 0xC0)
    ldr sp, [\base, #(SV_BANKED + \off)]
    ldr lr, [\base, #(SV_BANKED + \off + 4)]
    ldr \tmp, [\base, #(SV_BANKED + \off + 8)]
    msr spsr_fsxc, \tmp
.endm

    .section .svtext, "ax"

/* D-cache clean+invalidate by set/way (4 KiB, 4 ways, 32-byte lines), drain
 * the write buffer, invalidate the I-cache. Leaf: r0-r2 only. */
    .global sv_cache_maint
    .type sv_cache_maint, %function
sv_cache_maint:
    mov r1, #0
1:  mov r0, #0
2:  orr r2, r1, r0
    mcr p15, 0, r2, c7, c14, 2
    add r0, r0, #32
    cmp r0, #(4096 / 4)
    bne 2b
    adds r1, r1, #0x40000000
    bne 1b
    mov r0, #0
    mcr p15, 0, r0, c7, c10, 4
    mcr p15, 0, r0, c7, c5, 0
    bx lr

    .global sv_enter
    .type sv_enter, %function
sv_enter:
    push {r4-r11, lr}
    ldr r4, =sv_ctx
    str sp, [r4, #SV_HARNESS_SP]
    mrs r5, cpsr
    str r5, [r4, #SV_HARNESS_CPSR]

    BANK_SAVE 0x12, 0,  r4, r6
    BANK_SAVE 0x13, 12, r4, r6
    BANK_SAVE 0x17, 24, r4, r6
    BANK_SAVE 0x1B, 36, r4, r6

    /* supervisor stacks (ABI section 4) */
    msr cpsr_c, #0xD2
    ldr sp, [r4, #SV_STACK_IRQ]
    msr cpsr_c, #0xD3
    ldr sp, [r4, #SV_STACK_SVC]
    msr cpsr_c, #0xDF

    /* the game's CP15, then the session's (ABI section 7) */
    add r6, r4, #SV_GAME_CP15
    CP15_READ r6, r7
    bl sv_cache_maint
    add r6, r4, #SV_SESS_CP15
    CP15_WRITE r6, r7
    bl sv_cache_maint
    add r6, r4, #SV_SESS_READBACK
    CP15_READ r6, r7

    /* SYS mode, I=1 F=1, supervisor SYS stack, r0 = boot */
    msr cpsr_c, #0xDF
    ldr sp, [r4, #SV_STACK_SYS]
    mrs r7, cpsr
    str r7, [r4, #SV_CALL_CPSR]
    /* latency clock, not granted to the guest: TM0 at F/1 cascading into TM1,
     * no IRQs (both were stopped at entry and come back at exit) */
    mov r2, #0x04000000
    add r2, r2, #0x100
    mov r1, #0
    strh r1, [r2, #0]
    strh r1, [r2, #4]
    mov r1, #0x84
    strh r1, [r2, #6]
    mov r1, #0x80
    strh r1, [r2, #2]
    mov r2, #0x04000000
    ldrh r1, [r2, #6]
    str r1, [r4, #SV_ENTRY_VCOUNT]
    ldr r0, [r4, #SV_BOOT]
    ldr r3, [r4, #SV_ENTRY]
    blx r3

    /* Guest returned (or the abort catcher jumped here): record before
     * restoring anything. Any register may be used: the harness's own come
     * back from the context block. */
    .global sv_after
sv_after:
    ldr r4, =sv_ctx
    str r0, [r4, #SV_REC_R0]
    mrs r1, cpsr
    str r1, [r4, #SV_REC_CPSR]
    str sp, [r4, #SV_REC_SP_SYS]
    mov r3, #0x04000000
    ldr r1, [r3, #0x208]
    str r1, [r4, #SV_REC_IME]
    ldr r1, [r3, #0x210]
    str r1, [r4, #SV_REC_IE]
    ldr r1, [r3, #0x214]
    str r1, [r4, #SV_REC_IF]
    ldrh r1, [r3, #4]
    str r1, [r4, #SV_REC_DISPSTAT]
    add r2, r3, #0x100
    ldrh r1, [r2, #0x0A]
    str r1, [r4, #SV_REC_TM2H]
    ldrh r1, [r2, #0x0E]
    str r1, [r4, #SV_REC_TM3H]
    ldrh r1, [r3, #0x6C]
    str r1, [r4, #SV_REC_MBRIGHT_A]
    add r2, r3, #0x1000
    ldrh r1, [r2, #0x6C]
    str r1, [r4, #SV_REC_MBRIGHT_B]
    ldr r1, [r2, #0]
    str r1, [r4, #SV_REC_DISPCNT_B]
    mrs r5, cpsr
    msr cpsr_c, #0xD2
    str sp, [r4, #SV_REC_SP_IRQ]
    msr cpsr_c, #0xD3
    str sp, [r4, #SV_REC_SP_SVC]
    msr cpsr_c, #0xDF
    add r6, r4, #SV_REC_CP15
    CP15_READ r6, r7

    /* back to the game's CP15 */
    bl sv_cache_maint
    add r6, r4, #SV_GAME_CP15
    CP15_WRITE r6, r7
    bl sv_cache_maint

    BANK_LOAD 0x12, 0,  r4, r6
    BANK_LOAD 0x13, 12, r4, r6
    BANK_LOAD 0x17, 24, r4, r6
    BANK_LOAD 0x1B, 36, r4, r6

    msr cpsr_c, #0xDF
    ldr sp, [r4, #SV_HARNESS_SP]
    ldr r0, [r4, #SV_REC_R0]
    ldr r1, [r4, #SV_HARNESS_CPSR]
    msr cpsr_fsxc, r1
    pop {r4-r11, pc}

/* Abort catcher. The NTR BIOS exception vector (0xFFFF00C0) pushes
 * {r12, lr_abt} and {c1, spsr_abt} just below 0x027FFD9C, turns the MPU off
 * and calls [0x027FFD9C] in abort (or undefined) mode with an odd SP. We
 * record, leave abort mode for good and continue at sv_after as if the guest
 * had returned 0xAB0A0001; sv_after then restores the game's CP15 and the
 * banked registers of every mode, abort mode included. */
    .global sv_abort
    .type sv_abort, %function
sv_abort:
    ldr r4, =sv_ctx
    mrs r1, cpsr
    str r1, [r4, #SV_ABORT_CPSR]
    ldr r2, =0x027FFD98
    ldr r1, [r2]
    str r1, [r4, #SV_ABORT_LR]
    ldr r2, =0x027FFD90
    ldr r1, [r2]
    str r1, [r4, #SV_ABORT_SPSR]
    ldr r2, =0x027FFD8C
    ldr r1, [r2]
    str r1, [r4, #SV_ABORT_CTRL]
    mov r1, #1
    str r1, [r4, #SV_ABORTED]
    msr cpsr_c, #0xDF
    ldr sp, [r4, #SV_STACK_SYS]
    ldr r0, =0xAB0A0001
    b sv_after

    .ltorg

/* The IRQ tail dispatcher, after the real supervisor's hsvIrqTail: the BIOS
 * handler ([DTCM+3FFC]) while the guest runs. The BIOS has pushed
 * {r0-r3,r12,lr} on SP_irq; this uses only those, pushes nothing, never
 * writes IF, counts its calls, the VBlank IRQs it passes on (IE&IF bit 0)
 * and the VBlanks it sees as such (also VCOUNT >= 192), and branches to the guest's IRQ entry with the BIOS lr and
 * SP_irq untouched. (The fake game has no raster DMAs to re-arm.) */
    .global sv_irq_tail
    .type sv_irq_tail, %function
sv_irq_tail:
    ldr r12, =sv_ps
    ldr r0, [r12, #PS_TAIL_CALLS]
    add r0, r0, #1
    str r0, [r12, #PS_TAIL_CALLS]
    mov r0, #0x04000000
    ldr r1, [r0, #0x210]
    ldr r2, [r0, #0x214]
    and r1, r1, r2
    tst r1, #1
    beq 1f
    ldr r1, [r12, #PS_VBL_IRQS]
    add r1, r1, #1
    str r1, [r12, #PS_VBL_IRQS]
    ldrh r1, [r0, #6]
    cmp r1, #192
    blo 1f
    ldr r0, [r12, #PS_VBLANKS]
    add r0, r0, #1
    str r0, [r12, #PS_VBLANKS]
1:  ldr r12, [r12, #PS_GUEST_IRQ]
    bx r12
    .ltorg

/* CP15 set -> out (C helper, runs under the game MPU). */
    .text
    .global cp15_read_set
    .type cp15_read_set, %function
cp15_read_set:
    CP15_READ r0, r1
    bx lr

    .global dcache_clean_invalidate_all
    .type dcache_clean_invalidate_all, %function
dcache_clean_invalidate_all:
    b sv_cache_maint

    .section .svdata, "aw"
    .balign 32
    .global sv_ctx
sv_ctx:
    .space SV_BYTES
