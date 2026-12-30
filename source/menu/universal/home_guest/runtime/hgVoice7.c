// The ARM7's half of hgVoice7.h. For the SECOND processor, as hgPen7.c: the image stays as it is, the order lies in Home's own memory.
#include "hgVoice7.h"
#define REG16(a)   (*(volatile uint16_t *)(a))
#define REG32(a)   (*(volatile uint32_t *)(a))
#define SOUNDCNT   REG16(0x04000500u)
#define CAPTURES   REG16(0x04000508u)
#define POWER      REG16(0x04000304u)   /* bit 0: the mixer; off it holds still (the loader's hold, homeGuestService.c) */
#define ROUTE      REG16(0x04004700u)   /* bits 0-3: of eight, how much is this mixer's; the rest is the sound processor's, Home's */

HgVoice7 hgVoice7Order __attribute__((aligned(32)));

static void ring(uint32_t at, const volatile HgChannel7 *c)
{
	if (!c->control) return;
	REG32(at + 4) = c->source;
	REG32(at + 8) = c->timer;
	REG32(at + 12) = c->words;
	REG32(at) = c->control;
}

void hgVoice7(void)
{
	volatile HgVoice7 *const o = &hgVoice7Order;
	const uint32_t what = o->what;
	if ((what != HG_VOICE7_GOES && what != HG_VOICE7_ENDS) || hgVoice7Sum(o) != o->sum) return;
	o->what = 0;
	SOUNDCNT = 0;
	POWER |= 1u;
	SOUNDCNT = 0;
	for (uint32_t at = 0x04000400u; at < 0x04000500u; at += 16) { REG32(at) = 0; REG32(at + 8) = 0; }
	CAPTURES = 0;
	if (what == HG_VOICE7_ENDS) {
		ROUTE &= 0xFFF0u;
		POWER &= 0xFFFEu;
		return;
	}
	SOUNDCNT = 0x807Fu;
	ROUTE = (ROUTE & 0xFFF0u) | 8u;
	ring(0x04000430u, &o->voice);            // the third, as from the menu: the start's own first step leaves it alone (homeStart7.s)
	ring(0x04000440u, &o->click);
}
