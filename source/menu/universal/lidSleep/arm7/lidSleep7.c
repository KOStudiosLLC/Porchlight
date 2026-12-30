// The lid's real sleep, this processor's half (common/lidSleep.h has the order and the reasons).
#include <nds.h>
#include <calico/nds/arm7/gpio.h>
#include <calico/nds/arm7/i2c.h>
#include <calico/nds/arm7/mcu.h>
#include <calico/nds/arm7/pmic.h>
#include <calico/nds/arm7/rtc.h>
#include <calico/nds/arm7/spi.h>
#include "common/lidSleep.h"

#define LIGHTS (PMIC_CTRL_LCD_BL_BOTTOM | PMIC_CTRL_LCD_BL_TOP)
#define ENDS (IRQ_HINGE | IRQ_KEYPAD)   // what ends a stop: the lid; and should an opening ever be missed, a button

static volatile u32 asked;   // the ARM9's last word, set in the receive interrupt

bool lidSleep7Word(u32 word) {
	if (word != LID_SLEEP_MAY && word != LID_SLEEP_ASK && word != LID_SLEEP_OFF && word != LID_SLEEP_LIT) return false;
	asked = word;
	return true;
}
bool lidSleep7Asked(void) { const u32 word = asked; return word == LID_SLEEP_MAY || word == LID_SLEEP_ASK; }

static u8 more;              // LidSleepBy..., LidSleepWifiAway: of the last stop
static void say(unsigned kind, unsigned power, unsigned stops, unsigned why, unsigned gone) {
	pxiSend((PxiChannel)LID_SLEEP_PXI_CHANNEL, lidSleepWord(kind, power, stops, why, gone, more));
}
static bool waitFor(u32 word, unsigned ms) {
	for (; asked != word; --ms) {
		if (!ms) return false;
		threadSleep(1000);
	}
	return true;
}
static inline bool lidShut(void) { return (REG_RCNT_EXT & RCNT_EXT_HINGE) != 0; }

static u8 control(void) {
	spiLock();
	const u8 now = pmicReadRegister(PmicReg_Control);
	spiUnlock();
	return now;
}
static void setControl(u8 to) {
	spiLock();
	pmicWriteRegister(PmicReg_Control, to);
	spiUnlock();
}

// One stop. The power chip is read back in here, with nothing else running: what it says now is what holds while the console
// stands. 0 = a light reads as on, nothing stopped; 1 = the lid was open already; 2 = stopped, and something ended it.
static int stop(u8 *read) {
	int did = 0;
	i2cLock();
	spiLock();   // nobody is in the middle of a transfer
	const ArmIrqState st = armIrqLockByPsr();
	const u32 ime = REG_IME, ie = REG_IE, ie2 = REG_IE2;
	const u16 keys = REG_KEYCNT;
	REG_IME = 0;
	REG_IE = ENDS;
	REG_IE2 = 0;
	*read = pmicReadRegister(PmicReg_Control);
	more = REG_GPIO_WL & GPIO_WL_MITSUMI ? LidSleepWifiAway : 0;
	if (!(*read & LIGHTS)) {
		REG_KEYCNT = KEYCNT_IRQ_ENABLE | KEYCNT_IRQ_OR | KEY_A | KEY_B | KEY_SELECT | KEY_START;   // (L and R can be pressed with the lid shut)
		REG_IF = ENDS;           // the mark of an earlier opening. From here on an opening sets it again, and the stop ends at once.
		if (lidShut()) {
			REG_IME = 1;         // as the library does. Unlike there the processor itself takes no interrupt: no handler can eat the mark
			svcSleep();
			REG_IME = 0;
			const u32 by = REG_IF;
			more |= (by & IRQ_HINGE ? LidSleepByLid : 0) | (by & IRQ_KEYPAD ? LidSleepByButton : 0);
			did = 2;
		} else did = 1;
		REG_KEYCNT = keys;
		REG_IF = ENDS;           // nobody else may take it for an opening, or a press, of their own
	}
	REG_IE = ie;
	REG_IE2 = ie2;
	REG_IME = ime;
	armIrqUnlockByPsr(st);
	spiUnlock();
	i2cUnlock();
	return did;
}

u8 my_i2cReadRegister(u8 device, u8 reg);
static u8 battery(void) {
	i2cLock();
	const u8 now = my_i2cReadRegister(I2C_PM, McuReg_BatteryState);
	i2cUnlock();
	return now;
}
bool lidSleep7Card(bool (*answers)(void)) {
	// Whether its interrupt outlives the stop is not known. Left in the chip, a press could hold its line and swallow the next.
	i2cLock();
	const u8 kept = my_i2cReadRegister(I2C_PM, McuReg_IrqFlags);
	i2cUnlock();
	if (kept & (MCU_IRQ_PWRBTN_SHUTDOWN | MCU_IRQ_BATTERY_EMPTY)) mcuIssueShutdown();
	for (int tries = 5; tries; --tries) {   // the first command after the stop may fail for the clock's sake; a card that is out fails all
		if (answers()) return true;
		threadSleep(10000);
	}
	return false;
}

// The clock chip goes on while the console stands; every other clock stands with it.
static u32 second(void) {
	u8 now[3];
	rtcReadRegister(RtcReg_Time, now, sizeof(now));
	return now[0] | now[1] << 8 | now[2] << 16;
}

void lidSleep7Service(unsigned why, bool (*woken)(void)) {
	if (!lidSleep7Asked()) return;
	const bool only = asked == LID_SLEEP_MAY;
	asked = 0;
	more = 0;
	// Let go of while the console stands, the press would never end for the library, and the next program's start waits for that.
	if (!why && mcuGetPwrBtnState() == McuPwrBtnState_Begin) why = LidSleepWhyPower;
	if (why) { say(LidSleepNot, why >> 8, 0, why, 0); return; }
	if (only) { say(LidSleepCould, battery(), 0, 0, 0); return; }
	// The radio is off, but its start has selected the DSi's own Wi-Fi chip, and nobody puts that back. The library does at every
	// program's start: a stop with that chip in an undefined state is a hardware fault. The radio's next start selects it again.
	gpioSetWlModule(GpioWlModule_Mitsumi);
	say(LidSleepReady, 0, 0, 0, 0);
	if (!waitFor(LID_SLEEP_OFF, 500)) { say(LidSleepNot, 0, 0, LidSleepWhyLate, 0); return; }

	const u8 lit = control();
	setControl((lit & ~(LIGHTS | PMIC_CTRL_SOUND_ENABLE | PMIC_CTRL_LED_MASK)) | PMIC_CTRL_LED_BLINK_SLOW);
	u8 read = 0xFF;
	unsigned stops = 0, vain = 0, refused = 0;
	for (;;) {
		const u32 from = second();
		const int did = stop(&read);
		const bool lasted = second() != from;   // a lid that jitters in a bag, a night long, is no console that does not stop
		if (did == 2) ++stops;
		if (!did) refused = LidSleepWhyLight;
		else if (vain >= LID_STOPS_IN_VAIN) refused = LidSleepWhyReturns;
		if (refused) break;
		unsigned open = 0;
		while (open < LID_OPEN_MS && !lidShut()) { threadSleep(1000); ++open; }
		if (open >= LID_OPEN_MS) break;
		vain = open || lasted ? 0 : vain + 1;
		say(LidSleepStill, read, stops, 0, 0);
	}
	asked = 0;
	if (refused) say(LidSleepNot, read, stops, refused, 0);
	else {
		rtcSyncTime();   // the clock stood still with everything else
		say(LidSleepAwake, read, stops, 0, woken && woken());
	}
	waitFor(LID_SLEEP_LIT, 1000);   // whatever became of the ARM9: an open console gets its light
	asked = 0;
	setControl(lit & ~PMIC_CTRL_SOUND_ENABLE);
	setControl(lit);
	say(LidSleepLit, battery(), stops, 0, 0);
}
