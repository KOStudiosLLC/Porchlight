/* voice.h: the piece itself. Built by the Makefile here into voice.bin, for the ARM7, wherever it will lie: no variables of its own. */
#include "voice.h"
extern const uint8_t voiceFile[], voiceEnd[], voiceHead[];
__attribute__((section(".step"), used, noinline)) static void step(Voice *v)
{
    const uint32_t told = v->home && *v->home ? *v->home : v->word;
    if (v->home) *(volatile uint16_t *)0x04000304 |= 1;          /* a request sent twice has switched the sound's power off, as for a paused game; none is paused here. The way back writes the word the loader had */
    if (!told) return;
    if ((told >> 18 & 15) == BS_SAY_HUSH) { bsHush(&v->state); return; }  /* the word stands: a picture at a time to nothing */
    if (!v->state.all) v->state.t = v->from;                    /* the scene may have been on for a while */
    if (bsOthers(&v->state)) v->rang = v->state.t;
    bsWord(&v->state, (const BsFile *)((const uint8_t *)v + v->file), told, v->all);
}
__asm__(".section .head, \"a\"\n .global voiceHead\nvoiceHead:\n"
        ".word 0x31494F56, voiceEnd - voiceHead, step - voiceHead, voiceFile - voiceHead\n .space 80\n"
        ".section .file, \"a\"\n .balign 4\n .global voiceFile\nvoiceFile:\n .incbin \"V1.snd\"\n .balign 4\n");
