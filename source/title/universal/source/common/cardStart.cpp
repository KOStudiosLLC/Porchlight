#include "common/cardStart.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <nds.h>
#include <unistd.h>

#include "colorLutBlacklist.h"
#include "common/inifile.h"
#include "common/nitrofs.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "defaultSettings.h"
#include "myDSiMode.h"
#include "twlClockExcludeMap.h"

extern const char *mainSrldrPath(const bool sdPath);
extern u16 *colorTable;

static const char SECTION[] = "NDS-BOOTSTRAP", CARD[] = "slot1:", OTHER_WAY[] = "sd:/_nds/TWiLightMenu/slot1launch.srldr";

static const char *loaderThatSays(const char *file) {
	if (!isDSiMode() || !sys().isRunFromSD() || sys().arm7SCFGLocked() || ms().consoleModel != TWLSettings::EDSiRetail) return NULL;
	const char *const loader = ms().bootstrapFile ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds";
	return bootFSInit(loader) && access(file, F_OK) == 0 ? loader : NULL;
}
const char *cardStartLoader() {
	return ms().slot1LaunchMethod == TWLSettings::EDirect && access(OTHER_WAY, F_OK) == 0 ? loaderThatSays("boot:/slot1.txt") : NULL;
}
const char *systemMenuLoader() {
	return access("sd:/hiya.dsi", F_OK) == 0 && access("sd:/title/00030017", F_OK) == 0 ? loaderThatSays("boot:/sysmenu.txt") : NULL;
}

template <size_t N> static bool in(const char (&list)[N][4], const char *code) {
	for (const auto &one : list) if (memcmp(code, one, 3) == 0) return true;
	return false;
}

// What is the same for all of these, and nothing left of the last game's
static void settingsFor(CIniFile &ini, const char *name) {
	ini.SetString(SECTION, "NDS_PATH", name);
	for (const char *none : {"APP_PATH", "SAV_PATH", "PRV_PATH", "BNR_PATH", "HOMEBREW_ARG", "MANUAL_PATH"}) ini.SetString(SECTION, none, "");
	ini.SetString(SECTION, "RAM_DRIVE_PATH", "sd:/null.img");
	ini.SetString(SECTION, "QUIT_PATH", mainSrldrPath(true));
	ini.SetString(SECTION, "GUI_LANGUAGE", ms().getGuiLanguageString());
	ini.SetInt(SECTION, "PHAT_COLORS", DEFAULT_PHAT_COLORS);
	ini.SetInt(SECTION, "CARD_READ_DMA", DEFAULT_CARD_READ_DMA);
	ini.SetInt(SECTION, "ASYNC_CARD_READ", DEFAULT_ASYNC_CARD_READ);
	ini.SetInt(SECTION, "DONOR_SDK_VER", 0);
	ini.SetInt(SECTION, "PATCH_MPU_REGION", 0);
	ini.SetInt(SECTION, "PATCH_MPU_SIZE", 0);
	ini.SetInt(SECTION, "FORCE_SLEEP_PATCH", ms().forceSleepPatch);
	ini.SetInt(SECTION, "SAVE_RELOCATION", TWLSettings::ERelocOnSDCard);
	static const char *const keys[] = {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"};
	for (int i = 0; i < 12; i++) ini.SetInt(SECTION, std::string("REMAPPED_KEY_") + keys[i], i);

	remove("sd:/_nds/nds-bootstrap/cheatData.bin");
	remove("sd:/_nds/nds-bootstrap/wideCheatData.bin");
	remove("sd:/_nds/nds-bootstrap/esrb.bin");
}

void systemMenuSettings(CIniFile &ini) {
	settingsFor(ini, "sysmenu:");
	if (access(OTHER_WAY, F_OK) == 0) ini.SetString(SECTION, "SLOT1_OTHER_PATH", OTHER_WAY);   // for a real card started from there
	ini.SetInt(SECTION, "LANGUAGE", -1);   // the console's own
	ini.SetInt(SECTION, "REGION", -1);
	ini.SetInt(SECTION, "USE_ROM_REGION", 1);
	ini.SetInt(SECTION, "DSI_MODE", 1);
	ini.SetInt(SECTION, "BOOST_CPU", 1);
	ini.SetInt(SECTION, "BOOST_VRAM", 1);
}

void cardStartSettings(CIniFile &ini, const char *code) {
	int dsiMode = -1, boostCpu = -1, boostVram = -1;
	bool letters = true;
	for (int i = 0; i < 4; i++) letters = letters && isalnum((unsigned char)code[i]);
	if (letters) {   // where slot1launch looks for a card's own settings
		char path[64];
		snprintf(path, sizeof(path), "sd:/_nds/TWiLightMenu/gamesettings/slot1/%.4s.ini", code);
		CIniFile own(path);
		dsiMode = own.GetInt("GAMESETTINGS", "DSI_MODE", -1);
		boostCpu = own.GetInt("GAMESETTINGS", "BOOST_CPU", -1);
		boostVram = own.GetInt("GAMESETTINGS", "BOOST_VRAM", -1);
	}
	if (boostCpu == -1) boostCpu = colorTable && sys().dsiWramAccess() && !sys().dsiWramMirrored() && !in(colorLutBlacklist, code) ? ms().boostCpuForClut : DEFAULT_BOOST_CPU;
	if (!ms().ignoreBlacklists && in(twlClockExcludeList, code)) boostCpu = false;

	settingsFor(ini, CARD);
	ini.SetString(SECTION, "SLOT1_OTHER_PATH", OTHER_WAY);
	ini.SetInt(SECTION, "LANGUAGE", ms().gameLanguage);
	ini.SetInt(SECTION, "REGION", ms().gameRegion);
	ini.SetInt(SECTION, "USE_ROM_REGION", ms().useRomRegion);
	ini.SetInt(SECTION, "DSI_MODE", dsiMode == -1 ? DEFAULT_DSI_MODE : dsiMode);
	ini.SetInt(SECTION, "BOOST_CPU", boostCpu);
	ini.SetInt(SECTION, "BOOST_VRAM", boostVram == -1 ? DEFAULT_BOOST_VRAM : boostVram);
}

bool cardStartedSo(CIniFile &ini) {
	return ini.GetString(SECTION, "NDS_PATH", "") == CARD;
}
