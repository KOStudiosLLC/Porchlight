#include "common/brightnessReport.h"
/*---------------------------------------------------------------------------------

	default ARM7 core

		Copyright (C) 2005 - 2010
		Michael Noland (joat)
		Jason Rogers (dovoto)
		Dave Murphy (WinterMute)

	This software is provided 'as-is', without any express or implied
	warranty.  In no event will the authors be held liable for any
	damages arising from the use of this software.

	Permission is granted to anyone to use this software for any
	purpose, including commercial applications, and to alter it and
	redistribute it freely, subject to the following restrictions:

	1.	The origin of this software must not be misrepresented; you
		must not claim that you wrote the original software. If you use
		this software in a product, an acknowledgment in the product
		documentation would be appreciated but is not required.

	2.	Altered source versions must be plainly marked as such, and
		must not be misrepresented as being the original software.

	3.	This notice may not be removed or altered from any source
		distribution.

---------------------------------------------------------------------------------*/
#include <nds.h>
#include <string.h>
#include <maxmod7.h>
#include <calico/nds/wlmgr.h>
// envReadNvramSettings() (v30). Reachable through <nds.h> already, but named
// explicitly, the same way wlmgr.h is above, so the dependency is visible.
#include <calico/nds/env.h>
// keypadStartExtServer() (v32), same reason: reachable through <nds.h>, but
// named explicitly so the dependency is visible.
#include <calico/nds/keypad.h>
#include "common/isPhatCheck.h"
#include "common/arm7status.h"
#include "common/picoLoader7.h"
#include "my_sdmmc_async.h"
#include "common/legacyFifoCompat.h"
#include "common/arm7Checkpoint.h"
#include "common/navHooks.h"
#include "common/lidSleep.h"


void my_touchInit();
void my_installSystemFIFO(void);

u8 my_i2cReadRegister(u8 device, u8 reg);
u8 my_i2cWriteRegister(u8 device, u8 reg, u8 data);

#define BIT_SET(c, n) ((c) << (n))

#define SD_IRQ_STATUS (*(vu32*)0x400481C)

// The ARM7 loop no longer halts on every vblank - it drains asynchronous card chunks
// instead - so the once-a-vblank housekeeping is gated on this rather than on the loop
// iterating. Stamped by the VBlank interrupt, which still runs at exactly 60Hz.
volatile u32 arm7Vblanks = 0;

volatile int timeTilVolumeLevelRefresh = 0;
static int soundVolume = 127;
static volatile bool soundStays = false;     // the launch sound rings on when this program ends
volatile int rebootTimer = 0;
volatile u32 status = 0;
static bool i2cBricked = false;
// The system's own thread reads this chip at every POWER and volume press, over this loop's reads (common/powerTapReply.h
// asks it what was pressed). Without its lock the two mixed: the press came out as another register's value, or not at all.
static u8 powerChipRead(u8 reg) { i2cLock(); const u8 value = my_i2cReadRegister(I2C_PM, reg); i2cUnlock(); return value; }
static void powerChipWrite(u8 reg, u8 value) { i2cLock(); my_i2cWriteRegister(I2C_PM, reg, value); i2cUnlock(); }

//static bool gotCartHeader = false;


//---------------------------------------------------------------------------------
void soundFadeOut(int step) {
//---------------------------------------------------------------------------------
	soundVolume -= step;
	if (soundVolume < 0) {
		soundVolume = 0;
	}
}

//---------------------------------------------------------------------------------
void ReturntoDSiMenu() {
//---------------------------------------------------------------------------------
	nocashMessage("ARM7 ReturnToDSiMenu");
	if (isDSiMode() && !i2cBricked) {
		i2cWriteRegister(0x4A, 0x70, 0x01);		// Bootflag = Warmboot/SkipHealthSafety
		i2cWriteRegister(0x4A, 0x11, 0x01);		// Reset to DSi Menu
	} else {
		u8 readCommand = readPowerManagement(0x10);
		readCommand |= BIT(0);
		writePowerManagement(0x10, readCommand);
	}
}

typedef void (*pico_loader_7_func_t)(void);

volatile bool reset_pico = false;

// ---- The lid (the menu's customSleep, arm9 main.cpp) --------------------------------
// The menu's own powerOff/powerOn(PM_BACKLIGHT_*) never reached the power chip on
// this runtime - libnds9's powerOn()/powerOff() (system.o) write the ARM9's POWCNT
// only, and do nothing at all for a power-chip bit - so a shut lid left both
// backlights on (found by the Settings lane). The menu asks here instead
// ('LIDC' and 'LIDO' on FIFO_USER_02), and this does what calico's own
// pmEnterSleep() does around a sleep: the power chip's control register is read,
// its two backlight bits are cleared, and on opening exactly the bits that were on
// are put back. Nothing touches the brightness level (DSi: MCU 0x41; DS Lite:
// PMIC 0x04), so the user's own brightness comes back as it was. The power chip is
// on the SPI bus, so the write happens in the main loop (SPI lock), not in the
// FIFO handler. Latest request wins: a close and an open that both arrive before
// the loop gets to them leave the backlights on.
#define LID_REQ_OFF 1
#define LID_REQ_ON  2
static volatile int lidBacklightRequest = 0;
static u8 lidBacklightsSaved = 0;
static bool lidBacklightsOff = false;
static void lidBacklightService(void) {
	const int req = lidBacklightRequest;
	if (!req) return;
	lidBacklightRequest = 0;
	const u8 ctl = readPowerManagement(PM_CONTROL_REG);
	const u8 bits = PM_BACKLIGHT_BOTTOM | PM_BACKLIGHT_TOP;
	if (req == LID_REQ_OFF && !lidBacklightsOff) {
		lidBacklightsSaved = ctl & bits;
		writePowerManagement(PM_CONTROL_REG, ctl & ~bits);
		lidBacklightsOff = true;
	} else if (req == LID_REQ_ON && lidBacklightsOff) {
		writePowerManagement(PM_CONTROL_REG, (ctl & ~bits) | lidBacklightsSaved);
		lidBacklightsOff = false;
	}
}

static void resetDSPico() {
	memset((void*)0x40000B0, 0, 0x30);

	REG_IME = IME_DISABLE;
	REG_IE = 0;
	REG_IF = ~0;

	pload_header7_t* header7 = (pload_header7_t*)0x06000000;
	// header7->dldiDriver = (void*)0x037F8000;
	((pico_loader_7_func_t)header7->entryPoint)();
}

static volatile u32 lightsRequest = 0;	// 'LT', then the power chip's registers 0x30 (WiFi light) and 0x63 (power light's colour)
// The restart into the System Menu writes to the power chip, and that takes a lock: asked for in the receive interrupt while
// the main loop held the lock, it stopped for good (white after "Leave to System Menu"). The main loop does it.
static volatile bool returnRequest = false;
// From the moment a game is started ('PWRG') a press of POWER is not for the menu any more, which would restart the console. It
// stays in the power chip, unread, until the loader takes it as the wish for Home. 'PWRM': the start came to nothing.
static volatile int powerFor = 0;
#define POWER_FOR_GAME 1
#define POWER_FOR_MENU 2
static void powerForService(void) {
	static int now = POWER_FOR_MENU;
	static u8 mode;
	const int whose = powerFor;
	powerFor = 0;
	if (!whose || whose == now || !isDSiMode() || i2cBricked) return;
	now = whose;
	if (whose == POWER_FOR_GAME) {
		irqDisable2(IRQ2_MCU);
		mode = powerChipRead(0x12);
		powerChipWrite(0x12, 1);   // the chip restarts nothing by itself
	} else {
		powerChipWrite(0x12, mode);
		powerChipRead(0x10);
		irqEnable2(IRQ2_MCU);
	}
}

static void menuValue32Handler(u32 value, void* data) {
	if (lidSleep7Word(value)) return;	// the lid's sleep: the main loop does it
	if ((value >> 16) == 0x4C54) { lightsRequest = value; return; }	// written in the main loop, never here
	switch (value) {
		case 0x4F434950: // 'PICO'
			reset_pico = true;
			break;
		case 0x4F444E53: // 'SNDO'
			for (int channel = 0; channel < 16; channel++) {
				SCHANNEL_CR(channel) &= ~SCHANNEL_ENABLE;
			}
			break;
		case 0x4344494C: // 'LIDC': the lid shut the menu - backlights off
			lidBacklightRequest = LID_REQ_OFF;
			break;
		case 0x4F44494C: // 'LIDO': the lid opened - backlights back as they were
			lidBacklightRequest = LID_REQ_ON;
			break;
		case 0x47525750: // 'PWRG'
			powerFor = POWER_FOR_GAME;
			break;
		case 0x4D525750: // 'PWRM'
			powerFor = POWER_FOR_MENU;
			break;
		default:
			returnRequest = true;
			break;
	}
}

//---------------------------------------------------------------------------------
void VblankHandler(void) {
//---------------------------------------------------------------------------------
	arm7Vblanks++;
	// v12 fix (native-sdk-svc-stack-rootcause-v11-20260917 follow-up -
	// see that packet's own RESULT.md for the full trace): rtcSyncTime()
	// used to be called here every vblank, copying old libnds's
	// resyncClock() cadence verbatim. That was itself the bug this whole
	// investigation traced: rtcSyncTime() -> rtcReadUnixTime() bit-bangs
	// the RTC over multiple registers, and Calico's real rtc.c
	// (_rtcSleepUsec()) issues a REAL BIOS SWI (svcWaitByLoop, SWI 3) for
	// every single bit - dozens of real SWI calls per read, all executed
	// from IRQ mode 60 times a second. The lead's own debugger trace
	// caught exactly one of these SWI dispatches getting its SVC-mode
	// stack slot clobbered by a nested nearby thread-context switch,
	// producing CPSR=0x17 with no hardware fault involved at all - the
	// same class of "not safe to call from inside a hardware IRQ
	// handler" problem this file's own next comment already correctly
	// identifies and avoids for fifoSendValue32()/pxiSendWithData()'s
	// mutex, just not previously applied here. Calico's own real design
	// does not need or expect rtcSyncTime() to run every vblank at all:
	// it does one real RTC read and then hands off to its own internal
	// 1Hz tick-based interpolator (_rtcUpdateTask) to keep unix_time
	// current in between - exactly matching Calico's own real reference
	// example (examples/nds/pxi/arm7/source/template.c: rtcInit() then
	// rtcSyncTime(), once, in ordinary thread-mode startup) already cited
	// by this file's own comment near rtcInit() below. Moved there
	// verbatim, not removed - see that call site's own comment.
	// What a hook sends (navHook7Frame) is sent from the main loop's
	// housekeeping block below, NOT here: this modern candidate's
	// fifoSendValue32() now goes through Calico's real pxiSendWithData(),
	// which takes a real cooperative-threading mutex (s_pxiSendMutex,
	// calico's own pxi.c) - safe to call from ordinary code, but NOT safe
	// to call from inside a hardware IRQ handler like this one (a
	// contended mutex would try to block/reschedule with no thread
	// context to return to). The legacy candidate's own identical-looking
	// call here was safe only because ITS fifoSendValue32() used the old,
	// non-blocking classic FIFO hardware push directly - copying that
	// call site verbatim into this modern transport would have been a
	// real, newly-introduced bug, caught and avoided here rather than
	// carried over.
	// FIFO_USER_01: 1 = a launch fades the sound out (it stays faded); 0 = a
	// launch refused before the hand-over takes the fade back (arm9 main.cpp,
	// launchRefusedBackToMenu), and the volume comes back up as it went down.
	// 3 = the launch sound rings on into the loader (arm9 sound.cpp, launchStays): no fade, and the end of main() leaves its channel alone.
	static int soundFading = 0;
	while (fifoCheckValue32(FIFO_USER_01)) {
		soundFading = fifoGetValue32(FIFO_USER_01);
		soundStays = soundFading == 3;
		if (soundStays) soundFading = 0;
	}
	if (soundFading) {
		soundFadeOut(soundFading == 2 ? 12 : 3);   // 2: quickly, the hand-over is near
	} else if (soundVolume < 127) {
		soundVolume = soundVolume > 124 ? 127 : soundVolume + 3;
	}
	REG_MASTER_VOLUME = soundVolume;
}

volatile bool exitflag = false;

//---------------------------------------------------------------------------------
void powerButtonCB() {
//---------------------------------------------------------------------------------
	exitflag = true;
}

// setPowerButtonCB() (old libnds, a bare function-pointer registration) is
// gone; the real modern replacement is calico/nds/pm.h's
// pmAddEventHandler(), which takes a caller-owned PmEventCookie node and a
// (void*, PmEvent) callback instead of a single power-button-specific one.
// PmEvent_OnReset's own doc comment ("The application is exiting") is the
// closest real match to the old power-button-press exit signal; the other
// two events (PmEvent_OnSleep/OnWakeup, lid close/open) are deliberately
// NOT treated as exit here, since they were never what the old callback
// fired for. Best-confirmed mapping from the real header, not a guess at
// an invented API - flagged here since it has not been exercised on
// hardware.
static PmEventCookie s_powerEventCookie;
static PmEventCookie *soundPmCookie = NULL;   // the sound server's own
static void onPmEventNothing(void *user, PmEvent event) { (void)user; (void)event; }
static void onPmEvent(void *user, PmEvent event) {
	(void)user;
	if (event == PmEvent_OnReset) powerButtonCB();
}

#if MENU_POWER_TAP_REPLY
// HUD spec step 7 (common/powerTapReply.h): a POWER tap is answered by the
// menu ("huh?"), never by leaving it. Only two of Calico's power chip handlers
// are replaced, after pmInit() installed its defaults; the hold/shutdown and
// battery-empty handler (mcuIssueShutdown) is never touched.
#include "common/powerTapReply.h"
static volatile u32 s_powerTaps = 0;       // written by the MCU thread only
static PowerTapArm7 s_powerTap;            // the main loop's side
static u32 s_powerTapsDropped = 0;         // the main loop's too: taps nobody shall answer (the lid was shut)
// Begin: no reset request. The main loop sees the chip deciding through
// mcuGetPwrBtnState() and stays off I2C until it has decided.
static void powerTapOnBegin(unsigned irq_mask) { (void)irq_mask; }
// Tap (released before the hold delay): counted, sent from the main loop.
static void powerTapOnTap(unsigned irq_mask) { (void)irq_mask; s_powerTaps = s_powerTaps + 1; }
static void powerTapInstall(void) {
	if (!isDSiMode()) return;              // the DSi power chip only
	// For M4: the chip's own tap/hold delays and config, read once, never written.
	s_powerTap.registers = i2cReadRegister(I2C_PM, McuReg_PwrBtnTapDelay)
	                     | (u32)i2cReadRegister(I2C_PM, McuReg_PwrBtnHoldDelay) << 8
	                     | (u32)i2cReadRegister(I2C_PM, McuReg_Config) << 16;
	if (!(s_powerTap.registers >> 16 & 1)) powerChipWrite(0x12, 1);   // the console's own start leaves it so; else the chip restarts at a tap before anybody is asked
	mcuIrqSet(MCU_IRQ_PWRBTN_BEGIN, powerTapOnBegin);
	mcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);
}
// Once per VBlank: send a changed count; return whether to stay off I2C.
static int powerTapService(void) {
	u32 msg[2];
	const int n = powerTapArm7Service(&s_powerTap, s_powerTaps - s_powerTapsDropped, msg);
	for (int i = 0; i < n; ++i) pxiSend((PxiChannel)POWER_TAP_PXI_CHANNEL, msg[i]);
	return isDSiMode() && powerTapArm7Quiet(&s_powerTap, mcuGetPwrBtnState() == McuPwrBtnState_Begin);
}

#endif
// The volume pill's end bump (owner decision D5, HUD spec 4.4 "press past the
// limit"). The level alone cannot show a press at an end: 0x40 stays at 31 (or
// 0x41 at 4) and nothing changes. The power chip raises its volume-button
// interrupt for the press itself (melonDS: for every press, at an end too;
// hardware: HUD measurement M2). Whether the level has moved by then is written
// down nowhere: so after a press both are read for LevelWait blanks, and what
// moves is told the moment it does, SELECT held or not. A press that has moved
// neither the volume (0x40) nor the backlight (0x41) by the last of them was at
// an end: it is counted into the status word's VOLEND bits and sent at once. The
// ARM9 tells volume from brightness by SELECT, and the direction by which end it
// is at. That there was a press is told first: a SELECT held for it opens no menu.
#define LevelWait 6
static u8 s_levelWait = 0;                 // so many blanks more, this one too (counted down behind the brightness, in main)
static volatile u32 s_volumePresses = 0;   // written by the MCU thread only
static void volumeButtonOnPress(unsigned irq_mask) { (void)irq_mask; s_volumePresses = s_volumePresses + 1; }
static void volumeEndInstall(void) {
	if (isDSiMode()) mcuIrqSet(MCU_IRQ_VOLBTN, volumeButtonOnPress);   // the DSi power chip only
}
// Once per VBlank, while I2C may be used. `volume`/`backlight`: the levels at the
// last press (0xFF: not read yet).
static void volumeEndService(u32 *seen, u8 *volume, u8 *backlight) {
	static bool moved;
	const u32 presses = s_volumePresses;
	if (presses != *seen) {
		*seen = presses;
		s_levelWait = LevelWait; moved = false;
		fifoSendValue32(FIFO_USER_04, BRIGHTNESS_REPORT_PRESSED);
	}
	if (!s_levelWait) return;
	const u8 v = powerChipRead(I2CREGPM_VOL), b = powerChipRead(0x41);
	const bool louder = v != *volume, end = !louder && b == *backlight && !moved && s_levelWait == 1;
	if (louder || end) {
		status = (status & ~VOL_MASK) | ((v << VOL_OFF) & VOL_MASK);
		if (end) status = (status & ~VOLEND_MASK) | ((status + (1u << VOLEND_OFF)) & VOLEND_MASK);
		fifoSendValue32(FIFO_USER_03, status);
	}
	moved = moved || louder || b != *backlight;
	*volume = v; *backlight = b;
}
// The lid is open again and everything runs; lights and sound are still off (my_lidSleep.c). What the ARM9 draws its first
// lit page from is sent here: the battery of now, and whether the card is still the one it knows.
static bool lidWoken(void) {
	const bool out = (SD_IRQ_STATUS & BIT(3)) != 0;   // (asking the card clears it)
	const bool gone = !lidSleep7Card(my_sdmmc_sdcard_answers) || out;
#if MENU_POWER_TAP_REPLY
	s_powerTapsDropped = s_powerTaps - s_powerTap.sent;   // POWER tapped on a shut console is not for the menu
#endif
	if (gone) status = (status & ~SD_MASK) | ((1 << SD_OFF) & SD_MASK);
	status = (status & ~BAT_MASK) | ((powerChipRead(I2CREGPM_BATTERY) << BAT_OFF) & BAT_MASK);
	fifoSendValue32(FIFO_USER_03, status);
	return gone;
}
static unsigned lidWhyNot(void) {
	if (!isDSiMode() || i2cBricked || !my_sdmmc_async_allowed()) return LidSleepWhyConsole;
	const unsigned radio = navHook7Busy();
	return radio ? radio << 8 | LidSleepWhyRadio : 0;
}
//---------------------------------------------------------------------------------
int main() {
//---------------------------------------------------------------------------------
	//nocashMessage("ARM7 main.c main");

	// Bounded diagnostic instrumentation (boot-state-review/RESULT-
	// SD4936.md follow-up - see common/arm7Checkpoint.h's own comment
	// for the full rationale, including why init is a separate,
	// explicit, one-time call rather than lazy-initialized on first
	// use). Literally the first two statements, ahead of everything
	// else, including legacyFifoCompatInit() below.
	arm7CheckpointInit();
	arm7Checkpoint(Arm7Checkpoint_MainEntry);

	// Lead-flagged gap, fixed: legacyFifoCompatInit() existed (declared,
	// defined) but was never actually CALLED anywhere in this project -
	// meaning every one of this project's own FIFO_USER_01..04/06 channels
	// had no PXI receive handler installed at all, silently dropping
	// every message on all of them, not just the poll-only ones the
	// lead's earlier review caught. Called here as literally the first
	// statement in main(), on both cores (see mainAll.cpp for the ARM9
	// side), so each core installs its own receivers before it can
	// possibly send anything itself. This does not by itself guarantee
	// the OTHER core's receiver is ready before this core's very first
	// send (that would need a real pxiWaitRemote() per channel, not added
	// here - see modern-toolchain/RESULT.md for why); it is safe in
	// practice for every channel actually still exercised in this build
	// because none of them are one-shot startup handshakes any more
	// (FIFO_PM's old one-shot ARM9->ARM7 send was replaced with a direct
	// pmSetSleepAllowed() call below - see mainAll.cpp - and every
	// remaining sender is a periodic/self-healing one, e.g. FIFO_USER_06
	// once per vblank).
	legacyFifoCompatInit();
	navHook7Start();
	arm7Checkpoint(Arm7Checkpoint_AfterFifoCompat);

	// v30 fix - the one deliberate change in this packet. See the longer
	// note at the old readUserSettings() site below for what was wrong.
	// Placement, from evidence rather than convenience:
	//
	// - Calico's own stock ARM7 core (calico/bin/ds7_maine.elf, the exact
	//   binary a stock program links) runs this as the very
	//   first call in its own main(), at 0x037f8002, ahead of
	//   keypadStartExtServer/rtcInit/pmInit/touchInit. So it needs none of
	//   those: Calico's crt0 has the SPI bus usable before main().
	// - It is put AFTER legacyFifoCompatInit() and not before it because
	//   this file's own invariant (see the comment above) is that both
	//   cores install their PXI receivers before anything that can block.
	//   envReadNvramSettings() can block - it takes Calico's shared SPI
	//   mutex and calls nvramWaitReady() - so running it first would open
	//   a window in which an ARM9 send on FIFO_USER_01/02/04 had no
	//   receiver. It sends nothing itself on those channels, so this
	//   ordering costs nothing and closes that window.
	// - It is still ahead of every other action in this function, which
	//   matters twice over: my_touchInit() below reads PersonalData for
	//   touch calibration, and isPhat() further down does its own NVRAM
	//   read - both now see settled, CRC-validated state, in the same
	//   order the pre-port tree had (readUserSettings() at main.c:160).
	// - It cannot disturb the two header words written just below: this
	//   call writes 0x70 bytes at 0x02FFFC80 (MM_ENV_USER_SETTINGS) plus
	//   3 bytes at 0x02FFFDA0, and those words live at 0x02FFFC36/38.
	//
	// Known, disclosed side effect: the 0x02FFFC80 block is refreshed from
	// firmware NVRAM, replacing whatever an earlier boot stage left there.
	// That is exactly what the working probe's stock ARM7 does and what
	// this project's own pre-port readUserSettings() did, so it is a
	// restoration and not a new behaviour - but it is a real write, named
	// here rather than left to be discovered.
	envReadNvramSettings();

	// v32 fix - the one deliberate change in this packet. X, Y and the lid
	// hinge are not in REG_KEYINPUT: they live in REG_RCNT_EXT (0x04000136,
	// the old REG_KEYXY), which only ARM7 can read. Calico's ARM9
	// keypadGetState() is keypadGetInState() | s_transferRegion->keypad_ext,
	// and the ONLY writer of that keypad_ext field (0x02FFFF6C) is this
	// server's own 4ms tick task on ARM7. touchStartServer() above does not
	// cover it - it relays touch only - so with this call missing ARM9's
	// scanKeys()/keysHeld() could never report KEY_X, KEY_Y or KEY_LID at
	// all, and main.cpp's own lid-close sleep path (customSleep(), gated on
	// keysHeld() & KEY_LID in bgOperations()) was unreachable on hardware.
	//
	// Placement is from stock evidence, not convenience: calico's own
	// default ARM7 core (calico/bin/ds7_maine.elf, the binary a
	// stock program links) calls this as the SECOND statement of its own
	// main() - envReadNvramSettings() at 0x037f8002, keypadStartExtServer()
	// at 0x037f8006 - ahead of its VBlank/DISPSTAT setup, rtcInit, pmInit
	// and touchStartServer. Mirrored here exactly.
	//
	// Cannot collide with anything this core already does, checked against
	// the stock disassembly rather than assumed: the whole server is one
	// MMIO read of 0x04000136 plus one strh into main RAM. It installs no
	// IRQ handler, creates no thread (so no priority to pick), and sends
	// nothing over PXI - so it cannot touch this project's own IRQ
	// handlers or its legacyFifoCompat FIFO_USER_01..06 channels. It masks
	// only RCNT_EXT bits 0/1/3/7 (X/Y/DEBUG/HINGE) and discards bit 6, so
	// my_touch.c's pen-down use of that same read-only register is
	// unaffected. Its 4ms cadence rides calico's existing tick task list,
	// already live on this core because rtcSyncTime() below starts its own
	// 1Hz task on it (calico rtc.c:122); tickInit() owns ARM7 Timer2/3,
	// which no source in this project touches.
	keypadStartExtServer();

	// Grab from DS header in GBA slot
	*(u16*)0x02FFFC36 = *(u16*)0x0800015E;	// Header CRC16
	*(u32*)0x02FFFC38 = *(u32*)0x0800000C;	// Game Code

	*(u32*)0x02FFFDF0 = REG_SCFG_EXT;

	// The channels of a game that Home closed may still be set up: without this they are heard as a burst
	// here when the menu is opened without main.srldr, whose ARM7 clears them the same way.
	dmaFillWords(0, (void*)0x04000400, 0x100);
	REG_SOUNDCNT |= SOUND_ENABLE;
	writePowerManagement(PM_CONTROL_REG, ( readPowerManagement(PM_CONTROL_REG) & ~PM_SOUND_MUTE ) | PM_SOUND_AMP );
	powerOn(POWER_SOUND);

	// CORRECTED in v30. readUserSettings() (old libnds) used to copy the
	// firmware user settings block out of NVRAM. It was removed here on
	// the belief that Calico's crt0 populates MM_ENV_USER_SETTINGS by
	// itself. That belief was wrong, and the real modern replacement is
	// envReadNvramSettings() (calico/nds/env.h), now called at the top of
	// main() - see that call site for the placement argument.
	//
	// Why it matters beyond PersonalData: the same call is the ONLY writer
	// of Calico's own EnvExtraInfo.nvram_offset_div8 (u16 at 0x02FFFDA0)
	// and .nvram_console_type (u8 at 0x02FFFDA2), documented in that header
	// as "maintained by calico". The saved Wi-Fi profiles are found from that
	// one field, so with it never written they were read from the wrong flash
	// offsets.
	ledBlink(0);

	// Modern-toolchain port: irqInit()/fifoInit() no longer exist at all
	// (confirmed absent from every installed libnds/Calico header, not
	// merely renamed) - Calico's own crt0 startup runs equivalent
	// initialization automatically before main() is ever reached, so
	// calling them is neither needed nor possible any more.
	// initClockIRQ() (old libnds) -> rtcInit() (calico/nds/arm7/rtc.h),
	// the real one-time RTC driver/IRQ setup call this project's own
	// initClockIRQ() used to wrap.
	rtcInit();
	// v12 fix: moved here from VblankHandler() (see that call site's own
	// comment for the full root-cause trace) - this is the one real
	// RTC read Calico's own design actually calls for, done once, here,
	// in ordinary thread-mode startup, exactly matching Calico's own
	// real reference example's call order (rtcInit() then rtcSyncTime()
	// before pmInit() - examples/nds/pxi/arm7/source/template.c). unix_time
	// stays current afterward via rtcSyncTime()'s own internal 1Hz
	// tick-based interpolator, with no further real RTC/BIOS-SWI traffic
	// needed at vblank cadence.
	rtcSyncTime();

	// Modern-toolchain fix (see modern-toolchain/RESULT.md's own note for
	// the full evidence chain): pmInit() was never called anywhere on this
	// core - confirmed absent from this entire file and every other ARM7
	// source in this project. ARM9's own crt0 (systemStartup(), weak,
	// confirmed by this project's own .map file to link straight from
	// libcalico_ds9.a's startup.crt0.o, not overridden here) calls
	// pmInit() automatically before this project's own ARM9 main() is
	// ever reached; pmInit()'s own real source (source/nds/pm.c, fetched
	// and read directly) ends with pxiWaitRemote(PxiChannel_Power), which
	// blocks (threadIrqWait(IRQ_PXI_SYNC)) until THIS core also brings up
	// its own PM PXI thread - which only happens if THIS core also calls
	// pmInit(). Without it, ARM9 deadlocks waiting on IRQ_PXI_SYNC before
	// this project's own ARM9 main() ever runs - independently reported
	// by name by a separate saved-thread register validation pass.
	// Position matches Calico's own real ARM7 example
	// (examples/nds/pxi/arm7/source/template.c: rtcInit()/rtcSyncTime(),
	// then pmInit(), then touchInit()/touchStartServer()) as closely as
	// this file's existing structure allows - inserted here, right after
	// rtcInit() and before the touch server below, without reordering any
	// other existing call in this function.
	pmInit();
	arm7Checkpoint(Arm7Checkpoint_AfterPmInit);
#if MENU_POWER_TAP_REPLY
	powerTapInstall();
#endif
	volumeEndInstall();

	my_touchInit();
	// Modern-toolchain addition: starts Calico's own native ARM7<->ARM9
	// touch relay (calico/nds/touch.h), which the physical probe in this
	// same packet gets for free from Calico's stock default ARM7 core
	// (it links no custom ARM7 code at all) but this project's own custom
	// ARM7 binary never had a reason to start before - see my_input.c's
	// own comment for the full removed-custom-relay rationale this
	// replaces. lyc (80) matches this file's own existing SetYtrigger(80)
	// below, preserving the same touch-sampling VCOUNT timing this
	// project already used; thread_prio (0x10) matches the same
	// WLMGR_DEFAULT_THREAD_PRIO-style convention used for mmInstall()
	// below, absent a more specific recommendation in touch.h itself.
	touchStartServer(80, 0x10);
	// mmInstall() no longer takes a FIFO channel (that entire concept is
	// gone - see legacyFifoCompat's own comment for what replaced it for
	// THIS project's own custom protocol; MaxMod's own transport is
	// Calico-internal now and needs nothing from this project). The
	// parameter is now a Calico thread priority for MaxMod's own server
	// thread - 0x10 matches Calico's own WLMGR_DEFAULT_THREAD_PRIO
	// convention (calico/nds/wlmgr.h), used here for lack of a more
	// specific recommendation in maxmod7.h itself.
	// mmInit() on ARM9 also requires Calico's sound-hardware service.
	// Its own handler for the end of the program stops all channels. It stands in the list between these two marks, if the server has
	// put it there by now; the end of main() takes it out.
	PmEventCookie before, after;
	pmAddEventHandler(&before, onPmEventNothing, NULL);
	soundStartServer(MAIN_THREAD_PRIO-0x10);
	pmAddEventHandler(&after, onPmEventNothing, NULL);
	if (after.next != &before && after.next->next == &before) soundPmCookie = after.next;
	pmRemoveEventHandler(&after);
	pmRemoveEventHandler(&before);
	navHook7Services();
	mmInstall(0x10);
	SetYtrigger(80);

	my_installSystemFIFO();
	arm7Checkpoint(Arm7Checkpoint_AfterInstallFifo);

	// IRQ_VCOUNT is no longer claimed by this project's own VcountHandler
	// (now a no-op - my_input.c's own comment has the full rationale):
	// touchStartServer(80, 0x10) above likely owns IRQ_VCOUNT internally
	// for Calico's own native touch-sampling relay (it takes the same lyc
	// VCOUNT trigger value this project used to drive VcountHandler with,
	// which is exactly what a VCOUNT-triggered touch sampler needs it
	// for). Registering our own handler on the same IRQ line here would
	// silently overwrite/hijack whichever one Calico installed, since
	// irqSet() only ever keeps the most recently registered handler per
	// line - left unclaimed rather than risk that.
	//
	// Modern-toolchain fix (source-backed, independently confirmed by a
	// live DISPSTAT7 memory read: 0x5062 has the VBlank IRQ-source-enable
	// bit clear despite REG_IE7's VBlank bit being set): calico/system/
	// irq.h's own irqEnable() only ever writes REG_IE (the CPU-level
	// interrupt mask) - confirmed by reading that header directly. It
	// does NOT touch REG_DISPSTAT, the separate LCD-level register that
	// must ALSO have its own per-source IRQ-enable bit set before the
	// hardware will ever assert IRQ_VBLANK at all. Calico's own real ARM7
	// example (examples/nds/pxi/arm7/source/template.c) calls
	// lcdSetIrqMask(DISPSTAT_IE_ALL, DISPSTAT_IE_VBLANK) before its own
	// irqEnable(IRQ_VBLANK) for exactly this reason; this file had no
	// such call anywhere (confirmed absent). Without it, VblankHandler()
	// below is correctly registered and enabled at the CPU level but is
	// never actually triggered by hardware, so arm7Vblanks never
	// increments, so this project's own vblank-gated housekeeping block
	// below (including FIFO_USER_03's periodic resend) never runs again
	// after the one-shot send above - not just delayed, permanently
	// stalled. Scoped to ONLY the VBlank DISPSTAT bit (lcdSetVBlankIrq()
	// is calico/nds/lcd.h's own real wrapper for
	// lcdSetIrqMask(DISPSTAT_IE_VBLANK, DISPSTAT_IE_VBLANK) - confirmed by
	// reading its inline definition directly), not DISPSTAT_IE_ALL like
	// the example: touchStartServer(80, 0x10) above is this project's own
	// real VCount-triggered touch-sampling relay (see this file's own
	// comment on that call), and IF it already configures its own
	// DISPSTAT VCount-IRQ-source bit internally (plausible - Calico's
	// touch API is documented as self-contained), a DISPSTAT_IE_ALL mask
	// here would clear that bit as a side effect. A VBlank-only mask
	// cannot touch VCount's bit either way, preserving whatever touch's
	// own setup already did there, regardless of call order relative to
	// touchStartServer() above.
	lcdSetVBlankIrq(true);
	irqSet(IRQ_VBLANK, VblankHandler);

	irqEnable( IRQ_VBLANK | IRQ_VCOUNT );

	pmAddEventHandler(&s_powerEventCookie, onPmEvent, NULL);

	if (isDSiMode() && REG_SCFG_EXT == 0) {
		u32 wordBak = *(vu32*)0x037C0000;
		*(vu32*)0x037C0000 = 0x414C5253;
		if (*(vu32*)0x037C0000 == 0x414C5253 && *(vu32*)0x037C8000 != 0x414C5253) {
			*(u32*)0x02FFE1A0 = 0x080037C0;
		}
		*(vu32*)0x037C0000 = wordBak;
	}

	if (isDSiMode() || REG_SCFG_EXT != 0) {
		const u8 i2cVer = powerChipRead(0);
		i2cBricked = (i2cVer == 0 || i2cVer == 0xFF);
	}

	u8 pmBacklight = readPowerManagement(PM_BACKLIGHT_LEVEL);

	// 01: Fade Out
	// 02: Return
	// 03: status (Bit 0: hasRegulableBacklight, Bit 1: scfgSdmmcEnabled, Bit 2: REG_SNDEXTCNT, Bit 3: isDSPhat, Bit 4: i2cBricked)


	// 03: Status: Init/Volume/Battery/SD
	// https://problemkaputt.de/gbatek.htm#dsii2cdevice4ahbptwlchip
	// Battery is 7 bits -- bits 0-7
	// Volume is 00h to 1Fh = 5 bits -- bits 8-12
	// SD status -- bits 13-14
	// Init status -- bits 15-18 (Bit 0 (15): hasRegulableBacklight, Bit 1 (16): scfgSdmmcEnabled, Bit 2 (17): REG_SNDEXTCNT, Bit 3 (18): isDSPhat, Bit 4 (19): i2cBricked)

	*(vu32*)0x4004820 = 0x8B7F0305;

	u8 initStatus = (BIT_SET(!!(REG_SNDEXTCNT), SNDEXTCNT_BIT)
									| BIT_SET(*(vu32*)0x4004820, SCFGSDMMC_BIT)
									| BIT_SET(!!(pmBacklight & BIT(4) || pmBacklight & BIT(5) || pmBacklight & BIT(6) || pmBacklight & BIT(7)), BACKLIGHT_BIT)
									| BIT_SET(isPhat(), DSPHAT_BIT)
									| BIT_SET(i2cBricked, I2CBRICKED_BIT));

	*(vu32*)0x4004820 = 0;

	status = (status & ~INIT_MASK) | ((initStatus << INIT_OFF) & INIT_MASK);
	// Modern-toolchain fix (boot-state-review/RESULT-PMINIT.md's own
	// finding: ARM9 live-spinning in fifoWaitValue32(FIFO_USER_03) inside
	// SystemDetails's ctor with g_ch[User2] empty, while THIS core is
	// already past this exact send). legacyFifoCompat.h's own design
	// comment already named the real gap and explicitly did not close it:
	// "that would need a real pxiWaitRemote() per channel, not added
	// here... it is safe in practice... because none of them are one-shot
	// startup handshakes any more" - false for FIFO_USER_03 specifically,
	// since SystemDetails's ctor treats its FIRST value as a genuine,
	// must-arrive, blocking startup handshake (fifoWaitValue32() spins
	// forever, not just until the next of this channel's OWN later
	// periodic resends). pxiWaitRemote() is Calico's own real, documented
	// primitive for exactly this ("Waits for the other CPU to set a
	// handler callback or mailbox on PXI channel ch" - calico/nds/pxi.h)
	// - ARM9 calls legacyFifoCompatInit() (installs its FIFO_USER_03
	// handler) as literally the first statement of its own main(), so this
	// wait is expected to return immediately in the common case; it only
	// blocks in the specific startup ordering where ARM7 would otherwise
	// send before that handler exists, which is exactly the gap the
	// shim's own comment identified and deferred. Channel-scoped, ARM7-
	// side only - no change to legacyFifoCompat.c's reassembly logic,
	// which traced correctly against Calico's real pxiSendWithData/
	// _pxiProcessPacket/_pxiProcessData (source/nds/pxi.c, fetched and
	// read directly) and is not itself the identified gap.
	pxiWaitRemote(FIFO_USER_03);
	fifoSendValue32(FIFO_USER_03, status);

	if (REG_SNDEXTCNT == 0) {
		if (pmBacklight & 0xF0) { // DS Lite
			int backlightLevel = pmBacklight & 3; // Brightness
			*(int*)0x02003000 = backlightLevel;
		}
	}

	bool reportBacklightLevelChange = false;
	u8 currentBacklightLevel = !i2cBricked && isDSiMode() ? powerChipRead(0x41) : 0xFF;
	u32 volumePressesSeen = s_volumePresses;
	u8 volumeAtPress = !i2cBricked && isDSiMode() ? powerChipRead(I2CREGPM_VOL) : 0xFF;
	u8 backlightAtPress = currentBacklightLevel;

	fifoSetValue32Handler(FIFO_USER_02, menuValue32Handler, 0);

	// Keep the ARM7 mostly idle - except that it now also drains asynchronous card reads,
	// so the loop runs faster than 60Hz and everything below that used to tick once an
	// iteration is gated on the vblank counter instead. See ds/async_card_design.md 2.2.
	u32 lastHousekeepingVblank = arm7Vblanks - 1;
	// Calico receives reset requests as a PM flag; returning from main
	// enters its exit handshake. Legacy exitflag alone never observes it.
	while (!exitflag && !pmShouldReset()) {
	  if (returnRequest) { returnRequest = false; ReturntoDSiMenu(); }
	  powerForService();
	  if (lidSleep7Asked() && !my_sdmmc_async_hasWork()) lidSleep7Service(lidWhyNot(), lidWoken);	// what was asked of the card comes first
	  if (arm7Vblanks != lastHousekeepingVblank) {
		lastHousekeepingVblank = arm7Vblanks;
		arm7Checkpoint(Arm7Checkpoint_MainLoopTop);
		if ( 0 == (REG_KEYINPUT & (KEY_SELECT | KEY_START | KEY_L | KEY_R))) {
			exitflag = true;
		}
		navHook7Frame(arm7Vblanks);
		/*if (!gotCartHeader && fifoCheckValue32(FIFO_USER_04)) {
			UpdateCardInfo();
			fifoSendValue32(FIFO_USER_04, 0);
			gotCartHeader = true;
		}*/


#if MENU_POWER_TAP_REPLY
		const int powerQuiet = powerTapService();
		if (!powerQuiet) {
#endif
		if (isDSiMode() && !i2cBricked) volumeEndService(&volumePressesSeen, &volumeAtPress, &backlightAtPress);
		timeTilVolumeLevelRefresh++;
		arm7Checkpoint(Arm7Checkpoint_AfterVolTimerInc);
		if (timeTilVolumeLevelRefresh == 8) {
			if ((isDSiMode() || REG_SCFG_EXT != 0) && !i2cBricked) { //vol
				status = (status & ~VOL_MASK) | ((powerChipRead(I2CREGPM_VOL) << VOL_OFF) & VOL_MASK);
				status = (status & ~BAT_MASK) | ((powerChipRead(I2CREGPM_BATTERY) << BAT_OFF) & BAT_MASK);
			} else {
				int battery = (readPowerManagement(PM_BATTERY_REG) & 1)?3:15;
				int backlight = readPowerManagement(PM_BACKLIGHT_LEVEL);
				if (backlight & (1<<6)) battery += (backlight & (1<<3))<<4;

				status = (status & ~BAT_MASK) | ((battery << BAT_OFF) & BAT_MASK);
			}
			timeTilVolumeLevelRefresh = 0;
			arm7Checkpoint(Arm7Checkpoint_BeforeVolBattSend);
			fifoSendValue32(FIFO_USER_03, status);
			arm7Checkpoint(Arm7Checkpoint_AfterVolBattSend);
		}
		arm7Checkpoint(Arm7Checkpoint_AfterVolBattBlock);
#if MENU_POWER_TAP_REPLY
		}
#endif

		if (isDSiMode()) {
			arm7Checkpoint(Arm7Checkpoint_EnterDSiModeBlock);
			if (SD_IRQ_STATUS & BIT(4)) {
				status = (status & ~SD_MASK) | ((2 << SD_OFF) & SD_MASK);
				fifoSendValue32(FIFO_USER_03, status);
			} else if (SD_IRQ_STATUS & BIT(3)) {
				status = (status & ~SD_MASK) | ((1 << SD_OFF) & SD_MASK);
				fifoSendValue32(FIFO_USER_03, status);
			}
		}
		arm7Checkpoint(Arm7Checkpoint_AfterSdIrqBlock);

		// The lid's backlights (see lidBacklightService): the power chip is SPI,
		// never gated by the POWER tap's I2C quiet.
		lidBacklightService();

		arm7Checkpoint(Arm7Checkpoint_BeforeBacklightCheck);
#if MENU_POWER_TAP_REPLY
		if (!powerQuiet) {
#endif
		// The lights, once the ARM9 has read the settings. title/arm7 does the same from 0x02FFFD00 and
		// 0x02FFFD02, which are calico's own memory in this program (MM_ENV_FREE_FCF0).
		if (lightsRequest && isDSiMode() && !i2cBricked) {
			const u8 wifi = lightsRequest >> 8, power = lightsRequest;
			lightsRequest = 0;
			powerChipWrite(0x30, wifi);
			if (wifi == 0x13) REG_SCFG_WL |= BIT(0); else REG_SCFG_WL &= ~BIT(0);
			if (powerChipRead(0x63) != power) powerChipWrite(0x63, power);
		}
        // SELECT+volume is handled by the DSi power chip. We observe its real
        // backlight register, preserving volume and power-hold behavior.
        bool initialBrightnessReport = false;
        if (fifoCheckValue32(FIFO_USER_04)) {
            const u32 asked = fifoGetValue32(FIFO_USER_04);
            const int level = brightnessSetLevel(asked);
            if (level < 0) {
                reportBacklightLevelChange = asked == 1;
                initialBrightnessReport = reportBacklightLevelChange;
            } else if (!i2cBricked && isDSiMode()) {      // the menu's own line "Brightness": no change to be told, and no press at an end
                powerChipWrite(0x41, level);
                currentBacklightLevel = backlightAtPress = level;
            }
        }
        if (!i2cBricked && isDSiMode() && (reportBacklightLevelChange || s_levelWait || !(arm7Vblanks & 7))) {
            const u8 level = powerChipRead(0x41);
            const bool changed = currentBacklightLevel <= 4 && level != currentBacklightLevel;
            if (changed || initialBrightnessReport) {   // changed: told always, for the pill has no page of its own
                const u32 report = brightnessReportWord(level, changed);
                if (report) fifoSendValue32(FIFO_USER_04, report);
            }
            currentBacklightLevel = level;
        }
        if (s_levelWait) --s_levelWait;

#if MENU_POWER_TAP_REPLY
		}
#endif
		arm7Checkpoint(Arm7Checkpoint_AfterBacklightBlock);

		arm7Checkpoint(Arm7Checkpoint_BeforeRebootCheck);
		if (*(u32*)(0x2FFFD0C) == 0x54494D52) {
			if (rebootTimer == 60*2) {
				ReturntoDSiMenu();	// Reboot, if fat init code is stuck in a loop
				*(u32*)(0x2FFFD0C) = 0;
			}
			rebootTimer++;
		} else if (reset_pico) {
			resetDSPico();
		}
		arm7Checkpoint(Arm7Checkpoint_AfterRebootCheck);
	  }

		// One bounded chunk, then back round. A chunk is a complete CMD18 with its
		// auto-CMD12, and interrupts are off for the whole drain - the transfer and the
		// bookkeeping that follows it - so a synchronous libfat read waiting on the
		// IPC_SYNC doorbell waits one chunk plus its bookkeeping, no more. With nothing
		// queued the CPU halts as before, and either a vblank or the doorbell wakes it.
		arm7Checkpoint(Arm7Checkpoint_BeforeAsyncHasWork);
		if (my_sdmmc_async_hasWork()) {
			arm7Checkpoint(Arm7Checkpoint_BeforeAsyncDrain);
			my_sdmmc_async_drainChunk();
			arm7Checkpoint(Arm7Checkpoint_AfterAsyncDrain);
		} else {
			arm7Checkpoint(Arm7Checkpoint_BeforeSwiIntrWait);
			swiIntrWait(0, IRQ_VBLANK | IRQ_IPC_SYNC);
			arm7Checkpoint(Arm7Checkpoint_AfterSwiIntrWait);
		}
	}
	if (soundStays && soundPmCookie) pmRemoveEventHandler(soundPmCookie);   // the boot helper stops everything but what was played once
	return 0;
}
