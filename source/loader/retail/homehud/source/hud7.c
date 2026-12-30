/* hud7.c: the ARM7's half of the level pill over a running game (home_hud.h). Built for the ARM7, linked into the pill's
 * image, called by ce7 (homeGuestPowerInterrupt) with its own power chip read; no data of its own. */
#include "home_supervisor.h"
#include "home_hud.h"

void hsvHud7(int (*pmRead)(uint8_t), unsigned cause)
{
    volatile HsvLink *L = (volatile HsvLink *)HSV_LINK_BASE;
    volatile HsvHud *m = (volatile HsvHud *)(HSV_LINK_BASE + HSV_HUD_OFFSET);
    hsvSoundPress(m, L->a7p.powerAllowed, cause);
    if (!(cause & 0x40u)) {                           /* the power button went down: the ARM9 is told at its next blank (step) */
        if ((cause & 8u) && L->a7.phase == HSV_A7_IDLE) L->a7.phase = HSV_A7_HUD | 1u;
        return;
    }
    const int volume = pmRead(0x40);
    if (volume < 0 || volume > 31) return;
    if (m->sessions != L->a9.sessions) {              /* a visit of Home may have moved them: its last sample */
        m->sessions = L->a9.sessions;
        m->volume = L->status.volume; m->light = L->status.brightness;
    }
    /* A read holds the game's ARM7 up for 0.16 ms, its sound too: the second only if the press was not for the volume. */
    const int light = volume != m->volume ? m->light : pmRead(0x41);
    if (light < 0 || light > 4) return;
    hsvHudPress(m, (unsigned)volume, (unsigned)light, !(*(volatile uint16_t *)0x04000130 & 4u));
    m->seq = m->seq + 1;
    if (L->a7.phase != HSV_A7_REQUEST) L->a7.phase = HSV_A7_REQUEST;
}
