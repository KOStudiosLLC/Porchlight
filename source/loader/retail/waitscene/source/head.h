#ifndef WAIT_HOST
#include "../../common/include/home_supervisor.h"
#include "../../common/include/home_guard.h"
#include "seal.h"
/* The whole way of an interrupt, without the BIOS: the ARM7 changes the DSi's for the DS's while the scene goes on, and
 * what comes back into the other one lands in its reset. */
__attribute__((target("arm"), naked)) static void irq(void)
{
    __asm__("sub lr, lr, #4\n stmfd sp!, {r0-r3, r12, lr}\n mov r0, #0x04000000\n mov r1, #1\n str r1, [r0, #0x214]\n bl frame\n ldmfd sp!, {r0-r3, r12, pc}^");
}
/* The ARM9's clock: only from the ITCM, and no other memory for a moment after it (GBATEK, sv_start.s). */
ITCM __attribute__((noinline)) static void clock9(uint32_t v)
{
    /* nor an interrupt: the scene draws in other memory */
    __asm__ volatile("mrs r3, cpsr\n orr r2, r3, #0x80\n msr cpsr_c, r2\n strh %0, [%1]\n mov r2, #16\n1: subs r2, r2, #1\n bne 1b\n msr cpsr_c, r3"
                     : : "r"(v), "r"(0x04004004) : "r2", "r3", "cc", "memory");
}
ITCM __attribute__((used)) static uint32_t sealHere(uint32_t bytes, const volatile uint32_t *read, uint32_t *scratch)
{
    const uint32_t was = REG16(0x04004004); uint32_t sum;
    clock9(was | 1);                                           /* the scene goes on meanwhile: twice as fast, or it takes longer than without */
    sum = sealBehind((HsvGuard *)HSG_ADDRESS, (const uint32_t *)HGA_GUEST_BASE, bytes, read, scratch);
    clock9(was);
    return sum;
}
__attribute__((target("arm"), naked)) static uint32_t seal(uint32_t bytes, const volatile uint32_t *read)      /* its tables and its stack in the DTCM, as the supervisor has them */
{
    __asm__("stmfd sp!, {r4, lr}\n mov r4, sp\n mov r2, #0x0B000000\n add sp, r2, #0x3000\n bl sealHere\n mov sp, r4\n ldmfd sp!, {r4, pc}");
}
/* The way from the menu into the first program (waitscene.h, host). The boot helper on the ARM7 gives this processor four
 * jobs, one after the other, by their address in 0x02FFFE24: reset the video hardware, clear the display registers, set up
 * the protection unit, wait for the program. They would end the scene; what of them is needed is done here instead. */
#define JOB      REG32(0x02FFFE24)
#define NO_JOB   0x02FFFE04u
#define A_JOB    0x02FFD000u
#define STARTED  REG8(0x02FFFDFB)
static void jobs(void)
{
    if (!hosting || hosting > 4 || JOB != A_JOB) return;
    if (hosting++ == 1) {
        REG16(0x04000180) = 0; REG16(0x04000184) = 0x8008; REG16(0x04000184) = 0;      /* the mailbox */
        REG8(0x04000247) = 3;                                  /* the shared RAM is the ARM7's */
    }
    JOB = NO_JOB;
}
ITCM __attribute__((used)) static uint32_t hostHere(void)
{
    uint32_t i, k;
    for (i = 0; i < 4; ++i) {                                  /* what the menu left running */
        const uint32_t dma = 0x040000B0 + i * 12, ndma = 0x04004104 + i * 0x1C;
        REG32(dma + 8) = 0; REG32(dma) = 0; REG32(dma + 4) = 0;
        REG32(0x04000100 + i * 4) = 0;
        for (k = 0; k < 0x1C; k += 4) REG32(ndma + k) = 0;
    }
    REG32(0x04000210) = 0; REG32(0x04000214) = ~0u;
    REG32(0x04000600) = 0;
    REG8(0x04000243) = REG8(0x04000244) = REG8(0x04000246) = 0;    /* video memory D, E, G; C is the ARM7's by now */
    if (!WAIT_STILL) for (i = 8; i < 0x6C; i += 4) REG32(0x04000000 + i) = REG32(0x04001000 + i) = 0;      /* (else they show two pictures) */
    REG32(0x01000018) = 0xE51FF004; REG32(0x0100001C) = (uint32_t)irq;     /* ldr pc, [pc, #-4] */
    hosting = 1;
    if (start((const WaitBlock *)WAIT_BLOCK, (void *)0x0B000000)) {
        REG32(WAIT_BLOCK) = WAIT_GOES_ON;
        waitPlayer->part = WAIT_IN_HELPER;
        expect(WAIT_HELPER + WAIT_FIRST_PROGRAM + 100, 60);
        REG16(0x04000004) = 8;
        REG32(0x04000210) = 1; REG32(0x04000214) = ~0u; REG32(0x04000208) = 1;
        __asm__ volatile("msr cpsr_c, #0x1F");
    }
    for (; hosting <= 4; jobs()) for (i = 0; i < 1000; ++i) __asm__ volatile("");      /* the main RAM is the ARM7's meanwhile */
    if (REG8(0x02FFE012) == REG8(0x02FFFE12) && REG8(0x02FFE012)) {
        for (i = 0; i < 0x20; i += 4) REG32(0x04004040 + i) = REG32(0x02FFE180 + i);
        REG32(0x04004060) = REG32(0x02FFE1AC);
        REG8(0x04000247) = REG8(0x02FFE1AF);
    }
    REG16(0x04000204) = 0xE880;
    STARTED = 0;
    while (STARTED != 1) for (i = 0; i < 200; ++i) __asm__ volatile("");
    return JOB;                                                /* now it is that program's address */
}
__attribute__((target("arm"), naked)) static void host(void)
{
    __asm__("msr cpsr_c, #0xD2\n ldr sp, =0x0B003FC0\n msr cpsr_c, #0xDF\n ldr sp, =0x0B003400\n bl hostHere\n"
            "msr cpsr_c, #0xDF\n mov r1, #0x04000000\n str r1, [r1, #0x208]\n bx r0\n .pool");
}
void *memset(void *to, int v, unsigned bytes) { uint8_t *p = (uint8_t *)to; while (bytes--) { *p++ = v; __asm__(""); } return to; }     /* the compiler's own calls */
__attribute__((section(".head"), used)) WaitPlayer head = {0, 0, start, frame, expect, irq, seal, 0, 0, tell, host, WAIT_HOSTS};
#endif
