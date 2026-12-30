#pragma once
/* THE PICTURE STANDS while Home gets ready, before the game's first instruction. The loading says beforehand that this
 * will come (expect: WAIT_STANDS), so that all beads lie by then, and says it again with WAIT_NOW when Home is in its
 * place and the ARM7 waits. The whole picture is then taken into bank B, which only the heap needed, and shown from
 * there (display mode 2) over the lower screen's plain paper, and the supervisor is called as a game's interrupt would
 * call it: it puts all other video memory aside and back. The scene's own time stands still; then the picture leaps. */
#define STANDS_WAIT 12                  /* so many frames the loading waits for beads that are still on their way */
#ifdef WAIT_HOST
static void standsNow(void) {}
static void standsNot(void) {}
#else
#include "../../common/include/home_supervisor.h"
#define STANDS_LINK ((HsvCe9Link *)(HSV_LINK_BASE + HSV_CE9_LINK_OFFSET))
/* The caches written out and empty; the memory map's first region; the control register, which it had before. The
 * protection is off while the region changes: it is the only one, and with none the processor aborts at its next
 * instruction, in the ITCM too, and at the abort's vector again, for good. (melonDS looks only where a jump goes.) */
ITCM static uint32_t standsMap(uint32_t region, uint32_t access, uint32_t set, uint32_t c1)
{
    uint32_t was, a, b;
    __asm__ volatile(
        "mov %1, #0\n1: mov %2, #0\n2: orr %0, %1, %2\n mcr p15, 0, %0, c7, c14, 2\n add %2, %2, #32\n cmp %2, #0x400\n bne 2b\n"
        "adds %1, %1, #0x40000000\n bne 1b\n mov %1, #0\n mcr p15, 0, %1, c7, c10, 4\n mcr p15, 0, %1, c7, c5, 0\n"
        "mrc p15, 0, %0, c1, c0, 0\n bic %1, %0, #1\n mcr p15, 0, %1, c1, c0, 0\n"
        "mcr p15, 0, %3, c6, c0, 0\n mcr p15, 0, %4, c5, c0, 2\n mcr p15, 0, %4, c5, c0, 3\n"
        "cmp %5, #0\n moveq %2, %6\n orrne %2, %0, %5\n mcr p15, 0, %2, c1, c0, 0\n"
        : "=&r"(was), "=&r"(a), "=&r"(b) : "r"(region), "r"(access), "r"(set), "r"(c1) : "cc", "memory");
    return was;
}
/* The supervisor, with the DTCM and this stack in it where the later games have theirs, for which it leaves room (its
 * HSV_DTCM_SDK5): the guest's memory map has nothing at the scene's place. */
ITCM static __attribute__((noinline)) void standsEnter(uint32_t enter)
{
    __asm__ volatile(
        "mcr p15, 0, %1, c9, c1, 0\n add sp, sp, %2\n mov r0, %3\n mov lr, pc\n bx %0\n sub sp, sp, %2\n mcr p15, 0, %4, c9, c1, 0\n"
        : : "r"(enter), "r"(0x02FE000A), "r"(0x02FE0000u - 0x0B000000u), "r"(STANDS_LINK), "r"(0x0B00000A)
        : "r0", "r1", "r2", "r3", "r12", "lr", "cc", "memory");
}
static void standsNot(void) { STANDS_LINK->stands = HSV_STANDS_NO; }
static void standsNow(void)
{
    volatile HsvLink *const link = (volatile HsvLink *)HSV_LINK_BASE;
    const uint32_t shown = REG32(0x04000000); uint32_t c1;
    REG32(0x04000208) = 0;
    REG32(0x04000064) = 0x80310000;                            /* the next frame, whole, into bank B */
    while (REG32(0x04000064) >> 31) {}
    REG32(0x04000000) = 0x00060000;
    REG16(0x0400010E) = 0;
    c1 = standsMap(0x3F, 3, 0x3005, 0);                        /* one region: all memory; the vectors in the BIOS; both caches on, as every game has them (the supervisor leaves them as they are) */
    STANDS_LINK->stands = HSV_STANDS;
    link->a9x.pauseSeq = link->a7.seq;                         /* the ARM7 goes into the card engine's service */
    standsEnter((uint32_t)((const HsvImageHeader *)HSV_BASE)->enter);
    standsMap(0, 0, 0, c1);
    W.shown = shown;                                           /* the scene is drawn again from the next blank on (frame) */
    REG16(0x0400010C) = 0; REG16(0x0400010E) = 0x0083; W.seen = 0;
    REG32(0x04000208) = 1;
}
#endif
