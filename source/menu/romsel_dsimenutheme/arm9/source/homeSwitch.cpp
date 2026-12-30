#include "graphics/launchStill.h"
#include "homeSwitch.h"
#include "homePaper.h"
#include "homeSwitchRules.h"
#include "sound.h"
#include <algorithm>
#include <memory>
#include <stdio.h>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "common/bootstrappaths.h"
#include "common/bootstrapsettings.h"
#include "common/cardStart.h"
#include "common/flashcard.h"
#include "common/homeGuestFixed.h"
#include "common/homeNotes.h"
#include "common/homeSettingsStore.h"
#include "common/inifile.h"
#include "common/logging.h"
#include "common/nds_loader_arm9.h"
#include "common/playedMark.h"
#include "common/saveFile.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "cheat.h"
#include "defaultSettings.h"
#include "graphics/ThemeConfig.h"
#include "fileBrowse.h"
#include "fileCopy.h"
#include "gameWait.h"
#ifndef HOME_GUEST
#include "common/homePlaces.h"
#endif
#include "iconTitle.h"
#include "myDSiMode.h"
#include "navHistory.h"
#include "navLibrary.h"
#include "ndsheaderbanner.h"
#include "perGameSettings.h"

namespace {
HomeSwitch::Taken taken;
bool pending = false, hidden = false, closed = false, straight = false, again = false, justOn = false, checks = false, asks = false;
unsigned then = 0;
std::string folder, name;

// The 4-character game code at 0x0C of an .nds header; false if unreadable.
bool headerGameCode(const std::string &path, char code[4]) {
	if (path.empty()) return false;
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	const bool ok = fseek(f, 0x0C, SEEK_SET) == 0 && fread(code, 1, 4, f) == 4;
	fclose(f);
	return ok;
}
} // namespace

void homeSwitchCapture() {
#ifndef HOME_GUEST
	// The reboot area (0x02000000..0x020001FF) is outside this program's image,
	// which starts at 0x02004000, and nothing before this point writes it.
	taken = HomeSwitch::take((uint8_t *)HomeSwitch::RebootAreaBase);
	justOn = !taken.requested && HomeSwitch::atPowerOn((const uint8_t *)HomeSwitch::RebootAreaBase);
	again = !taken.requested && HomeSwitch::takeRestart((uint8_t *)HomeSwitch::RebootAreaBase);
	closed = !taken.requested && !again && HomeSwitch::takeClosed((uint8_t *)HomeSwitch::RebootAreaBase);
#endif
}

#ifndef HOME_GUEST
extern void unlaunchRomBoot(std::string_view rom);
extern void cardStart(const char *loader, bool again);

// The last game starts again, but not straight on from here: main.srldr does it, as at every restart that did not open this
// menu (home_close.h).
static void restartOldWay(const char *why) {
	logPrint("Restart: through main.srldr (%s)\n", why);
	homePaperEnd();
	*(vu32 *)HomeSwitch::RebootAreaBase = HOME_RESTART_BIT;
	*(vu32 *)(HomeSwitch::RebootAreaBase + 4) = HomeSwitch::Rset;
	const char *argv[1] = {"sd:/_nds/TWiLightMenu/main.srldr"};
	runNdsFile(argv[0], 1, argv, true, true, false, false, true, true, false, -1);
	unlaunchRomBoot(argv[0]);
}

// A real card's game: it was started through nds-bootstrap, and that finds everything as it was.
static void restartCard() {
	CIniFile ini(BOOTSTRAP_INI);
	const char *const loader = cardStartedSo(ini) ? cardStartLoader() : nullptr;
	if (!loader) return;
	logPrint("Restart: the card\n");
	gameWaitCardAgain();
	cardStart(loader, true);
}

// "Recently played" and "Most played" of the sorted folders (fileBrowse.cpp, where a launch is committed).
// In the order they were played; the two files are written once for all of them.
struct Played { std::string folder, file; int times; };
static void rememberPlayed(const std::vector<Played> &games) {
	if (!playedMarkBegin(true)) return;
	const char *const recentPath = "sd:/_nds/TWiLightMenu/extras/recentlyplayed.ini", *const timesPath = "sd:/_nds/TWiLightMenu/extras/timesplayed.ini";
	CIniFile recent(recentPath), times(timesPath);
	for (const auto &[folder, file, often] : games) {
		std::vector<std::string> played;
		recent.GetStringVector("RECENT", folder, played, ':');
		const auto it = std::find(played.begin(), played.end(), file);
		if (it != played.end()) played.erase(it);
		played.insert(played.begin(), file);
		recent.SetStringVector("RECENT", folder, played, ':');
		times.SetInt(folder, file, times.GetInt(folder, file, 0) + often);
	}
	recent.SaveIniFile(recentPath);
	times.SaveIniFile(timesPath);
	playedMarkEnd(true);
}

// From one open game to the other nobody passes this menu, nor is anything written for it but the place of the one that comes: its count. All of that is taken here
// as if Home had started it, in the order it was played; what this menu started itself it has noted then.
static std::string begun;      // the start the places tell of: the last one, by a menu or by Home
static int playedTo = -1;      // the count up to which it is noted then; -1: nobody could say
static bool lastFromCard();
static void playedByHops() {
	auto &games = bs().startedByHome;
	begun = games.empty() ? ms().romPath[0] : games[0].path;
	if (!sdFound() || bs().playedBefore < 0 || (games.empty() && !lastFromCard())) return;
	std::vector<HomeStarted::Visit> played, closed;
	const uint32_t top = homePlacesSince(bs().playedBefore, played);
	HomeNotes::closedOnes(0, bs().playedBefore, closed);
	for (auto &c : closed) if (c.turn < top) played.push_back(std::move(c));      // (above it: a note that was noted before, and could not be taken away)
	playedTo = top;
	auto all = HomeStarted::withVisits(games, std::move(played));
	if (games.empty() && all.size() == 1 && !strcasecmp(all[0].path.c_str(), begun.c_str())) return;      // that start itself, and nothing after it
	games = std::move(all);
}

// Home started the last games itself and may not write to the card: what the menu notes at a start is still the game's before them
// (a restart asked for by the game would open that one). First thing at the menu's next start; Recent: navLibrary.cpp, load.
static void catchUp() {
	playedByHops();
	const auto &games = bs().startedByHome;   // the last one first
	if (games.empty() || sys().cardsAreReadOnly()) return;
	const std::string &path = games[0].path;
	logPrint("Played last: %s, and %d before it\n", path.c_str(), (int)games.size() - 1);
	ms().romPath[0] = path;
	ms().romfolder[0] = HomeSwitch::folderOf(path);
	ms().launchType[0] = TWLSettings::ESDFlashcardLaunch;
	ms().previousUsedDevice = ms().slot1Launched = ms().homebrewBootstrap = ms().homebrewHasWide = false;
	ms().saveSettings();
	if (ms().updateRecentlyPlayedList) {
		std::vector<Played> played;
		for (auto it = games.rbegin(); it != games.rend(); ++it) played.push_back({HomeSwitch::folderOf(it->path), HomeSwitch::nameOf(it->path), it->times});
		rememberPlayed(played);
	}
	navLibraryCatchUp();
	CIniFile ini(BOOTSTRAP_INI);   // last: until here it would only be done again
	ini.SetInt("NDS-BOOTSTRAP", "STARTED_BY_HOME", 0);
	HomeStarted::write(ini, {});
	if (playedTo >= 0) ini.SetInt("NDS-BOOTSTRAP", "PLAYED_BEFORE", bs().playedBefore = playedTo);
	ini.SaveIniFile(BOOTSTRAP_INI);
	if (!navLibraryPending()) bs().startedByHome.clear();   // else Recent has them from here, and is saved again later
}

static void resolveRestart() {
	const std::string &last = ms().romPath[0];
	struct stat st;
	if (ms().slot1Launched) restartCard();
	if (ms().previousUsedDevice || ms().slot1Launched || ms().launchType[0] != TWLSettings::ESDFlashcardLaunch) restartOldWay("another kind of start");
	if (!sdFound() || last.compare(0, 4, "sd:/") != 0 || stat(last.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) restartOldWay("no file");
	folder = HomeSwitch::folderOf(last);
	name = HomeSwitch::nameOf(last);
	logPrint("Restart: %s\n", last.c_str());
	ms().secondaryDevice = false;
	pending = hidden = true;
}
#endif

#ifndef HOME_GUEST
// The last game is the one that was played, also when it came by a hop (common/homePlaces.h): from here on for all of the menu.
static bool lastFromCard() {
	return sdFound() && !ms().previousUsedDevice && !ms().slot1Launched && ms().launchType[0] == TWLSettings::ESDFlashcardLaunch;
}
static void placeThatRuns() {
	if (!lastFromCard()) return;
	if (!sys().cardsAreReadOnly()) {
		const std::string refused = homePlaceOpened(begun, again, taken.requested && taken.valid ? taken.path : "");
		if (!refused.empty() && !taken.requested) {   // it was to come out of its place and could not: started as if somebody had chosen it, and the start says so
			logPrint("It waited: %s\n", refused.c_str());
			again = false;
			folder = HomeSwitch::folderOf(refused);
			name = HomeSwitch::nameOf(refused);
			ms().secondaryDevice = false;
			ms().romfolder[0] = folder;
			pending = hidden = true;
			return;
		}
	}
	if (playedTo >= 0 && !sys().cardsAreReadOnly()) return;   // catchUp has it already
	const std::string ran = homePlacePlayed(begun, false);
	if (ran.empty() || !strcasecmp(ran.c_str(), ms().romPath[0].c_str())) return;
	logPrint("Last game: %s, by a hop\n", ran.c_str());
	ms().romPath[0] = ran;
}
#endif

// The game of a Switch does not start: the one that was to make room for it waits as before.
static void notStarted() {
#ifndef HOME_GUEST
	if (sdFound() && !sys().cardsAreReadOnly()) homePlaceNotesEnd("");
#endif
}

void homeSwitchResolve() {
#ifndef HOME_GUEST
	catchUp();
	placeThatRuns();
	if (again && sys().cardsAreReadOnly()) again = false;   // no game starts on a card that needs a check, main.srldr's neither: the menu, which says so
	if (again) resolveRestart();
#endif
	if (!taken.requested) return;
	if (taken.valid && taken.then) {   // no start: a Home that had closed its game wants the whole menu for something (home_then.h)
		std::string tile = taken.path;
		constexpr size_t behind = sizeof(HOME_THEN_FOLDER) - 1;
		if (tile.size() > behind && !tile.compare(tile.size() - behind, behind, HOME_THEN_FOLDER)) tile.resize(tile.size() - behind);
		folder = HomeSwitch::folderOf(tile);
		name = HomeSwitch::nameOf(tile);
		then = taken.then;
		ms().secondaryDevice = false;
		if (!taken.recent) ms().romfolder[0] = folder;
		logPrint("Home asks: %u %s\n", then, tile.c_str());
		return;
	}
	HomeSwitch::Facts facts;
	std::string target = taken.valid ? taken.path : "";
	if (taken.valid) {
		// The game this menu launched last is the one Home closed; a record that
		// names another one was not written for this boot. A game of another console ran in its emulator: that one's code.
		std::string last = ms().slot1Launched ? CARD_START_FILE : ms().romPath[ms().previousUsedDevice];
		// It is in the file that names this very game as what it was to open; an emulator with its disk in memory is in the usual one.
		if (HomeSwitch::otherConsole(last)) {
			CIniFile own(HOMEBREW_INI);
			last = own.GetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "") == last ? own.GetString("NDS-BOOTSTRAP", "NDS_PATH", "")
			                                                                 : CIniFile(BOOTSTRAP_INI).GetString("NDS-BOOTSTRAP", "NDS_PATH", "");
		}
		facts.lastLaunchKnown = headerGameCode(last, facts.lastLaunchGameCode);
#ifndef HOME_GUEST
		// Home let it wait before it asked for the Switch: then no place runs, and the one left last names it.
		char left[4];
		if (facts.lastLaunchKnown && memcmp(facts.lastLaunchGameCode, taken.activeGameCode, 4) != 0 && lastFromCard()
			&& headerGameCode(homePlacePlayed(begun, true), left) && memcmp(left, taken.activeGameCode, 4) == 0) memcpy(facts.lastLaunchGameCode, left, 4);
#endif
		struct stat st;
		const auto isThere = [&](const std::string &path) { return sdFound() && stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode); };
		facts.targetExists = isThere(target);
		if (const std::string own = HomeSwitch::withoutBehind(target); !facts.targetExists && !own.empty() && isThere(own)) {
			target = own;
			facts.targetExists = true;
		}
		if (facts.targetExists) facts.targetCodeKnown = headerGameCode(target, facts.targetGameCode);
	}
	const HomeSwitch::Outcome outcome = HomeSwitch::decide(taken, facts);
	logPrint("Home switch: %s %s\n", HomeSwitch::outcomeName(outcome), target.c_str());
	if (outcome != HomeSwitch::Outcome::Launch) {   // the ordinary menu (no notice surface yet)
		notStarted();
		return;
	}
	folder = HomeSwitch::folderOf(target);
	name = HomeSwitch::nameOf(target);
	ms().secondaryDevice = false;
	ms().romfolder[0] = folder;
	pending = hidden = true;
}

bool homeSwitchLaunchPending() { return pending; }
unsigned homeSwitchThen() { return then; }
bool homeSwitchThenRecent() { return taken.recent; }
// The list of all games knows a tile by its whole path, a folder by its name.
bool homeSwitchThenIs(uint32_t mark) { return mark == taken.mark || (asks && mark == homeThenMark((folder + (folder.back() == '/' ? "" : "/") + name).c_str())); }
void homeSwitchChecks() { checks = pending; }
bool homeSwitchAsks() {
	if (!checks || !pending || !hidden) return false;
	asks = true; then = HOME_THEN_START;
	taken.recent = false; taken.mark = homeThenMark(name.c_str());
	return true;
}
void homeSwitchThenDone() { then = 0; }
const std::string &homeSwitchFolder() { return folder; }
const std::string &homeSwitchName() { return name; }

void homeSwitchFinish(bool launched, const char *why) {
	if (!pending) return;
	pending = false;
	if (!launched) notStarted();
	if (!launched) homeSwitchRevealMenu();
#ifndef HOME_GUEST
	else if (hidden && !again && !taken.rang) snd().launchAlone();   // the player started it in Home, which had no way to ring it; again: the game itself did
#endif
	logPrint("Home switch: %s (%s)\n", launched ? "launching" : "abandoned, menu opens", why);
}

bool homeSwitchFollowsHome() { return closed || taken.requested; }
bool homeSwitchFromPage() { return taken.valid && taken.then == HOME_THEN_PLACE; }
bool homeSwitchRestartWaits() { return again; }
bool homeSwitchAtPowerOn() { return justOn; }
bool homeSwitchMenuHidden() { return hidden; }
void homeSwitchRevealMenu() {
	if (!hidden) return;
	hidden = false;
#ifndef HOME_GUEST
	// what the start left out because nobody would have heard it
	if (ms().theme == TWLSettings::EThemeSaturn) return;
	snd().launchStays(false);
	snd().loadSfxData();
	snd().loadStream(false);
#endif
}

bool homeSwitchStraight() { return straight; }

extern bool dsModeForced;
extern const char *homebrewLoader(void);
extern u32 saveSizeOf(const char *gameTid);
extern std::string gameSavePath(const std::string &folder, const std::string &name);
extern void gameStartSettings(CIniFile &ini, const std::string &folder, const std::string &name, const std::string &path);
extern std::string savePathFor(const std::string &folder, const std::string &name);

namespace {
// A colour table changes every picture and the processor's speed (main.cpp, setClockSpeed): the theme's start reads it.
bool colourTable() {
	char set[128] = {0}, path[256];
	FILE *f = fopen("sd:/_nds/colorLut/currentSetting.txt", "rb");
	if (!f) return false;
	fread(set, 1, sizeof(set) - 1, f);
	fclose(f);
	snprintf(path, sizeof(path), "sd:/_nds/colorLut/%s.lut", set);
	return getFileSize(path) == 0x10000;
}

// The launch checks of fileBrowse.cpp (prepareGameLaunch), as far as they end without a word: null, or what stands in the way.
// One list for both starts without the menu: straight on after a Switch, and Home's own.
const char *consoleNotStraight() {
	if (sys().cardsAreReadOnly()) return "read-only";
	if (!sys().isRunFromSD() || !HG_GUEST_VALUE(isDSiMode() && dsiFeatures(), true) || bs().b4dsMode || HG_GUEST_VALUE(sys().arm7SCFGLocked(), false)) return "console";   // Home: homeStartText
	if (ms().consoleModel >= 2 || ms().macroMode || !navLibraryEnabled()) return "menu";
	if (ms().previousUsedDevice || ms().esrbRatingScreen) return "setting";
	return nullptr;
}
bool dsKind(const std::string &name) { return extension(name, {".nds", ".dsi", ".ids", ".srl", ".app"}); }
// The game's file, in the folder that is open. It fills the slot CURPOS and its options. In pieces of about one file each: Home asks for them
// while something moves above its question. True: that was the last, or there is a reason.
bool gamePiece(int piece, const std::string &name, const char *&why) {
	why = nullptr;
	switch (piece) {
	case 0:
		dsModeForced = false;
		bnrRomType[CURPOS] = 0;
		getGameInfo(false, name.c_str(), CURPOS);
		if (!isValid[CURPOS] || isTwlm[CURPOS] || isUnlaunch[CURPOS] || isDSiWare[CURPOS]) why = "game";
		return why;
	case 1:
		loadPerGameSettings(name);
		if (homeSettingsError()[0]) why = "options";   // the menu asks (main.cpp optionsReadOrAccepted)
		else if (isHomebrew[CURPOS]) { why = HG_GUEST_VALUE(homebrewLoader(), nullptr) ? nullptr : "homebrew"; return true; }   // none of what is looked at for a game
		return why;
	case 2: {
		const bool nightly = perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile;
		if (access(nightly ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds", F_OK) != 0) why = "loader";
		return why;
	}
	case 3:
		if (checkIfDSiMode(name) && !checkDsiBinaries(name.c_str(), CURPOS)) {
			if (unitCode[CURPOS] == 3) { why = "no DSi programs"; return true; }
			dsModeForced = true;
		}
		return false;
	default:
		if (!dsModeForced) {
			if (requiresDonorRom[CURPOS]) why = "donor";
			else if (checkIfShowAPMsg(name) && checkRomAP(name.c_str(), CURPOS)) why = "protection";
		}
		return true;
	}
}
#ifndef HOME_GUEST
const char *gameNotStraight(const std::string &name) {
	const char *why;
	for (int piece = 0; !gamePiece(piece, name, why); ++piece) { }
	return why;
}
#endif
} // namespace

#ifndef HOME_GUEST
extern bool heldInEmulator(const char *name);
extern bool checkForGbaBiosRequirement(void);
extern bool homeSwitchSaveReady(const std::string &folder, const std::string &name);
extern bool homeSwitchCheatsFit(const std::string &name);

namespace {
// The same for a game of another console that Home will be able to hold. Its row, as navReadSlot has it.
const char *notStraightOther() {
	if (!heldInEmulator(name.c_str())) return "kind";
	const int kind = bnrRomType[CURPOS] = NavListing::rowIconType(name.c_str());
	tc().loadConfig();   // how its icon is coloured
	getGameInfo(false, name.c_str(), CURPOS);
	isValid[CURPOS] = true;
	isDSiWare[CURPOS] = isHomebrew[CURPOS] = false;
	if (kind == 1 && checkForGbaBiosRequirement()) return "GBA BIOS";
	if (kind == 7 && getFileSize(name.c_str()) > 0x300000) return "size";
	return nullptr;
}

unsigned stays;   // it waits, and goes on under its own picture (graphics/launchStill.h)
const char *notStraight() {
	if (const char *why = consoleNotStraight()) return why;
	const bool other = HomeSwitch::otherConsole(name);
	if (!other && !dsKind(name)) return "kind";
	if (colourTable()) return "colour table";
	if (chdir(folder.c_str()) != 0) return "folder";
	if (CURPOS < 0 || CURPOS >= 40) CURPOS = 0;
	isDirectory[CURPOS] = false;
	if (other) return notStraightOther();
	if (const char *why = gameNotStraight(name)) return why;
	if (!isHomebrew[CURPOS]) {
		const bool nightly = perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile;
		const std::string whole = folder + (folder.empty() || folder.back() != '/' ? "/" : "") + name, save = savePathFor(folder, name);
		if (homeWaits(whole, save, nightly ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds") == HomeWaits::Lost) return "it waited";   // the menu says so
		stays = homeWaitsPicture(whole, save);
	}
	if (!homeSwitchSaveReady(folder, name)) return "save";   // last: it writes
	if (!again && !homeSwitchCheatsFit(name)) return "cheats";   // and makes the start's file of them; again: that is there from the last start
	return nullptr;
}
} // namespace

bool homeSwitchStraightOn(std::string &filename) {
	if (!pending) return false;
	dsModeForced = false;
	if (const char *why = notStraight()) {
		dsModeForced = false;
		if (again && strcmp(why, "it waited") != 0) restartOldWay(why);
		logPrint("Home switch: through the menu (%s)\n", why);
		return false;
	}
	straight = true;
	navLibraryForLaunch(folder);
	if (!again) {   // else it is written down already
		navHistoryRemember(ms().romfolder[0], name, navHistoryIndex(ms().romfolder[0], 0));
		navLibraryRecordLaunch(name);
		if (ms().updateRecentlyPlayedList) {
			char at[PATH_MAX];
			if (getcwd(at, sizeof(at))) rememberPlayed({{at, name, 1}});
		}
	}
	filename = name;
	if (stays) launchStillStraight(stays);
	homeSwitchFinish(true, "straight on");
	return true;
}
#endif

#ifdef HOME_GUEST
extern u16 *colorTable;
// A cartridge in the slot that this start would have to switch on, read or switch off, which the loader can do only after a restart: the save
// goes onto it (Save Relocation "Game Card"), or the game before used it and left it on.
static bool cartridgeAsked() {
	if (REG_SCFG_MC & BIT(0)) return false;   // none there
	const int relocation = perGameSettings_saveRelocation == -1 ? ms().saveRelocation : perGameSettings_saveRelocation;
	return !relocation || (REG_SCFG_MC & 0xC);
}
// Home's own start of a game (homeGuest/homeStart.cpp): the text of the file that the loader reads, all of it this game's.
// Why it goes the long way, through the menu, or null. Home writes nothing: whatever the menu would have to write
// before this start is a reason (save, cheats; the last game's cheats and pictures the loader clears away), and what it notes afterwards it catches up on (catchUp).
// IN PIECES: each looks at one file or two of the card. In one go it was a third of a second, and the picture above the question stood still for it.
namespace {
struct Look {
	enum { Console, Game, Save = Game + 8, CheatGame, CheatFile, CheatList, Cheats, Settings, Text };
	std::string path, folder, place, name;     // place: the folder without the stroke that a card's own ends in
	int at = Console;
	bool forced = false;                       // dsModeForced: only within a piece is it the menu's own
	FILE *dat = nullptr; CheatCodelist::Search search; u32 game = 0, crc = 0;
	std::unique_ptr<CIniFile> ini;
	void end() { if (dat) fclose(dat); dat = nullptr; ini.reset(); }
	const char *piece(std::string &text, const char *&loader);
} look;
// null: go on with the next piece, or done (Text was the last).
const char *Look::piece(std::string &text, const char *&loader) {
	if (at == Console) {
		if (const char *why = consoleNotStraight()) return why;
		if (ms().autorun) return "setting";   // the console's next start would open the game before, without the menu
		if (!dsKind(name)) return "kind";
		if (colorTable || colourTable()) return "colour table";
		if (CURPOS < 0 || CURPOS >= 40) return "row";
		at = Game; return nullptr;
	}
	if (at < Save) {
		const char *why; if (gamePiece(at - Game, name, why)) at = Save; else ++at;   // reads the game's own options
		return why;
	}
	switch (at++) {
	case Save: {
		if (cartridgeAsked()) return "cartridge";
		const SaveFile::Look save = SaveFile::look(gameSavePath(place, name).c_str());
		return save.is == SaveFile::Look::Unreadable || save.size < saveSizeOf(gameTid[CURPOS]) ? "save" : nullptr;
	}
	// Codes chosen for this game: the menu writes them into a file of their own for the loader (main.cpp, prepareCheats).
	case CheatGame:
		dat = fopen("sd:/_nds/TWiLightMenu/extras/usrcheat.dat", "rb");
		if (!dat) at = Settings;
		return nullptr;
	case CheatFile: { CheatCodelist codes; return codes.romData(path, game, crc) ? nullptr : "cheats"; }   // not to be read: the menu says so
	case CheatList:
		if (search.more(dat, game, crc)) at = CheatList;   // the list of a big file is hundreds of sectors
		return nullptr;
	case Cheats: {
		long from; size_t bytes; CheatCodelist codes;
		const bool chosen = search.found(from, bytes) && (!codes.parseFound(dat, from, bytes, true) || !codes.getCheats().empty());
		fclose(dat); dat = nullptr;
		return chosen ? "cheats" : nullptr;
	}
	case Settings:
		ini = std::make_unique<CIniFile>(BOOTSTRAP_INI);
		if (ini->Unread()) return "settings";
		return ini->GetInt("NDS-BOOTSTRAP", "SCFG_LOCKED", 1) ? "console" : nullptr;   // what the menu saw: beside a game Home always finds them locked
	default: {
		const auto before = HomeStarted::read(*ini);   // else the next game's name takes the place of the last one's
		gameStartSettings(*ini, place, name, path);
		ini->SetInt("NDS-BOOTSTRAP", "STARTED_BY_HOME", 1);
		HomeStarted::write(*ini, before);
		text = ini->Text();
		loader = (perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile) ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds";
		return nullptr;
	}
	}
}
} // namespace
void homeStartTextEnd() { look.end(); }
void homeStartTextBegin(const std::string &path) {
	look.end();
	look = Look{};
	look.path = path; look.folder = look.place = HomeSwitch::folderOf(path); look.name = HomeSwitch::nameOf(path);
	if (look.place.size() > 1 && look.place.back() == '/') look.place.pop_back();
}
// One piece. True: there is more; else `why` is the reason, or null and the text and the loader's program are there.
bool homeStartTextPiece(std::string &text, const char *&loader, const char *&why) {
	char here[PATH_MAX];
	if (!getcwd(here, sizeof(here)) || chdir(look.folder.c_str()) != 0) { why = "folder"; look.end(); return false; }
	dsModeForced = look.forced;
	const bool last = look.at == Look::Text;
	why = look.piece(text, loader);
	look.forced = dsModeForced; dsModeForced = false;
	chdir(here);
	if (!why && !last) return true;
	look.end();
	return false;
}
// What no start of this game gets past, null if there is nothing: asked before the paused game is given up. What the menu only asks about or makes (options that do not read, a
// donor, copy protection, codes, the first save) is none: the question has been answered with Close by then.
const char *homeStartRefuses(const std::string &path) {
	const std::string folder = HomeSwitch::folderOf(path), name = HomeSwitch::nameOf(path);
	if (CURPOS < 0 || CURPOS >= 40) return nullptr;
	char here[PATH_MAX];
	if (!getcwd(here, sizeof(here)) || chdir(folder.c_str()) != 0) return "folder";
	const char *why = nullptr;
	if (access(name.c_str(), F_OK) != 0) why = "file";
	else if (dsKind(name)) for (int piece = 0; !gamePiece(piece, name, why); ++piece) { }
	if (why && !strcmp(why, "game") && isValid[CURPOS] && !isTwlm[CURPOS]) why = nullptr;      // (DSiWare: the menu starts it)
	else if (why && strcmp(why, "file") && strcmp(why, "game") && strcmp(why, "loader") && strcmp(why, "no DSi programs")) why = nullptr;
	dsModeForced = false;
	chdir(here);
	return why;
}
#endif
