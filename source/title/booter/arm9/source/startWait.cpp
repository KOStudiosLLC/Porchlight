// The porch while the card is at work. See startWait.h.
#ifdef START_PICTURE
#include <nds.h>
#include <stdio.h>
#include "start_picture.h"
#include "startPicture.h"
#include "startWait.h"

static volatile bool runs;
static int number;

#ifdef START_WAIT_LOG
// For an emulator: how many lines a step takes, once a second.
static void measured(u32 from) {
	static u32 most, all, count;
	const u32 now = REG_VCOUNT, took = (now + 263 - from) % 263;
	if (took > most) most = took;
	all += took;
	if (++count < 60) return;
	char line[64];
	snprintf(line, sizeof line, "T9 WAIT step %lu of 263 lines, at most %lu\n", (unsigned long)(all / count), (unsigned long)most);
	nocashMessage(line);
	most = all = count = 0;
}
#endif

static void tick(void) {
#ifdef START_WAIT_LOG
	const u32 from = REG_VCOUNT;
#endif
	PORCH_HEAD->step();
#ifdef START_WAIT_LOG
	measured(from);
#endif
}

bool startWaitRuns(void) { return runs; }
int startWaitNumber(void) { return number; }

void startWaitBegin(void) {			// from the vertical blank's own interrupt too
	if (runs || !startPictureWhole()) return;
	number = startPictureNumber(0);
	startPictureSet(number);
	irqSet(IRQ_VBLANK, tick);
	runs = true;
	irqEnable(IRQ_VBLANK);
}

void startWaitStop(void) {
	if (!runs) return;
	swiWaitForVBlank();
	irqDisable(IRQ_VBLANK);
}

void startWaitEnd(void) {
	if (!runs) return;
	startWaitStop();
	for (int i = 1; i <= 16; i++) {
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT != 192);
		REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x8000 | i;
	}
	DMA0_CR = 0;				// the scene's word a line
	BG_PALETTE[0] = BG_PALETTE_SUB[0] = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	runs = false;
}
#endif
