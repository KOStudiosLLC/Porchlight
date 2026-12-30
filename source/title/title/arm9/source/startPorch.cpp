// The porch goes on through this program. On a new card boot.nds has shown it already and needs what this program makes once (the copies
// of the system files, the region, the settings); it lies in main memory with its own code (porchPlace.h) and moves on from the vertical
// blank here. When all is made, this program opens the menu itself, by boot.nds's own rules and in its way: startDirect.cpp is that
// very file (startTitle.cpp). Whoever wants the screens before that calls porchLetGo() first: runGraphicIrq() does.
#include <nds.h>
#include "start_picture.h"
#include "start_direct.h"
#include "startPorch.h"
#include "../../../booter/arm9/source/startPicture.h"
#include "../../../booter/arm9/source/startWait.h"
#include "../../../booter/arm9/source/startIntro.h"

extern "C" {
StartScreens startFound;			// boot.nds has noted what it found
void __real_initSystem(void);
void __real_irqInit(void);
void __real_vramDefault(void);
}
static bool comes, runs;			// comes: until the scene is ours
extern "C" char *fake_heap_end;		// memory for this program ends below the scene as long as that is on
static char *heapEnd;

static void tick(void) { PORCH_HEAD->step(); }

// As porch.c leaves it for a program that starts: one word does for all lines (porchKeep), until the first step writes everything again.
static void stands(void) {
	const PorchHand *const h = &PORCH_HAND->h;
	startPictureBanks();
	for (int e = 0; e < 2; e++) {
		vu32 *const io = (vu32 *)(0x04000000 + 0x1000 * e);
		for (int i = 2; i < 22; i++) io[i] = h->regs[e][i];
		*(vu16 *)((u32)io + 0x6C) = h->regs[e][27];
		io[0] = h->regs[e][0];
	}
}
// startBlack.s: this program's start-up, which clears the display's registers, all video memory and the banks. Its first part takes a
// few lines and is done in the blank; then everything is back (irqInit is the next it calls), and video memory is left alone.
extern "C" __attribute__((used, externally_visible)) int startPorchComes(void) { return startThroughMarked(); }
extern "C" __attribute__((used, externally_visible)) void startPorchSystem(void) {
	comes = true;
	heapEnd = fake_heap_end;
	fake_heap_end = (char *)PORCH_PLACE;
	while (REG_VCOUNT == 192);
	while (REG_VCOUNT != 192);
	__real_initSystem();
	START_PICTURE_MARK[0] = START_PICTURE_MARK[1] = 0;
	comes = false;
	while (REG_VCOUNT != 192);
	tick();
	runs = true;
	irqSet(IRQ_VBLANK, tick);
	irqEnable(IRQ_VBLANK);
}
extern "C" __attribute__((used, externally_visible)) void __wrap_irqInit(void) {
	if (comes) stands();
	__real_irqInit();
}
extern "C" __attribute__((used, externally_visible)) int startPorchKeeps(void) { return comes; }

bool startWaitRuns(void) { return runs; }
int startWaitNumber(void) { return PORCH_HAND->number; }
void startWaitStop(void) {
	if (!runs) return;
	irqDisable(IRQ_VBLANK);
	while (REG_VCOUNT == 192);		// not by an interrupt: a crash comes here with none
	while (REG_VCOUNT != 192);
	PORCH_HEAD->keep();			// it stands by itself for as long as it takes; the next step goes on from there
}

// Out into black, and the screens are as this program's start-up leaves them otherwise.
void porchLetGo(void) {
	if (!runs) return;
	startWaitStop();
	for (int i = 1; i <= 16; i++) {
		while (REG_VCOUNT != 191);
		while (REG_VCOUNT != 192);
		REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0x8000 | i;
	}
	runs = false;
	fake_heap_end = heapEnd;
	DMA0_CR = 0;				// the scene's word a line
	for (int e = 0; e < 2; e++) for (int i = 2; i < 22; i++) ((vu32 *)(0x04000000 + 0x1000 * e))[i] = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	__real_vramDefault();
	VRAM_H_CR = VRAM_I_CR = 0;
	REG_DISPCNT = REG_DISPCNT_SUB = 0x10000;
	lcdMainOnTop();				// as the library starts; the porch has the first engine below
	REG_MASTER_BRIGHT = REG_MASTER_BRIGHT_SUB = 0;
	irqEnable(IRQ_VBLANK);
	irqSet(IRQ_VBLANK, 0);
}

// Whoever writes a text wants the screens
extern "C" PrintConsole *__real_consoleDemoInit(void);
extern "C" __attribute__((used, externally_visible)) PrintConsole *__wrap_consoleDemoInit(void) {
	porchLetGo();
	return __real_consoleDemoInit();
}

// What boot.nds's file asks of the picture and the logo. There is only the one that came with it, and no other way than on.
bool startPictureWhole(void) { return runs; }
int startPictureNumber(int) { return PORCH_HAND->number; }
void startPictureShow(int, u32 theme, u32 length) {
	startWaitStop();
	runs = false;
	fake_heap_end = heapEnd;			// the boot stub goes there
	PORCH_HAND->theme = theme;
	PORCH_HAND->length = length;
	DC_FlushAll();
	START_PICTURE_MARK[0] = START_PICTURE_WORD;
	START_PICTURE_MARK[1] = ~START_PICTURE_WORD;
}
bool startIntroThere(const StartIntros *, bool) { return false; }
bool startIntroShow(u16, u16, bool) { return false; }
void screensToWhite(void) {}
void screensToBlack(void) { porchLetGo(); }
void startWaitEnd(void) { porchLetGo(); }
