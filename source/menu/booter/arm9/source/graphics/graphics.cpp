// What the screens show between this program and one that has no scene: a single colour, with nothing on it.
#ifdef START_PICTURE
#include <nds.h>
#include "graphics.h"

static void nothing(void) {}
static void clean(void) {
	irqSet(IRQ_VBLANK, nothing);	// first, or the porch would go on
	irqEnable(IRQ_VBLANK);			// startWaitEnd() leaves it off, and the wait would never end
	swiWaitForVBlank();
}
// A program that begins with white screens comes next: they go there from black.
void screensToWhite(void) {
	enum { Steps = 6 };
	clean();
	for (int i = 1; i <= Steps; i++) {
		BG_PALETTE[0] = BG_PALETTE_SUB[0] = 31 * i / Steps * 0x421;
		REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
		REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
		if (i < Steps) swiWaitForVBlank();
	}
}
// Or with black ones.
void screensToBlack(void) {
	clean();
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
}
#endif
