/*
 * Stage 1 stand-in guest for guest Home (homeGuestAbi.h, ABI 2.0).
 * It exercises the whole contract in a few hundred bytes:
 *  - its first present() comes at once and starts a motion (a card sliding
 *    in over 16 frames), so the rig's first-motion measurement is real;
 *  - VBlank IRQs through the supervisor's tail dispatcher;
 *  - keys from the ARM7 service's mailbox (seqlock), A or B resumes;
 *  - it writes only its lent frames, the IRQ registers it owns and the
 *    boot block's report.
 * The session number shows as a white bar (16 pixels per session).
 */
#include <stdint.h>
#include "homeGuestAbi.h"

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))

#define FRAME ((uint16_t *)(HGA_LENT_HI_BASE))
#define BACK  ((uint16_t *)(HGA_LENT_HI_BASE + HGA_FRAME_BYTES))

uint32_t standinMain(const HomeGuestBoot *boot);

static uint16_t keys(const volatile HomeGuestKeys *k)
{
    for (;;) {
        const uint32_t a = k->seq;
        if (a & 1u) continue;
        const uint16_t held = k->held;
        if (k->seq == a) return held;
    }
}

uint32_t standinMain(const HomeGuestBoot *boot)
{
    /* the background: a vertical gradient and the session bar */
    for (int y = 0; y < 192; ++y) {
        const uint16_t c = (uint16_t)(((y >> 3) << 5) | (((y >> 4) + 8) << 10));
        for (int x = 0; x < 256; ++x) BACK[y * 256 + x] = c;
    }
    int bar = (int)boot->session * 16;
    if (bar > 256) bar = 256;
    for (int y = 80; y < 112; ++y)
        for (int x = 0; x < bar; ++x) BACK[y * 256 + x] = 0x7FFF;

    /* the motion: a 96x72 card slides in from the right edge to the centre */
    const HomeGuestPresent present = (HomeGuestPresent)boot->present;
    for (int step = 1; step <= 16; ++step) {           /* frame 1 already shows the card entering */
        for (int i = 0; i < 256 * 192; ++i) FRAME[i] = BACK[i];
        const int left = 256 - step * 11;
        for (int y = 60; y < 132; ++y)
            for (int x = left; x < left + 96 && x < 256; ++x)
                FRAME[y * 256 + x] = (uint16_t)((((y >> 3) & 1) ? 0x001Fu : 0x0000u) | 0x03E0u | (((x >> 3) & 1) ? 0x7C00u : 0u));
        present(FRAME);
    }

    /* VBlank IRQs on, through the supervisor's tail dispatcher */
    REG16(0x04000004) |= 8;                 /* DISPSTAT: VBlank IRQ enable */
    REG32(0x04000210) = HGA_IRQ_VBLANK;     /* IE */
    REG32(0x04000208) = 1;                  /* IME */
    __asm__ volatile ("msr cpsr_c, #0x5F" ::: "memory");

    const volatile HomeGuestKeys *k = (const volatile HomeGuestKeys *)boot->keysAddress;
    const uint16_t back = HGA_KEY_A | HGA_KEY_B;
    while (keys(k) & back) {}
    while (!(keys(k) & back)) {}

    /* the exit state the ABI asks for */
    __asm__ volatile ("msr cpsr_c, #0xDF" ::: "memory");
    REG32(0x04000208) = 0;
    REG32(0x04000210) = 0;
    ((HomeGuestBoot *)boot)->report.framesShown = 16;
    return HGA_EXIT_RESUME;
}
