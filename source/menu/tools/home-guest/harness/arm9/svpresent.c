/*
 * svpresent.c - boot->present() of the supervisor double, after the real
 * supervisor's hsvPresent (stage1 g1e sv_main.c). Linked into .sv (arm9.ld):
 * it runs in the guest's context under the session MPU, which makes the rest
 * of the harness no-access, so it must not call out or use .rodata.
 */
#include <stdint.h>
#include "homeGuestAbi.h"
#include "svpresent.h"

#define REG8(a)  (*(volatile uint8_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))
#define VCOUNT      REG16(0x04000006u)
#define DISPCNT_A   REG32(0x04000000u)
#define DISPCAPCNT  REG32(0x04000064u)
#define MBRIGHT_A   REG16(0x0400006Cu)
#define MBRIGHT_B   REG16(0x0400106Cu)
#define VRAMCNT(b)  REG8(0x04000240u + (b))
#define TM0_L       REG16(0x04000100u)
#define TM1_L       REG16(0x04000104u)
#define ROW_WORDS   128u
#define BANK_WORDS  (0x20000u / 4u)

volatile SvPresent sv_ps;

static inline uint32_t ticks(void)
{
    uint32_t hi, lo, hi2;
    do {
        hi = TM1_L;
        lo = TM0_L;
        hi2 = TM1_L;
    } while (hi != hi2);
    return (hi << 16) | lo;
}

uint32_t sv_present(const uint16_t *frame)
{
    uint32_t cpsr, tmp;
    __asm__ volatile("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1" : "=r"(cpsr), "=r"(tmp) :: "memory");
    volatile SvPresent *ps = &sv_ps;
    HomeGuestBoot *boot = (HomeGuestBoot *)ps->bootAddr;
    const uint32_t b = ps->bank;
    volatile uint32_t *bank = (volatile uint32_t *)HGA_VRAM_LCDC(b);
    const volatile uint32_t *src = (const volatile uint32_t *)frame;
    volatile PresentRec *r = 0;
    if (ps->nrec < PS_MAX_RECS) {
        r = &ps->rec[ps->nrec];
        ps->nrec = ps->nrec + 1;
        r->cpsr = cpsr;
        r->frame = (uint32_t)frame;
        r->vcountCall = VCOUNT;
        r->mbA = MBRIGHT_A;
        r->mbB = MBRIGHT_B;
        r->fbAddrBefore = boot->fbAddress;
        r->tailVblanks = ps->vblanks;
        r->vblIrqs = ps->vblIrqs;
    }
    /* inside a VBlank the copy starts at once, otherwise at the next one */
    if (VCOUNT < 192u)
        while (VCOUNT != 192u) {}
    if (r) {
        r->vcountCopy = VCOUNT;
        r->ticks = ticks();
    }
    if (!ps->switched) {
        volatile uint32_t *save = (volatile uint32_t *)SV_VRAM_SAVE;
        ps->vramcnt = VRAMCNT(b);
        ps->dispcntA = DISPCNT_A;
        ps->dispcap = DISPCAPCNT;
        ps->mbA = MBRIGHT_A;
        DISPCAPCNT = ps->dispcap & 0x7FFFFFFFu;                          /* no capture into the frame */
        VRAMCNT(b) = 0x80;                                                /* LCDC */
        DISPCNT_A = (ps->dispcntA & ~0x000F0000u) | 0x00020000u | (b << 18);
        MBRIGHT_A = 0;
        for (uint32_t w = 0; w < 192u * ROW_WORDS; ++w) {                 /* ahead of the beam */
            save[w] = bank[w];
            bank[w] = src[w];
        }
        for (uint32_t w = 192u * ROW_WORDS; w < BANK_WORDS; ++w)
            save[w] = bank[w];
        boot->fbAddress = HGA_VRAM_LCDC(b);
        ps->switched = 1;
    } else {
        for (uint32_t w = 0; w < 192u * ROW_WORDS; ++w)
            bank[w] = src[w];
    }
    if (r)
        r->ticksEnd = ticks();
    ps->presented = ps->presented + 1;
    const uint32_t n = ps->presented;
    __asm__ volatile("msr cpsr_c, %0" :: "r"(cpsr) : "memory");
    return n;
}
