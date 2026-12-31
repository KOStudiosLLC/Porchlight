#include "common/homePageSettings.h"
#include "navFx.h"
#include "navSelectSheetView.h"
// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/dldiInternal.h"
#include "gameCase.h"
#include "navObjectScene.h"
#include "gameCover.h"
#include <nds.h>
#include "common/legacyFifoCompat.h"
#include "common/lidSleep.h"
#include "common/launchSteps.h"
#include "common/homeGuestFixed.h"
#include <nds/arm9/dldi.h>
#include "io_m3_common.h"
#include "io_g6_common.h"
#include "io_sc_common.h"
#include "exptools.h"

#include <fat.h>
#include "fat_ext.h"
#include <limits.h>
#include <stdio.h>
#include <sys/stat.h>

#include <gl2d.h>
#include <maxmod9.h>
#include <string.h>
#include <unistd.h>
#include <memory>
#include <new>

#include "date.h"
#include "fileCopy.h"

#include "iconTitle.h"
#include "graphics/launchStill.h"
#include "graphics/graphics.h"
#include "graphics/draw2d.h"
#include "graphics/launchCard.h"
#include "gameOverview.h"
#include "porchlight/porchUpdates.h"
#include "common/twlmenusettings.h"
#include "common/widescreenPack.h"
#include "common/bootstrapsettings.h"
#include "common/fatHeader.h"
#include "common/saveFile.h"
#include "common/savesFolder.h"
#include "common/flashcard.h"
#include "common/nds_loader_arm9.h"
#include "common/nds_bootstrap_loader.h"
#include "common/nitrofs.h"
#include "DSpicoLauncher.h"
#include "common/systemdetails.h"
#include "common/my_rumble.h"
#include "myDSiMode.h"
#include "graphics/ThemeConfig.h"
#include "graphics/ThemeTextures.h"
#include "graphics/themePackIo.h"
#include "common/powerTapReply.h"
#if MENU_POWER_TAP_REPLY
#include "navPowerReply.h"
#endif
#include "graphics/themefilenames.h"

#include "defaultSettings.h"
#include "errorScreen.h"
#include "esrbSplash.h"
#include "gameWait.h"
#include "fileBrowse.h"
#include "home_close.h"
#include "homePaper.h"
#include "homeSwitch.h"
#include "navListing.h"
#include "navLibrary.h"
#include "gbaswitch.h"
#include "ndsheaderbanner.h"
#include "perGameSettings.h"

#include "graphics/fontHandler.h"
#include "graphics/iconHandler.h"

#include "common/cardStart.h"
#include "common/homeSettingsStore.h"
#ifndef HOME_GUEST
#include "common/homePlaces.h"
#endif
#include "common/inifile.h"
#include "common/logging.h"
#include "common/stringtool.h"
#include "common/tonccpy.h"
#ifndef HOME_GUEST
#include "read_card.h"
#endif

#include "sound.h"
#include "startAir.h"
#include "gameSfx.h"
#include "gamePreview.h"
#include "navCatalogue.h"
#include "navInput.h"
#include "graphics/navFooter.h"
#include "navDialogInput.h"
#include "navTrace.h"
#include "navLidDiag.h"
#include "navTransition.h"
#include "language.h"
#include "menuOwnFiles.h"
// tickGetCount()/ticksFromUsec() for navIoDelay() below. Deliberately NOT
// navTicks(): that one returns 0 until navTrace() has started its clock, and a
// spin loop against a stuck zero would never end.
#include <calico/system/tick.h>

#include "cheat.h"
#include "pages/coverPage.h"
#include "crc.h"

#include "autoboot.h"		 // For rebooting into the game

#include "colorLutBlacklist.h"
#include "twlClockExcludeMap.h"
#include "dmaExcludeMap.h"
#include "asyncReadExcludeMap.h"
#include "donorMap.h"
#include "saveMap.h"
#if defined(HOME_GUEST) && HOME_GUEST_ASSETS_ON_STORAGE
#include "homeGuest/assetsOnStorage.h" // L4: the save-type table is read from storage
#else
#include "saveSizes.h"
#endif
#include "argvFile.h"
#ifdef HOME_GUEST
#include "homeEnding.h"
#endif

extern bool useTwlCfg;
extern volatile u32 vblankCount;
extern "C" volatile u16 fade_counter;                    // streamingaudio.c: the music's own level

bool whiteScreen = true;
bool fadeType = false; // false = out, true = in
bool fadeSpeed = true; // false = slow (for DSi launch effect), true = fast
bool fadeSleep = false;
bool controlTopBright = true;
// Set by a refused launch: the browse screen, as it starts again, fades the top screen in with the bottom
// before it lets go of the top's brightness (fileBrowse.cpp), and clears this.
bool topFadeInAfterRefusedLaunch = false;
bool controlBottomBright = true;
bool widescreenFound = false;
//bool widescreenEffects = false;

extern void ClearBrightness();
extern bool displayGameIcons;
extern bool showProgressIcon;
extern bool showProgressBar;
extern int progressBarLength;

extern const char* mainSrldrPath(const bool sdPath);
const char *unlaunchAutoLoadID = "AutoLoadInfo";
static char16_t hiyaNdsPath[] = u"sdmc:/hiya.dsi";
char launcherPath[256];

/**
 * Remove trailing slashes from a pathname, if present.
 * @param path Pathname to modify.
 */
void RemoveTrailingSlashes(std::string &path) {
	if (path.size() == 0) return;
	while (!path.empty() && path[path.size() - 1] == '/') {
		path.resize(path.size() - 1);
	}
}

/**
 * Remove trailing spaces from a cheat code line, if present.
 * @param path Code line to modify.
 */
/*static void RemoveTrailingSpaces(std::string& code)
{
	while (!code.empty() && code[code.size()-1] == ' ') {
		code.resize(code.size()-1);
	}
}*/

// These are used by flashcard functions and must retain their trailing slash.
static const std::string slashchar = "/";
static const std::string woodfat = "fat0:/";
static const std::string dstwofat = "fat1:/";

typedef TWLSettings::TLaunchType Launch;


bool applaunch = false;
bool colorLutBlacklisted = false;
bool dsModeForced = false;

bool useBackend = false;

bool dropDown = false;
int currentBg = 0;
bool showSTARTborder = false;
bool buttonArrowTouched[2] = {false};
bool scrollWindowTouched = false;
bool useRumble = false;

bool applaunchprep = false;

int spawnedtitleboxes = 0;

bool showColon = true;

struct statvfs st[2];
bool gbaBiosFound[2] = {false};

touchPosition touch;

//---------------------------------------------------------------------------------
void stop(void) {
	//---------------------------------------------------------------------------------
	while (1) {
		swiWaitForVBlank();
#if MENU_POWER_TAP_REPLY
		powerReplyDeadEnd();   // nothing to reply with here: a POWER tap resets, as it always did
#endif
	}
}

/**
 * Set donor SDK version for a specific game.
 */
int SetDonorSDK() {
	char gameTid3[5];
	for (int i = 0; i < 3; i++) {
		gameTid3[i] = gameTid[CURPOS][i];
	}

	for (auto i : donorMap) {
		if (i.first == 5 && gameTid3[0] == 'V')
			return 5;

		if (i.second.find(gameTid3) != i.second.cend())
			return i.first;
	}

	return 0;
}


/**
 * Disables DS Phat colors for a specific game.
 */
bool setDSPhatColors() {
	colorLutBlacklisted = false;	// the game before this one, if its start was refused
	// TODO: If the list gets large enough, switch to bsearch().
	for (unsigned int i = 0; i < sizeof(colorLutBlacklist)/sizeof(colorLutBlacklist[0]); i++) {
		if (memcmp(gameTid[CURPOS], colorLutBlacklist[i], 3) == 0) {
			// Found match
			colorLutBlacklisted = true;
			return false;
		}
	}

	return perGameSettings_dsPhatColors == -1 ? DEFAULT_PHAT_COLORS : perGameSettings_dsPhatColors;
}

/**
 * Disable TWL clock speed for a specific game.
 */
bool setClockSpeed(const bool phatColors, const bool colourMemory) {
	if (!ms().ignoreBlacklists) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(twlClockExcludeList)/sizeof(twlClockExcludeList[0]); i++) {
			if (memcmp(gameTid[CURPOS], twlClockExcludeList[i], 3) == 0) {
				// Found match
				dsModeForced = true;
				return false;
			}
		}
	}

	bool defaultSetting = DEFAULT_BOOST_CPU;
	if (perGameSettings_boostCpu == -1 && !colorLutBlacklisted && ((dsiFeatures() && !bs().b4dsMode) || !ms().secondaryDevice) && colourMemory && (colorTable || phatColors)) {
		defaultSetting = ms().boostCpuForClut;
	}

	return perGameSettings_boostCpu == -1 ? defaultSetting : perGameSettings_boostCpu;
}

/**
 * Disable card read DMA for a specific game.
 */
bool setCardReadDMA() {
	if (!ms().ignoreBlacklists) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(cardReadDMAExcludeList)/sizeof(cardReadDMAExcludeList[0]); i++) {
			if (memcmp(gameTid[CURPOS], cardReadDMAExcludeList[i], 3) == 0) {
				// Found match
				return false;
			}
		}
	}

	return perGameSettings_cardReadDMA == -1 ? DEFAULT_CARD_READ_DMA : perGameSettings_cardReadDMA;
}

/**
 * Disable asynch card read for a specific game.
 */
bool setAsyncCardRead() {
	if (!ms().ignoreBlacklists) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(asyncReadExcludeList)/sizeof(asyncReadExcludeList[0]); i++) {
			if (memcmp(gameTid[CURPOS], asyncReadExcludeList[i], 3) == 0) {
				// Found match
				return false;
			}
		}
	}

	return perGameSettings_asyncCardRead == -1 ? DEFAULT_ASYNC_CARD_READ : perGameSettings_asyncCardRead;
}

void unlaunchRomBoot(std::string_view rom) { HG_GUEST_UNREACHABLE();
	snd().stopStream();
	std::u16string path(FontGraphic::utf8to16(rom));
	if (path.substr(0, 3) == u"sd:") {
		path = u"sdmc:" + path.substr(3);
	}

	tonccpy((u8*)0x02000800, unlaunchAutoLoadID, 12);
	*(u16*)(0x0200080C) = 0x3F0;		// Unlaunch Length for CRC16 (fixed, must be 3F0h)
	*(u16*)(0x0200080E) = 0;			// Unlaunch CRC16 (empty)
	*(u32*)(0x02000810) = 0;			// Unlaunch Flags
	*(u32*)(0x02000810) |= BIT(0);		// Load the title at 2000838h
	*(u32*)(0x02000810) |= BIT(1);		// Use colors 2000814h
	*(u16*)(0x02000814) = 0x7FFF;		// Unlaunch Upper screen BG color (0..7FFFh)
	*(u16*)(0x02000816) = 0x7FFF;		// Unlaunch Lower screen BG color (0..7FFFh)
	toncset((u8*)0x02000818, 0, 0x20+0x208+0x1C0);		// Unlaunch Reserved (zero)
	for (uint i = 0; i < std::min(path.length(), 0x103u); i++) {
		((char16_t*)0x02000838)[i] = path[i];		// Unlaunch Device:/Path/Filename.ext (16bit Unicode,end by 0000h)
	}
	*(u16*)(0x0200080E) = swiCRC16(0xFFFF, (void*)0x02000810, 0x3F0);		// Unlaunch CRC16

	launchWaitForKeysUp();				// nothing held reaches Unlaunch's own hotkeys
	DC_FlushAll();						// Make reboot not fail
	fifoSendValue32(FIFO_USER_02, 1);	// Reboot into DSiWare title, booted via Unlaunch
	stop();
}

void unlaunchSetHiyaBoot(void) { HG_GUEST_UNREACHABLE();
	if (access("sd:/hiya.dsi", F_OK) != 0) return;

	tonccpy((u8 *)0x02000800, unlaunchAutoLoadID, 12);
	*(u16 *)(0x0200080C) = 0x3F0;			   // Unlaunch Length for CRC16 (fixed, must be 3F0h)
	*(u16 *)(0x0200080E) = 0;			   // Unlaunch CRC16 (empty)
	*(u32 *)(0x02000810) = (BIT(0) | BIT(1));	  // Load the title at 2000838h
							   // Use colors 2000814h
	*(u16 *)(0x02000814) = 0x7FFF;			   // Unlaunch Upper screen BG color (0..7FFFh)
	*(u16 *)(0x02000816) = 0x7FFF;			   // Unlaunch Lower screen BG color (0..7FFFh)
	toncset((u8 *)0x02000818, 0, 0x20 + 0x208 + 0x1C0); // Unlaunch Reserved (zero)
	for (uint i = 0; i < sizeof(hiyaNdsPath)/sizeof(hiyaNdsPath[0]); i++) {
		((char16_t*)0x02000838)[i] = hiyaNdsPath[i];		// Unlaunch Device:/Path/Filename.ext (16bit Unicode,end by 0000h)
	}
	*(u16 *)(0x0200080E) = swiCRC16(0xFFFF, (void *)0x02000810, 0x3F0); // Unlaunch CRC16
}

/**
 * Reboot into an SD game when in DS mode.
 */
void ntrStartSdGame(void) { HG_GUEST_UNREACHABLE();
	*(u32*)0x02000000 |= BIT(3);
	*(u32*)0x02000004 = 0x54455352; // 'RSET'
	if (ms().consoleModel == 0) {
		unlaunchRomBoot("sd:/_nds/TWiLightMenu/main.srldr");
	} else {
		tonccpy((u32 *)0x02000300, autoboot_bin, 0x20);
		launchWaitForKeysUp();				// nothing held reaches the rebooted menu's start
		DC_FlushAll();						// Make reboot not fail
		fifoSendValue32(FIFO_USER_02, 1);
		stop();
	}
}

void writeSoftResetId(void) {
	static bool written = false;       // always the same eight bytes: once a session (a game that waits: under its opening colour, fileBrowse.cpp staysOpen.sure)
	if (written || !sys().isRunFromSD()) return;
	int whole = 0;
#ifndef HOME_GUEST
	homeRoomSoon();
#endif

	u8 srFrontendId[8] = {'A', 'L', 'R', 'S', 4, 0, 3, 0};

	for (const char *path : {"sd:/_nds/nds-bootstrap/srBackendId.bin", "sd:/_nds/nds-bootstrap/srFrontendId.bin"}) {
		FILE* file = fopen(path, "wb");
		if (!file) continue;
		const bool all = fwrite(srFrontendId, 1, 8, file) == 8;
		firmFile(file, path);
		whole += fclose(file) == 0 && all;
	}
	written = whole == 2;
}

void dsCardLaunch() { HG_GUEST_UNREACHABLE();
	snd().stopStream();
	*(u32 *)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag
	*(u16 *)(0x02000304) = 0x1801;
	*(u32 *)(0x02000308) = 0x43415254; // "CART"
	*(u32 *)(0x0200030C) = 0x00000000;
	*(u32 *)(0x02000310) = 0x43415254; // "CART"
	*(u32 *)(0x02000314) = 0x00000000;
	*(u32 *)(0x02000318) = 0x00000013;
	*(u32 *)(0x0200031C) = 0x00000000;
	*(u16 *)(0x02000306) = swiCRC16(0xFFFF, (void *)0x02000308, 0x18);

	unlaunchSetHiyaBoot();

	launchWaitForKeysUp();				// nothing held reaches the card's start
	DC_FlushAll();						// Make reboot not fail
	fifoSendValue32(FIFO_USER_02, 1); // Reboot into DSiWare title, booted via Launcher
	stop();
}

sNDSHeader ndsCart;

/**
 * Enable widescreen for some games.
 */
void SetWidescreen(const char *filename) {
#ifdef HOME_GUEST
	// A guest starts no game itself (the loader does, homePlayFromMenu), writes no file, and must not
	// hold the card's bus words: nothing of this function is in a guest image.
	(void)filename;
#else
	const char* wideCheatDataPath = ms().secondaryDevice && (!isDSiWare[CURPOS] || (isDSiWare[CURPOS] && !ms().dsiWareToSD)) ? "fat:/_nds/nds-bootstrap/wideCheatData.bin" : "sd:/_nds/nds-bootstrap/wideCheatData.bin";
	remove(wideCheatDataPath);

	bool useWidescreen = (perGameSettings_wideScreen == -1 ? ms().wideScreen : perGameSettings_wideScreen);

	if ((isDSiMode() && sys().arm7SCFGLocked()) || ms().consoleModel < 2
	|| !useWidescreen || !widescreenFound || ms().macroMode) {
		return;
	}
	
	if (isHomebrew[CURPOS] && ms().homebrewHasWide && widescreenFound) {
		if (access("sd:/luma/sysmodules/TwlBg.cxi", F_OK) == 0) {
			rename("sd:/luma/sysmodules/TwlBg.cxi", "sd:/_nds/TWiLightMenu/TwlBg/TwlBg.cxi.bak");
		}
		if (rename("sd:/_nds/TWiLightMenu/TwlBg/Widescreen.cxi", "sd:/luma/sysmodules/TwlBg.cxi") == 0) {
			ntrStartSdGame();
		}
		return;
	}

	bool wideCheatFound = false;
	char wideBinPath[256];
	if (ms().launchType[ms().secondaryDevice] == Launch::ESDFlashcardLaunch) {
		snprintf(wideBinPath, sizeof(wideBinPath), "sd:/_nds/TWiLightMenu/extras/widescreen/%s.bin", filename);
		wideCheatFound = (access(wideBinPath, F_OK) == 0);
	}

	char s1GameTid[5];

	if (ms().slot1Launched) {
		// Reset Slot-1 to allow reading card header
		sysSetCardOwner (BUS_OWNER_ARM9);
		disableSlot1();
		for (int i = 0; i < 25; i++) { swiWaitForVBlank(); }
		enableSlot1();
		for (int i = 0; i < 15; i++) { swiWaitForVBlank(); }

		cardReadHeader((uint8*)&ndsCart);

		tonccpy(s1GameTid, ndsCart.gameCode, 4);
		s1GameTid[4] = 0;

		snprintf(wideBinPath, sizeof(wideBinPath), "sd:/_nds/TWiLightMenu/extras/widescreen/%s-%X.bin", s1GameTid, ndsCart.headerCRC16);
		wideCheatFound = (access(wideBinPath, F_OK) == 0);
	} else if (!wideCheatFound) {
		snprintf(wideBinPath, sizeof(wideBinPath), "sd:/_nds/TWiLightMenu/extras/widescreen/%s-%X.bin", gameTid[CURPOS], headerCRC[CURPOS]);
		wideCheatFound = (access(wideBinPath, F_OK) == 0);
	}

	if (isHomebrew[CURPOS]) {
		return;
	}

	mkdir(ms().secondaryDevice && (!isDSiWare[CURPOS] || (isDSiWare[CURPOS] && !ms().dsiWareToSD)) ? "fat:/_nds" : "sd:/_nds", 0777);
	mkdir(ms().secondaryDevice && (!isDSiWare[CURPOS] || (isDSiWare[CURPOS] && !ms().dsiWareToSD)) ? "fat:/_nds/nds-bootstrap" : "sd:/_nds/nds-bootstrap", 0777);

	if (wideCheatFound) {
		if (fcopy(wideBinPath, wideCheatDataPath) != 0) {
			std::string resultText = STR_FAILED_TO_COPY_WIDESCREEN;
			remove(wideCheatDataPath);
			clearText();
			printLarge(false, 0, ms().theme == TWLSettings::EThemeSaturn ? 24 : 72, resultText, Alignment::center);
			if (ms().theme != TWLSettings::EThemeSaturn) {
				fadeType = true; // Fade in from white
			}
			for (int i = 0; i < 60 * 3; i++) {
				swiWaitForVBlank(); // Wait 3 seconds
			}
			if (ms().theme != TWLSettings::EThemeSaturn) {
				fadeType = false;	   // Fade to white
				for (int i = 0; i < 25; i++) {
					swiWaitForVBlank();
				}
			}
			return;
		}
	} else {
		char *tid = ms().slot1Launched ? s1GameTid : gameTid[CURPOS];
		u16 crc16 = ms().slot1Launched ? ndsCart.headerCRC16 : headerCRC[CURPOS];

		FILE *file = fopen(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/extras/widescreen.pck" : "fat:/_nds/TWiLightMenu/extras/widescreen.pck", "rb");
		if (file) {
			u32 offset = 0, size = 0;
			std::unique_ptr<u8[]> buffer;
			if (WidescreenPack::find(file, tid, crc16, offset, size)) buffer.reset(new (std::nothrow) u8[size]);
			if (buffer && fseek(file, offset, SEEK_SET) == 0 && fread(buffer.get(), 1, size, file) == size) {
				wideCheatFound = true;
				snprintf(wideBinPath, sizeof(wideBinPath), "%s:/_nds/nds-bootstrap/wideCheatData.bin", ms().secondaryDevice && (!isDSiWare[CURPOS] || (isDSiWare[CURPOS] && !ms().dsiWareToSD)) ? "fat" : "sd");
				FILE *out = fopen(wideBinPath, "wb");
				if (out) {
					fwrite(buffer.get(), 1, size, out);
					firmFile(out, wideBinPath);
					fclose(out);
				}
			}
			fclose(file);
		}
	}
	if (wideCheatFound && widescreenFound) {
		if (access("sd:/luma/sysmodules/TwlBg.cxi", F_OK) == 0) {
			rename("sd:/luma/sysmodules/TwlBg.cxi", "sd:/_nds/TWiLightMenu/TwlBg/TwlBg.cxi.bak");
		}
		if (rename("sd:/_nds/TWiLightMenu/TwlBg/Widescreen.cxi", "sd:/luma/sysmodules/TwlBg.cxi") == 0) {
			ntrStartSdGame();
		}
	}
#endif
}

// The menu's own ground, for the way back out of the game with L+R+DOWN+B (home_close.h), if that may lead straight here.
// A start that never showed the menu has none, and leaves what the last one wrote.
static void groundForTheWayBack(CIniFile &ini) {
	if (homeSwitchMenuHidden()) return;
	u32 look[3];
	if (!ms().macroMode && tex().levelLook(look)) {
		char text[25];
		snprintf(text, sizeof(text), "%08X%08X%08X", (unsigned)look[0], (unsigned)look[1], (unsigned)look[2]);
		ini.SetString("NDS-BOOTSTRAP", HOME_LEVELS_KEY, text);
	}
	const HomeCloseSettings set = {(int)ms().theme, ms().showMainMenu, ms().autostartSlot1, ms().limitedMode, ms().languageSet, ms().regionSet};
	u16 two[2];
	const bool known = homeCloseSettingsAllow(&set) && !ms().macroMode && tex().ground(two);
	ini.SetInt("NDS-BOOTSTRAP", HOME_BACK_KEY, known ? (two[0] & 0x7FFF) | (two[1] & 0x7FFF) << 16 : -1);
#ifndef HOME_GUEST
	// (Under the picture of a game that goes on, the page's memory is the picture's: black was written here, and the loader took it for another start than the game's first.)
	const bool still = launchStillOn();
	const u16 leading = still ? launchStillLeading() : ms().theme == TWLSettings::EThemeDSi && !ms().macroMode ? d2BaseLeading() : 0;
	if (!still || leading) ini.SetInt("NDS-BOOTSTRAP", HOME_PLAIN_KEY, ms().theme == TWLSettings::EThemeDSi && !ms().macroMode ? 0x8000 | leading : 0);
#endif
}

#ifndef HOME_GUEST
// The real card in the slot, through this nds-bootstrap (cardStart.h). It comes back if that cannot be started.
void cardStart(const char *loader, bool again) {   // again: its game restarted itself, and everything is as it was
	if (!again) {
		CIniFile ini(BOOTSTRAP_INI);
		cardStartSettings(ini, (const char *)ndsCardHeader.gameCode);
		groundForTheWayBack(ini);
		if (!ini.SaveIniFile(BOOTSTRAP_INI)) { homePaperEnd(); gameWaitPower(false); return; }   // it would still name the last game
	}
	writeSoftResetId();
	gameWaitPower(true);
	snd().unloadStream();
	gameWaitLeave(WAIT_CARD, loader);
	runNdsFile(loader, 1, &loader, true, true, true, false, true, true, false, -1);
	homePaperEnd();
	gameWaitPower(false);
}

// The console's own menu, in the same way. It comes back if the nds-bootstrap on the card cannot do that.
void systemMenuStart(const char *loader) {
	CIniFile ini(BOOTSTRAP_INI);
	systemMenuSettings(ini);
	groundForTheWayBack(ini);
	if (!ini.SaveIniFile(BOOTSTRAP_INI)) { homePaperEnd(); gameWaitPower(false); return; }   // it would still name the last game
	writeSoftResetId();
	gameWaitPower(true);
	snd().unloadStream();
	gameWaitLeave(WAIT_SYSTEM, loader);
	runNdsFile(loader, 1, &loader, true, true, true, false, true, true, false, -1);
	homePaperEnd();
	gameWaitPower(false);
}
#endif

/**
 * Gets the in-game manual for a game
 */
std::string getGameManual(const char *filename) {
	char manualPath[256];
	snprintf(manualPath, sizeof(manualPath), "%s:/_nds/TWiLightMenu/extras/manuals/%s.txt", sys().isRunFromSD() ? "sd" : "fat", filename);
	if (access(manualPath, F_OK) == 0)
		return manualPath;

	snprintf(manualPath, sizeof(manualPath), "%s:/_nds/TWiLightMenu/extras/manuals/%s.txt", sys().isRunFromSD() ? "sd" : "fat", gameTid[CURPOS]);
	if (access(manualPath, F_OK) == 0)
		return manualPath;

	snprintf(manualPath, sizeof(manualPath), "%s:/_nds/TWiLightMenu/extras/manuals/%.3s.txt", sys().isRunFromSD() ? "sd" : "fat", gameTid[CURPOS]);
	if (access(manualPath, F_OK) == 0)
		return manualPath;

	return "";
}

// Where a game's disk in memory lies (its number is one of its options), and a DS game's save. folder: without its last slash.
static std::string ramDiskPath(const std::string &folder, const std::string &name) {
	return folder + "/ramdisks/" + name.substr(0, name.rfind('.')) + getImgExtension(perGameSettings_ramDiskNo);
}
std::string gameSavePath(const std::string &folder, const std::string &name) {
	const std::string save = replaceAll(name, name.substr(name.rfind('.')), getSavExtension());   // as every other place that looks for it
	if (isHomebrew[CURPOS] || ms().saveLocation == TWLSettings::ESavesFolder) return folder + "/saves/" + save;
	if (ms().saveLocation == TWLSettings::EGamesFolder) return folder + "/" + save;
	return (sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves/" : "fat:/_nds/TWiLightMenu/saves/") + nameInSavesFolder(folder, save);
}

#ifndef HOME_GUEST
// What only the menu can find out about the console: Home reads it here (gameStartSettings, homeSwitch.cpp, perGameSettings.cpp).
static void noteConsole(CIniFile &ini) {
	ini.SetInt("NDS-BOOTSTRAP", "PLAYED_BEFORE", bs().playedBefore);	// what is played from this start on lies above it (homeSwitch.cpp, playedByHops)
	ini.SetInt("NDS-BOOTSTRAP", "COLOUR_MEMORY", sys().dsiWramAccess() && !sys().dsiWramMirrored());
	ini.SetInt("NDS-BOOTSTRAP", "SCFG_LOCKED", sys().arm7SCFGLocked());
}
#endif

// All that the loader is told about a DS game's start, into what its file held: every line of the game before is set anew, or
// that game's options would be this one's. One function for the menu and for Home, which cannot write that file (it hands the
// text on). After loadPerGameSettings() and with the game's own facts at CURPOS.
void gameStartSettings(CIniFile &ini, const std::string &folder, const std::string &name, const std::string &path) {
	const bool consoleDSi = HG_GUEST_VALUE(isDSiMode(), true);	// Home: the game in front may be in DS mode, the next start is not
#ifdef HOME_GUEST
	const bool colourMemory = ini.GetInt("NDS-BOOTSTRAP", "COLOUR_MEMORY", 0);	// only the menu can look; the console is the same
#else
	const bool colourMemory = sys().dsiWramAccess() && !sys().dsiWramMirrored();
	noteConsole(ini);
#endif
	const bool phatColors = setDSPhatColors();
	const bool boostCpu = setClockSpeed(phatColors, colourMemory);
	const bool useWidescreen = (perGameSettings_wideScreen == -1 ? ms().wideScreen : perGameSettings_wideScreen);

	ini.SetString("NDS-BOOTSTRAP", "NDS_PATH", path);
	ini.SetInt("NDS-BOOTSTRAP", "HOMEBREW", 0);
	ini.SetString("NDS-BOOTSTRAP", "SAV_PATH", gameSavePath(folder, name));
	ini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", (useWidescreen && (gameTid[CURPOS][0] == 'W' || romVersion[CURPOS] == 0x57)) ? "wide" : "");
	if (!isHomebrew[CURPOS]) {
		ini.SetString("NDS-BOOTSTRAP", "MANUAL_PATH", getGameManual(name.c_str()));
	}
	ini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", (perGameSettings_ramDiskNo >= 0 && !ms().secondaryDevice) ? ramDiskPath(folder, name) : "sd:/null.img");
	ini.SetString("NDS-BOOTSTRAP", "QUIT_PATH", mainSrldrPath(sys().isRunFromSD() && (!ms().secondaryDevice || !bs().b4dsMode)));
	groundForTheWayBack(ini);
	ini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
	ini.SetInt("NDS-BOOTSTRAP", "PHAT_COLORS", phatColors);
	ini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", perGameSettings_language == -2 ? ms().gameLanguage : perGameSettings_language);
	ini.SetInt("NDS-BOOTSTRAP", "REGION", perGameSettings_region < -1 ? ms().gameRegion : perGameSettings_region);
	ini.SetInt("NDS-BOOTSTRAP", "USE_ROM_REGION", perGameSettings_region < -1 ? ms().useRomRegion : 0);
	ini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", (dsModeForced || (unitCode[CURPOS] == 0 && !consoleDSi)) ? 0 : (perGameSettings_dsiMode == -1 ? DEFAULT_DSI_MODE : perGameSettings_dsiMode));
	ini.SetInt("NDS-BOOTSTRAP", "CARD_READ_DMA", setCardReadDMA());
	if (dsiFeatures() || !ms().secondaryDevice) {
		ini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", boostCpu);
		ini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", perGameSettings_boostVram == -1 ? DEFAULT_BOOST_VRAM : perGameSettings_boostVram);
		ini.SetInt("NDS-BOOTSTRAP", "ASYNC_CARD_READ", setAsyncCardRead());
	}
	ini.SetInt("NDS-BOOTSTRAP", "DONOR_SDK_VER", SetDonorSDK());
	// Always nds-bootstrap's own choice. These used to come from keys
	// held at the launch (B/X/Y the region, RIGHT/LEFT the size): an
	// upstream hotkey nothing on screen offered, which a late B or a
	// still-held arrow set by accident (input-arbitration COLLISIONS C1).
	ini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_REGION", 0);
	ini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_SIZE", 0);
	ini.SetInt("NDS-BOOTSTRAP", "FORCE_SLEEP_PATCH", ms().forceSleepPatch);
	if (!consoleDSi && ms().secondaryDevice && sdFound()) {
		CIniFile bootstrapiniSD(BOOTSTRAP_INI);
		ini.SetInt("NDS-BOOTSTRAP", "DEBUG", bootstrapiniSD.GetInt("NDS-BOOTSTRAP", "DEBUG", 0));
		ini.SetInt("NDS-BOOTSTRAP", "LOGGING", bootstrapiniSD.GetInt("NDS-BOOTSTRAP", "LOGGING", 0));
	}
	ini.SetInt("NDS-BOOTSTRAP", "SAVE_RELOCATION", TWLSettings::ERelocOnSDCard);	// never over the save of a real card in the slot

	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_A", perGameSettings_remappedKeys[0]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_B", perGameSettings_remappedKeys[1]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_SELECT", perGameSettings_remappedKeys[2]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_START", perGameSettings_remappedKeys[3]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_RIGHT", perGameSettings_remappedKeys[4]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_LEFT", perGameSettings_remappedKeys[5]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_UP", perGameSettings_remappedKeys[6]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_DOWN", perGameSettings_remappedKeys[7]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_R", perGameSettings_remappedKeys[8]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_L", perGameSettings_remappedKeys[9]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_X", perGameSettings_remappedKeys[10]);
	ini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_Y", perGameSettings_remappedKeys[11]);
}

char filePath[PATH_MAX];
vector<char *> argarray;

// Which homebrew programs our own loader starts, so that Home can hold them; every other one starts as before, by this menu's
// boot helper. The whole choice is here. The loader's file, or null.
// Unit code 2, a program for both consoles, and 0, a DS program, are what that loader holds. 3 is a program made for the
// console's own memory: tools that write to it (never to be held in the middle of that), forwarders and loaders (one that found
// itself in the ini would start itself for ever). Nor the menu's own programs, more than one argument, or one that the console
// has not opened.
static const char *loaderForHomebrew(bool nightly) {
	if (!sys().isRunFromSD() || ms().secondaryDevice || !isDSiMode() || bs().b4dsMode || sys().arm7SCFGLocked()) return nullptr;
	const char *const loader = nightly ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds";
	// one that does not know homebrew would take the program for a game: it has no boot code for it
	return bootFSInit(loader) && access("boot:/loadi3.lz77", F_OK) == 0 ? loader : nullptr;
}
// A DSi-only title: through nds-bootstrap, where it has Home, or straight to the console's own start.
// (Asked for the row that was chosen, too, when ms().homebrewBootstrap still is the last start's.)
bool dsiWareLoader(void) {
	return ((perGameSettings_dsiwareBooter == -1 ? ms().dsiWareBooter : perGameSettings_dsiwareBooter) || (ms().secondaryDevice && bs().b4dsMode)
		|| sys().arm7SCFGLocked() || ms().consoleModel > 0) && !isHomebrew[CURPOS];
}
const char *homebrewLoader(void) {
	if (!isHomebrew[CURPOS] || isTwlm[CURPOS] || isUnlaunch[CURPOS]) return nullptr;
	if (unitCode[CURPOS] != 0 && (unitCode[CURPOS] != 2 || !isModernHomebrew[CURPOS] || perGameSettings_dsiMode == 0)) return nullptr;
	if (perGameSettings_ramDiskNo != -1 || perGameSettings_useBootstrap == 0 || argarray.size() > 2) return nullptr;
	return loaderForHomebrew(perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile);
}
// The same for the emulator that a game of another console starts in. DS programs only where the menu always had a loader for
// them (throughLoader); the others it starts itself with the console opened, which a DS program does not get from the loader.
static const char *emulatorLoader(const char *program, bool throughLoader) {
	u8 unit = 3;
	FILE *const f = strncmp(program, "sd:/_nds/", 9) == 0 && extension(program, {".nds"}) ? fopen(program, "rb") : nullptr;
	if (!f) return nullptr;
	if (fseek(f, 0x12, SEEK_SET) != 0 || fread(&unit, 1, 1, f) != 1) unit = 3;
	fclose(f);
	return unit == 2 || (unit == 0 && throughLoader) ? loaderForHomebrew(ms().bootstrapFile) : nullptr;
}

// ... and whether it will, asked before: the paper of the scene comes as the menu fades out (fileBrowse.cpp). Below, where the
// emulator is chosen, it goes again should that come out otherwise.
bool heldInEmulator(const char *name) {
	if (ms().secondaryDevice) return false;
	switch (NavListing::rowIconType(name)) {
	case 1: return !ms().gbaR3Test && emulatorLoader(ms().consoleModel > 0 ? "sd:/_nds/GBARunner2_arm7dldi_3ds.nds" : "sd:/_nds/GBARunner2_arm7dldi_dsi.nds", true);
	case 2: case 3: return emulatorLoader("sd:/_nds/TWiLightMenu/emulators/gameyob.nds", false);
	case 7: return ms().mdEmulator != 2 && (ms().mdEmulator != 3 || getFileSize(name) <= 0x300000) && emulatorLoader("sd:/_nds/TWiLightMenu/emulators/jEnesisDS.nds", true);
	case 8: return !ms().newSnesEmuVer && emulatorLoader("sd:/_nds/TWiLightMenu/emulators/SNEmulDS-legacy.nds", true);
	case 19: return extension(name, {".fv"}) && emulatorLoader((flashcardFound() && io_dldi_data->driver_sz_log2 >= 0xF) ? "sd:/_nds/TWiLightMenu/apps/FastVideoDS32.nds" : "sd:/_nds/TWiLightMenu/apps/FastVideoDS.nds", false);
	}
	return false;
}

// Where such an emulator's game (its disk in memory: rom) keeps its battery save: with the DS games' saves, wherever the settings say. With the game's
// whole name: one of another console may have the same but for that. The loader makes the file, if the game has save memory at all.
static std::string batterySave(const std::string &rom) {
	const size_t slash = rom.rfind('/');
	if (slash == std::string::npos) return "";
	const std::string folder = rom.substr(0, slash), name = rom.substr(slash) + ".srm";
	if (ms().saveLocation == TWLSettings::ETWLMFolder) return "sd:/_nds/TWiLightMenu/saves" + name;
	return folder + (ms().saveLocation == TWLSettings::EGamesFolder ? "" : "/saves") + name;
}
// ... and what that loader reads. arg null: an emulator's start that is in the loader's usual file already, with its disk in
// memory. Any other has a file of its own (HOMEBREW_INI), named to the loader: some programs (older loaders, forwarders) read the usual one to
// start the last game, and would find themselves there.
// False: not written, nothing may be started.
static __attribute__((noinline)) bool homebrewForLoader(const char *program, const char *arg, int language, bool boostCpu, bool boostVram) {
	CIniFile ini(BOOTSTRAP_INI);
	ini.SetInt("NDS-BOOTSTRAP", "HOMEBREW", 1);
	ini.SetString("NDS-BOOTSTRAP", "HOMEBREW_SAVE", arg ? "" : batterySave(ini.GetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "")));
	if (arg) {
		ini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", arg);
		ini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
	}
	ini.SetString("NDS-BOOTSTRAP", "NDS_PATH", program);
	ini.SetString("NDS-BOOTSTRAP", "SAV_PATH", "");
	ini.SetString("NDS-BOOTSTRAP", "MANUAL_PATH", "");
	ini.SetString("NDS-BOOTSTRAP", "QUIT_PATH", mainSrldrPath(true));
	groundForTheWayBack(ini);
	ini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
	ini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", language);
	ini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", boostCpu);
	ini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", boostVram);
#ifndef HOME_GUEST
	noteConsole(ini);
#endif
	if (!ini.SaveIniFile(arg ? HOMEBREW_INI : BOOTSTRAP_INI)) return false;
	writeSoftResetId();
	createEsrbSplash();   // it has none: the last game's goes, which would stand in for the scene
	return true;
}

// B on a page that says why a start failed: the menu, from the start. The list still held the file that would not start, and that one was tried again:
// both screens stayed white for good.
__attribute__((noinline)) static void menuFromTheStart() {
	const char *menu[1] = {sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"};
	runNdsFile(menu[0], 1, menu, sys().isRunFromSD(), true, false, false, true, true, false, -1);
	stop();
}

// A start that was refused before anything was handed over (launchRefused(), error LAUNCH_REFUSED). launchFailed() has already
// taken the preparation back, so the menu carries on instead of stopping: the caller has shown its start-failed sheet and
// faded to white; this takes back what the lead-in changed, and the caller goes round the main loop into browseForFile() again.
// The refusal's own sheet, in place of "Start failed. Error 16": what to do, in plain words.
// Only a part of one's own refuses (common/navHooks.h); without one, none of this is in the program.
static bool wasRefused(int err) { return NAV_REFUSES && err == LAUNCH_REFUSED; }
__attribute__((noinline)) static void launchRefusedSheet() {
	dropQueuedText(false);   // the caller's "Start failed. Error 16" lines
	clearText();
	printLarge(false, 4, 4, "Couldn't start game");
	printSmall(false, 4, 24, "Try turning your DSi off and on.");
	printSmall(false, 4, 42, STR_PRESS_B_RETURN);
}
// Back to the menu only where the menu can come back whole: without DSi features the launch has already
// unloaded the menu's sound effects and the top photo, so there the old way stays (the menu starts again).
static bool launchRefusedGoesBack(int err) { return wasRefused(err) && dsiFeatures(); }
static void launchRefusedBackToMenu() {
	navLogNote("launch: refused; back to the menu");
	argarray.clear();   // strdup'd names and fixed strings mixed: dropped, not freed (a few bytes)
	applaunch = false;
	applaunchprep = false;
	showProgressIcon = false;
	homeSwitchRevealMenu();   // a refused Home Switch launch: the menu it kept hidden is shown
	launchCardOver();
	clearText();
	updateText(false);
	fifoSendValue32(FIFO_USER_01, 0);   // the ARM7 takes its sound fade back
	gameSfxMusicBack();
	navTraceState("launch.refused.back");   // the memory left for the music's buffers, on record
	snd().beginStream();                 // music only stopped: on again
	if (!snd().streamIsPlaying()) {      // music unloaded for the hand-over: load it again
		snd().loadStream(false);
		snd().beginStream();
	}
	// The committed launch left its last picture on the top screen and stopped the game case's painting:
	// the top's own picture back, painting on again, or the top came back as a blank plate.
	gamePreviewRestoreTopAfterRefusedLaunch();
	gameCasePausePaint(false);
	whiteScreen = false;
	controlTopBright = true;
	// The browse screen lets go of the top screen as soon as it starts, mid-fade: without this the top
	// stayed near white for good after a refused launch.
	topFadeInAfterRefusedLaunch = true;
	fadeSpeed = true;
	fadeType = true;
}

#ifdef HOME_GUEST
void saveRefusedSheet(SaveFile::Made) {}   // Home starts nothing itself
void startUnwrittenSheet() {}
static bool noDSiWareLoan() { return false; }
static SaveFile::Made lendDSiWareSaves(const sNDSHeaderExt &) { return SaveFile::Made::Unreadable; }
static bool dsiWareSavesDue() { return false; }
static SaveFile::Made bringDSiWareSavesHome() { return SaveFile::Made::Whole; }
bool optionsReadOrAccepted() { return true; }
static bool newSaveAccepted() { return true; }
static bool dsiWareSavePaths(const std::string &, const std::string &) { return false; }
static bool newSaveBegins(const sNDSHeaderExt &, const std::string &, const std::string &) { return false; }
#else
// A DSiWare from the flashcard plays from the SD card, and its saves go there on loan (saveFile.h, noLoan).
static const char *const dsiWareLoans[] = {"sd:/_nds/TWiLightMenu/tempDSiWare.pub", "sd:/_nds/TWiLightMenu/tempDSiWare.prv", "sd:/_nds/TWiLightMenu/tempDSiWare.bnr"};
// What still lies there from another game goes aside, before the settings say that the loans are this one's.
static bool noDSiWareLoan() {
	for (const char *loan : dsiWareLoans) if (!SaveFile::noLoan(loan)) return false;
	return true;
}
static SaveFile::Made lendDSiWareSaves(const sNDSHeaderExt &header) {
	const std::string *const at[] = {&ms().dsiWarePubPath, &ms().dsiWarePrvPath, &ms().dsiWareBnrPath};
	const bool has[] = {header.pubSavSize > 0, header.prvSavSize > 0, (header.dsi_flags & BIT(2)) != 0};
	SaveFile::Made made = SaveFile::Made::Whole;
	for (int i = 0; i < 3 && made == SaveFile::Made::Whole; i++) if (has[i]) made = SaveFile::copy(at[i]->c_str(), dsiWareLoans[i]);
	if (made != SaveFile::Made::Whole) for (const char *loan : dsiWareLoans) SaveFile::away(loan);   // copies nobody has played on
	return made;
}
// Only while the settings still name the game they belong to: the last one started, a DSiWare on the flashcard.
static bool dsiWareSavesDue() {
	if (!ms().previousUsedDevice || !bothSDandFlashcard() || ms().launchType[ms().previousUsedDevice] != Launch::EDSiWareLaunch) return false;
	const std::string *const at[] = {&ms().dsiWarePubPath, &ms().dsiWarePrvPath, &ms().dsiWareBnrPath};
	for (int i = 0; i < 3; i++) if (SaveFile::due(dsiWareLoans[i], at[i]->c_str())) return true;
	return false;
}
// Not Whole: one of them stays on the SD card. The menu's next start tries again, and so does the next DSiWare before it starts.
static SaveFile::Made bringDSiWareSavesHome() {
	const std::string *const at[] = {&ms().dsiWarePubPath, &ms().dsiWarePrvPath, &ms().dsiWareBnrPath};
	SaveFile::Made all = SaveFile::Made::Whole;
	for (int i = 0; i < 3; i++) {
		const SaveFile::Made made = SaveFile::bringHome(dsiWareLoans[i], at[i]->c_str());
		if (made != SaveFile::Made::Whole) all = made;
	}
	return all;
}

// What the row has asked before this start left it, and the pages below need not ask any more (fileBrowse.cpp, prepareGameLaunch).
unsigned char startSaid = 0;

// A page instead of the start: both screens go white; the words come between these two.
__attribute__((noinline)) static void refusedSheetOpens() {
	homePaperEnd();
	launchCardOver();
	if (ms().theme == TWLSettings::EThemeHBL) {
		displayGameIcons = false;
	} else if (ms().theme != TWLSettings::EThemeSaturn) {
		fadeType = false;
		while (!screenFadedOut()) swiWaitForVBlank();
		whiteScreen = true;
		gameOverviewLeft();   // before the upper screen is cleared: it puts the theme back round the stage
		tex().clearTopScreen();
	}
	gameOverviewLeft();
	clearText();
}
// Until B; with `goOn` until A or B, and whether it was A. A counts once the page has been seen.
__attribute__((noinline)) static bool refusedSheetCloses(bool goOn) {
	updateText(false);
	fadeSpeed = true;
	fadeType = true;
	NavDialogInput input(NavArb::CtxDialog);
	if (goOn) {
		while (!screenFadedIn()) swiWaitForVBlank();
		input.shown();
	}
	unsigned action;
	do {
		checkSdEject();
		swiWaitForVBlank();
		action = input.take();
	} while (action != NavArb::ActDialogCancel && !(goOn && action == NavArb::ActDialogOk));
	fadeType = false;
	for (int i = 0; i < 25; i++) swiWaitForVBlank();
	if (ms().theme == TWLSettings::EThemeHBL) displayGameIcons = true;
	return action == NavArb::ActDialogOk;
}
// The game's save could not be made, lengthened or read (saveFile.h): why it was not started, and back to the menu.
__attribute__((noinline)) void saveRefusedSheet(SaveFile::Made made) {
	navLogNote(made == SaveFile::Made::Full ? "launch: no room for the save; back to the menu" : "launch: the save could not be read or written; back to the menu");
	refusedSheetOpens();
	if (sys().cardsAreReadOnly()) {   // the menu on a card that needs a check (SystemDetails::cardsReadOnly)
		printLarge(false, 4, 4, "SD card problem");
		printSmall(false, 4, 24, "Check it on a computer");
		printSmall(false, 4, 36, "before you play.");
	} else if (made == SaveFile::Made::Full) {
		printLarge(false, 4, 4, "SD card full");
		printSmall(false, 4, 24, "There's no room for this game's save.");
	} else if (made == SaveFile::Made::Unreadable) {
		printLarge(false, 4, 4, "Couldn't load your save");
		printSmall(false, 4, 24, "If it keeps happening, check your");
		printSmall(false, 4, 36, "SD card on a computer.");
	} else {
		printLarge(false, 4, 4, "Couldn't create a save");
		printSmall(false, 4, 24, "Check your SD card on a computer.");
	}
	printSmall(false, 4, 54, STR_PRESS_B_RETURN);
	refusedSheetCloses(false);
}
// What the loader reads before a start, or what brings a lent save home, could not be written: the loader would start the last game
// again, with the last game's save. So nothing is started.
__attribute__((noinline)) void startUnwrittenSheet() {
	navLogNote("launch: the start's own settings could not be written; back to the menu");
	refusedSheetOpens();
	printLarge(false, 4, 4, "SD card problem");
	printSmall(false, 4, 24, "Check it on a computer");
	printSmall(false, 4, 36, "before you play.");
	printSmall(false, 4, 66, STR_PRESS_B_RETURN);
	refusedSheetCloses(false);
}
// After loadPerGameSettings(), before a start: the game's own options, the number of its save among them, are there or are said
// to be missing. What could not be read are the defaults and save 1: never without a word. A goes on with them, or a damaged
// settings file would keep every game shut.
__attribute__((noinline)) bool optionsReadOrAccepted() {
	if (!homeSettingsError()[0] || startSaid & StartSaidOptions) return true;
	navLogNote("launch: the game's own options could not be read");
	refusedSheetOpens();
	printLarge(false, 4, 4, "Couldn't load game options");
	printSmall(false, 4, 24, "The game will use the default");
	printSmall(false, 4, 36, "options and save slot 1.");
	printSmall(false, 4, 54, "\uE000 Start anyway   \uE001 Back");
	return refusedSheetCloses(true);
}
// The start's own word for codes chosen before the menu looked at their room (cheatsThatFit.h).
__attribute__((noinline)) static bool cheatsLeftOutAccepted() {
	navLogNote("launch: no room for all the chosen cheats");
	refusedSheetOpens();
	printLarge(false, 4, 4, "Too many cheats");
	printSmall(false, 4, 24, "Some were turned off.");
	printSmall(false, 4, 42, "\uE000 Start   \uE001 Back");
	return refusedSheetCloses(true);
}
// Where a DSiWare has its saves when it is started from here: ms().dsiWarePubPath, dsiWarePrvPath, dsiWareBnrPath. -> one save in a DS game's form
__attribute__((noinline)) static bool dsiWareSavePaths(const std::string &romFolderNoSlash, const std::string &filename) {
	const std::string typeToReplace = filename.substr(filename.rfind('.'));
	ms().dsiWarePubPath = romFolderNoSlash + "/saves/" + filename;
	if (ms().saveLocation == TWLSettings::ETWLMFolder) {
		std::string twlmSavesFolder = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves" : "fat:/_nds/TWiLightMenu/saves";
		mkdir(twlmSavesFolder.c_str(), 0777);
		ms().dsiWarePubPath = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, filename);
	} else if (ms().saveLocation == TWLSettings::EGamesFolder) {
		ms().dsiWarePubPath = romFolderNoSlash + "/" + filename;
	} else {
		mkdir("saves", 0777);
	}
	ms().dsiWarePrvPath = ms().dsiWarePubPath;
	ms().dsiWareBnrPath = ms().dsiWarePubPath;
	const bool savFormat = (ms().secondaryDevice && (!isDSiMode() || !sys().scfgSdmmcEnabled() || bs().b4dsMode));
	if (savFormat) {
		ms().dsiWarePubPath = replaceAll(ms().dsiWarePubPath, typeToReplace, getSavExtension());
		ms().dsiWarePrvPath = ms().dsiWarePubPath;
	} else {
		ms().dsiWarePubPath = replaceAll(ms().dsiWarePubPath, typeToReplace, getPubExtension());
		ms().dsiWarePrvPath = replaceAll(ms().dsiWarePrvPath, typeToReplace, getPrvExtension());
	}
	ms().dsiWareBnrPath = replaceAll(ms().dsiWareBnrPath, typeToReplace, getBnrExtension());
	return savFormat;
}
// An installed program begins a new save with this start (savesFolder.h). Unlaunch plays with a save beside the program: ours is moved there at the
// start, and lies there still when title has not moved it back.
__attribute__((noinline)) static bool newSaveBegins(const sNDSHeaderExt &header, const std::string &folder, const std::string &name) {
	const auto beside = [&](const char *end) { return !SaveFile::look((folder + "/" + replaceAll(name, name.substr(name.rfind('.')), end)).c_str()).empty(); };
	return (header.pubSavSize > 0 || header.prvSavSize > 0) && firstSaveOfInstalled(folder, name, ms().dsiWarePubPath, ms().dsiWarePrvPath)
	 && (dsiWareLoader() || !(beside(".pub") || beside(".prv")));
}
// The same, asked by the row before the start leaves it. The one started last is left to the start: its save may still have to come from the shared name.
bool newSaveDue(const std::string &path) {
	const size_t slash = path.rfind('/');
	if (slash == path.npos || path.find('.', slash) == path.npos || !strcasecmp(ms().dsiWareSrlPath.c_str(), path.c_str())) return false;
	const std::string folder = path.substr(0, slash), name = path.substr(slash + 1);
	if (nameInSavesFolder(folder, name) == name) return false;
	const std::unique_ptr<sNDSHeaderExt> header(new (std::nothrow) sNDSHeaderExt);
	FILE *program = header ? fopen(path.c_str(), "rb") : nullptr;
	if (!program) return false;
	const bool read = fread(header.get(), 1, sizeof(*header), program) == sizeof(*header);
	fclose(program);
	const std::string pub = ms().dsiWarePubPath, prv = ms().dsiWarePrvPath, bnr = ms().dsiWareBnrPath;
	dsiWareSavePaths(folder, name);
	const bool due = read && newSaveBegins(*header, folder, name);
	ms().dsiWarePubPath = pub; ms().dsiWarePrvPath = prv; ms().dsiWareBnrPath = bnr;
	return due;
}
// An installed program's first start from here (savesFolder.h firstSaveOfInstalled): said before its save is made, and so only once.
__attribute__((noinline)) static bool newSaveAccepted() {
	if (startSaid & StartSaidNewSave) return true;
	navLogNote("launch: an installed program begins a new save");
	refusedSheetOpens();
	printLarge(false, 4, 4, "You're starting a new save");
	printSmall(false, 4, 24, "Your DSi Menu save");
	printSmall(false, 4, 36, "won't be changed.");
	printSmall(false, 4, 54, "\uE000 Start   \uE001 Back");
	return refusedSheetCloses(true);
}
#endif
static void startRefused() {
	if (!dsiFeatures()) {   // given up for the start ("Free some RAM" in browseForFile)
		snd().reloadSfxData();
		tex().reloadPhotoBuffer();
	}
	launchRefusedBackToMenu();
}
static void saveRefused(SaveFile::Made made) {
#ifndef HOME_GUEST
	if (navStartNoteShows()) {   // the game itself says it, in the row
		navLogNote("launch: no save, no start; the title box says why");
		refusedSheetOpens();
		navStartFailed(sys().cardsAreReadOnly() ? NavStartWhy::CardCheck : made == SaveFile::Made::Full ? NavStartWhy::Full
			: made == SaveFile::Made::Unreadable ? NavStartWhy::SaveUnread : NavStartWhy::SaveUnmade);
	} else
#endif
	saveRefusedSheet(made);
	startRefused();
}
static void startUnwritten() {
#ifndef HOME_GUEST
	if (navStartNoteShows()) {   // as in saveRefused()
		navLogNote("launch: the start's own settings could not be written; the title box says why");
		refusedSheetOpens();
		navStartFailed(NavStartWhy::CardCheck);
	} else
#endif
	startUnwrittenSheet();
	startRefused();
}

// A start that came back with a number, where the menu starts anew afterwards: the game says why there, in its title box, instead of a
// page here. False: the page. `alone`: a start without a menu (homeSwitchStraightOn), whose game nobody has named yet.
__attribute__((noinline)) static bool startFailedKept(bool alone, NavStartWhy why, int err) {
#ifndef HOME_GUEST
	if (wasRefused(err) || !navStartNoteShows()) return false;
	char note[64];
	snprintf(note, sizeof(note), "launch: failed, error %d; said by the title box", err);
	navLogNote(note);
	if (alone) navStartNoteFor(navLibraryLaunched());   // homeSwitchStraightOn has written it down
	navStartFailed(why);
	return navStartNoteKeep();
#else
	return false;
#endif
}
static void startFailedLeaves() {
	fadeType = false;	// Fade to white
	for (int i = 0; i < 25; i++) swiWaitForVBlank();
	menuFromTheStart();
}

void doPause() {
	NavDialogInput pauseInput(NavArb::CtxDialog);
	pauseInput.shown();
	while (1) {
		const unsigned action = pauseInput.take();
		if (action == NavArb::ActDialogStart || action == NavArb::ActDialogCancel)
			break;
		snd().updateStream();
		swiWaitForVBlank();
	}
}

void loadGameOnFlashcard(const char *ndsPath, bool dsGame) {
	bool runNds_boostCpu = false;
	bool runNds_boostVram = false;
	std::string filename = ndsPath;
	const size_t last_slash_idx = filename.find_last_of("/");
	if (std::string::npos != last_slash_idx) {
		filename.erase(0, last_slash_idx + 1);
	}

	loadPerGameSettings(filename);
	if (dsGame && !optionsReadOrAccepted()) menuFromTheStart();   // before a save is moved

	if (dsiFeatures() && dsGame) {
		runNds_boostCpu = perGameSettings_boostCpu == -1 ? DEFAULT_BOOST_CPU : perGameSettings_boostCpu;
		runNds_boostVram = perGameSettings_boostVram == -1 ? DEFAULT_BOOST_VRAM : perGameSettings_boostVram;
	}
	if (dsGame) {
		// Move .sav outside of "saves" folder for flashcard kernel usage
		std::string typeToReplace = filename.substr(filename.rfind('.'));

		std::string savename = replaceAll(filename, typeToReplace, getSavExtension());
		std::string savenameFc = replaceAll(filename, typeToReplace, ".sav");
		std::string romfolder = ndsPath;
		while (!romfolder.empty() && romfolder[romfolder.size()-1] != '/') {
			romfolder.resize(romfolder.size()-1);
		}
		std::string romFolderNoSlash = romfolder;
		RemoveTrailingSlashes(romFolderNoSlash);
		chdir(romFolderNoSlash.c_str());
		std::string savepath = romFolderNoSlash + "/saves/" + savename;
		if (ms().saveLocation == TWLSettings::ETWLMFolder) {
			std::string twlmSavesFolder = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves" : "fat:/_nds/TWiLightMenu/saves";
			mkdir(twlmSavesFolder.c_str(), 0777);
			savepath = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, savename);
		} else if (ms().saveLocation == TWLSettings::EGamesFolder) {
			savepath = romFolderNoSlash + "/" + savename;
		} else {
			mkdir("saves", 0777);
		}
		std::string savepathFc = romFolderNoSlash + "/" + savenameFc;
		if (savepath[0] == savepathFc[0] && savepath[1] == savepathFc[1] && savepath[2] == savepathFc[2]) {
			rename(savepath.c_str(), savepathFc.c_str());
		} else {
#ifndef HOME_GUEST   // Home starts nothing itself
			const SaveFile::Made made = SaveFile::copy(savepath.c_str(), savepathFc.c_str());
			if (made != SaveFile::Made::Whole) {   // nor may the title program take what lies there for this game's newest save
				ms().launchType[ms().secondaryDevice] = Launch::ENoLaunch;
				ms().internetBrowserLaunched = false;
				ms().saveSettings();
				saveRefusedSheet(made);
				menuFromTheStart();
				return;
			}
#endif
		}
	}

	std::string fcPath;
	int err = 0;
	snd().stopStream();

	if ((memcmp(io_dldi_data->iface_name, "R4iDSN", 6) == 0)
	 || (memcmp(io_dldi_data->iface_name, "R4iTT", 5) == 0)
	 || (memcmp(io_dldi_data->iface_name, "Acekard AK2", 11) == 0)
     || (memcmp(io_dldi_data->iface_name, "Ace3DS+", 7) == 0)) {
		if (sys().hasRegulableBacklight()) {
			CIniFile backlightini("fat:/_wfwd/backlight.ini");
			backlightini.SetInt("brightness", "brightness", *(int*)HG_RELOC(0x02003000));
			backlightini.SaveIniFile("fat:/_wfwd/backlight.ini");
		}
		CIniFile fcrompathini("fat:/_wfwd/lastsave.ini");
		fcPath = replaceAll(ndsPath, "fat:/", woodfat);
		fcrompathini.SetString("Save Info", "lastLoaded", fcPath);
		fcrompathini.SaveIniFile("fat:/_wfwd/lastsave.ini");
		err = runNdsFile("fat:/Wfwd.dat", 0, NULL, sys().isRunFromSD(), true, true, true, runNds_boostCpu, runNds_boostVram, false, -1);
	} else if (memcmp(io_dldi_data->iface_name, "DSTWO(Slot-1)", 13) == 0) {
		CIniFile fcrompathini("fat:/_dstwo/autoboot.ini");
		fcPath = replaceAll(ndsPath, "fat:/", dstwofat);
		fcrompathini.SetString("Dir Info", "fullName", fcPath);
		fcrompathini.SaveIniFile("fat:/_dstwo/autoboot.ini");
		err = runNdsFile("fat:/_dstwo/autoboot.nds", 0, NULL, sys().isRunFromSD(), true, true, true, runNds_boostCpu, runNds_boostVram, false, -1);
	} else if ((memcmp(io_dldi_data->iface_name, "TTCARD", 6) == 0)
			|| (memcmp(io_dldi_data->iface_name, "DSTT", 4) == 0)
			|| (memcmp(io_dldi_data->iface_name, "DEMON", 5) == 0)
			|| (memcmp(io_dldi_data->iface_name, "R4(DS) - Revolution for DS", 26) == 0)
			|| (memcmp(io_dldi_data->iface_name, "R4TF", 4) == 0)
			|| (memcmp(io_dldi_data->iface_name, "DSONE", 5) == 0)
			|| (memcmp(io_dldi_data->iface_name, "M3DS", 4) == 0)
			|| (memcmp(io_dldi_data->iface_name, "M3-DS", 5) == 0)) {
		CIniFile fcrompathini("fat:/TTMenu/YSMenu.ini");
		fcPath = replaceAll(ndsPath, "fat:/", slashchar);
		fcrompathini.SetString("YSMENU", "AUTO_BOOT", fcPath);
		fcrompathini.SaveIniFile("fat:/TTMenu/YSMenu.ini");
		err = runNdsFile("fat:/YSMenu.nds", 0, NULL, sys().isRunFromSD(), true, true, true, runNds_boostCpu, runNds_boostVram, false, -1);
	}

#ifndef HOME_GUEST   // (Home has no paper of its own)
	homePaperEnd();
#endif
	launchCardOver();
	gameOverviewLeft();
	char text[64];
	snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
	clearText(false);
	if (err == 0) {
		printLarge(false, 4, 4, STR_ERROR_FLASHCARD_UNSUPPORTED);
		printLarge(false, 4, 68, io_dldi_data->iface_name);
		printSmall(false, 4, 90, STR_PRESS_B_RETURN);
	} else {
		printLarge(false, 4, 4, text);
		printSmall(false, 4, 20, STR_PRESS_B_RETURN);
	}
	updateText(false);
	fadeSpeed = true; // Fast fading
	if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
		whiteScreen = true;
		tex().clearTopScreen();
	}
	fadeType = true;	// Fade from white
	NavDialogInput errorInput(NavArb::CtxDialog);
	unsigned errorAction = 0;
	do {
		errorAction = errorInput.take();
		checkSdEject();
		swiWaitForVBlank();
	} while (errorAction != NavArb::ActDialogCancel);
	fadeType = false;	// Fade to white
	for (int i = 0; i < 25; i++) {
		swiWaitForVBlank();
	}
	menuFromTheStart();
}

// Zeros from here to the end of a file being made or lengthened. They have to be written: the
// card library lengthens a file on a seek without clearing it, and a new save then starts with
// whatever the card held there before.
static void fillFile(FILE *f, u32 from, const u32 size) {
	static const u32 most = 0x8000;
	u8 few[0x200];
	u8 *zeros = (u8 *)malloc(most);
	const u32 room = zeros ? most : sizeof(few);
	if (!zeros) zeros = few;
	toncset(zeros, 0, room);
	fseek(f, from, SEEK_SET);
	while (from < size) {
		const u32 n = std::min(room - from % room, size - from);
		if (fwrite(zeros, 1, n, f) != n) break;
		from += n;
		if (size >= 192) progressBarLength = from / (size / 192);
	}
	if (zeros != few) free(zeros);
}

// A DSi-only title's save as createDSiWareSave() leaves it, but with what the card held there before in place of the
// zeros: its file table never began as one, so nothing has ever been kept in it.
static bool dsiWareSaveSpoiled(const char *path) {
	FATHeader h;
	u8 table[3];
	u32 end[2];             // the loader's own notes on a save it keeps as one file: 1 = there is one, its length
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	const bool read = fread(&h, sizeof(h), 1, f) == 1 && fread(table, sizeof(table), 1, f) == 1
		&& fseek(f, -(long)sizeof(end), SEEK_END) == 0 && fread(end, sizeof(end), 1, f) == 1;
	fclose(f);
	return read && memcmp(h.BS_OEMName, "MSWIN4.1", 8) == 0 && h.BS_VolID == 0x12345678 && h.BS_BootSign == 0xAA55
		&& end[0] != 1 && (table[0] | table[1] | table[2]) != 0 && (table[1] & table[2]) != 0xFF; // none yet; one that has begun
}

// A save made or lengthened, or the file as it was (saveFile.h).
static SaveFile::Made growFile(const char *path, const SaveFile::Look &before, u32 size) {
	return SaveFile::make(path, before, size, fillFile);
}

// From NTM
// https://github.com/Epicpkmn11/NTM/blob/db69aca1b49733da51f64ee857ac9b861b1c468c/arm9/src/sav.c#L7-L93
SaveFile::Made createDSiWareSave(const char *path, int size) {
	const u16 sectorSize = 0x200;

	// More than 30 MB is no DSiWare save (a header full of anything), and the counting below would never end
	if (!path || size < sectorSize || size > 0x1E00000)
		return SaveFile::Made::Unreadable;

	//fit maximum sectors for the size
	const u16 maxSectors = size / sectorSize;
	u16 sectorCount = 1;
	u16 secPerTrk = 1;
	u16 numHeads = 1;
	u16 sectorCountNext = 0;
	while (sectorCountNext <= maxSectors) {
		sectorCountNext = secPerTrk * (numHeads + 1) * (numHeads + 1);
		if (sectorCountNext <= maxSectors) {
			numHeads++;
			sectorCount = sectorCountNext;

			secPerTrk++;
			sectorCountNext = secPerTrk * numHeads * numHeads;
			if (sectorCountNext <= maxSectors) {
				sectorCount = sectorCountNext;
			}
		}
	}
	sectorCountNext = (secPerTrk + 1) * numHeads * numHeads;
	if (sectorCountNext <= maxSectors) {
		secPerTrk++;
		sectorCount = sectorCountNext;
	}

	u8 secPerCluster = (sectorCount > (8 << 10)) ? 8 : (sectorCount > (1 << 10) ? 4 : 1);

	u16 rootEntryCount = size < 0x8C000 ? 0x20 : 0x200;

	#define ALIGN_TO_MULTIPLE(v, a) (((v) % (a)) ? ((v) + (a) - ((v) % (a))) : (v))
	u16 totalClusters = ALIGN_TO_MULTIPLE(sectorCount, secPerCluster) / secPerCluster;
	u32 fatBytes = (ALIGN_TO_MULTIPLE(totalClusters, 2) / 2) * 3; // 2 sectors -> 3 byte
	u16 fatSize = ALIGN_TO_MULTIPLE(fatBytes, sectorSize) / sectorSize;


	FATHeader h;
	toncset(&h, 0, sizeof(FATHeader));

	h.BS_JmpBoot[0] = 0xE9;
	h.BS_JmpBoot[1] = 0;
	h.BS_JmpBoot[2] = 0;

	tonccpy(h.BS_OEMName, "MSWIN4.1", 8);

	h.BPB_BytesPerSec = sectorSize;
	h.BPB_SecPerClus = secPerCluster;
	h.BPB_RsvdSecCnt = 0x0001;
	h.BPB_NumFATs = 0x02;
	h.BPB_RootEntCnt = rootEntryCount;
	h.BPB_TotSec16 = sectorCount;
	h.BPB_Media = 0xF8; // "hard drive"
	h.BPB_FATSz16 = fatSize;
	h.BPB_SecPerTrk = secPerTrk;
	h.BPB_NumHeads = numHeads;
	h.BS_DrvNum = 0x05;
	h.BS_BootSig = 0x29;
	h.BS_VolID = 0x12345678;
	tonccpy(h.BS_VolLab, "VOLUMELABEL", 11);
	tonccpy(h.BS_FilSysType,"FAT12   ", 8);
	h.BS_BootSign = 0xAA55;

	// One that is there and not empty is a spoiled one (dsiWareSaveSpoiled): it is kept beside the new one.
	std::string aside;
	if (const SaveFile::Look before = SaveFile::look(path); before.is == SaveFile::Look::Unreadable) return SaveFile::Made::Unreadable;
	else if (!before.empty() && (aside = SaveFile::putAside(path)).empty()) return SaveFile::Made::Unreadable;
	showProgressBar = !launchCardOn();
	const SaveFile::Made made = SaveFile::make(path, SaveFile::look(path), size, [&h](FILE *file, u32, u32 whole) {
		fwrite(&h, sizeof(FATHeader), 1, file); // Write header
		fillFile(file, sizeof(FATHeader), whole); // Pad rest of the file
	});
	showProgressBar = false;
	if (made != SaveFile::Made::Whole && !aside.empty()) rename(aside.c_str(), path);
	return made;
}

static SaveFile::Made makeDSiWareBanner(const char *path) {
	return SaveFile::make(path, SaveFile::look(path), 0x4000, [](FILE *f, u32, u32 size) {
		const u16 ver = NDS_BANNER_VER_DSi;
		fwrite(&ver, sizeof(u16), 1, f);
		fillFile(f, sizeof(u16), size);
	});
}

// How large this game's save is.
u32 saveSizeOf(const char *gameTid) {
	u32 savesize = 524288; // 512KB (default size for most games)

#if defined(HOME_GUEST) && HOME_GUEST_ASSETS_ON_STORAGE
	{
		u32 gameTidHex = 0;
		tonccpy(&gameTidHex, gameTid, 4);
		const u32 saveMemType = romListSaveMemType(gameTidHex);
		if (saveMemType != 0xFFFFFFFF) savesize = sramlen[saveMemType];
	}
#else
	if (const int kind = SaveSizes::kindOf(gameTid); kind >= 0) savesize = sramlen[kind];
#endif
	return savesize;
}

// Anything but Whole: the game must not be started (saveRefused).
SaveFile::Made createSaveFile(const char* savePath, const bool isHomebrew, const char* gameTid) {
	if (isHomebrew) { // Create or expand save if game isn't homebrew
		return SaveFile::Made::Whole;
	}

	const SaveFile::Look before = SaveFile::look(savePath);
	if (before.is == SaveFile::Look::Unreadable) return SaveFile::Made::Unreadable;
	const u32 orgsavesize = before.size, savesize = saveSizeOf(gameTid);
	SaveFile::Made made = SaveFile::Made::Whole;
	if (orgsavesize < savesize) {
		if (homeSwitchStraight() || launchCardOn()) return growFile(savePath, before, savesize);   // no page into a start's picture
		if (ms().theme == TWLSettings::EThemeHBL) {
			displayGameIcons = false;
		} else if (ms().theme != TWLSettings::EThemeSaturn) {
			while (!screenFadedOut()) {
				swiWaitForVBlank();
			}
			whiteScreen = true;
			tex().clearTopScreen();
		}
		clearText();
		printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), (orgsavesize == 0) ? STR_CREATING_SAVE : STR_EXPANDING_SAVE, Alignment::center);
		updateText(false);

		if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
			fadeSpeed = true; // Fast fading
			fadeType = true; // Fade in from white
		}
		showProgressIcon = true;

		showProgressBar = true;
		made = growFile(savePath, before, savesize);
		showProgressBar = false;
		showProgressIcon = false;
		if (made != SaveFile::Made::Whole) return made;
		clearText();
		printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 32 : 88), (orgsavesize == 0) ? STR_SAVE_CREATED : STR_SAVE_EXPANDED, Alignment::center);
		updateText(false);
		for (int i = 0; i < 30; i++) {
			swiWaitForVBlank();
		}
		if (ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) {
			clearText();
			updateText(false);
		} else {
			fadeType = false;	   // Fade to white
		}
		if (ms().theme == TWLSettings::EThemeHBL) displayGameIcons = true;
	}
	return made;
}

// Where a game's save lies: the start's own rule (below). Of the game whose settings are loaded.
std::string savePathFor(const std::string &folder, const std::string &name) {
	std::string at = folder;
	RemoveTrailingSlashes(at);
	return gameSavePath(at, name);
}

// Home's Switch goes straight on to the game, with no menu there to say anything: its save is made before that is decided. False:
// it could not be, and the menu comes up and says so.
bool homeSwitchSaveReady(const std::string &folder, const std::string &name) {
	const u32 size = saveSizeOf(gameTid[CURPOS]);
	if (!size) return true;   // a game that keeps no save
	const std::string save = savePathFor(folder, name);
	if (ms().saveLocation != TWLSettings::EGamesFolder) mkdir(save.substr(0, save.rfind('/')).c_str(), 0777);
	return growFile(save.c_str(), SaveFile::look(save.c_str()), size) == SaveFile::Made::Whole;
}

#ifdef HOME_GUEST
#define prepareCheats(...) true   // Home starts nothing itself
#else
// The file of the chosen codes for the loader. -> how many of them had no room
static unsigned makeCheatData(CheatCodelist &codelist, const std::string &path, const bool dsiWare) {
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
	coverForget();      // every start of a game comes by here, and wants the memory
#endif
	u32 gameCode, crc32;
	unsigned leftOut = 0;

	bool cheatsEnabled = true;
	const char* cheatDataBin = dsiWare ? "sd:/_nds/nds-bootstrap/cheatData.bin" : "/_nds/nds-bootstrap/cheatData.bin";
	mkdir(dsiWare ? "sd:/_nds" : "/_nds", 0777);
	mkdir(dsiWare ? "sd:/_nds/nds-bootstrap" : "/_nds/nds-bootstrap", 0777);
	if (codelist.romData(path,gameCode,crc32)) {
		long cheatOffset; size_t cheatSize;
		FILE* dat=fopen(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/extras/usrcheat.dat" : "fat:/_nds/TWiLightMenu/extras/usrcheat.dat","rb");
		if (dat) {
			if (codelist.searchCheatData(dat, gameCode, crc32, cheatOffset, cheatSize)) {
				codelist.parseFound(dat, cheatOffset, cheatSize, true);
				leftOut = codelist.writeCheatsToFile(cheatDataBin);
				FILE* cheatData=fopen(cheatDataBin,"rb");
				if (cheatData) {
					u32 check[2];
					fread(check, 1, 8, cheatData);
					fclose(cheatData);
					if (check[1] == 0xCF000000) {
						cheatsEnabled = false;
					}
				}
			} else {
				cheatsEnabled = false;
			}
			fclose(dat);
		} else {
			cheatsEnabled = false;
		}
	} else {
		cheatsEnabled = false;
	}
	if (!cheatsEnabled) {
		remove(cheatDataBin);
	}
	return leftOut;
}

static bool cheatDataMade = false;
// Home's Switch has no menu to say it on: its start makes the file here, and goes through the menu when something had no room.
bool homeSwitchCheatsFit(const std::string &name) {
	CheatCodelist codelist;
	return cheatDataMade = makeCheatData(codelist, name, false) == 0;
}
// -> does the start go on? What had no room is said once: after that it is not chosen any more.
static bool prepareCheats(const std::string &path, const bool dsiWare) {
	if (isHomebrew[CURPOS] || cheatDataMade) { cheatDataMade = false; return true; }      // (for this start: the next one makes its own)
	CheatCodelist codelist;
	if (makeCheatData(codelist, path, dsiWare) == 0 || homeSwitchStraight()) return true;   // straight on: no menu, no words
	if (navStartNoteShows()) {   // the game itself says it, in the row; the next press starts it with those that fit
		navLogNote("launch: no room for all the chosen cheats; the title box says so");
		codelist.onGenerate();
		refusedSheetOpens();
		navStartFailed(NavStartWhy::Cheats);
		if (!dsiFeatures()) navStartNoteKeep();   // there the menu starts anew
		return false;
	}
	if (!cheatsLeftOutAccepted()) return false;
	codelist.onGenerate();
	return true;
}
#endif

void s2RamAccess(bool open) { HG_GUEST_SKIP();
	if (io_dldi_data->disc.features & FEATURE_SLOT_NDS) return;

	if (open) {
		if (*(u16*)(0x020000C0) == 0x334D) {
			_M3_changeMode(M3_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x3647) {
			_G6_SelectOperation(G6_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x4353) {
			_SC_changeMode(SC_MODE_RAM);
		}
	} else {
		if (*(u16*)(0x020000C0) == 0x334D) {
			_M3_changeMode(M3_MODE_MEDIA);
		} else if (*(u16*)(0x020000C0) == 0x3647) {
			_G6_SelectOperation(G6_MODE_MEDIA);
		} else if (*(u16*)(0x020000C0) == 0x4353) {
			_SC_changeMode(SC_MODE_MEDIA);
		}
	}
}

void s2RamAccessAlt(bool open) { HG_GUEST_SKIP();
	if (io_dldi_data->disc.features & FEATURE_SLOT_GBA) return;

	if (open) {
		if (*(u16*)(0x020000C0) == 0x334D) {
			_M3_changeMode(M3_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x3647) {
			_G6_SelectOperation(G6_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x4353) {
			_SC_changeMode(SC_MODE_RAM);
		}
	} else {
		if (*(u16*)(0x020000C0) == 0x334D) {
			_M3_changeMode(M3_MODE_MAIN);
		} else if (*(u16*)(0x020000C0) == 0x3647) {
			_G6_SelectOperation(G6_MODE_MAIN);
		} else if (*(u16*)(0x020000C0) == 0x4353) {
			_SC_changeMode(SC_MODE_MAIN);
		}
	}
}

void gbaSramAccess(bool open) { HG_GUEST_SKIP();
	if (open) {
		if (*(u16*)(0x020000C0) == 0x334D) {
			_M3_changeMode(M3_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x3647) {
			_G6_SelectOperation(G6_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x4353) {
			_SC_changeMode(SC_MODE_RAM_RO);
		}
	} else {
		if (*(u16*)(0x020000C0) == 0x334D) {
			_M3_changeMode((io_dldi_data->disc.features & FEATURE_SLOT_GBA) ? M3_MODE_MEDIA : M3_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x3647) {
			_G6_SelectOperation((io_dldi_data->disc.features & FEATURE_SLOT_GBA) ? G6_MODE_MEDIA : G6_MODE_RAM);
		} else if (*(u16*)(0x020000C0) == 0x4353) {
			_SC_changeMode((io_dldi_data->disc.features & FEATURE_SLOT_GBA) ? SC_MODE_MEDIA : SC_MODE_RAM);
		}
	}
}

// The browser re-arms its selected entry's preview and clip when this changes.
// The lid used to bump it, because stopStream() released both; it holds them
// now (see customSleep), and re-arming would restart the clip that is paused,
// so nothing bumps it any more.
static u32 wakeGeneration = 0;
u32 menuWakeGeneration() { return wakeGeneration; }

// The status bar exactly as bgOperations() lays it down each frame - the
// bar, battery, clock and date - for the one moment it
// must be right before any main-loop pass: the first frame seen after the lid
// opens (the backlights come on after it). Without it that frame showed the
// clock and battery of the moment the lid closed, corrected a frame later.
void lidStatusBarNow() {
	tex().prepareStatusBar(gamePreviewOwnsTopScreen() || gameCoverActive());
	if (!gamePreviewOwnsTopScreen() && !gameCoverActive()) tex().drawBatteryImageCached();
	drawCurrentTime();
	drawCurrentDate();
}

// The backlights, through the ARM7 ('LIDC'/'LIDO', arm7 main.c
// lidBacklightService): the ARM9's own powerOff/powerOn(PM_BACKLIGHT_*) write
// only this CPU's POWCNT on this runtime (libnds9 system.o) and never reached the
// power chip, so the lid left both backlights on - a glow from a shut console and
// a battery drain (Settings lane, 2026-09-23). The ARM7 saves the power chip's two
// backlight bits and puts exactly those back, and never touches the brightness
// level, so the user's own level returns. A guest build has no such request and keeps
// the old calls, which do nothing there: the two backlight bits are the other processor's.
static void lidBacklights(bool on) {
#if defined(HOME_GUEST_HW)
	(void)on;   // a hardware visit: the loader switches them (the lid's request, menuHomeLidSleep)
#elif defined(HOME_GUEST)
	if (on) { if (!ms().macroMode) powerOn(PM_BACKLIGHT_TOP); powerOn(PM_BACKLIGHT_BOTTOM); }
	else { if (!ms().macroMode) powerOff(PM_BACKLIGHT_TOP); powerOff(PM_BACKLIGHT_BOTTOM); }
#else
	// The test DSi, 2026-09-23 (v59e35): clearing the power chip's two backlight bits through
	// the ARM7 ('LIDC') left the DSi's panel blank WHITE and lit while the lid was
	// shut - on the DSi the light is not those bits alone. Until a way is proven on
	// hardware, a shut lid is the black page again (the fade at the top of
	// customSleep), as before 759364fbe; the owner confirmed that is the right look.
	// The ARM7 still answers 'LIDC'/'LIDO' (lid_backlight_test); nothing sends them.
	(void)on;
#endif
}

// The lid. Closing it holds the menu exactly as it is; opening it goes on from
// there. Nothing is released, restarted or re-rolled:
//  - the sound (music and title clip) eases out over a few ms and holds its
//    place in the mixer, and eases back in from the next sample
//    (SoundControl::pauseStreamForLid, streamingaudio.c);
//  - the preview's footage plays on into the fade until that sound is silent,
//    stops on the frame that goes with it, and resumes on it in step with the
//    sound (gamePreviewLid*);
//  - the page is black while it is shut; the backlights are left alone in the
//    menu build (lidBacklights: on the DSi, clearing them lit the panel white);
//  - the photo stays the photo (no new random one on waking, as on the DSi);
//  - the top screen's transients go at black and do not come back (HUD spec
//    4.6); the status bar is current on the first lit frame;
//  - a fade in progress when the lid closed goes on where it was;
//  - nothing pressed while the lid was shut acts once it opens.
#ifdef HOME_GUEST_HW
extern "C" volatile u16 hgHwMenuBright[2];   // homeGuestRuntime.h
bool menuHomeLidShut();
void menuHomeLidSleep();
bool menuHomeAsideDue();
void menuHomeAside();
void homeSoundLidPause();
bool homeSoundLidSilent();
void homeSoundLidResume();
#endif
void customSleep() {
	extern int screenBrightness;
#if PORCH_UPDATES && !defined(HOME_GUEST_HW)
	const bool rests = porchUpdatesRests();                // asked before anything here changes
#endif
	// NAV_TRACE: the lid ring (navLidDiag.h) - what the ARM9 sees at close, at
	// black, while shut and at open, kept apart from the general queue so an
	// overflow cannot lose it. Nothing at all with the trace off.
	navLidDiag(NavLidDiagClose);
	const bool topControlBak = controlTopBright;
	const bool botControlBak = controlBottomBright;
	// What the screens were doing: a fade to white or black (a launch, a page
	// turn) carries on from here on waking; anything else comes back lit. A
	// screen the fade does not drive keeps its own level.
	const bool fadingOut = !fadeType;
	const int brightnessBak = screenBrightness;
#ifdef HOME_GUEST_HW
	// A hardware visit: the menu's brightness goes through its own two words (SetBrightness in
	// graphics.cpp), the registers are the visit's. The word of a screen the fade does not drive is
	// what comes back (with the registers the top screen stayed black after the lid opened).
	const u16 topRegBak = hgHwMenuBright[1], botRegBak = hgHwMenuBright[0];
#else
	const u16 topRegBak = REG_MASTER_BRIGHT_SUB, botRegBak = REG_MASTER_BRIGHT;
#endif
	controlTopBright = true;
	controlBottomBright = true;

	gamePreviewLidClose();   // first: it counts the silence from before the hold begins
	snd().pauseStreamForLid();
#ifdef HOME_GUEST_HW
	homeSoundLidPause();     // a visit's music is Home's own mixer's: the same ease and hold
#endif
	navInputLidClose();      // the pad is nobody's while the lid is shut
	fadeSleep = true;
	fadeType = false;
	bool black = false;
	u32 blackVb = 0;
	for (;;) {
#ifdef HOME_GUEST_HW
		const bool silent = homeSoundLidSilent();
#else
		const bool silent = snd().streamLidSilent();
#endif
		gamePreviewLidService(silent);
		if (screenFadedOut()) {
			if (!black) { black = true; blackVb = vblankCount; }
			// Black, and the last sound has left the speaker. A second is the most
			// it may take (a stream nobody services): the sleep does not wait on it.
			if (silent || vblankCount - blackVb >= 60) {
				if (!silent && navTrace()) navLogNote("lid: sound hold not silent after 60VB at black");
				break;
			}
		}
		swiWaitForVBlank();
	}
	// Black. What is on the screen now is what comes back.
	gamePreviewLidBlack();
	tex().lidHudBlack();     // the HUD layer's pills go, their holds with them (HUD spec 4.6)
#if MENU_POWER_TAP_REPLY
	powerReplyCancel();   // HUD spec 4.6: at black, every transient goes at once
	navObjectLookRelease();   // ...the "huh?" head turn with it (the cancel stops the reply, not the look)
	gameCaseLookRelease();
#endif
	lidBacklights(false);
	navLidDiag(NavLidDiagBlack);
	// (A look for updates has its place here: black, silent, awake.)
#ifndef HOME_GUEST
	LidSleep slept = {};
	const bool stops = isDSiMode() && sdFound();   // the console itself, as soon as it may (common/lidSleep.h); until then awake on black
	u64 refused = 0;   // when it is asked again after the last refusal
#endif
	irqDisable(IRQ_VBLANK & IRQ_VCOUNT);
#ifdef HOME_GUEST_HW
	menuHomeLidSleep();   // the loader has the console until the lid is open; the game stays held
	scanKeys();
#else
#if PORCH_UPDATES
	int shut = 0;
	// A console that sleeps looks for nothing. On a day a look is due it stays awake until porchUpdatesLid() was asked with 600 below; then it sleeps, also if nothing started.
	int awake = rests && porchUpdatesLidDue() ? 10 * 60 + 1 : 0;
#endif
	while (navInputLidClosed()) {
#ifndef HOME_GUEST
#if PORCH_UPDATES
		if (awake > 0) awake--; else
#endif
		if (stops && !lidSleepTry(ms().lidSleep, &slept) && slept.again != refused) {
			refused = slept.again;
			if (slept.why == LidSleepWhyRadio) navHookLidShut();
		}
#endif
		scanKeys();
#ifndef HOME_GUEST
		if (slept.slept) break;   // back with the lid open and the lights still off; read above: a button held as it opens is no press
#endif
		swiWaitForVBlank();
		navLidDiag(NavLidDiagShut);   // a sample once per 60 VB, the first five only
#if PORCH_UPDATES
		if (const char *how = rests ? porchUpdatesLid(shut++) : nullptr) {
			launchUpdates(how);     // back only if it did not start
			snd().beginStream();    // it had closed the music: open again, and held like before until the lid opens
		}
#endif
	}
#endif
#ifndef HOME_GUEST
	if (slept.slept || slept.why) navLidDiagSleep(slept.slept, slept.stops, slept.power, lidSleepWhyText(slept.why), slept.cardGone);
#endif
	navLidDiag(NavLidDiagOpen);
	irqEnable(IRQ_VBLANK & IRQ_VCOUNT);
#if MENU_POWER_TAP_REPLY
	powerReplyCancel();   // ...and a POWER tap made while shut is not answered
#endif
	// V57k. This loop scans the pad itself, and the VBlank handler keeps running
	// throughout (the irqDisable above is a long-standing upstream no-op:
	// IRQ_VBLANK & IRQ_VCOUNT is BIT(0) & BIT(2), which is 0). Without this, an A
	// or B pressed with the lid shut would be banked and acted on the instant the
	// lid opened. A press nobody could see does nothing - and that goes for the
	// shoulders too, which CAN be pressed with the lid shut (a console in a bag):
	// they used to turn pages, or carry an entry across pages, the moment it
	// opened. navInputLidWake() re-syncs the catcher, empties the D-pad queue and
	// gives the pad back to its owner (navKeyCatcherResync() would hand it to the
	// dialog context instead: input-arbitration PLAN step 7).
	navInputLidWake();
	// The HUD's baseline, before anything is lit.
	tex().lidHudWake();
	// The status bar, at black, before the page is lit: the menu build leaves the
	// backlights on (lidBacklights), so the first lit frame is the first frame
	// anyone sees, and it shows the time and battery of now, not of the moment the
	// lid closed. Its redraw (three frames on the emulator) delays the light by as
	// much; a stale clock on the first lit frame was the other choice.
	lidStatusBarNow();
	// The screens the fade does not drive get their own level back first, so no
	// frame shows them at the sleep's.
	controlTopBright = topControlBak;
	controlBottomBright = botControlBak;
#ifdef HOME_GUEST_HW
	if (!topControlBak) hgHwMenuBright[1] = topRegBak;
	if (!botControlBak) hgHwMenuBright[0] = botRegBak;
#else
	if (!topControlBak) REG_MASTER_BRIGHT_SUB = topRegBak;
	if (!botControlBak) REG_MASTER_BRIGHT = botRegBak;
#endif
	fadeSleep = false;
	if (fadingOut) {
		// The lid shut during a fade to white or black: carry on with it from the
		// level it had. Lighting the page here flashed it up mid-fade and turned
		// the fade round (ClearBrightness sets fadeType), so a launch cut to its
		// game from a lit menu and every loop waiting on screenFadedOut() - a page
		// turn, a folder loading, a carry crossing pages - waited for ever.
		screenBrightness = brightnessBak;
#if PORCH_UPDATES && !defined(HOME_GUEST)
		// Out already as it shut: nothing to come back to. Dark until the next page fades in; at its own levels it was one lit and one white screen.
		extern bool lidDarkTillLit;
		if (screenFadedOut()) { lidDarkTillLit = true; REG_MASTER_BRIGHT_SUB = REG_MASTER_BRIGHT = (2 << 14) | 31; }
#endif
		fadeType = false;
		swiWaitForVBlank();
	} else {
		// The composed page survived sleep. Publish full brightness on the next
		// VBlank, before backlights or the sound. ClearBrightness also sets
		// fadeType, so the ISR cannot fade it out again.
		ClearBrightness();
	}
	lidBacklights(true);
#ifndef HOME_GUEST
	if (slept.slept) {
		swiWaitForVBlank();   // the lit page is on the screens before their light is
		lidSleepLights();
		if (slept.cardGone) checkSdEject();   // taken out meanwhile: the page that says so, before anything reads from it
		lidSleepNote(&slept);
	}
#endif
	// No new photo: the one that was showing stays, as on the DSi (decided
	// 2026-09-22). The stage's backdrop cache is still right for the screen, so it
	// is not rebuilt either (that put the unlit stage behind a case for a moment).
	snd().resumeStreamFromLid();
#ifdef HOME_GUEST_HW
	homeSoundLidResume();
#endif
	gamePreviewLidOpen();
	if (navTrace()) navTraceState("menu.wake", REG_MASTER_BRIGHT, REG_MASTER_BRIGHT_SUB);
}

// A dialog opens or closes (navHookDialog). `showdialogbox` (defined
// graphics/graphics.cpp) is this codebase's one global modal-open
// flag - confirmed by grep to be the one flag every dialog box across
// fileBrowse.cpp, perGameSettings.cpp, navLibrary.cpp, gameOverview.cpp,
// gameLaunch.cpp and errorScreen.cpp sets true on entry/false on exit, and
// the one graphics.cpp itself polls every vblank to animate/palette-swap the
// dialog box. bgOperations() is the one function every one of those modal
// do-while input loops calls every single iteration - checking here, once,
// catches every transition without touching the 18+ individual
// `showdialogbox = true/false` sites (same rationale as the
// existing per-tick CURPOS/PAGENUM check in fileBrowse.cpp's
// browseForFile(), which covers cursor moves the same way).
extern bool showdialogbox;
static void navHookDialogCheck() {
	static bool lastShowDialogBox = false;
	if (showdialogbox != lastShowDialogBox) {
		lastShowDialogBox = showdialogbox;
		if (showdialogbox) navHookDialog();
		navHookChanged();
	}
}

// Where bgOperations() spent its time, so the two listing loops can attribute
// their own `service=` bucket instead of reporting one undifferentiated number.
// V34 instrument: the hardware logs showed 1273 ms of a 2006 ms folder entry
// inside these calls but could not say how much was the top-screen object and
// how much was the audio refill. Plain u32 tick sums, main thread only, written
// only while navTrace() is on; the listing loops read them as deltas.
u32 navBgOpsSndTicks = 0;   // snd().updateStream() - the theme BGM refill (reads the card)
u32 navBgOpsObjTicks = 0;   // gameCaseTick() - the top-screen case/object presentation

// Artificial per-step card latency for emulator rigs (NAV_IO_DELAY_US). An
// emulator has no SD latency, so a folder entry there costs nothing like it
// does on a DSi and the feel cannot be judged. This blocks the main thread the
// same way a real card read does - IRQs stay enabled, so audio, the VBlank
// handler and the input queue all keep running exactly as they do on hardware.
// Default 0 makes it a compare-and-return; nothing else in the build depends on
// it, and browseForFile() logs one line when it is non-zero so a contaminated
// measurement can never be mistaken for a clean one.
void navIoDelay(void) {
	const int us = ms().navIoDelayUs;   // clamped to 0..100000 on load
	if (us <= 0) return;
	const u64 want = ticksFromUsec((u32)us);
	const u64 start = tickGetCount();
	while (tickGetCount() - start < want) { /* spin, IRQs enabled - a card read blocks the ARM9 too */ }
}

// Frame pacing for the log (navTrace only): once a second, the longest
// frame's work, how many frames' work ran past a VBlank, and how many VBlanks
// went by with no frame at all. What "no frame drops" is measured by. Only the
// waiting calls count: a listing loop's non-waiting calls are not frames.
static u32 frameLongestUs = 0, frameOver = 0, frameMissed = 0;
static void frameTraceBegin(u32 &started) {
	static u32 windowVb = 0, lastVb = 0;
	const u32 now = vblankCount;
	if (lastVb && now - lastVb > 1) frameMissed += now - lastVb - 1;
	lastVb = now;
	if (!windowVb) windowVb = now;
	if (now - windowVb >= 60) {
		char note[96];
		snprintf(note, sizeof(note), "frame: longest=%luus over=%lu missed=%lu vb=%lu",
		         (unsigned long)frameLongestUs, (unsigned long)frameOver, (unsigned long)frameMissed, (unsigned long)(now - windowVb));
		navLogNote(note);
		windowVb = now; frameLongestUs = frameOver = frameMissed = 0;
	}
	started = navTicks();
}
static void frameTraceEnd(u32 started) {
	const u32 us = navTicksToUs(navTicks() - started);
	navSelectViewFrameCost(us,vblankCount);
	if (us > frameLongestUs) frameLongestUs = us;
	if (us > 16715) ++frameOver;
}

#if defined(HOME_GUEST_HW) && defined(HG_HW_PLANT)
#include "hgHwPlant.h"
#endif
void bgOperations(bool waitFrame, bool yieldToNavInput) {
#ifdef HOME_GUEST
	extern void homeSoundService();
	homeSoundService();
#endif
#if defined(HOME_GUEST) && defined(HG_TEST_PASS_LINES)
	// Test images only (make HG_TEST_PASS_LINES=<screen lines>; emulator, never a card): every pass of
	// the main loop is that much longer, as a console's passes are longer than the emulator's while
	// steps come fast. Home's music must not notice (the mixer's "queue empty" count stays 0).
	{ unsigned left = HG_TEST_PASS_LINES; u16 line = REG_VCOUNT; while (left) { const u16 now = REG_VCOUNT; if (now != line) { line = now; --left; } } }
#endif
#if defined(HOME_GUEST_HW) && defined(HG_HW_PLANT)
	// Test images only (make HG_HW_PLANT=<kind>; emulator, never a card): one forbidden hardware
	// write by Home itself, for the write watch and the image check (hgHwPlant.h).
	hgHwPlant(vblankCount);
#endif
#if defined(HOME_GUEST) && defined(HG_TEST_REFUSE_AT)
	// Test images only (make HG_TEST_REFUSE_AT=<vertical blanks>; emulator, never a card): from that
	// moment of a visit the main thread asks for a block no heap can serve. The visit must end
	// with both screens black and the game must resume (HG_FAULT_NO_MEMORY in the visit's record).
	// A direct call of the allocation function: a compiler may leave out a new-expression whose result
	// nobody uses (it did: the first test image never asked).
	if (vblankCount >= HG_TEST_REFUSE_AT) { void *never = ::operator new(32u << 20); *static_cast<volatile u8 *>(never) = 1; }
#endif
	u32 frameStarted = 0;
	const bool frameTraced = waitFrame && navTrace();
	if (frameTraced) frameTraceBegin(frameStarted);
	// Interrupt handlers decide, the main thread does: the stop sound the VBlank
	// handler flagged goes to the ARM7 from here (graphics.cpp explains why an
	// interrupt must never send it).
	navPlayStopSoundIfDue();
	navFxService();
	// Likewise the bottom background: drawn here into the shadow, committed by
	// the handler at the top of the next blank (graphics.cpp, bottomBgLoad).
	navBottomBgService();
	navFooterService();   // the bottom bar's footer, from the pad owner's live rows
	navHookDialogCheck();
	// A launch check that needs the player during Home's Switch shows the menu
	// it would otherwise have kept hidden (homeSwitch.h).
	if (showdialogbox && homeSwitchMenuHidden()) {
		homeSwitchRevealMenu();
		controlTopBright = true;
		fadeType = true;
	}
	// NAV_TRACE: power-management events counted since the last pass, and a lid
	// shut with sleep mode off (then customSleep() below never runs).
	navLidDiagFrame();
#ifndef HOME_GUEST_HW
	if (navInputLidClosed() && ms().sleepMode) {
		customSleep();
	}
#else
	// A hardware visit: the lid is Home's only when the loader says so and Home's page stands
	// (menuHomeLidShut); then the same hold as the regular menu's, with the game held behind it.
	// Otherwise a shut lid ends the visit (the VBlank hook in menuHome.cpp) and the game sleeps.
	if (menuHomeLidShut() && ms().sleepMode) {
		customSleep();
	}
	// A loader that keeps Home: B or POWER at the top level puts Home aside as it stands, and the next
	// tap comes back out of this call (menuHome.cpp).
	if (menuHomeAsideDue()) menuHomeAside();
#endif
	checkSdEject();
	// Before the early returns below, so that it runs on every pass, and after the lid.
	navHookFrame();
#ifdef HOME_GUEST
	// The bar is laid out anew each pass, 1.2 ms, and laid down at each blink of its clock, 5 ms: 26 refreshes later is soon enough.
	const bool barWaits=homeEndingMoves();
#else
	constexpr bool barWaits=false;
#endif
	if (!barWaits) tex().prepareStatusBar(gamePreviewOwnsTopScreen() || gameCoverActive());
	if (!barWaits && !gamePreviewOwnsTopScreen() && !gameCoverActive()) {
		// These draw onto the top screen; leave it alone while a preview is up.
		tex().drawBatteryImageCached();
		if (ms().macroMode) tex().drawVolumeHud();
	}
	// The volume HUD is a sprite on the top screen (not part of the bar), so it
	// runs over a preview too: a press is answered wherever you are.
	if (!ms().macroMode) tex().drawVolumeHud();
#if MENU_POWER_TAP_REPLY
	// The POWER-tap reply ("huh?", navPowerReply.h), answered wherever you are
	// too. Before gameCaseTick() below, so the object told to look moves in
	// this same pass.
	powerReplyService();
#endif
	drawCurrentTime();
	drawCurrentDate();
	if (navTrace()) {
		const bool holding = navTransitionHolding();
		const bool pendingBefore = navInputPending();
		const u32 entryVb = vblankCount;
		const u32 started = navTicks();
		snd().updateStream();
		navBgOpsSndTicks += navTicks() - started;
		const u32 exitVb = vblankCount;
		const bool pendingAfter = navInputPending();
		static unsigned bgmCrossingNotes = 0;
		if (exitVb != entryVb && (holding || pendingBefore || pendingAfter)
		    && bgmCrossingNotes < 12) {
			char note[96];
			snprintf(note, sizeof(note), "nav: bgm h=%d q=%d/%d %lu->%luVB %luus",
			         holding ? 1 : 0, pendingBefore ? 1 : 0, pendingAfter ? 1 : 0,
			         (unsigned long)entryVb, (unsigned long)exitVb,
			         (unsigned long)navTicksToUs(navTicks() - started));
			navLogNote(note);
			bgmCrossingNotes++;
		}
	} else {
		snd().updateStream();
	}
	// The browser's polling idle loop may ask low-priority presentation work to
	// yield to a d-pad edge captured by the VBlank queue. Other callers use the
	// one-argument overload below and retain the original non-yielding behavior;
	// in particular, modal fades and transition waits must keep making progress.
	if (yieldToNavInput && navInputPending()) {
		gamePreviewExitTick(true);
		return;
	}
	if (navTrace() && navTransitionHolding()) {
		const u32 entryVb = vblankCount;
		const u32 started = navTicks();
		gameSfxTick();
		const u32 exitVb = vblankCount;
		static unsigned holdingSfxNotes = 0;
		if (exitVb != entryVb && holdingSfxNotes < 12) {
			char note[96];
			snprintf(note, sizeof(note), "nav: holding sfx %lu->%luVB %luus",
			         (unsigned long)entryVb, (unsigned long)exitVb,
			         (unsigned long)navTicksToUs(navTicks() - started));
			navLogNote(note);
			holdingSfxNotes++;
		}
	} else {
		gameSfxTick();
	}
	if (yieldToNavInput && navInputPending()) {
		gamePreviewExitTick(true);
		return;
	}
	// Publish the new row before spending a frame rendering the old preview's
	// exit. Audio continues to be serviced above during the bounded row setup.
	gamePreviewExitTick(navTransitionHolding());
	if (yieldToNavInput && navInputPending()) return;
	[[maybe_unused]] const u32 caseVb = vblankCount;
	if (navTrace()) {
		const u32 caseStarted = navTicks();
		gameCaseTick();
		navBgOpsObjTicks += navTicks() - caseStarted;
	} else {
		gameCaseTick();
	}
#ifdef HOME_GUEST_HW
	const bool caseGone = gameCaseWentLate(caseVb);        // the next picture of it begins at once
#else
	constexpr bool caseGone = false;
#endif
	// A pass that took longer than a refresh does not wait for one more when the held arrow's next step has come.
	if (waitFrame && !caseGone && !(yieldToNavInput && (navInputPending() || navInputStepDue()))) {
		if (frameTraced) frameTraceEnd(frameStarted);
		porchUpdatesSpare(); swiWaitForVBlank();
		// The VBlank that just ran may have flagged the stop sound: send it now,
		// the moment the handler itself used to.
		navPlayStopSoundIfDue();
	navFxService();
#ifndef HOME_GUEST
		if (fadeType) snd().loadOn(130);   // the page is on its way in, or there
#endif
	}
}

void bgOperations(bool waitFrame) {
	bgOperations(waitFrame, false);
}

#ifdef NAV_TEST_SLOW
// TEST IMAGES ONLY (make NAV_TEST_SLOW=<loop turns>; emulator, never a card): the processor loses a fixed
// share of every screen line in an interrupt, so the menu's own code runs as slowly as on the console
// (the emulator computes about 2.6 times faster than a console). Both the regular menu and Home inside a
// game take it, so the same presses can be compared at the console's speed.
volatile u32 navTestSlowLoops = NAV_TEST_SLOW;
// Placed on a 32-byte boundary: the emulator charges this loop differently when it lies across one (the kept-Home
// branch moved it by 4 bytes, across such a boundary, and the same 1360 then took the whole line: Home never
// started; at 300 it cost 1.6 times the kit's rate).
// And written out, whatever this file is built with: 1360 turns of exactly this loop are nearly a whole line. -Os
// made two jumps of the one, -O2 set the loop's start on an odd half-word: both took the whole line.
__attribute__((aligned(32), noinline, naked)) static void navTestSlowLine(void) {
	__asm__ volatile(
		"ldr r3, 3f\n ldr r3, [r3]\n cmp r3, #0\n beq 2f\n"
		"1: sub r3, #1\n cmp r3, #0\n bne 1b\n"
		"2: bx lr\n .balign 4\n 3: .word navTestSlowLoops\n");
}
void navTestSlowStart(void) {
	irqSet(IRQ_HBLANK, navTestSlowLine);
	REG_DISPSTAT |= DISP_HBLANK_IRQ;
	irqEnable(IRQ_HBLANK);
}
#endif

// What the card has of the menu's package, and the files that are listed with it: here and in Home.
void whatIsInstalled(int &emulatorsInstalled, bool &multimediaInstalled) {
	emulatorsInstalled = 0; // 0 = Not installed, 1/2 = Installed (DSi & Flashcard), 1 = Minimal installation (3DS), 2 = Full installation (3DS)
	if (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/addons/Virtual Console" : "fat:/_nds/TWiLightMenu/addons/Virtual Console", F_OK) == 0) {
		emulatorsInstalled++;
		if (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/emulators/nesDS.nds" : "fat:/_nds/TWiLightMenu/emulators/nesDS.nds", F_OK) == 0) {
			emulatorsInstalled++;
		}
	}
	multimediaInstalled = (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/addons/Multimedia" : "fat:/_nds/TWiLightMenu/addons/Multimedia", F_OK) == 0);
}
std::vector<std::string_view> listedExtensions(int emulatorsInstalled, bool multimediaInstalled) {
	std::vector<std::string_view> extensionList = {
		".nds", ".dsi", ".ids", ".srl", ".app", ".argv" // NDS
	};
	std::vector<std::string_view> extensionListGBA = {
		".agb", ".gba", ".mb" // GBA
	};

	if (!dsiFeatures() || ms().consoleModel < 2 || (emulatorsInstalled == 2 && ms().consoleModel >= 2)) {
		for (int i = 0; i < 3; i++) {
			extensionList.emplace_back(extensionListGBA[i]);
		}
	}

	{
		char currentDate[16];
		time_t Raw;
		time(&Raw);
		const struct tm *Time = localtime(&Raw);

		strftime(currentDate, sizeof(currentDate), "%m/%d", Time);

		if (strcmp(currentDate, "04/01") == 0) {
			// April Fools extensions
			if (dsiFeatures() && ms().consoleModel < 2) {
				// 3DS
				extensionList.emplace_back(".3ds");
				extensionList.emplace_back(".cia");
				extensionList.emplace_back(".cxi");
			}
			extensionList.emplace_back(".ntrb"); // ShaberuSoft
		}
	}

	if (memcmp(io_dldi_data->iface_name, "DSTWO(Slot-1)", 0xD) == 0) {
		extensionList.emplace_back(".plg"); // DSTWO Plugin
	}

	if (emulatorsInstalled) {
		std::vector<std::string_view> extensionListEmus = {
			".a26", // Atari 2600
			".a52", // Atari 5200
			".a78", // Atari 7800
			".xex", ".atr", // Atari XEGS
			".msx", // MSX
			".col", // ColecoVision
			".int", // Intellivision
			".m5", // Sord M5
			".gb", ".sgb", ".gbc", // Game Boy
			".sg", // Sega SG-1000
			".sc", // Sega SC-3000
			".sms", // Sega Master System
			".gg", // Sega Game Gear
			".ws", ".wsc", // WonderSwan
			".ngp", ".ngc", // Neo Geo Pocket
			".pce", // PC Engine/TurboGrafx-16
			".dsk", // Amstrad CPC
			".min" // Pokémon mini
		};

		std::vector<std::string_view> extensionListEmusNotFor3DS = {
			".nes", ".fds", // NES/Famicom
			".gen", // Genesis
			".smc", ".sfc", // SNES
		};

		for (int i = 0; i < 23; i++) {
			extensionList.emplace_back(extensionListEmus[i]);
		}

		if (!dsiFeatures() || ms().consoleModel < 2 || (emulatorsInstalled == 2 && ms().consoleModel >= 2)) {
			for (int i = 0; i < 5; i++) {
				extensionList.emplace_back(extensionListEmusNotFor3DS[i]);
			}
			if (!ms().secondaryDevice || ms().mdEmulator == 2) {
				extensionList.emplace_back(".md"); // Sega Mega Drive
			}
		}
	}

	if (multimediaInstalled) {
		std::vector<std::string_view> extensionListMedia = {
			".avi", // Xvid (AVI)
			".rvid", // Rocket Video
			".fv", // FastVideo
			".gif", // GIF
			".bmp", // BMP
			".png" // Portable Network Graphics
		};

		for (int i = 0; i < 6; i++) {
			extensionList.emplace_back(extensionListMedia[i]);
		}
	}

	if(ms().blockedExtensions.size() > 0) {
		auto toErase = std::remove_if(extensionList.begin(), extensionList.end(), [](std::string_view str) {
			return std::find(ms().blockedExtensions.begin(), ms().blockedExtensions.end(), str) != ms().blockedExtensions.end();
		});
		extensionList.erase(toErase, extensionList.end());
	}
	return extensionList;
}

// What the menu itself needs before its first page: fonts, theme, pictures, sounds, what is installed.
#if NAV_HOOKS && !defined(HOME_GUEST)
// Opened, written and closed: what is not on the card when the start stands still is lost. Over with the first page.
extern "C" void navStartAt(const char *place) {
	static bool over;
	if (over) return;
	over = !strcmp(place, "the page flies in");
	FILE *f = fopen("sd:/_nds/TWiLightMenu/preview.log", "ab");
	if (!f) return;
	fprintf(f, "[start vb=%lu] at: %s, warm=%02x\r\n", (unsigned long)vblankCount, place, *(vu8 *)0x02FFFDFA);   // the power chip's word, if anybody put it there: 80 cold, 81 warm
	fclose(f);
}
#endif

static void menuStartUp(int &emulatorsInstalled, bool &multimediaInstalled) {
#ifdef START_PICTURE
	startPictureOnWay(StartPull);
#endif
	if (!menuOwnFilesFound()) menuOwnFilesMissingScreen(); // before any font, picture or sound is loaded
	if (sdFound() && ms().consoleModel >= 2 && (!isDSiMode() || !sys().arm7SCFGLocked())) {
		CIniFile lumaConfig("sd:/luma/config.ini");
		widescreenFound = ((access("sd:/_nds/TWiLightMenu/TwlBg/Widescreen.cxi", F_OK) == 0) && (lumaConfig.GetInt("boot", "enable_external_firm_and_modules", 0) == true));
		logPrint(widescreenFound ? "Widescreen found\n" : "Widescreen not found\n");
	}
	if (ms().theme == TWLSettings::EThemeDSi && sys().isRegularDS()) {
		useRumble = my_isRumbleInserted();
		logPrint(useRumble ? "Rumble found\n" : "Rumble not found\n");
	}
	tfn(); //
	tc().loadConfig();
	tex().videoSetup(); // allocate texture pointers

	// The prepared start-up (graphics/themePackIo.h): the fonts and the theme
	// below are recorded for Home's warm set.
	navStartAt("the theme");
	themePackBegin();
	fontInit();
	logPrint("\n");

	langInit();

	if (ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) {
		whiteScreen = false;
	}

	themeTexturesLoad();
	themePackEnd();
	navStartAt("the icons");

	srand(time(NULL));
	
	graphicsInit();
	iconManagerInit();
	// The last start-up texture exists: the VBlank handler, installed by
	// graphicsInit(), may draw from now on (VBLANK_GL_AFTER_TEXTURES).
	graphicsTexturesReady();
	navStartAt("the card's room and what is installed");

	keysSetRepeat(10, 2);

	ms().gbaR3Test = (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/emulators/GBARunner3.nds" : "fat:/_nds/TWiLightMenu/emulators/GBARunner3.nds", F_OK) == 0);

	if (sdFound()) {
		statvfs("sd:/", &st[0]);

		gbaBiosFound[0] = (access("sd:/_gba/bios.bin", F_OK) == 0);
		if (!ms().gbaR3Test) {
			if (!gbaBiosFound[0]) gbaBiosFound[0] = (access("sd:/gba/bios.bin", F_OK) == 0);
			if (!gbaBiosFound[0]) gbaBiosFound[0] = (access("sd:/bios.bin", F_OK) == 0);
		}
		logPrint(gbaBiosFound[0] ? "GBA BIOS found on sd\n" : "GBA BIOS not found on sd\n");
	}
	if (flashcardFound()) {
		statvfs("fat:/", &st[1]);

		gbaBiosFound[1] = (access("fat:/_gba/bios.bin", F_OK) == 0);
		if (!ms().gbaR3Test) {
			if (!gbaBiosFound[1]) gbaBiosFound[1] = (access("fat:/gba/bios.bin", F_OK) == 0);
			if (!gbaBiosFound[1]) gbaBiosFound[1] = (access("fat:/bios.bin", F_OK) == 0);
		}
		logPrint(gbaBiosFound[1] ? "GBA BIOS found on fat\n" : "GBA BIOS not found on fat\n");
	}

	whatIsInstalled(emulatorsInstalled, multimediaInstalled);

	if (sdFound() && ms().consoleModel < 2 && ms().launcherApp != -1) {
		u8 setRegion = 0;

		if (ms().sysRegion == -1) {
			// Determine SysNAND region by searching region of System Settings on SDNAND
			FILE* f_hwinfoS = fopen("sd:/sys/HWINFO_S.dat", "rb");
			if (f_hwinfoS) {
				fseek(f_hwinfoS, 0xA0, SEEK_SET);
				fread(&setRegion, 1, 1, f_hwinfoS);
				fclose(f_hwinfoS);
			}
		} else {
			switch (ms().sysRegion) {
			case 0:
			default:
				setRegion = 0x4A; // JAP
				break;
			case 1:
				setRegion = 0x45; // USA
				break;
			case 2:
				setRegion = 0x50; // EUR
				break;
			case 3:
				setRegion = 0x55; // AUS
				break;
			case 4:
				setRegion = 0x43; // CHN
				break;
			case 5:
				setRegion = 0x4B; // KOR
				break;
			}
		}

		if (ms().launcherApp == 9) {   // the choice "launcher.dsi" (settings)
			sprintf(launcherPath, "nand:/launcher.dsi");
		} else {
			sprintf(launcherPath,
				 "nand:/title/00030017/484E41%X/content/0000000%i.app", setRegion, ms().launcherApp);
		}
	}

	if (ms().theme == TWLSettings::EThemeSaturn) {
		//logPrint("snd().playStartup()\n");
		logPrint("snd()\n");
		snd();
		snd().playStartup();
	} else if (ms().theme != TWLSettings::EThemeHBL) {
		controlTopBright = homeSwitchMenuHidden(); // Home's Switch: both screens stay white
	}

	navStartAt("the saves and the sounds");
	if (dsiWareSavesDue()) {
		fadeType = true; // Fade in from white
		printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), STR_NOW_COPYING_DATA, Alignment::center);
		printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 96 : 104) + calcLargeFontHeight(STR_NOW_COPYING_DATA) - largeFontHeight(), STR_DONOT_TURNOFF_POWER, Alignment::center);
		updateText(false);
		for (int i = 0; i < 30; i++) {
			swiWaitForVBlank();
		}
		showProgressIcon = true;
		const bool home = bringDSiWareSavesHome() == SaveFile::Made::Whole;
		showProgressIcon = false;
		logPrint(home ? "Copied DSiWare save back to flashcard\n" : "DSiWare save NOT copied back: it stays on the SD card, the next start tries again\n");
		if (ms().theme != TWLSettings::EThemeSaturn) {
			fadeType = false; // Fade to white
			for (int i = 0; i < 25; i++) {
				swiWaitForVBlank();
			}
		}
		clearText();
		updateText(false);
	}

	if (ms().theme != TWLSettings::EThemeSaturn) {
		extern void displayNowLoading(void);
		extern bool nowLoadingDisplaying;
		// The screens are white, and with the library's catalogue the first page stands a moment later (browseForFile,
		// which shows the loading page itself when the catalogue turns out not to be there): no page in between.
		if (ms().theme == TWLSettings::EThemeDSi && ms().navCatalogue) nowLoadingDisplaying = true;
		else displayNowLoading();

		logPrint("snd()\n");
		snd();
		if (!homeSwitchMenuHidden()) snd().loadStream(true);   // else homeSwitch.cpp does it, should the menu be shown
	}
}

int dsiMenuTheme(void) {
	homeSwitchCapture(); // before anything can write the reboot area (homeSwitch.h)
	if (sys().isRunFromSD()) HomePageSettings::begin();
	ms().loadSettings();
#if defined(START_PICTURE) && !defined(HOME_GUEST)
	extern void startMarkFirstStart(void);
	if (!homeSwitchFollowsHome() && !homeSwitchRestartWaits()) startMarkFirstStart();
	startAirWait();
#endif
#ifdef HOME_GUEST
	constexpr bool paper = false;
#else
	const bool paper = homePaperOn();
#endif
	if (!paper && (ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL)) {
		SetBrightness(0, -31);
		if (!ms().macroMode) SetBrightness(1, -31);
	}
	bs().loadSettings();
	logInit();
	homeSwitchResolve();
#ifndef HOME_GUEST
	// Home's Close and Switch may open this program without main.srldr. What that does at every start and
	// Unlaunch leaves otherwise: the lights (this program's ARM7 writes them), and a card in slot 1 powered.
	if (isDSiMode() && ms().consoleModel < 2) {
		fifoSendValue32(FIFO_USER_02, 0x4C540000 | (ms().wifiLed ? 0x1300 : 0x1200) | (ms().powerLedColor ? 0xFF : 0)); // 'LT', WiFi, power
		if (!flashcardFound() && !sys().arm7SCFGLocked() && !ms().autostartSlot1) disableSlot1();
	}
#endif
#if defined(NAV_TEST_SLOW) && !defined(HOME_GUEST)
	navTestSlowStart();
#endif
	int emulatorsInstalled = 0;
	bool multimediaInstalled = false;
	std::string filename;
#ifdef HOME_GUEST
	const bool straightOn = false;
#else
	// Home's Switch: nobody sees this menu, so the next game starts without its fonts, theme and library.
	const bool straightOn = homeSwitchStraightOn(filename);
	if (straightOn) applaunch = true;
	else if (ms().macroMode) homePaperEnd();
	else if (!homeSwitchMenuHidden()) homePaperStay();
	else if (ms().theme == TWLSettings::EThemeDSi && !ms().esrbRatingScreen) homePaperHide();
	else homePaperEnd();   // the other looks and the rating's page begin in white
	if (!straightOn)
#endif
	menuStartUp(emulatorsInstalled, multimediaInstalled);
#ifndef HOME_GUEST
	if (!straightOn) navStartNoteBack();
#endif
	navStartAt("the first list");

	while (1) {
		const std::vector<std::string_view> extensionList = listedExtensions(emulatorsInstalled, multimediaInstalled);

		// static, like the other paths below: this function stays under every sheet of the menu, on a 13.8 KB stack
		static char path[256];
		snprintf(path, sizeof(path), "%s", ms().romfolder[ms().secondaryDevice].c_str());
		// Set directory. Not where the browser has just gone itself: each walk reads every list on the way, two refreshes and more.
		static char here[256];
		if (!getcwd(here, sizeof(here)) || strcmp(here, path)) chdir(path);

		// Navigates to the file to launch
		if (!straightOn) { gameWaitPower(false); filename = browseForFile(extensionList); }

		extensionList.clear();

		////////////////////////////////////
		// Launch the item

		if (applaunch) { HG_GUEST_UNREACHABLE();
			if (sys().cardsAreReadOnly()) { saveRefused(SaveFile::Made::Unreadable); continue; }
			// Delete previously launched DSiWare copied from flashcard to SD
			// A directory can have any of these names. FAT permits removing
			// an empty one, so use the same checks as for the saves.
			for (const char *temporary : {
					"sd:/_nds/TWiLightMenu/tempDSiWare.dsi",
					"sd:/_nds/TWiLightMenu/tempDSiWare.pub.bak",
					"sd:/_nds/TWiLightMenu/tempDSiWare.prv.bak",
					"sd:/_nds/TWiLightMenu/tempDSiWare.bnr.bak",
					"sd:/_nds/nds-bootstrap/patchOffsetCache/tempDSiWare.bin"}) {
				if (access(temporary, F_OK) == 0) SaveFile::away(temporary);
			}

			// Construct a command line
			getcwd(filePath, PATH_MAX);
			int pathLen = strlen(filePath);
			if (pathLen > 0 && pathLen < PATH_MAX - 1 && filePath[pathLen - 1] != '/') { // Ensure the path ends in a slash
				filePath[pathLen] = '/';
				filePath[pathLen + 1] = '\0';
				pathLen++;
			}

#ifndef HOME_GUEST
			if (sdFound() && !sys().cardsAreReadOnly()) bs().playedBefore = homePlaceStarts(ms().secondaryDevice ? "" : std::string(filePath) + filename);
#endif
			bool isArgv = false;
			if (extension(filename, {".argv"})) {
				ms().romPath[ms().secondaryDevice] = std::string(filePath) + std::string(filename);

				for (const std::string &word : argvWords(filename.c_str())) argarray.push_back(strdup(word.c_str()));
				if (argarray.empty() || !strchr(argarray[0], '.')) { startRefused(); continue; }   // it names no program
				filename = argarray.at(0);
				isArgv = true;
			} else {
				argarray.push_back(strdup(filename.c_str()));
			}

			ms().slot1Launched = false;

			// Launch DSiWare .nds via Unlaunch
			if (isDSiWare[CURPOS]) {
				remove(sys().isRunFromSD() ? "sd:/_nds/nds-bootstrap/esrb.bin" : "fat:/_nds/nds-bootstrap/esrb.bin");

				loadPerGameSettings(filename);
				if (!optionsReadOrAccepted()) { startRefused(); continue; }

				std::string typeToReplace = filename.substr(filename.rfind('.'));

				char *name = argarray.at(0);
				snprintf(filePath + pathLen, sizeof(filePath) - pathLen, "%s", name);
				free(argarray.at(0));
				argarray.at(0) = filePath;

				std::string romFolderNoSlash = ms().romfolder[ms().secondaryDevice];
				RemoveTrailingSlashes(romFolderNoSlash);

				// The last one's saves first, if they did not come home at the menu's start: it may be the same game, and they are its newest.
				if (ms().secondaryDevice && sdFound()) {
					SaveFile::Made free = dsiWareSavesDue() ? bringDSiWareSavesHome() : SaveFile::Made::Whole;
					if (free == SaveFile::Made::Whole && !noDSiWareLoan()) free = SaveFile::Made::Unreadable;
					if (free != SaveFile::Made::Whole) { saveRefused(free); continue; }
				}
				// The installed program started last gets what it saved while they all shared one name (savesFolder.h), before it is forgotten here.
				SaveFile::Made taken = SaveFile::Made::Whole;
				for (const std::string *save : {&ms().dsiWarePubPath, &ms().dsiWarePrvPath, &ms().dsiWareBnrPath})
					if (const SaveFile::Made made = takeOverSharedSave(ms().dsiWareSrlPath, *save); made != SaveFile::Made::Whole) taken = made;
				// Could not be done, and it is this one: it would start with an empty save.
				if (taken != SaveFile::Made::Whole && strcasecmp(ms().dsiWareSrlPath.c_str(), argarray[0]) == 0) { saveRefused(taken); continue; }

				static std::string before[4];   // of the program started last; static: this function lies under every sheet
				before[0] = ms().dsiWareSrlPath; before[1] = ms().dsiWarePubPath; before[2] = ms().dsiWarePrvPath; before[3] = ms().dsiWareBnrPath;
				ms().dsiWareSrlPath = std::string(argarray[0]);
				const bool savFormat = dsiWareSavePaths(romFolderNoSlash, filename);

				sNDSHeaderExt NDSHeader;

				FILE *f_nds_file = fopen(filename.c_str(), "rb");
				fread(&NDSHeader, 1, sizeof(NDSHeader), f_nds_file);
				fclose(f_nds_file);

				if (newSaveBegins(NDSHeader, romFolderNoSlash, filename) && !newSaveAccepted()) {   // B: nothing was started, so the one started last is still the other
					ms().dsiWareSrlPath = before[0]; ms().dsiWarePubPath = before[1]; ms().dsiWarePrvPath = before[2]; ms().dsiWareBnrPath = before[3];
					startRefused();
					continue;
				}
				if (!isArgv) {
					ms().romPath[ms().secondaryDevice] = std::string(argarray[0]);
				}
				ms().homebrewBootstrap = isHomebrew[CURPOS];
				ms().launchType[ms().secondaryDevice] = Launch::EDSiWareLaunch;
				ms().previousUsedDevice = ms().secondaryDevice;
				if (!ms().saveSettings()) {   // they say where its saves lie: what is lent below would never come home
					ms().dsiWareSrlPath = before[0]; ms().dsiWarePubPath = before[1]; ms().dsiWarePrvPath = before[2]; ms().dsiWareBnrPath = before[3];
					startUnwritten();
					continue;
				}

				// None of the three may be taken for empty because the card gave no answer.
				if ((NDSHeader.pubSavSize > 0 || NDSHeader.prvSavSize > 0 || (NDSHeader.dsi_flags & BIT(2)))
				 && (SaveFile::look(ms().dsiWarePubPath.c_str()).is == SaveFile::Look::Unreadable
				  || SaveFile::look(ms().dsiWarePrvPath.c_str()).is == SaveFile::Look::Unreadable
				  || SaveFile::look(ms().dsiWareBnrPath.c_str()).is == SaveFile::Look::Unreadable)) {
					saveRefused(SaveFile::Made::Unreadable);
					continue;
				}

				// Made without a word: a first start looks like every other one. Only a save that could not be made is told (saveRefused),
				// and without the start's own picture one that takes seconds to write (from 1 MB on) shows how far it is.
				const bool quietly = launchCardOn();                     // a start's own picture goes on (graphics/launchCard.h)
				const char *const pub = ms().dsiWarePubPath.c_str(), *const prv = ms().dsiWarePrvPath.c_str(), *const bnr = ms().dsiWareBnrPath.c_str();
				const auto wanted = [](const char *path) { return SaveFile::look(path).empty() || dsiWareSaveSpoiled(path); };
				SaveFile::Made made = SaveFile::Made::Whole;
				const bool saveBar = !quietly && ((NDSHeader.pubSavSize >= 0x100000 && SaveFile::look(pub).empty()) || (NDSHeader.prvSavSize >= 0x100000 && SaveFile::look(prv).empty()));
				if (saveBar) {
					if (ms().theme == TWLSettings::EThemeHBL) {
						displayGameIcons = false;
					} else if (ms().theme != TWLSettings::EThemeSaturn) {
						while (!screenFadedOut()) swiWaitForVBlank();
						fadeSpeed = true; // Fast fading
						whiteScreen = true;
						tex().clearTopScreen();
					}
					clearText();
					updateText(false);
					if (ms().theme != TWLSettings::EThemeSaturn && !fadeType) fadeType = true; // Fade in from white
					progressBarLength = 0;
					showProgressIcon = true;
					showProgressBar = true;
				}
				if (savFormat) {
					if (SaveFile::look(pub).empty() && (NDSHeader.pubSavSize > 0 || NDSHeader.prvSavSize > 0))
						made = growFile(pub, SaveFile::look(pub), NDSHeader.pubSavSize > 0 ? NDSHeader.pubSavSize : NDSHeader.prvSavSize);
				} else {
					if (NDSHeader.pubSavSize > 0 && wanted(pub)) made = createDSiWareSave(pub, NDSHeader.pubSavSize);
					if (made == SaveFile::Made::Whole && NDSHeader.prvSavSize > 0 && wanted(prv)) made = createDSiWareSave(prv, NDSHeader.prvSavSize);
				}
				if (made == SaveFile::Made::Whole && (NDSHeader.dsi_flags & BIT(2)) && SaveFile::look(bnr).empty()) made = makeDSiWareBanner(bnr);
				if (saveBar) {
					showProgressBar = false;
					showProgressIcon = false;
					if (ms().theme == TWLSettings::EThemeHBL) displayGameIcons = true;
				}
				if (made != SaveFile::Made::Whole) { saveRefused(made); continue; }

				if (!quietly && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL && fadeType) {
					fadeType = false; // Fade to white
				}

				if (ms().secondaryDevice && !bs().b4dsMode && (ms().dsiWareToSD || (!(perGameSettings_dsiwareBooter == -1 ? ms().dsiWareBooter : perGameSettings_dsiwareBooter) && ms().consoleModel == 0)) && sdFound()) {
					if (quietly) {   // what is said here has to be seen: the start's own picture goes to its end, and white takes its place
						while (launchCardMoves()) swiWaitForVBlank();
						homePaperEnd();
						launchCardOver();
						fade_counter = 0;   // it gives the menu's music back, for a return to the menu: this start goes on, and the music stays down
					}
					if (ms().theme != TWLSettings::EThemeHBL && ms().theme != TWLSettings::EThemeSaturn) {
						while (!fadeType && !screenFadedOut()) {
							swiWaitForVBlank();
						}
						fadeSpeed = true; // Fast fading
						whiteScreen = true;
						tex().clearTopScreen();
					}
					clearText();
					printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), STR_NOW_COPYING_DATA, Alignment::center);
					printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 96 : 104) + calcLargeFontHeight(STR_NOW_COPYING_DATA) - largeFontHeight(), STR_DONOT_TURNOFF_POWER, Alignment::center);
					updateText(false);
					if (ms().theme != TWLSettings::EThemeSaturn) {
						fadeType = true; // Fade in from white
					}
					showProgressIcon = true;
					// The SD copy must be new and complete before the saves follow it.
					// A full FAT volume can accept fewer bytes than requested.
					const char *const staged = "sd:/_nds/TWiLightMenu/tempDSiWare.dsi";
					const auto source = SaveFile::look(ms().dsiWareSrlPath.c_str());
					SaveFile::Made lent = SaveFile::Made::Unreadable;
					if (source.is == SaveFile::Look::There && source.size &&
					    SaveFile::look(staged).is == SaveFile::Look::Missing) {
						const int copied = fcopy(ms().dsiWareSrlPath.c_str(), staged);
						const auto ready = SaveFile::look(staged);
						if (!copied && ready.is == SaveFile::Look::There && ready.size == source.size)
							lent = lendDSiWareSaves(NDSHeader);
						else if (ready.is == SaveFile::Look::There && ready.size < source.size)
							lent = SaveFile::Made::Full;
					}
					showProgressIcon = false;
					if (lent != SaveFile::Made::Whole) {
						ms().launchType[ms().secondaryDevice] = Launch::ENoLaunch;
						ms().saveSettings();
						saveRefused(lent);
						continue;
					}
					if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
						fadeType = false; // Fade to white
					}

					if ((access(ms().dsiWarePubPath.c_str(), F_OK) == 0 && (NDSHeader.pubSavSize > 0))
					 || (access(ms().dsiWarePrvPath.c_str(), F_OK) == 0 && (NDSHeader.prvSavSize > 0))
					 || ((NDSHeader.dsi_flags & BIT(2)) && access(ms().dsiWareBnrPath.c_str(), F_OK) == 0)) {
						for (int i = 0; i < 25; i++) {
							swiWaitForVBlank();
						}
						clearText();
						printLarge(false, 0, ms().theme == TWLSettings::EThemeSaturn ? 16 : 72, STR_RESTART_AFTER_SAVING, Alignment::center);
						updateText(false);
						if (ms().theme != TWLSettings::EThemeSaturn) {
							fadeType = true; // Fade in from white
						}
						for (int i = 0; i < 60 * 3; i++) {
							swiWaitForVBlank(); // Wait 3 seconds
						}
						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							fadeType = false;	   // Fade to white
						}
					}
				}

				if (dsiFeatures() && ((perGameSettings_dsiwareBooter == -1 ? ms().dsiWareBooter : perGameSettings_dsiwareBooter) || (ms().secondaryDevice && bs().b4dsMode) || sys().arm7SCFGLocked() || ms().consoleModel > 0)) {
					if (!prepareCheats(ms().dsiWareSrlPath, (ms().secondaryDevice && ms().dsiWareToSD && sdFound()))) { startRefused(); continue; }
				}

				if (dsiWareLoader()) {
					// Use nds-bootstrap
					char sfnSrl[62];
					char sfnPub[62];
					char sfnPrv[62];
					char sfnBnr[62];
					if (ms().secondaryDevice && !bs().b4dsMode && ms().dsiWareToSD && sdFound()) {
						fatGetAliasPath("sd:/_nds/TWiLightMenu/tempDSiWare.dsi", sfnSrl);
						fatGetAliasPath("sd:/_nds/TWiLightMenu/tempDSiWare.pub", sfnPub);
						fatGetAliasPath("sd:/_nds/TWiLightMenu/tempDSiWare.prv", sfnPrv);
						fatGetAliasPath("sd:/_nds/TWiLightMenu/tempDSiWare.bnr", sfnBnr);
					} else {
						fatGetAliasPath(ms().dsiWareSrlPath.c_str(), sfnSrl);
						fatGetAliasPath(ms().dsiWarePubPath.c_str(), sfnPub);
						fatGetAliasPath(ms().dsiWarePrvPath.c_str(), sfnPrv);
						fatGetAliasPath(ms().dsiWareBnrPath.c_str(), sfnBnr);
					}

					gameWaitPower(true);
					gameWaitMelt(CURPOS);
					const char *bootstrapinipath = sdFound() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC;
					CIniFile bootstrapini(bootstrapinipath);
					bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", ms().secondaryDevice && !bs().b4dsMode && ms().dsiWareToSD && sdFound() ? "sd:/_nds/TWiLightMenu/tempDSiWare.dsi" : ms().dsiWareSrlPath);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "HOMEBREW", 0);
					bootstrapini.SetString("NDS-BOOTSTRAP", "APP_PATH", sfnSrl);
					bootstrapini.SetString("NDS-BOOTSTRAP", "SAV_PATH", sfnPub);
					bootstrapini.SetString("NDS-BOOTSTRAP", "PRV_PATH", sfnPrv);
					bootstrapini.SetString("NDS-BOOTSTRAP", "BNR_PATH", sfnBnr);
					bootstrapini.SetString("NDS-BOOTSTRAP", "MANUAL_PATH", getGameManual(filename.c_str()));
					bootstrapini.SetString("NDS-BOOTSTRAP", "QUIT_PATH", mainSrldrPath(sys().isRunFromSD() && (!ms().secondaryDevice || !bs().b4dsMode)));
					groundForTheWayBack(bootstrapini);
#ifndef HOME_GUEST
					noteConsole(bootstrapini);
#endif
					bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
					bootstrapini.SetInt("NDS-BOOTSTRAP", "PHAT_COLORS", setDSPhatColors());
					bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", perGameSettings_language == -2 ? ms().gameLanguage : perGameSettings_language);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REGION", perGameSettings_region < -1 ? ms().gameRegion : perGameSettings_region);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "USE_ROM_REGION", perGameSettings_region < -1 ? ms().useRomRegion : 0);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", true);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", true);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", true);
					if (ms().secondaryDevice && (!dsiFeatures() || bs().b4dsMode || !ms().dsiWareToSD || sys().arm7SCFGLocked())) {
						bootstrapini.SetInt("NDS-BOOTSTRAP", "CARD_READ_DMA", setCardReadDMA());
					}
					bootstrapini.SetInt("NDS-BOOTSTRAP", "DONOR_SDK_VER", 5);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "GAME_SOFT_RESET", 1);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_REGION", 0);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_SIZE", 0);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "FORCE_SLEEP_PATCH", ms().forceSleepPatch);

					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_A", perGameSettings_remappedKeys[0]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_B", perGameSettings_remappedKeys[1]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_SELECT", perGameSettings_remappedKeys[2]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_START", perGameSettings_remappedKeys[3]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_RIGHT", perGameSettings_remappedKeys[4]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_LEFT", perGameSettings_remappedKeys[5]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_UP", perGameSettings_remappedKeys[6]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_DOWN", perGameSettings_remappedKeys[7]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_R", perGameSettings_remappedKeys[8]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_L", perGameSettings_remappedKeys[9]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_X", perGameSettings_remappedKeys[10]);
					bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_Y", perGameSettings_remappedKeys[11]);

					if (!bootstrapini.SaveIniFile(bootstrapinipath)) { gameWaitPower(false); startUnwritten(); continue; }

					if (ms().theme == TWLSettings::EThemeHBL) {
						fadeType = false;		  // Fade to black
					}

					while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
						swiWaitForVBlank();
					}

					snd().unloadStream();

					if (!dsiFeatures()) {
						snd().unloadSfxData();
						tex().unloadPhotoBuffer();
						if (!prepareCheats(ms().dsiWareSrlPath, (ms().secondaryDevice && ms().dsiWareToSD && sdFound()))) menuFromTheStart();
					}

					bool useNightly = (perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile);
					bool useWidescreen = (perGameSettings_wideScreen == -1 ? ms().wideScreen : perGameSettings_wideScreen);

					if (!isDSiMode() && (!ms().secondaryDevice || (ms().secondaryDevice && ms().dsiWareToSD && sdFound()))) {
						*(bool*)(0x02000010) = useNightly;
						*(bool*)(0x02000014) = useWidescreen;
					}
					if (dsiFeatures() || !ms().secondaryDevice) {
						if (!isDSiMode() && (!ms().secondaryDevice || (ms().secondaryDevice && ms().dsiWareToSD && sdFound()))) {
							*(u32*)0x02000000 |= BIT(4);
						}
						SetWidescreen(filename.c_str());
						*(u32*)0x02000000 &= ~BIT(4);
					}
					if (!isDSiMode() && (!ms().secondaryDevice || (ms().secondaryDevice && ms().dsiWareToSD && sdFound()))) {
						*(u32*)0x02000000 |= BIT(4);
						ntrStartSdGame();
					}

					writeSoftResetId();

					static char ndsToBoot[256];
					sprintf(ndsToBoot, "sd:/_nds/nds-bootstrap-%s.nds", useNightly ? "nightly" : "release");
					if (access(ndsToBoot, F_OK) != 0) {
						sprintf(ndsToBoot, "fat:/_nds/nds-bootstrap-%s.nds", useNightly ? "nightly" : "release");
					}

					argarray.at(0) = (char *)ndsToBoot;
					homePageAhead(listedExtensions(emulatorsInstalled, multimediaInstalled), ms().dsiWareSrlPath.c_str(), straightOn);
					gameWaitLeave(CURPOS, ndsToBoot);
					int err = runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), true, true, false, true, true, false, -1);
					const bool kept = err != 0 && startFailedKept(straightOn, err == 1 ? NavStartWhy::PartMissing : NavStartWhy::Failed, err);
					homePaperEnd();
					homePageAheadBack();
					launchCardOver();
					gameOverviewLeft();
					gameWaitPower(false);
					if (kept) startFailedLeaves();
					char text[64];
					snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
					clearText();
					fadeType = true;
					printLarge(false, 4, 4, text);
					if (err == 1) {
						printLarge(false, 4, 20, useNightly ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND);
					}
					printSmall(false, 4, 20 + calcLargeFontHeight(useNightly ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
					if (wasRefused(err)) launchRefusedSheet();
					updateText(false);
					NavDialogInput errorInput(NavArb::CtxDialog);
					unsigned errorAction = 0;
					do {
						errorAction = errorInput.take();
						checkSdEject();
						swiWaitForVBlank();
					} while (errorAction != NavArb::ActDialogCancel);
					fadeType = false;	// Fade to white
					for (int i = 0; i < 25; i++) {
						swiWaitForVBlank();
					}
					if (launchRefusedGoesBack(err)) { launchRefusedBackToMenu(); continue; }
					menuFromTheStart();
				}

				if (ms().saveLocation != TWLSettings::EGamesFolder) {
					// Move .pub and/or .prv out of "saves" folder
					std::string pubnameUl = replaceAll(filename, typeToReplace, ".pub");
					std::string prvnameUl = replaceAll(filename, typeToReplace, ".prv");
					std::string pubpathUl = romFolderNoSlash + "/" + pubnameUl;
					std::string prvpathUl = romFolderNoSlash + "/" + prvnameUl;
					if (access(ms().dsiWarePubPath.c_str(), F_OK) == 0) {
						rename(ms().dsiWarePubPath.c_str(), pubpathUl.c_str());
					}
					if (access(ms().dsiWarePrvPath.c_str(), F_OK) == 0) {
						rename(ms().dsiWarePrvPath.c_str(), prvpathUl.c_str());
					}
				}

				while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
					swiWaitForVBlank();
				}

				unlaunchRomBoot(ms().secondaryDevice ? "sdmc:/_nds/TWiLightMenu/tempDSiWare.dsi" : ms().dsiWareSrlPath);
			}

			// Launch .nds directly or via nds-bootstrap
			if (extension(filename, {".nds", ".dsi", ".ids", ".srl", ".app"})) {
				std::string typeToReplace = filename.substr(filename.rfind('.'));

				bool dsModeSwitch = false;
				bool dsModeDSiWare = false;

				loadPerGameSettings(filename);
				if (straightOn && homeSettingsError()[0]) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // no menu here to ask: the menu, from the start
				if (!optionsReadOrAccepted()) { startRefused(); continue; }
				const char *const heldBy = homebrewLoader();
				if (!dsiFeatures() && (memcmp(gameTid[CURPOS], "HND", 3) == 0 || memcmp(gameTid[CURPOS], "HNE", 3) == 0)) {
					dsModeSwitch = true;
					dsModeDSiWare = true;
					useBackend = false; // Bypass nds-bootstrap
					ms().homebrewBootstrap = true;
				} else if (isHomebrew[CURPOS]) {
					int pgsDSiMode = (perGameSettings_dsiMode == -1 ? isModernHomebrew[CURPOS] : perGameSettings_dsiMode);
					if ((perGameSettings_directBoot && ms().secondaryDevice) || (isModernHomebrew[CURPOS] && pgsDSiMode && (ms().secondaryDevice || perGameSettings_ramDiskNo == -1)) || heldBy) {
						useBackend = false; // Bypass nds-bootstrap
					} else {
						useBackend = true;
					}
					if (isDSiMode() && !pgsDSiMode) {
						dsModeSwitch = true;
					}
					ms().homebrewBootstrap = true;
				} else {
					useBackend = true;
					ms().homebrewBootstrap = false;
				}

				char *name = argarray.at(0);
				snprintf(filePath + pathLen, sizeof(filePath) - pathLen, "%s", name);
				free(argarray.at(0));
				argarray.at(0) = filePath;
				if (!ms().secondaryDevice && !sys().arm7SCFGLocked() && ms().consoleModel == TWLSettings::EDSiRetail && isHomebrew[CURPOS] && !(perGameSettings_useBootstrap == -1 ? true : perGameSettings_useBootstrap)) {
					ms().romPath[ms().secondaryDevice] = std::string(argarray[0]);
					ms().launchType[ms().secondaryDevice] = Launch::ESDFlashcardLaunch;
					ms().previousUsedDevice = ms().secondaryDevice;
					ms().saveSettings();

					if (ms().theme == TWLSettings::EThemeHBL) {
						fadeType = false;		  // Fade to black
					}

					while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
						swiWaitForVBlank();
					}

					unlaunchRomBoot(argarray[0]);
				} else if (useBackend) {
					if ((perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::EPicoLoader) : (perGameSettings_fcGameLoader == TWLSettings::EPicoLoader)) && !ms().homebrewBootstrap && ms().secondaryDevice && (isDSiMode() || unitCode[CURPOS] < 3)) {
						std::string path = argarray[0];
						std::string savename = replaceAll(filename, typeToReplace, getSavExtension());
						std::string ramdiskname = replaceAll(filename, typeToReplace, getImgExtension(perGameSettings_ramDiskNo));
						std::string romFolderNoSlash = ms().romfolder[ms().secondaryDevice];
						RemoveTrailingSlashes(romFolderNoSlash);
						std::string savepath = romFolderNoSlash + "/saves/" + savename;
						std::string ramdiskpath = romFolderNoSlash + "/ramdisks/" + ramdiskname;
						if (isHomebrew[CURPOS]) {
							// Do nothing
						} else if (ms().saveLocation == TWLSettings::ETWLMFolder) {
							std::string twlmSavesFolder = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves" : "fat:/_nds/TWiLightMenu/saves";
							mkdir(twlmSavesFolder.c_str(), 0777);
							savepath = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, savename);
						} else if (ms().saveLocation == TWLSettings::EGamesFolder) {
							savepath = romFolderNoSlash + "/" + savename;
						} else {
							mkdir("saves", 0777);
						}

						if (const SaveFile::Made save = createSaveFile(savepath.c_str(), isHomebrew[CURPOS], gameTid[CURPOS]); save != SaveFile::Made::Whole) {
							if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // there is no menu here to say it: the menu, from the start
							saveRefused(save);
							continue;
						}

						if (!isArgv) {
							ms().romPath[ms().secondaryDevice] = std::string(argarray[0]);
						}
						ms().homebrewHasWide = (isHomebrew[CURPOS] && gameTid[CURPOS][0] == 'W');
						ms().launchType[ms().secondaryDevice] = Launch::ESDFlashcardLaunch; // 1
						ms().previousUsedDevice = ms().secondaryDevice;
						ms().saveSettings();

						if (ms().theme == TWLSettings::EThemeHBL) {
							fadeType = false;		  // Fade to black
						}

						while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
							swiWaitForVBlank();
						}

						snd().unloadStream();

						if (!dsiFeatures()) {
							snd().unloadSfxData();
							tex().unloadPhotoBuffer();
						}

						int err = picoLaunchRom(path, savepath);
						homePaperEnd();
						launchCardOver();
						gameOverviewLeft();
						char text[64];
						snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
						clearText();
						printLarge(false, 4, 4, text);
						if (err == 1) {
							printLarge(false, 4, 20, STR_PICO_LOADER_NOT_FOUND);
							printSmall(false, 4, 20 + calcLargeFontHeight(STR_PICO_LOADER_NOT_FOUND), STR_PRESS_B_RETURN);
						} else {
							printSmall(false, 4, 20, STR_PRESS_B_RETURN);
						}
						updateText(false);
						fadeSpeed = true; // Fast fading
						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							whiteScreen = true;
							tex().clearTopScreen();
						}
						fadeType = true;
						NavDialogInput errorInput(NavArb::CtxDialog);
						unsigned errorAction = 0;
						do {
							errorAction = errorInput.take();
							checkSdEject();
							swiWaitForVBlank();
						} while (errorAction != NavArb::ActDialogCancel);
						fadeType = false;	// Fade to white
						for (int i = 0; i < 25; i++) {
							swiWaitForVBlank();
						}
						menuFromTheStart();
					} else
					if ((((perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoader == TWLSettings::ENdsBootstrap)) && !ms().homebrewBootstrap) || !ms().secondaryDevice) || (dsiFeatures() && unitCode[CURPOS] > 0 && (perGameSettings_dsiMode == -1 ? DEFAULT_DSI_MODE : perGameSettings_dsiMode))
					|| (ms().secondaryDevice && !ms().kernelUseable)
					|| (unitCode[CURPOS] == 3 && !ms().homebrewBootstrap)) {
						std::string path = argarray[0];
						std::string romFolderNoSlash = ms().romfolder[ms().secondaryDevice];
						RemoveTrailingSlashes(romFolderNoSlash);
						const std::string savepath = gameSavePath(romFolderNoSlash, filename), ramdiskpath = ramDiskPath(romFolderNoSlash, filename);
						if (isHomebrew[CURPOS]) {
							mkdir("ramdisks", 0777);
						} else if (ms().saveLocation == TWLSettings::ETWLMFolder) {
							mkdir(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves" : "fat:/_nds/TWiLightMenu/saves", 0777);
						} else if (ms().saveLocation != TWLSettings::EGamesFolder) {
							mkdir("saves", 0777);
						}

						if (const SaveFile::Made save = createSaveFile(savepath.c_str(), isHomebrew[CURPOS], gameTid[CURPOS]); save != SaveFile::Made::Whole) {
							if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // there is no menu here to say it: the menu, from the start
							saveRefused(save);
							continue;
						}

						const char *bootstrapinipath = (sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC);
						CIniFile bootstrapini(bootstrapinipath);
						gameStartSettings(bootstrapini, romFolderNoSlash, filename, path);
						if (!bootstrapini.SaveIniFile(bootstrapinipath)) {
							if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // there is no menu here to say it: the menu, from the start
							gameWaitPower(false);
							startUnwritten();
							continue;
						}

						if (!isArgv) {
							ms().romPath[ms().secondaryDevice] = std::string(argarray[0]);
						}
						ms().homebrewHasWide = (isHomebrew[CURPOS] && gameTid[CURPOS][0] == 'W');
						ms().launchType[ms().secondaryDevice] = Launch::ESDFlashcardLaunch; // 1
						ms().previousUsedDevice = ms().secondaryDevice;
						ms().saveSettings();

						if (dsiFeatures() && !prepareCheats(path, false)) { startRefused(); continue; }

						createEsrbSplash();

						if (ms().theme == TWLSettings::EThemeHBL) {
							fadeType = false;		  // Fade to black
						}

						if (sdFound() && ms().homebrewBootstrap && (access("sd:/moonshl2/logbuf.txt", F_OK) == 0)) {
							remove("sd:/moonshl2/logbuf.txt"); // Delete file for Moonshell 2 to boot properly
						}

						const bool useNightly = (perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile);

						static char ndsToBoot[256];
						sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s%s.nds", sys().isRunFromSD() ? "sd" : "fat", ms().homebrewBootstrap ? "hb-" : "", useNightly ? "nightly" : "release");
						if (access(ndsToBoot, F_OK) != 0) {
							sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s%s.nds", sys().isRunFromSD() ? "fat" : "sd", ms().homebrewBootstrap ? "hb-" : "", useNightly ? "nightly" : "release");
						}

						if (ms().btsrpBootloaderDirect && isHomebrew[CURPOS]) {
							bootFSInit(ndsToBoot);
							bootstrapHbRunPrep(-1);
						} else if (!ms().homebrewBootstrap && !isHomebrew[CURPOS] && !ms().secondaryDevice && dsiFeatures()) {
							// Home gets ready before a game in DS mode, as the loader has it (its conf_sd.cpp): then the scene has its sound
							const bool dsMode = unitCode[CURPOS] == 0 || (unitCode[CURPOS] == 2 && bootstrapini.GetInt("NDS-BOOTSTRAP", "DSI_MODE", 1) == 0);
							gameWaitFetch(ndsToBoot, dsMode && ms().consoleModel == 0 && bootstrapini.GetInt("NDS-BOOTSTRAP", "HOME_BEFORE_GAME", 1) != 0
								&& access("sd:/_nds/nds-bootstrap/home/guest.hgi", F_OK) == 0);
						}

						while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
							swiWaitForVBlank();
						}

						snd().unloadStream();

						if (!dsiFeatures()) {
							snd().unloadSfxData();
							tex().unloadPhotoBuffer();
							if (!prepareCheats(path, false)) menuFromTheStart();
						}

						if (dsiFeatures() || !ms().secondaryDevice) {
							SetWidescreen(filename.c_str());
						}
						if (!isDSiMode() && !ms().secondaryDevice) {
							ntrStartSdGame();
						}

						writeSoftResetId();

						int err = 0;
						if (ms().btsrpBootloaderDirect && isHomebrew[CURPOS]) {
							if (access(ndsToBoot, F_OK) == 0) {
								if (gameTid[CURPOS][0] == 0) {
									toncset(gameTid[CURPOS], '#', 4); // Fix blank TID
								}
								char patchOffsetCacheFilePath[64];
								sprintf(patchOffsetCacheFilePath, "sd:/_nds/nds-bootstrap/patchOffsetCache/%s-%04X.bin", gameTid[CURPOS], headerCRC[CURPOS]);
								std::string fatPath = replaceAll(path, "sd:/", "fat:/");

								err = bootstrapHbRunNdsFile (path.c_str(), fatPath.c_str(),
								perGameSettings_ramDiskNo >= 0 ? ramdiskpath.c_str() : "sd:/null.img",
								"sd:/snemulds.cfg",
								perGameSettings_ramDiskNo >= 0 ? getFileSize(ramdiskpath.c_str()) : 0,
								"sd:/_nds/nds-bootstrap/softResetParams.bin",
								patchOffsetCacheFilePath,
								getFileSize("sd:/snemulds.cfg"),
								-1,
								false,
								argarray.size(),
								(const char **)&argarray[0],
								perGameSettings_language == -2 ? ms().gameLanguage : perGameSettings_language,
								perGameSettings_dsiMode == -1 ? isModernHomebrew[CURPOS] : perGameSettings_dsiMode,
								perGameSettings_boostCpu == -1 ? DEFAULT_BOOST_CPU : perGameSettings_boostCpu,
								perGameSettings_boostVram == -1 ? DEFAULT_BOOST_VRAM : perGameSettings_boostVram,
								ms().consoleModel, ms().soundFreq, false);
							} else {
								err = 1;
							}
						} else {
							argarray.at(0) = (char *)ndsToBoot;
							if (!ms().homebrewBootstrap) {
								gameWaitPower(true);
								if (unitCode[CURPOS] && !dsModeForced && (perGameSettings_dsiMode == -1 ? DEFAULT_DSI_MODE : perGameSettings_dsiMode))
									homePageAhead(listedExtensions(emulatorsInstalled, multimediaInstalled), path.c_str(), straightOn);
								gameWaitLeave(CURPOS, ndsToBoot);
							}
							err = runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), (ms().homebrewBootstrap ? false : true), true, false, true, true, false, -1);
						}
						const bool kept = err != 0 && startFailedKept(straightOn, err == 1 ? NavStartWhy::PartMissing : NavStartWhy::Failed, err);
						if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // there is no menu here to say it: the menu, from the start
						homePaperEnd();
						homePageAheadBack();
						launchCardOver();
						gameOverviewLeft();
						gameWaitPower(false);
						if (kept) startFailedLeaves();
						char text[64];
						snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
						clearText();
						printLarge(false, 4, 4, text);
						if (err == 1) {
							if (ms().homebrewBootstrap) {
								printLarge(false, 4, 20, useNightly ? STR_BOOTSTRAP_HB_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_HB_RELEASE_NOT_FOUND);
								printSmall(false, 4, 20 + calcLargeFontHeight(useNightly ? STR_BOOTSTRAP_HB_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_HB_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
							} else {
								printLarge(false, 4, 20, useNightly ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND);
								printSmall(false, 4, 20 + calcLargeFontHeight(useNightly ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
							}
						} else {
							printSmall(false, 4, 20, STR_PRESS_B_RETURN);
						}
						if (wasRefused(err)) launchRefusedSheet();
						updateText(false);
						fadeSpeed = true; // Fast fading
						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							whiteScreen = true;
							tex().clearTopScreen();
						}
						fadeType = true;
						NavDialogInput errorInput(NavArb::CtxDialog);
						unsigned errorAction = 0;
						do {
							errorAction = errorInput.take();
							checkSdEject();
							swiWaitForVBlank();
						} while (errorAction != NavArb::ActDialogCancel);
						fadeType = false;	// Fade to white
						for (int i = 0; i < 25; i++) {
							swiWaitForVBlank();
						}
						if (launchRefusedGoesBack(err)) { launchRefusedBackToMenu(); continue; }
						menuFromTheStart();
					} else {
						ms().romPath[ms().secondaryDevice] = std::string(argarray[0]);
						ms().launchType[ms().secondaryDevice] = Launch::ESDFlashcardLaunch;
						ms().previousUsedDevice = ms().secondaryDevice;
						ms().saveSettings();

						if (ms().theme == TWLSettings::EThemeHBL) {
							fadeType = false;		  // Fade to black
						}

						while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
							swiWaitForVBlank();
						}

						loadGameOnFlashcard(argarray[0], true);
					}
				} else {
					if (!isArgv) {
						ms().romPath[ms().secondaryDevice] = std::string(argarray[0]);
					}
					ms().homebrewHasWide = (isHomebrew[CURPOS] && (gameTid[CURPOS][0] == 'W' || romVersion[CURPOS] == 0x57));
					ms().launchType[ms().secondaryDevice] = Launch::ESDFlashcardDirectLaunch;
					ms().previousUsedDevice = ms().secondaryDevice;
					if (isDSiMode() || !ms().secondaryDevice) {
						SetWidescreen(filename.c_str());
					}
					ms().saveSettings();
					if (heldBy && !homebrewForLoader(argarray[0], argarray.size() > 1 ? argarray[1] : "",
						perGameSettings_language == -2 ? ms().gameLanguage : perGameSettings_language,
						perGameSettings_boostCpu == -1 ? DEFAULT_BOOST_CPU : perGameSettings_boostCpu,
						perGameSettings_boostVram == -1 ? DEFAULT_BOOST_VRAM : perGameSettings_boostVram)) {
						if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // there is no menu here to say it
						startUnwritten();
						continue;
					}

					if (ms().theme == TWLSettings::EThemeHBL) {
						fadeType = false;		  // Fade to black
					}

					while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
						swiWaitForVBlank();
					}

					if (!isDSiMode() && !ms().secondaryDevice && strncmp(filename.c_str(), "GodMode9i", 9) != 0 && strcmp(gameTid[CURPOS], "HGMA") != 0) {
						ntrStartSdGame();
					}

					int language = perGameSettings_language == -2 ? ms().gameLanguage : perGameSettings_language;
					int gameRegion = perGameSettings_region < -1 ? ms().gameRegion : perGameSettings_region;

					// Set region flag
					if (ms().useRomRegion && perGameSettings_region < -1 && gameTid[CURPOS][3] != 'A' && gameTid[CURPOS][3] != 'O' && gameTid[CURPOS][3] != '#') {
						if (gameTid[CURPOS][3] == 'J') {
							*(u8*)(0x02FFFD70) = 0;
						} else if (gameTid[CURPOS][3] == 'E' || gameTid[CURPOS][3] == 'T') {
							*(u8*)(0x02FFFD70) = 1;
						} else if (gameTid[CURPOS][3] == 'P' || gameTid[CURPOS][3] == 'V') {
							*(u8*)(0x02FFFD70) = 2;
						} else if (gameTid[CURPOS][3] == 'U') {
							*(u8*)(0x02FFFD70) = 3;
						} else if (gameTid[CURPOS][3] == 'C') {
							*(u8*)(0x02FFFD70) = 4;
						} else if (gameTid[CURPOS][3] == 'K') {
							*(u8*)(0x02FFFD70) = 5;
						}
					} else if (gameRegion == -1) {
					  if (useTwlCfg) {
						u8 country = *(u8*)0x02000405;
						if (country == 0x01) {
							*(u8*)(0x02FFFD70) = 0;	// Japan
						} else if (country == 0xA0) {
							*(u8*)(0x02FFFD70) = 4;	// China
						} else if (country == 0x88) {
							*(u8*)(0x02FFFD70) = 5;	// Korea
						} else if (country == 0x41 || country == 0x5F) {
							*(u8*)(0x02FFFD70) = 3;	// Australia
						} else if ((country >= 0x08 && country <= 0x34) || country == 0x99 || country == 0xA8) {
							*(u8*)(0x02FFFD70) = 1;	// USA
						} else if (country >= 0x40 && country <= 0x70) {
							*(u8*)(0x02FFFD70) = 2;	// Europe
						}
					  } else {
						u8 consoleType = 0;
						readFirmware(0x1D, &consoleType, 1);
						if (consoleType == 0x43 || consoleType == 0x63) {
							*(u8*)(0x02FFFD70) = 4;	// China
						} else if (PersonalData->language == 0) {
							*(u8*)(0x02FFFD70) = 0;	// Japan
						} else if (PersonalData->language == 1 /*|| PersonalData->language == 2 || PersonalData->language == 5*/) {
							*(u8*)(0x02FFFD70) = 1;	// USA
						} else /*if (PersonalData->language == 3 || PersonalData->language == 4)*/ {
							*(u8*)(0x02FFFD70) = 2;	// Europe
						} /*else {
							*(u8*)(0x02FFFD70) = 5;	// Korea
						}*/
					  }
					} else {
						*(u8*)(0x02FFFD70) = gameRegion;
					}

					if (useTwlCfg && language >= 0 && language <= 7 && *(u8*)0x02000406 != language) {
						tonccpy((char*)0x02000600, (char*)0x02000400, 0x200);
						*(u8*)0x02000606 = language;
						*(u32*)0x02FFFDFC = 0x02000600;
					}

					bool useWidescreen = (perGameSettings_wideScreen == -1 ? ms().wideScreen : perGameSettings_wideScreen);

					if (ms().consoleModel >= 2 && useWidescreen && ms().homebrewHasWide) {
						//argarray.push_back((char*)"wide");
						SetWidescreen(NULL);
					}

					bool runNds_boostCpu = false;
					bool runNds_boostVram = false;
					if (dsiFeatures() && !dsModeDSiWare) {
						runNds_boostCpu = perGameSettings_boostCpu == -1 ? DEFAULT_BOOST_CPU : perGameSettings_boostCpu;
						runNds_boostVram = perGameSettings_boostVram == -1 ? DEFAULT_BOOST_VRAM : perGameSettings_boostVram;
					}
					if (heldBy) {
						gameWaitPower(true);
						homePageAhead(listedExtensions(emulatorsInstalled, multimediaInstalled), argarray[0], straightOn);
						gameWaitLeave(CURPOS, heldBy);
					}
					const char *heldArgs[2] = {heldBy, HOMEBREW_INI};
					int err = heldBy ? runNdsFile(heldBy, 2, heldArgs, true, true, true, false, true, true, false, -1)
					                 : runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), true, true, dsModeSwitch, runNds_boostCpu, runNds_boostVram, false, language);
					const bool kept = err != 0 && startFailedKept(straightOn, err != 1 ? NavStartWhy::Failed : heldBy ? NavStartWhy::PartMissing : NavStartWhy::Gone, err);
					if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // as for a game
					homePaperEnd();
					homePageAheadBack();
					launchCardOver();
					gameOverviewLeft();
					gameWaitPower(false);
					if (kept) startFailedLeaves();
					char text[64];
					snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
					printLarge(false, 4, 4, text);
					printSmall(false, 4, 20, STR_PRESS_B_RETURN);
					if (wasRefused(err)) launchRefusedSheet();
					updateText(false);
					fadeSpeed = true;
					if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
						whiteScreen = true;
						tex().clearTopScreen();
					}
					fadeType = true;
					NavDialogInput errorInput(NavArb::CtxDialog);
					unsigned errorAction = 0;
					do {
						errorAction = errorInput.take();
						checkSdEject();
						swiWaitForVBlank();
					} while (errorAction != NavArb::ActDialogCancel);
					fadeType = false;	// Fade to white
					for (int i = 0; i < 25; i++) {
						swiWaitForVBlank();
					}
					if (launchRefusedGoesBack(err)) { launchRefusedBackToMenu(); continue; }
					menuFromTheStart();
				}
			} else {
				bool useNDSB = false;
				bool emulatorUnwritten = false;   // what the loader reads: it would start the last game again
				bool tgdsMode = false;
				bool dsModeSwitch = false;
				bool boostCpu = true;
				bool boostVram = false;
				bool tscTgds = false;
				int romToRamDisk = -1;

				std::string romfolderNoSlash = ms().romfolder[ms().secondaryDevice];
				RemoveTrailingSlashes(romfolderNoSlash);
				static char ROMpath[256];
				snprintf (ROMpath, sizeof(ROMpath), "%s/%s", romfolderNoSlash.c_str(), filename.c_str());
				std::string ROMpathFAT;
				if (!ms().secondaryDevice) {
					ROMpathFAT = replaceAll(ROMpath, "sd:/", "fat:/");
				}
				ms().romPath[ms().secondaryDevice] = std::string(ROMpath);
				ms().previousUsedDevice = ms().secondaryDevice;
				ms().homebrewBootstrap = true;

				const char *ndsToBoot = "";
				std::string ndsToBootFat;
				const char *tgdsNdsPath = "sd:/_nds/TWiLightMenu/apps/ToolchainGenericDS-multiboot.srl";
				if (extension(filename, {".plg"})) {
					ndsToBoot = "fat:/_nds/TWiLightMenu/bootplg.srldr";
					dsModeSwitch = true;

					// Print .plg path without "fat:" at the beginning
					static char ROMpathDS2[256];
					if (ms().secondaryDevice) {
						for (int i = 0; i < 252; i++) {
							ROMpathDS2[i] = ROMpath[4+i];
							if (ROMpath[4+i] == '\x00') break;
						}
					} else {
						sprintf(ROMpathDS2, "/_nds/TWiLightMenu/tempPlugin.plg");
						fcopy(ROMpath, "fat:/_nds/TWiLightMenu/tempPlugin.plg");
					}

					CIniFile dstwobootini( "fat:/_dstwo/twlm.ini" );
					dstwobootini.SetString("boot_settings", "file", ROMpathDS2);
					dstwobootini.SaveIniFile( "fat:/_dstwo/twlm.ini" );
				} else if (extension(filename, {".avi"})) {
					ms().launchType[ms().secondaryDevice] = Launch::ETunaViDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/apps/tuna-vids.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/apps/tuna-vids.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".rvid"})) {
					ms().launchType[ms().secondaryDevice] = Launch::ERVideoLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/apps/RocketVideoPlayer.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/apps/RocketVideoPlayer.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".fv", ".ntrb"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EFastVideoLaunch;

					ndsToBoot = (flashcardFound() && io_dldi_data->driver_sz_log2 >= 0xF) ? "sd:/_nds/TWiLightMenu/apps/FastVideoDS32.nds" : "sd:/_nds/TWiLightMenu/apps/FastVideoDS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = (io_dldi_data->driver_sz_log2 >= 0xF) ? "fat:/_nds/TWiLightMenu/apps/FastVideoDS32.nds" : "fat:/_nds/TWiLightMenu/apps/FastVideoDS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".agb", ".gba", ".mb"})) {
					ms().launchType[ms().secondaryDevice] = (ms().gbaBooter == TWLSettings::EGbaNativeGbar2 && *(u16*)(0x020000C0) != 0) ? Launch::EGBANativeLaunch : Launch::ESDFlashcardLaunch;

					if (ms().launchType[ms().secondaryDevice] == Launch::EGBANativeLaunch) {
						if (ms().theme == TWLSettings::EThemeHBL) {
							displayGameIcons = false;
						} else {
							while (!screenFadedOut()) {
								swiWaitForVBlank();
							}
							whiteScreen = true;
							tex().clearTopScreen();
						}
						if (*(u16*)(0x020000C0) == 0x5A45) {
							printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), STR_PLEASE_WAIT, Alignment::center);
							updateText(false);
						}

						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							fadeSpeed = true; // Fast fading
							fadeType = true; // Fade in from white
						}
						showProgressIcon = true;
						showProgressBar = true;
						progressBarLength = 0;

						u32 ptr = 0x08000000;
						u32 romSize = getFileSize(filename.c_str());
						FILE* gbaFile = fopen(filename.c_str(), "rb");
						if (strncmp(gameTid[CURPOS], "AGBJ", 4) == 0 && romSize <= 0x40000) {
							ptr += 0x400;
						}
						u32 curPtr = ptr;

						// 32 KiB on the heap for this load only (memory round 2: it was
						// fileCopy.cpp's static array). No memory: nothing is read, as
						// for a file that cannot be read.
						std::unique_ptr<char[]> copyBufOwner(new (std::nothrow) char[0x8000]);
						char *const copyBuf = copyBufOwner.get();
						if (romSize > 0x2000000) romSize = 0x2000000;

						bool nor = false;
						if (*(u16*)(0x020000C0) == 0x5A45 && strncmp(gameTid[CURPOS], "AGBJ", 4) != 0) {
							cExpansion::SetRompage(0);
							expansion().SetRampage(cExpansion::ENorPage);
							cExpansion::OpenNorWrite();
							cExpansion::SetSerialMode();
							for (u32 address=0;address<romSize&&address<0x2000000;address+=0x40000) {
								expansion().Block_Erase(address);
								progressBarLength = (address+0x40000)/(romSize/192+1);
							}
							nor = true;
						} else if (*(u16*)(0x020000C0) == 0x4353 && romSize > 0x1FFFFFE) {
							romSize = 0x1FFFFFE;
						}

						clearText();
						printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), STR_NOW_LOADING, Alignment::center);
						updateText(false);

						for (u32 len = copyBuf ? romSize : 0; len > 0; len -= 0x8000) {
							if (fread(copyBuf, 1, (len>0x8000 ? 0x8000 : len), gbaFile) > 0) {
								s2RamAccess(true);
								if (nor) {
									expansion().WriteNorFlash(curPtr-ptr, (u8*)copyBuf, (len>0x8000 ? 0x8000 : len));
								} else {
									tonccpy((u16*)curPtr, copyBuf, (len>0x8000 ? 0x8000 : len));
								}
								s2RamAccess(false);
								curPtr += 0x8000;
								progressBarLength = ((curPtr-ptr)+0x8000)/(romSize/192+1);
							} else {
								break;
							}
						}
						fclose(gbaFile);

						ptr = 0x0A000000;

						std::string savename = replaceAll(filename, ".gba", ".sav");
						u32 savesize = getFileSize(savename.c_str());
						if (savesize > 0x10000) savesize = 0x10000;

						if (savesize > 0 && copyBuf) {
							FILE* savFile = fopen(savename.c_str(), "rb");
							for (u32 len = savesize; len > 0; len -= 0x8000) {
								if (fread(copyBuf, 1, (len>0x8000 ? 0x8000 : len), savFile) > 0) {
									gbaSramAccess(true);	// Switch to GBA SRAM
									cExpansion::WriteSram(ptr,(u8*)copyBuf,0x8000);
									gbaSramAccess(false);	// Switch out of GBA SRAM
									ptr += 0x8000;
								} else {
									break;
								}
							}
							fclose(savFile);
						}

						showProgressIcon = false;
						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							fadeType = false;	   // Fade to white
						}
						if (ms().theme == TWLSettings::EThemeHBL) displayGameIcons = true;

						ndsToBoot = "fat:/_nds/TWiLightMenu/gbapatcher.srldr";
					} else if (ms().gbaR3Test) {
						ms().launchType[ms().secondaryDevice] = Launch::EGBARunner2Launch;

						ndsToBoot = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/emulators/GBARunner3.nds" : "fat:/_nds/TWiLightMenu/emulators/GBARunner3.nds";
						if (!isDSiMode()) {
							boostVram = true;
						}
					} else if (ms().secondaryDevice) {
						ms().launchType[ms().secondaryDevice] = Launch::EGBARunner2Launch;

						if (dsiFeatures()) {
							ndsToBoot = ms().consoleModel > 0 ? "sd:/_nds/GBARunner2_arm7dldi_3ds.nds" : "sd:/_nds/GBARunner2_arm7dldi_dsi.nds";
						} else if (memcmp(gameTid[CURPOS], "BPE", 3) == 0) { // If game is Pokemon Emerald...
							ndsToBoot = ms().gbar2DldiAccess ? "sd:/_nds/GBARunner2_arm7dldi_rom3m_ds.nds" : "sd:/_nds/GBARunner2_arm9dldi_rom3m_ds.nds";
						} else {
							ndsToBoot = ms().gbar2DldiAccess ? "sd:/_nds/GBARunner2_arm7dldi_ds.nds" : "sd:/_nds/GBARunner2_arm9dldi_ds.nds";
						}
						if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
							if (dsiFeatures()) {
								ndsToBoot = ms().consoleModel > 0 ? "fat:/_nds/GBARunner2_arm7dldi_3ds.nds" : "fat:/_nds/GBARunner2_arm7dldi_dsi.nds";
							} else if (memcmp(gameTid[CURPOS], "BPE", 3) == 0) { // If game is Pokemon Emerald...
								ndsToBoot = ms().gbar2DldiAccess ? "fat:/_nds/GBARunner2_arm7dldi_rom3m_ds.nds" : "fat:/_nds/GBARunner2_arm9dldi_rom3m_ds.nds";
							} else {
								ndsToBoot = ms().gbar2DldiAccess ? "fat:/_nds/GBARunner2_arm7dldi_ds.nds" : "fat:/_nds/GBARunner2_arm9dldi_ds.nds";
							}
						}
						boostVram = false;
					} else {
						useNDSB = true;

						ndsToBoot = ms().consoleModel>0 ? "sd:/_nds/GBARunner2_arm7dldi_3ds.nds" : "sd:/_nds/GBARunner2_arm7dldi_dsi.nds";
						if (isDSiMode() && sys().arm7SCFGLocked() && !sys().dsiWramAccess()) {
							ndsToBoot = ms().consoleModel > 0 ? "sd:/_nds/GBARunner2_arm7dldi_nodsp_3ds.nds" : "sd:/_nds/GBARunner2_arm7dldi_nodsp_dsi.nds";
						}

						ndsToBootFat = replaceAll(ndsToBoot, "sd:/", "fat:/");
						CIniFile bootstrapini(BOOTSTRAP_INI);

						bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
						bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
						bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", ndsToBoot);
						bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", ROMpath);
						bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 1);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);

						if (!bootstrapini.SaveIniFile(BOOTSTRAP_INI)) emulatorUnwritten = true;
					}
				} else if (extension(filename, {".xex", ".atr"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EXEGSDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/A8DS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/A8DS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".a26"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EStellaDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/StellaDS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/StellaDS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".a52"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EA5200DSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/A5200DS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/A5200DS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".a78"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EA7800DSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/A7800DS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/A7800DS.nds";
						boostVram = true;
					}
				} else if ((extension(filename, {".sg", ".sc"}) && ms().sgEmulator == TWLSettings::EColSegaColecoDS) || (extension(filename, {".col"}) && ms().colEmulator == TWLSettings::EColSegaColecoDS) || extension(filename, {".m5", ".msx"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EColecoDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/ColecoDS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/ColecoDS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".int"})) {
					ms().launchType[ms().secondaryDevice] = Launch::ENINTVDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/NINTV-DS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/NINTV-DS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".gb", ".sgb", ".gbc"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EGameYobLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/gameyob.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/gameyob.nds";
						dsModeSwitch = !isDSiMode();
						boostVram = true;
					}
				} else if (extension(filename, {".nes", ".fds"})) {
					ms().launchType[ms().secondaryDevice] = Launch::ENESDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/nesds.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/nesds.nds";
						boostVram = true;
					}
				} else if ((extension(filename, {".sg", ".sc"}) && ms().sgEmulator == TWLSettings::EColSegaS8DS) || (extension(filename, {".sms", ".gg"})) || (extension(filename, {".col"}) && ms().colEmulator == TWLSettings::EColSegaS8DS)) {
					mkdir(ms().secondaryDevice ? "fat:/data" : "sd:/data", 0777);
					mkdir(ms().secondaryDevice ? "fat:/data/s8ds" : "sd:/data/s8ds", 0777);

					ms().launchType[ms().secondaryDevice] = Launch::ES8DSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/S8DS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/S8DS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".gen", ".md"})) {
					bool usePicoDrive = ((isDSiMode() && sdFound() && sys().arm7SCFGLocked())
						|| ms().mdEmulator==2 || (ms().mdEmulator==3 && getFileSize(filename.c_str()) > 0x300000));
					ms().launchType[ms().secondaryDevice] = (usePicoDrive ? Launch::EPicoDriveTWLLaunch : Launch::ESDFlashcardLaunch);

					if (usePicoDrive || ms().secondaryDevice) {
						ndsToBoot = usePicoDrive ? "sd:/_nds/TWiLightMenu/emulators/PicoDriveTWL.nds" : (ms().macroMode ? "sd:/_nds/TWiLightMenu/emulators/jEnesisDS_macro.nds" : "sd:/_nds/TWiLightMenu/emulators/jEnesisDS.nds");
						if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
							ndsToBoot = usePicoDrive ? "fat:/_nds/TWiLightMenu/emulators/PicoDriveTWL.nds" : (ms().macroMode ? "fat:/_nds/TWiLightMenu/emulators/jEnesisDS_macro.nds" : "fat:/_nds/TWiLightMenu/emulators/jEnesisDS.nds");
							boostVram = true;
						}
						dsModeSwitch = !usePicoDrive;
					} else {
						useNDSB = true;
						romToRamDisk = 0;

						ndsToBoot = ms().macroMode ? "sd:/_nds/TWiLightMenu/emulators/jEnesisDS_macro.nds" : "sd:/_nds/TWiLightMenu/emulators/jEnesisDS.nds";
						ndsToBootFat = replaceAll(ndsToBoot, "sd:/", "fat:/");
						CIniFile bootstrapini(BOOTSTRAP_INI);

						bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
						bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
						bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", ndsToBoot);
						bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "fat:/ROM.BIN");
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 1);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);

						bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", ROMpath);
						if (!bootstrapini.SaveIniFile(BOOTSTRAP_INI)) emulatorUnwritten = true;
					}
				} else if (extension(filename, {".smc", ".sfc"})) {
					ms().launchType[ms().secondaryDevice] = ((ms().newSnesEmuVer || ms().secondaryDevice) ? Launch::ESNEmulDSLaunch : Launch::ESDFlashcardLaunch);
					if (ms().newSnesEmuVer) {
						tgdsMode = true;
						tscTgds = true;

						ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/SNEmulDS.srl";
						tgdsNdsPath = "fat:/SNEmulDS.srl";
						if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
							ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/SNEmulDS.nds";
							if (ms().secondaryDevice) {
								boostVram = true;
								dsModeSwitch = true;
							}
						}
					} else if (ms().secondaryDevice) {
						const bool twlmPath = (romfolderNoSlash == "fat:/roms/snes");
						ndsToBoot = twlmPath ? "sd:/_nds/TWiLightMenu/emulators/SNEmulDS-legacy-twlm-path.nds" : "sd:/_nds/TWiLightMenu/emulators/SNEmulDS-legacy.nds";
						if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
							ndsToBoot = twlmPath ? "fat:/_nds/TWiLightMenu/emulators/SNEmulDS-legacy-twlm-path.nds" : "fat:/_nds/TWiLightMenu/emulators/SNEmulDS-legacy.nds";
						}
						boostCpu = false;
						dsModeSwitch = true;
					} else {
						useNDSB = true;
						boostCpu = false;
						romToRamDisk = 1;

						ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/SNEmulDS-legacy.nds";
						ndsToBootFat = replaceAll(ndsToBoot, "sd:/", "fat:/");
						CIniFile bootstrapini(BOOTSTRAP_INI);

						bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
						bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
						bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", ndsToBoot);
						bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "fat:/ROM.SMC");
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 0);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);

						bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", ROMpath);
						if (!bootstrapini.SaveIniFile(BOOTSTRAP_INI)) emulatorUnwritten = true;
					}
				} else if (extension(filename, {".pce"})) {
					mkdir(ms().secondaryDevice ? "fat:/data" : "sd:/data", 0777);
					mkdir(ms().secondaryDevice ? "fat:/data/NitroGrafx" : "sd:/data/NitroGrafx", 0777);

					if (!ms().secondaryDevice && !sys().arm7SCFGLocked() && ms().smsGgInRam) {
						ms().launchType[ms().secondaryDevice] = Launch::ESDFlashcardLaunch;

						useNDSB = true;
						romToRamDisk = 4;

						ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/NitroGrafx.nds";
						ndsToBootFat = replaceAll(ndsToBoot, "sd:/", "fat:/");
						CIniFile bootstrapini(BOOTSTRAP_INI);

						bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
						bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
						bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", ndsToBoot);
						bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", ROMpath);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 1);
						bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);

						bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
						if (!bootstrapini.SaveIniFile(BOOTSTRAP_INI)) emulatorUnwritten = true;
					} else {
						ms().launchType[ms().secondaryDevice] = Launch::ENitroGrafxLaunch;

						ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/NitroGrafx.nds";
						if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
							ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/NitroGrafx.nds";
							boostVram = true;
						}
					}
				} else if (extension(filename, {".ws", ".wsc"})) {
					mkdir(ms().secondaryDevice ? "fat:/data" : "sd:/data", 0777);
					mkdir(ms().secondaryDevice ? "fat:/data/nitroswan" : "sd:/data/nitroswan", 0777);

					ms().launchType[ms().secondaryDevice] = Launch::ENitroSwanLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/NitroSwan.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/NitroSwan.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".ngp", ".ngc"})) {
					mkdir(ms().secondaryDevice ? "fat:/data" : "sd:/data", 0777);
					mkdir(ms().secondaryDevice ? "fat:/data/ngpds" : "sd:/data/ngpds", 0777);

					ms().launchType[ms().secondaryDevice] = Launch::ENGPDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/NGPDS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/NGPDS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".dsk"})) {
					ms().launchType[ms().secondaryDevice] = Launch::ESugarDSLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/SugarDS.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/SugarDS.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".min"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EPokeMiniLaunch;

					ndsToBoot = "sd:/_nds/TWiLightMenu/emulators/PokeMini.nds";
					if (!isDSiMode() || access(ndsToBoot, F_OK) != 0) {
						ndsToBoot = "fat:/_nds/TWiLightMenu/emulators/PokeMini.nds";
						boostVram = true;
					}
				} else if (extension(filename, {".3ds", ".cia", ".cxi"})) {
					ms().launchType[ms().secondaryDevice] = Launch::E3DSLaunch;

					ndsToBoot = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/3dssplash.srldr" : "fat:/_nds/TWiLightMenu/3dssplash.srldr";
					if (!isDSiMode()) {
						boostVram = true;
					}
				} else if (extension(filename, {".gif", ".bmp", ".png"})) {
					ms().launchType[ms().secondaryDevice] = Launch::EImageLaunch;

					ndsToBoot = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/imageview.srldr" : "fat:/_nds/TWiLightMenu/imageview.srldr";
					if (!isDSiMode()) {
						boostVram = true;
					}
				}

				ms().homebrewArg[ms().secondaryDevice] = useNDSB ? "" : ms().romPath[ms().secondaryDevice];
				ms().saveSettings();

				const char *const heldBy = tgdsMode ? nullptr : emulatorLoader(ndsToBoot, useNDSB), *const emulator = ndsToBoot;
				bool written = !emulatorUnwritten;
				if (written && heldBy) written = homebrewForLoader(ndsToBoot, useNDSB ? nullptr : ROMpath, ms().gameLanguage, boostCpu, boostVram);
				if (!written) {
					if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // there is no menu here to say it
					startUnwritten();
					continue;
				}
				if (!heldBy) homePaperEnd();

				if (ms().theme == TWLSettings::EThemeHBL) {
					fadeType = false;		  // Fade to black
				}

				if (ms().btsrpBootloaderDirect && useNDSB && !heldBy) {
					bootFSInit(ms().bootstrapFile ? "sd:/_nds/nds-bootstrap-hb-nightly.nds" : "sd:/_nds/nds-bootstrap-hb-release.nds");
					bootstrapHbRunPrep(romToRamDisk);
				}

				while (ms().theme != TWLSettings::EThemeSaturn && !screenFadedOut()) {
					swiWaitForVBlank();
				}

				if (!isDSiMode() && !ms().secondaryDevice && !extension(filename, {".plg", ".gif", ".bmp", ".png"})) {
					ntrStartSdGame();
				}

				if (tgdsMode && !ms().secondaryDevice) {
					std::string romfolderFat = replaceAll(romfolderNoSlash, "sd:", "fat:");
					snprintf (ROMpath, sizeof(ROMpath), "%s/%s", romfolderFat.c_str(), filename.c_str());
				}
				argarray.push_back(useNDSB ? (char*)ROMpathFAT.c_str() : ROMpath);
				if (!ms().btsrpBootloaderDirect && useNDSB) {
					ndsToBoot = (ms().bootstrapFile ? "sd:/_nds/nds-bootstrap-hb-nightly.nds" : "sd:/_nds/nds-bootstrap-hb-release.nds");
				}
				argarray.at(0) = (char *)(tgdsMode ? tgdsNdsPath : ndsToBoot);
				snd().stopStream();

				int err = 0;
				if (heldBy) {
					gameWaitPower(true);
					homePageAhead(listedExtensions(emulatorsInstalled, multimediaInstalled), emulator, straightOn);
					gameWaitLeave(CURPOS, heldBy);
					const char *heldArgs[2] = {heldBy, HOMEBREW_INI};
					err = runNdsFile(heldBy, useNDSB ? 1 : 2, heldArgs, true, true, true, false, true, true, false, -1);
					gameWaitPower(false);
				} else if (ms().btsrpBootloaderDirect && useNDSB) {
					if (access(ms().bootstrapFile ? "sd:/_nds/nds-bootstrap-hb-nightly.nds" : "sd:/_nds/nds-bootstrap-hb-release.nds", F_OK) == 0) {
						bool romIsCompressed = false;
						if (romToRamDisk == 0) {
							romIsCompressed = (extension(ROMpath, {".lz77.gen", ".lz77.md"}));
						} else if (romToRamDisk == 1) {
							romIsCompressed = (extension(ROMpath, {".lz77.smc", ".lz77.sfc"}));
						} else if (romToRamDisk == 4) {
							romIsCompressed = (extension(ROMpath, {".lz77.pce"}));
						}

						FILE* ndsFile = fopen(ndsToBoot, "rb");
						fseek(ndsFile, 0xC, SEEK_SET);
						fread(&gameTid[0], 1, 4, ndsFile);
						fseek(ndsFile, 0x15E, SEEK_SET);
						fread(&headerCRC[0], sizeof(u16), 1, ndsFile);
						fclose(ndsFile);

						if (gameTid[0][0] == 0) {
							toncset(gameTid[0], '#', 4); // Fix blank TID
						}
						char patchOffsetCacheFilePath[64];
						sprintf(patchOffsetCacheFilePath, "sd:/_nds/nds-bootstrap/patchOffsetCache/%s-%04X.bin", gameTid[0], headerCRC[0]);

						err = bootstrapHbRunNdsFile (ndsToBoot, ndsToBootFat.c_str(),
						romToRamDisk != -1 ? ROMpath : "",
						"sd:/snemulds.cfg",
						romToRamDisk != -1 ? getFileSize(ROMpath) : 0,
						"sd:/_nds/nds-bootstrap/softResetParams.bin",
						patchOffsetCacheFilePath,
						getFileSize("sd:/snemulds.cfg"),
						romToRamDisk,
						romIsCompressed,
						argarray.size(),
						(const char **)&argarray[0],
						ms().gameLanguage,
						0,
						boostCpu,
						boostVram,
						ms().consoleModel, ms().soundFreq, false);
					} else {
						err = 1;
					}
				} else {
					err = runNdsFile (ndsToBoot, argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), !useNDSB, true, dsModeSwitch, boostCpu, boostVram, tscTgds, -1);	// Pass ROM to emulator as argument
				}
				const bool kept = err != 0 && startFailedKept(straightOn, err == 1 ? NavStartWhy::PartMissing : NavStartWhy::Failed, err);
				if (straightOn) unlaunchRomBoot("sd:/_nds/TWiLightMenu/dsimenu.srldr"); // as for a game
				homePaperEnd();
				homePageAheadBack();
				launchCardOver();
				gameOverviewLeft();

				if (kept) startFailedLeaves();
				char text[64];
				snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
				clearText();
				printLarge(false, 4, 4, text);
				if (err == 1 && useNDSB && !heldBy) {
					printLarge(false, 4, 20, ms().bootstrapFile ? STR_BOOTSTRAP_HB_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_HB_RELEASE_NOT_FOUND);
					printSmall(false, 4, 20 + calcLargeFontHeight(ms().bootstrapFile ? STR_BOOTSTRAP_HB_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_HB_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
				} else {
					printSmall(false, 4, 20, STR_PRESS_B_RETURN);
				}
				if (wasRefused(err)) launchRefusedSheet();
				updateText(false);
				fadeSpeed = true;
				if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
					whiteScreen = true;
					tex().clearTopScreen();
				}
				fadeType = true;
				NavDialogInput errorInput(NavArb::CtxDialog);
				unsigned errorAction = 0;
				do {
					errorAction = errorInput.take();
					checkSdEject();
					swiWaitForVBlank();
				} while (errorAction != NavArb::ActDialogCancel);
				fadeType = false;	// Fade to white
				for (int i = 0; i < 25; i++) {
					swiWaitForVBlank();
				}
				if (launchRefusedGoesBack(err)) { launchRefusedBackToMenu(); continue; }
				menuFromTheStart();
			}

			while (argarray.size() != 0) {
				free(argarray.at(0));
				argarray.erase(argarray.begin());
			}
		}
	}

	return 0;
}
