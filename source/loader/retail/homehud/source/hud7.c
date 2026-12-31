/* hud7.c: the ARM7's half of the level pill over a running game (home_hud.h). Built for the ARM7, linked into the pill's
 * image, called by ce7 (homeGuestPowerInterrupt) with its own power chip read, in every picture as long as powerCooldown runs or SELECT is down; no data of its own. */
#include "home_supervisor.h"
#include "home_hud.h"
#ifndef HW
#define HW(a) (a)                             /* tools/home_hud_test.py puts its own memory here */
#endif

void hsvHud7(int (*pmRead)(uint8_t), unsigned cause)
{
    volatile HsvLink *L = (volatile HsvLink *)HW(HSV_LINK_BASE);
    volatile HsvHud *m = (volatile HsvHud *)HW(HSV_LINK_BASE + HSV_HUD_OFFSET);
    hsvSoundPress(m, L->a7p.powerAllowed, cause);
    const bool select = !(*(volatile uint16_t *)HW(0x04000130) & 4u);
    if (cause & 0x40u) {
        m->wait = 1;
        m->press = select ? HSV_HUD_SELECT : 0;
    } else if ((cause & 8u) && L->a7.phase == HSV_A7_IDLE) L->a7.phase = HSV_A7_HUD | 1u;     /* the power button went down: the ARM9 is told at its next blank (step) */
    if (!(m->wait | m->press | select)) return;
    if (m->sessions != L->a9.sessions) {              /* a visit of Home may have moved them: its last sample */
        m->sessions = L->a9.sessions;
        m->volume = L->status.volume; m->light = L->status.brightness;
    }
    if (m->wait ? hsvHudLook(m, pmRead) : (m->pictures & 1) && hsvHudLight(m, pmRead, select)) L->a7.phase = HSV_A7_REQUEST;
    if ((m->wait | m->press) && L->a7p.powerCooldown < 3u) L->a7p.powerCooldown = 3;
}
