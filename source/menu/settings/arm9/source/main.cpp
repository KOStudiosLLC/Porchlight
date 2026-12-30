#include "common/homePageSettings.h"
#include <nds.h>
#include <nds/arm9/dldi.h>
#include "common/dldiInternal.h" // io_dldi_data (modern libnds dropped it)
#include <cstdio>
#include <fat.h>
#include <sys/stat.h>
#include <limits.h>
#include <variant>
#include <string.h>
#include <unistd.h>
#include <maxmod9.h>

#include "autoboot.h"

#include "graphics/graphics.h"

#include "graphics/fontHandler.h"

#include "common/nds_loader_arm9.h"
#include "common/inifile.h"
#include "common/lumaAutoboot.h"
#include "common/logging.h"
#include "common/fileCopy.h"
#include "common/bootstrappaths.h"
#include "common/bootstrapsettings.h"
#include "common/homeNotes.h"
#include "common/twlmenusettings.h"
#include "common/cardlaunch.h"
#include "common/flashcard.h"
#include "common/tonccpy.h"
#include "common/settingsInput.h"
#if MENU_POWER_TAP_REPLY
// HUD spec 4.8: the Settings app answers a POWER tap like the menu (one line
// "No game paused" + the wrong sound), never by leaving. The ARM7 side is
// settings/arm7/source/main.c (same shared powerTapReply.h, same channel).
#include <calico/nds/pxi.h>
#include "common/powerTapReply.h"
#include "common/lidSleep.h"
#include "common/settingsPowerTap.h"
#endif
#include "settingspage.h"
#include "updatesPage.h"
#include "settingsgui.h"
#include "pagePaper.h"
#include "themeGround.h"
#include "language.h"
#include "common/gbarunner2settings.h"
#include "twlFlashcard.h"

#include "soundeffect.h"
#include "common/systemdetails.h"
#include "myDSiMode.h"
#include "common/firmFile.h"
#include "settingsHud.h"   // the volume/brightness pill, same as the menu's (settingsHud.h)

#define DSI_SYSTEM_UI_DIRECTORY "/_nds/TWiLightMenu/dsimenu/themes/"
#define _3DS_SYSTEM_UI_DIRECTORY "/_nds/TWiLightMenu/3dsmenu/themes/"

#define AK_SYSTEM_UI_DIRECTORY "/_nds/TWiLightMenu/akmenu/themes/"
#define R4_SYSTEM_UI_DIRECTORY "/_nds/TWiLightMenu/r4menu/themes/"

#define COLOR_LUT_DIRECTORY "/_nds/colorLut/"
#define GBA_BORDER_DIRECTORY "/_nds/TWiLightMenu/gbaborders/"
#define UNLAUNCH_BG_DIRECTORY "/_nds/TWiLightMenu/unlaunch/backgrounds/"
#define FONT_DIRECTORY "/_nds/TWiLightMenu/extras/fonts/"

//bool widescreenEffects = false;

int currentTheme = 0;
bool currentMacroMode = false;
bool wasBacklightOff = false;
// static TWLSettings::TExploit previousDSiWareExploit = TWLSettings::EExploitNone;
static int previousSysRegion = 0;

std::vector<std::string> akThemeList;
std::vector<std::string> r4ThemeList;
std::vector<std::string> dsiThemeList;
std::vector<std::string> _3dsThemeList;
std::vector<std::string> colorLutList;
std::vector<std::string> gbaBorderList;
std::vector<std::string> unlaunchBgList;
std::vector<std::string> fontList;
std::vector<std::string> menuSrldrList;

std::string colorLutName;

bool fadeType = false; // false = out, true = in
bool fadeSleep = false; // the lid is shut: the page's fade goes to black whatever the theme

//bool soundfreqsettingChanged = false;
bool hiyaAutobootFound = false;
//static int flashcard;
/* Flashcard value
	0: DSTT/R4i Gold/R4i-SDHC/R4 SDHC Dual-Core/R4 SDHC Upgrade/SC DSONE
	1: R4DS (Original Non-SDHC version)/ M3 Simply
	2: R4iDSN/R4i Gold RTS/R4 Ultra
	3: Acekard 2(i)/Galaxy Eagle/M3DS Real
	4: Acekard RPG
	5: Ace 3DS+/Gateway Blue Card/R4iTT
	6: SuperCard DSTWO
*/

const char *hiyacfwinipath = "sd:/hiya/settings.ini";

std::string homebrewArg;
std::string bootstrapfilename;

int subscreenmode = 0;
int titleDisplayLength = 0;

int pressed = 0;
touchPosition touch;

using namespace std;

//---------------------------------------------------------------------------------
void stop(void)
{
	//---------------------------------------------------------------------------------
	while (1) {
		swiWaitForVBlank();
	}
}

char filePath[PATH_MAX];

//---------------------------------------------------------------------------------
void doPause(void)
{
	//---------------------------------------------------------------------------------
	printf("Press start...\n");
	while (1) {
		scanKeys();
		if (keysDown() & KEY_START)
			break;
	}
	scanKeys();
}

std::string ReplaceAll(std::string str, const std::string &from, const std::string &to)
{
	size_t start_pos = 0;
	while ((start_pos = str.find(from, start_pos)) != std::string::npos) {
		str.replace(start_pos, from.length(), to);
		start_pos += to.length(); // Handles case where 'to' is a substring of 'from'
	}
	return str;
}

bool extension(const std::string_view filename, const std::vector<std::string_view> extensions) {
	for (std::string_view extension : extensions) {
		// logPrint("Checking for %s extension in %s\n", extension.data(), filename.data());
		if ((strlen(filename.data()) > strlen(extension.data())) && (strcasecmp(filename.substr(filename.size() - extension.size()).data(), extension.data()) == 0)) {
			return true;
		}
	}

	return false;
}

void launchSystemSettings()
{
	fifoSendValue32(FIFO_USER_01, 1); // Fade out sound
	for (int i = 0; i < 25; i++)
		swiWaitForVBlank();
	snd().stopBgMusic();
	fifoSendValue32(FIFO_USER_01, 0); // Cancel sound fade out
	dsiLaunchSystemSettings();

	for (int i = 0; i < 15; i++)
		swiWaitForVBlank();
}

/*void applyTwlFirmSettings() {
	mkdir("sd:/luma/sysmodules", 0777);
	remove("sd:/luma/sysmodules/twlBg.cxi");
	if (ms().screenScaleSize == 1) {
		fcopy("sd:/_nds/TWiLightMenu/twlBg/screenScale_1.5.cxi", "sd:/luma/sysmodules/twlBg.cxi");
	}
}

void rebootTWLMenuPP()
{
	fifoSendValue32(FIFO_USER_01, 1); // Fade out sound
	for (int i = 0; i < 25; i++)
		swiWaitForVBlank();
	snd().stopBgMusic();
	memcpy((u32 *)0x02000300, autoboot_bin, 0x020);
	for (int i = 0; i < 10; i++)
		swiWaitForVBlank();
	fifoSendValue32(FIFO_USER_02, 1); // Reboot TWiLight Menu++ for TWL_FIRM changes to take effect
	for (int i = 0; i < 15; i++)
		swiWaitForVBlank();
}*/

extern void vBlankHandler();   // graphics.cpp
extern bool lcdSwapped;

void loadMainMenu()
{
	logPrint("Opening DS Classic Menu...\n");

	vector<char *> argarray;
	argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/mainmenu.srldr" : "fat:/_nds/TWiLightMenu/mainmenu.srldr"));

	runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	pagePaperStay(vBlankHandler);
	fadeType = true;	// Fade in from white
}

static bool leavesToSystem = false;
// The menu that opened this page is the program that comes next: it goes on with the colour this page leaves.
bool closesToMenu()
{
	return ms().theme != TWLSettings::EThemeWood && ms().theme != TWLSettings::EThemeR4 && ms().theme != TWLSettings::EThemeGBC
		&& !ms().macroMode && !lcdSwapped && !ms().showMainMenu && !leavesToSystem;
}

void loadROMselect()
{
	vector<char *> argarray;

	if (ms().theme == TWLSettings::EThemeWood) {
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/akmenu.srldr" : "fat:/_nds/TWiLightMenu/akmenu.srldr"));
	} else if (ms().theme == TWLSettings::EThemeR4 || ms().theme == TWLSettings::EThemeGBC) {
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/r4menu.srldr" : "fat:/_nds/TWiLightMenu/r4menu.srldr"));
	} else {
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
	}
	const bool tile = ms().theme != TWLSettings::EThemeWood && ms().theme != TWLSettings::EThemeR4 && ms().theme != TWLSettings::EThemeGBC;
	if (tile) pagePaperTile(true);
	runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	if (tile) pagePaperTile(false);
	pagePaperStay(vBlankHandler);
	fifoSendValue32(FIFO_USER_01, 0); // Cancel sound fade out
	fadeType = true;	// Fade in from white
}


void loadDSiThemeList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(DSI_SYSTEM_UI_DIRECTORY)) != NULL) {
		// print all the files and directories within directory
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			dsiThemeList.emplace_back(themeDir);
		}
		closedir(dir);
	}
}


void load3DSThemeList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(_3DS_SYSTEM_UI_DIRECTORY)) != NULL) {
		// print all the files and directories within directory
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			_3dsThemeList.emplace_back(themeDir);
		}
		closedir(dir);
	}
}


void loadAkThemeList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(AK_SYSTEM_UI_DIRECTORY)) != NULL) {
		// print all the files and directories within directory
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			akThemeList.emplace_back(themeDir);
		}
		closedir(dir);
	}
}

void loadR4ThemeList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(R4_SYSTEM_UI_DIRECTORY)) != NULL) {
		// print all the files and directories within directory 
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			r4ThemeList.emplace_back(themeDir);
		}
		closedir(dir);
	}
}

void loadUnlaunchBgList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(UNLAUNCH_BG_DIRECTORY)) != NULL) {
		// print all the files and directories within directory 
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			if (extension(themeDir, {".gif"})) {
				unlaunchBgList.emplace_back(themeDir);
			}
		}
		closedir(dir);
	}
}

void loadFontList()
{
	DIR *dir;
	struct dirent *ent;
	std::string fontDir;
	if ((dir = opendir(FONT_DIRECTORY)) != NULL) {
		// print all the files and directories within directory
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			fontDir = ent->d_name;
			if (fontDir == ".." || fontDir == "..." || fontDir == "." || fontDir.substr(0, 2) == "._") continue;

			fontList.emplace_back(fontDir);
		}
		closedir(dir);
	}
}

void loadGbaBorderList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(GBA_BORDER_DIRECTORY)) != NULL) {
		// print all the files and directories within directory 
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			if (extension(themeDir, {".png"})) {
				gbaBorderList.emplace_back(themeDir);
			}
		}
		closedir(dir);
	}
}

void loadColorLutList()
{
	DIR *dir;
	struct dirent *ent;
	std::string themeDir;
	if ((dir = opendir(COLOR_LUT_DIRECTORY)) != NULL) {
		// print all the files and directories within directory 
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			themeDir = ent->d_name;
			if (themeDir == ".." || themeDir == "..." || themeDir == "." || themeDir.substr(0, 2) == "._") continue;

			if (extension(themeDir, {".lut"})) {
				themeDir[themeDir.size() - strlen(".lut")] = 0; // Hide extension
				colorLutList.emplace_back(themeDir);
			}
		}
		closedir(dir);
	}
}

void loadMenuSrldrList (const char* dirPath) {
	DIR *dir;
	struct dirent *ent;
	std::string srldrDir;
	if ((dir = opendir(dirPath)) != NULL) {
		// print all the files and directories within directory 
		while ((ent = readdir(dir)) != NULL) {
			// Reallocation here, but prevents our vector from being filled with

			srldrDir = ent->d_name;
			if (srldrDir == ".." || srldrDir == "..." || srldrDir == "." || srldrDir.substr(0, 2) == "._") continue;

			if (extension(srldrDir, {"menu.srldr"})) {
				menuSrldrList.emplace_back(srldrDir);
			}
		}
		closedir(dir);
	}
}

#include "settings/settingsChoices.inc"

#include "settings/settingsKeyNames.inc"

// ==== C21 (2026-09-25): SELECT's screen swap decided as a tap ================
// The swap acts on SELECT's release, clean and within the tap rules - see
// universal/include/common/settingsInput.h (the menu's own arbiter, same table,
// CtxSettingsApp). The console's SELECT+volume brightness must not swap the
// screens: the ARM7 watches the backlight register 0x41 for the whole life of
// the app (settings-hud: every change is reported, not one per ask) and sends
// each change on FIFO_USER_04 with the new level (value-1) - a report seen
// while SELECT is held is the brightness event the tap rule needs, exactly
// what the menu's navInput.cpp uses. The ARM7's status word on FIFO_USER_03
// carries the volume level; a change is a volume event.
static SettingsInput::SelectTap selectTap;
static uint32_t tapFrame = 0;
static volatile bool brightnessReported = false;
static int lastVolumeLevel = -1;

static void brightnessReportHandler(u32 value, void *) {   // IRQ context
	(void)fifoGetValue32(FIFO_USER_04);                     // keep the queue empty
	if (value > 0) {
		brightnessReported = true;
		settingsHudBrightnessReport((int)value - 1);        // the pill's new level
	}
}

// What the console did since the last frame, as the arbiter's events. The
// volume level is SystemDetails's own (its volBatSdCallback already owns the
// FIFO_USER_03 handler here, exactly like sys().volumeStatus() in the menu).
static uint32_t settingsConsoleEvents(void) {
	uint32_t events = 0;
	if (brightnessReported) { brightnessReported = false; events |= NavArb::EBrightness; }
	const int level = sys().volumeStatus();
	if (level > 0 && level <= 31) {
		if (lastVolumeLevel >= 0 && level != lastVolumeLevel)
			events |= level > lastVolumeLevel ? NavArb::EVolUp : NavArb::EVolDown;
		lastVolumeLevel = level;
	}
	return events;
}

#if MENU_POWER_TAP_REPLY
// HUD spec 4.8: a POWER tap, once the Settings ARM7 has stopped it exiting
// and posted it (PxiChannel_User5, common/powerTapReply.h), is answered here
// like the menu answers it: one short line "No game paused" in the app's own
// text style - the same place and style as the hotkey setter's "Hotkey not
// set" headline - and the existing "wrong" sound. Rules (one notice per
// batch, ~2 s, lid shut ignored, next key clears) are
// SettingsPowerTap::Reply, host-tested frame by frame
// (tools/host-tests/settings_power_tap_test.cpp). The hold is never
// intercepted: the chip's shutdown handler is Calico's own, untouched.
static PowerTapArm9 s_powerTapMailbox;
static SettingsPowerTap::Reply s_powerTapReply;
static bool s_powerTapInstalled = false, s_powerTapShown = false;
static uint32_t s_powerTapFrame = 0;

static void powerTapPxiHandler(void *, u32 msg) {   // IRQ context: only store
	powerTapArm9Receive(&s_powerTapMailbox, msg);
}

// Once per frame of the main loop (one VBlank per pass), with this frame's
// held keys so the lid rule is checked on the same pad read as the sleep.
static void settingsPowerTapService(uint32_t held) {
	if (!s_powerTapInstalled) {
		// The ARM7 sends a count only when a tap changes it; the install
		// baseline (taken = 0) means nothing shown here was a stale count.
		pxiSetHandler((PxiChannel)POWER_TAP_PXI_CHANNEL, powerTapPxiHandler, nullptr);
		s_powerTapInstalled = true;
	}
	const bool started = s_powerTapReply.service(powerTapArm9Take(&s_powerTapMailbox),
	                                             (held & KEY_LID) != 0, ++s_powerTapFrame);
	if (started) {
		mmEffectEx(&snd().snd_wrong);
		clearText(false);
		if (ms().rtl())
			printLarge(false, 256 - 4, 0, "No game paused", Alignment::right);
		else
			printLarge(false, 4, 0, "No game paused");
		updateText(false);
	} else if (s_powerTapShown && !s_powerTapReply.showing()) {
		gui().draw();   // the line is gone: the page again, exactly as it was
	}
	s_powerTapShown = s_powerTapReply.showing();
}

// The next key, or a lid cycle: the line is not left hanging and a tap that
// arrived while Settings could not answer (lid shut, customSleep) is not
// answered late. The main loop's own gui().draw() puts the page back.
static void settingsPowerTapForget(void) {
	if (!s_powerTapInstalled) return;
	powerTapArm9Take(&s_powerTapMailbox);
	s_powerTapReply.clear();
	s_powerTapShown = false;
}
#endif

// C8 (2026-09-25): the in-game Home hotkey must not be a shortcut that already
// means something in a game. gameHotkeyClash() is the same predicate the menu's
// host test proves (test HK): the candidate contains, or sits inside, another
// live game shortcut. Returns the clashing row or -1; -2 = fewer than two
// buttons (the stylus is not a button).
#include "settings/settingsKeyClash.inc"

static u16 keyFrame() {
	scanKeys();
	const u16 held = keysHeld();
	swiWaitForVBlank();
	return held;
}
static void keyMusic() { if (!gui().isExited()) snd().playBgMusic(ms().settingsMusic); }
static void keySound(bool ok) {
	if (ok) mmEffectEx(currentTheme == 4 ? &snd().snd_saturn_select : &snd().snd_select);
	else mmEffectEx(&snd().snd_wrong);
}
#include "settings/settingsHotkeys.inc"

void begin_update(int opt)
{
	ms().saveSettings();
	gs().saveSettings();
	bs().saveSettings();

	snd().stopBgMusic();

	const int textLargeXpos = ms().rtl() ? 256 - 4 : 4;
	const int textLargeXpos2 = ms().rtl() ? 4 : 256 - 4;
	const int textSmallXpos = ms().rtl() ? 256 - 12 : 12;

	clearText();
	printSmall(true, 0, 128, STR_PLEASE_WAIT_TAKE_WHILE, Alignment::center);
	printLarge(false, textLargeXpos, 0, STR_NOW_UPDATING, ms().rtl() ? Alignment::right : Alignment::left);
	printLarge(false, textLargeXpos2, 0, "(1/3)", ms().rtl() ? Alignment::left : Alignment::right);
	printSmall(false, textSmallXpos, 29, STR_UPDATING_MISC_SRLDR, ms().rtl() ? Alignment::right : Alignment::left);
	updateText(false);
	updateText(true);

	logPrint("\n");
	if (opt == 1) {
		// Slot-1 microSD > Console SD
		if (access("fat:/_nds/TWiLightMenu/addons/", F_OK) == 0) {
			logPrint("Copying addons from fat to sd\n");
			mkdir("sd:/_nds/TWiLightMenu/addons/", 0777);
			fcopy("fat:/_nds/TWiLightMenu/addons/Virtual Console", "sd:/_nds/TWiLightMenu/addons/Virtual Console");
			fcopy("fat:/_nds/TWiLightMenu/addons/Multimedia", "sd:/_nds/TWiLightMenu/addons/Multimedia");
		}

		logPrint("Copying 3dssplash.srldr from fat to sd\n");
		fcopy("fat:/_nds/TWiLightMenu/3dssplash.srldr", "sd:/_nds/TWiLightMenu/3dssplash.srldr");
		logPrint("Copying imageview.srldr from fat to sd\n");
		fcopy("fat:/_nds/TWiLightMenu/imageview.srldr", "sd:/_nds/TWiLightMenu/imageview.srldr");
		logPrint("Copying main.srldr from fat to sd\n");
		fcopy("fat:/_nds/TWiLightMenu/main.srldr", "sd:/_nds/TWiLightMenu/main.srldr");
		logPrint("Copying manual.srldr from fat to sd\n");
		fcopy("fat:/_nds/TWiLightMenu/manual.srldr", "sd:/_nds/TWiLightMenu/manual.srldr");
		logPrint("Copying slot1launch.srldr from fat to sd\n");
		fcopy("fat:/_nds/TWiLightMenu/slot1launch.srldr", "sd:/_nds/TWiLightMenu/slot1launch.srldr");
		logPrint("Copying settings.srldr from fat to sd\n");
		fcopy("fat:/_nds/TWiLightMenu/settings.srldr", "sd:/_nds/TWiLightMenu/settings.srldr");
	} else {
		// Console SD > Slot-1 microSD
		if (access("sd:/_nds/TWiLightMenu/addons/", F_OK) == 0) {
			logPrint("Copying addons from sd to fat\n");
			mkdir("fat:/_nds/TWiLightMenu/addons/", 0777);
			fcopy("sd:/_nds/TWiLightMenu/addons/Virtual Console", "fat:/_nds/TWiLightMenu/addons/Virtual Console");
			fcopy("sd:/_nds/TWiLightMenu/addons/Multimedia", "fat:/_nds/TWiLightMenu/addons/Multimedia");
		}

		logPrint("Copying 3dssplash.srldr from sd to fat\n");
		fcopy("sd:/_nds/TWiLightMenu/3dssplash.srldr", "fat:/_nds/TWiLightMenu/3dssplash.srldr");
		logPrint("Copying imageview.srldr from sd to fat\n");
		fcopy("sd:/_nds/TWiLightMenu/imageview.srldr", "fat:/_nds/TWiLightMenu/imageview.srldr");
		logPrint("Copying main.srldr from sd to fat\n");
		fcopy("sd:/_nds/TWiLightMenu/main.srldr", "fat:/_nds/TWiLightMenu/main.srldr");
		logPrint("Copying manual.srldr from sd to fat\n");
		fcopy("sd:/_nds/TWiLightMenu/manual.srldr", "fat:/_nds/TWiLightMenu/manual.srldr");
		logPrint("Copying slot1launch.srldr from sd to fat\n");
		fcopy("sd:/_nds/TWiLightMenu/slot1launch.srldr", "fat:/_nds/TWiLightMenu/slot1launch.srldr");
		logPrint("Copying settings.srldr from sd to fat\n");
		fcopy("sd:/_nds/TWiLightMenu/settings.srldr", "fat:/_nds/TWiLightMenu/settings.srldr");
	}

	clearText(false);
	printLarge(false, textLargeXpos, 0, STR_NOW_UPDATING, ms().rtl() ? Alignment::right : Alignment::left);
	printLarge(false, textLargeXpos2, 0, "(2/3)", ms().rtl() ? Alignment::left : Alignment::right);
	printSmall(false, textSmallXpos, 29, STR_GETTING_MENU_SRLDR, ms().rtl() ? Alignment::right : Alignment::left);
	updateText(false);

	loadMenuSrldrList(opt==1 ? "fat:/_nds/TWiLightMenu/" : "sd:/_nds/TWiLightMenu/");

	clearText(false);
	printLarge(false, textLargeXpos, 0, STR_NOW_UPDATING, ms().rtl() ? Alignment::right : Alignment::left);
	printLarge(false, textLargeXpos2, 0, "(2/3)", ms().rtl() ? Alignment::left : Alignment::right);
	printSmall(false, textSmallXpos, 29, STR_UPDATING_MENU_SRLDR, ms().rtl() ? Alignment::right : Alignment::left);
	updateText(false);

	// Copy theme srldr files
	logPrint(opt==1 ? "Copying *menu.srldr from fat to sd\n" : "Copying *menu.srldr from sd to fat\n");
	char srldrPath[2][256];
	char menuUpdateLogText[256];
	for (int i = 0; i < (int)menuSrldrList.size(); i++) {
		sprintf(srldrPath[0], opt==1 ? "fat:/_nds/TWiLightMenu/%s" : "sd:/_nds/TWiLightMenu/%s", menuSrldrList[i].c_str());
		sprintf(srldrPath[1], opt==1 ? "sd:/_nds/TWiLightMenu/%s" : "fat:/_nds/TWiLightMenu/%s", menuSrldrList[i].c_str());
		sprintf(menuUpdateLogText, "Copying %s from %s to %s\n", menuSrldrList[i].c_str(), opt==1 ? "fat" : "sd", opt==1 ? "sd" : "fat");
		logPrint(menuUpdateLogText);
		fcopy(srldrPath[0], srldrPath[1]);
	}

	clearText(false);
	printLarge(false, textLargeXpos, 0, STR_NOW_UPDATING, ms().rtl() ? Alignment::right : Alignment::left);
	printLarge(false, textLargeXpos2, 0, "(3/3)", ms().rtl() ? Alignment::left : Alignment::right);
	printSmall(false, textSmallXpos, 29, STR_UPDATING_NDS_BOOTSTRAP, ms().rtl() ? Alignment::right : Alignment::left);
	updateText(false);

	if (opt == 1) {
		// Slot-1 microSD > Console SD
		logPrint("Copying nds-bootstrap release from fat to sd\n");
		fcopy("fat:/_nds/nds-bootstrap-release.nds", "sd:/_nds/nds-bootstrap-release.nds");
		fcopy("fat:/_nds/release-bootstrap.ver", "sd:/_nds/release-bootstrap.ver");
		logPrint("Copying nds-bootstrap nightly from fat to sd\n");
		fcopy("fat:/_nds/nds-bootstrap-nightly.nds", "sd:/_nds/nds-bootstrap-nightly.nds");
		fcopy("fat:/_nds/nightly-bootstrap.ver", "sd:/_nds/nightly-bootstrap.ver");
	} else {
		// Console SD > Slot-1 microSD
		logPrint("Copying nds-bootstrap release from sd to fat\n");
		fcopy("sd:/_nds/nds-bootstrap-release.nds", "fat:/_nds/nds-bootstrap-release.nds");
		fcopy("sd:/_nds/release-bootstrap.ver", "fat:/_nds/release-bootstrap.ver");
		logPrint("Copying nds-bootstrap nightly from sd to fat\n");
		fcopy("sd:/_nds/nds-bootstrap-nightly.nds", "fat:/_nds/nds-bootstrap-nightly.nds");
		fcopy("sd:/_nds/nightly-bootstrap.ver", "fat:/_nds/nightly-bootstrap.ver");
	}

	clearText();
	printLarge(false, textLargeXpos, 0, STR_DONE, ms().rtl() ? Alignment::right : Alignment::left);
	updateText(false);
	updateText(true);

	for (int i = 0; i < 60*2; i++)
		swiWaitForVBlank();

	fadeType = false;
	for (int i = 0; i < 25; i++)
		swiWaitForVBlank();
	
	runNdsFile("/_nds/TWiLightMenu/settings.srldr", 0, NULL, sys().isRunFromSD(), true, false, false, true, true, false, -1);
	stop();
}

void opt_update()
{
	int cursorPosition = 0;
	bool refreshText = true;
	while (1) {
		if (refreshText) {
			clearText();
			if (ms().rtl()) {
				printLarge(false, 256 - 4, 0, STR_HOW_WANT_UPDATE, Alignment::right);
				printSmall(false, 256 - 12, 29, ms().showMicroSd ? STR_CONSOLE_MICRO_SLOT1_MICRO : STR_CONSOLE_SD_SLOT1_MICRO, Alignment::right, (cursorPosition == 0 && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
				printSmall(false, 256 - 12, 43, ms().showMicroSd ? STR_SLOT1_MICRO_CONSOLE_MICRO : STR_SLOT1_MICRO_CONSOLE_SD, Alignment::right, (cursorPosition == 1 && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
				if (currentTheme == 4) {
					printSmall(false, 256 - 4, 29+(14*cursorPosition), "<", Alignment::right);
				}
			} else {
				printLarge(false, 4, 0, STR_HOW_WANT_UPDATE);
				printSmall(false, 12, 29, ms().showMicroSd ? STR_CONSOLE_MICRO_SLOT1_MICRO : STR_CONSOLE_SD_SLOT1_MICRO, Alignment::left, (cursorPosition == 0 && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
				printSmall(false, 12, 43, ms().showMicroSd ? STR_SLOT1_MICRO_CONSOLE_MICRO : STR_SLOT1_MICRO_CONSOLE_SD, Alignment::left, (cursorPosition == 1 && currentTheme != 4) ? FontPalette::user : FontPalette::regular);
				if (currentTheme == 4) {
					printSmall(false, 4, 29+(14*cursorPosition), ">", Alignment::left);
				}
			}
			updateText(false);
			updateText(true);
			refreshText = false;
		}

		if (!gui().isExited()) {
			snd().playBgMusic(ms().settingsMusic);
		}

		do
		{
			scanKeys();
			pressed = keysDownRepeat();
			touchRead(&touch);
			swiWaitForVBlank();
		} while (!pressed);

		if (pressed & KEY_UP) {
			mmEffectEx(currentTheme==4 ? &snd().snd_saturn_select : &snd().snd_select);
			cursorPosition--;
			if (cursorPosition < 0) cursorPosition = 1;
			refreshText = true;
		} else if (pressed & KEY_DOWN) {
			mmEffectEx(currentTheme==4 ? &snd().snd_saturn_select : &snd().snd_select);
			cursorPosition++;
			if (cursorPosition > 1) cursorPosition = 0;
			refreshText = true;
		} else if (pressed & KEY_A) {
			mmEffectEx(currentTheme==4 ? &snd().snd_saturn_launch : &snd().snd_launch);
			begin_update(cursorPosition);
			break;
		} else if (pressed & KEY_B) {
			mmEffectEx(currentTheme==4 ? &snd().snd_saturn_back : &snd().snd_back);
			break;
		}
	}
	clearText();
}

// Luma's own file is changed in place: its comments and its length stay. False: no such file, or not both lines in it.
void opt_set_luma_autoboot()
{
	// Commented code is disabled due to saving Luma's .ini file clearing comments, causing the settings to reset
	/* std::string currentString = "";

	CIniFile lumaConfig("sd:/luma/config.ini");
	currentString = lumaConfig.GetString("boot", "autoboot_mode", "0"); // Work around a bug
	lumaConfig.SetString("boot", "autoboot_mode", "2");
	lumaConfig.SetString("autoboot", "autoboot_dsi_titleid", "0003000453524c41");
	lumaConfig.SaveIniFile("sd:/luma/config.ini"); */

	if (!lumaAutobootDsi("sd:/luma/config.ini")) return;

	clearText(false);
	if (ms().rtl()) {
		printLarge(false, 256 - 4, 0, STR_DONE, Alignment::right);
		printSmall(false, 256 - 12, 29, STR_LUMA_AUTOBOOT_REVERT, Alignment::right);
	} else {
		printLarge(false, 4, 0, STR_DONE);
		printSmall(false, 12, 29, STR_LUMA_AUTOBOOT_REVERT);
	}

	printSmall(false, 0, 173, STR_OK, Alignment::center);
	updateText(false);

	while (1) {
		if (!gui().isExited()) {
			snd().playBgMusic(ms().settingsMusic);
		}

		do
		{
			scanKeys();
			pressed = keysDownRepeat();
			touchRead(&touch);
			swiWaitForVBlank();
		} while (!pressed);

		if ((pressed & KEY_A) || (pressed & KEY_TOUCH && touch.py >= 170)) {
			mmEffectEx(currentTheme==4 ? &snd().snd_saturn_launch : &snd().snd_launch);
			break;
		} else if (pressed & KEY_B) {
			mmEffectEx(currentTheme==4 ? &snd().snd_saturn_back : &snd().snd_back);
			break;
		}
	}
	clearText();
}

//bool twlFirmChanged = false;

void defaultExitHandler()
{
	/*if (twlFirmChanged) {
		applyTwlFirmSettings();
		rebootTWLMenuPP();
	}*/

	char currentSettingPath[40];
	sprintf(currentSettingPath, "%s:/_nds/colorLut/currentSetting.txt", (sys().isRunFromSD() ? "sd" : "fat"));

	if (colorLutName != "Default") {
		// For homebrew to use the current LUT
		char colorTablePath[256];
		snprintf(colorTablePath, sizeof(colorTablePath), "%s:/_nds/colorLut/%s.lut", (sys().isRunFromSD() ? "sd" : "fat"), colorLutName.c_str());

		if (getFileSize(colorTablePath) == 0x10000) {
			FILE* file = fopen(currentSettingPath, "wb");
			if (file) {
				fwrite(colorLutName.c_str(), 1, colorLutName.size(), file);
				firmFile(file, currentSettingPath);
				fclose(file);
			}
		} else if (access(currentSettingPath, F_OK) == 0) {
			remove(currentSettingPath);
		}
	} else if (access(currentSettingPath, F_OK) == 0) {
		remove(currentSettingPath);
	}

	if (isDSiMode() && sdFound() && !flashcardFound() && !sys().arm7SCFGLocked() && ms().limitedMode > 0) {
		*(u32*)0x02FFFD0C = ms().limitedMode == 2 ? 0x4E44544C : ms().limitedMode == 3 ? 0x6D44544C : 0x4D44544C;
		*(u32*)0x020007F0 = 0x4D44544C;
	}

	/* if (isDSiMode() && sdFound() && ms().consoleModel >= 2 && sys().arm7SCFGLocked() &&
	   (previousDSiWareExploit != ms().dsiWareExploit || previousSysRegion != ms().sysRegion)) {
		u32 currentSrBackendId[2] = {0};
		u8 sysValue = 0;

		switch (ms().dsiWareExploit) {
			case TWLSettings::EExploitSudokuhax:
				currentSrBackendId[0] = 0x4B344441;		// SUDOKU
				break;
			case TWLSettings::EExploit4Swordshax:
				currentSrBackendId[0] = 0x4B513941;		// Legend of Zelda: Four Swords
				break;
			case TWLSettings::EExploitFieldrunnerhax:
				currentSrBackendId[0] = 0x4B464441;		// Fieldrunners
				break;
			case TWLSettings::EExploitGrtpwn:
				currentSrBackendId[0] = 0x4B475241;		// Guitar Rock Tour
				break;
			case TWLSettings::EExploitUgopwn:
				currentSrBackendId[0] = 0x4B475541;		// Flipnote Studio
				break;
			case TWLSettings::EExploitUnopwn:
				currentSrBackendId[0] = 0x4B554E41;		// UNO
				break;
			case TWLSettings::EExploitMemoryPit:
				currentSrBackendId[0] = 0x484E4941;		// Nintendo DSi Camera
				break;
			case TWLSettings::EExploitNone:
				break;
		}
		switch (ms().sysRegion) {
			case TWLSettings::ERegionJapan:
				sysValue = 0x4A;		// JPN
				break;
			case TWLSettings::ERegionUSA:
				sysValue = 0x45;		// USA
				break;
			case TWLSettings::ERegionEurope:
				sysValue = (ms().dsiWareExploit==TWLSettings::EExploitMemoryPit ? 0x50 : 0x56);		// EUR
				break;
			case TWLSettings::ERegionAustralia:
				sysValue = (ms().dsiWareExploit==TWLSettings::EExploitMemoryPit ? 0x55 : 0x56);		// AUS
				break;
			case TWLSettings::ERegionChina:
				sysValue = 0x43;		// CHN
				break;
			case TWLSettings::ERegionKorea:
				sysValue = 0x4B;		// KOR
				break;
			case TWLSettings::ERegionDefault:
				break;
		}
		tonccpy(&currentSrBackendId, &sysValue, 1);
		currentSrBackendId[1] = (ms().dsiWareExploit==TWLSettings::EExploitMemoryPit ? 0x00030005 : 0x00030004);

		if (ms().dsiWareExploit != TWLSettings::EExploitNone) {
			FILE* file = fopen("sd:/_nds/nds-bootstrap/srBackendId.bin", "wb");
			if (file) {
				fwrite(currentSrBackendId, sizeof(u32), 2, file);
			}
			fclose(file);
		} else {
			remove("sd:/_nds/nds-bootstrap/srBackendId.bin");
		}
	} */

	flashcardInit();
	if (!isDSiMode()) {
		chdir("fat:/");
	}
	if (ms().macroMode) {
		powerOff(PM_BACKLIGHT_TOP);
	} else if(!wasBacklightOff) {
		powerOn(PM_BACKLIGHT_TOP);
	}
	if (ms().showMainMenu) {
		loadMainMenu();
	}
	loadROMselect();
}

void opt_reboot_system_menu()
{
	leavesToSystem = true;
	gui().onExit(launchSystemSettings).saveAndExit(currentTheme);
	if (!gui().isExited()) {   // the changes could not be saved, and one stayed
		leavesToSystem = false;
		gui().onExit(defaultExitHandler);
	}
}

void opt_hiya_autoboot_toggle(bool prev, bool next)
{
	if (!next) {
		if (remove("sd:/hiya/autoboot.bin") == 0)
			hiyaAutobootFound = false;
	} else {
		FILE *ResetData = fopen("sd:/hiya/autoboot.bin", "wb");
		if (!ResetData) return;   // a card that refuses the write
		fwrite(autoboot_bin, 1, autoboot_bin_len, ResetData);
		firmFile(ResetData, "sd:/hiya/autoboot.bin");
		fclose(ResetData);
		CIniFile hiyacfwini(hiyacfwinipath);
		hiyacfwini.SetInt("HIYA-CFW", "TITLE_AUTOBOOT", 1);
		hiyacfwini.SaveIniFile(hiyacfwinipath);
	}
}

// The screens as "Bottom screen only" has them now, not only from the next start of a page on.
void opt_macro_try(void)
{
	currentMacroMode = ms().macroMode;
	if (currentMacroMode) {
		powerOff(PM_BACKLIGHT_TOP);
	} else if (!wasBacklightOff) {
		powerOn(PM_BACKLIGHT_TOP);
	}
}

void opt_wifiLed_toggle(bool prev, bool next)
{
	*(u8*)(0x02FFFD00) = (next ? 0x13 : 0x12);		// On/Off
}

void opt_powerLed_toggle(bool prev, bool next)
{
	*(u8*)(0x02FFFD02) = (next ? 0xFF : 0x00);
}

/*void opt_twlFirm_changed(int prev, int next)
{
	twlFirmChanged = true;
}*/

inline bool between_incl(int x, int a, int b)
{
	return (a <= x && x >= b);
}

// The backlights, through the power chip: the menu build stopped asking for the
// DSi backlight bits to be cleared on a shut lid (b654bb30b, 2026-09-23) - on the
// DSi clearing them left the panel blank WHITE and lit (the test DSi). The Settings app has
// the same pattern: its powerOff/powerOn(PM_BACKLIGHT_*) write only this CPU's
// POWCNT on this runtime and never reached the DSi backlight, so a shut console
// showed a lit white page. It keeps the backlights alone too: a shut lid is the
// faded black page (the fade at the top of customSleep), as the owner confirmed is
// right for the menu.
// The first choice of what comes at power-on (no line of Porchlight's on the card yet): with the DSi logo its auto-skip goes on
// too, or the start would stand at "Touch the Touch Screen". Logo off again: as it was. From the player's own answer to that
// line on, and on a card where the choice was made before, it is never touched.
#include "settings/settingsIntro.inc"

static void lidBacklights(bool on) {
	(void)on;
}

// The lid. Closing it holds the settings page exactly as it is; opening it goes on
// from there.
//  - the sound eases out (the FIFO fade-out) and eases back in from where it held;
//  - the page is black while it is shut, whatever the theme (fadeSleep): the
//    non-saturn themes would otherwise fade to white, and with the backlights on a
//    shut console showed a lit white page (the menu's test DSi report, 2026-09-23,
//    fdd8f4aaa);
//  - the backlights are left alone (lidBacklights: on the DSi, clearing them lit
//    the panel white);
//  - a fade out in progress when the lid closed carries on from its level;
//    anything else is republished at full brightness on the next VBlank, before the
//    sound, so the page restores cleanly with no flash.
void customSleep() {
	extern int screenBrightness;
	fifoSendValue32(FIFO_USER_01, 1); // Fade out sound
	// What the screen was doing: a fade out (the page going dark) carries on from
	// here on waking; a lit page is republished. Captured before the fade is driven.
	const bool fadingOut = !fadeType;
	const int brightnessBak = screenBrightness;
	fadeSleep = true;
	fadeType = false;
	while (!screenFadedOut()) {
		swiWaitForVBlank();
	}
	mmPause();
	lidBacklights(false);   // black: leave the backlights alone (the DSi's panel is not those bits)
	LidSleep slept = {};
	const bool stops = isDSiMode() && sdFound();   // the console itself, as soon as it may (common/lidSleep.h); until then awake on black
	irqDisable(IRQ_VBLANK & IRQ_VCOUNT);
	while (keysHeld() & KEY_LID) {
		if (stops && lidSleepTry(ms().lidSleep, &slept)) {
			scanKeys();   // a button held as it opens is no press
			break;
		}
		scanKeys();
		swiWaitForVBlank();
	}
	irqEnable(IRQ_VBLANK & IRQ_VCOUNT);
	fadeSleep = false;
	if (fadingOut) {
		// The lid shut during a fade out: carry on with it from the level it had.
		screenBrightness = brightnessBak;
		fadeType = false;
		swiWaitForVBlank();
	} else {
		// The composed page survived sleep. Publish full brightness on the next
		// VBlank, before the sound. ClearBrightness also sets fadeType, so the ISR
		// cannot fade the page back out again.
		ClearBrightness();
	}
	lidBacklights(true);
	if (slept.slept) {
		swiWaitForVBlank();   // the lit page is on the screens before their light is
		lidSleepLights();
		lidSleepNote(&slept);
	}
	mmResume();
	fifoSendValue32(FIFO_USER_01, 2); // Fade in sound
}

//---------------------------------------------------------------------------------
// The menu's own file may not have them yet (homeNotes.h): Settings can come straight after Home.
uint32_t homeNotesOverSettings(uint32_t seen, std::string (&folder)[2], int &preview, int &sfx) {
	return HomeNotes::overSettings(seen, folder, preview, sfx);
}

static bool settingsLimitedAlready() { return *(u32*)0x020007F0 == 0x4D44544C; }
static bool settingsScfgLocked() { return sys().arm7SCFGLocked(); }
static bool settingsFullWram() { return sys().dsiWramAccess() && !sys().dsiWramMirrored(); }
static bool settingsGbaSlot() { return io_dldi_data->disc.features & FEATURE_SLOT_GBA; }

int settingsMode(void)
{
//---------------------------------------------------------------------------------
	if (sys().isRunFromSD()) HomePageSettings::begin();
	ms().loadSettings();
	gs().loadSettings();
	bs().loadSettings();
	logInit();
	loadAkThemeList();
	loadR4ThemeList();
	load3DSThemeList();
	loadDSiThemeList();
	loadColorLutList();
	if (sys().isRegularDS()) {
		loadGbaBorderList();
	}
	if (dsiFeatures() && ms().consoleModel == 0) {
		loadUnlaunchBgList();
	}
	loadFontList();
	swiWaitForVBlank();

	snd().init();
	keysSetRepeat(25, 5);
	
	wasBacklightOff = sys().isRegularDS() && (REG_POWERCNT & 0xC) == 0;

	bool widescreenFound = false;
	bool lumaFound = false;
	if (sdFound() && ms().consoleModel >= 2 && (!isDSiMode() || !sys().arm7SCFGLocked())) {
		lumaFound = (access("sd:/luma/config.ini", F_OK) == 0);

		CIniFile lumaConfig("sd:/luma/config.ini");
		widescreenFound = ((access("sd:/_nds/TWiLightMenu/TwlBg/Widescreen.cxi", F_OK) == 0) && (lumaConfig.GetInt("boot", "enable_external_firm_and_modules", 0) == true));
		logPrint(widescreenFound ? "Widescreen found\n" : "Widescreen not found\n");
	}

	const bool gbaR3Found = (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/emulators/GBARunner3.nds" : "fat:/_nds/TWiLightMenu/emulators/GBARunner3.nds", F_OK) == 0);

	const bool extraUIMusicInstalled = (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/addons/Extra UI Music" : "fat:/_nds/TWiLightMenu/addons/Extra UI Music", F_OK) == 0);
	const bool emulatorsInstalled = (access(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/addons/Virtual Console" : "fat:/_nds/TWiLightMenu/addons/Virtual Console", F_OK) == 0);

	const bool sharedFound = (access("sd:/shared1", F_OK) == 0);

	//widescreenEffects = (ms().wideScreen && widescreenFound);

	sysSetCartOwner(BUS_OWNER_ARM9); // Allow arm9 to access GBA ROM

	graphicsInit();
	fontInit();
	langInit();

	srand(time(NULL));

	if (sdFound() && ms().consoleModel < 2) {
		hiyaAutobootFound = (access("sd:/hiya/autoboot.bin", F_OK) == 0);
		logPrint(hiyaAutobootFound ? "hiya autoboot file found\n" : "hiya autoboot file not found\n");
	}

	currentTheme = ms().theme;
	currentMacroMode = ms().macroMode;
	// previousDSiWareExploit = ms().dsiWareExploit;
	previousSysRegion = ms().sysRegion;

//#pragma endregion

	// consoleDemoInit();
#include "settings/settingsRows.inc"

	gui()
		.onExit(defaultExitHandler)
		// Prep and show the first page.
		.show();
	fadeType = true;
	//	stop();
	// C21: take the pad through the tap. The FIFO_USER_03 handler is
	// SystemDetails's own (it already tracks the ARM7's status word); only the
	// backlight report needs registering. The loop is one VBlank per pass.
	fifoSetValue32Handler(FIFO_USER_04, brightnessReportHandler, nullptr);
	// The HUD pill (settingsHud.h): the level lane on the menu's own core, art
	// and place, drawn on this app's top screen.
	settingsHudInit();
	selectTap.begin(keysHeld(), ++tapFrame);
	themeGroundBegin();
	while (1) {
		if (!gui().isExited()) {
			snd().playBgMusic(ms().settingsMusic);
		}

		gui().draw();
		do
		{
			if (currentMacroMode) {
				titleDisplayLength++;
				if (titleDisplayLength >= 60*8) titleDisplayLength = 0;
				if (titleDisplayLength == 60*4 || titleDisplayLength == 0) gui().draw();
			}
			scanKeys();
			pressed = keysDownRepeat();
			const uint32_t heldNow = keysHeld();
			if ((pressed & KEY_LID) && ms().sleepMode) {
				settingsHudLidShut();   // HUD spec 4.6: nothing new enters; the cut lands at black
				customSleep();
				// A lid is a context change: a SELECT held across it is abandoned.
				selectTap.begin(keysHeld(), ++tapFrame);
#if MENU_POWER_TAP_REPLY
				// ...and so is a POWER tap that arrived while the lid was
				// shut: HUD spec 4.8 ignores it, it must not pop late.
				settingsPowerTapForget();
#endif
				settingsHudLidWake();   // the page is lit again; changes made shut show nothing
			}
			touchRead(&touch);
			swiWaitForVBlank();
			themeGroundStep();
			// C21: SELECT's screen swap as a tap - release, clean (no volume or
			// brightness event went by while it was held), within the limit.
			// Step first so a brightness report arriving this frame is seen
			// before the tap decides, like the menu's VBlank service.
			if (selectTap.step(heldNow, settingsConsoleEvents(), ++tapFrame)
			    && currentMacroMode && !gui().asksToKeep()) {
				gui().swapScreens();
			}
			// The pill: take this frame's volume level and brightness reports
			// and have the next VBlank's picture ready (settingsHud.h).
			settingsHudService();
#if MENU_POWER_TAP_REPLY
			// HUD spec 4.8: answer a POWER tap the ARM7 posted (heldNow is
			// this frame's pad read, so the lid rule sees the same state the
			// sleep above does).
			settingsPowerTapService(heldNow);
#endif
			if (gui().keepTick()) gui().draw();
		} while (!pressed);
#if MENU_POWER_TAP_REPLY
		if (pressed) settingsPowerTapForget();   // the next key clears the line
#endif

		gui().processInputs(pressed, touch);
	}

	return 0;
}
