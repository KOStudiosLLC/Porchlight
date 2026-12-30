// Two gaps in Calico's interrupt handler of the SD card and Wi-Fi controllers.
//
// It looks once: first whether a block of data is there, last whether the command was
// answered. Data that comes in between finds the controller's line still up from the answer,
// so the line never falls, no new interrupt follows, and the transfer waits for good. With
// the Wi-Fi chip that stopped the menu's start-up and with it every later exit
// (_wlmgrPmEventHandler waits for the manager). So the handler runs again while anything it
// would serve still stands.
//
// And it calls a transfer done with its last block; "data end" follows by itself. When that
// comes before the waiting thread has run, the handler adds it to the finished result, and a
// good transfer counts as failed. So a finished transfer is hidden from it.
#include <calico/types.h>
#include <calico/system/mailbox.h>
#include <calico/dev/tmio.h>
#include <calico/dev/tmio_regs.h>

void __real_tmioIrqHandler(TmioCtl* ctl);

#define REG(off) (*(volatile u16*)(ctl->reg_base + (off)))

// What the handler takes from the two status words for a command, and for the card itself.
#define COMMAND_LOW  (TMIO_STAT_CMD_RESPEND | TMIO_STAT_CMD_DATAEND)
#define COMMAND_HIGH 0x807f
#define CARD_LOW     (TMIO_STAT_PORT0_REMOVE | TMIO_STAT_PORT0_INSERT)
#define FIFO16_HIGH  ((TMIO_STAT_FIFO16_RECV | TMIO_STAT_FIFO16_SEND) >> 16)
#define FIFO32       (TMIO_CNT32_STAT_RECV | TMIO_CNT32_STAT_NOT_SEND)

static bool standing(TmioCtl* ctl)
{
	if (REG(TMIO_SDIO_STAT) & ~REG(TMIO_SDIO_MASK) & 1) return true;

	unsigned low = REG(TMIO_STAT) & ~REG(TMIO_MASK);
	if (low & CARD_LOW) return true;
	if (!ctl->cur_tx) return false;

	unsigned open = ~REG(TMIO_MASK + 2);
	unsigned high = REG(TMIO_STAT + 2) & open;
	if ((low & COMMAND_LOW) || (high & COMMAND_HIGH)) return true;
	if (!ctl->num_pending_blocks) return false;
	if (open & FIFO16_HIGH) return (high & FIFO16_HIGH) != 0;

	unsigned fifo = REG(TMIO_CNT32) ^ TMIO_CNT32_STAT_NOT_SEND;
	return (fifo & (fifo >> 3) & FIFO32) != 0;
}

static void once(TmioCtl* ctl)
{
	TmioTx* tx = ctl->cur_tx;
	bool finished = tx && !(tx->status & TMIO_STAT_CMD_BUSY);
	if (finished) {
		// Nobody waits for these any more; the next command clears them as well.
		REG(TMIO_STAT) = (u16)~COMMAND_LOW;
		REG(TMIO_STAT + 2) = (u16)~COMMAND_HIGH;
		ctl->cur_tx = NULL;
	}
	__real_tmioIrqHandler(ctl);
	if (finished) ctl->cur_tx = tx;
}

void __wrap_tmioIrqHandler(TmioCtl* ctl)
{
	// Every condition in standing() is one that a pass takes away. The count is only there so
	// that a chip that behaves otherwise cannot keep the ARM7 in here.
	unsigned left = 1024;
	do once(ctl); while (--left && standing(ctl));
}
