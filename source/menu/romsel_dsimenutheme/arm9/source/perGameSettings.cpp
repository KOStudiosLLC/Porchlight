// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/dldiInternal.h"
#include "perGameSettings.h"
#include <vector>
#include <algorithm>
#include <unistd.h>
#include <string>
#include <sstream>
#include <stdio.h>
#include <dirent.h>
#include "common/homeGuestFixed.h"
#include <nds.h>
#include <nds/arm9/dldi.h>
#include <maxmod9.h>
#include <gl2d.h>

#include "date.h"

#include "ndsheaderbanner.h"
#include "iconTitle.h"
#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "graphics/ThemeTextures.h"
#include "common/tonccpy.h"
#include "fileBrowse.h"
#include "language.h"
#include "sound.h"
#include "SwitchState.h"
#include "cheat.h"
#include "errorScreen.h"
#include "gbaswitch.h"

#include "common/inifile.h"
#include "common/flashcard.h"
#include "common/nds_loader_arm9.h"
#include "common/twlmenusettings.h"
#include "common/bootstrapsettings.h"
#include "common/systemdetails.h"
#include "defaultSettings.h"
#include "myDSiMode.h"

#include "colorLutBlacklist.h"
#include "twlClockExcludeMap.h"
#include "dmaExcludeMap.h"
#include "asyncReadExcludeMap.h"
#include "navInput.h"
#include "navDialogInput.h"
#include "coldPages.h"
#include "argvFile.h"
#include "common/homeSettingsStore.h"
#include "homeGuest/menuHome.h"
#include "home_then.h"
#include "common/homeGuestFixed.h"

// Today's page. In Home it is there only for the themes the pages of wide tiles do not know, and takes their place in memory (coldTiles.cpp).
#ifdef COLD_TILES
#define TODAYS_PAGE COLD_PAGE_CODE(today)
#else
#define TODAYS_PAGE COLD_PAGE_CODE(pgs)
#endif
#define SCREEN_COLS 32
#define ENTRIES_PER_SCREEN 15
#define ENTRIES_START_ROW 3
#define ENTRY_PAGE_LENGTH 10


extern bool useTwlCfg;

extern int currentBg;
extern bool displayGameIcons;

std::string SDKnumbertext;

extern bool fadeType;
extern bool widescreenFound;
extern bool showdialogbox;
extern bool dboxStopped;
extern bool dbox_showIcon;

bool perGameSettingsChanged = false;
unsigned char perGameSettingsAsked = 0;

int perGameSettings_cursorPosition = 0;
bool perGameSettings_directBoot = false;	// Homebrew only
int perGameSettings_dsiMode = -1;
int perGameSettings_dsPhatColors = -1;
int perGameSettings_language = -2;
int perGameSettings_region = -2;
int perGameSettings_saveNo = 0;
int perGameSettings_ramDiskNo = -1;
int perGameSettings_boostCpu = -1;
int perGameSettings_boostVram = -1;
int perGameSettings_cardReadDMA = -1;
int perGameSettings_asyncCardRead = -1;
int perGameSettings_bootstrapFile = -1;
int perGameSettings_wideScreen = -1;
int perGameSettings_dsiwareBooter = -1;
int perGameSettings_useBootstrap = -1;
int perGameSettings_fcGameLoader = -1;
int perGameSettings_fcGameLoaderCheat = -1;
int perGameSettings_saveRelocation = -1;
int perGameSettings_remappedKeys[12] = {0};

std::string setAsInternetBrowser = "";
std::string setAsDonorRom = "";

extern int file_count;
extern void updateBoxArt(void);

char pergamefilepath[256];

extern void RemoveTrailingSlashes(std::string &path);

extern std::string dirContName;

extern mm_sound_effect snd_launch;
extern mm_sound_effect snd_select;
extern mm_sound_effect snd_stop;
extern mm_sound_effect snd_wrong;
extern mm_sound_effect snd_back;
extern mm_sound_effect snd_switch;

extern void bgOperations(bool waitFrame);

char fileCounter[8];
char gameTIDText[16];
char saveNoDisplay[8];

static int firstPerGameOpShown = 0;
static int perGameOps = -1;
static int perGameOp[19] = {-1};

bool blacklisted_colorLut = false;
bool blacklisted_boostCpu = false;
bool blacklisted_cardReadDma = false;
bool blacklisted_asyncCardRead = false;

bool extension(const std::string_view filename, const std::vector<std::string_view> extensions);

// WHAT THE ROWS ASK OF THE CONSOLE. Home finds it as the paused game left it: in DS mode perhaps, the second processor's registers shut,
// the colour memory out of reach. Its rows must be the menu's, so it takes what the menu noted at a start (main.cpp, noteConsole). Read once:
// it stays the same console. Nothing noted, or not to be read: the answers without either, as on a console that has neither.
static bool onDSi() { return HG_GUEST_VALUE(isDSiMode(), true); }
#ifdef HOME_GUEST
static int consoleNoted() {
	static int noted = -1;
	if (noted < 0) {
		for (const char *file : {BOOTSTRAP_INI, HOMEBREW_INI}) {   // the second: nothing but homebrew was started so far
			CIniFile ini(file);
			if (ini.Unread()) return 2;
			noted = (ini.GetInt("NDS-BOOTSTRAP", "COLOUR_MEMORY", 0) ? 1 : 0) | (ini.GetInt("NDS-BOOTSTRAP", "SCFG_LOCKED", 1) ? 2 : 0);
			if (ini.HasItem("NDS-BOOTSTRAP", "SCFG_LOCKED")) break;
		}
	}
	return noted;
}
static bool colourMemory() { return consoleNoted() & 1; }
static bool registersShut() { return consoleNoted() & 2; }
#else
static bool colourMemory() { return sys().dsiWramAccess() && !sys().dsiWramMirrored(); }
static bool registersShut() { return sys().arm7SCFGLocked(); }
#endif

void loadPerGameSettings (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	homeSettingsAnew();
	CIniFile pergameini( pergamefilepath );
	if (pergameini.Unread()) homeSettingsUnread();   // what follows are the defaults: the options page offers to read again, and does not save them
	perGameSettings_directBoot = pergameini.GetInt("GAMESETTINGS", "DIRECT_BOOT", (isModernHomebrew[CURPOS] || ms().secondaryDevice));	// Homebrew only
	if (isHomebrew[CURPOS]) {
		perGameSettings_dsiMode = pergameini.GetInt("GAMESETTINGS", "DSI_MODE", (isModernHomebrew[CURPOS] ? true : false));
	} else {
		perGameSettings_dsiMode = pergameini.GetInt("GAMESETTINGS", "DSI_MODE", -1);
	}
	perGameSettings_dsPhatColors = pergameini.GetInt("GAMESETTINGS", "PHAT_COLORS", -1);
	perGameSettings_language = pergameini.GetInt("GAMESETTINGS", "LANGUAGE", -2);
	perGameSettings_region = pergameini.GetInt("GAMESETTINGS", "REGION", -2);
	if (perGameSettings_region < -2 || (!dsiFeatures() && perGameSettings_region == -1)) perGameSettings_region = -2;
	perGameSettings_saveNo = pergameini.GetInt("GAMESETTINGS", "SAVE_NUMBER", 0);
	perGameSettings_ramDiskNo = pergameini.GetInt("GAMESETTINGS", "RAM_DISK", -1);
	perGameSettings_boostCpu = pergameini.GetInt("GAMESETTINGS", "BOOST_CPU", -1);
	perGameSettings_boostVram = pergameini.GetInt("GAMESETTINGS", "BOOST_VRAM", -1);
	perGameSettings_cardReadDMA = pergameini.GetInt("GAMESETTINGS", "CARD_READ_DMA", -1);
	perGameSettings_asyncCardRead = pergameini.GetInt("GAMESETTINGS", "ASYNC_CARD_READ", -1);
	perGameSettings_bootstrapFile = pergameini.GetInt("GAMESETTINGS", "BOOTSTRAP_FILE", -1);
	perGameSettings_wideScreen = pergameini.GetInt("GAMESETTINGS", "WIDESCREEN", -1);
	perGameSettings_dsiwareBooter = pergameini.GetInt("GAMESETTINGS", "DSIWARE_BOOTER", -1);
	perGameSettings_useBootstrap = pergameini.GetInt("GAMESETTINGS", "USE_BOOTSTRAP", -1);
	perGameSettings_fcGameLoader = pergameini.GetInt("GAMESETTINGS", "FC_GAME_LOADER", -1);
	perGameSettings_fcGameLoaderCheat = perGameSettings_fcGameLoader;
	perGameSettings_saveRelocation = pergameini.GetInt("GAMESETTINGS", "SAVE_RELOCATION", -1);

	perGameSettings_remappedKeys[0] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_A", 0);
	perGameSettings_remappedKeys[1] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_B", 1);
	perGameSettings_remappedKeys[2] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_SELECT", 2);
	perGameSettings_remappedKeys[3] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_START", 3);
	perGameSettings_remappedKeys[4] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_RIGHT", 4);
	perGameSettings_remappedKeys[5] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_LEFT", 5);
	perGameSettings_remappedKeys[6] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_UP", 6);
	perGameSettings_remappedKeys[7] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_DOWN", 7);
	perGameSettings_remappedKeys[8] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_R", 8);
	perGameSettings_remappedKeys[9] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_L", 9);
	perGameSettings_remappedKeys[10] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_X", 10);
	perGameSettings_remappedKeys[11] = pergameini.GetInt("GAMESETTINGS", "REMAPPED_KEY_Y", 11);

	// Check if blacklisted
	blacklisted_colorLut = false;
	if (colourMemory()) {
		for (unsigned int i = 0; i < sizeof(colorLutBlacklist)/sizeof(colorLutBlacklist[0]); i++) {
			if (memcmp(gameTid[CURPOS], colorLutBlacklist[i], 3) == 0) {
				// Found match
				blacklisted_colorLut = true;
			}
		}
	}

	blacklisted_boostCpu = false;
	blacklisted_cardReadDma = false;
	blacklisted_asyncCardRead = false;
	if (!ms().ignoreBlacklists) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(twlClockExcludeList)/sizeof(twlClockExcludeList[0]); i++) {
			if (memcmp(gameTid[CURPOS], twlClockExcludeList[i], 3) == 0) {
				// Found match
				blacklisted_boostCpu = true;
			}
		}

		for (unsigned int i = 0; i < sizeof(cardReadDMAExcludeList)/sizeof(cardReadDMAExcludeList[0]); i++) {
			if (memcmp(gameTid[CURPOS], cardReadDMAExcludeList[i], 3) == 0) {
				// Found match
				blacklisted_cardReadDma = true;
			}
		}

		for (unsigned int i = 0; i < sizeof(asyncReadExcludeList)/sizeof(asyncReadExcludeList[0]); i++) {
			if (memcmp(gameTid[CURPOS], asyncReadExcludeList[i], 3) == 0) {
				// Found match
				blacklisted_asyncCardRead = true;
			}
		}
	}
}

COLD_PAGE_CODE(pgs) bool savePerGameSettings (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	homeSettingsAnew();
	CIniFile pergameini( pergamefilepath );
	if (pergameini.Unread()) { homeSettingsUnread(); return false; }
	if (homeSettingsError()[0]) return false;   // the options kept for it could not be read: what is not on this page would go back to the file's
	if (isHomebrew[CURPOS]) {
		pergameini.SetInt("GAMESETTINGS", "LANGUAGE", perGameSettings_language);
		if (isModernHomebrew[CURPOS]) {
			pergameini.SetInt("GAMESETTINGS", "REGION", perGameSettings_region);
		}
		if (!ms().secondaryDevice) pergameini.SetInt("GAMESETTINGS", "RAM_DISK", perGameSettings_ramDiskNo);
		pergameini.SetInt("GAMESETTINGS", "DIRECT_BOOT", perGameSettings_directBoot);
		if (onDSi() || !ms().secondaryDevice) {
			pergameini.SetInt("GAMESETTINGS", "DSI_MODE", perGameSettings_dsiMode);
		}
		if (dsiFeatures()) {
			if (!blacklisted_boostCpu) pergameini.SetInt("GAMESETTINGS", "BOOST_CPU", perGameSettings_boostCpu);
			pergameini.SetInt("GAMESETTINGS", "BOOST_VRAM", perGameSettings_boostVram);
		}
		if (!ms().secondaryDevice) {
			pergameini.SetInt("GAMESETTINGS", "BOOTSTRAP_FILE", perGameSettings_bootstrapFile);
			pergameini.SetInt("GAMESETTINGS", "USE_BOOTSTRAP", perGameSettings_useBootstrap);
		}
		if (dsiFeatures() && ms().consoleModel >= 2 && sdFound()) {
			pergameini.SetInt("GAMESETTINGS", "WIDESCREEN", perGameSettings_wideScreen);
		}
	} else {
		const bool useBootstrap = (perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoader == TWLSettings::ENdsBootstrap));
		if (useBootstrap || (dsiFeatures() && unitCode[CURPOS] > 0) || isDSiWare[CURPOS] || !ms().secondaryDevice) {
			if (colourMemory() && !blacklisted_colorLut) pergameini.SetInt("GAMESETTINGS", "PHAT_COLORS", perGameSettings_dsPhatColors);
			pergameini.SetInt("GAMESETTINGS", "LANGUAGE", perGameSettings_language);
		}
		if (!isDSiWare[CURPOS] && (useBootstrap || (dsiFeatures() && unitCode[CURPOS] > 0) || !ms().secondaryDevice)) {
			pergameini.SetInt("GAMESETTINGS", "REGION", perGameSettings_region);
			pergameini.SetInt("GAMESETTINGS", "DSI_MODE", perGameSettings_dsiMode);
		} else if (isDSiWare[CURPOS]) {
			pergameini.SetInt("GAMESETTINGS", "REGION", perGameSettings_region);
		}
		pergameini.SetInt("GAMESETTINGS", "SAVE_NUMBER", perGameSettings_saveNo);
		if (!blacklisted_cardReadDma) pergameini.SetInt("GAMESETTINGS", "CARD_READ_DMA", perGameSettings_cardReadDMA);
		if (dsiFeatures()) {
			if (!blacklisted_boostCpu) pergameini.SetInt("GAMESETTINGS", "BOOST_CPU", perGameSettings_boostCpu);
			pergameini.SetInt("GAMESETTINGS", "BOOST_VRAM", perGameSettings_boostVram);
		}
		if (!blacklisted_asyncCardRead) pergameini.SetInt("GAMESETTINGS", "ASYNC_CARD_READ", perGameSettings_asyncCardRead);
		if (ms().secondaryDevice) {
			pergameini.SetInt("GAMESETTINGS", "FC_GAME_LOADER", perGameSettings_fcGameLoader);
			perGameSettings_fcGameLoaderCheat = perGameSettings_fcGameLoader;
		}
		if (useBootstrap || (dsiFeatures() && unitCode[CURPOS] > 0) || isDSiWare[CURPOS] || !ms().secondaryDevice) {
			pergameini.SetInt("GAMESETTINGS", "BOOTSTRAP_FILE", perGameSettings_bootstrapFile);
		}
		if (dsiFeatures() && ms().consoleModel >= 2 && sdFound()) {
			pergameini.SetInt("GAMESETTINGS", "WIDESCREEN", perGameSettings_wideScreen);
		}
		if (isDSiWare[CURPOS] && !registersShut() && ms().consoleModel == TWLSettings::EDSiRetail) {
			pergameini.SetInt("GAMESETTINGS", "DSIWARE_BOOTER", perGameSettings_dsiwareBooter);
		}
		pergameini.SetInt("GAMESETTINGS", "SAVE_RELOCATION", perGameSettings_saveRelocation);

		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_A", perGameSettings_remappedKeys[0]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_B", perGameSettings_remappedKeys[1]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_SELECT", perGameSettings_remappedKeys[2]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_START", perGameSettings_remappedKeys[3]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_RIGHT", perGameSettings_remappedKeys[4]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_LEFT", perGameSettings_remappedKeys[5]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_UP", perGameSettings_remappedKeys[6]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_DOWN", perGameSettings_remappedKeys[7]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_R", perGameSettings_remappedKeys[8]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_L", perGameSettings_remappedKeys[9]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_X", perGameSettings_remappedKeys[10]);
		pergameini.SetInt("GAMESETTINGS", "REMAPPED_KEY_Y", perGameSettings_remappedKeys[11]);
	}
	const int stored = homeSettingsSave(pergameini, pergamefilepath);
    return stored < 0 ? pergameini.SaveIniFile(pergamefilepath) : stored != 0;
}

int getSaveNo (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	perGameSettings_saveNo = pergameini.GetInt("GAMESETTINGS", "SAVE_NUMBER", 0);
	return perGameSettings_saveNo;
}

#ifndef HOME_GUEST
bool perGameSettingsAhead (const std::string &filename) {
	return !ms().secondaryDevice && homeSettingsAhead("sd:/_nds/TWiLightMenu/gamesettings/" + filename + ".ini");
}
#endif

bool checkIfShowAPMsg (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	return (pergameini.GetInt("GAMESETTINGS", "NO_SHOW_AP_MSG", 0) == 0);
}

void dontShowAPMsgAgain (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	pergameini.SetInt("GAMESETTINGS", "NO_SHOW_AP_MSG", 1);
	pergameini.SaveIniFile( pergamefilepath );
}

#ifndef HOME_GUEST
// "Save Relocation: Game Card" is gone; this game's options say so from now on (fileBrowse.cpp saveLeftOnGameCardMsg)
void saveOnSdCardFromNowOn (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	if (pergameini.Unread()) return;
	pergameini.SetInt("GAMESETTINGS", "SAVE_RELOCATION", TWLSettings::ERelocOnSDCard);
	pergameini.SaveIniFile( pergamefilepath );
}
#endif

bool checkIfShowRAMLimitMsg (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	return (pergameini.GetInt("GAMESETTINGS", "NO_SHOW_RAM_LIMIT", 0) == 0);
}

void dontShowRAMLimitMsgAgain (std::string filename) {
	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	pergameini.SetInt("GAMESETTINGS", "NO_SHOW_RAM_LIMIT", 1);
	pergameini.SaveIniFile( pergamefilepath );
}

int defaultDsiMode() {
	return !(unitCode[CURPOS] == 2 && !isHomebrew[CURPOS] && !ms().secondaryDevice && ms().consoleModel == 0 && access("sd:/_nds/nds-bootstrap/home/guest.hgi", F_OK) == 0);
}

bool checkIfDSiMode (std::string filename) {
	if (ms().secondaryDevice && (!dsiFeatures() || bs().b4dsMode || !(perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoader == TWLSettings::ENdsBootstrap)))) {
		return false;
	}

	snprintf(pergamefilepath, sizeof(pergamefilepath), "%s/_nds/TWiLightMenu/gamesettings/%s.ini", (ms().secondaryDevice ? "fat:" : "sd:"), filename.c_str());
	CIniFile pergameini( pergamefilepath );
	perGameSettings_dsiMode = pergameini.GetInt("GAMESETTINGS", "DSI_MODE", (isModernHomebrew[CURPOS] ? true : -1));
	if (perGameSettings_dsiMode == -1) {
		return DEFAULT_DSI_MODE;
	} else {
		return perGameSettings_dsiMode;
	}
}

COLD_PAGE_CODE(pgs) bool showSetDonorRom(u32 arm7size, u32 SDKVersion, bool dsiBinariesFound) {
	if (requiresDonorRom[CURPOS]) return false;

	bool usingB4DS = ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice);
	bool dsiEnhancedMbk = (onDSi() && *(u32*)HG_RELOC(0x02FFE1A0) == 0x00403000 && registersShut());

	return ((SDKVersion > 0x2000000 && SDKVersion < 0x3000000
		&& (arm7size == 0x2619C // SDK2.0
		 || arm7size == 0x262A0
		 || arm7size == 0x26A60
		 || arm7size == 0x27218
		 || arm7size == 0x27224
		 || arm7size == 0x2724C
		 || arm7size == 0x27280))
	|| (usingB4DS && SDKVersion > 0x5000000	// SDK5 (NTR)
	 && (arm7size==0x23708
	  || arm7size==0x2378C
	  || arm7size==0x237F0
	  || arm7size==0x26370
	  || arm7size==0x2642C
	  || arm7size==0x26488
	  || arm7size==0x26BEC
	  || arm7size==0x27618
	  || arm7size==0x2762C
	  || arm7size==0x29CEC))
	|| ((usingB4DS || (dsiEnhancedMbk && dsiBinariesFound)) && SDKVersion > 0x5000000	// SDK5 (TWL)
	 && (arm7size==0x22B40
	  || arm7size==0x22BCC
	  || arm7size==0x28F84
	  || arm7size==0x2909C
	  || arm7size==0x2914C
	  || arm7size==0x29164
	  || arm7size==0x29EE8
	  || arm7size==0x2A2EC
	  || arm7size==0x2A318
	  || arm7size==0x2AF18
	  || arm7size==0x2B184
	  || arm7size==0x2B24C
	  || arm7size==0x2C5B4)));
}

COLD_PAGE_CODE(pgs) bool showSetDonorRomDSiWare(u32 arm7size) {
	if (requiresDonorRom[CURPOS] || !onDSi() || (*(u32*)HG_RELOC(0x02FFE1A0) == 0x00403000 && registersShut())) return false;

	return (arm7size==0x1D43C
	 || arm7size==0x1D5A8
	 || arm7size==0x1E1E8
	 || arm7size==0x1E22C
	 || arm7size==0x25664
	 || arm7size==0x257DC
	 || arm7size==0x25860
	 || arm7size==0x268DC
	 || arm7size==0x26BA8
	 || arm7size==0x26C5C
	 || arm7size==0x26CC8
	 || arm7size==0x26D10
	 || arm7size==0x26D48
	 || arm7size==0x26D50
	 || arm7size==0x26DF4
	 || arm7size==0x27FB4
	 || arm7size==0x28E54);
}

bool internetBrowserTextShown = false;
TODAYS_PAGE void revertInternetBrowserText(void) {
	if (!internetBrowserTextShown || setAsInternetBrowser == STR_SET_AS_INTERNET_BROWSER) return;

	setAsInternetBrowser = STR_SET_AS_INTERNET_BROWSER;
}

bool donorRomTextShown = false;
TODAYS_PAGE void revertDonorRomText(void) {
	if (!donorRomTextShown || setAsDonorRom == STR_SET_AS_DONOR_ROM) return;

	setAsDonorRom = STR_SET_AS_DONOR_ROM;
}

TODAYS_PAGE const char* getCodenameString(void) {
	if (bnrRomType[CURPOS] == 3) {
		return "CGB";
	}
	return bnrRomType[CURPOS] == 1 ? "AGB" : (unitCode[CURPOS] > 0 ? "TWL" : "NTR");
}

TODAYS_PAGE const char* getRegionString(char region) {
	u8 twlCfgCountry = 0;
	if (useTwlCfg) {
		twlCfgCountry = *(u8*)HG_RELOC(0x02000405);
	}

	switch (region) {
		case 'C':
			return "CHN";
		case 'D':
			return "DET";
		case 'E':
		case 'L':
		case 'O':
			return "USA";
		case 'F':
			return "FRE";
		case 'H':
			return "DUT";
		case 'I':
			return "ITA";
		case 'J':
			return "JPN";
		case 'K':
			return "KOR";
		case 'M':
			return "SWE";
		case 'N':
			return "NOR";
		case 'P':
		case 'W':
		case 'X':
		case 'Y':
		case 'Z':
			return "EUR";
		case 'Q':
			return "DAN";
		case 'R':
			return "RUS";
		case 'S':
			return "SPA";
		case 'T':
			return (twlCfgCountry == 0x41 || twlCfgCountry == 0x5F) ? "AUS" : "USA";
		case 'U':
			return "AUS";
		case 'V':
			return (twlCfgCountry == 0x41 || twlCfgCountry == 0x5F) ? "AUS" : "EUR";
	}
	return "N/A";
}

std::string keyText[12] = {"", "", "SELECT", "START", "", "", "", "", "", "", "", ""};

TODAYS_PAGE void remapButtons (void) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxPerGame);
	unsigned action = 0;
	int firstShown = 0;
	int remapButtons_cursorPosition = 0;
	Alignment startAlign = ms().rtl() ? Alignment::right : Alignment::left;
	Alignment endAlign = ms().rtl() ? Alignment::left : Alignment::right;
	int perGameOpStartXpos = ms().rtl() ? 256 - 24 : 24;
	int perGameOpEndXpos = ms().rtl() ? 24 : 256 - 24;

	while (1) {
		int perGameOpYpos = (ms().theme==5 ? 80 : 68);

		clearText();
		printLarge(false, 20, 30, STR_REMAP_BUTTONS, Alignment::center, FontPalette::dialog);
		printSmall(false, 0, 160, STR_B_BACK, Alignment::center, FontPalette::dialog);

		printSmall(false, ms().rtl() ? 256 - 16 : 16, perGameOpYpos+(remapButtons_cursorPosition*14)-(firstShown*14), ms().rtl() ? "<" : ">", startAlign, FontPalette::dialog);
		for (int i = firstShown; i < firstShown+6; i++) {
			printSmall(false, perGameOpStartXpos, perGameOpYpos, ms().rtl() ? keyText[perGameSettings_remappedKeys[i]] : keyText[i], startAlign, FontPalette::dialog);
			printSmall(false, 0, perGameOpYpos, ms().rtl() ? "<-" : "->", Alignment::center, FontPalette::dialog);
			printSmall(false, perGameOpEndXpos, perGameOpYpos, ms().rtl() ? keyText[i] : keyText[perGameSettings_remappedKeys[i]], endAlign, FontPalette::dialog);
			perGameOpYpos += 14;
		}

		updateText(false);

		do {
			dialogInput.shown();
			action = dialogInput.take();
			updateBoxArt();
			bgOperations(true);
		} while (!action);

		if (action == NavArb::ActSetUp) {
			snd().playSelect();
			remapButtons_cursorPosition--;
			if (remapButtons_cursorPosition < 0) {
				remapButtons_cursorPosition = 11;
				firstShown = 11-5;
			} else if (remapButtons_cursorPosition < firstShown) {
				firstShown--;
			}
		}
		if (action == NavArb::ActSetDown) {
			snd().playSelect();
			remapButtons_cursorPosition++;
			if (remapButtons_cursorPosition > 11) {
				remapButtons_cursorPosition = 0;
				firstShown = 0;
			} else if (remapButtons_cursorPosition > firstShown+5) {
				firstShown++;
			}
		}

		if (action == NavArb::ActSetLeft) {
			perGameSettings_remappedKeys[remapButtons_cursorPosition]--;
			if (perGameSettings_remappedKeys[remapButtons_cursorPosition] < 0) perGameSettings_remappedKeys[remapButtons_cursorPosition] = 11;
		} else if ((action == NavArb::ActSetAccept) || (action == NavArb::ActSetRight)) {
			perGameSettings_remappedKeys[remapButtons_cursorPosition]++;
			if (perGameSettings_remappedKeys[remapButtons_cursorPosition] > 11) perGameSettings_remappedKeys[remapButtons_cursorPosition] = 0;
		}
		if (action == NavArb::ActSetBack) {
			snd().playBack();
			break;
		}
	}
}

// The sheet fitter may wrap a three-line banner into two lines. Align
// the fitted title with the 32 px icon (y=24..55) before publication.
static void centerOptionsTitle() {
	if (!dbox_showIcon || ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) return;
	auto *pixels = FontGraphic::textBuf[false];
	int first = 62, last = 0;
	for (int y = 16; y < 62; ++y) {
		for (int x = 16; x < 240; ++x) {
			if (!pixels[y*256 + x]) continue;
			first = std::min(first, y);
			last = y;
			break;
		}
	}
	// Keep the filename band clear. Tall titles already fill the slot.
	if (first > last || last >= 59) return;
	const int down = std::min(58 - last, (80 - first - last) / 2);
	if (down <= 0) return;
	memmove(pixels + (first+down)*256, pixels + first*256, (last-first+1)*256);
	memset(pixels + first*256, 0, down*256);
	fontTextTouched(false);
}

// Is there a save (homebrew: a RAM disk) of this number? The star behind it.
TODAYS_PAGE static bool saveStands(const std::string &file, bool pubPrv) {
	const std::string name = file.substr(0, file.find_last_of('.'));
	if (isHomebrew[CURPOS]) {
		std::string path("ramdisks/" + name + getImgExtension(perGameSettings_ramDiskNo));
		if (perGameSettings_ramDiskNo > 0) path += std::to_string(perGameSettings_ramDiskNo);
		return access(path.c_str(), F_OK) == 0;
	}
	const std::string path("saves/" + name);
	if (pubPrv) return access((path + getPubExtension()).c_str(), F_OK) == 0 || access((path + getPrvExtension()).c_str(), F_OK) == 0;
	return access((path + getSavExtension()).c_str(), F_OK) == 0;
}
#ifdef HOME_GUEST
// What is changed on this page goes into the record that every start reads (homeSettingsStore.h), beside a paused game as after a Close.
// Cheats, the donor game and the browser's path are in files that only the whole menu writes: it opens this page again and goes on.
// A game is paused: "Close game?" first, as X on the row asks.
// False: what was changed here before could not be kept, and nothing was asked.
COLD_PAGE_CODE(pgs) static bool wholeMenu(unsigned what, const std::string &filename) {
	if (perGameSettingsChanged && !savePerGameSettings(filename)) { snd().playWrong(); return false; }
	perGameSettingsChanged = false;
	if (!homeMenuStayed()) {
		homeAskClose();
		dbox_showIcon = true;
		if (!homeMenuStayed()) return true;   // no: this page again
	}
	if (!homeThenAsk(what)) snd().playWrong();
	return true;
}
#endif
// What a game's lines hang on, out of its file.
struct GameFile {
	u32 SDKVersion = 0, arm7size = 0, pubSize = 0, prvSize = 0;
	bool showSDKVersion = false, largeArm9 = false, romLoadableInRam = false;
};
COLD_PAGE_CODE(pgs) static bool readGameFile(const std::string &name, GameFile &to) {
	FILE *f_nds_file = fopen(name.c_str(), "rb");
	if (!f_nds_file)
		return false;

	if (bnrRomType[CURPOS] == 0 && (memcmp(gameTid[CURPOS], "HND", 3) == 0 || memcmp(gameTid[CURPOS], "HNE", 3) == 0 || !isHomebrew[CURPOS])) {
		to.SDKVersion = getSDKVersion(f_nds_file);
		to.showSDKVersion = true;
	}
	u32 arm9off = 0;
	u32 arm9size = 0;
	u32 arm7off = 0;
	u32 ovlOff = 0;
	u32 ovlSize = 0;
	u32 romSize = 0;
	bool usesCloneboot = false;
	if (bnrRomType[CURPOS] == 0) {
		fseek(f_nds_file, 0x20, SEEK_SET);
		fread(&arm9off, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, 0x2C, SEEK_SET);
		fread(&arm9size, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, 0x30, SEEK_SET);
		fread(&arm7off, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, 0x3C, SEEK_SET);
		fread(&to.arm7size, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, 0x50, SEEK_SET);
		fread(&ovlOff, sizeof(u32), 1, f_nds_file);
		fread(&ovlSize, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, 0x80, SEEK_SET);
		fread(&romSize, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, 0x238, SEEK_SET);
		fread(&to.pubSize, sizeof(u32), 1, f_nds_file);
		fread(&to.prvSize, sizeof(u32), 1, f_nds_file);
		fseek(f_nds_file, romSize, SEEK_SET);
		u32 clonebootFlag = 0;
		fread(&clonebootFlag, sizeof(u32), 1, f_nds_file);
		usesCloneboot = (clonebootFlag == 0x16361);
	}
	fclose(f_nds_file);

	to.largeArm9 = (arm9size >= 0x3F4000 && isModernHomebrew[CURPOS]);

	if (romSize > 0) {
		if (usesCloneboot) {
			romSize -= 0x4000;	// First 16KB
			romSize += 0x88;	// RSA key
		} else if (ovlOff == 0 || ovlSize == 0) {
			romSize -= (arm7off + to.arm7size);
		} else if (ovlOff > arm7off) {
			romSize -= (arm9off + arm9size);
		} else {
			romSize -= ovlOff;
		}
	}

	#define sharedWramEnabled (!registersShut() || *(u32*)HG_RELOC(0x02FFE1A0) != 0x00403000)
	u32 dsiWramAmount = (sharedWramEnabled ? 0x88000 : 0x80000);
	if (colorTable && colourMemory()) {
		dsiWramAmount -= 0x80000;
		dsiWramAmount += 0x32800;
	}
	u32 romSizeLimit = (ms().consoleModel > 0 ? 0x1BE0000 : 0xBE0000) + (colourMemory() ? dsiWramAmount : (sharedWramEnabled ? 0x8000 : 0));
	romSizeLimit -= 0x400000; // Account for DSi mode setting
	const u32 romSizeLimitTwl = (ms().consoleModel > 0 ? 0x1000000 : 0);
	to.romLoadableInRam = (romSize <= (unitCode[CURPOS] > 0 ? romSizeLimitTwl : romSizeLimit));
	return true;
}
// The lines a game has, in their order, by the numbers of the page below. The page here and the new one (perGameLines) both ask this; it changes nothing.
struct GameLines {
	s8 op[19], count = 0;
	u32 forbidden = 0;                       // those that would stand there if the loader's list of games did not forbid them
	bool any = false, runIn = false, cheats = false, useBootstrap = false;
	s8 donor = -1, browser = -1;             // is there the line "Set as ..."; -1: nobody asked
};
// showSetDonorRom's last word is `true`: the page always gave it a pointer there, never what it points to. Left as it was.
COLD_PAGE_CODE(pgs) static void linesOf(const GameFile &file, GameLines &to) {
	const auto add = [&to](int n, bool forbidden = false) { if (forbidden) to.forbidden |= 1u << n; else to.op[to.count++] = n; };
	extern bool dsiWareCompatibleB4DS(void);
	to.any = (bnrRomType[CURPOS] == 0 && !isDSiWare[CURPOS]);
	if (bnrRomType[CURPOS] == 0 && (dsiFeatures() || dsiWareCompatibleB4DS() || !ms().secondaryDevice) && !isHomebrew[CURPOS] && isDSiWare[CURPOS]) {
		to.any = true;
	}
	to.useBootstrap = (perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoader == TWLSettings::ENdsBootstrap));
	const bool usePicoLoader = (perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::EPicoLoader) : (perGameSettings_fcGameLoader == TWLSettings::EPicoLoader));
	to.cheats = ((to.useBootstrap || usePicoLoader || unitCode[CURPOS] == 3
	|| !ms().kernelUseable
	|| !ms().secondaryDevice) && bnrRomType[CURPOS] == 0 && !isHomebrew[CURPOS] && !isDSiWare[CURPOS]
	&& memcmp(gameTid[CURPOS], "HND", 3) != 0
	&& memcmp(gameTid[CURPOS], "HNE", 3) != 0);

	if (isHomebrew[CURPOS]) {		// Per-game settings for homebrew
		add(0);	// Language
		if (isModernHomebrew[CURPOS]) {
			add(11);	// Region
		}
		if (!file.largeArm9) {
			if (!ms().secondaryDevice) {
				add(1);	// RAM disk number
				if (!registersShut() && ms().consoleModel == TWLSettings::EDSiRetail) {
					add(14);	// Game Loader
				}
			} else {
				add(6);	// Direct boot
			}
			if (onDSi() || !ms().secondaryDevice) {
				add(2);	// Run in
				to.runIn = true;
			}
			if (dsiFeatures() || !ms().secondaryDevice) {
				add(3);	// ARM9 CPU Speed
				add(4);	// VRAM Boost
			}
			if (!ms().secondaryDevice) {
				add(7);	// Bootstrap
			}
		}
		if (dsiFeatures() && ms().consoleModel >= 2 && sdFound() && (gameTid[CURPOS][0] == 'W' || romVersion[CURPOS] == 0x57)) {
			add(8);	// Screen Aspect Ratio
		}
	} else if (to.any && isDSiWare[CURPOS]) {	// Per-game settings for DSiWare
		if ((perGameSettings_dsiwareBooter == -1 ? ms().dsiWareBooter : perGameSettings_dsiwareBooter) || registersShut() || ms().consoleModel > 0) {
			add(0);	// Language
			add(11);	// Region
		}
		if ((ms().saveLocation != TWLSettings::EGamesFolder) && (file.pubSize > 0 || file.prvSize > 0)) {
			add(1);	// Save number
		}
		if (!registersShut() && ms().consoleModel == TWLSettings::EDSiRetail) {
			add(13);	// DSiWare booter
		}
		if ((perGameSettings_dsiwareBooter == -1 ? ms().dsiWareBooter : perGameSettings_dsiwareBooter) || !dsiFeatures() || (ms().secondaryDevice && bs().b4dsMode) || !ms().dsiWareToSD || registersShut() || ms().consoleModel > 0) {
			if ((!ms().secondaryDevice || (dsiFeatures() && !bs().b4dsMode)) && !sys().scfgSdmmcEnabled()) add(5, blacklisted_cardReadDma);	// Card Read DMA
			if ((!ms().secondaryDevice || (dsiFeatures() && !bs().b4dsMode)) && !sys().scfgSdmmcEnabled() && !file.romLoadableInRam) add(12, blacklisted_asyncCardRead);	// Async Card Read
			if (((dsiFeatures() && !bs().b4dsMode) || !ms().secondaryDevice) && colourMemory()) add(16, blacklisted_colorLut);	// DS Phat Colors
			add(7);	// Bootstrap
			add(18);	// Remap Buttons
			if (((dsiFeatures() && sdFound()) || !ms().secondaryDevice) && ms().consoleModel >= 2 && (!onDSi() || !registersShut()) && widescreenFound) {
				add(8);	// Screen Aspect Ratio
			}
			to.cheats = true;
		}
		if (dsiFeatures() && memcmp(gameTid[CURPOS], "HNG", 3) == 0) {
			add(15);	// Set as Internet Browser
			to.browser = true;
		} else {
			to.browser = false;
		}
		if (a7mbk6[CURPOS] == 0x080037C0 ? showSetDonorRomDSiWare(file.arm7size) : showSetDonorRom(file.arm7size, file.SDKVersion, true)) {
			add(9);	// Set as Donor ROM
			to.donor = true;
		} else {
			to.donor = false;
		}
	} else if (to.any) {	// Per-game settings for retail/commercial games
		const bool bootstrapEnabled = (to.useBootstrap || (dsiFeatures() && unitCode[CURPOS] > 0) || (ms().secondaryDevice && unitCode[CURPOS] == 3) || !ms().secondaryDevice);
		if (bootstrapEnabled) {
			add(0);	// Language
		}
		if (bootstrapEnabled && unitCode[CURPOS] == 3) {
			add(11);	// Region
		}
		if (ms().saveLocation != TWLSettings::EGamesFolder) {
			add(1);	// Save number
		}
		if ((dsiFeatures() && ((to.useBootstrap && onDSi()) || unitCode[CURPOS] > 0) && !bs().b4dsMode) || !ms().secondaryDevice) {
			add(2, blacklisted_boostCpu);	// Run in
			to.runIn = !blacklisted_boostCpu;
		}
		if ((dsiFeatures() || !ms().secondaryDevice) && unitCode[CURPOS] < 3) {
			add(3, blacklisted_boostCpu);	// ARM9 CPU Speed
			add(4);	// VRAM Boost
		}
		if (bootstrapEnabled && (!ms().secondaryDevice || (dsiFeatures() && !bs().b4dsMode))) add(5, blacklisted_cardReadDma);	// Card Read DMA
		if (ms().secondaryDevice && unitCode[CURPOS] < 3) {
			add(14);	// Game Loader
		}
		if (bootstrapEnabled) {
			if ((!ms().secondaryDevice || (dsiFeatures() && !bs().b4dsMode)) && !file.romLoadableInRam) add(12, blacklisted_asyncCardRead);	// Async Card Read
			if (((dsiFeatures() && !bs().b4dsMode) || !ms().secondaryDevice) && colourMemory()) add(16, blacklisted_colorLut);	// DS Phat Colors
			add(7);	// Bootstrap
			add(18);	// Remap Buttons
			if (((dsiFeatures() && sdFound()) || !ms().secondaryDevice) && widescreenFound) {
				add(8);	// Screen Aspect Ratio
			}
			if (memcmp(gameTid[CURPOS], "UBR", 3) == 0) {
				add(15);	// Set as Internet Browser
				to.browser = true;
			} else {
				to.browser = false;
			}
			if (a7mbk6[CURPOS] == 0x080037C0 ? showSetDonorRomDSiWare(file.arm7size) : showSetDonorRom(file.arm7size, file.SDKVersion, true)) {
				add(9);	// Set as Donor ROM
				to.donor = true;
			} else {
				to.donor = false;
			}
		} else if (!dsiFeatures()) {
			if (memcmp(gameTid[CURPOS], "UBR", 3) == 0) {
				add(15);	// Set as Internet Browser
				to.browser = true;
			} else {
				to.browser = false;
			}
			if (a7mbk6[CURPOS] != 0x080037C0 && showSetDonorRom(file.arm7size, file.SDKVersion, true)) {
				add(9);	// Set as Donor ROM
				to.donor = true;
			} else {
				to.donor = false;
			}
		}
	}

#ifdef HOME_GUEST
	// Cheats, the donor game and the browser's path are in files that only the whole menu writes: with a game held nobody asks it.
	if (homeMenuStayed()) return;
	s8 kept = 0;
	for (int i = 0; i < to.count; ++i)
		if (to.op[i] != 9 && to.op[i] != 15) to.op[kept++] = to.op[i];
	to.count = kept;
	to.donor = to.browser = 0;
	to.cheats = false;
#endif
}
// The screen lives in a cold page (coldPages.h); perGameSettings(), after it,
// is its gate.
TODAYS_PAGE static void perGameSettingsPage (std::string filename, bool* dsiBinariesFound, bool* dsiBinariesChecked) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxPerGame);
	unsigned action = 0;
	bool cheatsAsked = perGameSettingsAsked == 2;
	perGameSettingsAsked = 0;

	const bool within = showdialogbox;   // opened on a sheet that stands (Details): the pages change on it, there and back
	perGameSettings_cursorPosition = 0;
	loadPerGameSettings(filename);

	std::string filenameForInfo = filename;
	if (extension(filenameForInfo, {".argv"})) {
		filenameForInfo = argvProgramOf(filename.c_str());
	}

	GameFile file;
	if (!readGameFile(filenameForInfo, file))
		return;

	// Open the metadata before changing dialog state: a vanished file leaves
	// Browse exactly as it was, including its key-repeat rate and background.
	if (ms().theme == TWLSettings::EThemeHBL) {
		displayGameIcons = false;
	} else if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		currentBg = 1;
		displayGameIcons = false;
		fadeType = true;
	} else {
		dbox_showIcon = true;
		showdialogbox = true;
	}
	clearText();
	updateText(false);
	snprintf(fileCounter, sizeof(fileCounter), "%i/%i", (CURPOS+1)+PAGENUM*40, file_count);

	if (bnrRomType[CURPOS] == 0 && !(*dsiBinariesChecked)) {
		*dsiBinariesFound = checkDsiBinaries(filenameForInfo.c_str(), CURPOS);
		*dsiBinariesChecked = true;
	}
	GameLines has;
	linesOf(file, has);
	const u32 SDKVersion = file.SDKVersion, arm7size = file.arm7size;
	const bool showSDKVersion = file.showSDKVersion, largeArm9 = file.largeArm9, showPerGameSettings = has.any, runInShown = has.runIn, useBootstrap = has.useBootstrap;
	const bool showCheats = has.cheats;
	char sdkSubVerChar[8] = {0};
	if (showSDKVersion) sprintf(sdkSubVerChar, "%d", int(SDKVersion >> 16 & 0xFF));
	firstPerGameOpShown = 0;
	perGameOps = has.count - 1;
	for (int i = 0; i < 19; i++) perGameOp[i] = i < has.count ? has.op[i] : -1;
	if (has.donor >= 0) donorRomTextShown = has.donor;
	if (has.browser >= 0) internetBrowserTextShown = has.browser;

	s8 savExists[10];                    // -1: not looked up yet. Only the number on the screen is, when it gets there:
	memset(savExists, -1, sizeof(savExists));   // ten looks through a full saves folder held the page back
	if (isHomebrew[CURPOS] && !largeArm9) {
		snprintf (gameTIDText, sizeof(gameTIDText), gameTid[CURPOS][0]==0 ? "" : "TID: %s", gameTid[CURPOS]);
	} else if (!isHomebrew[CURPOS]) {
		snprintf (gameTIDText, sizeof(gameTIDText), gameTid[CURPOS][0]==0 ? "" : "%s-%s-%s", getCodenameString(), gameTid[CURPOS], getRegionString(gameTid[CURPOS][3]));
	}

	extern std::string replaceAll(std::string str, const std::string &from, const std::string &to);

	if (bnrRomType[CURPOS] == 0) {
		if ((SDKVersion > 0x1000000) && (SDKVersion < 0x2000000)) {
			SDKnumbertext = replaceAll(STR_SDK_VER, "%s", "1."+(std::string)sdkSubVerChar);
		} else if ((SDKVersion > 0x2000000) && (SDKVersion < 0x3000000)) {
			SDKnumbertext = replaceAll(STR_SDK_VER, "%s", "2."+(std::string)sdkSubVerChar);
		} else if ((SDKVersion > 0x3000000) && (SDKVersion < 0x4000000)) {
			SDKnumbertext = replaceAll(STR_SDK_VER, "%s", "3."+(std::string)sdkSubVerChar);
		} else if ((SDKVersion > 0x4000000) && (SDKVersion < 0x5000000)) {
			SDKnumbertext = replaceAll(STR_SDK_VER, "%s", "4."+(std::string)sdkSubVerChar);
		} else if ((SDKVersion > 0x5000000) && (SDKVersion < 0x6000000)) {
			SDKnumbertext = replaceAll(STR_SDK_VER, "%s", "5."+(std::string)sdkSubVerChar);
		} else {
			SDKnumbertext = replaceAll(STR_SDK_VER, "%s", "???");
		}
	}
	if (ms().theme == TWLSettings::EThemeHBL) {
		dbox_showIcon = true;
	} else if (ms().theme == TWLSettings::EThemeSaturn) {
		while (!screenFadedIn()) { bgOperations(true); }
		dbox_showIcon = true;
	} else {
		/* Entrance is awaited by the first complete text publication. */
	}

	setAsInternetBrowser = STR_SET_AS_INTERNET_BROWSER;
	setAsDonorRom = STR_SET_AS_DONOR_ROM;

	// Sliding sheets keep UTF-8 intact until the shared font-measured fit.
	// Preserve the old limit for the two stationary themes.
	dirContName = filename;
	if ((ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL)
		&& strlen(dirContName.c_str()) > 35) {
		// Truncate to 32, 32 + 3 = 35 (because we append "...").
		dirContName.resize(32, ' ');
		size_t first = dirContName.find_first_not_of(' ');
		size_t last = dirContName.find_last_not_of(' ');
		dirContName = dirContName.substr(first, (last - first + 1));
		dirContName.append("...");
	}

	// Test 3DS TWLCFG extraction
	/*FILE* cfgFile = fopen("sd:/TWLCFG.bin", "wb");
	fwrite((void*)0x02000000, 1, 0x4000, cfgFile);
	fclose(cfgFile);*/

	int row1Y = (ms().theme==5 ? 78 : 62);
	if (!showSDKVersion && gameTid[CURPOS][0] == 0) {
		row1Y += 4;
	}
	int row2Y = (ms().theme==5 ? 92 : 76);
	// The game's own title stands above: its file name ("0874 - Seiken ... (JP).nds") says nothing more, the line below takes the middle.
	const bool titleSaysIt = ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL && !isHomebrew[CURPOS] && !navFileOpsTitle(CURPOS).empty() && !titleTwice(CURPOS);
	if (titleSaysIt) row2Y -= 7;
	int botRowY = (ms().theme==5 ? 172 : 153);
	int perGameRowPitch = 15, perGameVisibleRows = 4;
    bool saveFailed = homeSettingsError()[0] != 0;
    bool loadFailed = saveFailed;

#ifdef HOME_GUEST
	// The game that is paused right now keeps running with what it was started with: nothing reads these again before its next start.
	const bool pausedGame = homeMenuPausedSelection();
#else
	const bool pausedGame = false;
#endif
	while (1) {
		clearText();
		titleUpdate(isDirectory[CURPOS], filename, CURPOS);

		int filenameXpos = (ms().theme == TWLSettings::ETheme3DS) ? 24 : 20;
		int perGameOpYpos = (ms().theme==5 ? 110 : 94);
		Alignment startAlign = ms().rtl() ? Alignment::right : Alignment::left;
		Alignment endAlign = ms().rtl() ? Alignment::left : Alignment::right;
		int perGameOpStartXpos = ms().rtl() ? 256 - 30 : 30;
		int perGameOpEndXpos = ms().rtl() ? 20 : 256 - 20;
		bool flashcardKernelOnly = (!useBootstrap && ms().secondaryDevice && !isHomebrew[CURPOS] && unitCode[CURPOS] == 2 && (perGameSettings_dsiMode==-1 ? !DEFAULT_DSI_MODE : perGameSettings_dsiMode==0));

		if (!titleSaysIt) printCompact(false, ms().rtl() ? 256 - filenameXpos : filenameXpos, row1Y, dirContName, startAlign, FontPalette::dialog);
		if (pausedGame) {
			printSmall(false, 128, row2Y, "Takes effect when the game restarts", Alignment::center, FontPalette::dialog);
		} else {
			if (showSDKVersion) printCompact(false, filenameXpos, row2Y, SDKnumbertext, Alignment::left, FontPalette::dialog);
			printCompact(false, 256 - filenameXpos, row2Y, gameTIDText, Alignment::right, FontPalette::dialog);
		}
		printSmall(false, filenameXpos, botRowY, fileCounter, Alignment::left, FontPalette::dialog);

		// The pointer has its own gutter. Centre it on the rendered label
		// after fitting, so the font's punctuation baseline cannot move it.
		const int selectedY = perGameOpYpos + (perGameSettings_cursorPosition-firstPerGameOpShown)*perGameRowPitch;
		for (int i = firstPerGameOpShown; i < firstPerGameOpShown+perGameVisibleRows; i++) {
		if (!showPerGameSettings || perGameOp[i] == -1) break;
		switch (perGameOp[i]) {
			case 0:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_LANGUAGE + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_language == -1 || flashcardKernelOnly) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_SYSTEM, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == -2) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 0) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_JAPANESE, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_ENGLISH, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 2) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_FRENCH, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 3) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_GERMAN, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 4) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_ITALIAN, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 5) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_SPANISH, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 6) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_CHINESE, endAlign, FontPalette::dialog);
				} else if (perGameSettings_language == 7) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_KOREAN, endAlign, FontPalette::dialog);
				}
				break;
			case 1:
				if (isHomebrew[CURPOS]) {
					printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_RAM_DISK + ":", startAlign, FontPalette::dialog);
					if ((unsigned)perGameSettings_ramDiskNo < 10 && savExists[perGameSettings_ramDiskNo] < 0) savExists[perGameSettings_ramDiskNo] = !largeArm9 && saveStands(filenameForInfo, false);
					snprintf (saveNoDisplay, sizeof(saveNoDisplay), "%i%s", perGameSettings_ramDiskNo, (unsigned)perGameSettings_ramDiskNo < 10 && savExists[perGameSettings_ramDiskNo] ? "*" : "");
				} else {
					printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_SAVE_NO + ":", startAlign, FontPalette::dialog);
					if ((unsigned)perGameSettings_saveNo < 10 && savExists[perGameSettings_saveNo] < 0) savExists[perGameSettings_saveNo] = saveStands(filenameForInfo, dsiFeatures() && (!bs().b4dsMode || !ms().secondaryDevice) && isDSiWare[CURPOS] && (file.pubSize > 0 || file.prvSize > 0));
					snprintf (saveNoDisplay, sizeof(saveNoDisplay), "%i%s", perGameSettings_saveNo, (unsigned)perGameSettings_saveNo < 10 && savExists[perGameSettings_saveNo] ? "*" : "");
				}
				if (isHomebrew[CURPOS] && perGameSettings_ramDiskNo == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_NONE, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, saveNoDisplay, endAlign, FontPalette::dialog);
				}
				break;
			case 2:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_RUN_IN + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_dsiMode == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_dsiMode > 0) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DSI_MODE, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DS_MODE, endAlign, FontPalette::dialog);
				}
				break;
			case 3:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_ARM9_CPU_SPEED + ":", startAlign, FontPalette::dialog);
				if ((perGameSettings_dsiMode==-1 ? (DEFAULT_DSI_MODE && unitCode[CURPOS] > 0) : perGameSettings_dsiMode > 0) && runInShown) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, "133 MHz (DSi)", endAlign, FontPalette::dialog);
				} else {
					if (perGameSettings_boostCpu == -1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
					} else if (perGameSettings_boostCpu == 1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, "133 MHz (DSi)", endAlign, FontPalette::dialog);
					} else {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, "67 MHz (DS)", endAlign, FontPalette::dialog);
					}
				}
				break;
			case 4:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_VRAM_BOOST + ":", startAlign, FontPalette::dialog);
				if (((isHomebrew[CURPOS] && isModernHomebrew[CURPOS]) || unitCode[CURPOS] > 0) && (perGameSettings_dsiMode==-1 ? DEFAULT_DSI_MODE : perGameSettings_dsiMode > 0) && runInShown) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, (isHomebrew[CURPOS] && isModernHomebrew[CURPOS]) ? STR_DSI_MODE : STR_AUTO, endAlign, FontPalette::dialog);
				} else {
					if (perGameSettings_boostVram == -1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
					} else if (perGameSettings_boostVram == 1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DSI_MODE, endAlign, FontPalette::dialog);
					} else {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DS_MODE, endAlign, FontPalette::dialog);
					}
				}
				break;
			case 5:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_CARD_READ_DMA + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_cardReadDMA == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_cardReadDMA == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_ON, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_OFF, endAlign, FontPalette::dialog);
				}
				break;
			case 6:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_DIRECT_BOOT + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_directBoot) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_YES, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_NO, endAlign, FontPalette::dialog);
				}
				break;
			case 7:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, ms().rtl() ? ":Bootstrap" : "Bootstrap:", startAlign, FontPalette::dialog);
				if (flashcardKernelOnly) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_NOT_USED, endAlign, FontPalette::dialog);
				} else if (perGameSettings_bootstrapFile == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_bootstrapFile == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_NIGHTLY, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_RELEASE, endAlign, FontPalette::dialog);
				}
				break;
			case 8:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_SCREEN_ASPECT_RATIO + ":", startAlign, FontPalette::dialog);
				if (flashcardKernelOnly) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_NOT_USED, endAlign, FontPalette::dialog);
				} else if (perGameSettings_wideScreen == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_wideScreen == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, "16:10", endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, "4:3", endAlign, FontPalette::dialog);
				}
				break;
			case 9:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, setAsDonorRom, startAlign, FontPalette::dialog);
				break;
			case 11:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_REGION + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_region == -2) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_SYSTEM, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == 0) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_JAPAN, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_USA, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == 2) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_EUROPE, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == 3) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_AUSTRALIA, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == 4) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_CHINA, endAlign, FontPalette::dialog);
				} else if (perGameSettings_region == 5) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_KOREA, endAlign, FontPalette::dialog);
				}
				break;
			case 12:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_ASYNCH_CARD_READ + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_asyncCardRead == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_asyncCardRead == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_ON, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_OFF, endAlign, FontPalette::dialog);
				}
				break;
			case 13:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_DSIWAREBOOTER + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_dsiwareBooter == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_dsiwareBooter == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, "nds-bootstrap", endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, "Unlaunch", endAlign, FontPalette::dialog);
				}
				break;
			case 14:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_GAME_LOADER + ":", startAlign, FontPalette::dialog);
				if (isHomebrew[CURPOS]) {
					if (perGameSettings_useBootstrap == -1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
					} else if (perGameSettings_useBootstrap == 1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, isModernHomebrew[CURPOS] ? STR_DIRECT : "nds-bootstrap", endAlign, FontPalette::dialog);
					} else {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, "Unlaunch", endAlign, FontPalette::dialog);
					}
				} else {
					if (perGameSettings_fcGameLoader == -1) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
					} else if (perGameSettings_fcGameLoader == TWLSettings::ENdsBootstrap) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, "nds-bootstrap", endAlign, FontPalette::dialog);
					} else if (perGameSettings_fcGameLoader == TWLSettings::EKernel) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_KERNEL, endAlign, FontPalette::dialog);
					} else if (perGameSettings_fcGameLoader == TWLSettings::EPicoLoader) {
						printCompact(false, perGameOpEndXpos, perGameOpYpos, "pico", endAlign, FontPalette::dialog);
					}
				}
				break;
			case 15:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, setAsInternetBrowser, startAlign, FontPalette::dialog);
				break;
			case 16:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_DS_PHAT_COLORS + ":", startAlign, FontPalette::dialog);
				if (perGameSettings_dsPhatColors == -1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_DEFAULT, endAlign, FontPalette::dialog);
				} else if (perGameSettings_dsPhatColors == 1) {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_ON, endAlign, FontPalette::dialog);
				} else {
					printCompact(false, perGameOpEndXpos, perGameOpYpos, STR_OFF, endAlign, FontPalette::dialog);
				}
				break;
			case 18:
				printCompact(false, perGameOpStartXpos, perGameOpYpos, STR_REMAP_BUTTONS, startAlign, FontPalette::dialog);
				break;
		}
		perGameOpYpos += perGameRowPitch;
		}
		filenameXpos = (ms().theme == TWLSettings::ETheme3DS) ? 232 : 236;
		if (!showPerGameSettings && !showCheats) {
			printSmall(false, filenameXpos, botRowY, STR_A_OK, Alignment::right, FontPalette::dialog);
		} else {
			printSmall(false, filenameXpos, botRowY, showCheats ? STR_X_CHEATS_B_BACK : STR_B_BACK, Alignment::right, FontPalette::dialog);
		}
		// Requeue the full viewport before drawing if native translated words
		// need two lines. Keep this room for the rest of this settings visit.
		if (perGameRowPitch == 15 && ms().theme != TWLSettings::EThemeSaturn
			&& ms().theme != TWLSettings::EThemeHBL && sheetRowsNeedMoreRoom(94, 153)) {
			perGameRowPitch = 30;
			perGameVisibleRows = 2;
			firstPerGameOpShown = std::max(0, perGameSettings_cursorPosition - perGameVisibleRows + 1);
			continue;
		}
        if (saveFailed) {
            clearText();
            printSmall(false, 128, 80, loadFailed ? "Couldn't load options" : "Options not saved", Alignment::center, FontPalette::dialog);
            if (homeSettingsError()[0]) printSmall(false, 128, 100, homeSettingsError(), Alignment::center, FontPalette::dialog);
            printSmall(false, 128, 146, loadFailed ? "\uE000 Try again   \uE001 Back" : "\uE000 Try again   \uE001 Edit   \uE002 Undo", Alignment::center, FontPalette::dialog);
        }
		// Fit and draw the normal sheet first, without publishing it. The hint
		// owns the space to the right of the unchanged counter. Publish once.
		if (!saveFailed && showPerGameSettings) {
			updateText(false, false);
			centerOptionsTitle();
			const bool rtl = ms().rtl();
			const int rowEnd = std::min(192, selectedY + perGameRowPitch);
			int first = rowEnd, last = selectedY;
			auto *pixels = FontGraphic::textBuf[false];
			for (int y = selectedY; y < rowEnd; ++y) {
				for (int x = 30; x < 118; ++x) {
					if (!pixels[y*256 + (rtl ? 255-x : x)]) continue;
					first = std::min(first, y);
					last = y;
					break;
				}
			}
			const int axis = std::clamp(first < rowEnd ? (first+last+1)/2 : selectedY+7, 3, 188);
			const int ink = 4 * int(FontPalette::dialog);
			for (int dy = -3; dy <= 3; ++dy) {
				const int x = 23 - std::abs(dy);
				u8 *line = pixels + (axis+dy)*256;
				line[rtl ? 255-x : x] = ink+3;
				line[rtl ? 254-x : x+1] = ink+2;
			}
			fontTextTouched(false);
		}
		if (!saveFailed && showPerGameSettings && perGameOp[perGameSettings_cursorPosition] == 2
			&& unitCode[CURPOS] == 2 && *dsiBinariesChecked && *dsiBinariesFound) {
			const int edge = 256 - (ms().theme == TWLSettings::ETheme3DS ? 24 : 20);
			printCompact(false, edge, botRowY + 2, STR_RUN_IN_DS_TRADE, Alignment::right, FontPalette::dialog);
		}
		updateText(false);
		do {
			dialogInput.shown();
			action = dialogInput.take();
			if (cheatsAsked && !saveFailed) action = NavArb::ActSetCheats;
			cheatsAsked = false;
			updateBoxArt();
			bgOperations(true);
		} while (!action);

        if (saveFailed) {
            if (action == NavArb::ActSetAccept) {
                if (loadFailed) {
                    loadPerGameSettings(filename);
                    saveFailed = loadFailed = homeSettingsError()[0] != 0;
                    continue;
                }
                saveFailed = false; action = NavArb::ActSetBack;
            }
            else if (action == NavArb::ActSetBack) {
                if (loadFailed) {
                    if (!homeSettingsCanLeave()) continue;
                    perGameSettingsChanged = false;
                    break;
                }
                saveFailed = false; continue;
            }
            else if (action == NavArb::ActSetCheats && homeSettingsCanLeave()) {
                loadPerGameSettings(filename);
                if (homeSettingsError()[0]) continue;
                perGameSettingsChanged = false;
                break;
            } else continue;
        }
		if (!showPerGameSettings) {
			if ((action == NavArb::ActSetAccept) || (action == NavArb::ActSetBack)) {
				snd().playBack();
				break;
			}
		} else {
			if (action == NavArb::ActSetUp) {
				snd().playSelect();
				revertInternetBrowserText();
				revertDonorRomText();
				perGameSettings_cursorPosition--;
				if (perGameSettings_cursorPosition < 0) {
					perGameSettings_cursorPosition = perGameOps;
					firstPerGameOpShown = std::max(0, perGameOps-perGameVisibleRows+1);
				} else if (perGameSettings_cursorPosition < firstPerGameOpShown) {
					firstPerGameOpShown--;
				}
			}
			if (action == NavArb::ActSetDown) {
				snd().playSelect();
				revertInternetBrowserText();
				revertDonorRomText();
				perGameSettings_cursorPosition++;
				if (perGameSettings_cursorPosition > perGameOps) {
					perGameSettings_cursorPosition = 0;
					firstPerGameOpShown = 0;
				} else if (perGameSettings_cursorPosition >= firstPerGameOpShown+perGameVisibleRows) {
					firstPerGameOpShown++;
				}
			}

			if (action == NavArb::ActSetLeft) {
				switch (perGameOp[perGameSettings_cursorPosition]) {
					case 0:
						if (!flashcardKernelOnly) {
							perGameSettings_language--;
							if (perGameSettings_language < -2) perGameSettings_language = 7;
						}
						break;
					case 1:
						if (isHomebrew[CURPOS]) {
							perGameSettings_ramDiskNo--;
							if (perGameSettings_ramDiskNo < -1) perGameSettings_ramDiskNo = 9;
						} else {
							perGameSettings_saveNo--;
							if (perGameSettings_saveNo < 0) perGameSettings_saveNo = 9;
						}
						break;
					case 2:
						perGameSettings_dsiMode--;
						if (!isHomebrew[CURPOS]) {
							if ((perGameSettings_dsiMode == 1 && unitCode[CURPOS] == 0)
							 || (perGameSettings_dsiMode == 2 && unitCode[CURPOS] > 0)) perGameSettings_dsiMode--;
						}
						if (perGameSettings_dsiMode < -1) perGameSettings_dsiMode = 2-isHomebrew[CURPOS];
						if (!isHomebrew[CURPOS]) {
							if (perGameSettings_dsiMode == 2 && unitCode[CURPOS] > 0) perGameSettings_dsiMode--;
						}
						break;
					case 3:
						if ((perGameSettings_dsiMode==-1 ? (DEFAULT_DSI_MODE == TWLSettings::EDSMode || unitCode[CURPOS] == 0) : perGameSettings_dsiMode < 1) || !runInShown) {
							perGameSettings_boostCpu--;
							if (perGameSettings_boostCpu < -1) perGameSettings_boostCpu = 1;
						}
						break;
					case 4:
						if (((!isHomebrew[CURPOS] || !isModernHomebrew[CURPOS]) && unitCode[CURPOS] == 0) || (perGameSettings_dsiMode==-1 ? DEFAULT_DSI_MODE == TWLSettings::EDSMode : perGameSettings_dsiMode < 1) || !runInShown) {
							perGameSettings_boostVram--;
							if (perGameSettings_boostVram < -1) perGameSettings_boostVram = 1;
						}
						break;
					case 5:
						perGameSettings_cardReadDMA--;
						if (perGameSettings_cardReadDMA < -1) perGameSettings_cardReadDMA = 1;
						break;
					case 6:
						perGameSettings_directBoot = !perGameSettings_directBoot;
						break;
					case 7:
						if (!flashcardKernelOnly) {
							perGameSettings_bootstrapFile--;
							if (perGameSettings_bootstrapFile < -1) perGameSettings_bootstrapFile = 1;
						}
						break;
					case 8:
						perGameSettings_wideScreen--;
						if (perGameSettings_wideScreen < -1) perGameSettings_wideScreen = 1;
						break;
					case 11:
						perGameSettings_region--;
						if (!dsiFeatures() && perGameSettings_region == -1) {
							perGameSettings_region--;
						}
						if (perGameSettings_region < -2) perGameSettings_region = 5;
						break;
					case 12:
						perGameSettings_asyncCardRead--;
						if (perGameSettings_asyncCardRead < -1) perGameSettings_asyncCardRead = 1;
						break;
					case 13:
						perGameSettings_dsiwareBooter--;
						if (perGameSettings_dsiwareBooter < -1) perGameSettings_dsiwareBooter = 1;
						break;
					case 14:
						if (isHomebrew[CURPOS]) {
							perGameSettings_useBootstrap--;
							if (perGameSettings_useBootstrap < -1) perGameSettings_useBootstrap = 1;
						} else {
							perGameSettings_fcGameLoader--;
							if (!ms().kernelUseable && perGameSettings_fcGameLoader == 1) perGameSettings_fcGameLoader--;
							if (perGameSettings_fcGameLoader < -1) perGameSettings_fcGameLoader = 2;
						}
						break;
					case 16:
						perGameSettings_dsPhatColors--;
						if (perGameSettings_dsPhatColors < -1) perGameSettings_dsPhatColors = 1;
						break;
				}
				(ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSelect();
				perGameSettingsChanged = true;
			} else if ((action == NavArb::ActSetAccept) || (action == NavArb::ActSetRight)) {
				switch (perGameOp[perGameSettings_cursorPosition]) {
					case 0:
						if (!flashcardKernelOnly) {
							perGameSettings_language++;
							if (perGameSettings_language > 7) perGameSettings_language = -2;
						}
						break;
					case 1:
						if (isHomebrew[CURPOS]) {
							perGameSettings_ramDiskNo++;
							if (perGameSettings_ramDiskNo > 9) perGameSettings_ramDiskNo = -1;
						} else {
							perGameSettings_saveNo++;
							if (perGameSettings_saveNo > 9) perGameSettings_saveNo = 0;
						}
						break;
					case 2:
						perGameSettings_dsiMode++;
						if (!isHomebrew[CURPOS]) {
							if ((perGameSettings_dsiMode == 1 && unitCode[CURPOS] == 0)
							 || (perGameSettings_dsiMode == 2 && unitCode[CURPOS] > 0)) perGameSettings_dsiMode++;
						}
						if (perGameSettings_dsiMode > 2-isHomebrew[CURPOS]) perGameSettings_dsiMode = -1;
						break;
					case 3:
						if ((perGameSettings_dsiMode==-1 ? (DEFAULT_DSI_MODE == TWLSettings::EDSMode || unitCode[CURPOS] == 0) : perGameSettings_dsiMode < 1) || !runInShown) {
							perGameSettings_boostCpu++;
							if (perGameSettings_boostCpu > 1) perGameSettings_boostCpu = -1;
						}
						break;
					case 4:
						if (((!isHomebrew[CURPOS] || !isModernHomebrew[CURPOS]) && unitCode[CURPOS] == 0) || (perGameSettings_dsiMode==-1 ? DEFAULT_DSI_MODE == TWLSettings::EDSMode : perGameSettings_dsiMode < 1) || !runInShown) {
							perGameSettings_boostVram++;
							if (perGameSettings_boostVram > 1) perGameSettings_boostVram = -1;
						}
						break;
					case 5:
						perGameSettings_cardReadDMA++;
						if (perGameSettings_cardReadDMA > 1) perGameSettings_cardReadDMA = -1;
						break;
					case 6:
						perGameSettings_directBoot = !perGameSettings_directBoot;
						break;
					case 7:
						if (!flashcardKernelOnly) {
							perGameSettings_bootstrapFile++;
							if (perGameSettings_bootstrapFile > 1) perGameSettings_bootstrapFile = -1;
						}
						break;
					case 8:
						perGameSettings_wideScreen++;
						if (perGameSettings_wideScreen > 1) perGameSettings_wideScreen = -1;
						break;
					case 9:
#ifdef HOME_GUEST
						if (action == NavArb::ActSetAccept) { saveFailed = !wholeMenu(HOME_THEN_OPTIONS, filename); continue; }
#else
					  if (action == NavArb::ActSetAccept) {
						const char* pathDefine = a7mbk6[CURPOS] == 0x080037C0 ? "DONORTWLONLY_NDS_PATH" : "DONORTWL_NDS_PATH"; // SDK5.x (TWL)
						if (arm7size == 0x26CC8
						 || arm7size == 0x28E54
						 || arm7size == 0x29EE8) {
							pathDefine = a7mbk6[CURPOS] == 0x080037C0 ? "DONORTWLONLY0_NDS_PATH" : "DONORTWL0_NDS_PATH"; // SDK5.0 (TWL)
						} else if (SDKVersion > 0x5000000
								 && (arm7size==0x23708
								  || arm7size==0x2378C
								  || arm7size==0x237F0
								  || arm7size==0x26370
								  || arm7size==0x2642C
								  || arm7size==0x26488
								  || arm7size==0x27618
								  || arm7size==0x2762C
								  || arm7size==0x29CEC)) {
							pathDefine = "DONOR5_NDS_PATH"; // SDK5.x (NTR)
						} else if (SDKVersion > 0x5000000
								 && (arm7size==0x26BEC)) {
							pathDefine = "DONOR5_NDS_PATH_ALT"; // SDK5.x (NTR)
						} else if (SDKVersion > 0x2000000 && SDKVersion < 0x3000000
								&& (arm7size == 0x2619C
								 || arm7size == 0x262A0
								 || arm7size == 0x26A60
								 || arm7size == 0x27218
								 || arm7size == 0x27224
								 || arm7size == 0x2724C
								 || arm7size == 0x27280)) {
							pathDefine = "DONOR20_NDS_PATH"; // SDK2.0
						}
						std::string romFolderNoSlash = ms().romfolder[ms().secondaryDevice];
						RemoveTrailingSlashes(romFolderNoSlash);
						const char *bootstrapinipath = sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC;
						CIniFile bootstrapini(bootstrapinipath);
						bootstrapini.SetString("NDS-BOOTSTRAP", pathDefine, romFolderNoSlash+"/"+filename);
						if (!bootstrapini.SaveIniFile(bootstrapinipath)) { snd().playWrong(); setAsDonorRom = "Couldn't save"; continue; }   // A tries again
						setAsDonorRom = STR_DONE;
					  }
#endif
						break;
					case 11:
						perGameSettings_region++;
						if (!dsiFeatures() && perGameSettings_region == -1) {
							perGameSettings_region++;
						}
						if (perGameSettings_region > 5) perGameSettings_region = -2;
						break;
					case 12:
						perGameSettings_asyncCardRead++;
						if (perGameSettings_asyncCardRead > 1) perGameSettings_asyncCardRead = -1;
						break;
					case 13:
						perGameSettings_dsiwareBooter++;
						if (perGameSettings_dsiwareBooter > 1) perGameSettings_dsiwareBooter = -1;
						break;
					case 14:
						if (isHomebrew[CURPOS]) {
							perGameSettings_useBootstrap++;
							if (perGameSettings_useBootstrap > 1) perGameSettings_useBootstrap = -1;
						} else {
							perGameSettings_fcGameLoader++;
							if (!ms().kernelUseable && perGameSettings_fcGameLoader == 1) perGameSettings_fcGameLoader++;
							if (perGameSettings_fcGameLoader > 2) perGameSettings_fcGameLoader = -1;
						}
						break;
					case 15:
#ifdef HOME_GUEST
						if (action == NavArb::ActSetAccept) { saveFailed = !wholeMenu(HOME_THEN_OPTIONS, filename); continue; }
#else
					  if (action == NavArb::ActSetAccept) {
						std::string romFolderNoSlash = ms().romfolder[ms().secondaryDevice];
						RemoveTrailingSlashes(romFolderNoSlash);
						ms().internetBrowserPath = romFolderNoSlash+"/"+filename;
						if (!ms().saveSettings()) { snd().playWrong(); setAsInternetBrowser = "Couldn't save"; continue; }
						setAsInternetBrowser = STR_DONE;
					  }
#endif
						break;
					case 16:
						perGameSettings_dsPhatColors++;
						if (perGameSettings_dsPhatColors > 1) perGameSettings_dsPhatColors = -1;
						break;
					case 18:
						if (action == NavArb::ActSetAccept) remapButtons();
						break;
				}
				(ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSelect();
				perGameSettingsChanged = true;
			}

			if (action == NavArb::ActSetBack) {
				snd().playBack();
				if (perGameSettingsChanged) {
                    if (!savePerGameSettings(filename)) {
                        snd().playWrong(); saveFailed = true; continue;
                    }
					perGameSettingsChanged = false;
				}
				break;
			}
		}
		if ((action == NavArb::ActSetCheats) && !isHomebrew[CURPOS] && showCheats) {
#ifdef HOME_GUEST
			saveFailed = !wholeMenu(HOME_THEN_CHEATS, filename);
#else
			if (!dsiFeatures()) {
				// Unload music, SFX data, and photo buffer in DS mode to fit the cheat list
				snd().unloadStream();
				snd().unloadSfxData();
				tex().unloadPhotoBuffer();
			}
			{
				(ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSelect();
				CheatCodelist codelist;
				codelist.selectCheats(filename);
			}
			if (!dsiFeatures()) {
				snd().loadStream(false);
				snd().beginStream();
				snd().reloadSfxData();
				tex().reloadPhotoBuffer();
			}
#endif
		}
	}
	showdialogbox = within && ms().theme != TWLSettings::EThemeHBL && ms().theme != TWLSettings::EThemeSaturn;
	if (ms().theme == TWLSettings::EThemeHBL) {
		displayGameIcons = true;
		dbox_showIcon = false;
	} else if (ms().theme == TWLSettings::EThemeSaturn) {
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		clearText();
		currentBg = 0;
		displayGameIcons = true;
		fadeType = true;
		snd().playStartup();
	} else {
		clearText();
	}
	updateText(false);
}

// The gate: resident, and the only way into the page.
COLD_GATE void perGameSettings (std::string filename, bool* dsiBinariesFound, bool* dsiBinariesChecked) {
#ifdef COLD_TILES
	const bool there = coldPageEnsure(ColdPagePerGameSettings) && coldPageInstead(ColdPageToday);
#else
	const bool there = coldPageEnsure(ColdPagePerGameSettings);
#endif
	if (!there) { // unreadable page (never in a correct install)
		snd().playWrong();                          // the press still answers; the screen does not open
		perGameSettingsAsked = 0;
		return;
	}
	perGameSettingsPage(std::move(filename), dsiBinariesFound, dsiBinariesChecked);
}

#ifdef WIDE_TILES
// For the new page "Options": the same lines, asked without a page
COLD_PAGE_CODE(pgs) static bool gameLines(std::string filename, PerGameLines &to) {
	GameFile file; GameLines has;
	if (extension(filename, {".argv"})) filename = argvProgramOf(filename.c_str());
	if (!readGameFile(filename, file)) return false;
	linesOf(file, has);
	to = PerGameLines();
	if (!has.any) return true;                     // today's page shows none of them then
	for (int i = 0; i < has.count; ++i) to.shown |= 1u << has.op[i];
	to.forbidden = has.forbidden; to.cheats = has.cheats;
	return true;
}
COLD_GATE bool perGameLines(const std::string &filename, PerGameLines &to) { return coldPageEnsure(ColdPagePerGameSettings) && gameLines(filename, to); }
#endif

std::string getSavExtension(void) {
	if (ms().saveLocation == TWLSettings::EGamesFolder || perGameSettings_saveNo == 0) {
		return ".sav";
	} else {
		return ".sav" + std::to_string(perGameSettings_saveNo);
	}
}

std::string getPubExtension(void) {
	if (ms().saveLocation == TWLSettings::EGamesFolder || perGameSettings_saveNo == 0) {
		return ".pub";
	} else {
		return ".pu" + std::to_string(perGameSettings_saveNo);
	}
}

std::string getPrvExtension(void) {
	if (ms().saveLocation == TWLSettings::EGamesFolder || perGameSettings_saveNo == 0) {
		return ".prv";
	} else {
		return ".pr" + std::to_string(perGameSettings_saveNo);
	}
}

std::string getBnrExtension(void) {
	if (ms().saveLocation == TWLSettings::EGamesFolder || perGameSettings_saveNo == 0) {
		return ".bnr";
	} else {
		return ".bn" + std::to_string(perGameSettings_saveNo);
	}
}

std::string getImgExtension(int number) {
	if (number == 0) {
		return ".img";
	} else {
		return ".img" + std::to_string(number);
	}
}
