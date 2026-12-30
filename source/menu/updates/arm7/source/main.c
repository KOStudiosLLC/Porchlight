// The ARM7 of the updates program: the library's own services and one thing more. A radio that hangs keeps this processor from ever ending the program in
// the ordinary way (its wireless service waits for "stopped"). For that the ARM9 may order a restart of the whole console, taken by a thread of its own that
// stands before every other but the power button's.
#include <calico.h>
#include <nds.h>
#include "../../arm9/source/restart.h"

static Thread s_thread;
static alignas(8) u8 s_stack[1024];
static Mailbox s_box;
static u32 s_slots[2];

static int restartMain(void *arg) {
	(void)arg;
	for (;;) if (mailboxRecv(&s_box) == UPDATES_RESTART && systemIsTwlMode()) mcuIssueReset();
	return 0;
}

int main(void) {
	envReadNvramSettings();
	keypadStartExtServer();
	lcdSetIrqMask(DISPSTAT_IE_ALL, DISPSTAT_IE_VBLANK);
	irqEnable(IRQ_VBLANK);
	rtcInit();
	rtcSyncTime();
	pmInit();
	blkInit();
	touchInit();
	touchStartServer(80, MAIN_THREAD_PRIO);
	mailboxPrepare(&s_box, s_slots, 2);
	threadPrepare(&s_thread, restartMain, NULL, &s_stack[sizeof s_stack], 0x01);
	threadStart(&s_thread);
	pxiSetMailbox((PxiChannel)UPDATES_RESTART_CHANNEL, &s_box);
	wlmgrStartServer(MAIN_THREAD_PRIO - 8);
	while (pmMainLoop()) threadWaitForVBlank();
	return 0;
}
