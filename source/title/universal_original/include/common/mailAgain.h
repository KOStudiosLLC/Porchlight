#pragma once
#include <nds.h>

/* The handler of the mailbox (libnds, fifosystem.c) looks whether a message is whole and says only after that, with the interrupts on, that it
 * has finished. The rest of a message that comes in between is put away and looked at by nobody: the ARM9 waits for the card for ever. So the
 * handler runs once more at every picture. (nds-bootstrap's retail/arm7/source/main.c has the same) */
extern struct IntTable irqTable[];
static inline void mailAgain(void) {
	for (const struct IntTable* i = irqTable; i->mask; i++) {
		if (i->mask != IRQ_FIFO_NOT_EMPTY) continue;
		const int ime = enterCriticalSection();	// as an interrupt finds it
		i->handler();
		leaveCriticalSection(ime);
		return;
	}
}
