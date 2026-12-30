#include <nds/ndstypes.h>
#include <nds/ipc.h>
#include <nds/interrupts.h>
#include <nds/input.h>
#include <nds/arm7/audio.h>
#include <nds/arm7/clock.h>
#include <nds/arm7/i2c.h>
#include <time.h>

#include "igm_text.h"
#include "igm_handoff.h"
#include "locations.h"
#include "cardengine.h"
#include "fpsAdjust.h"
#include "nds_header.h"
#include "tonccpy.h"
#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO && !defined(TWLSDK) && !defined(B4DS)
#include "home_catalogue_io.h"
#endif

#define sleepMode BIT(17)

#define REG_EXTKEYINPUT (*(vuint16*)0x04000136)

extern u32 valueBits;
extern s32 mainScreen;
extern u8 consoleModel;

extern vu32* volatile sharedAddr;
// extern bool returnToMenu;
extern int afterSwapTimer;

extern struct IgmText *igmText;

extern void reset(const bool downloadedSrl);
extern void dumpRam(void);
extern void returnToLoader(bool reboot);
extern void prepareScreenshot(void);
extern void saveScreenshot(void);
extern void prepareManual(void);
extern void readManual(int line);
extern void restorePreManual(void);
extern void saveMainScreenSetting(void);
extern void loadInGameMenu(void);
extern void unloadInGameMenu(void);

extern u16 biosRead16(u32 addr);

void biosRead(void* dst, const void* src, u32 len)
{
	u16* _dst = (u16*)dst;
	
	for (u32 i = 0; i < len; i+=2)
	{
		_dst[i>>1] = biosRead16(((u32)src) + i);
	}
}

volatile int timeTillStatusRefresh = 7;

/* ARM9 must finish restoring graphics and leave the IGM code before the backing RAM is replaced. That takes longer than a picture in some
 * games. Keep completion visible until ARM9 observes it. */
static void __attribute__((noinline)) giveBack(void) {
	while (sharedAddr[5] != IGM_UNLOAD_READY) swiDelay(100);
	unloadInGameMenu();
	sharedAddr[5] = IGM_UNLOAD_DONE;
	while (sharedAddr[5] == IGM_UNLOAD_DONE) swiDelay(100);
}

__attribute__((optimize("Os"))) // room counts here, not time
void inGameMenu(void) {
	// returnToMenu = false;
	sharedAddr[4] = 0x554E454D; // 'MENU'
	const u32 errorBak = sharedAddr[0];
	IPC_SendSync(0x9);
	/* Mute the paused game while the menu owns the screens, then give back
	 * exactly what the game had. The old code restored a hardcoded 127, so a
	 * title running quieter than full, or one that had muted itself, came back
	 * louder than the player left it. */
	const u8 volumeBak = REG_MASTER_VOLUME;
	REG_MASTER_VOLUME = 0;
	int oldIME = enterCriticalSection();

	loadInGameMenu();
#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO && !defined(TWLSDK) && !defined(B4DS)
	homeCatalogueIoBegin();
#endif

	int timeOut = 0;
	while (sharedAddr[5] != 0x59444552) { // 'REDY'
		while (REG_VCOUNT != 191) swiDelay(100);
		while (REG_VCOUNT == 191) swiDelay(100);

		timeOut++;
		if (timeOut == 60*2) {
			returnToLoader(true);
			timeOut = 0;
		}
	}

	if (sharedAddr[4] == 0x554E454D) {
		bool exitMenu = false;
		while (!exitMenu) {
			sharedAddr[5] = ~REG_KEYINPUT & 0x3FF;
			sharedAddr[5] |= ((~REG_EXTKEYINPUT & 0x3) << 10) | ((~REG_EXTKEYINPUT & 0xC0) << 6);
			if ((REG_EXTKEYINPUT & BIT(7)) && (valueBits & sleepMode) && (consoleModel < 2)) {
				// Save current power state.
				int power = readPowerManagement(PM_CONTROL_REG);
				// Set sleep LED. (Does not work)
				writePowerManagement(PM_CONTROL_REG, PM_LED_CONTROL(1));

				// Power down till we get our interrupt.
				swiSleep();

				while (REG_EXTKEYINPUT & BIT(7)) {
					//100ms
					swiDelay(838000);
				}

				// Restore power state.
				writePowerManagement(PM_CONTROL_REG, power);
			}
			timeTillStatusRefresh++;
			if (timeTillStatusRefresh >= 8) {
				timeTillStatusRefresh = 0;

				u8 brightness = i2cReadRegister(I2C_PM, 0x41);
				u32 pmControl = readPowerManagement(PM_CONTROL_REG);
				if(brightness && !(pmControl & 0xC)) { // Turn on backlights if SELECT+volume used
					pmControl |= 0xC;
					writePowerManagement(PM_CONTROL_REG, pmControl);
				}

				sharedAddr[6] = i2cReadRegister(I2C_PM, I2CREGPM_BATTERY); // Battery
				sharedAddr[6] |= (brightness + ((pmControl & 0xC) != 0)) << 8; // Brightness
				sharedAddr[6] |= i2cReadRegister(I2C_PM, I2CREGPM_VOL) << 16; // Volume

				RTCtime dstime;
				rtcGetTimeAndDate((uint8 *)&dstime);
				sharedAddr[7] = dstime.hours;
				sharedAddr[8] = dstime.minutes;
				sharedAddr[7] += 0x10000000; // Set time receive flag
			}

			while (REG_VCOUNT != 191) swiDelay(100);
			while (REG_VCOUNT == 191) swiDelay(100);

			const u32 command = sharedAddr[4];
			switch (command) {
#if defined(HOME_CATALOGUE_IO) && HOME_CATALOGUE_IO && !defined(TWLSDK) && !defined(B4DS)
                case HOME_CATALOGUE_IO_COMMAND:
                    homeCatalogueIoHandle();
                    break;
#endif
				/* case 0x54495845: // EXIT
					exitMenu = true;
					break; */
				case 0x54455352: // RSET
					exitMenu = true;
					timeTillStatusRefresh = 7;
					giveBack();
					#ifdef TWLSDK
					i2cWriteRegister(0x4A, 0x12, 0x01);
					#endif
					reset(false);
					break;
				case 0x54495551: // QUIT
					giveBack();
					returnToLoader(false);
					exitMenu = true;
					break;
#if defined(HOME_SWITCH) && !defined(TWLSDK) && !defined(B4DS)
				case 0x48435753: { // SWCH: confirmed switch from the Home menu
					extern bool homeSwitchTake(void);
					if (!homeSwitchTake()) sharedAddr[3] = 0x4F4E5753; // SWNO: declined, nothing released
					break;
				}
#endif
				case 0x53435049: // IPCS
					mainScreen = sharedAddr[0];
					saveMainScreenSetting();
					afterSwapTimer = 0;
					break;
				case 0x41535046: // FPSA
					#ifndef TWLSDK
					extern fpsa_t sActiveFpsa;

					const u32 num = sharedAddr[0];
					if (num == 60000) {
						fpsa_stop(&sActiveFpsa);
					} else {
						fpsa_init(&sActiveFpsa);
						fpsa_setTargetFpsFraction(&sActiveFpsa, num, num >= 1000 ? 1001 : 1);
						fpsa_start(&sActiveFpsa);
					}
					#else
					sharedAddr[0] = 0xFFFFFFFF;
					#endif
					break;
				case 0x444D4152: // RAMD
					dumpRam();
					exitMenu = true;
					break;
				/* case 0x50455453: // STEP
					returnToMenu = true;
					exitMenu = true;
					break; */
				case 0x50505353: // SSPP
					prepareScreenshot();
					break;
				case 0x544F4853: // SHOT
					saveScreenshot();
					break;
				case 0x4E414D50: // PMAN
					prepareManual();
					break;
				case 0x554E414D: // MANU
					readManual(sharedAddr[0]);
					break;
				case 0x4E414D52: // RMAN
					restorePreManual();
					break;
				case 0x524D4152: // RAMR
					u32* dst = (u32*)((u32)sharedAddr[0]);
					u32* src = (u32*)((u32)sharedAddr[1]);
					for (int i = 0; i < 0xC0/8; i++) {
						if ((u32)src >= 0x8000) {
							tonccpy(dst, src, 8);
						} else {
							biosRead(dst, src, 8);
						}
						dst++;
						dst++;
						src++;
						src++;
					}
					break;
				case 0x574D4152: // RAMW
					if (sharedAddr[1]+sharedAddr[2] >= 0x8000) {
						tonccpy((u8*)((u32)sharedAddr[1])+sharedAddr[2], (u8*)((u32)sharedAddr[0])+sharedAddr[2], 1);
					}
					break;
				case 0x4554494C: // LITE
					if(sharedAddr[0] == 0) {
						writePowerManagement(PM_CONTROL_REG, readPowerManagement(PM_CONTROL_REG) & ~0xC);
					} else {
						i2cWriteRegister(I2C_PM, 0x41, sharedAddr[0] - 1);
						writePowerManagement(PM_CONTROL_REG, readPowerManagement(PM_CONTROL_REG) | 0xC);
					}
					timeTillStatusRefresh = 7;
					break;
				case 0x554C4F56: // VOLU
					i2cWriteRegister(I2C_PM, I2CREGPM_VOL, sharedAddr[0]);
					timeTillStatusRefresh = 7;
					break;
				default:
					break;
			}

			if (sharedAddr[4] == 0x54495845) { // EXIT
				// returnToMenu = (sharedAddr[1]);
				exitMenu = true;
			} else if (!exitMenu) {
				// Idle MENU is not a request: acknowledging it could erase a request
				// posted after the switch. A handled request has one final ack.
				if (command != 0x554E454D)
				sharedAddr[4] = 0x554E454D; // MENU
			}
		}
	}

	sharedAddr[0] = errorBak;
	sharedAddr[4] = 0;
	sharedAddr[7] -= 0x10000000; // Clear time receive flag
	timeTillStatusRefresh = 7;

	giveBack();

	leaveCriticalSection(oldIME);
	REG_MASTER_VOLUME = volumeBak;
}
