/* The keeper's first-processor entry: the pause of homeGuestHook.c, the same text the card engine of a DS-mode game runs. */
#include "home_lines.h"
#include "../../cardenginei/arm9/source/homeGuestHook.c"
#include "sv_watch.h"

const HsvCe9Link* kprCe9;
extern const HsvCe9Link kprNoCard;       /* k9_main.c */

/* Called by the card engine at each of its card reads, or at each interrupt the program switches on (irq) if it reads no card through the
 * engine (a DSi-only title, a game on a real card): the program has set its own interrupt handler by then.
 * And the place to look after the watch of the second engine's registers. The program's library writes its own exception handler into the
 * pointer while it starts, and from there to our next call a register's store would end there: so the watch waits for the end of that
 * start, the first card read or the first switching on of the vertical blank. */
void kpr9Install(const HsvCe9Link* ce9, u32 irq) {
	extern u32 kprWatchEntry[2];
	const bool started = ((irq | *(volatile u32*)0x04000210) & HGA_IRQ_VBLANK) != 0;  /* (its library sets the exception pointer before that) */
	if (!ce9) {
		/* Our place is the end of what the system library gives the title (home_keeper.h). At the first call, inside the
		 * library's own start (and again after the title has started itself anew), nothing of it is given yet. */
		volatile u32* const end = (volatile u32*)KPR_ARENA_HI;
		if (*end == KPR_ARENA_END && *(volatile u32*)KPR_ARENA_LO < KPR_BASE) *end = KPR_BASE;
		ce9 = &kprNoCard;
	}
	kprCe9 = ce9;
	homeVectorTake();
	extern u32 kprVector;
	if (kprVector) hsvWatchLend(kprVector, kprWatchEntry);
	else if (started && ((volatile HsvLink*)HSV_LINK_BASE)->a7.magic == HSV_LINK_MAGIC) hsvWatch(HSV_WATCH_DSI_BIOS | HSV_WATCH_SDK5, kprWatchEntry);
}
