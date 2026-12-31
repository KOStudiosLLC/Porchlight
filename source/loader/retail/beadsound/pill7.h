#pragma once
/* The ARM7's half of the level pill over the beads (voice.h): the same press and the same rule as in a running game (home_hud.h), in the last line of the
 * piece's room. Whoever has the ARM7 calls pillLook once a picture with its own way to the power chip, and pillPress where it reads what was pressed. */
#include "../common/include/home_hud.h"
#include "voice.h"
#define PILL ((volatile HsvHud *)PILL_PRESS)
static inline void pillPress(void) { PILL->press = *(volatile uint16_t *)0x04000130 & 4u ? 0 : HSV_HUD_SELECT; PILL->wait = 1; }
static __attribute__((noinline)) void pillLook(int (*read)(uint8_t), uint32_t told)
{
    if (!PILL->pictures) {                                     /* the levels before the first press */
        const unsigned volume = (unsigned)read(0x40), light = (unsigned)read(0x41);
        if (volume > 31u || light > 4u) return;
        PILL->volume = (uint8_t)volume; PILL->light = (uint8_t)light; PILL->pictures = 1;
    }
    if ((told >> 18 & 15) == BS_SAY_HUSH) return;              /* white already: it waits, and is the game's to show */
    if (PILL->wait) hsvHudLook(PILL, read);
    else hsvHudLight(PILL, read, !(*(volatile uint16_t *)0x04000130 & 4u));
}
