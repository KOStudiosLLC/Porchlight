/* voice.h: the piece itself. Built by the Makefile here into voice.bin, for the ARM7, wherever it will lie: no variables of its own. */
#include "../common/include/home_supervisor.h"
#include "pill7.h"
extern const uint8_t voiceFile[], voiceEnd[], voiceHead[];
static int homes(uint8_t reg)                                  /* during Home's visit ce7 asks the chip, and only it */
{
    const volatile HomeGuestStatus *const s = &((const volatile HsvLink *)HSV_LINK_BASE)->status;
    return !(s->valid & HGA_STATUS_PM) ? -1 : reg & 1 ? s->brightness : s->volume;
}
__attribute__((section(".step"), used, noinline)) static void step(Voice *v)
{
    const uint32_t told = v->home && *v->home ? *v->home : v->word;
    if (v->home && told >> 22 != v->state.word) {               /* a new picture of Home's: the pill (pill7.h) */
        const uint32_t presses = ((const volatile HsvLink *)HSV_LINK_BASE)->status.volumePresses;
        if (presses != PILL->sessions) { PILL->sessions = presses; pillPress(); }
        pillLook(homes, told);
    }
    if (v->home) *(volatile uint16_t *)0x04000304 |= 1;          /* a request sent twice has switched the sound's power off, as for a paused game; none is paused here. The way back writes the word the loader had */
    if (!told) return;
    if ((told >> 18 & 15) == BS_SAY_HUSH) { bsHush(&v->state); return; }  /* the word stands: a picture at a time to nothing */
    if (!v->state.all) v->state.t = v->from;                    /* the scene may have been on for a while */
    if (bsOthers(&v->state)) v->rang = v->state.t;
    bsWord(&v->state, (const BsFile *)((const uint8_t *)v + v->file), told, v->all);
}
__asm__(".section .head, \"a\"\n .global voiceHead\nvoiceHead:\n"
        ".word 0x31494F56, voiceEnd - voiceHead, step - voiceHead, voiceFile - voiceHead\n .space 80\n"
        ".section .file, \"a\"\n .balign 4\n .global voiceFile\nvoiceFile:\n .incbin \"V1.snd\"\n .balign 4\n .text\n");
