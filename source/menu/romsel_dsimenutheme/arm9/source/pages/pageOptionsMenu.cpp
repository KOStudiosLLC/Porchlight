// What a game's options ask of the menu (pageOptions.h).
#ifdef WIDE_TILES
#include "pageOptions.h"
#include "../coldPages.h"
#include "../fileBrowse.h"
#include "../graphics/fontHandler.h"
#include "../navArtwork.h"
#ifndef HOME_GUEST
#include "../navLibrary.h"
#include "../navGameKey.h"
#include "navGenres.h"
#endif
#include "../ndsheaderbanner.h"
#include "../perGameSettings.h"
#include "myDSiMode.h"
#include "common/bootstrappaths.h"
#include "common/bootstrapsettings.h"
#include "common/flashcard.h"
#include "common/homeGuestFixed.h"
#include "common/homeSettingsStore.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#ifdef HOME_GUEST
#include "../homeGuest/menuHome.h"
#include "common/inifile.h"
#endif
#include <nds.h>
#include <cerrno>
extern u16 *colorTable;
extern bool useTwlCfg;

static bool full = false;                                          // the plain file of a game says no more than that
// The saving lies in a page of the program that is loaded when it is wanted (coldPages.h). In Home the card may still owe an answer after a refusal: it is asked for here.
COLD_GATE bool OptionsPage::save(const std::string &file) {
	homeSettingsAnew(); errno = 0;
	if (coldPageEnsure(ColdPagePerGameSettings) && savePerGameSettings(file)) return true;
	full = errno == ENOSPC; homeSettingsCanLeave();
	return false;
}
OptionsPage::Why OptionsPage::why() {
	switch (homeSettingsFault()) {
		case HomeSettingsFault::Damaged: return Damaged; case HomeSettingsFault::Slots: return Slots; case HomeSettingsFault::Unsure: return Unsure; case HomeSettingsFault::Away: return Away;
		default: return full ? Full : Card;
	}
}
bool OptionsPage::shows(std::u16string_view t) { return compactFont->covers(t); }
extern void navDeferPreferencesSave();                              // fileBrowse.cpp
const char *OptionsPage::genre(int by) {
#ifdef HOME_GUEST
    return nullptr;  // only the full menu can rebuild the index
#else
    const std::string path = navSlotPath(CURPOS);
    if (path.empty()) return nullptr;
    const int picked = navLibraryGenre(path, by);
    if (by) navDeferPreferencesSave();
    return picked < 0 ? "Auto" : NavGenres::name(picked);
#endif
}
bool OptionsPage::artTwice() { return NavArtwork::both(CURPOS); }
bool OptionsPage::artOriginal() { return NavArtwork::original(CURPOS); }
void OptionsPage::artTurn() { NavArtwork::choose(CURPOS, !artOriginal()); navDeferPreferencesSave(); }
bool OptionsPage::load(const std::string &file, OptionsSays &to) {
#ifdef HOME_GUEST
	static bool asked = false;                                     // the console's colour memory: main.cpp, gameStartSettings
	if (!asked) { asked = true; CIniFile ini(BOOTSTRAP_INI); sys().colourMemoryIs(ini.GetInt("NDS-BOOTSTRAP", "COLOUR_MEMORY", 0)); }
#endif
	full = false; loadPerGameSettings(file); if (homeSettingsError()[0]) return false;
	static constexpr s8 today[OptLines] = {0, 18, 16, 2, 3, 5, 12, 4};     // the numbers of these lines on today's page
	PerGameLines is; if (!perGameLines(file, is)) return false;
	for (int l = 0; l < OptLines; ++l) { to.there |= ((is.shown | is.forbidden) >> today[l] & 1) << l; to.fixed |= (is.forbidden >> today[l] & 1) << l; }
#ifdef HOME_GUEST
	to.paused = homeMenuPausedSelection();
#endif
	to.homebrew = isHomebrew[CURPOS]; to.half = unitCode[CURPOS] > 0 || (to.homebrew && isModernHomebrew[CURPOS]);
	to.dsi = to.homebrew ? isModernHomebrew[CURPOS] : unitCode[CURPOS] > 0 && DEFAULT_DSI_MODE;
	const bool ours = (dsiFeatures() && !bs().b4dsMode) || !ms().secondaryDevice;
	to.fast = !to.homebrew && ours && ms().boostCpuForClut && sys().dsiWramAccess() && !sys().dsiWramMirrored() && !(to.fixed >> OptColours & 1); to.table = colorTable;
	to.kernel = ms().secondaryDevice && !to.homebrew && unitCode[CURPOS] == 2 && (perGameSettings_fcGameLoader == -1 ? ms().fcGameLoader : perGameSettings_fcGameLoader) != TWLSettings::ENdsBootstrap;
	to.console = useTwlCfg ? *(u8 *)HG_RELOC(0x02000406) : PersonalData->language; if (to.console > 7) to.console = 1;
	to.language = ms().gameLanguage >= 0 && ms().gameLanguage <= 7 ? int(ms().gameLanguage) : to.console;
	return true;
}
#endif
