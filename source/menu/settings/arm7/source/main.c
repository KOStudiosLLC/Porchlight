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
#include "common/isPhatCheck.h"
#include "common/arm7status.h"
#include "common/legacyFifoCompat.h"
#include "my_sdmmc.h"
#include "common/arm7Checkpoint.h"
#include "common/lidSleep.h"
#include "my_sdmmc_async.h"

// Modern-toolchain port. This core follows the menu's ported ARM7
// (romsel_dsimenutheme/arm7/source/main.c), which has the evidence for each
// step; the notes here only say what changed and where to look there.

void my_touchInit();
void my_installSystemFIFO(void);

u8 my_i2cReadRegister(u8 device, u8 reg);
u8 my_i2cWriteRegister(u8 device, u8 reg, u8 data);

#define BIT_SET(c, n) ((c) << (n))

#define SD_IRQ_STATUS (*(vu32*)0x400481C)

// VBlank count; the shared SD driver's checkpoint ring stamps entries with it.
volatile u32 arm7Vblanks = 0;

volatile int timeTilVolumeLevelRefresh = 0;
static int soundVolume = 127;
// Sound fade requested by the ARM9: 0 none, 1 fade out, 2 fade in, 3 out in 16 pictures. This used to
// be a shared word at 0x02003004, below the old ARM9 image. Calico's ARM9 image
// starts at 0x02001000, so that address is now inside the ARM9 program itself;
// the request travels on FIFO_USER_01 instead (the channel the menu uses for
// its own fade-out).
static volatile u32 soundFadeRequest = 0;
volatile int rebootTimer = 0;
volatile u32 status = 0;
static bool i2cBricked = false;

//static bool gotCartHeader = false;


//---------------------------------------------------------------------------------
void soundFadeOut() {
//---------------------------------------------------------------------------------
	soundVolume -= 3;
	if (soundVolume < 0) {
		soundVolume = 0;
	}
}

//---------------------------------------------------------------------------------
void soundFadeIn() {
//---------------------------------------------------------------------------------
	soundVolume += 3;
	if (soundVolume > 127) {
		soundVolume = 127;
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

// FIFO_USER_01 handler; runs in interrupt context, so it only stores the value.
static void soundFadeHandler(u32 value, void* data) {
	(void)data;
	soundFadeRequest = value;
}

//---------------------------------------------------------------------------------
void VblankHandler(void) {
//---------------------------------------------------------------------------------
	arm7Vblanks++;
	// No resyncClock()/rtcSyncTime() here: on Calico it issues BIOS calls from
	// interrupt context (the menu's v12 fix). rtcSyncTime() runs once in main().
	if (soundFadeRequest == 2) {
		soundFadeIn();
	} else if (soundFadeRequest == 1) {
		soundFadeOut();
	} else if (soundFadeRequest == 3) {
		soundVolume = soundVolume > 8 ? soundVolume-8 : 0;
	} else {
		soundVolume = 127;
	}
	REG_MASTER_VOLUME = soundVolume;
}

volatile bool exitflag = false;

//---------------------------------------------------------------------------------
void powerButtonCB() {
//---------------------------------------------------------------------------------
	exitflag = true;
}

// setPowerButtonCB() is gone; Calico reports the exit as a PM event.
static PmEventCookie s_powerEventCookie;
static void onPmEvent(void *user, PmEvent event) {
	(void)user;
	if (event == PmEvent_OnReset) powerButtonCB();
}

#if MENU_POWER_TAP_REPLY
// HUD spec 4.8 (common/powerTapReply.h): a POWER tap is answered by the
// Settings app ("No game paused"), never by leaving it. Ported line for line
// from the menu's ARM7 (romsel_dsimenutheme/arm7/source/main.c), same shared
// header, same channel, same quiet rule: only two of Calico's power chip
// handlers are replaced, after pmInit() installed its defaults; the
// hold/shutdown and battery-empty handler (mcuIssueShutdown) is never
// touched, so holding POWER still powers off as fast and as before.
#include <calico/nds/arm7/mcu.h>
#include <calico/nds/pxi.h>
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
	// The chip's own tap/hold delays and config, read once, never written.
	s_powerTap.registers = i2cReadRegister(I2C_PM, McuReg_PwrBtnTapDelay)
	                     | (u32)i2cReadRegister(I2C_PM, McuReg_PwrBtnHoldDelay) << 8
	                     | (u32)i2cReadRegister(I2C_PM, McuReg_Config) << 16;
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
// hardware: HUD measurement M2). A press that moved neither the volume (0x40)
// nor the backlight (0x41) since the previous press was at an end: it is
// counted into the status word's VOLEND bits and sent at once. The ARM9 tells
// volume from brightness by SELECT, and the direction by which end it is at.
// Ported line for line from the menu's ARM7 (romsel_dsimenutheme/arm7/source/
// main.c, 490edfe84): same IRQ registration, same counting, same status bits.
static volatile u32 s_volumePresses = 0;   // written by the MCU thread only
static void volumeButtonOnPress(unsigned irq_mask) { (void)irq_mask; s_volumePresses = s_volumePresses + 1; }
static void volumeEndInstall(void) {
	if (isDSiMode()) mcuIrqSet(MCU_IRQ_VOLBTN, volumeButtonOnPress);   // the DSi power chip only
}
// Once per VBlank, while I2C may be used. `volume`/`backlight`: the levels at the
// last press (0xFF: not read yet).
static void volumeEndService(u32 *seen, u8 *volume, u8 *backlight) {
	const u32 presses = s_volumePresses;
	if (presses == *seen) return;
	*seen = presses;
	const u8 v = my_i2cReadRegister(I2C_PM, I2CREGPM_VOL), b = my_i2cReadRegister(I2C_PM, 0x41);
	if (v == *volume && b == *backlight) {
		status = (status & ~(VOL_MASK | VOLEND_MASK)) | ((v << VOL_OFF) & VOL_MASK) | ((status + (1u << VOLEND_OFF)) & VOLEND_MASK);
		fifoSendValue32(FIFO_USER_03, status);
	}
	*volume = v; *backlight = b;
}

// Calico names the same AES registers and bits differently: REG_AES_IV is one
// 16-byte block, REG_AES_BLKCNT is REG_AES_LEN, and the AES_CNT_* fields are
// AES_MODE/AES_KEY_SELECT/AES_KEY_SLOT/AES_*FIFO_DMA_SIZE (same bit positions).
TWL_CODE void set_ctr(u32* ctr){
	for (int i = 0; i < 4; i++) REG_AES_IV.data[i] = ctr[3-i];
}

// 10 11  22 23 24 25
TWL_CODE void aes(void* in, void* out, void* iv, u32 method){ //this is sort of a bodged together dsi aes function adapted from this 3ds function
	REG_AES_CNT = ( AES_MODE(method) |           //https://github.com/TiniVi/AHPCFW/blob/master/source/aes.c#L42
					AES_WRFIFO_FLUSH |				 //as long as the output changes when keyslot values change, it's good enough.
					AES_RDFIFO_FLUSH |
					AES_KEY_SELECT |
					AES_KEY_SLOT(3) |
					AES_WRFIFO_DMA_SIZE(2) |
					AES_RDFIFO_DMA_SIZE(1)
					);

	if (iv != NULL) set_ctr((u32*)iv);
	REG_AES_LEN = (1 << 16);
	REG_AES_CNT |= 0x80000000;

	for (int j = 0; j < 0x10; j+=4) REG_AES_WRFIFO = *((u32*)(in+j));
	while (((REG_AES_CNT >> 0x5) & 0x1F) < 0x4); //wait for every word to get processed
	for (int j = 0; j < 0x10; j+=4) *((u32*)(out+j)) = REG_AES_RDFIFO;
	//REG_AES_CNT &= ~0x80000000;
	//if (method & (AES_CTR_DECRYPT | AES_CTR_ENCRYPT)) add_ctr((u8*)iv);
}

TWL_CODE void getConsoleID(void) {
	// Fix duplicated line bug on 3DS
	while (REG_VCOUNT != 191);
	while (REG_VCOUNT == 191);

	u8 base[16]={0};
	u8 in[16]={0};
	u8 iv[16]={0};
	u8 *scratch=(u8*)0x02F00200;
	u8 *out=(u8*)0x02F00000;
	u8 *key3=(u8*)0x40044D0;

	aes(in, base, iv, 2);

	//write consecutive 0-255 values to any byte in key3 until we get the same aes output as "base" above - this reveals the hidden byte. this way we can uncover all 16 bytes of the key3 normalkey pretty easily.
	//greets to Martin Korth for this trick https://problemkaputt.de/gbatek.htm#dsiaesioports (Reading Write-Only Values)
	for (int i=0;i<16;i++){
		for (int j=0;j<256;j++){
			*(key3+i)=j & 0xFF;
			aes(in, scratch, iv, 2);
			if (memcmp(scratch, base, 16)==0){
				out[i]=j;
				//hit++;
				break;
			}
		}
	}
}

// FIFO_USER_02: the lid's words, and anything else is the way back to the System Menu.
static volatile bool returnAsked = false;
static void askedWord(u32 value, void *data) {
	(void)data;
	if (!lidSleep7Word(value)) returnAsked = true;
}
// The lid is open again, lights and sound still off (the menu's ARM7, lidWoken()).
static bool lidWoken(void) {
	const bool out = (SD_IRQ_STATUS & BIT(3)) != 0;   // (asking the card clears it)
	const bool gone = !lidSleep7Card(my_sdmmc_sdcard_answers) || out;
#if MENU_POWER_TAP_REPLY
	s_powerTapsDropped = s_powerTaps - s_powerTap.sent;
#endif
	if (gone) status = (status & ~SD_MASK) | ((1 << SD_OFF) & SD_MASK);
	status = (status & ~BAT_MASK) | ((my_i2cReadRegister(I2C_PM, I2CREGPM_BATTERY) << BAT_OFF) & BAT_MASK);
	fifoSendValue32(FIFO_USER_03, status);
	return gone;
}

//---------------------------------------------------------------------------------
int main() {
//---------------------------------------------------------------------------------
	//nocashMessage("ARM7 main.c main");

	// The shared SD driver records checkpoints (common/arm7Checkpoint.h).
	arm7CheckpointInit();

	// Receivers first, on both cores, before anything can send (menu main.c).
	legacyFifoCompatInit();
	fifoSetValue32Handler(FIFO_USER_01, soundFadeHandler, 0);

	// readUserSettings() replacement; also fills PersonalData for touch
	// calibration below. Then the X/Y/lid relay, which ARM9 keysHeld() needs.
	envReadNvramSettings();
	keypadStartExtServer();

	// Grab from DS header in GBA slot
	*(u16*)0x02FFFC36 = *(u16*)0x0800015E;	// Header CRC16
	*(u32*)0x02FFFC38 = *(u32*)0x0800000C;	// Game Code

	*(u32*)0x02FFFDF0 = REG_SCFG_EXT;

	// clear sound registers
	dmaFillWords(0, (void*)0x04000400, 0x100);

	REG_SOUNDCNT |= SOUND_ENABLE;
	writePowerManagement(PM_CONTROL_REG, ( readPowerManagement(PM_CONTROL_REG) & ~PM_SOUND_MUTE ) | PM_SOUND_AMP );
	powerOn(POWER_SOUND);

	ledBlink(0);

	// irqInit()/fifoInit() are done by Calico's crt0. initClockIRQ() is
	// rtcInit(), with one rtcSyncTime() here instead of every VBlank.
	rtcInit();
	rtcSyncTime();
	// ARM9's crt0 waits for this core's PM service; without it ARM9 hangs.
	pmInit();
#if MENU_POWER_TAP_REPLY
	powerTapInstall();
#endif
	volumeEndInstall();

	my_touchInit();
	// Calico's touch relay replaces the old VCount handler (my_input.c).
	touchStartServer(80, 0x10);

	// installSoundFIFO() is Calico's sound service; mmInstall() now takes a
	// thread priority instead of a FIFO channel.
	soundStartServer(MAIN_THREAD_PRIO-0x10);
	mmInstall(0x10);
	SetYtrigger(80);

	my_installSystemFIFO();

	// irqEnable() does not set the VBlank bit in DISPSTAT on Calico; without
	// it the VBlank handler and swiWaitForVBlank() below never fire.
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
		const u8 i2cVer = my_i2cReadRegister(0x4A, 0);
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
	// SystemDetails on ARM9 blocks for this first status word, so wait for its
	// receiver before sending (menu main.c, FIFO_USER_03).
	pxiWaitRemote(FIFO_USER_03);
	fifoSendValue32(FIFO_USER_03, status);

	if (isDSiMode()) {
		getConsoleID();
	}


	bool watchBacklight = (isDSiMode() || REG_SCFG_EXT != 0) && !i2cBricked;
	u8 currentBacklightLevel = 0;
	// settings-hud (2026-09-25): the watch runs for the whole life of the app.
	// The first report carries the level the app started on (the ARM9's HUD
	// seeds from it quietly); every later change of register 0x41 reports the
	// new level as value-1. Values arrive before the ARM9 installs its handler
	// and wait in the FIFO for it.
	if (watchBacklight) {
		currentBacklightLevel = my_i2cReadRegister(I2C_PM, 0x41);
		fifoSendValue32(FIFO_USER_04, (u32)currentBacklightLevel + 1);
	}
	u32 volumePressesSeen = s_volumePresses;
	u8 volumeAtPress = !i2cBricked && isDSiMode() ? my_i2cReadRegister(I2C_PM, I2CREGPM_VOL) : 0xFF;
	u8 backlightAtPress = currentBacklightLevel;

	// Keep the ARM7 mostly idle. Calico signals a reset request as a PM flag;
	// returning from main enters its exit handshake.
	fifoSetValue32Handler(FIFO_USER_02, askedWord, 0);
	while (!exitflag && !pmShouldReset()) {
		if ((REG_KEYINPUT & (KEY_SELECT | KEY_START | KEY_L | KEY_R)) == 0) {
			exitflag = true;
		}
		if (isDSiMode() && *(u8*)(0x02FFFD00) != 0xFF) {
			i2cWriteRegister(0x4A, 0x30, *(u8*)(0x02FFFD00));
			if (*(u8*)(0x02FFFD00) == 0x13) {
				REG_SCFG_WL |= BIT(0);
			} else {
				REG_SCFG_WL &= ~BIT(0);
			}
			*(u8*)(0x02FFFD00) = 0xFF;
		}
		if (isDSiMode() && *(u8*)(0x02FFFD02) != 0x77) {
			if (i2cReadRegister(0x4A, 0x63) != *(u8*)(0x02FFFD02)) {
				i2cWriteRegister(0x4A, 0x63, *(u8*)(0x02FFFD02)); // Change power LED color
			}
			*(u8*)(0x02FFFD02) = 0x77;
		}
		/*if (!gotCartHeader && fifoCheckValue32(FIFO_USER_04)) {
			UpdateCardInfo();
			fifoSendValue32(FIFO_USER_04, 0);
			gotCartHeader = true;
		}*/

#if MENU_POWER_TAP_REPLY
		// The tap count, then the I2C quiet while the chip decides (menu
		// main.c): volume/battery/backlight reads wait, the chip's own
		// events and the rest of the loop never do.
		const int powerQuiet = powerTapService();
		if (!powerQuiet) {
#endif
		if (isDSiMode() && !i2cBricked) volumeEndService(&volumePressesSeen, &volumeAtPress, &backlightAtPress);
		timeTilVolumeLevelRefresh++;
		if (timeTilVolumeLevelRefresh == 8) {
			if ((isDSiMode() || REG_SCFG_EXT != 0) && !i2cBricked) { //vol
				status = (status & ~VOL_MASK) | ((my_i2cReadRegister(I2C_PM, I2CREGPM_VOL) << VOL_OFF) & VOL_MASK);
				status = (status & ~BAT_MASK) | ((my_i2cReadRegister(I2C_PM, I2CREGPM_BATTERY) << BAT_OFF) & BAT_MASK);
			} else {
				int battery = (readPowerManagement(PM_BATTERY_REG) & 1)?3:15;
				int backlight = readPowerManagement(PM_BACKLIGHT_LEVEL);
				if (backlight & (1<<6)) battery += (backlight & (1<<3))<<4;

				status = (status & ~BAT_MASK) | ((battery << BAT_OFF) & BAT_MASK);
			}
			timeTilVolumeLevelRefresh = 0;
			fifoSendValue32(FIFO_USER_03, status);
		}
#if MENU_POWER_TAP_REPLY
		}
#endif

		// C21 (2026-09-25) + settings-hud (2026-09-25): the backlight watch,
		// now for the whole life of the app - every change of register 0x41 is
		// reported on FIFO_USER_04 with the new level (value-1), not one
		// change per ask. The HUD pill needs every change; the C21 rule that a
		// SELECT held for the console's SELECT+volume brightness never swaps
		// the screens is served by the same reports. Loop cadence is one
		// VBlank here; the read waits while the power chip decides (above).
#if MENU_POWER_TAP_REPLY
		if (!powerQuiet) {
#endif
		if (watchBacklight) {
			const u8 backlight = my_i2cReadRegister(I2C_PM, 0x41);
			if (backlight != currentBacklightLevel) {
				currentBacklightLevel = backlight;
				fifoSendValue32(FIFO_USER_04, (u32)backlight + 1);
			}
		}
#if MENU_POWER_TAP_REPLY
		}
#endif

		if (isDSiMode()) {
			if (SD_IRQ_STATUS & BIT(4)) {
				status = (status & ~SD_MASK) | ((2 << SD_OFF) & SD_MASK);
				fifoSendValue32(FIFO_USER_03, status);
			} else if (SD_IRQ_STATUS & BIT(3)) {
				status = (status & ~SD_MASK) | ((1 << SD_OFF) & SD_MASK);
				fifoSendValue32(FIFO_USER_03, status);
			}
		}

		if (returnAsked) {
			ReturntoDSiMenu();
		}
		if (lidSleep7Asked()) lidSleep7Service(isDSiMode() && !i2cBricked && my_sdmmc_async_allowed() ? 0 : LidSleepWhyConsole, lidWoken);	// (no radio in this program)

		if (*(u32*)(0x2FFFD0C) == 0x54494D52) {
			if (rebootTimer == 60*2) {
				ReturntoDSiMenu();	// Reboot, if fat init code is stuck in a loop
				*(u32*)(0x2FFFD0C) = 0;
			}
			rebootTimer++;
		}

		if (*(u32*)(0x2FFFD0C) == 0x454D4D43) {
			sdmmc_nand_cid((u32*)0x2FFD7BC);	// Get eMMC CID
			*(u32*)(0x2FFFD0C) = 0;
		}
		swiWaitForVBlank();
	}
	return 0;
}