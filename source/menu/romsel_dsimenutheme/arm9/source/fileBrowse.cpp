#include "themeLive.h"
#include "quickSwapPage.h"
#ifdef HOME_GUEST_HW
#include "graphics/topSprites.h"
#include "graphics/topBox.h"
#include "homeGuestRuntime.h"
#endif
#include "navAhead.h"
#include "navHudNotice.h"
#include "navBeside.h"
#include "navTestFault.h"
#include "navLibrarySwitches.h"
#include "navHoldConfirm.h"
#include "graphics/draw2d.h"
#include "graphics/navSheetText.h"
#include "graphics/navStepTogether.h"
#include "navFx.h"
#include "navThings.h"
#include "homeGuest/menuHome.h"
#include "homeGuest/homePage.h"
#ifdef HOME_GUEST
#include "homeGuest/homeAhead.h"
#include "homeGuest/homeStart.h"
#include "homeEnding.h"
#include "navGameTitle.h"
#include <functional>
#include <optional>
#include "homeGuestRuntime.h"
#endif
#include "graphics/navSheetLayout.h"
// Modern-toolchain note: io_dldi_data/dldiGetInternal() declarations
// (dldiInternal.h) - see that header's own comment.
#include "common/saveFile.h"
#include "common/dldiInternal.h"
// For struct stat/stat() - the public-API replacement for this file's
// own former libfat-private-layout directory-scan fast path.
#include <sys/stat.h>
#include <malloc.h>
#include "coverLoad.h"
#include "gameCase.h"
#include "gameCaseDrawn.h"
#include "navArtwork.h"
#include "navGameIdentity.h"
#include "navGameKey.h"
#include "common/launchSteps.h"
#include "navTransition.h"
#include "navInFolder.h"
#include "navEarly.h"
#include "navObjectScene.h"
#include "navObjectCarry.h"   // the carried object's beats (NavObject::CarryEvent)
#include "navSelectMenuItems.h"
#include "navThemeLine.h"
#include "navSelectSheetView.h"
#include "common/powerTapReply.h"
#if MENU_POWER_TAP_REPLY
#include "navPowerReply.h"
#endif
#include "navFolderContents.h"
#include "navFolderContentsCoordinator.h"
#include "fileBrowse.h"
#include "gameSfx.h"
#include "gamePreview.h"
#include "navCatalogue.h"
#include "dirEntry.h"
#include "navPageAhead.h"
#include "navKeptNames.h"
#include "navFolderPreview.h"
#include "navFirstFolder.h"
#include "navGames.h"
#include "navUndo.h"
#include "navBurst.h"
#include "navOrder.h"
#include "navListing.h"
#include "navListingInputs.h"
#include "navInput.h"
#include "navNoMemory.h"
#include "navDialogInput.h"
#include "graphics/navFooter.h"
#include "graphics/launchCard.h"
#include "graphics/launchStill.h"
#include "common/homeSettingsStore.h"
#include "coldPages.h"
#include "navArbiterWiring.h"   // NavArb:: contexts, conditions and actions
#include "navHistory.h"
#include "navListingCache.h"
#include "navDirWalk.h"
#include "navRing.h"
#include "cardRun.h"
#include "navTrace.h"
#include "renderProbe.h"
#include "navFolderOrder.h"
#if defined(HOME_GUEST) && HOME_WRITES   // the work on files and its questions: never while something moves, and room is short here
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif
#include "navFolderOrderStore.h"
#include "navFileOpsMenu.h"
#include "navFileOpsRows.h"
#if defined(HOME_GUEST) && HOME_WRITES
#pragma GCC pop_options
#endif
#include "navFileOpsRowMotion.h"
#include "graphics/navRowDeal.h"
#include "slotOrder.h"
#include "navRenamePrototype.h"
#include <algorithm>
#include <unordered_map>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <sstream>
#include <stdio.h>
#include <string>
#include <unistd.h>
#include <vector>
#include "common/homeGuestFixed.h"
#ifdef HOME_GUEST
#include "homeGuestRuntime.h"
#endif
#include <gl2d.h>
#include <maxmod9.h>
#include <nds.h>
#include <nds/arm9/dldi.h>
#include <fat.h>
#include "fat_ext.h"
#include "common/legacyFifoCompat.h"
#include "common/homePlaces.h"

#include "date.h"

#include "SwitchState.h"
#include "errorScreen.h"
#include "graphics/ThemeConfig.h"
#include "graphics/ThemeTextures.h"
#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "graphics/iconHandler.h"
#include "iconTitle.h"
#include "common/homeSettingsStore.h"
#include "ndsheaderbanner.h"
#include "perGameSettings.h"
#include "gameOverview.h"
#include "pages/pageAsk.h"
#include "pages/pageGameMenu.h"
#include "pages/pageLoop.h"
#include "pages/pageFolderMenu.h"
#include "gameWait.h"
#include "homePaper.h"
#include "graphics/themePackIo.h"
#include "graphics/themeLook.h"
#include "pagePaper.h"
#include "gameLaunch.h"
#include "common/homeNotes.h"
#include "navLibrary.h"
#include "homeSwitch.h"
#include "homeSwitchRules.h"
#include "incompatibleGameMap.h"
#include "compatibleDSiWareMap.h"
#include "gbaswitch.h"

#include "common/twlmenusettings.h"
#include "common/bootstrapsettings.h"
#include "common/cardStart.h"
#include "common/flashcard.h"
#include "common/inifile.h"
#include "common/logging.h"
#include "common/nds_loader_arm9.h"
#include "common/playedMark.h"
#include "common/stringtool.h"
#include "common/savesFolder.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#ifndef HOME_GUEST
#include "read_card.h"
#endif
#include "defaultSettings.h"
#include "myDSiMode.h"
#include "language.h"

#include "fileCopy.h"
#include "sound.h"
#include "startAir.h"

#include "graphics/queueControl.h"
#ifdef WIDE_TILES
#include "pages/yourDsi.h"
#endif

#include "porchlight/porchUpdates.h"
#include "screenClock.h"
#define SCREEN_COLS 32
#define ENTRIES_PER_SCREEN 15
#define ENTRIES_START_ROW 3
#define ENTRY_PAGE_LENGTH 10

extern bool whiteScreen;
extern bool fadeType, fadeSleep;
extern bool fadeSpeed;
extern bool controlTopBright;
extern bool topFadeInAfterRefusedLaunch;
extern bool controlBottomBright;

extern const char* mainSrldrPath(const bool sdPath);
extern const char *homebrewLoader(void);
extern bool heldInEmulator(const char *name);
extern const char *unlaunchAutoLoadID;
extern void unlaunchRomBoot(std::string_view rom);

extern bool dropDown;
extern int currentBg;
extern bool showSTARTborder;
extern bool startBorderZoomOut;
extern bool buttonArrowTouched[2];
extern bool scrollWindowTouched;

extern bool applaunchprep;

extern touchPosition touch;

extern bool showdialogbox;
extern bool dboxInFrame;
extern bool dboxStopped;
extern bool dbox_showIcon;
extern bool dbox_selectMenu;

extern bool applaunch;
extern bool dsModeForced;

extern int vblankRefreshCounter;

extern vector<char *> argarray;

int file_count = 0;
int last_used_box = 0;
static int fileStartPos = 0; // The position of the first thing that is not a directory.
static bool backFound = false;

extern int spawnedtitleboxes;

extern int titleboxXpos[2];
extern int titleboxXdest[2];
extern int titlewindowXpos[2];
extern int titlewindowXdest[2];
extern int titleboxXspeed;
extern int titleboxXspacing;
int movingApp = -1;
int movingAppYpos = 0;
bool movingAppIsDir = false;
// Everything the RAISED copy of a moving entry needs in order to draw itself.
// It is a snapshot of that entry, taken when it is picked up, because
// `movingApp` is an index into the whole listing while navFolderTile(),
// customIcon[] and bnrSysSettings[] are 40/41-slot tables describing whichever
// page is on screen - and L/R can turn the page while the entry is still in
// the air. movingAppIsDir above is already captured for exactly this reason.
bool movingAppFolderTile = false;
int movingAppCustomIcon = 0;
bool movingAppSysSettings = false;
// Which icon the raised copy draws: -1 for its own (banner slot 40, sprite 6),
// or the row slot it was lifted from while its own is still being read and
// uploaded. That slot's sprite already holds the right picture and the lifted
// layout does not draw that slot in the row, so the raised copy borrows it.
int movingAppIconSlot = -1;
bool draggingIcons = false;
extern bool showMovingArrow;
extern double movingArrowYpos;
extern bool displayGameIcons;

extern bool showLshoulder;
extern bool showRshoulder;

extern bool showProgressIcon;
extern bool showProgressBar;
extern int progressBarLength;

bool dirInfoIniFound = false;
bool pageLoaded[NAV_DIRINFO_MAX_PAGES] = {false};
bool dirContentBlankFilled[NAV_DIRINFO_MAX_PAGES] = {false};
bool lockOutDirContentBlankFilling = false;
std::string dirContName;

char boxArtPath[256];
const char* boxArtFilename;

bool boxArtFound = false;
bool boxArtLoaded = false;
#ifdef HOME_GUEST_HW
bool homeMenuLandTake();
bool homeMenuLandInRecent();
bool homeMenuLandWaits();
void homeMenuChoiceEnds();
bool homeMenuBackTake();
bool homeMenuBackWaits();
bool homeMenuIsPausedPath(const std::string &path);
void menuHomeLanded();
bool menuHomeAsideDue();
#if QUICK_SWAP
bool menuHomeHopDue();
#endif
bool menuHomeBackIsGame();
void menuHomeBack();
static bool rowUnseen;   // Home comes back on another row than the one it was left on: that row is read behind the closed page, with no fades to wait for
#elif QUICK_SWAP_MENU
static bool rowUnseen;   // the row of a game chosen on the page of the paused games: read behind that page
#else
static constexpr bool rowUnseen = false;
#endif
static void navRowEnds();     // a key that acts on the game: the row no longer moves (below)
static void coverStepped();   // a step: the cover in flight is dropped and the new one waits for the rest (below)
static void refreshShoulders();
bool shouldersRendered = false;
bool settingsChanged = false;

extern volatile u32 vblankCount;

// The INI write is a full 2,281-byte rewrite and it used to sit on the PRESS
// path: folder entry (before the fade), and every page flip. Both are the
// moments the menu most needs to feel instant. It is deferred until a two-second
// quiet period instead - no key down, nothing loading - and flushed
// unconditionally before a launch, which is the only place its contents
// actually have to be on the card. Losing it to a power cut costs the browse
// position. Opt-in SELECT Preferences shares this owner: its values remain in
// memory through the parent sheet and are also flushed before its launch items.
static bool deferredSaveSettings = false;
static bool homeNotesDue = false;   // what was chosen in Home is not in the files yet: once, before the first clip
static bool navNewFolderRequested = false;
#if NAV_RENAME_PROTOTYPE
static bool navRenameRequested = false;
static std::string navRenameSelected;
#endif
static bool navFileOpsPrepared = false;
static std::string navFileOpsSelect;
static u32 navFileOpsStands = 0;   // the folder that gets a new name, as the top screen knows it
static bool barInText = false;     // the bar's words stand in the text layer, where a page left them, until the change is published
static std::string navFileOpsProgress;
static std::string navFileOpsHiddenPath;
static bool navFileOpsHiddenValue = false, navFileOpsHiddenFolder = false;
static int navFileOpsHiddenFx = 0;
static u32 deferredSaveActivityVb = 0;
static constexpr u32 deferredSaveQuietVblanks = 120;
// Something was chosen in the SELECT sheet (Sort, Preferences) and is not on the card yet. A clip starts sooner than those two seconds
// and no writer works beside one, so whoever rested on a game and switched off found the choice forgotten. It is written as soon as
// all lies still, and the clip waits for it.
static bool navChoiceDue = false;
static constexpr u32 navChoiceQuietVblanks = 20;
// The card did not take it: tried again after half a minute without a key, not at every idle refresh.
static bool deferredSaveRefused = false;
static constexpr u32 deferredSaveAgainVblanks = 1800;

static void navDeferSaveSettings() {
	settingsChanged = true;
	deferredSaveSettings = true;
	deferredSaveActivityVb = vblankCount;
}

#if NAV_SELECT_SHEET
// Preferences uses the existing idle/launch save owner. Returning to SELECT
// must publish immediately; synchronous settings I/O held its page for 6 frames.
void navDeferPreferencesSave() { navDeferSaveSettings(); navChoiceDue = true; }
#endif

static void navDeferredSaveActivity() {
	if (deferredSaveSettings) deferredSaveActivityVb = vblankCount;
}

static void navOrderKeepAsides();
// True: a choice made in the SELECT sheet is on the card in neither of two tries. (Preferences lie in the library's file, the rest in the settings.)
static bool navFlushSaveSettings() {
	const bool choice = navChoiceDue;
	homeNotesDue = false;
	navChoiceDue = false;   // tried: a card that refuses it does not keep the clips waiting
	navHistorySave(true);
	navLibrarySave();
	navOrderKeepAsides();
	// Both files are on the card: the places of Home's notes are free again.
	const auto notes = [] { HG_NOT_IN_GUEST(if (!deferredSaveSettings && !navLibraryPending()) HomeNotes::empty(ms().homeNote, navLibraryNoteSeen())); };
	if (!deferredSaveSettings) { notes(); return false; }
	navSpanBegin(NavSpanSaveSettings);
	const bool saved = ms().saveSettings() || ms().saveSettings();   // a write that failed once is no news
	navSpanEnd(NavSpanSaveSettings);
	if (navLibraryPending()) navLibrarySave();
	// Full is no reason to wait: a Delete, which makes room, is held back while something is due (navFileOpsQuietStep).
	if (saved && (!navLibraryPending() || navLibraryNoRoom())) { deferredSaveSettings = false; settingsChanged = false; }
	deferredSaveRefused = deferredSaveSettings;
	deferredSaveActivityVb = vblankCount;
	notes();
	return choice && (!saved || navLibraryPending());
}
#if QUICK_SWAP && defined(HOME_GUEST)
// Before the loader is asked for another game: what was chosen in Home is on the card first. (The row's place may wait for the next visit.)
void homeSavesFirst() { if (deferredSaveSettings || navLibraryPending()) navFlushSaveSettings(); }
#endif

static bool musicplaying = false;
bool edgeBumpSoundPlayed = false;
void navRowEndPush(int dir);   // graphics.cpp: the row gives and springs back
// Only a newly delivered horizontal press may rearm this Browse refusal.
// A held D-pad repeat continues to receive the one-shot quiet treatment.
bool needToPlayStopSound = false;
bool stopSoundPlayed = false;
int waitForNeedToPlayStopSound = 0;

bool bannerTextShown = false;
bool navNoGamesRow = false;             // Browse shows a card without a game: its row says so (graphics.cpp draws it as an empty Recent)

extern void stop();

extern void RemoveTrailingSlashes(std::string &path);
extern void loadGameOnFlashcard(const char *ndsPath, bool dsGame);
extern void dsCardLaunch();
extern void unlaunchSetHiyaBoot();
#ifndef HOME_GUEST
#include "settings/systemLaunch.h"
#endif
extern void SetWidescreen(const char *filename);
extern void cardStart(const char *loader, bool again);
extern void systemMenuStart(const char *loader);
extern SaveFile::Made createDSiWareSave(const char *path, int size);
extern void saveRefusedSheet(SaveFile::Made made);
extern void startUnwrittenSheet();
extern bool optionsReadOrAccepted();
extern unsigned char startSaid;
extern bool newSaveDue(const std::string &path);
extern SaveFile::Made createSaveFile(const char* savePath, const bool isHomebrew, const char* gameTid);

extern bool rocketVideo_playVideo;

extern void bgOperations(bool waitFrame);
extern void bgOperations(bool waitFrame, bool yieldToNavInput);
// V34 instrument (main.cpp): running totals of where bgOperations() spent its
// time. The listing loops sample them either side of each call so `service=`
// can be split into the top-screen presentation, the audio refill, and the
// rest, instead of being one number nobody could attribute.
extern u32 navBgOpsSndTicks, navBgOpsObjTicks;
// Artificial per-step card latency for emulator rigs (main.cpp). 0 = returns
// immediately; see NAV_IO_DELAY_US.
extern void navIoDelay(void);


std::string gameOrderIniPath, recentlyPlayedIniPath, timesPlayedIniPath;

static bool inSelectMenu = false;
static u32 navFileOpsConfirmVb = 0;


// The tile a Home that closed its game means (home_then.h): two games of "Recently played" may have one name.
static uint32_t homeThenTile(const DirEntry &e) { return homeThenMark((e.fullPath.empty() ? e.name : e.fullPath).c_str()); }
static std::string homeEntryPath(const DirEntry &entry) {
    if (!entry.fullPath.empty()) return entry.fullPath;
    std::string folder = ms().romfolder[ms().secondaryDevice];
    if (!folder.empty() && folder.back() != '/') folder += '/';
    return folder + entry.name;
}
#ifndef HOME_GUEST
// Is the game on the selected tile one that Home let wait? Its word is "Resume" then, and the bar says how it is closed (graphics.cpp, navFooter.cpp), as in Home.
static volatile int waitsAt = -1;
static unsigned waitsNumber;            // of its place
bool navTileWaits(int slot) { return waitsAt >= 0 && waitsAt == (slot < 0 ? CURPOS : slot) + PAGENUM * 40; }
// Will it go on? Asked ahead, for the save and the loader its start would name (prepareGameLaunch); a game with a loader of its own is asked at its start.
// Before it, where its own settings lie. A step a call; true: this pass was used.
static bool homeWaitsReady(const DirEntry &entry) {
    extern std::string savePathFor(const std::string &folder, const std::string &name);
    if (ms().secondaryDevice) return false;
    if (homeSettingsAhead("sd:/_nds/TWiLightMenu/gamesettings/" + entry.name + ".ini")) return true;
    const std::string whole = homeEntryPath(entry);
    const size_t cut = whole.rfind('/') + 1;
    return homeWaitsCheckAhead(waitsNumber, whole, savePathFor(whole.substr(0, cut), whole.substr(cut)), ms().bootstrapFile ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds");
}
#if QUICK_SWAP_MENU
static std::string swapStarts;          // chosen on the page of the paused games: it is to start, and the row is looked for that has it
static int swapLooks;
static bool swapGoes;                   // the frame stands on it now: A
unsigned homeRowWaits() { return waitsNumber; }
extern const u16 *homeRowPrint(unsigned number);
static const u16 *rowPrint;
bool printTile() {
    return rowPrint && navTileWaits() && !gameCaseInDetails() && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode;
}
#endif
static void waitsSelection(const std::vector<DirEntry> &entries, int i) {
    waitsNumber = i >= 0 && i < (int)entries.size() && !entries[i].isDirectory ? homeWaitsNumber(homeEntryPath(entries[i])) : 0;
    waitsAt = waitsNumber ? i : -1;
#if QUICK_SWAP_MENU
    rowPrint = waitsNumber ? homeRowPrint(waitsNumber) : nullptr;
#endif
}
#endif
#ifdef HOME_GUEST
extern bool homeRestoreBanner(int, const std::string &, u32);
extern void homeRememberBanner(int, const std::string &, u32);
// After a Close that stays, for what Home cannot do itself: the whole menu, at this tile, does it. Back only when it cannot come.
bool homeThenAsk(unsigned what);
#ifdef HOME_GUEST_HW
static void homePageLeave(unsigned what, bool redesigned);
#ifdef COLD_TILES
static bool homePageOpens(int op, bool redesigned);
#endif
#endif
static const std::vector<DirEntry> *homeRow;   // the listing on the screen
void homeSoundFadeOut();
void homeSoundFadeBack();
static void homeSelection(const std::vector<DirEntry> &entries, int i) {
    if (i < 0 || i >= (int)entries.size() || entries[i].isDirectory) return homeMenuSelect({});
    homeMenuSelect(homeEntryPath(entries[i]));

}
#endif

static NavFileOps::Rows<DirEntry> navFileOpsRows;
static bool navFileOpsRowsOk = true;
static bool navFileOpsSucceeded = false;

char path[PATH_MAX] = {0};
// Hand-made folder orders (extras/gameorder.ini), read once and kept current by
// every save. See navFolderOrderStore.h.
static NavFolderOrder::Store navOrderStore;
static bool navOrderIsAside(const char *folder) { return navOrderStore.aside(folder); }
// The marks not on the card yet: written with the settings when the menu lies still, and before any other write to that file, which
// is read anew then.
static std::vector<std::pair<std::string, bool>> navAsidesDue;
static void navOrderKeepAsides() {
	if (HG_WRITE_VALUE(false, true)) return;
	for (const auto &[folder, aside] : navAsidesDue) { navOrderStore.putAside(folder, aside); navOrderKeepAside(navOrderStore, folder); }
	navAsidesDue.clear();
}
static NavOrder::Here navOrderHere(const char *folder) {
	const bool mine = navLibraryEnabled() && !navLibraryGrouping() && NavGames::letter() < 0 && navOrderStore.has(folder);   // a letter is no folder: nothing is laid by hand there
	return {mine, mine && navOrderIsAside(folder), !NavGames::on()};
}
static NavOrder::By navOrderInForce(const char *folder) { return NavOrder::inForce(navOrderHere(folder), ms().sortMethod); }
// Among games alone "File type" says nothing and is not offered: the row then stands as the sheet says, by name.
int navRowSort() { return NavGames::on() && ms().sortMethod == TWLSettings::ESortFileType ? int(TWLSettings::ESortAlphabetical) : int(ms().sortMethod); }
static void navOrderChoose(const char *folder, NavOrder::By by) {
	ms().sortMethod = (TWLSettings::TSortMethod)NavOrder::method(by, ms().sortMethod);
	if (NavGames::grouped() || NavGames::letter() >= 0 || !navOrderStore.has(folder)) return;
	const bool aside = by != NavOrder::By::Mine;
	navOrderStore.putAside(folder, aside);
	if (HG_WRITE_VALUE(false, true)) return;   // Home writes nothing: it holds until Home closes
	for (auto &due : navAsidesDue) if (due.first == folder) { due.second = aside; return; }
	navAsidesDue.emplace_back(folder, aside);
}
// SELECT, as the input arbiter decided it (navInput.h): the browse loop's pass
// reads the decision, its dispatch acts on it.
static bool navSelectMenuRequested = false, navDefaultFolderRequested = false;
static unsigned selectOn = 0;   // what a Home that closed its game asks of the sheet (home_then.h): it is done as the sheet opens
// The carry's key bits (navFolderOrder.h, host-tested) are the pad's and the
// d-pad queue's.
static_assert(NavFolderOrder::KeyRight == KEY_RIGHT && NavFolderOrder::KeyLeft == KEY_LEFT && NavFolderOrder::KeyUp == KEY_UP
              && NavFolderOrder::KeyDown == KEY_DOWN && NavFolderOrder::KeyR == KEY_R && NavFolderOrder::KeyL == KEY_L
              && NavDpad::Mask == (KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN | KEY_R | KEY_L),
              "the carry reads libnds's key bits, as the d-pad queue does");
// The files beside a game, as far as a listing has seen them.
static inline u8 besideExact(u8 beside) { return beside == NavBeside::Ask ? 0 : beside; }
static std::vector<DirEntry> navBrowseEntries;
static std::string navBrowsePath;
static bool navRestoreBrowseListing = false;
static int navBrowseFileStart = 0;
static bool navBrowseOnlyGames = false;
static bool hasFolder(const std::vector<DirEntry> &row) {
	return std::any_of(row.begin(), row.end(), [](const DirEntry &e) { return e.isDirectory && e.name != ".."; });
}
static void navBrowseKeep(const std::vector<DirEntry> &row) {
	navBrowseEntries = row; navBrowsePath = NavGames::key(); navBrowseFileStart = fileStartPos;
	navBrowseOnlyGames = (!row.empty() || NavGames::none()) && navPlaceKind() == NavPlace::Kind::Top && !hasFolder(row);
#ifdef NAV_AHEAD
	navFooterBelow(navBrowseOnlyGames);
#endif
}
bool navBelowOnlyGames() { return navBrowseOnlyGames; }

static std::string navHistoryFolder() {
	return navLibraryRecent() ? "recent:/" : NavGames::key();
}
// An entry of the folder one stands in, to be renamed, moved, hidden there. Not: one of Recent, or one the row of games shows
// from elsewhere on the card, or a letter.
static bool navEntryHere(const DirEntry &entry) { return entry.fullPath.empty(); }
static const std::string &navEntryIdentity(const DirEntry &entry) {
	return entry.fullPath.empty() ? entry.name : entry.fullPath;
}

#if QUICK_SWAP
// Up/down: is the other row known to stand on something else than this one does?
static bool otherRowElsewhere(const std::vector<DirEntry> &row, bool recent) {
	const int here = CURPOS + PAGENUM * 40; if (here >= (int)row.size()) return false;
	if (recent && row[here].isDirectory) return true;      // no folder is in Recent, wherever that row stands
	const std::string folder = recent ? "recent:/" : NavGames::key(); std::string there = navHistoryName(folder);
	if (there.empty() && !recent && navBrowsePath == folder) if (const int at = navHistoryIndex(folder, 0); at >= 0 && at < (int)navBrowseEntries.size()) there = navEntryIdentity(navBrowseEntries[at]);
	const auto leaf = [](const std::string &s) { return s.substr(s.rfind('/') + 1); };
	return !there.empty() && leaf(there) != leaf(navEntryIdentity(row[here]));
}
#endif

#ifdef EMULATE_FILES
#define chdir(a) chdirFake(a)
void chdirFake(const char *dir) {
	string pathStr(path);
	string dirStr(dir);
	if (dirStr == "..") {
		pathStr.resize(pathStr.find_last_of("/"));
		pathStr.resize(pathStr.find_last_of("/") + 1);
	} else {
		pathStr += dirStr;
		pathStr += "/";
	}
	strcpy(path, pathStr.c_str());
}
#endif

bool extension(const std::string_view filename, const std::vector<std::string_view> extensions) {
	for (std::string_view extension : extensions) {
		// logPrint("Checking for %s extension in %s\n", extension.data(), filename.data());
		if ((strlen(filename.data()) > strlen(extension.data())) && (strcasecmp(filename.substr(filename.size() - extension.size()).data(), extension.data()) == 0)) {
			return true;
		}
	}

	return false;
}

// The listing's gates and sort live in navListing.h, shared with the folder
// tile so the tile's "first game" can never be a different game from the one
// the row shows first inside that folder.
static_assert(NavListing::AttrHidden == ATTR_HIDDEN, "navListing.h's hidden bit is libfat's");
static_assert((int)NavListing::SortAlphabetical == (int)TWLSettings::ESortAlphabetical
              && (int)NavListing::SortRecent == (int)TWLSettings::ESortRecent
              && (int)NavListing::SortMostPlayed == (int)TWLSettings::ESortMostPlayed
              && (int)NavListing::SortFileType == (int)TWLSettings::ESortFileType
              && (int)NavListing::SortCustom == (int)TWLSettings::ESortCustom, "navListing.h's sort methods are TWLSettings'");

bool nameEndsWith(const std::string_view name, const std::vector<std::string_view> extensionList) {
	return NavListing::nameEndsWith(name, extensionList);
}

void recalculateBoxesCount() {
	if (ms().hideEmptyBoxes || navLibraryEnabled())
		last_used_box = std::clamp(file_count-1-PAGENUM*40, 0, 39);
	else
		last_used_box = 39;
}

// The positions Recent and Most Played sort by, read from the same two .ini
// files for both callers: getDirectoryContents() for the folder the row is
// showing, and the folder tile for a folder it has not opened (see
// navFolderPreviewApplyOrder below). `folder` is the getcwd() form of the
// folder's path, which is the key both files use - and the order store's
// (navFolderPreviewSavedOrder below), which holds the hand-made orders.
// Both are read while the row lies still, so that choosing such an order does not wait for the card, and dropped when one of
// them is written (navFsHooks.cpp).
static struct { CIniFile recent, times; bool hasRecent = false, hasTimes = false, noRoom = false; } navPlayed;
void navPlayedForget() { navPlayed.hasRecent = navPlayed.hasTimes = navPlayed.noRoom = false; }
#ifdef HOME_GUEST
static bool navPlayedAhead() { return false; }   // no memory to spare: read when it is asked for
#else
extern "C" char *fake_heap_end;
static bool navPlayedAhead() {   // one a call; true: the card was used
	if (navPlayed.noRoom || (navPlayed.hasRecent && navPlayed.hasTimes)) return false;
	const bool first = !navPlayed.hasRecent;
	// Its lines take some three times the file. Without room for them it is read when it is asked for, as ever.
	struct stat st;
	const u32 size = stat((first ? recentlyPlayedIniPath : timesPlayedIniPath).c_str(), &st) == 0 ? st.st_size : 0;
	const auto top = reinterpret_cast<uintptr_t>(sbrk(0)), end = reinterpret_cast<uintptr_t>(fake_heap_end);
	if (mallinfo().fordblks + (end > top ? end - top : 0) < 256 * 1024 + 4 * size) { navPlayed.noRoom = true; return true; }
	CIniFile &to = first ? navPlayed.recent : navPlayed.times;
	to = CIniFile();
	to.LoadIniFile(first ? recentlyPlayedIniPath : timesPlayedIniPath);
	(first ? navPlayed.hasRecent : navPlayed.hasTimes) = true;
	return true;
}
#endif
template <class E>
static void navApplySortInputs(const char *folder, int sortMethod, std::vector<E> &entries) {
	const NavListing::OrderFiles files = {&recentlyPlayedIniPath, &timesPlayedIniPath, navPlayed.hasRecent ? &navPlayed.recent : nullptr, navPlayed.hasTimes ? &navPlayed.times : nullptr};
	NavListing::applySortInputs(files, folder, sortMethod, entries);
}

void updateDirectoryContents(vector<DirEntry> &dirContents) {
	if (!dirInfoIniFound || pageLoaded[PAGENUM]) return;

	if ((PAGENUM > 0) && !lockOutDirContentBlankFilling) {
		for (int p = 0; p < PAGENUM; p++) {
			for (int i = 0; i < NAV_DIRINFO_PAGE_ENTRIES; i++) {
				dirContents.insert(dirContents.begin() + i + (p * NAV_DIRINFO_PAGE_ENTRIES), {"", false, i + (p * NAV_DIRINFO_PAGE_ENTRIES), false});
			}
			dirContentBlankFilled[p] = true;
		}
	}
	lockOutDirContentBlankFilling = true;

	char str[12] = {0};
	CIniFile twlmDirInfo("dirInfo.twlm.ini");
	int currentPos = PAGENUM * NAV_DIRINFO_PAGE_ENTRIES;
	// An older, longer list may have left keys beyond the published count.
	for (int i = 0; i < NAV_DIRINFO_PAGE_ENTRIES && currentPos < file_count; i++) {
		snprintf(str, sizeof str, "%d", currentPos);
		std::string filename = twlmDirInfo.GetString("LIST", str, "");

		if (filename != "") {
			if (dirContentBlankFilled[PAGENUM]) {
				dirContents.erase(dirContents.begin() + i + (PAGENUM * NAV_DIRINFO_PAGE_ENTRIES));
			}
			dirContents.insert(dirContents.begin() + i + (PAGENUM * NAV_DIRINFO_PAGE_ENTRIES), {filename, false, currentPos, false});
			currentPos++;
		} else {
			break;
		}
	}
	pageLoaded[PAGENUM] = true;
}

static void navRecentListing(std::vector<DirEntry> &entries,const std::vector<std::string_view> &extensions) {
	entries.clear();
	for (const auto &entry : navLibraryRecentEntries()) {
		const auto name=entry.path.substr(entry.path.rfind('/')+1);
		if (!nameEndsWith(name,extensions)) continue;
		entries.emplace_back(name,false,entries.size(),false);
		entries.back().fullPath=entry.path;
		entries.back().fileSize=entry.size;
	}
}

// The setting Folders: Hide is about the whole card. A row of games stands on its folders, whatever it says.
static bool navFoldersShown() { return ms().showDirectories || NavGames::on(); }

// Every input the scan in getDirectoryContents() reads, as one number: a listing
// kept under another value is another listing and simply misses. The listing
// rules themselves (navListing.h, navListingInputs.h - shared with the folder
// tile and the 3D folder's papers) read no setting: each reaches them as an
// argument from the scan, so the settings the scan reads are all here, and
// nav_listing_cache_test.py fails if it comes to read one that is not. Folded
// in with NavListingCache::mix() on top of the settings:
//   - navLibraryEnabled(): whether a hand-made order applies under every sort;
//   - the order store's revision: any change to the hand-made orders it holds
//     (a save, a reset, a failed save put back, the first read), whether or
//     not a card write was heard;
//   - the working directory exactly as spelled: the cache key folds case, but
//     the order files are keyed by the exact getcwd() string, so one folder
//     reached by two spellings can have two orders - and so two listings.
static u32 navListingSignature(const char *cwd, const std::vector<std::string_view> &extensionList) {
	u32 sig = NavListingCache::signature(ms().showHidden, navFoldersShown(), navRowSort(),
	                                     dsiFeatures() || sys().dsDebugRam(), extensionList);
	sig = NavListingCache::mix(sig, navLibraryEnabled() ? 1 : 0);
	sig = NavListingCache::mix(sig, navOrderStore.revision());
	sig = NavListingCache::mix(sig, navOrderIsAside(cwd) ? 1 : 0);
	for (const char *c = cwd; *c; ++c) sig = NavListingCache::mix(sig, (u8)*c);
	return sig;
}

static bool navOrderListing(const char *folder, std::vector<DirEntry> &rows) {
	const int sortMethod = navRowSort();
	if (NavListing::sortTakesPositions(sortMethod)) navApplySortInputs(folder, sortMethod, rows);
	std::vector<std::string> savedOrder;
	const bool handMade = NavListing::savedOrderApplies(navLibraryEnabled(), sortMethod) && !navOrderIsAside(folder) && navOrderStore.get(folder, savedOrder);
	NavListing::orderRow(rows, sortMethod, handMade ? &savedOrder : nullptr);
	return handMade;
}

// The list of the folder that B or A leads to, read while the row rests: a step a pass, on its own handle and without the
// working directory, and put where the scan puts what it has read (navListingCache.h). Whatever the walk itself does not say
// is left to the scan.
namespace {
struct ListAhead {
	static constexpr int StepMs = 3;
	std::string folder;
	u32 signature = 0;
	DIR *dir = nullptr;
	NavDirWalk walk{nullptr, false};
	std::vector<DirEntry> rows;
	NavBeside::Seen seen;
	int count = 0, folders = 0, backPos = 0;
	bool back = false, below = false;   // below: the folder has one above it
	std::vector<std::string> icons;    // folders of a finished list whose own picture is still to be asked for
	std::string failed;                // not again until something else has been read
	void drop() { if (dir) { closedir(dir); dir = nullptr; NavListingCache::scanEnd(); } rows.clear(); }
	bool begin(const std::string &which, const std::vector<std::string_view> &extensions) {
		signature = signatureKept = navListingSignature(which.c_str(), extensions);   // first: rests() asks with it, and at another folder's the cache lets its list go
		if (which == failed) return false;
		if (NavListingCache::has(which.c_str(), signature)) return false;
		failed = folder = which;
		rows.clear(); seen = {}; count = folders = backPos = 0; back = below = false;
		NavListingCache::scanBegin(folder.c_str());
		errno = 0;
		if (!(dir = opendir(folder.c_str()))) { NavListingCache::scanEnd(); return true; }
		walk = NavDirWalk(dir, false);
		return true;
	}
	void step(const std::vector<std::string_view> &extensions) {
		if (signature != navListingSignature(folder.c_str(), extensions)) { failed.clear(); return drop(); }   // begun under other settings: half a list of each
		const u32 started = navTicks();
		do {
			errno = 0;
			NavDirWalk::Extra said;
			dirent *const e = walk.next(said);
			if (!e && errno) return drop();
			if (!e) return finish();
			if (!strcasecmp(e->d_name, "dirInfo.twlm.ini")) return drop();   // that file is the list. (Not asked for by name before: a folder that once held hundreds is read to its end for it, 4 refreshes in one go)
			if (!navDirectoryCanAppend(count, dsiFeatures() || sys().dsDebugRam())) return access((folder + (folder.back() == '/' ? "" : "/") + "dirInfo.twlm.ini").c_str(), F_OK) == 0 ? drop() : finish();
			if (seen.note(e->d_name)) continue;
			const bool isFolder = e->d_type == DT_DIR, up = isFolder && !strcmp(e->d_name, "..");
			if (!said.known && !up && strcmp(e->d_name, ".")) return drop();
			if (up) below = true;
			if (up && navLibraryEnabled()) continue;   // a tile only in an empty folder: finish()
			// The way up can be hidden too: a Mac marks it so in every folder it makes.
			const int attrs = ms().showHidden || said.known ? said.attrs : FAT_getAttr((folder + "/" + e->d_name).c_str());
			if (NavListing::hiddenFromRow(e->d_name, attrs, ms().showHidden)
			    || NavListing::startsTheCard(folder.c_str(), e->d_name, isFolder, ms().showHidden)) continue;
			if (navFoldersShown() && !back && up) { back = true; backPos = count++; ++folders; }
			if (!NavListing::listedInRow(e->d_name, isFolder, navFoldersShown(), extensions)) continue;
			if (!isFolder && NavListing::isMegaDriveName(e->d_name)) return drop();
			rows.emplace_back(e->d_name, navFoldersShown() && isFolder, count, false);
			rows.back().fileSize = said.size; rows.back().fatTime = said.time;
			++count;
			if (isFolder) ++folders;
		} while (navTicksToUs(navTicks() - started) < StepMs * 1000);
	}
	void finish() {
		closedir(dir); dir = nullptr;
		for (DirEntry &e : rows) e.beside = e.isDirectory ? 0 : seen.of(e.name);
		navOrderListing(folder.c_str(), rows);
		if (back) rows.insert(rows.begin(), {"..", true, backPos, false});
		else if (rows.empty() && navLibraryEnabled() && navFoldersShown()) { NavListing::wayUp(rows, below); if (below) { back = true; count = folders = 1; } }
		if (folders && !ms().showHidden && NavFirstFolder::withoutEmptyRoms(folder, rows)) { --count; --folders; }
		NavListingCache::Meta meta;
		meta.fileCount = count; meta.fileStartPos = folders; meta.backFound = back;
		NavListingCache::store(folder.c_str(), signature, rows, meta);
		icons.clear();
		// The ones in view first (the last is asked for first): around the folder we are in, or from the row's start.
		std::vector<std::string> names; int here = 0;
		for (const DirEntry &e : rows) if (e.isDirectory && strcmp(e.name.c_str(), "..")) { if (e.name == inside) here = names.size(); names.push_back(e.name); }
		for (int away = std::min<int>(names.size(), 24) - 1; away >= 0; --away)
			for (int at : {here - away, here + away}) if (at >= 0 && at < (int)names.size() && (away || icons.empty() || icons.back() != names[at])) icons.push_back(names[at]);
		rows.clear();
	}
	std::string inside;                // the folder on the screen, by its name in the parent's list
	// On what the row will rest in it, as browseForFile finds it: the place from the last visit, or the first of the kept list.
	static std::string rests(const char *which) {
		std::vector<DirEntry> kept; NavListingCache::Meta meta;
		if (!NavListingCache::restore(which, signatureKept, kept, meta) || kept.empty()) return {};
		const std::string last = navHistoryKept(which);
		if (!last.empty()) for (const DirEntry &e : kept) if (navEntryIdentity(e) == last) return e.name;
		return kept[0].name;
	}
	static inline u32 signatureKept = 0;   // of the settings that list was read under
	std::string walked;                    // the folder whose way was walked last
	u32 walkedAt = 0;
	// The last step of a rest: the way to the folder, so that the sectors of the lists above it lie in memory when A walks it. Again and
	// again: the card's memory is 16 pages, and the music's next pieces push the way out of it within a second. While it is there, no card is read.
	bool walk1(const std::string &child) {
		if (child.empty() || (walked == child && vblankCount - walkedAt < 24)) return false;
		walked = child; access(child.c_str(), F_OK); walkedAt = vblankCount; return true;
	}
	bool service(const std::string &parent, const std::string &child, const std::vector<std::string_view> &extensions) {
		if (dir) {
			if (folder != parent && folder != child) { drop(); return false; }
			step(extensions);
			return true;
		}
		while (!icons.empty()) { const std::string name = icons.back(); icons.pop_back(); if (navFolderIconAhead(name.c_str())) return true; }
		return (!child.empty() && begin(child, extensions)) || (!child.empty() && navIndexAhead(child.c_str(), HG_GUEST_VALUE(rests, nullptr))) || (!parent.empty() && begin(parent, extensions)) || walk1(child);
	}
} listAhead;
}

#if defined(HOME_GUEST) && HOME_WRITES
// Listing and grouping run outside the interrupt and animation loops.
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif
// ---- Browse on the games (navGames.h): the row is the list of its own folder without what holds no game, and behind that what
// lies elsewhere; many games in no folder stand in letters, and then nothing of the folder is read.
static void navGamesAdd(std::vector<DirEntry> &entries, const std::string &path, bool folder, u32 size = 0, u32 time = 0) {   // `path` without the device
	const std::string whole = NavGames::device() + path, home = NavGames::home() + (NavGames::home().back() == '/' ? "" : "/"), name = path.substr(path.rfind('/') + 1);
	entries.emplace_back(name, folder, (int)entries.size(), false);
	if (NavGames::grouped() || home + name != whole) entries.back().fullPath = whole;
	entries.back().fileSize = size; entries.back().fatTime = time;
	if (folder) entries.back().beside = 0;
}
static void navGamesDress(std::vector<DirEntry> &entries) {   // `entries`: the folder's own, in its order
	const NavGames::Row &row = NavGames::row();
	const bool top = row.base == "/", many = !row.letters.empty(), ownLoose = std::find(row.opened.begin(), row.opened.end(), row.base) != row.opened.end();
	entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const DirEntry &e) {
		if (!e.isDirectory) return many || (top && !ownLoose);   // at the top of the card a game counts only when there is none elsewhere
		return NavGames::passedBy(e.name.c_str(), top)   // the way up ("..") as well
		    || std::any_of(row.not_here.begin(), row.not_here.end(), [&](const std::string &no) { return !strcasecmp(no.c_str(), e.name.c_str()); });
	}), entries.end());
	const size_t cut = std::stable_partition(entries.begin(), entries.end(), [](const DirEntry &e) { return e.isDirectory; }) - entries.begin();
	std::vector<DirEntry> games(std::make_move_iterator(entries.begin() + cut), std::make_move_iterator(entries.end()));
	entries.resize(cut);
	// The systems' folders stand behind the person's, unless somebody has put the folders in an order by hand.
	if (!navOrderStore.has(NavGames::home()) || navOrderIsAside(NavGames::home().c_str()))
		std::stable_partition(entries.begin(), entries.end(), [](const DirEntry &e) { return NavGames::shownInRow(e.name) == e.name; });
	const std::string own = top ? "/" : row.base + "/";
	const auto elsewhere = [&](const std::string &path) { return path.compare(0, own.size(), own) != 0 || path.find('/', own.size()) != path.npos; };
	for (const NavGames::Entry &e : row.folders) if (elsewhere(e.path) && !NavGames::gone(e.path)) navGamesAdd(entries, e.path, true);
	for (size_t i = 0; i < row.letters.size(); ++i) {
		entries.emplace_back(NavGames::lettersName(row.letters[i]), true, (int)entries.size(), false);
		entries.back().fullPath = NavGames::pathOf(i); entries.back().beside = 0;
	}
	fileStartPos = entries.size();
	entries.insert(entries.end(), std::make_move_iterator(games.begin()), std::make_move_iterator(games.end()));
	if (!many) for (const NavGames::Loose &l : row.loose) if (elsewhere(l.path) && !NavGames::gone(l.path)) navGamesAdd(entries, l.path, false, l.size, l.time);
	NavUndo::stands(entries);
	file_count = entries.size(); backFound = false;
	recalculateBoxesCount();
}
// A mixed row cannot use one current directory for play counts. Use
// the full Recent paths and the real parent for every count. The
// ordinary comparator keeps the rest in name order.
static void navGroupOrder(std::vector<DirEntry> &entries) {
    const int by = navRowSort();
    if (by == NavListing::SortRecent) {
        const auto &played = navLibraryRecentEntries();
        for (auto &e : entries) {
            e.position = played.size();
            for (size_t i = 0; i < played.size(); ++i)
                if (!strcasecmp(played[i].path.c_str(), e.fullPath.c_str())) { e.position = i; e.customPos = true; break; }
        }
    } else if (by == NavListing::SortMostPlayed) {
        CIniFile local;
        if (!navPlayed.hasTimes) local.LoadIniFile(timesPlayedIniPath);
        CIniFile &counts = navPlayed.hasTimes ? navPlayed.times : local;
        for (auto &e : entries) {
            std::string folder = e.fullPath.substr(0, e.fullPath.rfind('/'));
            if (!folder.empty() && folder.back() == ':') folder += '/';
            e.position = counts.HasItem(folder, e.name) ? counts.GetInt(folder, e.name, 0) : 0;
        }
    } else return;
    NavListing::sortRow(entries, by);
}
// The lists that need nothing of the folder itself.
static bool navGamesListing(std::vector<DirEntry> &entries) {
	const NavGames::Row &row = NavGames::row();
	entries.clear();
	if (NavGames::grouped() && NavGames::at() == NavGames::At::Row) {
  if (NavGames::grouping() == 3) {
   std::vector<NavGames::Loose> games;
   if (!row.letters.empty() && !NavGames::letterGames(0, games)) return false;
   entries.reserve(games.size());
   for (const auto &l : games) navGamesAdd(entries, l.path, false, l.size, l.time);
   navGroupOrder(entries);
  } else for (size_t i=0; i<row.letters.size(); ++i) {
   entries.emplace_back(NavGames::lettersName(row.letters[i]), true, (int)i, false);
   entries.back().fullPath = NavGames::pathOf(i); entries.back().beside = 0;
  }
  file_count = entries.size(); fileStartPos = NavGames::grouping() == 3 ? 0 : file_count;
 } else if (NavGames::none()) { NavUndo::stands(entries); file_count = entries.size(); fileStartPos = 0; }
	else if (NavGames::at() == NavGames::At::Letter) {
		std::vector<NavGames::Loose> games;
		if (!NavGames::letterGames(NavGames::letter(), games)) { NavGames::goLetter(-1); return false; }
		entries.reserve(games.size());
		for (const NavGames::Loose &l : games) navGamesAdd(entries, l.path, false, l.size, l.time);
		// By name they stand as the letters were cut; the played orders are those of the folder the games lie in.
		if (NavGames::grouped()) navGroupOrder(entries);
        else if (const int by = navRowSort(); NavListing::sortTakesPositions(by)) { navApplySortInputs(NavGames::home().c_str(), by, entries); NavListing::sortRow(entries, by); }
		file_count = entries.size(); fileStartPos = 0;
	} else if (NavGames::at() == NavGames::At::Row && !row.letters.empty()) {
		const std::string own = row.base == "/" ? "/" : row.base + "/";
		for (const NavGames::Entry &e : row.folders) if (e.path.compare(0, own.size(), own) == 0 && e.path.find('/', own.size()) == e.path.npos && !NavGames::gone(e.path)) navGamesAdd(entries, e.path, true);
		navOrderListing(NavGames::home().c_str(), entries);
		navGamesDress(entries);
	} else return false;
	dirInfoIniFound = backFound = false;
	recalculateBoxesCount();
	return true;
}

// The row without what stands there from elsewhere: what a file operation or an order made by hand may know of the folder.
static std::vector<DirEntry> navGamesOwn(const std::vector<DirEntry> &entries) {
	std::vector<DirEntry> own;
	for (const DirEntry &e : entries) {
		const bool here = navEntryHere(e) || (NavGames::letterByPath(e.fullPath) < 0 && NavFileOps::samePath(e.fullPath, NavFileOps::join(NavGames::home(), e.name)));   // (one held over the row that lies here)
		if (here) { own.push_back(e); own.back().fullPath.clear(); }
	}
	return own;
}

static void navReadFolder(std::vector<DirEntry> &dirContents, const std::vector<std::string_view> extensionList) {
	listAhead.drop();   // there is one scan at a time, and this one is waited for
	NavFooterListHold footerHold;   // file_count is 0 until the listing is back (graphics/navFooter.h)
	dirContents.clear();

	file_count = 0;
	fileStartPos = 0;
	if (navLibraryRecent()) {
		dirInfoIniFound = backFound = false;
		navRecentListing(dirContents,extensionList);
		file_count=dirContents.size();
		recalculateBoxesCount(); return;
	}
	if (navRestoreBrowseListing && navBrowsePath == NavGames::key()) {
		navRestoreBrowseListing = false;
		dirContents = navBrowseEntries; file_count = dirContents.size();
		fileStartPos = navBrowseFileStart;
		backFound = !dirContents.empty() && dirContents.front().name == "..";
		dirInfoIniFound = false;
		recalculateBoxesCount(); return;
	}
	navRestoreBrowseListing = false;

	// The listing this scan would produce, if it is still in RAM from an earlier
	// visit this run (navListingCache.h has why it can be trusted). Folders on
	// the device the menu runs from only: a Slot-1 card browsed from an SD boot
	// can be swapped under the menu. The signature is every setting the scan
	// below reads, so a different setting is a different listing and misses.
	// Static, not on the stack: this frame stays live under every object paint
	// the scan services, and PATH_MAX is a kilobyte.
	static char navCwd[PATH_MAX];
	const bool navCacheable = getcwd(navCwd, sizeof(navCwd)) != nullptr
	                          && NavListingCache::onDevice(navCwd, sys().isRunFromSD() ? "sd:" : "fat:");
	const u32 navListingSig = navListingSignature(navCacheable ? navCwd : "", extensionList);
	// Closes the scan window however this function ends.
	NavListingCache::ScanWindow navScanWindow;
	// Cleared by any read error in the scan below. Such a scan lists what it could
	// - as it always has - but is never kept, so the error lasts one visit and not
	// the rest of the run.
	bool navScanClean = true;
	if (navTrace()) {
		if (const char *dropped = NavListingCache::takeDropNote()) {
			char note[160];
			snprintf(note, sizeof(note), "nav: dir cache dropped since last listing: %s", dropped);
			navLogNote(note);
		}
	}
	if (navCacheable) {
		const u32 restoreStarted = navTrace() ? navTicks() : 0;
		NavListingCache::Meta meta;
		if (NavListingCache::restore(navCwd, navListingSig, dirContents, meta)) {
			file_count = meta.fileCount;
			fileStartPos = meta.fileStartPos;
			backFound = meta.backFound;
			dirInfoIniFound = false;   // a dirInfo.twlm.ini listing is never kept
			recalculateBoxesCount();
			if (navTrace()) {
				const NavListingCache::Stats &lc = NavListingCache::stats();
				char note[160];
				snprintf(note, sizeof(note), "nav: dir cache hit entries=%d restore=%luus kept=%d bytes=%lu hits=%lu misses=%lu",
				         file_count, (unsigned long)navTicksToUs(navTicks() - restoreStarted), lc.folders,
				         (unsigned long)lc.bytes, (unsigned long)lc.hits, (unsigned long)lc.misses);
				navLogNote(note);
			}
			return;
		}
		// From here to the store below, the card is read between bgOperations()
		// calls that can write. A write that touches this folder meanwhile means
		// the listing built here is not kept.
		navScanWindow.begin(navCwd);
	}

	dirInfoIniFound = false;
	if (access("dirInfo.twlm.ini", F_OK) == 0) {
		CIniFile twlmDirInfo("dirInfo.twlm.ini");
		const int count = NavListing::dirInfoCount(twlmDirInfo);
		if (count >= 0) {
			dirInfoIniFound = true;
			for (int i = 0; i < NAV_DIRINFO_MAX_PAGES; i++) pageLoaded[i] = false;
			file_count = count;
			recalculateBoxesCount();
			return;
		}
		navScanClean = false;   // try the index again on the next visit
	} else if (errno != ENOENT) navScanClean = false;

	DIR *pdir = opendir(".");

	if (pdir == nullptr) {
		printSmall(false, 4, 4, STR_UNABLE_TO_OPEN_DIRECTORY);
	} else {
		backFound = false;
		bool navBelow = false;   // the folder has one above it
		int backPos = 0;
		NavBeside::Seen navBesideSeen;
		// Service time inside the scan, reported apart from the readdir work so
		// a directory-size-dependent hold can be attributed (lead request).
		// V34: also split by where inside bgOperations() it went - obj is the
		// top-screen presentation tick (gameCaseTick, which is what paints the
		// opening folder), snd is the theme BGM refill, other is the remainder
		// (lid/eject checks, clock, SFX, preview exit).
		u32 scanServiceTicks = 0, scanServiceCalls = 0, scanServiceObjTicks = 0, scanServiceSndTicks = 0;
		const u32 scanStarted = navTrace() ? navTicks() : 0;
		NavDirWalk navWalk(pdir);
		u32 servicedAt = vblankCount - 1;
		while (1) {
			if (servicedAt != vblankCount) {   // once a frame is what the rest of the menu asks for, not once an entry
				servicedAt = vblankCount;
				const u32 s0 = navTrace() ? navTicks() : 0;
				const u32 obj0 = navBgOpsObjTicks, snd0 = navBgOpsSndTicks;
				bgOperations(false);
				if (navTrace()) {
					scanServiceTicks += navTicks() - s0;
					scanServiceObjTicks += navBgOpsObjTicks - obj0;
					scanServiceSndTicks += navBgOpsSndTicks - snd0;
					++scanServiceCalls;
				}
			}

			// devkitPro's readdir() leaves errno 0 at the end of a folder and sets it
			// on a read error, which ends the listing early: not kept.
			errno = 0;
			NavDirWalk::Extra said;
			dirent *pent = navWalk.next(said);
			if (pent == nullptr && errno != 0) navScanClean = false;
			if (pent == nullptr || !navDirectoryCanAppend(file_count, dsiFeatures() || sys().dsDebugRam())) {
				logPrint("End of listing, Sorting: ");
				break;
			}

			if (navBesideSeen.note(pent->d_name)) continue;

			// Modern-toolchain port: this used to read the attribute byte
			// directly out of libfat's own internal DIR_ITER state
			// (pdir->dirData->dirStruct), guarded by a static_assert on
			// libfat's exact version, specifically because that struct's
			// layout is private and unversioned API surface. Confirmed by
			// reading modern libfat: not just renamed, genuinely a
			// different internal representation this session did not
			// have a safe way to re-derive by hand - the static_assert
			// existed exactly to force this re-verification on a version
			// bump, which is what has now happened. Replaced with the
			// real public API (FAT_getAttr(), already declared in
			// fat.h and already used as the documented fallback in the
			// comment this replaces) - this now costs one extra
			// filesystem lookup by name per visible entry instead of
			// reading already-in-hand iterator state, moved to AFTER
			// readdir() (needs pent->d_name) rather than before it.
			// Performance tradeoff, measured against directory-listing
			// user experience rather than microbenchmarked: this is one
			// lookup per DIRECTORY ENTRY, not per file open/read, so it
			// scales with directory size the same way the old path did -
			// noticeable only on very large (thousands-of-entries)
			// directories, where it adds one extra libfat cache lookup
			// per entry. Deferred to only the entries that are actually
			// shown (the ms().showHidden fast-skip below still applies).
			// Rig only, 0 by default: stand in for the per-entry card latency an
			// emulator does not have. One directory entry on the DSi measured
			// ~7.6 ms across readdir + FAT_getAttr + stat, so NAV_IO_DELAY_US
			// = 7600 here reproduces a hardware-like scan. See RESULT.md.
			navIoDelay();
			if (pent->d_type == DT_DIR && strcmp(pent->d_name, "..") == 0) {
				navBelow = true;
				if (navLibraryEnabled()) continue;   // a tile only in an empty folder: after the loop
			}
			const int attrs = ms().showHidden ? 0 : said.known ? said.attrs : FAT_getAttr(pent->d_name);
			// -1 is a failed lookup, and reads as hidden below (every bit set): this
			// scan drops the entry, as it always has, and is not kept.
			if (attrs < 0) navScanClean = false;

			// Now that we've got the attrs and the name, skip if we should be hiding this
			if (NavListing::hiddenFromRow(pent->d_name, attrs, ms().showHidden)
			    || NavListing::startsTheCard(navCwd, pent->d_name, pent->d_type == DT_DIR, ms().showHidden))
				continue;

			if (navFoldersShown()) {
				if (!backFound && (pent->d_type == DT_DIR) && (strcmp(pent->d_name, "..") == 0)) {
					backFound = true;
					backPos = file_count;
					file_count++;
					fileStartPos++;
				}
			}
			const bool emplaceBackDirContent =
				NavListing::listedInRow(pent->d_name, pent->d_type == DT_DIR, navFoldersShown(), extensionList);
			if (emplaceBackDirContent) {
				// A header that could not be read - listed unchecked, or judged on
				// bytes that never arrived - is decided as it always was, but that
				// scan is not kept.
				bool mdReadError = false;
				const bool mdRejected = (pent->d_type != DT_DIR) && NavListing::isMegaDriveName(pent->d_name)
				                        && !NavListing::megaDriveHeaderAccepted(pent->d_name, &mdReadError);
				if (mdReadError) navScanClean = false;
				// Invalid string or entry point found
				if (mdRejected)
					continue;
				dirContents.emplace_back(pent->d_name, navFoldersShown() ? (pent->d_type == DT_DIR) : false, file_count, false);
				// Modern-toolchain port: size/write-time used to be read
				// directly from the raw FAT directory-entry bytes at
				// pdir->dirData->dirStruct+4 (same private-layout concern
				// as the attrs read above). Replaced with the public
				// stat(), deferred to only entries that actually get
				// listed (this block), matching the same "one extra
				// lookup per visible entry" tradeoff as FAT_getAttr()
				// above. fatTime's own contract downstream (navCatalogue.
				// cpp) is only ever "did this value change since last
				// scan", never a decoded date/time - st_mtime (a real,
				// monotonic Unix timestamp) satisfies that contract
				// exactly, so this is a value-source swap, not a lossy
				// re-encode back into the old packed FAT format.
				struct stat entryStat;
				if (said.known) {
					dirContents.back().fileSize = said.size;
					dirContents.back().fatTime = said.time;
				} else if (stat(pent->d_name, &entryStat) == 0) {
					dirContents.back().fileSize = (u32)entryStat.st_size;
					dirContents.back().fatTime = (u32)entryStat.st_mtime;
				} else {
					navScanClean = false;   // size and time read as 0 this time
				}
				logPrint("%s listed: %s\n", (pent->d_type == DT_DIR) ? "Directory" : "File", pent->d_name);
				file_count++;

				if (pent->d_type == DT_DIR)
					fileStartPos++;
			}
		}
		recalculateBoxesCount();
		for (DirEntry &e : dirContents) e.beside = e.isDirectory ? 0 : navBesideSeen.of(e.name);

		// The one order every listing of a folder shares (navListing.h - the row
		// here, and the folder tile for a folder not opened yet): Recent and Most
		// Played take their positions from this folder's line in their .ini, keyed
		// by the getcwd() path; then the global sort; then, where it applies, the
		// folder's hand-made order on top (owner, 2026-09-22: in the DSi library
		// view whatever the global sort is, elsewhere only under Custom). The
		// hand-made order comes from the order store (extras/gameorder.ini, read
		// once and kept current by every save - navFolderOrderStore.h).
		const int sortMethod = ms().sortMethod;
		getcwd(path, PATH_MAX);
		const bool handMade = navOrderListing(path, dirContents);
		switch (sortMethod) {
			case TWLSettings::ESortAlphabetical: logPrint("Alphabetical"); break;
			case TWLSettings::ESortRecent: logPrint("Recent"); break;
			case TWLSettings::ESortMostPlayed: logPrint("Most Played"); break;
			case TWLSettings::ESortFileType: logPrint("File type"); break;
			case TWLSettings::ESortCustom: logPrint("Custom"); break;
			default: break;
		}
		if (handMade) logPrint(", hand-made order");
		logPrint("\n\n");
		if (backFound) {
			dirContents.insert(dirContents.begin(), {"..", true, backPos, false});
		} else if (dirContents.empty() && navBelow && navLibraryEnabled() && navFoldersShown()) {
			NavListing::wayUp(dirContents, true);
			backFound = true;
			file_count = fileStartPos = 1;
			recalculateBoxesCount();
		}
		if (fileStartPos && !ms().showHidden && NavFirstFolder::withoutEmptyRoms(path, dirContents)) {
			--file_count; --fileStartPos;
			recalculateBoxesCount();
		}
		closedir(pdir);
		if (navTrace()) {
			char note[192];
			// service= is unchanged and still the whole bucket, so the existing
			// parsers keep working; svcObj/svcSnd/svcOther are the V34 split of
			// that same number. Subtracted rather than measured so the three
			// always add up to service= exactly; clamped because the two deltas
			// are sampled per call and a counter wrap would otherwise print a
			// nonsense "other".
			const u32 svcTotal = navTicksToUs(scanServiceTicks);
			const u32 svcObj = navTicksToUs(scanServiceObjTicks);
			const u32 svcSnd = navTicksToUs(scanServiceSndTicks);
			const u32 svcOther = svcTotal > svcObj + svcSnd ? svcTotal - svcObj - svcSnd : 0;
			snprintf(note, sizeof(note), "nav: dir scan entries=%d holding=%d total=%luus service=%luus calls=%lu svcObj=%luus svcSnd=%luus svcOther=%luus",
			         file_count, navTransitionHolding() ? 1 : 0,
			         (unsigned long)navTicksToUs(navTicks() - scanStarted), (unsigned long)svcTotal, (unsigned long)scanServiceCalls,
			         (unsigned long)svcObj, (unsigned long)svcSnd, (unsigned long)svcOther);
			navLogNote(note);
		}
		// Keep what the scan produced, for the next Enter or Back that lands here -
		// unless it met a read error, in which case the next visit scans again.
		bool navKept = false;
		const char *navWhyNot = "other device";
		if (navCacheable) {
			if (navScanClean) {
				NavListingCache::Meta meta;
				meta.fileCount = file_count;
				meta.fileStartPos = fileStartPos;
				meta.backFound = backFound;
				navKept = NavListingCache::store(navCwd, navListingSig, dirContents, meta, &navWhyNot);
			} else {
				NavListingCache::discardScan(navCwd);
				navWhyNot = "read error";
			}
		}
		if (navTrace()) {
			const NavListingCache::Stats &lc = NavListingCache::stats();
			char note[160];
			if (navKept)
				snprintf(note, sizeof(note), "nav: dir cache stored entries=%d kept=%d bytes=%lu/%lu evictions=%lu",
				         file_count, lc.folders, (unsigned long)lc.bytes,
				         (unsigned long)NavListingCache::kBudgetBytes, (unsigned long)lc.evictions);
			else
				snprintf(note, sizeof(note), "nav: dir cache not kept (%s) entries=%d kept=%d bytes=%lu/%lu",
				         navWhyNot, file_count, lc.folders, (unsigned long)lc.bytes,
				         (unsigned long)NavListingCache::kBudgetBytes);
			navLogNote(note);
		}
	}
}

void getDirectoryContents(std::vector<DirEntry> &dirContents, const std::vector<std::string_view> extensionList = {}) {
	if (navLibraryRecent() || NavGames::at() == NavGames::At::Folder) { navReadFolder(dirContents, extensionList); return NavUndo::listed(dirContents); }
	NavUndo::listed(dirContents);
	if (NavGames::renewed()) navRestoreBrowseListing = false;
	if (navRestoreBrowseListing && navBrowsePath == NavGames::key()) return navReadFolder(dirContents, extensionList);   // as it stood, from memory
	const u32 started = navTicks();
	if (navGamesListing(dirContents)) { listAhead.drop(); navRestoreBrowseListing = false; }
	else { navReadFolder(dirContents, extensionList); if (!dirInfoIniFound) navGamesDress(dirContents); }
	if (navTrace()) { char note[128]; snprintf(note, sizeof note, "games: list %.40s entries=%d folders=%d time=%luus", NavGames::key().c_str(), file_count, fileStartPos, (unsigned long)navTicksToUs(navTicks() - started)); navLogNote(note); }
}

#if defined(HOME_GUEST) && HOME_WRITES
#pragma GCC pop_options
#endif
// Hand the freshly built listing to the catalogue. Called wherever the listing
// is (re)built, so an on-console rename or hide re-validates rather than
// leaving the map pointing at what used to be there.
static void navFolderPreviewReconcile(const std::vector<DirEntry> &dirContents);
static void navRelistFolder(std::vector<DirEntry> &dirContents,bool asRecent=navLibraryRecent()) {
	// The folder tile that stands for this folder in its parent is checked
	// against what the row really lists now (navFolderPreviewReconcile()).
	NavPageAhead::drop();
	if (!asRecent && NavGames::grouped()) {
        if (NavGames::grouping() != 3 && NavGames::letter() < 0) { navCloseFolder(); return; }
        asRecent = true;   // paths, never a basename relative to the last real folder
    }
    if (!asRecent) navFolderPreviewReconcile(dirContents);
	static std::vector<DirEntryView> navView;
	navView.clear();
	navView.reserve(dirContents.size());
	for (const DirEntry &de : dirContents)
		navView.push_back({de.name.c_str(), de.isDirectory, de.fileSize, de.fatTime});
	if (asRecent) {
		std::vector<const char *> paths;
		for (const auto &de : dirContents) paths.push_back(de.fullPath.c_str());
		navOpenCollection(paths.data(), navView.data(), navView.size());
	} else navOpenFolder(navView.data(), (int)navView.size());
	// Every name in there is a pointer into a std::string this function does not
	// own. navOpenFolder has copied what it needs; leaving them in a static is
	// leaving a vector of dangling pointers lying around for the next reader.
	navView.clear();
}

// 17d item 3. One compact line per ten visible slots: the identity hash the
// catalogue resolved for that slot, or the live name's hash when it did not
// serve it, plus u/s. Two folder entries either side of a move-app reorder
// should differ ONLY in the slots that moved, and a rebuilt map that shifted
// shows up as every slot after the insertion point changing at once.
// Ten per line and four lines: the nav log queue holds twelve.
static void navLogPageContents(std::vector<DirEntry> &dirContents) {
	if (!ms().navTrace) return;
	const int first = PAGENUM * 40;
	const int total = (int)dirContents.size();
	for (int base = 0; base < 40; base += 10) {
		char line[160];
		int w = 0;
		bool any = false;
		for (int k = 0; k < 10 && w < (int)sizeof(line) - 12; k++) {
			const int idx = first + base + k;
			if (idx >= total) break;
			any = true;
			// Three states, not two. `u` is what the catalogue will actually SERVE
			// (navEntryServes, i.e. navFillGameInfo will take it); `m` is matched but
			// handed back to getGameInfo anyway - a correct map that still takes the
			// stock path; `s` is stale. A reorder diff wants those distinguished,
			// because m->s and u->m mean different things.
			// `f` is a folder the catalogue vouches for (no custom icon, so no
			// probes): not a ROM record, so it hashes by name like `s`.
			const bool serves = navEntryServes(idx);
			const bool matched = navEntryUsable(idx);
			const bool folder = navEntryFolderIconKnownAbsent(idx);
			const u32 h = matched ? navEntryIdentHash(idx)
			                      : navFnv1aStr(dirContents[idx].name.c_str());
			w += snprintf(line + w, sizeof(line) - w, "%08lx%c ",
			              (unsigned long)h, serves ? 'u' : (matched ? 'm' : (folder ? 'f' : 's')));
		}
		if (!any) break;
		char out[160];
		// PAGENUM, because two pages of one folder produce two sets of these and a
		// diff that cannot tell them apart is worse than no diff.
		snprintf(out, sizeof(out), "nav: page %d[%02d-%02d] %s", PAGENUM, base, base + 9, line);
		navLogNote(out);
	}
}

bool nowLoadingDisplaying = false;
bool navFastFade = false;
volatile bool navSlidePending = false;

static void displayNowLoading(bool force) {
    if (homeSwitchMenuHidden()
#ifdef HOME_GUEST
        || homeMenuPreparing()
#endif
        || rowUnseen || navTransitionHolding()) {
        nowLoadingDisplaying = true;
        showProgressIcon = showProgressBar = false;
        return;
    }
	displayGameIcons = false;
	if (!force && (navEnabled() || ms().navTwoPhase) && ms().theme == TWLSettings::EThemeDSi) {
		// Keep the original transition direction. Fading a loading screen IN
		// here only to fade it OUT again used to add two complete fades. On a
		// card without the catalogue too: getFileInfo decides (navShortWait).
		nowLoadingDisplaying = true;
		showProgressIcon = showProgressBar = false;
		return;
	}
	fadeType = true; // Fade in from white
	std::string msg;
	printLarge(false, 0, 88, STR_NOW_LOADING, Alignment::center);
	if (!sys().isRegularDS()) {
		if (ms().theme == TWLSettings::EThemeSaturn) {
			printSmall(false, 0, 20 + smallFontHeight(), ms().secondaryDevice ? STR_LOCATION_SLOT_1 : (ms().showMicroSd ? STR_LOCATION_MICRO_SD : STR_LOCATION_SD), Alignment::center);
		} else {
			printSmall(false, 0, 168, ms().secondaryDevice ? STR_LOCATION_SLOT_1 : (ms().showMicroSd ? STR_LOCATION_MICRO_SD : STR_LOCATION_SD), Alignment::center);
		}
	}
	updateText(false);
	nowLoadingDisplaying = true;
	while (!screenFadedIn()) 
	{
		bgOperations(true);
	}
	bgOperations(false);
	showProgressIcon = true;
}

void displayNowLoading() { displayNowLoading(false); }

// dirContents by reference, not by value. Taken by value this deep-copied a
// vector of up to 1024 DirEntry - each holding a std::string - on EVERY step of
// a held scroll, which is ~400 heap allocations per cursor move out of the heap
// the catalogue's pools live in. Nothing here mutates it.
// A cover goes by the file's name or by the game's ID, the file's name first. An English one goes by the ID: where it is wished, that comes first.
// The ring knows nothing of it: what it has was made from the others, so for such a game it is not asked and keeps nothing. ahead: at a step, which
// never waits for the card: also where there only may be one.
static bool coverEnglishFirst(int slot, bool ahead = false) {
	if (ahead) return navCoverMayBeEnglish(slot);
	const char *const key = navGameKey(slot, Kept::Cover);
	return NavGameIdentity::keptId(key) != key && !NavArtwork::original(slot);
}
static void navObjectAnnounce(const char *name, bool flatArtShown); // defined with updateBoxArt below
// --- V35 two-phase page fill -------------------------------------------------
// A folder Enter used to read every one of the page's forty slots from the card
// before the row was allowed on screen. It now reads only the slots the first
// visible screen needs, lets the row in, and streams the rest from the browse
// loop's own arbitrated background point.
//
// The safety rule this is built around: WHICH entry a key press acts on never
// depends on any of this. The launch target is dirContents[CURPOS + PAGENUM*40],
// which comes from the directory scan and is fully sorted and final before the
// row is ever interactive. Deferring only ever affects an entry's ICON and its
// launch-method flags, and navEnsureSlot() is what guarantees even those have
// arrived before anything reads them for the selected slot.
//
// Declared here because moveCursor() sits above the definitions.
static void navEnsureSlot(const std::vector<DirEntry> &dirContents, int i, bool picture = true);
static void navIconUpdate(const std::vector<DirEntry> &dirContents, int i);
bool navSlotIsReady(int i);
namespace { void navSlotWindow(int &first, int &count); void navSlotWindowAt(int tile, int &first, int &count); }
// The row is under way to a tile that presses still waiting lead to (moveCursor's glide): it goes there now, the presses are
// answered one after the other when it is nearly there, and none of them sends it back.
static int rowAhead = 0, rowAheadTile = 0;   // how many presses the row is ahead of the selection, and where it goes
static int rowGoal() {
	return navInputRowAhead(CURPOS, last_used_box, (showLshoulder ? 0 : KEY_L) | (showRshoulder ? 0 : KEY_R), [](int tile) {
		int first, count;
		navSlotWindowAt(tile, first, count);
		for (int i = first; i < first + count; i++)
			if (i <= last_used_box && !navSlotIsReady(i)) return false;   // not read yet: the press waits for the card, as every step does
		return true;
	}, rowAhead);
}
void navTwoPhaseBegin(void);
void navTwoPhaseRowReady(void);
void navStreamPageSlot(const std::vector<DirEntry> &dirContents, bool budgetAvailable);

// An arrow found no tile that way. Not a refusal: the row is pushed against its end and springs back (graphics/navRowLean.h),
// and what stands on the top screen answers with it. Once a press, however long it is held.
static bool navCarryTopBeat(NavObject::CarryEvent e, int arg = 0);
// One sound for the row below and what it stops on top: a folder is cardboard with games in it, anything else the row's own.
static void rowEndSound() { if (navObjectFolderStands()) snd().playThing(NavThings::FolderEnd); else snd().playRowEnd(); }
static void rowEnd(bool right) {
	if (ms().theme == TWLSettings::EThemeSaturn || edgeBumpSoundPlayed) return;
	if (ms().theme != TWLSettings::EThemeDSi) { snd().playWrong(); return; }
	navRowEndPush(right ? 1 : -1);
	navCarryTopBeat(NavObject::CarryEvent::Bump, right ? 1 : -1);
	rowEndSound();
}

// minEntry/maxEntry bound the slot on this page. The carry uses them to keep a
// lifted entry off the Back tile's slot and inside the page.
//
// oneStep: exactly one step, and no reading of the pad. The carry asks for
// this: it takes its keys from the VBlank queue, one per step, so a key held
// or tapped while this step slides is its own next step there - stepping on
// here while the key is down would count it twice, and the settle delay after
// a first step, which only exists to tell a tap from a hold here, would only
// hold the next queued key back.
// jumpTo: with oneStep, the selection goes straight to that slot of the page
// instead of one tile on, and the row glides there in its one slide (the page
// keys at the row's first and last page, lane L). The step sound is left to
// the caller, which has already played its own.
void moveCursor(bool right, const std::vector<DirEntry> &dirContents, int maxEntry = 0xFFFF, int minEntry = 0, bool oneStep = false, int jumpTo = -1) {
	// The carry supplies a decided step and keeps its existing owner. Only
	// the legacy scrolling loop below reads the pad itself.
	if (!oneStep) navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);
	// A carry's step (oneStep with an entry lifted) on the DSi theme makes no sound
	// here: the carry plays it with the picture it belongs to (carryRun,
	// carrySoundWithPicture). Its refusal never does.
	const bool carryStep = movingApp != -1 && oneStep;
	if (navTransitionDealing()) navTransitionFinish();   // its places are counted from the chosen tile
	if (jumpTo >= 0) oneStep = true;
	if ((right && (CURPOS >= last_used_box || CURPOS >= maxEntry)) || (!right && CURPOS <= minEntry)) {
		if (!carryStep) rowEnd(right);
		edgeBumpSoundPlayed = true;
		return;
	}

	const bool early = navEarlyTake(jumpTo >= 0 ? (right ? KEY_R : KEY_L) : (right ? KEY_RIGHT : KEY_LEFT));   // its slide is under way: the same target is set below
	int loadedFirst = 0, loadedLast = 39;          // a glide's: the tiles whose pictures are known to be in their banks
	if (jumpTo >= 0 && early) {
		// On its way to the next tile already. What that brings into view has been read (navEarlyArm); its picture may be missing.
		int count;
		navSlotWindow(loadedFirst, count);
		loadedLast = loadedFirst + count - 1;
		if (const int coming = CURPOS + (right ? 3 : -3); coming >= 0 && coming <= last_used_box && (coming < loadedFirst || coming > loadedLast)) {
			navIconUpdate(dirContents, coming);
			(right ? loadedLast : loadedFirst) = coming;
		}
	}
	navSpanBegin(NavSpanMoveTotal);
	waitForNeedToPlayStopSound = 1;
	settingsChanged = true;
	bannerTextShown = false;

	// A carry's step (oneStep) is answered the way a browse step is: the slide's
	// target moves with CURPOS and the VBlank handler follows it (NavMotion::follow,
	// the row's one slide), nothing blocking here. It used to wait out a service
	// pass, ramp the target 9 px a frame and wait for the slide to end - the step
	// began 3 frames after its key and every later key waited behind it.
	const bool responsive = ms().theme == TWLSettings::EThemeDSi && (movingApp == -1 || carryStep);
	bool firstMove = true, together = false; int stepped = 0;
	touchPosition touch;
	do {
		if (jumpTo >= 0) {
			CURPOS = std::clamp(jumpTo, minEntry, std::min(last_used_box, maxEntry));
		} else if (right && CURPOS < last_used_box && CURPOS < maxEntry) {
			CURPOS++;
		} else if (!right && CURPOS > minEntry) {
			CURPOS--;
		} else  {
			if (!carryStep) rowEnd(right);
			edgeBumpSoundPlayed = true;
			navSpanEnd(NavSpanMoveTotal);
			return;
		}
		// The carry's slide starts before anything else here can take time (the
		// slot fill below can read the card).
		if (responsive && carryStep) {
			titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
			titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
		}

		// THE INSTANT SWAP. Inside moveCursor, so it happens on every step of a
		// held scroll and not only when the key is released - which is the
		// single biggest cause of "sluggish": updateBoxArt() is not called from
		// here at all, so a held scroll used to show an empty top screen the
		// whole way and then one PNG decode at the end.
		//
		// No card I/O, no lodepng, no malloc, no access(), no VCOUNT spin: two
		// strided copies out of a resident record and one 115-row band commit
		// that the VBlank IRQ issues at the top of the next vblank.
		//
		// Not while an app is being moved: that UI owns the screens, draws its
		// own background (currentBg = 2) and is not showing box art at all.
		//
		// A carry's step leaves the top screen alone: what is on it is the
		// carried entry's own case or object - the thing in the owner's hand -
		// and it stays for the whole carry, answering each step
		// (navObjectCarry.h). Until lane/carry-motion-2 the first step let the
		// case go and cleared the art in one frame, and it came back about 72
		// frames after the drop (ds/cloud-lead-20260923/carry-motion/).
		const bool quick = responsive && !carryStep && jumpTo < 0 && gameCaseStepIsQuick();
		if (!carryStep && (jumpTo >= 0 || !gameCaseRides(right ? 1 : -1))) {
			gameCaseLeaveNow();   // still leaving for the step before: gone at once
			gameCaseLeave(true, right ? 1 : -1);
		}
		together = quick && movingApp == -1 && ms().theme == TWLSettings::EThemeDSi && gameCaseComesWithStep();   // its box is drawn at the end of this step: the name waits for it
		if (!together) { navStepTogether.dropped(); navTextHold(false); }
#if QUICK_SWAP_MENU || (defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6)
		navHeldStep(right);
#endif
		coverStepped();   // the new selection's cover waits for it to rest (updateBoxArt)
		// The cursor has just moved, and everything below reads THIS slot's
		// metadata (the box-art plan, customIcon inside navObjectAnnounce, the
		// title). Its data has to be here first. One slot, bounded; normally
		// already streamed, in which case this is a bool test.
		if (jumpTo >= 0) {
			// A jump (the page keys' glide, below): every tile the row will stop
			// on is read now, before the row is given its new target - the card,
			// and only for tiles the streamer has not reached yet - so it never
			// arrives on unread-game pictures that then change one by one. Their
			// pictures are brought in by the glide itself, not here: a picture
			// loaded now would repaint a tile still in view. Tiles the row only
			// passes at speed keep the scroll's own rule: read or not, no
			// waiting. Two more on the side it comes in from are read as well:
			// they are still in view while the row slows over its last two tiles.
			int first, count;
			navSlotWindow(first, count);
			if (right) { first -= 2; count += 2; } else count += 2;
			for (int i = first; i < first + count; i++) navEnsureSlot(dirContents, i, false);
		}
		navEnsureSlot(dirContents, CURPOS, jumpTo < 0);
		// A step: the tile it brings into view (two on) and the one behind it
		// (three on, the next step's) are read now if the streamer has not
		// reached them. The streamer only runs while nothing is held, nothing is
		// queued and no preview has the card, so a walk along a row outran it,
		// and each tile then came into view as the unread-game picture and
		// changed to its own only when the cursor landed on it (the owner, on
		// the console, 17 Dec 2026). One tile a step, the read the step made
		// for its own tile until now, three tiles earlier; the tile coming into
		// view was read by the step before, so its picture is its own from its
		// first frame. Their pictures are brought in below and by later steps.
		if (jumpTo < 0) for (int ahead = 2; ahead <= 3; ahead++) navEnsureSlot(dirContents, CURPOS + (right ? ahead : -ahead), false);
		const int navSel = CURPOS + PAGENUM * 40;
		if (navSel < (int)dirContents.size()) {
			navHistoryRemember(navHistoryFolder(), navEntryIdentity(dirContents[navSel]), navSel);
			char note[256];
			snprintf(note, sizeof(note), "nav: selected %d %s", navSel, dirContents[navSel].name.c_str());
			navLogNote(note);
		}
		navRingCentre(navSel, (int)dirContents.size());
		const bool navCanSwap = (movingApp == -1) && (navSel < (int)dirContents.size());
		if (navCanSwap) {
			navVbSpanBegin(NavVbMoveToSlide);
			navVbSpanBegin(NavVbMoveToPixels);
			// A jump's row is given its target where its pictures start to be
			// brought in (below), not here: the title and the far end's tiles
			// are read first, and a row already moving would pass tiles nobody
			// is loading yet.
			if (responsive && jumpTo < 0) {
				const int goal = rowAhead > 0 && --rowAhead > 0 ? rowAheadTile : CURPOS;   // the glide loaded the tiles there, and no others
				titleboxXdest[ms().secondaryDevice] = goal * titleboxXspacing;
				titlewindowXdest[ms().secondaryDevice] = goal * 5;
				navSlidePending = true;
			}
		}
		// Same plan updateBoxArt() acts on (navObjectScene.h) - the ring is
		// exclusively generic/TID-keyed content (navEntryIdentHash matches by
		// TID), never a specific entry's own explicit art, so a row the
		// object owns must never even attempt this swap: calling
		// navSwapTopScreen() BEFORE navObjectAnnounce() below means a swap
		// this menu did not gate here would paint flat cover pixels before
		// the object ever got a say, regardless of call order.
		const bool ownCover = besideExact(dirContents[navSel].beside) & NavBeside::Cover;   // it comes before the ring's
		const bool caseBrowsingPlan = navCanSwap && !ownCover && navObjectBoxArtPlan(isDirectory[CURPOS], strcmp(dirContents[navSel].name.c_str(), "..") == 0, bnrRomType[CURPOS], isHomebrew[CURPOS], isTwlm[CURPOS]).tryGenericFallback;
#ifdef HOME_GUEST
		homeSelection(dirContents, navSel);
#else
		waitsSelection(dirContents, navSel);
#endif
#ifdef HG_PAINTED   // the painted Home shows the held game's own picture for it; a hardware visit has none
		const bool navSwapped = !homeMenuPausedSelection() && caseBrowsingPlan && !gameCaseTakesCover() && !coverEnglishFirst(CURPOS, true) && navSwapTopScreen(navSel, true);
#else
		// A cover the case would take as its front is not handed over from the
		// press: the case's own load and paint would then run under a held key
		// and between quick presses. It comes after the rest, like a decoded one.
		#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
		const bool heldCard = homeMenuPausedSelection() && hgHwPhotoVisit();   // its card, no case
#else
#if QUICK_SWAP_MENU
        const bool heldCard = printTile();
#else
        const bool heldCard = false;
#endif
#endif
		const bool navSwapped = !heldCard && caseBrowsingPlan && !gameCaseTakesCover() && !gameCaseLeaving() && !coverEnglishFirst(CURPOS, true) && navSwapTopScreen(navSel, true);   // (under a box that leaves it would be wiped: updateBoxArt)
#endif
		if (navSwapped) boxArtLoaded = true;
		// The instant swap can end this selection's top-screen work here, so
		// announce the object from the move itself, not only from updateBoxArt.
		// A swap the game case took as its front wrote no flat pixels: the object
		// then leaves the ordinary way (animated exit, the case waits for it).
		// Only flat pixels on the stage justify the instant cut.
		if (!navCanSwap) { if (!carryStep) navObjectRelease(); }
		else if (navSwapped && !tex().flatArtWritten()) navObjectRelease();
		else navObjectAnnounce(dirContents[navSel].name.c_str(), navSwapped);

		// The name belongs to the accepted selection, including during a held
		// scroll. The idle loop can be starved by continuous input; its title
		// work must not be the only place that publishes this cached banner.
		if (movingApp == -1) {
			navSpanBegin(NavSpanTextUpdate);
#ifdef NAV_AHEAD
			navSideWordsDrop();
#endif
			clearText(false);
			if (CURPOS + PAGENUM * 40 < (int)dirContents.size()) {
				if (ms().theme != TWLSettings::EThemeSaturn)
					currentBg = 1;
				navSpanBegin(NavSpanTitleUpdate);
				titleUpdate(dirContents[CURPOS + PAGENUM * 40].isDirectory,
							dirContents[CURPOS + PAGENUM * 40].name,
							CURPOS);
				navSpanEnd(NavSpanTitleUpdate);
				bannerTextShown = true;
			} else {
				if (ms().theme != TWLSettings::EThemeSaturn)
					currentBg = 0;
			}
			if (ms().theme == TWLSettings::EThemeHBL) {
				printLarge(false, 0, 142, "^", Alignment::center, FontPalette::overlay);
				printSmall(false, 4, 174, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
				printSmall(false, 256-4, 174, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
			} else if (ms().macroMode && ms().theme != TWLSettings::EThemeSaturn) {
				printSmall(false, 4, 152, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
				printSmall(false, 256-4, 152, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
			}
			for (int n = 0; n < 2 && navStepTogether.holds(); ++n) swiWaitForVBlank();   // the last step's name and box go first: this page is theirs until then
			if (together) navTextHold(true);
			updateText(false);
			navSpanEnd(NavSpanTextUpdate);
		}

		// A jump brings its pictures in as the row passes them (below): loading
		// the far end's edge tile now would repaint a tile still in view.
		int pos = CURPOS + (right ? 2 : -2);
		// A carry's step on the DSi theme brings its own in (carryRun, carryPicture).
		// Nor a step that the row is ahead of: the glide has filled the six banks for where the row goes.
		if (jumpTo < 0 && !rowAhead && !(carryStep && responsive) && pos >= 0 && pos + PAGENUM * 40 < (int)dirContents.size()) {
			navSpanBegin(NavSpanIconUpdate);
			// The slot two ahead was read above (or long ago), so this is the
			// tile's own picture; the unread-game picture is left for an entry
			// that has none.
			navIconUpdate(dirContents, pos);
			navSpanEnd(NavSpanIconUpdate);
		}

		// The responsive path returns to the input-aware idle service immediately.
		// Running the non-yielding background service here made every committed
		// edge wait behind preview/case composition before the next queue poll.
		if (!responsive) {
			navSpanBegin(NavSpanBgOps);
			bgOperations(false);
			navSpanEnd(NavSpanBgOps);
		}

		if (!(carryStep && responsive) && jumpTo < 0) snd().playSelect();

		if (responsive && jumpTo >= 0) {
			// The row has six picture banks (tile i is drawn from bank i % 6), so
			// a glide across more tiles than that has to bring each tile's picture
			// in as it comes into view. Until this was here the glide showed the
			// starting tiles' pictures on whatever it passed and left them on the
			// tiles it stopped at. Each pass: the VBlank handler has just moved
			// the row, so the tiles of the frame about to be drawn are known; any
			// of them whose bank holds another tile is loaded now, inside the
			// blanking period. At most five pictures are in view at once and the
			// bank a load takes belongs to a tile six away, which is not.
			// It ends once everything in view belongs to the resting window:
			// that window is then loaded whole and the slow end of the glide needs
			// nothing more, so the next key is not kept waiting for it.
			int &rowPx = titleboxXpos[ms().secondaryDevice];
			auto firstInView = [&](int px) { return std::max(0, (px - 144 + titleboxXspacing * 64) / titleboxXspacing - 64 + 1); };
			auto lastInView = [&](int px) { return std::min(last_used_box, (px + 143) / titleboxXspacing); };
			// What is in view now is right (a row still sliding from an earlier
			// step or glide has its own pictures loaded); every other bank is
			// taken as unknown. Only then does the row get its target.
			int bank[6] = {-1, -1, -1, -1, -1, -1};
			for (int i = std::max(loadedFirst, firstInView(rowPx)); i <= std::min(loadedLast, lastInView(rowPx)); i++) bank[i % 6] = i;
			int restFirst, restCount;
			// A press made on the way turns the row in the same refresh; its title, sound and case come with its own step.
			const bool under = movingApp == -1 && (rowAhead || rowPx != CURPOS * titleboxXspacing);   // not a row that was put there
			auto aim = [&] {
				const int goal = under ? rowGoal() : CURPOS;
				rowAheadTile = goal;
				titleboxXdest[ms().secondaryDevice] = goal * titleboxXspacing;
				titlewindowXdest[ms().secondaryDevice] = goal * 5;
				// Six tiles in a row have a bank each. At an end of the row none of the six is kept for a tile that is not there:
				// they are the last ones the row passes, and the glide is done with its pictures three tiles before it rests.
				navSlotWindowAt(goal, restFirst, restCount);
				restFirst = std::clamp(restFirst, 0, std::max(0, last_used_box - 5));
				restCount = std::min(6, last_used_box + 1 - restFirst);
			};
			aim();
			navSlidePending = true;
			auto bring = [&](int i) {
				if (bank[i % 6] == i) return;
				bank[i % 6] = i;
				navIconUpdate(dirContents, i);
			};
			for (int pass = 0, was = rowPx; pass < 120; pass++, was = rowPx) {   // room for a row turned round several times
				swiWaitForVBlank();
				aim();
				const bool away = (rowPx - was) * (titleboxXdest[ms().secondaryDevice] - rowPx) < 0;   // turned round, and still running on
				const int from = firstInView(rowPx), to = lastInView(rowPx);
				if (!away && from >= restFirst && to < restFirst + restCount) break;
				for (int i = from; i <= to; i++) bring(i);
			}
			for (int i = restFirst; i < restFirst + restCount; i++) bring(i);
		} else if (responsive) {
			// The VBlank handler follows the target set above.
		} else if (ms().theme != TWLSettings::EThemeSaturn) {
			for (int i = 0; i < 8; i++) {
				if (right) {
					titleboxXdest[ms().secondaryDevice] += titleboxXspacing / 8;
					if (i % 3)
						titlewindowXdest[ms().secondaryDevice]++;
				} else {
					titleboxXdest[ms().secondaryDevice] -= titleboxXspacing / 8;
					if (i % 3)
						titlewindowXdest[ms().secondaryDevice]--;
				}
				swiWaitForVBlank();
				// The band commit goes out at the top of this vblank, so this is
				// the moment the new cover is actually on the screen. One vblank
				// is the acceptance.
				if (i == 0 && navSwapped) navVbSpanEnd(NavVbMoveToSlide);
				// The commit the swap queued has almost certainly gone out by the
				// first of these vblanks; this only reads the ISR's stamp.
				navSwapPixelsPoll();
				// Nine vblanks of waiting is nine chances to fetch the covers
				// the next nine steps will want. Without this the ring cannot
				// advance during a held scroll at all.
				navRingSlideService();
			}
			titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
			swiWaitForVBlank();
		} else {
			if (right) {
				titleboxXdest[ms().secondaryDevice] += titleboxXspacing;
				titlewindowXdest[ms().secondaryDevice] += 5;
			} else {
				titleboxXdest[ms().secondaryDevice] -= titleboxXspacing;
				titlewindowXdest[ms().secondaryDevice] -= 5;
			}

			for (int i = 0; i < 4; i++)
				swiWaitForVBlank();
		}

		// Bit of delay the first time to give time to release the button
		// To allow rapid presses, the delay is not applied for 3DS theme
		// EVERY step, not only the first. A step whose cover was not resident
		// must not leave the PREVIOUS entry's cover on the top screen: the
		// wrong game's box art is worse than none, and "nothing stale" is the
		// rule the transition matrix is built on. The clear is a band commit
		// now, so it costs about what the swap does.
		const bool navHadArt = boxArtLoaded;
		if (!navSwapped && boxArtLoaded && !carryStep) {   // a carry keeps its art (above)
			// Not over the game case: its composite is the stage's, and it leaves
			// by its own motion (gameCaseOnStage). The clear put the theme's picture
			// over the whole stage in one frame and the case came back smaller to
			// finish leaving. Nor over a thing of the stage (the held game's card, a folder): the same
			// clear, one empty frame, and then the card again on its way out (2026-12-22).
			if (!rocketVideo_playVideo && !gameCaseOnStage() && !navObjectOnStage()) {
				navSpanBegin(NavSpanMoveClear);
				clearBoxArt();
				navSpanEnd(NavSpanMoveClear);
			}
			rocketVideo_playVideo = (ms().theme == TWLSettings::ETheme3DS) ? true : false;
			boxArtLoaded = false;
		}

		if (firstMove && !responsive && !oneStep) {
			firstMove = false;
			if (navSwapped) {
				// Nothing to clear - the cover was replaced, not removed - and
				// no settle delay: the 9-vblank slide is now the whole of the
				// distance between one press and the next.
			} else if (navHadArt) {
				if (ms().theme == TWLSettings::EThemeSaturn) {
					for (int i = 0; i < 10; i++)
						swiWaitForVBlank();
				}
			} else if (ms().theme == TWLSettings::ETheme3DS) {
				swiWaitForVBlank();
			} else {
				for (int i = 0; i < (ms().theme == TWLSettings::EThemeSaturn ? 15 : 4); i++)
					swiWaitForVBlank();
			}
		} else {
			if (ms().theme != TWLSettings::ETheme3DS)
				showSTARTborder = false;
		}


		if (responsive && !carryStep && jumpTo < 0) stepped = quick ? 2 : 1;
		if (responsive || oneStep) break;
		scanKeys();
		touchRead(&touch);
	} while ((keysHeld() & (right ? KEY_RIGHT : KEY_LEFT)) || ((keysHeld() & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, right)));

	// Wait for movement to finish before showing START boarder and such
	while (!responsive && (ms().theme != TWLSettings::ETheme3DS) && (titleboxXdest[ms().secondaryDevice] != titleboxXpos[ms().secondaryDevice]) && !(keysHeld() & KEY_TOUCH))
		swiWaitForVBlank();

	if (movingApp == -1 && CURPOS + PAGENUM * 40 < (int)dirContents.size())
		showSTARTborder = true;
	edgeBumpSoundPlayed = false;
	needToPlayStopSound = true;
	startBorderZoomOut = true;
	if (together) navStepTogether.begins(CURPOS);
	if (stepped) gameCaseStepped(stepped > 1);   // last: it takes some three refreshes, and the frame is out until just above
	if (together && navStepTogether.state == NavStepTogether::Draws) navStepDrawn();   // none came
	navSpanEnd(NavSpanMoveTotal);
}

// Top-screen object announcement for the current selection. Previews and
// covers belong to games only; folders, the parent entry and applications never
// get either, so their object must not depend on the cover path continuing.
// Idempotent: the scene ignores a repeat of the same selection.
// The active file-visibility policy for whatever browse session is running:
// snapshotted once, at the top of browseForFile(), from the SAME settings-
// dependent extensionList main.cpp builds and threads through
// getDirectoryContents() - installed emulators, blocked extensions, console
// model, April Fools extras. An empty list is NOT this menu's normal policy
// (nameEndsWith() with an empty list means "accept everything"; browseForFile
// is never actually called with one), so this module must never assume it.
static std::vector<std::string_view> navActiveExtensionList;
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
void navPrepareGroup() { NavGames::prepare(navActiveExtensionList); }
#endif

// A folder's first entries as its row will show them: from an earlier visit, or from the list that is read ahead anyway while
// the selection rests (listAhead); here it begins at once, a step a call.
static int navFolderFirstNames(const char *spelled, NavFolderContents::Named *out, int most, bool *onlyFolders) {
	std::string path = spelled;                                    // as getcwd() will spell it in there: that is how its list is kept
	if (const int letter = NavGames::letterByPath(path); letter >= 0) {      // a genre, or a letter: the first of its kept list, as its tile's picture
		int n = 0; *onlyFolders = false;
		for (const std::string &game : NavGames::firstGames(letter, most)) if (game.size() < sizeof(out[n].name)) { strcpy(out[n].name, game.c_str()); out[n].size = out[n].time = 0; out[n++].isDir = false; }
		return n ? n : -2;
	}
	if (const size_t twice = path.find("//"); twice != std::string::npos) path.erase(twice, 1);
	std::vector<DirEntry> rows; NavListingCache::Meta meta;
	const u32 signature = navListingSignature(path.c_str(), navActiveExtensionList);
	if (!NavListingCache::has(path.c_str(), signature)) {
		if (!navLibraryEnabled() || !navFoldersShown() || ms().secondaryDevice) return -2;
		if (listAhead.dir && listAhead.folder != path) return -1;          // another list is being read: it ends first
		if (!listAhead.dir) listAhead.icons.clear();
		return listAhead.service("", path, navActiveExtensionList) || NavListingCache::has(path.c_str(), signature) ? -1 : -2;
	}
	if (!NavListingCache::restore(path.c_str(), signature, rows, meta)) return -2;
	int n = 0;
	*onlyFolders = true;
	for (const DirEntry &e : rows) {
		*onlyFolders &= e.isDirectory;
		if (n >= most || e.name == ".." || e.name.size() >= sizeof(out[n].name)) continue;
		strcpy(out[n].name, e.name.c_str()); out[n].size = e.fileSize; out[n].time = e.fatTime; out[n++].isDir = e.isDirectory;
	}
	*onlyFolders &= n > 0;
	return n;
}
static NavFolderPreview::Policy navFolderPreviewPolicy();
static bool navFolderTilesMayRead = false;   // navFolderTilePreviewService()'s last word
static bool standingAsked = false;      // a folder in the selected one is still waiting for its picture
static bool standingAfterTiles = false; // the row's own tiles may be read now, and one in view still waits: it goes first
// A folder that stands in the selected one shows what its own tile in there will (navFolderTileFill): its own picture, else
// that of the first game in it.
static int navFolderStanding(const char *folder, const NavFolderContents::Named &which, NavFolderContents::Child &c, bool read) {
	standingAsked = true;
	if (!navFolderInfoResident(which.name)) {
		if (!read) return -1;
		navTakeCardBudget();
	}
	if (navFolderOwnIcon(which.name, c.palette, c.icon)) return 1;
	std::string path = std::string(folder) + "/" + which.name;
	if (const size_t twice = path.find("//"); twice != std::string::npos) path.erase(twice, 1);
	const u8 *icon; int system;
	const int got = NavFolderPreview::beside(path.c_str(), which.time, which.size, navFolderPreviewPolicy(), &icon, &system);
	if (got < 0 && read && !standingAfterTiles && NavFolderPreview::besideStep()) navTakeCardBudget();
	if (got <= 0) return got;
	if (system) return systemIcon(system, c.palette, c.icon);
	memcpy(c.icon, icon, sizeof(c.icon)); memcpy(c.palette, icon + sizeof(c.icon), sizeof(c.palette));
	return 1;
}
// What the tile in this slot shows, for the folder on the top screen.
static void navTileInto(NavFolderContents::Child &c, int slot, bool folder, int custom) {
	c.kind = folder ? NavFolderContents::Kind::Folder : NavFolderContents::Kind::File;
	c.system = folder ? 0 : bnrRomType[slot];
	const int borrowed = folder && custom <= 0 ? NavFolderPreview::systemIcon(slot) : 0;   // (what a folder's tile shows of its first game is its picture here too, as when the card is read)
	if (borrowed) { c.hasIcon = systemIcon(borrowed, c.palette, c.icon); return; }
	c.hasIcon = custom > 0 || (folder ? NavFolderPreview::hasIcon(slot) : bnrRomType[slot] == 0 && custom != -1);
	if (c.hasIcon) { memcpy(c.icon, bnriconTile[slot].icon, sizeof(c.icon)); memcpy(c.palette, bnriconTile[slot].palette, sizeof(c.palette)); }
}
static NavFolderContents::Sample navTilesTold;   // for the two below: it is copied where it is told
// Set down on a folder, or on a game that it makes a folder with: the top
// screen's folder takes it in (slot 40: the raised tile's own picture).
static void navFolderReceive(bool made) {
	auto &what = navTilesTold; what.count = 0; what.ready = true; what.row = false;
	if (made) navTileInto(what.children[what.count++], CURPOS, false, customIcon[CURPOS]);
	navTileInto(what.children[what.count++], 40, movingAppIsDir, movingAppCustomIcon);
	navObjectReceive(what);
}
// The first tiles of the row that is left, for the folder that comes back up with them. Only what the row has already.
// comes: of the row that has just been read, for the folder that was opened before any of its games was: as many as are there.
__attribute__((noinline, optimize("Os"))) static void navFolderBringRow(const std::vector<DirEntry> &rows, bool comes = false) {
	if (PAGENUM) return;
	auto &row = navTilesTold; row.count = 0; row.ready = row.row = true; row.given = comes;
	for (int i = 0; i < (int)rows.size() && i < 40 && row.count < NavFolderContents::MaxChildren; ++i) {
		if (rows[i].name == "..") continue;
		if (!navSlotIsReady(i) || (rows[i].isDirectory && customIcon[i] <= 0 && !NavFolderPreview::known(i))) { if (comes) break; return; }
		navTileInto(row.children[row.count++], i, rows[i].isDirectory, customIcon[i]);
	}
	navObjectBring(row);
}
// Cheap, no file I/O whatsoever (NavFolderContentsCoordinator::announce()
// forwards to NavFolderContents::begin(), which makes the same promise) -
// safe to call from every selection announcement, including the idle loop's
// own repeated re-announcement of an unchanged selection. The real,
// bounded, cancellable per-tick scan work happens only from
// navObjectFolderContentsService() below, at the SAME arbitrated main-loop
// point navLogService() itself is called from - never from here. A
// non-folder selection cancels any in-flight scan (via announce()'s own
// `isFolder=false` path).
// The page's own listing, for navSlotFile(): set by whoever fills a slot, gone with the browser that owns it.
static const std::vector<DirEntry> *navPageEntries = nullptr;
static void navObjectFolderContentsAnnounce(int kind, uint32_t id, uint32_t generation, const char *name) {
	if (kind != NavObjectFolder) { NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList); return; }
	char cwd[PATH_MAX];
	if (!getcwd(cwd, sizeof(cwd))) { NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList); return; }
	char path[PATH_MAX + 256];
	const int at = CURPOS + PAGENUM * 40;
	const std::string from = navPageEntries && at < (int)navPageEntries->size() && (*navPageEntries)[at].name == name ? (*navPageEntries)[at].fullPath : std::string();   // one that lies elsewhere, a genre or a letter
	if ((from.empty() ? snprintf(path, sizeof(path), "%s/%s", cwd, name) : snprintf(path, sizeof(path), "%s", from.c_str())) >= (int)sizeof(path)) { // never scan a silently truncated path
		NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
		return;
	}
	const char *catDir = sys().isRunFromSD() ? NAVCAT_DIR_SD : NAVCAT_DIR_FC;
	NavFolderContentsCoordinator::announce(true, ms().secondaryDevice, id, generation, path, catDir, ms().showHidden, navFoldersShown(), navActiveExtensionList);
}

// The single bounded background-service point for a folder's own children
// scan, arbitrated exactly like navLogService()/the ring's own reads - see
// the navLogService(...) call site in the main loop, where this is called
// with the SAME `navIdle && !navInputPending() && !navCardBudgetTaken()`
// budget verdict. Never called from a selection announcement: that is
// precisely the bug this replaces (a still-selected folder's many-step scan
// could previously only progress from inside navObjectAnnounce, itself
// gated by updateBoxArt's own boxArtLoaded early-return, so it could never
// finish once boxArtLoaded went true).
static void navObjectFolderContentsPublish(int device, uint32_t id, uint32_t generation, const NavFolderContents::Sample &sample) {
	navObjectAttachChildren(device, id, generation, sample);
}
static void navObjectFolderContentsService(bool budgetAvailable) {
	int first = 0, count = 0;
	navSlotWindow(first, count);
	standingAfterTiles = navFolderTilesMayRead && NavFolderPreview::pendingInRange(first, count);
	standingAsked = false;
	NavFolderContentsCoordinator::service(budgetAvailable, &navObjectFolderContentsPublish);
	if (budgetAvailable && !standingAsked && !navLibraryRecent()) NavFolderPreview::besideDrop();      // (there it is foldersBelow's)
}
// Something that is seen waits for the card: a folder's picture in the row, or the games of the folder above it.
static bool navFoldersWait() {
	int first = 0, count = 0; navSlotWindow(first, count);
	return NavFolderPreview::pendingInRange(first, count) || (navObjectFolderStands() && NavFolderContentsCoordinator::reads());
}
// WHAT DOWN LEADS TO from "Recently played": the row of folders. Over a game that waits Home comes up there with nothing read,
// and the folder came with a bare front. So while that row rests its list is read, and the pictures that its tiles in view will
// show: first that of the folder it will stand on.
static struct FoldersBelow {
	struct One { std::string path; u32 time, size; };
	std::vector<One> ones; size_t at = 0; bool listed = false;
	void forget() { if (listed) { ones.clear(); at = 0; listed = false; } }
	// The folder whose list the row is, as getcwd() will spell it; none: there are only letters or games.
	static std::string place() {
		if (!navLibraryEnabled() || !navFoldersShown() || ms().secondaryDevice || NavGames::grouped() || (NavGames::on() && (NavGames::none() || NavGames::at() == NavGames::At::Letter))) return {};
		std::string path = NavGames::on() && NavGames::at() == NavGames::At::Row ? NavGames::home() : ms().romfolder[ms().secondaryDevice];
		if (path.size() > 1 && path.back() == '/' && path[path.size() - 2] != ':') path.pop_back();
		return path;
	}
	// From memory alone. False: the list has yet to be read (listAhead).
	bool list() {
		if (listed) return true;
		const std::string from = place(); if (from.empty()) return listed = true;
		const bool row = NavGames::on() && NavGames::at() == NavGames::At::Row;
		std::vector<DirEntry> rows; NavListingCache::Meta meta;
		{	// what these say of the row on the screen stays as it is
			const int count = file_count, start = fileStartPos; const bool back = backFound, info = dirInfoIniFound;
			if (navBrowsePath == NavGames::key() && !navBrowseEntries.empty()) { rows = navBrowseEntries; listed = true; }
			else if (row && navGamesListing(rows)) listed = true;
			else if (NavListingCache::restore(from.c_str(), navListingSignature(from.c_str(), navActiveExtensionList), rows, meta)) { if (row) navGamesDress(rows); listed = true; }
			file_count = count; fileStartPos = start; backFound = back; dirInfoIniFound = info; recalculateBoxesCount();
		}
		if (!listed || rows.empty()) return listed;
		const std::string last = navHistoryKept(NavGames::key());      // as browseForFile finds the place
		int stands = std::clamp(navHistoryIndex(NavGames::key(), 0), 0, int(rows.size()) - 1), first, count;
		if (!last.empty()) for (size_t i = 0; i < rows.size(); ++i) if (navEntryIdentity(rows[i]) == last) { stands = i; break; }
		navSlotWindowAt(stands % 40, first, count); first += stands - stands % 40;
		for (int away = 0; away < count; ++away) for (const int i : {stands + away, stands - away}) {
			if (i < first || i >= first + count || i >= (int)rows.size() || (!away && !ones.empty())) continue;
			const DirEntry &e = rows[i]; if (!e.isDirectory || e.name == ".." || NavGames::letterByPath(e.fullPath) >= 0) { if (!away) break; continue; }
			ones.push_back({e.fullPath.empty() ? from + (from.back() == '/' ? "" : "/") + e.name : e.fullPath, e.fatTime, e.fileSize});
		}
		return true;
	}
	// The folder it will stand on, as long as its own list is not there.
	std::string next() const {
		return !ones.empty() && !NavListingCache::has(ones[0].path.c_str(), navListingSignature(ones[0].path.c_str(), navActiveExtensionList)) ? ones[0].path : std::string();
	}
	// Some steps of the first `upto` of them; true: the card was read.
	bool step(size_t upto) {
		if (!list()) return false;
		upto = std::min(upto, ones.size()); bool read = false; const u32 began = ScreenClock::now();
		while (at < upto && !navInputPending() && ScreenClock::us(began) < 2500) {
			const u8 *icon; int system; const One &o = ones[at];
			if (NavFolderPreview::beside(o.path.c_str(), o.time, o.size, navFolderPreviewPolicy(), &icon, &system) >= 0 || !NavFolderPreview::besideStep()) ++at;
			else read = true;
		}
		return read;
	}
} foldersBelow;

#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
// The selection is on the game that waits behind Home, and this visit has its photo: the top screen is its card's
// (navHeldCard.h), an object of the stage like a folder's. In Details that game is a case like every other.
// The older looks have no such objects: there it keeps its cover, like every other game.
static bool homeHeldTile() { return homeMenuPausedSelection() && ms().theme == TWLSettings::EThemeDSi && !homeMenuHeldBox() && !gameCaseInDetails(); }
// The top picture as a visit comes up on: the card at the stroke's last pose where the selection is on its tile, and
// nothing of the tile that was left. On a visit without a picture the game's box stands for it, and comes in as the
// page is lit (homeBoxStand): it was loaded at the hidden visit, or by an earlier one.
static void homeBoxStand();
void homeCardStand() {
	const bool stands = homeHeldTile(), box = homeMenuHeldBox();
#if QUICK_SWAP
	// Let the white paper and caption develop with the background, instead
	// of repainting the whole photo for each of four integer border widths.
	const bool whole = quickSwapHomes() || (topSpritesHeld() && topPhotoCase() == 1 && hgHwStroke());
#else
	constexpr bool whole = false;
#endif
	// The box of the tile that was left is still on its way out, where nobody sees it, and what is drawn under it meanwhile
	// does not go to the screen (topBoxHolds): the card was drawn and never shown.
	if (stands) gameCaseGiveStage();
	topBoxDrop();
	if (stands) navHeldLand(homeMenuOpenPicture(), whole);
	else if (navHeldOnStage()) navHeldDrop();
	else { if (box) homeBoxStand(); return; }
	// The stage's own background is prepared some rows a call; all of it is out of sight behind the photo. Without a
	// card: until the bare top picture is in its place, behind the black.
	for (int i = 0; i < 24; ++i) {
		gameCaseTick();
		if (stands ? tex().gameCaseBackdropReady() && navHeldPainted() : !navObjectOnStage() && !tex().bgSubCommitQueued()) break;
		swiWaitForVBlank();
	}
	if (box) homeBoxStand();
}
#endif

static const std::string &coverBeside();
#ifdef HOME_GUEST
static bool blockWaits = false;   // the selected game's block was not shown: the box before it stands until its own is drawn
#endif
// The selected folder got another name: what stands on the top screen is that same folder, and stays (navFileOpsPublish).
static struct { uint32_t was = 0; std::string name; } folderRenamed;
static void navObjectAnnounce(const char *name, bool flatArtShown) {
#if QUICK_SWAP_MENU
    if (printTile()) {
        navHeldSelect(rowPrint);
        NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
        return;
    }
#endif
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
	if (gameCaseHeldWaits()) { navHeldSelect(homeMenuOpenPicture()); return; }   // Details: its picture stands while its box is looked for, decoded or drawn
	if (homeHeldTile()) {
		navHeldSelect(homeMenuOpenPicture());
		NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
		return;
	}
#endif
	if (!navLibraryEnabled() || CURPOS < 0 || CURPOS >= 40 || !name) {
		navObjectRelease();
		NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
		return;
	}
	int kind = navObjectKindFor(isDirectory[CURPOS], strcmp(name, "..") == 0, bnrRomType[CURPOS], isHomebrew[CURPOS], isTwlm[CURPOS]);
#ifdef HOME_GUEST
	// A question taken back over a program: the paused picture stays until its box is whole, as over a game.
	if (kind == NavObjectApp && !flatArtShown && gameCaseSwaps() && navHeldOnStage() && coverBeside().empty() && gameCaseDrawnWanted()) { blockWaits = true; navHeldSelect(); return; }
#endif
	// A program without art stands in a drawn box like a game's. Until that is drawn, plain paper or nothing (in Home its icon's block); a game's too.
	const bool ownFlat = kind == NavObjectApp && isHomebrew[CURPOS] && !gameCaseMadeOfBeside() && GameCaseDrawn::ready(CURPOS) && GameCaseDrawn::brings(CURPOS) & 1;   // its own front, flat, is there at once (ownFront)
	if (kind == NavObjectApp && coverBeside().empty() && (gameCaseBare() || gameCaseDrawnReady() || ownFlat || HG_GUEST_VALUE(gameCaseBoxComes(), false))) {
		navObjectRelease();
		NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
		return;
	}
#ifdef HOME_GUEST
	// After a Close or a question taken back over this tile: what stands there stays until the box is drawn, no block in between.
	const bool drawnNone = blockWaits && !gameCaseSwaps();    // it was not drawn after all: the block
	blockWaits = false;
	if (kind == NavObjectNone && !flatArtShown && gameCaseSwaps() && gameCaseDrawnAwaited()) { blockWaits = true; if (navHeldOnStage()) navHeldSelect(); else navObjectRelease(); return; }   // or the paused picture
	if (kind == NavObjectNone && !flatArtShown && drawnNone) kind = NavObjectApp;
#endif
	if (kind == NavObjectNone && !flatArtShown && gameCaseDrawnAwaited() && !gameCasePaperComes() && !HG_GUEST_VALUE(gameCaseBoxComes(), false)) kind = NavObjectApp;
	// In an empty folder the one tile is the way back. The top screen shows the folder one stands in, the same one that lies in
	// the row above, so entering and leaving keep one thing in view.
	const bool leaving = kind == NavObjectBack;
	const uint32_t id = leaving ? navObjectHereIdentity() : navObjectIdentity(name);
	if (leaving) kind = NavObjectFolder;
#ifdef HOME_GUEST
	if (kind == NavObjectNone && !flatArtShown && gameCaseSwaps() && navHeldOnStage()) { navHeldSelect(); return; }   // the picture of a taken back question, until this tile's box is whole
#endif
	if (folderRenamed.was && kind == NavObjectFolder && !leaving && folderRenamed.name == name) navObjectRenamed(folderRenamed.was, id);
	folderRenamed.was = 0;
	navObjectSelect(kind, id, CURPOS, customIcon[CURPOS] > 0, flatArtShown);
	// The generation navObjectSelect() just assigned (or kept) for this exact
	// id - queried fresh every call rather than tracked locally, so a
	// generation bump on retarget or revisit is always the real one, never a
	// stale local counter of our own.
	if (leaving) NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
	else navObjectFolderContentsAnnounce(kind, id, navObjectGenerationFor(id), name);
}

// What the top screen shows while a drop into a tile is being made (the carry
// dwell, navFolderOrder.h CarryDwell): from the step the landing starts until
// the card's result is published, the result - the folder the entry goes into,
// or the folder being made of the two games - never the carried entry's case or
// object (rig, v59e41: the carried case stood there for the ~40 frames of
// "Making the change..."). Browse's own announcement stands down while an
// operation runs (updateBoxArt is not reached), and a case still leaving the
// stage releases whatever object it finds wanted (gameCase.cpp), so this is
// offered again every pass until navFileOpsPublish() hands the top screen back.
static struct {
	bool on = false;
	bool made = false;        // a folder being made: not on the card yet
	std::string name;         // the folder (the operation's own name for it)
	int slot = -1;            // its tile: the page without the carried entry
	uint32_t cards = 0;       // the generation the made folder's two cards went to
} carryResult;
static void carryResultService() {
	if (!carryResult.on) return;
	if (!carryResult.made) { navObjectAnnounce(carryResult.name.c_str(), false); return; }
	const uint32_t id = navObjectIdentity(carryResult.name.c_str());
	navObjectSelect(NavObjectFolder, id, carryResult.slot, false, false);
	const uint32_t generation = navObjectGenerationFor(id);
	if (!generation || generation == carryResult.cards) return;
	// Its two games' own icons, in the order the card will list them (the
	// operation moves the target in first); the card's read replaces them at
	// the publish. A file that is not a DS game gets the plain glyph, as there.
	NavFolderContents::Sample *s = new (std::nothrow) NavFolderContents::Sample();
	if (!s) return;
	for (const int from : {carryResult.slot, 40}) {
		NavFolderContents::Child &c = s->children[s->count++];
		c.kind = NavFolderContents::Kind::File;
		c.hasIcon = bnrRomType[from] == 0;
		if (c.hasIcon) {
			memcpy(c.icon, bnriconTile[from].icon, sizeof c.icon);
			memcpy(c.palette, bnriconTile[from].palette, sizeof c.palette);
		}
	}
	s->ready = true;
	navObjectAttachChildren(ms().secondaryDevice, id, generation, *s);
	delete s;
	carryResult.cards = generation;
}

// ---- The selected entry's cover, brought in without stopping the menu ------
//
// Until the third kit updateBoxArt() read and decoded the cover in one call, on
// the first pass after every step: 15 to 17 frames on a console in which no step
// was taken and no held key repeated (console, second kit: "it just slowly goes
// through them", "sometimes it skips by 2"). The regular menu never met it on a
// card whose games have previews: there the top screen is the preview's, which
// waits for the selection to rest and loads in pieces.
//
// Now: nothing starts until the selection has rested (coverRested); the file is
// read a piece a pass and decoded on a thread that runs while the menu waits for
// the next frame (coverLoad.h); a step drops whatever is in flight (coverStepped).
// Every caller of updateBoxArt() calls it once a pass of its own loop, so the
// cover arrives in a dialog as it does in Browse.
static u32 coverStepVb = 0;
static bool coverSteppedOnce = false;
static struct {
	bool on = false;
	bool generic = false;   // the last name there is to try
	bool byKey = false;     // the one tried goes by the game's ID, not by the file's name
	int listing = -1;
	std::string name;
} coverJob;
#ifdef HOME_GUEST
// One cover transaction for the whole load (gameCase.h): the case borrows
// nothing for its own artwork while a cover's file and picture are in memory.
static GameCaseCoverScope *coverJobScope = nullptr;
#endif

void coverJobDrop() {
	if (!coverJob.on) return;
	coverLoadCancel();
	coverJob.on = false;
#ifdef HOME_GUEST
	delete coverJobScope;
	coverJobScope = nullptr;
#endif
}

static void coverStepped() {
#ifdef HOME_GUEST
	blockWaits = false;
#endif
	coverStepVb = vblankCount;
	coverSteppedOnce = true;
	coverJobDrop();
}

// 150 ms after the last step (the preview's own wait), with no direction held
// and no press waiting. Before the first step there is nothing to wait for: the
// cover of the entry a folder opens on starts at once.
// Held, the next step is due: a step that took longer than those 9 was asked the long question on top.
bool navRowMoves() { return coverSteppedOnce && vblankCount - coverStepVb < (navInputRuns() ? 24 : 9); }
// A step was made and its key is still down: the row may be about to run.
bool navRowMayRun() { return coverSteppedOnce && vblankCount - coverStepVb < 30 && (keysHeld() & (KEY_LEFT | KEY_RIGHT)); }
// Another key ends it at once: a case that came in under a guess is told its name now.
static void navRowEnds() {
	if (!navRowMoves()) return;
	coverSteppedOnce = false; gameCaseTakesCover();
}
static bool coverRested() {
#ifndef HOME_GUEST
	if (ThemeTextures::bgHeld()) return true;   // a new theme: all of the page comes at once, a press waits for that
#endif
	if (navInputPending() || (keysHeld() & (KEY_LEFT | KEY_RIGHT))) return false;
	return !coverSteppedOnce || vblankCount - coverStepVb >= 9 || navObjectFolderBrings();   // (into a folder: nobody runs on, and it is to come while the cartridges land)
}

static bool coverJobGenericAllowed(const NavObjectBoxArtPlan &plan) {
	// This IS the generic/TID-keyed path navObjectBoxArtPlan gates - a
	// homebrew/TWLM application otherwise shares bnrRomType==0 with a real game
	// and would receive the same stock cover, unrelated to its own explicit art.
	return plan.tryGenericFallback && !isDirectory[CURPOS] && (bnrRomType[CURPOS] == 0);
}

// The cover lying beside the selected game (navBeside.h), or empty. The card is asked once per selection, and only
// where the folder's listing came across one (or, in Recent, could not say).
static const std::string &coverBeside() {
	static std::string path, of;
	static int listing = -1;
	const int now = CURPOS + PAGENUM * 40;
	if (boxArtFilename && (listing != now || of != boxArtFilename)) {
		listing = now; of = boxArtFilename;
		path = navSlotBeside(CURPOS, NavBeside::Cover);
		if (path.size() >= sizeof(boxArtPath) || (!path.empty() && access(path.c_str(), F_OK) != 0)) path.clear();
	}
	static const std::string none;
	return gameCaseMadeOfBeside() ? none : path;   // homebrew's becomes the front of its case, not a flat picture (ownBox.h)
}
// gameCase.cpp asks before its art was looked for: a program with a picture beside it has no drawn card.
bool navCoverBeside() { return !coverBeside().empty(); }

static void coverJobOpen(bool generic, bool byKey) {
	coverJob.generic = generic; coverJob.byKey = byKey;
	if (!generic && !coverBeside().empty()) { coverJob.byKey = false; strcpy(boxArtPath, coverBeside().c_str()); }
	else NavGameIdentity::keptPath(boxArtPath, sizeof(boxArtPath), sys().isRunFromSD() ? "sd" : "fat", "boxart", byKey ? navGameKey(CURPOS, Kept::Cover) : boxArtFilename, ".png");
	const bool inMem = HG_GUEST_VALUE(dsiFeatures() && ms().showBoxArt == 2, false);   // Home has no store of covers (videoSetup)
	if (inMem) coverLoadStart(tex().boxArtInMem(CURPOS) ? boxArtPath : nullptr, tex().boxArtInMem(CURPOS), 0xB000);
	else coverLoadStart(boxArtPath, nullptr, 0);
}

// What the selected case's cover pictures go by: the game's key, or its box's for a program that brings its own.
// Whose manual it is: the one that is kept for this game, or the program's own.
std::string navManualKey() { const char *const key = navGameKey(CURPOS, Kept::Inside); return *key ? key : GameCaseDrawn::keyFor(CURPOS); }
// The other artwork was chosen: its box comes the way a box always comes.
void navArtworkFollow() { if (NavArtwork::changed()) { coverJobDrop(); boxArtLoaded = false; } }
std::string navCoverKey() { const char *const key = navGameKey(CURPOS, Kept::Case); return *key ? key : GameCaseDrawn::keyFor(CURPOS); }
// Details asks once, before it first draws its controls: is there a cover to make a case of? `drawn`: none, but a drawn box.
bool navCoverOnCard(bool &drawn) {
	drawn = false;
	if (!boxArtFilename) return false;
	char path[sizeof(boxArtPath)];
	if (!coverBeside().empty()) return gameCaseTakesCover();
	if (!gameCaseTakesCover()) { const bool box = gameCaseDrawnReady(); drawn = box && !GameCaseDrawn::brings(CURPOS); return box; }   // (a program's own cover is no drawn one)
	// The cases' folder first: most games have theirs there, and the covers' is several times as long (three refreshes, twice, before the page).
	if (gameCaseFileWhole(navGameKey(CURPOS, Kept::Case))) return true;
	for (const char *name : {boxArtFilename, navGameKey(CURPOS, Kept::Cover)}) {
		NavGameIdentity::keptPath(path, sizeof(path), sys().isRunFromSD() ? "sd" : "fat", "boxart", name, ".png");
		if (access(path, F_OK) == 0) return true;
	}
	return drawn = gameCaseDrawnReady();
}

bool navFlatCoverComes() { return coverJob.on; }
std::string navFlatCover(int slot, int n) {
	if (n == 0) return navSlotBeside(slot, NavBeside::Cover);
	const std::string name = n == 1 ? navSlotFile(slot) : n == 2 ? navGameKey(slot, Kept::Cover) : "";
	return name.empty() ? name : std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/boxart/" + name + ".png";
}

// The n-th place where a row's program could have art of its own: one question to the card (GameCaseDrawn::service).
static GameCaseDrawn::Look drawnAheadLook(int slot, int n) {
	using GameCaseDrawn::Look;
	const auto there = [](const std::string &path) { return !path.empty() && access(path.c_str(), F_OK) == 0 ? Look::Art : Look::Nothing; };
	const auto kept = [&](bool running, const char *set, const std::string &name, const char *end) {
		if (name.empty()) return Look::Nothing;
		char path[256]; NavGameIdentity::keptPath(path, sizeof(path), (running ? sys().isRunFromSD() : !ms().secondaryDevice) ? "sd" : "fat", set, name.c_str(), end);
		return there(path);
	};
	if (n == 0) return isHomebrew[slot] ? Look::Nothing : there(navSlotBeside(slot, NavBeside::Cover));   // (homebrew's is what its box is made of)
	if (navObjectOwnsBrowsingRow(false, false, bnrRomType[slot], isHomebrew[slot], isTwlm[slot])) return Look::NoMore;
	switch (n) {
	case 1: return kept(true, "boxart", navSlotFile(slot), ".png");
	case 2: return kept(true, "boxart", navGameKey(slot, Kept::Cover), ".png");
	case 3: return kept(false, "caseart", navGameKey(slot, Kept::Case), ".bin");
	default: return Look::NoMore;
	}
}

static void coverJobFinish(bool drawn) {
	// Flat art drawn for this entry (a user folder PNG, for example) owns the
	// stage: re-announce so the object stands down.
	if (drawn) { if (tex().flatArtWritten()) navObjectAnnounce(boxArtFilename, true); else navObjectRelease(); }
	if (!drawn) {
		if (gameCaseFromFile() || gameCaseDrawn()) {
#ifdef HOME_GUEST
			if (!gameCaseSwaps())
#endif
			navObjectRelease();
		}
		else if (gameCaseDrawnAwaited() || HG_GUEST_VALUE(isHomebrew[CURPOS], false)) navObjectAnnounce(boxArtFilename, false);   // (no box after all: its icon's block)
		if (ms().theme == TWLSettings::ETheme3DS && !rocketVideo_playVideo) {
			rocketVideo_playVideo = true;
		}
	}
	boxArtLoaded = true;
	coverJob.on = false;
#ifdef HOME_GUEST
	delete coverJobScope;
	coverJobScope = nullptr;
#endif
}

// With flat covers: the front a program brings for its box (ownBox.h) is its cover. Busy: its block stands until then. A picture beside it comes before this one (coverBeside).
static CoverLoad ownFront(CoverPixels &image) {
	using GameCaseDrawn::Draw;
	if (!isHomebrew[CURPOS] || gameCaseMadeOfBeside() || isDirectory[CURPOS]) return CoverLoad::Failed;
	if (navInputPending() || navCardBudgetTaken()) return CoverLoad::Busy;
	navTakeCardBudget();
	const Draw now = GameCaseDrawn::flat(CURPOS, 8000, nullptr);
	if (now != Draw::There) return now == Draw::On ? CoverLoad::Busy : CoverLoad::Failed;
	if (gameCaseLeaving() || navObjectLeaving()) return CoverLoad::Busy;
	image.bytes = GameCaseDrawn::FlatWidth * GameCaseDrawn::FlatHeight * 4;
	image.at.reset(static_cast<unsigned char *>(malloc(image.bytes)));
	return image.at && GameCaseDrawn::flat(CURPOS, 0, image.data()) == Draw::There ? CoverLoad::Ready : CoverLoad::Failed;
}

static void coverJobStep(const NavObjectBoxArtPlan &plan) {
	const int listing = CURPOS + PAGENUM * 40;
	if (coverJob.on && (coverJob.listing != listing || coverJob.name != boxArtFilename)) coverJobDrop();
	if (!coverJob.on) {
		// clearBoxArt() redraws the plain theme background over the shared arena
		// pixel-for-pixel, independently of the object scene's own lastRect/
		// lastPaintValid dirty-rect tracking, so it is only for a real box-art
		// draw attempt; a row the object owns has nothing drawn for it below.
		// Not over the game case while it is on the stage or leaving it: the
		// stage is its composite's (gameCaseOnStage).
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
		const bool heldWaits = gameCaseHeldWaits();
#else
		constexpr bool heldWaits = false;
#endif
		// Nor over a folder that has just been opened and is going: it gives the theme its screen back itself (it was wiped, and
		// its next picture put it back: gone for seven frames and there again).
		if (gameCaseHasStage() || heldWaits || navObjectOnStage()) {
		} else if (ms().theme != TWLSettings::ETheme3DS && (plan.tryExplicit || plan.tryGenericFallback)) {
			clearBoxArt();
		} else if (ms().theme != TWLSettings::ETheme3DS) {
			extern uint boxArtWidth, boxArtHeight;
			boxArtWidth = boxArtHeight = 0;
		}
		// plan.tryExplicit is false for a row the object owns - a same-named PNG
		// existing on disk is not proof the user asked for it to replace the
		// object (native rejection: hiya.dsi.png was a generic stock cover, not
		// an intentional choice).
		const bool generic = !plan.tryExplicit;
		if (generic && !coverJobGenericAllowed(plan)) {
			CoverPixels image;
			const CoverLoad own = ownFront(image);
			if (own == CoverLoad::Busy) return;
			bool drawn = false;
			if (own == CoverLoad::Ready) {
				const bool wasDeferred = tex().bgSubDeferred();
				if (!wasDeferred) tex().deferBgSub(true);
				if (ms().theme != TWLSettings::ETheme3DS) clearBoxArt();
				drawn = tex().drawBoxArtImage(image, GameCaseDrawn::FlatWidth, GameCaseDrawn::FlatHeight, -1);
				if (!wasDeferred) tex().deferBgSub(false);
			}
#ifdef HOME_GUEST
			if (isHomebrew[CURPOS] && !gameCaseMadeOfBeside()) GameCaseDrawn::forget();   // its flat front was made out of it: the menu keeps the box on the card, Home needs the room. (With cases it is still being made.)
#endif
			coverJobFinish(drawn); return;
		}
		coverJob.on = true;
		coverJob.listing = listing;
		coverJob.name = boxArtFilename;
#ifdef HOME_GUEST
		if (!coverJobScope) coverJobScope = new (std::nothrow) GameCaseCoverScope();
#endif
		coverJobOpen(generic, generic || (coverJobGenericAllowed(plan) && coverEnglishFirst(CURPOS)));
	}
	bool drawn = false;
	switch (coverLoadStep()) {
	case CoverLoad::Busy:
		return;
	case CoverLoad::Ready: {
		// A cover that goes flat onto the screen waits for a case still leaving.
		const bool flat = !gameCaseTakesCover();
		if (flat && (gameCaseLeaving() || navObjectLeaving())) return;
		CoverPixels image;
		unsigned width = 0, height = 0;
		navSpanBegin(NavSpanArtDecode);   // counted where a decoded picture arrives
		const bool taken = coverLoadTake(image, width, height);
		navSpanEnd(NavSpanArtDecode);
		if (taken) {
			// One commit for whatever the draw writes, issued from the VBlank IRQ.
			const bool wasDeferred = tex().bgSubDeferred();
			if (!wasDeferred) tex().deferBgSub(true);
			if (flat && ms().theme != TWLSettings::ETheme3DS) clearBoxArt();   // what a case that has left, or an older cover, put there
			navSpanBegin(NavSpanArtLookup);
			drawn = tex().drawBoxArtImage(image, width, height, plan.tryGenericFallback && !coverEnglishFirst(CURPOS) ? listing : -1);
			navSpanEnd(NavSpanArtLookup);
			if (!wasDeferred) tex().deferBgSub(false);
		}
		break;
	}
	default:
		break;
	}
	// No catalogue gate on the stock cover: the first path "did not draw" is the
	// whole test (a miss, an oversized PNG, one that would not decode).
	if (!drawn && !coverJob.generic && coverJobGenericAllowed(plan)) { coverJobOpen(true, !coverJob.byKey); return; }
	coverJobFinish(drawn);
}


void updateBoxArt(void) {
#if QUICK_SWAP_MENU
    if (printTile()) { showSTARTborder = true; navHeldSelect(rowPrint); coverJobDrop(); return; }
#endif
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
	if (homeHeldTile()) { showSTARTborder = true; navHeldSelect(homeMenuOpenPicture()); coverJobDrop(); return; }   // its card, no case and no cover
#endif
#ifdef HG_PAINTED   // the painted Home shows the held game's own picture for it; a hardware visit has none, so its box art
	if (homeMenuPausedSelection() && !gameCaseInDetails() &&
        ((hgBoot()->displayFlags & HGA_DISP_ENGINE_A_TOP) || hgOtherReady())) return;
#endif
	if (!boxArtFound) return;
	showSTARTborder = true;
#ifdef HOME_GUEST
	if (blockWaits && !gameCaseSwaps()) { if (gameCaseWanted()) blockWaits = false; else navObjectAnnounce(boxArtFilename, false); }   // the wait is over, and no box came
#endif
	if (ms().theme == TWLSettings::EThemeHBL || ms().macroMode || !ms().showBoxArt || boxArtLoaded) { coverJobDrop(); return; }
	// Announce first. With previews usable, gamePreviewSuppressCover() is true
	// for folders too (native rejection of 6ba3d5b2: empty top screen), and
	// the old announcement sat below that return.
	navObjectAnnounce(boxArtFilename, false);
	if (gamePreviewSuppressCover() || gamePreviewOwnsTopScreen()) { coverJobDrop(); return; }
	// The real decision for this row (navObjectScene.h, shared with
	// moveCursor() below and with gameCase.cpp's gameCaseBrowsingEligible).
	// Neither the generic/TID-keyed paths (the ring/catalogue check right
	// below, the TID-named stock-cover fallback further down, and the 3D
	// case they can feed through gameCaseFront()) NOR the entry's own
	// same-named PNG lookup may draw anything for a row the object owns -
	// two native rejections found the two halves of this in turn: hiya.dsi
	// (a homebrew utility) was first overtaken by a generic 3D case fallback
	// (frames 306-314) because gameCaseFront()'s own admission never knew
	// about App/Folder/Back kinds; once that was fixed, the SAME object was
	// still silently replaced later (frames 456-480) by its own same-named
	// PNG - a generic stock DSiWare cover incidental to the row, not
	// evidence the user chose that presentation over the object. A matching
	// filename is not proof of an intentionally selected presentation, so it
	// no longer gets to override an owned row's presentation either - see
	// navObjectBoxArtPlan's own comment.
	NavObjectBoxArtPlan plan = navObjectBoxArtPlan(isDirectory[CURPOS], strcmp(boxArtFilename, "..") == 0, bnrRomType[CURPOS], isHomebrew[CURPOS], isTwlm[CURPOS]);

	// The cover waits until the selection has rested, as the preview's picture
	// does, and never starts under a held direction or a press still queued: a
	// held key and quick presses then run at the pace of a menu whose top screen
	// is the preview's (coverRested above). A load already under way goes on: a
	// step is what drops it (coverStepped), not a key held at the row's end.
	if (!coverJob.on && !coverRested()) return;
	// Nor before the box that comes with the step is on its way: to look for a cover takes several pictures of the card, and the box
	// stood outside for as long. (Not for good: whatever keeps the box away does not keep the cover.)
	if (!coverJob.on && gameCaseComesWithStep() && vblankCount - coverStepVb < 40) return;
	// Nor a step of it while Home's case slides in: a look for a file that is not there reads a whole folder, and the case stood still half-way.
	if (gameCaseSlidesIn()) return;

	// A cover put beside a program is the user's or its maker's word, unlike a
	// stock picture that happens to share its name: it is drawn for any row.
	const bool beside = !coverBeside().empty();
	if (beside) plan.tryExplicit = true;
	// The box has this game's cover already (rowCovers.h), and reads the rest itself.
	if (!beside && gameCaseHasRowCover()) { boxArtLoaded = true; coverJobDrop(); return; }
#ifndef HOME_GUEST
	if (!beside && gameCaseFirst() && !coverJob.on && plan.tryGenericFallback && gameCaseFirstFromFile()) { navObjectRelease(); return; }
#endif

	// The resident record, if the ring has it (a record of the pool file, or a
	// cover decoded here earlier and kept: navRingArtKeep).
	// false: this is the ring arriving, not the press. See navSwapTopScreen().
	// The ring's record now covers the stage: the object leaves instantly (flat art wins).
	if ((navObjectLeaving() || gameCaseLeaving()) && !gameCaseTakesCover()) return;   // a flat picture waits until the folder that was opened has gone, or the box of the game that was closed: their last pictures would lie over it
	const bool ring = plan.tryGenericFallback && !beside && !coverEnglishFirst(CURPOS);
	if (ring && navSwapTopScreen(CURPOS + PAGENUM * 40, false)) { coverJobDrop(); if (tex().flatArtWritten()) navObjectAnnounce(boxArtFilename, true); else navObjectRelease(); boxArtLoaded = true; return; }

	if (ring && navRingArtPending(CURPOS + PAGENUM * 40)) return;

	coverJobStep(plan);
}
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
static void homeBoxStand() {
	const bool unseen = hgHwPreparing();            // at the game's start: whole, whatever it takes. Else the page does not wait for it
	coverStepVb = vblankCount - 64;                 // no step to wait out: this is where the visit comes up
	static std::string standing;                    // the row was put on this tile, and the browse loop has not named it yet: not the cover of the tile that was left
	standing = navSlotFile(CURPOS);
	if (!standing.empty()) { boxArtFilename = standing.c_str(); boxArtFound = true; }
	if (!gameCaseEntered()) {                       // a visit with a picture put it away, whatever boxArtLoaded still says
		boxArtLoaded = gameCaseRecall(navGameKey(CURPOS, Kept::Case));
		if (unseen && !boxArtLoaded && boxArtFound && gameCaseFromFileNow()) navObjectRelease();
	}
	gameCaseUnseen(unseen); coverLoadAtOnce(unseen);
	for (int i = 0; i < (unseen ? 90 : 4) && !gameCaseEntered(); ++i) {
		// A cover of the catalogue comes through the ring, which the browse loop serves; that does not run yet (as in Details).
		if (!boxArtLoaded && !gameCaseUsedCard()) { navRingNewIteration(1); navRingService(); }
		updateBoxArt();
		gameCaseTick();
		if (unseen && gameCaseDrawnAwaited() && tex().gameCaseBackdropReady()) break;    // it has to be drawn first: the visit does that. The stage's background is there for it
		// Its artwork and its backdrop come in steps, one a frame, for a page that is seen. Unseen: four a frame.
		if (unseen && (i & 3) != 3) ++vblankCount;
		else swiWaitForVBlank();
	}
	gameCaseUnseen(false); coverLoadAtOnce(false);
	if (!gameCaseEntered()) return;
	gameCaseEnterAgain();                           // the last visit left it turned anywhere
	gameCaseTick();
	for (int i = 0; i < 4 && tex().bgSubCommitQueued(); ++i) swiWaitForVBlank();
}
#endif


// The key hint under a warning shown before a launch. In all four of them B
// goes back without launching and A goes on, but the stock hint read
// "B/A OK". Built from words the menu already has in every language: "B Back",
// "A OK", and the "X Don't show again" that ends the stock hint (taken from
// its X mark on; the whole stock hint if a language puts X elsewhere).
static std::string navLaunchWarningHint() {
	static const std::string xMark = "\xEE\x80\x82";   // U+E002, the X button
	const std::string &stock = STR_B_A_OK_X_DONT_SHOW;
	const size_t x = stock.find(xMark);
	if (x == std::string::npos || x == 0 || stock.find("\xEE\x80", x + xMark.size()) != std::string::npos) return stock;
	return STR_B_BACK + "  " + STR_A_OK + "  " + stock.substr(x);
}

// One of the menu's own programs (Settings, the manual, the classic menu, the
// game card's starter) could not be started. The menu has already faded out,
// stopped its music and saved; it says so on its own sheet and restarts on A.
// (Before lane L: "Start failed. Error 1" in bare text and a halt.)
[[noreturn]] static void navStartFailed(const char *what, int err);
#ifndef HOME_GUEST
[[noreturn]] static void navNoSwitch(bool old);
#endif

// A card that needs a check stays as it is: no other program that writes to it is opened. Said, and the menu goes on.
static bool navCardLooksOnly();

void launchDsClassicMenu(void) {
	if (navCardLooksOnly()) return;
	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;

	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60; i++) {
		bgOperations(true);
	}
	snd().stopStream();
	ms().saveSettings();
	// Launch DS Classic Menu
	argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/mainmenu.srldr" : "fat:/_nds/TWiLightMenu/mainmenu.srldr"));
	int err = runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	navStartFailed("the classic menu", err);
}


// The Settings and the manual are pages: no start's sound and no wait, only a short melt to the paper they come out of.
// The page a line was chosen on ("Your DSi") stood until now, for the cover to come over it.
static void pageUnderCover() {
#ifdef WIDE_TILES
	TilePages::drop();
#endif
}
static void leaveToPage(u16 paper, bool own = false) {
	snd().playSelect();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;
	fadeSpeed = true;
	fadeType = false;
#ifndef HOME_GUEST   // Home opens neither
	if (colorTable) paper = colorTable[paper];
	u16 both[2] = {paper, paper}, ground[2] = {0, 0};
	if (!tex().ground(ground)) ground[0] = ground[1] = 0;
	const bool same = own && ground[0] & ground[1] & BIT(15);      // the page has this theme too: no other colour in between
	if (same) for (int i = 0; i < 2; i++) both[i] = ground[i] & 0x7FFF;
	if (!ms().macroMode) { if (same) homePaperMelt(both); else homePaperToPage(paper); }
	while (!screenFadedOut() && !homePaperOn()) bgOperations(true);
	pageUnderCover();
	if (homePaperTo(both)) homePaperMark(ground, themePackWord());
#endif
	snd().stopStream();
	ms().saveSettings();
#ifndef HOME_GUEST
	navLibraryLeaves();
#ifdef WIDE_TILES
	themeLookSettleNow();
	themeLookDrop();
#endif
	themePackSettleNow();
#endif
}

void launchSettings(void) {
	if (navCardLooksOnly()) return;
	leaveToPage(ms().theme == TWLSettings::EThemeSaturn ? PAGE_PAPER_SATURN : PAGE_PAPER, ms().theme == TWLSettings::EThemeDSi);
	argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/settings.srldr" : "fat:/_nds/TWiLightMenu/settings.srldr"));
	int err = NAV_TEST_FAULT == 1 ? 1 : runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	navStartFailed("Settings", err);
}

#if PORCH_UPDATES && !defined(HOME_GUEST)
// The look for a new version, behind the black pages of the shut lid. It brings the menu back by itself.
int launchUpdates(const char *how) {
	const char *args[] = {"sd:/_nds/TWiLightMenu/updates.srldr", how};
	snd().stopStream();
	navFlushSaveSettings();        // what else waits for a quiet moment: the library, the folders
#ifdef WIDE_TILES
	themeLookSettleNow();          // that program wears the theme from the card
#endif
	ms().saveSettings();
	return runNdsFile(args[0], 2, args, true, true, false, false, true, true, false, -1);
}
#ifdef WIDE_TILES
// From "Your DSi": out to black as for the lid, because that program comes out of black.
static void leaveToUpdates(bool unseen = false, const char *how = "page") {      // unseen: Home has been left for it, and its press was heard there
	extern bool fadeSleep;
	if (navCardLooksOnly()) return;
	if (!unseen) snd().playSelect();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();
#endif
	controlTopBright = true;
	fadeSleep = true; fadeType = false;
	snd().fadeOutStream();
	for (int black = 0; black < 10; black += screenFadedOut()) bgOperations(true);      // screenFadedOut() is a little before the end
	pageUnderCover();
#ifndef HOME_GUEST
	if (!how) {                                           // the other menu of this card: BOOT.NDS brings it
		extern void bootAgain(void);
		const int no = porchUpdatesOther(1);
		if (no) navNoSwitch(no == 1);
		bootAgain();
	}
	const int err = launchUpdates(how);
#else
	const int err = launchUpdates(how);
#endif
	fadeSleep = false;
	navStartFailed("the updates", err);
}
#endif
#endif

extern void writeSoftResetId(void);

// The loader's settings could not be written, and the loader would start the last game: said, and the menu starts again.
static void menuInstead() {
	startUnwrittenSheet();
	const char *menu[1] = {sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"};
	runNdsFile(menu[0], 1, menu, sys().isRunFromSD(), true, false, false, true, true, false, -1);
	stop();
}

void launchPictochat(const vector<DirEntry>& dirContents) {
	HG_GUEST_SKIP();   // Home starts neither (launchDownloadPlay): the code would only take its room
	if (navCardLooksOnly()) return;
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	const char* pictochatPath = sys().isRunFromSD() ? "sd:/_nds/pictochat.nds" : "fat:/_nds/pictochat.nds";

	if (access(pictochatPath, F_OK) != 0) {
		if (ms().theme == TWLSettings::EThemeSaturn) {
			snd().playStartup();
			fadeType = false;	   // Fade to black
			for (int i = 0; i < 25; i++) {
				bgOperations(true);
			}
			currentBg = 1;
			displayGameIcons = false;
			fadeType = true;
		} else {
			snd().playWrong();
			showdialogbox = true;
		}
		clearText();
		updateText(false);
		if (ms().theme == TWLSettings::EThemeSaturn) {
			while (!screenFadedIn()) { bgOperations(true); }
			snd().playWrong();
		} else {
			/* Entrance is awaited by the first complete text publication. */
		}
		printSmall(false, 0, 66, STR_NO_PICTOCHAT_MSG, Alignment::center, FontPalette::dialog);
		printSmall(false, 0, 160, STR_A_OK, Alignment::center, FontPalette::dialog);
		updateText(false);
		int pressed = 0;
		do {
			dialogInput.shown();
			pressed = dialogInput.take();
			bgOperations(true);
		} while (pressed != NavArb::ActDialogOk && pressed != NavArb::ActDialogCancel);
		snd().playBack();
		showdialogbox = false;
		if (ms().theme == TWLSettings::EThemeSaturn) {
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
			updateText(false);
			if (ms().theme == TWLSettings::EThemeDSi) {
				for (int i = 0; i < 25; i++) {
					bgOperations(true);
				}
			}
		}
		if (CURPOS + PAGENUM * 40 < (int)dirContents.size()) {
			titleUpdate(
				dirContents[CURPOS + PAGENUM * 40].isDirectory,
				dirContents[CURPOS + PAGENUM * 40].name,
				CURPOS
			);
		}
		updateText(false);
		return;
	}

	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;

	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60; i++) {
		bgOperations(true);
	}
	snd().stopStream();
	ms().saveSettings();
	// Launch Pictochat
	if ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice) {
		int err = runNdsFile(pictochatPath, 0, NULL, sys().isRunFromSD(), true, true, true, false, false, false, ms().gameLanguage);
		char text[32];
		snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
		fadeType = true;
		printLarge(false, 4, 4, text);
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
		std::vector<char*> argarray;
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
		runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	} else {
		char ndsToBoot[256];
		sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "sd" : "fat", ms().bootstrapFile ? "nightly" : "release");
		if (access(ndsToBoot, F_OK) != 0) {
			sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "fat" : "sd", ms().bootstrapFile ? "nightly" : "release");
		}
		writeSoftResetId();

		std::vector<char*> argarray;
		argarray.push_back(ndsToBoot);

		const char *bootstrapinipath = (sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC);
		CIniFile bootstrapini(bootstrapinipath);
		bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", pictochatPath);
		bootstrapini.SetString("NDS-BOOTSTRAP", "SAV_PATH", "");
		bootstrapini.SetInt("NDS-BOOTSTRAP", "HOMEBREW", 0);
		bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "");
		bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
		bootstrapini.SetString("NDS-BOOTSTRAP", "QUIT_PATH", mainSrldrPath(sys().isRunFromSD() && (!ms().secondaryDevice || !bs().b4dsMode)));
		bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
		bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_A", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_B", 1);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_SELECT", 2);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_START", 3);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_RIGHT", 4);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_LEFT", 5);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_UP", 6);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_DOWN", 7);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_R", 8);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_L", 9);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_X", 10);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_Y", 11);
		if (!bootstrapini.SaveIniFile(bootstrapinipath)) menuInstead();
		int err = runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), true, true, false, true, true, false, -1);
		char text[32];
		snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
		printLarge(false, 4, 4, text);
		if (err == 1) {
			printLarge(false, 4, 20, ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND);
			printSmall(false, 4, 20 + calcLargeFontHeight(ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
		} else {
			printSmall(false, 4, 20, STR_PRESS_B_RETURN);
		}
		updateText(false);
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
		argarray.clear();   // its names are not from malloc()
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
		runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	}
	stop();
}

void launchDownloadPlay(const vector<DirEntry>& dirContents) { HG_GUEST_UNREACHABLE();
	if (navCardLooksOnly()) return;
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	const char* dlplayPath = sys().isRunFromSD() ? "sd:/_nds/dlplay.nds" : "fat:/_nds/dlplay.nds";

	if ((!isDSiMode() || ms().consoleModel < 2) && access(dlplayPath, F_OK) != 0) {
		if (ms().theme == TWLSettings::EThemeSaturn) {
			snd().playStartup();
			fadeType = false;	   // Fade to black
			for (int i = 0; i < 25; i++) {
				bgOperations(true);
			}
			currentBg = 1;
			displayGameIcons = false;
			fadeType = true;
		} else {
			snd().playWrong();
			showdialogbox = true;
		}
		clearText();
		updateText(false);
		if (ms().theme == TWLSettings::EThemeSaturn) {
			while (!screenFadedIn()) { bgOperations(true); }
			snd().playWrong();
		} else {
			/* Entrance is awaited by the first complete text publication. */
		}
		printSmall(false, 0, 66, STR_NO_DLPLAY_MSG, Alignment::center, FontPalette::dialog);
		printSmall(false, 0, 160, STR_A_OK, Alignment::center, FontPalette::dialog);
		updateText(false);
		int pressed = 0;
		do {
			dialogInput.shown();
			pressed = dialogInput.take();
			bgOperations(true);
		} while (pressed != NavArb::ActDialogOk && pressed != NavArb::ActDialogCancel);
		snd().playBack();
		showdialogbox = false;
		if (ms().theme == TWLSettings::EThemeSaturn) {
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
			updateText(false);
			if (ms().theme == TWLSettings::EThemeDSi) {
				for (int i = 0; i < 25; i++) {
					bgOperations(true);
				}
			}
		}
		if (CURPOS + PAGENUM * 40 < (int)dirContents.size()) {
			titleUpdate(
				dirContents[CURPOS + PAGENUM * 40].isDirectory,
				dirContents[CURPOS + PAGENUM * 40].name,
				CURPOS
			);
		}
		updateText(false);
		return;
	}

	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;

	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60; i++) {
		bgOperations(true);
	}
	snd().stopStream();
	ms().saveSettings();
	// Launch DS Download Play
	if (isDSiMode() && (sys().arm7SCFGLocked() || (ms().consoleModel >= 2 && access(dlplayPath, F_OK) != 0))) {
		*(u32*)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag
		*(u16*)(0x02000304) = 0x1801;

		switch (ms().sysRegion) {
			case 4:
				*(u32*)(0x02000308) = 0x484E4443;
				*(u32*)(0x0200030C) = 0x00030005;
				*(u32*)(0x02000310) = 0x484E4443;
				break;
			case 5:
				*(u32*)(0x02000308) = 0x484E444B;
				*(u32*)(0x0200030C) = 0x00030005;
				*(u32*)(0x02000310) = 0x484E444B;
				break;
			default:
				*(u32*)(0x02000308) = 0x484E4441;	// "HNDA"
				*(u32*)(0x0200030C) = 0x00030005;
				*(u32*)(0x02000310) = 0x484E4441;	// "HNDA"
		}

		*(u32*)(0x02000314) = 0x00030005;
		*(u32*)(0x02000318) = 0x00000017;
		*(u32*)(0x0200031C) = 0x00000000;
		*(u16*)(0x02000306) = swiCRC16(0xFFFF, (void *)0x02000308, 0x18);

		if (ms().consoleModel < 2) {
			unlaunchSetHiyaBoot();
		}

		launchWaitForKeysUp();				// nothing held reaches the title's start
		DC_FlushAll();						// Make reboot not fail
		fifoSendValue32(FIFO_USER_02, 1); // Reboot into DSiWare title, booted via Launcher
		for (int i = 0; i < 15; i++) swiWaitForVBlank();
	} else if ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice) {
		int err = runNdsFile(dlplayPath, 0, NULL, sys().isRunFromSD(), true, true, true, false, false, false, ms().gameLanguage);
		char text[32];
		snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
		fadeType = true;
		printLarge(false, 4, 4, text);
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
		std::vector<char*> argarray;
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
		runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	} else {
		char ndsToBoot[256];
		sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "sd" : "fat", ms().bootstrapFile ? "nightly" : "release");
		if (access(ndsToBoot, F_OK) != 0) {
			sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "fat" : "sd", ms().bootstrapFile ? "nightly" : "release");
		}
		writeSoftResetId();

		std::vector<char*> argarray;
		argarray.push_back(ndsToBoot);

		const char *bootstrapinipath = (sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC);
		CIniFile bootstrapini(bootstrapinipath);
		bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", dlplayPath);
		bootstrapini.SetString("NDS-BOOTSTRAP", "SAV_PATH", "");
		bootstrapini.SetInt("NDS-BOOTSTRAP", "HOMEBREW", 0);
		bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "");
		bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
		bootstrapini.SetString("NDS-BOOTSTRAP", "QUIT_PATH", mainSrldrPath(sys().isRunFromSD() && (!ms().secondaryDevice || !bs().b4dsMode)));
		bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
		bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_A", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_B", 1);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_SELECT", 2);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_START", 3);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_RIGHT", 4);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_LEFT", 5);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_UP", 6);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_DOWN", 7);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_R", 8);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_L", 9);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_X", 10);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_Y", 11);
		if (!bootstrapini.SaveIniFile(bootstrapinipath)) menuInstead();
		int err = runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), true, true, false, true, true, false, -1);
		char text[32];
		snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
		printLarge(false, 4, 4, text);
		if (err == 1) {
			printLarge(false, 4, 20, ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND);
			printSmall(false, 4, 20 + calcLargeFontHeight(ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
		} else {
			printSmall(false, 4, 20, STR_PRESS_B_RETURN);
		}
		updateText(false);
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
		argarray.clear();   // its names are not from malloc()
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
		runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	}
	stop();
}

void launchInternetBrowser(const vector<DirEntry>& dirContents) {
	HG_GUEST_SKIP();   // Home starts neither (launchDownloadPlay): the code would only take its room
	if (navCardLooksOnly()) return;
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	if (ms().internetBrowserPath == "" || access(ms().internetBrowserPath.c_str(), F_OK) != 0) {
		if (ms().theme == TWLSettings::EThemeSaturn) {
			snd().playStartup();
			fadeType = false;	   // Fade to black
			for (int i = 0; i < 25; i++) {
				bgOperations(true);
			}
			currentBg = 1;
			displayGameIcons = false;
			fadeType = true;
		} else {
			snd().playWrong();
			showdialogbox = true;
		}
		clearText();
		updateText(false);
		if (ms().theme == TWLSettings::EThemeSaturn) {
			while (!screenFadedIn()) { bgOperations(true); }
			snd().playWrong();
		} else {
			/* Entrance is awaited by the first complete text publication. */
		}
		printSmall(false, 0, 52, dsiFeatures() ? STR_NO_INTERNET_BROWSER_MSG : STR_NO_INTERNET_BROWSER_MSG_NTR, Alignment::center, FontPalette::dialog);
		printSmall(false, 0, 160, STR_A_OK, Alignment::center, FontPalette::dialog);
		updateText(false);
		int pressed = 0;
		do {
			dialogInput.shown();
			pressed = dialogInput.take();
			bgOperations(true);
		} while (pressed != NavArb::ActDialogOk && pressed != NavArb::ActDialogCancel);
		snd().playBack();
		showdialogbox = false;
		if (ms().theme == TWLSettings::EThemeSaturn) {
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
			updateText(false);
			if (ms().theme == TWLSettings::EThemeDSi) {
				for (int i = 0; i < 25; i++) {
					bgOperations(true);
				}
			}
		}
		if (CURPOS + PAGENUM * 40 < (int)dirContents.size()) {
			titleUpdate(
				dirContents[CURPOS + PAGENUM * 40].isDirectory,
				dirContents[CURPOS + PAGENUM * 40].name,
				CURPOS
			);
		}
		updateText(false);
		return;
	}

	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;

	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60; i++) {
		bgOperations(true);
	}
	snd().stopStream();
	ms().internetBrowserLaunched = true;
	ms().saveSettings();
	// Launch Internet Browser
	if ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice && ms().internetBrowserPath[0] == 'f' && ms().internetBrowserPath[1] == 'a' && ms().internetBrowserPath[2] == 't') {
		loadGameOnFlashcard(ms().internetBrowserPath.c_str(), true);
	} else {
		sNDSHeaderExt NDSHeader;

		std::string romfolder = ms().internetBrowserPath;
		while (!romfolder.empty() && romfolder[romfolder.size()-1] != '/') {
			romfolder.resize(romfolder.size()-1);
		}
		std::string romFolderNoSlash = romfolder;
		RemoveTrailingSlashes(romFolderNoSlash);

		chdir(romFolderNoSlash.c_str());

		std::string filename = ms().internetBrowserPath;
		const size_t last_slash_idx = filename.find_last_of("/");
		if (std::string::npos != last_slash_idx) {
			filename.erase(0, last_slash_idx + 1);
		}

		FILE *f_nds_file = fopen(filename.c_str(), "rb");
		fread(&NDSHeader, 1, sizeof(NDSHeader), f_nds_file);
		fclose(f_nds_file);

		if (!dsiFeatures() && NDSHeader.unitCode == 3) {
			stop();
		}

		loadPerGameSettings(filename);

		std::string typeToReplace = filename.substr(filename.rfind('.'));

		char browserTid[5] = {0};
		tonccpy(browserTid, NDSHeader.gameCode, 4);

		std::string savename = replaceAll(filename, typeToReplace, getSavExtension());
		std::string savenamePub = replaceAll(filename, typeToReplace, getPubExtension());
		std::string savenamePrv = replaceAll(filename, typeToReplace, getPrvExtension());
		std::string savepath = romFolderNoSlash + "/saves/" + savename;
		std::string savepathPub = romFolderNoSlash + "/saves/" + savenamePub;
		std::string savepathPrv = romFolderNoSlash + "/saves/" + savenamePrv;
		if (ms().saveLocation == TWLSettings::ETWLMFolder) {
			std::string twlmSavesFolder = sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/saves" : "fat:/_nds/TWiLightMenu/saves";
			mkdir(twlmSavesFolder.c_str(), 0777);
			savepath = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, savename);
			savepathPub = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, savenamePub);
			savepathPrv = twlmSavesFolder + "/" + nameInSavesFolder(romFolderNoSlash, savenamePrv);
		} else if (ms().saveLocation == TWLSettings::EGamesFolder) {
			savepath = romFolderNoSlash + "/" + savename;
			savepathPub = romFolderNoSlash + "/" + savenamePub;
			savepathPrv = romFolderNoSlash + "/" + savenamePrv;
		} else {
			mkdir("saves", 0777);
		}

		char sfnSrl[62];
		char sfnPub[62];
		char sfnPrv[62];

		// Not started: said, and the menu starts again.
		const auto menuAgain = []() {
			const char *menu[1] = {sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"};
			runNdsFile(menu[0], 1, menu, sys().isRunFromSD(), true, false, false, true, true, false, -1);
			stop();
		};
		// A save that could not be made or read.
		const auto saved = [&menuAgain](SaveFile::Made made) {
			if (made == SaveFile::Made::Whole) return;
			saveRefusedSheet(made);
			menuAgain();
		};
		if (!optionsReadOrAccepted()) menuAgain();

		if (NDSHeader.unitCode == 3) {
			if (SaveFile::look(savepathPub.c_str()).is == SaveFile::Look::Unreadable || SaveFile::look(savepathPrv.c_str()).is == SaveFile::Look::Unreadable)
				saved(SaveFile::Made::Unreadable);
			if (SaveFile::look(savepathPub.c_str()).empty() && (NDSHeader.pubSavSize > 0)) {
				if (ms().theme == TWLSettings::EThemeHBL) {
					displayGameIcons = false;
				} else if (ms().theme != TWLSettings::EThemeSaturn) {
					while (!screenFadedOut()) {
						swiWaitForVBlank();
					}
					fadeSpeed = true; // Fast fading
					whiteScreen = true;
					tex().clearTopScreen();
				}
				clearText();
				printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), STR_CREATING_PUBLIC_SAVE, Alignment::center);
				updateText(false);
				if (ms().theme != TWLSettings::EThemeSaturn && !fadeType) {
					fadeType = true; // Fade in from white
				}
				showProgressIcon = true;
				const SaveFile::Made made = createDSiWareSave(savepathPub.c_str(), NDSHeader.pubSavSize);
				showProgressIcon = false;
				saved(made);
				clearText();
				printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 32 : 88), STR_PUBLIC_SAVE_CREATED, Alignment::center);
				updateText(false);
				for (int i = 0; i < 60; i++) {
					swiWaitForVBlank();
				}
				if (ms().theme == TWLSettings::EThemeHBL) displayGameIcons = true;
			}

			if (SaveFile::look(savepathPrv.c_str()).empty() && (NDSHeader.prvSavSize > 0)) {
				if (ms().theme == TWLSettings::EThemeHBL) {
					displayGameIcons = false;
				} else if (ms().theme != TWLSettings::EThemeSaturn) {
					while (!fadeType && !screenFadedOut()) {
						swiWaitForVBlank();
					}
					fadeSpeed = true; // Fast fading
					whiteScreen = true;
					tex().clearTopScreen();
				}
				clearText();
				printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 80 : 88), STR_CREATING_PRIVATE_SAVE, Alignment::center);
				updateText(false);
				if (ms().theme != TWLSettings::EThemeSaturn && !fadeType) {
					fadeType = true; // Fade in from white
				}
				showProgressIcon = true;
				const SaveFile::Made made = createDSiWareSave(savepathPrv.c_str(), NDSHeader.prvSavSize);
				showProgressIcon = false;
				saved(made);
				clearText();
				printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 32 : 88), STR_PRIVATE_SAVE_CREATED, Alignment::center);
				updateText(false);
				for (int i = 0; i < 60; i++) {
					swiWaitForVBlank();
				}
				if (ms().theme == TWLSettings::EThemeHBL) displayGameIcons = true;
			}

			if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL && fadeType) {
				fadeType = false; // Fade to white
			}

			fatGetAliasPath(ms().internetBrowserPath.c_str(), sfnSrl);
			fatGetAliasPath(savepathPub.c_str(), sfnPub);
			fatGetAliasPath(savepathPrv.c_str(), sfnPrv);
		} else {
			saved(createSaveFile(savepath.c_str(), false, browserTid));
		}

		char ndsToBoot[256];
		sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "sd" : "fat", ms().bootstrapFile ? "nightly" : "release");
		if (access(ndsToBoot, F_OK) != 0) {
			sprintf(ndsToBoot, "%s:/_nds/nds-bootstrap-%s.nds", sys().isRunFromSD() ? "fat" : "sd", ms().bootstrapFile ? "nightly" : "release");
		}
		writeSoftResetId();

		std::vector<char*> argarray;
		argarray.push_back(ndsToBoot);

		const char *bootstrapinipath = (sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC);
		CIniFile bootstrapini(bootstrapinipath);
		bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", ms().internetBrowserPath.c_str());
		if (NDSHeader.unitCode == 3) {
			bootstrapini.SetString("NDS-BOOTSTRAP", "APP_PATH", sfnSrl);
			bootstrapini.SetString("NDS-BOOTSTRAP", "SAV_PATH", sfnPub);
			bootstrapini.SetString("NDS-BOOTSTRAP", "PRV_PATH", sfnPrv);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 1);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", true);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", true);
		} else {
			extern bool setClockSpeed(const bool phatColors, const bool colourMemory);

			bootstrapini.SetString("NDS-BOOTSTRAP", "SAV_PATH", savepath.c_str());
			bootstrapini.SetString("NDS-BOOTSTRAP", "PRV_PATH", "");
			bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", perGameSettings_dsiMode == -1 ? DEFAULT_DSI_MODE : perGameSettings_dsiMode);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", setClockSpeed(false, sys().dsiWramAccess() && !sys().dsiWramMirrored()));
			bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", perGameSettings_boostVram == -1 ? DEFAULT_BOOST_VRAM : perGameSettings_boostVram);
		}
		bootstrapini.SetInt("NDS-BOOTSTRAP", "HOMEBREW", 0);
		bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "");
		bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
		bootstrapini.SetString("NDS-BOOTSTRAP", "QUIT_PATH", mainSrldrPath(sys().isRunFromSD() && (!ms().secondaryDevice || !bs().b4dsMode)));
		bootstrapini.SetString("NDS-BOOTSTRAP", "GUI_LANGUAGE", ms().getGuiLanguageString());
		bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_A", 0);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_B", 1);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_SELECT", 2);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_START", 3);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_RIGHT", 4);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_LEFT", 5);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_UP", 6);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_DOWN", 7);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_R", 8);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_L", 9);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_X", 10);
		bootstrapini.SetInt("NDS-BOOTSTRAP", "REMAPPED_KEY_Y", 11);
		if (!bootstrapini.SaveIniFile(bootstrapinipath)) menuInstead();

		if (ms().theme == TWLSettings::EThemeHBL) {
			fadeType = false;		  // Fade to black
		}

		while (!screenFadedOut()) { swiWaitForVBlank(); }

		int err = runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), true, true, false, true, true, false, -1);
		char text[32];
		snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
		printLarge(false, 4, 4, text);
		if (err == 1) {
			printLarge(false, 4, 20, ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND);
			printSmall(false, 4, 20 + calcLargeFontHeight(ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND), STR_PRESS_B_RETURN);
		} else {
			printSmall(false, 4, 20, STR_PRESS_B_RETURN);
		}
		updateText(false);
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
		argarray.clear();   // its names are not from malloc()
		argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
		runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	}
	stop();
}

#ifdef HOME_GUEST
// Out of Home into the whole menu, which does `what` (home_then.h). A game that waits is asked for first, and a no changes nothing.
static void homeEndDialog(const std::string &target, bool unavailable, const std::function<bool()> &leave, bool lost = false);
#ifdef WIDE_TILES
static void navTitleBack(const DirEntry &tile);
// "Your DSi" stands as it is for whoever covers the screens (TileGo::under). Nobody did, or an older question comes that knows no pages: the row again, with its title.
static void homeNotLeft() {
	if (!TilePages::isOpen()) return;
	TilePages::drop();
	const int at = CURPOS + PAGENUM * 40;
	if (homeRow && at < (int)homeRow->size()) navTitleBack((*homeRow)[at]);
}
#endif
static void homeLeaves(unsigned what) {
	if (!homeMenuStayed()) homeEndDialog("", !homeMenuSwitchAvailable(), homeMenuClose);
	if (homeMenuStayed()) homeThenAsk(what);         // does not come back when it leaves
#ifdef WIDE_TILES
	homeNotLeft();
#endif
}
// The new theme or language is on the card; Home has the pictures and the words of the old one.
static void menuAgain(const std::string &theme) {
	ms().dsi_theme = theme;
	homeLeaves(HOME_THEN_ONLY_COME);
}
#else
// The menu from the start, in another theme: for one that cannot come while it runs (themeFits() 0).
static void menuAgain(const std::string &theme) {
	if (navCardLooksOnly()) return;
	leaveToPage(PAGE_PAPER);
	ms().dsi_theme = theme;
	ms().saveSettings();
	argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/dsimenu.srldr" : "fat:/_nds/TWiLightMenu/dsimenu.srldr"));
	int err = runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	navStartFailed("The menu", err);
}
#endif

#if defined(WIDE_TILES) && !defined(HOME_GUEST)
// Another look of the menu, or one screen (pages/pageMore.cpp): it is written, and the program that has it comes.
static void menuAnother() {
	if (navCardLooksOnly()) return;
	leaveToPage(PAGE_PAPER);
	const auto look = ms().theme;
	const std::string file = std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/" + (look == TWLSettings::EThemeWood ? "akmenu" : look == TWLSettings::EThemeR4 || look == TWLSettings::EThemeGBC ? "r4menu" : "dsimenu") + ".srldr";
	const char *args[1] = {file.c_str()};
	const int err = runNdsFile(args[0], 1, args, sys().isRunFromSD(), true, false, false, true, true, false, -1);
	navStartFailed("The menu", err);
}
#endif

void launchManual(void) {
	if (navCardLooksOnly()) return;
	leaveToPage(PAGE_PAPER);
	argarray.push_back((char*)(sys().isRunFromSD() ? "sd:/_nds/TWiLightMenu/manual.srldr" : "fat:/_nds/TWiLightMenu/manual.srldr"));
	int err = runNdsFile(argarray[0], argarray.size(), (const char**)&argarray[0], sys().isRunFromSD(), true, false, false, true, true, false, -1);
	navStartFailed("the manual", err);
}

static void navSystemMenuFailed();

// The title number of the console's own menu, by its region; 0: not known. A number the console does not have ends on white
// screens for good, so it is never guessed.
static u32 systemMenuTitle() {
	if (ms().consoleModel >= 2) return 0;
	if (ms().sysRegion >= TWLSettings::ERegionJapan && ms().sysRegion <= TWLSettings::ERegionKorea) return 0x484E4100 | "JEPUCK"[ms().sysRegion];
	u32 title = 0;
	if (FILE *f = fopen("sd:/sys/HWINFO_S.dat", "rb")) {
		if (fseek(f, 0xA0, SEEK_SET) != 0 || fread(&title, 1, 4, f) != 4) title = 0;
		fclose(f);
	}
	return title >> 8 == 0x484E41 ? title : 0;
}

// SELECT's "Leave to DSi Menu" (navSelectMenuItems.h), "3DS HOME Menu" on a 3DS. In this order: the copy of the console's menu
// on the card, with Home over it; that copy without Home; the console's own. A launcher file named in Settings goes before all.
void exitToSystemMenu(void) { HG_GUEST_UNREACHABLE();
	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;
	const char *loader = nullptr;
#ifndef HOME_GUEST
	if (ms().launcherApp == -1) loader = systemMenuLoader();
	if (loader) { gameWaitPower(true); gameWaitMelt(WAIT_SYSTEM); }
#endif

	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60 && !(loader && screenFadedOut()); i++) {
		bgOperations(true);
	}
	pageUnderCover();

	snd().stopStream();

	navFlushSaveSettings();    // folder history, library, settings
	if (settingsChanged) {
		ms().saveSettings();
		settingsChanged = false;
	}
#ifndef HOME_GUEST
	if (loader) {
		systemMenuStart(loader);
		navSystemMenuFailed();   // it came back: say so, then the way below
	}
#endif
	if (!sdFound() || ms().launcherApp == -1) {
		*(u32 *)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag
		*(u16 *)(0x02000304) = 0x1801;
		*(u32 *)(0x02000310) = 0x4D454E55; // "MENU"
		*(u16 *)(0x02000306) = 0;          // no checksum: not a request the console follows
		*(u32 *)(0x02000800) = 0;          // nor an older one to Unlaunch
		if (access("sd:/hiya.dsi", F_OK) == 0 && access("sd:/title/00030017", F_OK) == 0) unlaunchSetHiyaBoot();   // hiya.dsi without its system files only shows an error
		else if (const u32 title = systemMenuTitle()) {   // the console's own, by its number
			*(u32 *)(0x02000308) = *(u32 *)(0x0200030C) = *(u32 *)(0x0200031C) = 0;
			*(u32 *)(0x02000310) = title;
			*(u32 *)(0x02000314) = 0x00030017;
			*(u32 *)(0x02000318) = 0x17;
			*(u16 *)(0x02000306) = swiCRC16(0xFFFF, (void *)0x02000308, 0x18);
		}
	} else {
		extern char launcherPath[256];
		unlaunchRomBoot(launcherPath);
	}
	launchWaitForKeysUp(); // nothing held reaches the system menu's start
	DC_FlushAll();         // the request is in memory, not only in the cache
	fifoSendValue32(FIFO_USER_02, 1); // ReturntoDSiMenu
}

#ifdef WIDE_TILES
// ---- "Your DSi" (pages/yourDsi.h): what it needs of the row and its savers
// The console's own settings, by the region's letter as its menu is found; no letter, no way there.
static void leaveToSystemSettings() { HG_GUEST_UNREACHABLE();
	const u32 menu = systemMenuTitle();
	if (!menu) return;
	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();
#endif
	controlTopBright = true;
	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60; i++) bgOperations(true);
	pageUnderCover();
	snd().stopStream();
	navFlushSaveSettings();
	*(u32 *)(0x02000300) = 0x434E4C54; // Set "CNLT" warmboot flag
	*(u16 *)(0x02000304) = 0x1801;
	*(u32 *)(0x02000308) = *(u32 *)(0x02000310) = 0x484E4200 | (menu & 0xFF);
	*(u32 *)(0x0200030C) = *(u32 *)(0x02000314) = 0x00030015;
	*(u32 *)(0x02000318) = 0x17;
	*(u32 *)(0x0200031C) = 0;
	*(u16 *)(0x02000306) = swiCRC16(0xFFFF, (void *)0x02000308, 0x18);
	*(u32 *)(0x02000800) = 0;          // no older request to Unlaunch
	if (access("sd:/hiya.dsi", F_OK) == 0 && access("sd:/title/00030017", F_OK) == 0) unlaunchSetHiyaBoot();
	launchWaitForKeysUp();
	DC_FlushAll();
	fifoSendValue32(FIFO_USER_02, 1);
}
bool YourDsi::write(bool settingsAlone) {
	filmStops();                                        // no writer works beside a clip
	navChoiceDue = false;
	if (!settingsAlone) { navLibrarySave(); navOrderKeepAsides(); }
	const bool saved = ms().saveSettings();
	if (saved) deferredSaveSettings = settingsChanged = false;
	return saved && (settingsAlone || !navLibraryPending());
}
void YourDsi::writeLater() { navDeferSaveSettings(); navChoiceDue = true; }
bool YourDsi::cardFree() { return !gamePreviewOwnsTopScreen() && !navInputPending() && !gamePreviewBusy() && !cardRunBusy(); }
void YourDsi::filmStops() { gamePreviewRelease(false); gameSfxRelease(); }     // it comes back when the row rests
NavOrder::By YourDsi::sort(int by) {
	const bool folder = !navLibraryRecent() && !navLibraryGrouping() && getcwd(path, PATH_MAX);          // "Recent" is no folder: the setting itself
	const NavOrder::Here here = folder ? navOrderHere(path) : NavOrder::Here();
	const NavOrder::By now = NavOrder::inForce(here, ms().sortMethod);
	if (!by) return now;
	const NavOrder::By next = NavOrder::step(NavOrder::offered(here), now, by);
	if (folder) navOrderChoose(path, next);
	else ms().sortMethod = (TWLSettings::TSortMethod)NavOrder::method(next, ms().sortMethod);
	return next;
}
bool YourDsi::systemSettingsThere() { return HG_GUEST_VALUE(isDSiMode(), true) && systemMenuTitle() != 0; }
#endif

// Leaving for an empty slot 1 ends on white screens for good: slot1launch waits for a card for ever.
// The lid switch (bit 0) says a card is in, not that it answers, so its header is read before anything is left.
static bool slot1Silent = false;   // asked, and nothing answered: the menu's line says so
static char slot1Code[4];          // the code of the card that answered
// While a game waits the loader has slot 1. The whole menu looks at the card.
static bool slot1Empty() { return HG_GUEST_VALUE((REG_SCFG_MC & 1) || slot1Silent, false); }
static bool slot1Answers() {
	HG_GUEST_SKIP_RETURN(false);
	if (bothSDandFlashcard() || (io_dldi_data->disc.features & FEATURE_SLOT_GBA)) return true;   // in use already
	if (REG_SCFG_MC & 1) return false;
	if (!isDSiMode() || sys().arm7SCFGLocked()) return true;   // its power is not ours to switch
	sysSetCardOwner(BUS_OWNER_ARM9);
	enableSlot1();
	alignas(4) u8 header[0x200];
	bool answered = false;
	for (int tries = 0; tries < 4 && !answered; tries++) {
		for (int i = 0; i < 5; i++) bgOperations(true);
		cardReadHeader(header);
		for (u8 b : header) if (b != header[0]) { answered = true; break; }
	}
	if (answered) memcpy(slot1Code, header + 0xC, sizeof(slot1Code));
#ifndef HOME_GUEST
	if (answered) gameWaitCard();
#endif
	disableSlot1();   // as it was: whatever starts the card powers it itself
	slot1Silent = !answered;
	return answered;
}

void switchDevice(void) {
	if (bothSDandFlashcard()) {
		(ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSwitch();
		if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
			fadeType = false; // Fade to white
			for (int i = 0; i < 25; i++) {
				bgOperations(true);
			}
			pageUnderCover();
		}
		ms().secondaryDevice = !ms().secondaryDevice;
		if (!rocketVideo_playVideo || ms().showBoxArt)
			clearBoxArt(); // Clear box art
		if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) whiteScreen = true;
		boxArtLoaded = false;
		rocketVideo_playVideo = true;
		shouldersRendered = false;
		currentBg = 0;
		showSTARTborder = false;
		stopSoundPlayed = false;
		clearText();
		updateText(false);
		ms().saveSettings();
		settingsChanged = false;
		if (ms().theme == TWLSettings::EThemeSaturn) {
			snd().playStartup();
		}
	} else {
		snd().playLaunch();
#if MENU_POWER_TAP_REPLY
		powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
		controlTopBright = true;
		const char *loader = nullptr;
#ifndef HOME_GUEST
		if (cardInited) loader = cardStartLoader();
		if (loader) { gameWaitPower(true); gameWaitMelt(WAIT_CARD); }
#endif

		if (ms().theme != TWLSettings::EThemeSaturn) {
			fadeType = false;		  // Fade to white
			snd().fadeOutStream();
			for (int i = 0; i < 60 && !(loader && screenFadedOut()); i++) {
				bgOperations(true);
			}
			pageUnderCover();
			snd().stopStream();
		}

		ms().slot1Launched = true;
		ms().saveSettings();
#ifndef HOME_GUEST
		if (loader) cardStart(loader, false);
#endif

		bool directMethod = false;
		if (io_dldi_data->disc.features & FEATURE_SLOT_GBA) {
			directMethod = true;
		} else if (ms().slot1LaunchMethod==0 || sys().arm7SCFGLocked()) {
			dsCardLaunch();
		} else if (ms().slot1LaunchMethod==2) {
			unlaunchRomBoot("cart:");
		} else {
			directMethod = true;
		}

		if (directMethod) {
			SetWidescreen(NULL);
			chdir(sys().isRunFromSD() ? "sd:/" : "fat:/");
			int err = runNdsFile("/_nds/TWiLightMenu/slot1launch.srldr", 0, NULL, sys().isRunFromSD(), true, true, false, true, true, false, -1);
			navStartFailed("the game card", err);
		}
	}
}

void launchGba(void) { HG_GUEST_UNREACHABLE();
	extern void s2RamAccessAlt(bool open);

	if (ms().theme == TWLSettings::ETheme3DS && rocketVideo_playVideo) {
		while (dmaBusy(1)); // Wait for frame to finish rendering
	}
	s2RamAccessAlt(false);
	const bool validRom = (((u8*)GBAROM)[0xB2] == 0x96);
	s2RamAccessAlt(true);

	if (!validRom) {
		snd().playWrong();
		return;
	}

	snd().playLaunch();
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();   // the menu is on its way out: no POWER-tap reply from here (HUD spec 4.6)
#endif
	controlTopBright = true;

	fadeType = false;		  // Fade to white
	snd().fadeOutStream();
	for (int i = 0; i < 60; i++) {
		bgOperations(true);
	}
	pageUnderCover();

	snd().stopStream();

	ms().slot1Launched = false;
	ms().saveSettings();

	// Switch to GBA mode
	/*if (ms().gbaBooter == TWLSettings::EGbaGbar2) {
		if (ms().secondaryDevice) {
			const char* gbar2Path = ms().gbar2DldiAccess ? "fat:/_nds/GBARunner2_arm7dldi_ds.nds" : "fat:/_nds/GBARunner2_arm9dldi_ds.nds";
			if (isDSiMode()) {
				gbar2Path = ms().consoleModel>0 ? "fat:/_nds/GBARunner2_arm7dldi_3ds.nds" : "fat:/_nds/GBARunner2_arm7dldi_dsi.nds";
			}
			if (perGameSettings_useBootstrap == -1 ? ms().useBootstrap : perGameSettings_useBootstrap) {
				int err = runNdsFile(gbar2Path, 0, NULL, sys().isRunFromSD(), true, true, false, true, false, -1);
				iprintf("Start failed. Error %i\n", err);
			} else {
				loadGameOnFlashcard(gbar2Path, false);
			}
		} else {
			std::string bootstrapPath = (ms().bootstrapFile ? "sd:/_nds/nds-bootstrap-hb-nightly.nds"
								: "sd:/_nds/nds-bootstrap-hb-release.nds");

			std::vector<char*> argarray;
			argarray.push_back(strdup(bootstrapPath.c_str()));
			argarray.at(0) = (char*)bootstrapPath.c_str();

			const char* gbar2Path = ms().consoleModel>0 ? "sd:/_nds/GBARunner2_arm7dldi_3ds.nds" : "sd:/_nds/GBARunner2_arm7dldi_dsi.nds";
			if (isDSiMode() && sys().arm7SCFGLocked()) {
				gbar2Path = ms().consoleModel>0 ? "sd:/_nds/GBARunner2_arm7dldi_nodsp_3ds.nds" : "sd:/_nds/GBARunner2_arm7dldi_nodsp_dsi.nds";
			}

			CIniFile bootstrapini(BOOTSTRAP_INI);
			bootstrapini.SetString("NDS-BOOTSTRAP", "NDS_PATH", gbar2Path);
			bootstrapini.SetString("NDS-BOOTSTRAP", "HOMEBREW_ARG", "");
			bootstrapini.SetString("NDS-BOOTSTRAP", "RAM_DRIVE_PATH", "");
			bootstrapini.SetInt("NDS-BOOTSTRAP", "LANGUAGE", ms().gameLanguage);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "DSI_MODE", 0);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_CPU", 1);
			bootstrapini.SetInt("NDS-BOOTSTRAP", "BOOST_VRAM", 0);
			bootstrapini.SaveIniFile(BOOTSTRAP_INI);
			if (!isDSiMode() && !ms().secondaryDevice) {
				extern void ntrStartSdGame();
				ntrStartSdGame();
			}
			int err = runNdsFile(argarray[0], argarray.size(), (const char **)&argarray[0], sys().isRunFromSD(), false, true, false, true, true, -1);
			char text[32];
			snprintf(text, sizeof(text), STR_START_FAILED_ERROR.c_str(), err);
			fadeType = true;
			printLarge(false, 4, 4, text);
			if (err == 1) {
				printLarge(false, 4, 20, ms().bootstrapFile ? STR_BOOTSTRAP_NIGHTLY_NOT_FOUND : STR_BOOTSTRAP_RELEASE_NOT_FOUND);
			}
			updateText(false);
			stop();
		}
	} else {*/
		s2RamAccessAlt(false);
		gbaSwitch();
	//}
}

void mdRomTooBig(void) {
	if (PAGE_SHOW(pageSay(Say::TooBig), CURPOS, true) >= 0) return;
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	// int bottomBright = 0;

	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		currentBg = 1;
		displayGameIcons = false;
		fadeType = true;
	} else {
		snd().playWrong();
		showdialogbox = true;
	}
	clearText();
	updateText(false);
	if (ms().theme == TWLSettings::EThemeSaturn) {
		while (!screenFadedIn()) { bgOperations(true); }
		snd().playWrong();
	} else {
		/* Entrance is awaited by the first complete text publication. */
	}
	printSmall(false, 0, 64, STR_MD_ROM_TOO_BIG, Alignment::center, FontPalette::dialog);
	printSmall(false, 0, 160, STR_A_OK, Alignment::center, FontPalette::dialog);
	updateText(false);
	int pressed = 0;
	do {
		dialogInput.shown();
		pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);

		// Debug code for changing brightness of BG layer

		/*if (pressed == NavArb::ActDialogUp) {
			bottomBright--;
		} else if (pressed == NavArb::ActDialogDown) {
			bottomBright++;
		}
		


		if (bottomBright < 0) bottomBright = 0;
		if (bottomBright > 15) bottomBright = 15;

		switch (bottomBright) {
			case 0:
			default:
				REG_BLDY = 0;
				break;
			case 1:
				REG_BLDY = (0b0001 << 1);
				break;
			case 2:
				REG_BLDY = (0b0010 << 1);
				break;
			case 3:
				REG_BLDY = (0b0011 << 1);
				break;
			case 4:
				REG_BLDY = (0b0100 << 1);
				break;
			case 5:
				REG_BLDY = (0b0101 << 1);
				break;
			case 6:
				REG_BLDY = (0b0110 << 1);
				break;
			case 7:
				REG_BLDY = (0b0111 << 1);
				break;
			case 8:
				REG_BLDY = (0b1000 << 1);
				break;
			case 9:
				REG_BLDY = (0b1001 << 1);
				break;
			case 10:
				REG_BLDY = (0b1010 << 1);
				break;
			case 11:
				REG_BLDY = (0b1011 << 1);
				break;
			case 12:
				REG_BLDY = (0b1100 << 1);
				break;
			case 13:
				REG_BLDY = (0b1101 << 1);
				break;
			case 14:
				REG_BLDY = (0b1110 << 1);
				break;
			case 15:
				REG_BLDY = (0b1111 << 1);
				break;
		}*/
	} while (pressed != NavArb::ActDialogOk && pressed != NavArb::ActDialogCancel);
	snd().playBack();
	showdialogbox = false;
	if (ms().theme == TWLSettings::EThemeSaturn) {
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

SELDOM void ramDiskMsg(const char *filename) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	clearText();
	updateText(false);
	snd().playWrong();
	if (ms().theme != TWLSettings::EThemeSaturn) {
		dbox_showIcon = true;
		showdialogbox = true;
		/* Entrance is awaited by the first complete text publication. */
		titleUpdate(false, filename, CURPOS);
	}
	dirContName = filename;
	// Sliding sheets keep UTF-8 intact until the shared font-measured fit.
	// Preserve the old limit for the two stationary themes.
	if ((ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL)
		&& strlen(dirContName.c_str()) > 35) {
		// Truncate to 32, 32 + 3 = 35 (because we append "...").
		dirContName.resize(32, ' ');
		size_t first = dirContName.find_first_not_of(' ');
		size_t last = dirContName.find_last_not_of(' ');
		dirContName = dirContName.substr(first, (last - first + 1));
		dirContName.append("...");
	}
	printSmall(false, 16, 66, dirContName, Alignment::left, FontPalette::dialog);
	printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 24 : 112), STR_RAM_DISK_REQUIRED, Alignment::center, FontPalette::dialog);
	printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 64 : 160), STR_A_OK, Alignment::center, FontPalette::dialog);
	updateText(false);
	int pressed = 0;
	do {
		dialogInput.shown();
		pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);
	} while (pressed != NavArb::ActDialogOk && pressed != NavArb::ActDialogCancel);
	clearText();
	updateText(false);
	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playLaunch();
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}
		showdialogbox = false;
	}
}

SELDOM bool dsiBinariesMissingMsg(const char *filename) {
	if (const int said = PAGE_SHOW(pageSay(Say::DsMode), CURPOS, true); said >= 0) return said && (dsModeForced = true);
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	bool proceedToLaunch = false;

	clearText();
	updateText(false);
	snd().playWrong();
	if (ms().theme != TWLSettings::EThemeSaturn) {
		dbox_showIcon = true;
		showdialogbox = true;
		/* Entrance is awaited by the first complete text publication. */
		titleUpdate(false, filename, CURPOS);
		dirContName = filename;
		// Sliding sheets keep UTF-8 intact until the shared font-measured fit.
		// Preserve the old limit for the two stationary themes.
		if ((ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL)
			&& strlen(dirContName.c_str()) > 35) {
			// Truncate to 32, 32 + 3 = 35 (because we append "...").
			dirContName.resize(32, ' ');
			size_t first = dirContName.find_first_not_of(' ');
			size_t last = dirContName.find_last_not_of(' ');
			dirContName = dirContName.substr(first, (last - first + 1));
			dirContName.append("...");
		}
		printSmall(false, 16, 66, dirContName, Alignment::left, FontPalette::dialog);
	}
	printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 8 : 96), STR_DSIBINARIES_MISSING, Alignment::center, FontPalette::dialog);
	printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 64 : 160), STR_Y_DS_MODE_B_BACK, Alignment::center, FontPalette::dialog);
	updateText(false);
	while (1) {
		dialogInput.shown();
		int pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);
		if (pressed == NavArb::ActDialogAlt) {
			dsModeForced = true;
			proceedToLaunch = true;
			break;
		} else if (pressed == NavArb::ActDialogCancel) {
			snd().playBack();
			proceedToLaunch = false;
			break;
		}
	}
	clearText();
	updateText(false);

	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playLaunch();
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}
		showdialogbox = false;
		for (int i = 0; i < (proceedToLaunch ? 20 : 15); i++) {
			bgOperations(true);
		}
	}

	return proceedToLaunch;
}

SELDOM bool donorRomMsg(const char *filename) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	bool proceedToLaunch = false;
	clearText();
	updateText(false);
	snd().playWrong();
	if (ms().theme != TWLSettings::EThemeSaturn) {
		dbox_showIcon = true;
		showdialogbox = true;
		/* Entrance is awaited by the first complete text publication. */
		dirContName = filename;
		// Sliding sheets keep UTF-8 intact until the shared font-measured fit.
		// Preserve the old limit for the two stationary themes.
		if ((ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL)
			&& strlen(dirContName.c_str()) > 35) {
			// Truncate to 32, 32 + 3 = 35 (because we append "...").
			dirContName.resize(32, ' ');
			size_t first = dirContName.find_first_not_of(' ');
			size_t last = dirContName.find_last_not_of(' ');
			dirContName = dirContName.substr(first, (last - first + 1));
			dirContName.append("...");
		}
	}
	bool ubongo = (memcmp(gameTid[CURPOS], "KUB", 3) == 0);
	int msgPage = 0;
	bool pageLoaded = false;
	bool secondPageViewed = false;
	bool dsModeAllowed = ((requiresDonorRom[CURPOS] == 52 || requiresDonorRom[CURPOS] == 53) && !isDSiWare[CURPOS]);
	bool vramWifi = false;
	if ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice && isDSiWare[CURPOS]) {
		// Find DSiWare title which requires VRAM-WiFi donor ROM
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(compatibleGameListB4DSMEP)/sizeof(compatibleGameListB4DSMEP[0]); i++) {
			if (memcmp(gameTid[CURPOS], compatibleGameListB4DSMEP[i], (compatibleGameListB4DSMEP[i][3] != 0 ? 4 : 3)) == 0) {
				// Found match
				vramWifi = (compatibleGameListB4DSMEPID[i] == 3 || compatibleGameListB4DSMEPID[i] == 4);
				break;
			}
		}
	}

	int arrowXpos = (ms().theme == TWLSettings::ETheme3DS) ? 20 : 12;
	int arrowYpos = (ms().theme == TWLSettings::EThemeSaturn) ? 64 : 160;
	int yPos = (ms().theme == TWLSettings::EThemeSaturn) ? 8 : 96;

	int pressed = 0;
	while (1) {
		if (!pageLoaded) {
			clearText();
			if (ms().theme != TWLSettings::EThemeSaturn) {
				titleUpdate(false, filename, CURPOS);
				printSmall(false, (ms().theme == TWLSettings::ETheme3DS) ? 24 : 16, 66, dirContName.c_str(), Alignment::left, FontPalette::dialog);
			}
			if (msgPage == 1) {
				switch (requiresDonorRom[CURPOS]) {
					default:
						break;
					case 20:
						printSmall(false, 0, yPos, STR_HOW_TO_SET_DONOR_ROM_SDK20, Alignment::center, FontPalette::dialog);
						break;
					case 51:
						printSmall(false, 0, yPos, ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice && !ubongo) ? (vramWifi ? STR_HOW_TO_SET_DONOR_ROM_VRAM_WIFI_SDK5 : STR_HOW_TO_SET_DONOR_ROM_SDK5) : STR_HOW_TO_SET_DONOR_ROM_SDK5TWL, Alignment::center, FontPalette::dialog);
						break;
					case 52:
						printSmall(false, 0, yPos, STR_HOW_TO_SET_DONOR_ROM_SDK5TWLONLY, Alignment::center, FontPalette::dialog);
						break;
					case 151:
						printSmall(false, 0, yPos, STR_HOW_TO_SET_DONOR_ROM_SDK50TWL, Alignment::center, FontPalette::dialog);
						break;
					case 152:
						printSmall(false, 0, yPos, STR_HOW_TO_SET_DONOR_ROM_SDK50TWLONLY, Alignment::center, FontPalette::dialog);
						break;
				}
				printSmall(false, arrowXpos, arrowYpos, "<", Alignment::left, FontPalette::dialog);
			} else {
				switch (requiresDonorRom[CURPOS]) {
					default:
						break;
					case 20:
						printSmall(false, 0, yPos, STR_DONOR_ROM_MSG_SDK20, Alignment::center, FontPalette::dialog);
						break;
					case 51:
						printSmall(false, 0, yPos, ((!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice && !ubongo) ? STR_DONOR_ROM_MSG_SDK5 : STR_DONOR_ROM_MSG_SDK5TWL, Alignment::center, FontPalette::dialog);
						break;
					case 52:
						printSmall(false, 0, yPos, !isDSiWare[CURPOS] ? STR_DONOR_ROM_MSG_SDK5TWLONLY_DSI_MODE : STR_DONOR_ROM_MSG_SDK5TWLONLY, Alignment::center, FontPalette::dialog);
						break;
					case 151:
						printSmall(false, 0, yPos, STR_DONOR_ROM_MSG_SDK50TWL, Alignment::center, FontPalette::dialog);
						break;
					case 152:
						printSmall(false, 0, yPos, STR_DONOR_ROM_MSG_SDK50TWLONLY, Alignment::center, FontPalette::dialog);
						break;
				}
				printSmall(false, 256 - arrowXpos, arrowYpos, ">", Alignment::right, FontPalette::dialog);
			}
			if (secondPageViewed) {
				printSmall(false, 0, arrowYpos, dsModeAllowed ? STR_Y_DS_MODE_B_BACK : STR_B_BACK, Alignment::center, FontPalette::dialog);
			}
			updateText(false);
			pageLoaded = true;
		}
		dialogInput.shown();
		pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);
		if ((pressed == NavArb::ActDialogPagePrev) && msgPage != 0) {
			snd().playSelect();
			msgPage = 0;
			pageLoaded = false;
		} else if (((pressed == NavArb::ActDialogPageNext) || ((pressed == NavArb::ActDialogOk) && !secondPageViewed)) && msgPage != 1) {
			snd().playSelect();
			msgPage = 1;
			secondPageViewed = true;
			pageLoaded = false;
		} else if (secondPageViewed && dsModeAllowed && (pressed == NavArb::ActDialogAlt)) {
			dsModeForced = true;
			proceedToLaunch = true;
			pressed = 0;
			break;
		} else if (pressed == NavArb::ActDialogCancel) {
			snd().playBack();
			proceedToLaunch = false;
			pressed = 0;
			break;
		}
	}
	clearText();

	showdialogbox = false;
	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playLaunch();
		updateText(false);
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}

		clearText();
		updateText(false);
		for (int i = 0; i < (proceedToLaunch ? 20 : 15); i++) {
			bgOperations(true);
		}
	}

	return proceedToLaunch;
}

bool checkForCompatibleGame(const char *filename) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	bool proceedToLaunch = true;

	/* if (!dsiFeatures() && ms().secondaryDevice) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(incompatibleGameListB4DS)/sizeof(incompatibleGameListB4DS[0]); i++) {
			if (memcmp(gameTid[CURPOS], incompatibleGameListB4DS[i], 3) == 0) {
				// Found match
				proceedToLaunch = false;
				break;
			}
		}
	} */

	if (ms().secondaryDevice) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(incompatibleGameListFC)/sizeof(incompatibleGameListFC[0]); i++) {
			if (memcmp(gameTid[CURPOS], incompatibleGameListFC[i], 3) == 0) {
				// Found match
				proceedToLaunch = false;
				break;
			}
		}
	}

	/* if (proceedToLaunch) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(incompatibleGameList)/sizeof(incompatibleGameList[0]); i++) {
			if (memcmp(gameTid[CURPOS], incompatibleGameList[i], 3) == 0) {
				// Found match
				proceedToLaunch = false;
				break;
			}
		}
	} */

	if (proceedToLaunch) return true;	// Game is compatible

	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;	   // Fade to black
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
	if (ms().theme == TWLSettings::EThemeSaturn) {
		while (!screenFadedIn()) { bgOperations(true); }
		dbox_showIcon = true;
		snd().playWrong();
	} else {
		/* Entrance is awaited by the first complete text publication. */
	}
	titleUpdate(false, filename, CURPOS);
	printSmall(false, 0, 72, STR_GAME_INCOMPATIBLE_MSG, Alignment::center, FontPalette::dialog);
	printSmall(false, 0, 160, STR_A_IGNORE_B_DONT_LAUNCH, Alignment::center, FontPalette::dialog);
	updateText(false);
	while (1) {
		dialogInput.shown();
		int pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);
		if (pressed == NavArb::ActDialogOk) {
			proceedToLaunch = true;
			break;
		} else if (pressed == NavArb::ActDialogCancel) {
			snd().playBack();
			proceedToLaunch = false;
			break;
		}
	}
	showdialogbox = false;

	if (ms().theme == TWLSettings::EThemeSaturn) {
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		clearText();
		updateText(false);
		currentBg = 0;
		displayGameIcons = true;
		fadeType = true;
		snd().playStartup();
		if (proceedToLaunch) {
			while (!screenFadedIn()) { swiWaitForVBlank(); }
		}
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}

		clearText();
		updateText(false);
		for (int i = 0; i < (proceedToLaunch ? 20 : 15); i++) {
			bgOperations(true);
		}
	}
	dbox_showIcon = false;

	return proceedToLaunch;
}

bool gameCompatibleMemoryPit(void) {
	// TODO: If the list gets large enough, switch to bsearch().
	for (unsigned int i = 0; i < sizeof(incompatibleGameListMemoryPit)/sizeof(incompatibleGameListMemoryPit[0]); i++) {
		if (memcmp(gameTid[CURPOS], incompatibleGameListMemoryPit[i], 3) == 0) {
			// Found match
			return false;
		}
	}
	return true;
}

bool checkForGbaBiosRequirement(void) {
	extern bool gbaBiosFound[2];

	if (gbaBiosFound[ms().secondaryDevice]) {
		return false;
	}

	if (ms().gbaR3Test) {
		return true;
	}

	// TODO: If the list gets large enough, switch to bsearch().
	for (unsigned int i = 0; i < sizeof(gbaGameListBiosReqiure)/sizeof(gbaGameListBiosReqiure[0]); i++) {
		if (memcmp(gameTid[CURPOS], gbaGameListBiosReqiure[i], 3) == 0) {
			// Found match
			return true;
		}
	}

	return false;
}

bool dsiWareInDSModeMsg(std::string filename) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	if (ms().dontShowDSiWareInDSModeWarning) {
		return true;
	}

	bool proceedToLaunch = true;

	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;	   // Fade to black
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
	if (ms().theme == TWLSettings::EThemeSaturn) {
		while (!screenFadedIn()) { bgOperations(true); }
		dbox_showIcon = true;
		snd().playWrong();
	} else {
		/* Entrance is awaited by the first complete text publication. */
	}
	int msgPage = 0;
	bool pageLoaded = false;
	bool secondPageViewed = false;

	int arrowXpos = (ms().theme == TWLSettings::ETheme3DS) ? 20 : 12;
	int yPos = 102;

	while (1) {
		if (!pageLoaded) {
			clearText();
			titleUpdate(false, filename.c_str(), CURPOS);
			switch (msgPage) {
				case 0:
					printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_DSIWARE_DS_MODE_P1) - smallFontHeight()) / 2), STR_DSIWARE_DS_MODE_P1, Alignment::center, FontPalette::dialog);
					printSmall(false, 256 - arrowXpos, 160, ">", Alignment::right, FontPalette::dialog);
					break;
				case 1:
					printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_DSIWARE_DS_MODE_P2) - smallFontHeight()) / 2), STR_DSIWARE_DS_MODE_P2, Alignment::center, FontPalette::dialog);
					printSmall(false, arrowXpos, 160, "<", Alignment::left, FontPalette::dialog);
					break;
			}
			if (secondPageViewed) {
				printSmall(false, 0, 160, navLaunchWarningHint(), Alignment::center, FontPalette::dialog);
			}
			updateText(false);
			pageLoaded = true;
		}
		dialogInput.shown();
		int pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);
		if ((pressed == NavArb::ActDialogPagePrev) && msgPage != 0) {
			snd().playSelect();
			msgPage = 0;
			pageLoaded = false;
		} else if (((pressed == NavArb::ActDialogPageNext) || ((pressed == NavArb::ActDialogOk) && !secondPageViewed)) && msgPage != 1) {
			snd().playSelect();
			msgPage = 1;
			secondPageViewed = true;
			pageLoaded = false;
		} else if ((pressed == NavArb::ActDialogOk) && secondPageViewed) {
			proceedToLaunch = true;
			break;
		} else if (pressed == NavArb::ActDialogCancel) {
			snd().playBack();
			proceedToLaunch = false;
			break;
		} else if (secondPageViewed && pressed == NavArb::ActDialogDontShow) {
			ms().dontShowDSiWareInDSModeWarning = true;
			proceedToLaunch = true;
			break;
		}
	}
	showdialogbox = false;
	if (ms().theme == TWLSettings::EThemeSaturn) {
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		clearText();
		updateText(false);
		currentBg = 0;
		displayGameIcons = true;
		fadeType = true;
		snd().playStartup();
		if (proceedToLaunch) {
			while (!screenFadedIn()) { bgOperations(true); }
		}
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}

		clearText();
		updateText(false);
		for (int i = 0; i < (proceedToLaunch ? 20 : 15); i++) {
			bgOperations(true);
		}
	}
	dbox_showIcon = false;

	return proceedToLaunch;
}

static bool dsiWareRAMLimitMsgPrepped = false;
static bool dsiWareRAMLimitMsg_showMsg = false;
static bool dsiWareRAMLimitMsg_mepFound = false;
static int dsiWareRAMLimitMsg_msgId = 0;

// In Home there is no flashcard: its games are the DSi's own, and neither these lists nor their words are ever wanted (HG_GUEST_VALUE: the compiler leaves them out).
void dsiWareRAMLimitMsgPrep(void) {
	if (HG_GUEST_VALUE(false, true)) return;
	bool showMsg = false;
	bool mepFound = false;
	int msgId = 0;

	const bool b4dsDebugConsole = ((sys().isRegularDS() && sys().dsDebugRam()) || (dsiFeatures() && bs().b4dsMode == 2));

	// Find DSiWare title which requires Slot-2 RAM expansion such as the Memory Expansion Pak
	// TODO: If the list gets large enough, switch to bsearch().
	for (unsigned int i = 0; i < sizeof(compatibleGameListB4DSMEP)/sizeof(compatibleGameListB4DSMEP[0]); i++) {
		if (memcmp(gameTid[CURPOS], compatibleGameListB4DSMEP[i], (compatibleGameListB4DSMEP[i][3] != 0 ? 4 : 3)) == 0) {
			// Found match
			const bool vramWifiDonorRequired = (compatibleGameListB4DSMEPID[i] == 3 || compatibleGameListB4DSMEPID[i] == 4);
			if (vramWifiDonorRequired && !b4dsDebugConsole) {
				msgId = 12;

				const char *bootstrapinipath = sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC;
				CIniFile bootstrapini(bootstrapinipath);
				std::string donorRomPath = bootstrapini.GetString("NDS-BOOTSTRAP", "DONOR5_NDS_PATH_ALT", "");
				const bool donorRomFound = (donorRomPath != "" && access(donorRomPath.c_str(), F_OK) == 0);

				showMsg = !donorRomFound;
			}
			if (!showMsg) {
				msgId = (compatibleGameListB4DSMEPID[i] == 2) ? 11 : 10;
				if (sys().isRegularDS()) {
					/*if (*(u16*)0x020000C0 == 0x5A45) {
						showMsg = true;
					} else*/
					const bool mepRequired = ((compatibleGameListB4DSMEPID[i] == 0 && !b4dsDebugConsole)
											|| compatibleGameListB4DSMEPID[i] == 1
											|| compatibleGameListB4DSMEPID[i] == 2
											|| (compatibleGameListB4DSMEPID[i] == 4 && !b4dsDebugConsole));
					if (HG_GUEST_VALUE(mepRequired && (io_dldi_data->disc.features & FEATURE_SLOT_NDS), false)) {
						const u16 hwordBak = *(vu16*)(0x08240000);
						*(vu16*)(0x08240000) = 1; // Detect Memory Expansion Pak
						mepFound = (*(vu16*)(0x08240000) == 1);
						*(vu16*)(0x08240000) = hwordBak;
						showMsg = (!mepFound || (compatibleGameListB4DSMEPID[i] == 2 && *(u16*)0x020000C0 == 0)); // Show message if not found
					}
				} else {
					showMsg = true;
				}
			}
			break;
		}
	}
	if (!showMsg) {
		if (b4dsDebugConsole) {
			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(compatibleGameListB4DSDebugRAMLimited)/sizeof(compatibleGameListB4DSDebugRAMLimited[0]); i++) {
				if (memcmp(gameTid[CURPOS], compatibleGameListB4DSDebugRAMLimited[i], 3) == 0) {
					// Found match
					msgId = compatibleGameListB4DSDebugRAMLimitedID[i];
					showMsg = true;
					break;
				}
			}
		} else {
			// TODO: If the list gets large enough, switch to bsearch().
			for (unsigned int i = 0; i < sizeof(compatibleGameListB4DSRAMLimited)/sizeof(compatibleGameListB4DSRAMLimited[0]); i++) {
				if (memcmp(gameTid[CURPOS], compatibleGameListB4DSRAMLimited[i], 3) == 0) {
					// Found match
					msgId = compatibleGameListB4DSRAMLimitedID[i];
					if (msgId == 9 && sys().isRegularDS()) {
						if (HG_GUEST_VALUE(io_dldi_data->disc.features & FEATURE_SLOT_NDS, 0)) {
							const u16 hwordBak = *(vu16*)(0x08240000);
							*(vu16*)(0x08240000) = 1; // Detect Memory Expansion Pak
							mepFound = (*(vu16*)(0x08240000) == 1);
							*(vu16*)(0x08240000) = hwordBak;
						}
						showMsg = (!mepFound && HG_GUEST_VALUE(*(u16*)0x020000C0, 0) == 0); // Show message if not found
					} else {
						showMsg = true;
					}
					break;
				}
			}
		}
	}
	if (!showMsg) {
		// TODO: If the list gets large enough, switch to bsearch().
		for (unsigned int i = 0; i < sizeof(compatibleGameListB4DSAllRAMLimited)/sizeof(compatibleGameListB4DSAllRAMLimited[0]); i++) {
			if (memcmp(gameTid[CURPOS], compatibleGameListB4DSAllRAMLimited[i], 3) == 0) {
				// Found match
				msgId = compatibleGameListB4DSAllRAMLimitedID[i];
				showMsg = true;
				break;
			}
		}
	}

	dsiWareRAMLimitMsg_showMsg = showMsg;
	dsiWareRAMLimitMsg_mepFound = mepFound;
	dsiWareRAMLimitMsg_msgId = msgId;

	dsiWareRAMLimitMsgPrepped = true;
}

SELDOM bool dsiWareRAMLimitMsg(std::string filename) {
	if (HG_GUEST_VALUE(false, true)) return true;
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	if (!dsiWareRAMLimitMsgPrepped) {
		dsiWareRAMLimitMsgPrep();
	}

	const bool showMsg = dsiWareRAMLimitMsg_showMsg;
	const bool mepFound = dsiWareRAMLimitMsg_mepFound;
	const int msgId = dsiWareRAMLimitMsg_msgId;

	if (!showMsg || (!checkIfShowRAMLimitMsg(filename) && msgId < 10)) {
		return true;
	}

	bool proceedToLaunch = true;

	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;	   // Fade to black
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
	if (ms().theme == TWLSettings::EThemeSaturn) {
		while (!screenFadedIn()) { bgOperations(true); }
		dbox_showIcon = true;
		snd().playWrong();
	} else {
		if (msgId == 10) {
			snd().playWrong();
		}
		/* Entrance is awaited by the first complete text publication. */
	}
	titleUpdate(false, filename.c_str(), CURPOS);
	int yPos = (ms().theme == TWLSettings::EThemeSaturn ? 30 : 102);
	switch (msgId) {
		case 0:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_GAME_PART_ONLY) - smallFontHeight()) / 2), STR_RAM_LIMIT_GAME_PART_ONLY, Alignment::center, FontPalette::dialog);
			break;
		case 1:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_NO_AUDIO) - smallFontHeight()) / 2), STR_RAM_LIMIT_NO_AUDIO, Alignment::center, FontPalette::dialog);
			break;
		case 2:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_NO_MUSIC) - smallFontHeight()) / 2), STR_RAM_LIMIT_NO_MUSIC, Alignment::center, FontPalette::dialog);
			break;
		case 3:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_SPECIFIC_AREA) - smallFontHeight()) / 2), STR_RAM_LIMIT_SPECIFIC_AREA, Alignment::center, FontPalette::dialog);
			break;
		case 4:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_CERTAIN_POINT) - smallFontHeight()) / 2), STR_RAM_LIMIT_CERTAIN_POINT, Alignment::center, FontPalette::dialog);
			break;
		case 5:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_NO_FMV) - smallFontHeight()) / 2), STR_RAM_LIMIT_NO_FMV, Alignment::center, FontPalette::dialog);
			break;
		case 6:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_STATE) - smallFontHeight()) / 2), STR_RAM_LIMIT_STATE, Alignment::center, FontPalette::dialog);
			break;
		case 7:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_NO_SAVE_STATE) - smallFontHeight()) / 2), STR_RAM_LIMIT_NO_SAVE_STATE, Alignment::center, FontPalette::dialog);
			break;
		case 8:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_NO_SOUND_FX) - smallFontHeight()) / 2), STR_RAM_LIMIT_NO_SOUND_FX, Alignment::center, FontPalette::dialog);
			break;
		case 9:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_RAM_LIMIT_NO_AUDIO_MEP) - smallFontHeight()) / 2), STR_RAM_LIMIT_NO_AUDIO_MEP, Alignment::center, FontPalette::dialog);
			break;
		case 10:
			if (sys().isRegularDS()) {
				printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_INSERT_MEMORY_EXPANSION_PAK) - smallFontHeight()) / 2), STR_INSERT_MEMORY_EXPANSION_PAK, Alignment::center, FontPalette::dialog);
			} else {
				printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_MEMORY_EXPANSION_PAK_UNAVAILABLE) - smallFontHeight()) / 2), STR_MEMORY_EXPANSION_PAK_UNAVAILABLE, Alignment::center, FontPalette::dialog);
			}
			break;
		case 11:
			if (sys().isRegularDS()) {
				if (mepFound) {
					printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_INSERT_LARGER_THAN_MEP) - smallFontHeight()) / 2), STR_INSERT_LARGER_THAN_MEP, Alignment::center, FontPalette::dialog);
				} else {
					printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_INSERT_SLOT2_RAM_CART) - smallFontHeight()) / 2), STR_INSERT_SLOT2_RAM_CART, Alignment::center, FontPalette::dialog);
				}
			} else {
				printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_SLOT2_RAM_CART_UNAVAILABLE) - smallFontHeight()) / 2), STR_SLOT2_RAM_CART_UNAVAILABLE, Alignment::center, FontPalette::dialog);
			}
			break;
		case 12:
			printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_DONOR_ROM_INCOMPATIBLE_VRAM_WIFI_SDK5) - smallFontHeight()) / 2), STR_DONOR_ROM_INCOMPATIBLE_VRAM_WIFI_SDK5, Alignment::center, FontPalette::dialog);
			break;
	}
	if (msgId >= 10) {
		printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 64 : 160), STR_A_OK, Alignment::center, FontPalette::dialog);
	} else {
		printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 64 : 160), navLaunchWarningHint(), Alignment::center, FontPalette::dialog);
	}
	updateText(false);
	if (msgId >= 10) {
		while (1) {
			dialogInput.shown();
			int pressed = dialogInput.take();
			updateBoxArt();
			bgOperations(true);
			if ((pressed == NavArb::ActDialogOk) || (pressed == NavArb::ActDialogCancel)) {
				snd().playBack();
				proceedToLaunch = false;
				break;
			}
		}
	} else {
		while (1) {
			dialogInput.shown();
			int pressed = dialogInput.take();
			updateBoxArt();
			bgOperations(true);
			if (pressed == NavArb::ActDialogOk) {
				proceedToLaunch = true;
				break;
			} else if (pressed == NavArb::ActDialogCancel) {
				snd().playBack();
				proceedToLaunch = false;
				break;
			} else if (pressed == NavArb::ActDialogDontShow) {
				dontShowRAMLimitMsgAgain(filename);
				proceedToLaunch = true;
				break;
			}
		}
	}
	showdialogbox = false;
	if (ms().theme == TWLSettings::EThemeSaturn) {
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		clearText();
		updateText(false);
		currentBg = 0;
		displayGameIcons = true;
		fadeType = true;
		snd().playStartup();
		if (proceedToLaunch) {
			while (!screenFadedIn()) { bgOperations(true); }
		}
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}
		clearText();
		updateText(false);
		for (int i = 0; i < (proceedToLaunch ? 20 : 15); i++) {
			bgOperations(true);
		}
	}
	dbox_showIcon = false;

	return proceedToLaunch;
}

static bool savedDSiWareCompatibleB4DS = false;

bool dsiWareCompatibleB4DS(void) {
	if (HG_GUEST_VALUE(false, true)) return savedDSiWareCompatibleB4DS = true;
	if (memcmp(gameTid[CURPOS], "NTRJ", 4) == 0) {
		savedDSiWareCompatibleB4DS = true;
		return true; // No check necessary for NTRJ titles (They are uncommon, and "NTRJ" is not seen in retail titles)
	}

	bool res = false;

	// TODO: If the list gets large enough, switch to bsearch().
	for (unsigned int i = 0; i < sizeof(compatibleGameListB4DS)/sizeof(compatibleGameListB4DS[0]); i++) {
		if (memcmp(gameTid[CURPOS], compatibleGameListB4DS[i], (compatibleGameListB4DS[i][3] != 0 ? 4 : 3)) == 0) {
			// Found match
			res = true;
			break;
		}
	}
	if (!res && ((sys().isRegularDS() && sys().dsDebugRam()) || (dsiFeatures() && bs().b4dsMode == 2))) {
		for (unsigned int i = 0; i < sizeof(compatibleGameListB4DSDebug)/sizeof(compatibleGameListB4DSDebug[0]); i++) {
			if (memcmp(gameTid[CURPOS], compatibleGameListB4DSDebug[i], (compatibleGameListB4DSDebug[i][3] != 0 ? 4 : 3)) == 0) {
				// Found match
				res = true;
				break;
			}
		}
	}
	savedDSiWareCompatibleB4DS = res;
	return res;
}

SELDOM bool cannotLaunchMsg(const char *filename) {
#ifdef WIDE_TILES
	if (const Say why = !isValid[CURPOS] ? Say::Broken : isTwlm[CURPOS] ? Say::Running : isUnlaunch[CURPOS] ? Say::NotHere : bnrRomType[CURPOS] == 1 ? Say::GbaBios
	    : bnrRomType[CURPOS] != 0 || (isDSiMode() && isDSiWare[CURPOS] && !ms().secondaryDevice && sys().arm7SCFGLocked()) ? Say::Unlaunch : Say::Count;
	    why != Say::Count && pageShow(pageSay(why), CURPOS, true) >= 0) return false;
#endif
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	bool res = false;

	clearText();
	updateText(false);
	snd().playWrong();
	if (ms().theme != TWLSettings::EThemeSaturn) {
		dbox_showIcon = true;
		showdialogbox = true;
		/* Entrance is awaited by the first complete text publication. */
		titleUpdate(false, filename, CURPOS);
	}
	const std::string *str = nullptr;
	if (!isValid[CURPOS]) {
		str = (ms().secondaryDevice || ms().showMicroSd) ? &STR_CANNOT_LAUNCH_CORRUPT_TITLE_MICRO_SD : &STR_CANNOT_LAUNCH_CORRUPT_TITLE_SD;
	} else if (isTwlm[CURPOS]) {
		str = &STR_TWLMENU_ALREADY_RUNNING;
	} else if (isUnlaunch[CURPOS]) {
		str = &STR_CANNOT_LAUNCH_WITH_UI;
	} else if (bnrRomType[CURPOS] == 1) {
		str = &STR_GBA_BIOS_ERROR_DESC;
	} else if (bnrRomType[CURPOS] != 0) {
		str = ms().consoleModel >= 2 ? &STR_RELAUNCH_3DS_HOME : &STR_RELAUNCH_UNLAUNCH;
	} else if (isDSiMode() && isDSiWare[CURPOS] && !ms().secondaryDevice && sys().arm7SCFGLocked()) {
		str = ms().consoleModel >= 2 ? &STR_RELAUNCH_DSIWARE_3DS_HOME : &STR_RELAUNCH_DSIWARE_UNLAUNCH;
	} else /*if (isHomebrew[CURPOS] && ms().consoleModel >= 2) {
		str = &STR_CANNOT_LAUNCH_HB_ON_3DS;
	} else*/ if (sys().isRegularDS()) {
		str = &STR_FOR_USE_WITH_DSI_ONLY;
	} else {
		str = /*isDSiMode() ? &STR_CANNOT_LAUNCH_WITHOUT_SD :*/ &STR_CANNOT_LAUNCH_IN_DS_MODE;
	}
	int yPos = (ms().theme == TWLSettings::EThemeSaturn ? 30 : 102);
	printSmall(false, 0, yPos - ((calcSmallFontHeight(*str) - smallFontHeight()) / 2), *str, Alignment::center, FontPalette::dialog);

	printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 64 : 160), STR_A_OK, Alignment::center, FontPalette::dialog);
	updateText(false);
	int pressed = 0;
	while (1) {
		dialogInput.shown();
		pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);

		if (pressed == NavArb::ActDialogOk || pressed == NavArb::ActDialogCancel) {
			break;
		}
		if ((pressed == NavArb::ActDialogAlt) && bnrRomType[CURPOS] == 0 && !isDSiWare[CURPOS] && gameTid[CURPOS][0] == 'D') {
			// Hidden button to launch anyways
			res = true;
			break;
		}
	}
	clearText();
	updateText(false);
	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playLaunch();
	} else {
		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}
		showdialogbox = false;
	}

	return res;
}

#ifndef HOME_GUEST
// "Save Relocation: Game Card" is gone (a game wrote over the save on the real card in the slot). Who had chosen it and has that
// same card in the slot starts from the SD card's save now, and would take the other one for lost: said once, before the start.
static bool saveLeftOnGameCardMsg(const char *filename) {
	const bool onGameCard = perGameSettings_saveRelocation == -1 ? ms().saveRelocation == TWLSettings::ELocaOnNDSCart : perGameSettings_saveRelocation == 0;
	if (!onGameCard || ms().secondaryDevice) return true;
	memset(slot1Code, 0, sizeof(slot1Code));
	if (!slot1Answers() || memcmp(slot1Code, gameTid[CURPOS], sizeof(slot1Code)) != 0) return true;   // then its save was on the SD card already
	if (const int said = PAGE_SHOW(pageSay(Say::SavesHere), CURPOS); said >= 0) {
		if (said) { saveOnSdCardFromNowOn(filename); perGameSettings_saveRelocation = TWLSettings::ERelocOnSDCard; }
		return said;
	}

	NavDialogInput dialogInput(NavArb::CtxDialog);
	const bool saturn = ms().theme == TWLSettings::EThemeSaturn;
	clearText();
	updateText(false);
	if (!saturn) {
		dbox_showIcon = true;
		showdialogbox = true;
		titleUpdate(false, filename, CURPOS);
	}
	const int yPos = saturn ? 30 : 102;
	printSmall(false, 0, yPos - ((calcSmallFontHeight(STR_SAVE_LEFT_ON_GAME_CARD) - smallFontHeight()) / 2), STR_SAVE_LEFT_ON_GAME_CARD, Alignment::center, FontPalette::dialog);
	printSmall(false, 0, 160, STR_B_BACK + "  " + STR_A_OK, Alignment::center, FontPalette::dialog);
	updateText(false);
	unsigned action = 0;
	while (action != NavArb::ActDialogOk && action != NavArb::ActDialogCancel) {
		dialogInput.shown();
		action = dialogInput.take();
		updateBoxArt();
		bgOperations(true);
	}
	const bool start = action == NavArb::ActDialogOk;
	if (start) {
		saveOnSdCardFromNowOn(filename);
		perGameSettings_saveRelocation = TWLSettings::ERelocOnSDCard;
	} else snd().playBack();
	clearText();
	updateText(false);
	if (!saturn) {
		showdialogbox = false;
		for (int i = 0; i < (start ? 20 : 15); i++) bgOperations(true);
	}
	dbox_showIcon = false;
	return start;
}
#endif

uint32_t navArbiterBrowseConditions();
static bool navRowHasGames();
static NavSelectMenu::Console selectMenuConsole() {
	NavSelectMenu::Console console;
	console.homeGuest = HG_WRITE_VALUE(false, true);
	console.homeWrites = HG_WRITE_VALUE(HG_GUEST_VALUE(false, true), false);
#ifdef HOME_GUEST
	console.homeStayed = homeMenuStayed();
	if (!console.homeStayed) console.homeGuest = true;   // a game waits: the short list, also where Home writes
#if QUICK_SWAP && defined(HOME_GUEST)
	console.paused = quickSwapCount();
#endif
#endif
	console.kiosk = ms().kioskMode;
	console.oneScreen = ms().macroMode;
	console.dsiFeatures = HG_GUEST_VALUE(dsiFeatures(), true);
	console.bothSdAndFlashcard = HG_GUEST_VALUE(bothSDandFlashcard(), false);
	console.flashcardFound = HG_GUEST_VALUE(flashcardFound(), false);
	console.regularDs = HG_GUEST_VALUE(sys().isRegularDS(), false);
	console.slotGbaFlashcard = HG_GUEST_VALUE((io_dldi_data->disc.features & FEATURE_SLOT_GBA) != 0, false);
	console.gbar2 = ms().gbaBooter == TWLSettings::EGbaGbar2;
#if NAV_SELECT_SHEET
	console.sorts = navLibraryEnabled() && !navLibraryRecent() && !ms().kioskMode && navSelectViewEnabled();
	console.themes = HG_GUEST_VALUE(themeLineThere(), false);
#endif
	return console;
}
#if NAV_SELECT_SHEET
// What the menu's sheet says; the same words for the page drawn ahead and for the one that is up.
struct SelectMenuWords {
	std::string labels[NavSelectMenu::MaxItems], values[NavSelectMenu::MaxItems], hint, footer;
	void set(const NavSelectMenu::Console &console, const NavSelectMenu::Items &items) {
		for (int i=0;i<items.count;++i) {
			switch (items.op[i]) {
			case NavSelectMenu::Preferences: labels[i]="Preferences"; break;
			case NavSelectMenu::Back: labels[i]=STR_BACK; break;
			case NavSelectMenu::Paused: labels[i]="Paused games"; values[i]=std::to_string(console.paused); break;
			case NavSelectMenu::SystemMenu: labels[i]=ms().consoleModel<2?STR_LEAVE_TO_SYSTEM_MENU:STR_3DS_HOME_MENU; break;
			case NavSelectMenu::Settings: labels[i]=STR_TWLMENU_SETTINGS; break;
			case NavSelectMenu::Device:
				if (console.bothSdAndFlashcard) labels[i]=ms().secondaryDevice?(ms().showMicroSd?STR_SWITCH_TO_MICRO_SD:STR_SWITCH_TO_SD):STR_SWITCH_TO_SLOT_1;
				else labels[i]=slot1Empty()?STR_NO_SLOT_1:STR_LAUNCH_SLOT_1;
				break;
			case NavSelectMenu::GbaMode: labels[i]="GBA Mode"; break;
			case NavSelectMenu::Manual: labels[i]=STR_OPEN_MANUAL; break;
			case NavSelectMenu::Sort: labels[i]="Sort by"; values[i]=getcwd(path, PATH_MAX)?std::string("‹ ")+NavOrder::says(navOrderInForce(path))+" ›":""; break;
#if !HOME_GUEST
			case NavSelectMenu::Theme: labels[i]=STR_TH_THEME; values[i]=themeLineSays(); break;
#endif
			}
		}
		const bool create=(!console.homeGuest||console.homeStayed||console.homeWrites)&&navLibraryEnabled()&&!navLibraryRecent()&&!ms().kioskMode&&!navLibraryGrouping()&&NavGames::letter()<0;
		hint=create?std::string("\uE002 ")+STR_FO_NEW_FOLDER:"";
		footer=navSelectViewLifted()?"\uE07E Change    \uE001 Back":navLibraryEnabled()&&!ms().kioskMode?"\uE001 Back   \uE000 Select   \uE003 Preferences":STR_SELECT_B_BACK_A_SELECT;
#if !HOME_GUEST
		if (const std::string keys=themeLineKeys(); !keys.empty()) footer=keys;
#endif
	}
};
#ifdef NAV_AHEAD
LIST_COLD static bool selectMenuAheadNow() {
	const auto console = selectMenuConsole();
	const auto items = NavSelectMenu::items(console);
	SelectMenuWords words; words.set(console, items);
	int op[NavSelectMenu::MaxItems];
	for (int i = 0; i < NavSelectMenu::MaxItems; i++) op[i] = items.op[i];
	return navSelectViewAhead(STR_SELECT_MENU, words.hint, words.labels, words.values, op, words.footer, items.count, items.valueRow(), navRowHasGames(), items.themeRow());
}
LIST_GATE static bool selectMenuAhead() {
#ifdef COLD_TILES
	if (!coldPageIs(ColdPageList)) return false;      // asked again while the row rests
#endif
	return selectMenuAheadNow();
}
#endif
#endif
static void navPanelWithText();
// The tile's title at once, after a sheet that has just gone.
static void navTitleBack(const DirEntry &tile) {
	while (dboxInFrame) bgOperations(true);
	dbox_showIcon = dbox_selectMenu = false;
	const bool windowOpens = currentBg != 1;
	currentBg = 1;
	navEarlyDisarm();
	clearText();
	titleUpdate(tile.isDirectory, tile.name, CURPOS);
	bannerTextShown = true;
	if (windowOpens) { updateText(false, false); navPanelWithText(); }
	else updateText(false);
}
// "Sort" (navOrder.h): the next order, kept at once. The tiles go to their places in it, and the frame is on its first game: always
// there, whatever was chosen before. Whoever ends at the order he began with is back on his own game (navOrderBack).
// False: the row is another one by now and is read again on its own; it stands as it stood.
static bool navOrderRow(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, bool folders = false);
static void navOrderBack(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, const std::string &game);
// The title, and the line over it.
static const DirEntry *navOrderTile = nullptr;
static void navOrderTitle() { titleUpdate(navOrderTile->isDirectory, navOrderTile->name, CURPOS, true); }
#ifdef WIDE_TILES
// SELECT brings "Your DSi" in themes that support the page.
#if QUICK_SWAP && defined(HOME_GUEST_HW)
static void homePageMakeRoom() {
	quickSwapTrim();
	homeEndingAheadDrop();
	GameCaseDrawn::drop();
	gameCaseCoversGive();
	gamePreviewTrimIdle();
}
#endif
static bool yourDsiHere() { return navLibraryEnabled() && ms().theme == TWLSettings::EThemeDSi && !ms().kioskMode && !ms().macroMode; }
// The lines that were in today's list: there on the same consoles, and they do the same.
bool YourDsi::offers(Out line) {
	const int op = line == Menu ? NavSelectMenu::SystemMenu : line == Card ? NavSelectMenu::Device : line == Gba ? NavSelectMenu::GbaMode : line == Manual ? NavSelectMenu::Manual : NavSelectMenu::Settings;
	NavSelectMenu::Console console = selectMenuConsole();
	console.homeGuest = false;                         // also while a game waits: the way there asks for its Close (homeLeaves)
	const NavSelectMenu::Items items = NavSelectMenu::items(console);
	for (int i = 0; i < items.count; ++i) if (items.op[i] == op) return true;
	return false;
}
bool YourDsi::newFolderHere() { return navLibraryEnabled() && !navLibraryRecent() && !ms().kioskMode && !navLibraryGrouping() && NavGames::letter() < 0; }
YourDsi::Slot YourDsi::slot() {
	if (HG_GUEST_VALUE(false, true)) return Slot::In;                                   // as slot1Empty()
	static u8 was = REG_SCFG_MC;
	if (bothSDandFlashcard()) return Slot::Other;
	if (const u8 is = REG_SCFG_MC; is != was) { was = is; slot1Silent = false; }      // another card may answer
	return slot1Empty() ? Slot::None : Slot::In;
}
std::string YourDsi::slotOther() { return !ms().secondaryDevice ? STR_YD_FLASHCARD : ms().showMicroSd ? STR_YD_MICRO_SD : STR_YD_SD_CARD; }
bool YourDsi::slotAnswers() { filmStops(); return HG_GUEST_VALUE(slot1Answers(), true); }
// "New folder": it is written while the page goes back to the row, which needs nothing of the menu's thread (tilePageMenu.cpp). The row only has to show it.
static struct { const std::vector<DirEntry> *row = nullptr; bool asked = false, tried = false, done = false; } yourDsiFolder;
bool YourDsi::goes(int out) {
	switch (out) {
	case Theme: return true;
	case NewFolder: filmStops(); navFileOpsConfirmVb = vblankCount; navNewFolderRequested = true; return true;      // the row makes it, as for today's list, unless it is on the card already
	case Again: navFlushSaveSettings(); menuAgain(ms().dsi_theme); return true;
#ifndef HOME_GUEST
	case Another: menuAnother(); return true;
#endif
	case Fresh: menuAgain(ms().dsi_theme); return true;                         // its saver refuses since the reset (TWLSettings::unread)
#if QUICK_SWAP
	case PausedGames: filmStops(); quickSwapFromRow(); return true;      // the page goes, and the choice comes in its place
#endif
	case System: case Menu: case Card: case Gba: case Manual: case More: case Update: break;
#ifndef HOME_GUEST
	case Twilight: break;
#endif

#ifndef HOME_GUEST
	case Take: break;
#endif
	default: return false;
	}
#if defined(HOME_GUEST_HW) && defined(COLD_TILES)
	const bool waits = !homeMenuStayed(), over = (out == Manual || out == More) && waits;      // both come over the game that waits; the others ask for its Close
	std::optional<NavDialogInput> pad;                  // nobody's until the page has it, as out of SELECT's list: B or POWER would end Home under the page, and what is changed there would be lost
	if (waits) pad.emplace(NavArb::CtxDialog);
#endif
	filmStops();                                        // it may wait for a picture of the clip: the pad is taken before
	if (sys().cardsAreReadOnly()) TilePages::drop();    // that is said instead, on a page of its own
	if (deferredSaveSettings) navFlushSaveSettings();   // they have older ways to save
#ifdef HOME_GUEST
#if defined(HOME_GUEST_HW) && defined(COLD_TILES)
	if (over) {
		snd().playSelect();
		HomePage::dark();
		TilePages::drop();
		const int at = CURPOS + PAGENUM * 40;
		if (homeRow && at < (int)homeRow->size()) navTitleBack((*homeRow)[at]);      // the row stands behind the page, as after B
		if (homePageOpens(out == Manual ? NavSelectMenu::Manual : NavSelectMenu::Settings, false)) return true;
		HomePage::light();
	}
	pad.reset();
#endif
	homeLeaves(out == System ? HOME_THEN_SYSTEM_SETTINGS : out == Update ? HOME_THEN_UPDATES : HOME_THEN_ROW + (out == Menu ? NavSelectMenu::SystemMenu : out == Card ? NavSelectMenu::Device : out == Gba ? NavSelectMenu::GbaMode : out == Manual ? NavSelectMenu::Manual : NavSelectMenu::Settings));
	return true;
#endif
	if (out == System) leaveToSystemSettings();
	else if (out == Menu) exitToSystemMenu();
	else if (out == Card) switchDevice();
	else if (out == Gba) launchGba();
	else if (out == Manual) launchManual();
#if PORCH_UPDATES
	else if (out == Update || out == Take) leaveToUpdates(false, out == Take ? "take" : "page");
#ifndef HOME_GUEST
	else if (out == Twilight) leaveToUpdates(false, nullptr);
#endif
#endif
	else launchSettings();
	TilePages::drop();                                  // it did not go, and nothing covered the screens
	return true;
}
// The row in the order chosen there. After another theme the row waits for its new page first (themeArrives).
static struct { bool due = false; NavOrder::By stood; TWLSettings::TSortMethod method; } yourDsiOrder;
static void yourDsiSorts(SwitchState scrn, std::vector<std::vector<DirEntry>> &dirContents) {
	yourDsiOrder.due = false;
	if (navOrderRow(scrn, dirContents)) {              // the frame is on another game: its title
		if (CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()) navTitleBack(dirContents[scrn].at(CURPOS + PAGENUM * 40));
		return;
	}
	if (!getcwd(path, PATH_MAX)) return;
	navOrderChoose(path, yourDsiOrder.stood); ms().sortMethod = yourDsiOrder.method;      // it stands as it stood, and so does its order
	YourDsi::writeLater();
}
static void navFileOpsShows(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents);
#if HOME_UPDATES && defined(PORCH_ONLINE)
// "Check for updates" in Home (pages/pageYourDsi.cpp): only with the updates program on the card.
__attribute__((noinline)) static void homeUpdatesServer() {
	static bool done = false; if (done) return;
	done = true;
	YourDsi::parts.server = !access("sd:/_nds/TWiLightMenu/updates.srldr", F_OK);
}
#endif
// TilePages::out(), or NotThere: today's list has to come.
static int yourDsi(SwitchState scrn, std::vector<std::vector<DirEntry>> &dirContents) {
	slot1Silent = false;
	yourDsiOrder = {false, YourDsi::sort(0), ms().sortMethod};
	yourDsiFolder = {&dirContents[scrn]};
#if HOME_UPDATES && defined(PORCH_ONLINE)
	homeUpdatesServer();                               // (else it was done while the row rested)
#endif
#if QUICK_SWAP && defined(HOME_GUEST_HW)
	homePageMakeRoom();      // both SELECT and the touch bar
#endif
#if PORCH_UPDATES && !defined(HOME_GUEST)
	YourDsi::parts.twilight = porchUpdatesOther;
#endif
	const int out = YourDsi::show();
#ifndef HOME_GUEST
    if (!navLibraryBrowseNew() || out != 0) NavGames::dropPending();
#endif
	// What was not written by then: at once. The row stands, and this is what the player waits for: no half second of rest first, as for what nobody has asked for.
	// The settings sheet is clear. Give feedback now, while the old row is still
	// correct. Only show the new folder once the card and its journal agree.
	if (yourDsiFolder.asked && !yourDsiFolder.done) {
		clearText(false);
		writeBannerText(STR_FO_CREATING, STR_FO_CREATING);
		updateText(false);
		bannerTextShown = false;
	}
	while (yourDsiFolder.asked && !yourDsiFolder.done && !navInputPending()) {
		const u32 before = vblankCount;
		YourDsi::behind();
		// A card step that spanned a refresh has already waited for that frame.
		bgOperations(!yourDsiFolder.done && vblankCount == before);
	}
	yourDsiFolder.row = nullptr;
	if (yourDsiFolder.asked) {
		// Shown before anything else looks at the row: what the card has now and the list that stands here are two until then, and the frame was
		// on the first game for a moment. A press came first: the row's own pass writes the rest and shows it.
		if (std::exchange(yourDsiFolder.done, false)) navFileOpsShows(scrn, dirContents);
		navDeferredSaveActivity(); navHistoryActivity();
		return out;
	}
	if (out == YourDsi::NotThere) { YourDsi::filmStops(); return out; }      // today's list has never had one above it
	navDeferredSaveActivity(); navHistoryActivity();
#ifndef HOME_GUEST
	if ((!out || out == YourDsi::Theme || out == YourDsi::NewFolder) && YourDsi::closed(out == YourDsi::Theme)) { YourDsi::goes(YourDsi::Again); return out; }
#endif
	if (YourDsi::goes(out) && out != YourDsi::Theme && out != YourDsi::NewFolder) return out;             // the menu is left
	if (navLibraryRecent() || navLibraryBrowseNew() || YourDsi::sort(0) == yourDsiOrder.stood) return out;
	YourDsi::filmStops();                              // another game may stand in the frame
	if (themeLiveUnder()) yourDsiOrder.due = true; else yourDsiSorts(scrn, dirContents);
	return out;
}
#endif
// SELECT on a folder: a sheet with its name first. Not where the page of wide tiles comes: what can be done with a folder is on its own page (Y).
static bool folderHasSheet() {
#ifdef WIDE_TILES
	return !yourDsiHere();
#else
	return true;
#endif
}
LIST_COLD static bool selectMenuList(SwitchState scrn, std::vector<std::vector<DirEntry>> &dirContents, unsigned askedOn);
// The way in: Home may have to read the list first (coldPages.h, ColdPageList). Nothing that shares its place is opened while it runs: what it is asked for comes after it.
LIST_GATE bool selectMenu(SwitchState scrn, std::vector<std::vector<DirEntry>> &dirContents) {
	navEarlyTake(KEY_SELECT);   // its sheet may be on its way
#if defined(HOME_GUEST_HW) && defined(COLD_TILES)
	const ColdPlaceTwoFor pages(!homeMenuStayed(), ColdPageSettings);      // Settings and the manual are read while the lines are looked at
#endif
	const unsigned askedOn = selectOn;   // for this sheet alone, however it ends
	selectOn = 0;
#if NAV_RENAME_PROTOTYPE
	if (!navRenameSelected.empty() && !askedOn && folderHasSheet()) {   // a row asked for is not one of the folder's own
		const int choice = navRenameFolderMenu(navRenameSelected);
		if (choice == 1) navRenameRequested = true;
		if (choice != 2) return false;
	}
#endif
#ifdef WIDE_TILES
	if (!askedOn && yourDsiHere()) {
#ifndef HOME_GUEST
		// A notice stands that asks for something: SELECT does that, and it opens out of the notice.
		if (!YourDsi::moreAsked) switch (hudNoticeTake()) {
			case NoticeDoes::News: YourDsi::newsAsked = true; snd().playSelect(); break;
			case NoticeDoes::Update: YourDsi::offerAsked = true; snd().playSelect(); break;
			case NoticeDoes::Nothing: break;
		}
#endif
		const int out = yourDsi(scrn, dirContents);
		if (out != YourDsi::NotThere) return HG_GUEST_VALUE(false, true) && out == YourDsi::Card;
#ifdef HOME_GUEST_HW
		// An unavailable page must not take the player to a different menu.
		hudNotice(0x224, "Can't open the menu", "Try again", HUD_P2, false);
		return false;
#endif
	}
#endif
#ifdef COLD_TILES
	if (!coldPageInstead(ColdPageList)) return false;
#endif
	return selectMenuList(scrn, dirContents, askedOn);
}
LIST_COLD static bool selectMenuList(SwitchState scrn, std::vector<std::vector<DirEntry>> &dirContents, const unsigned askedOn) {
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxSelectMenu, navArbiterBrowseConditions());
#if NAV_SELECT_SHEET
	const bool redesigned = navSelectViewBegin();
#else
	const bool redesigned = false;
#endif
	inSelectMenu = true;
	slot1Silent = false;
	dbox_showIcon = false;
	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		currentBg = 1;
		displayGameIcons = false;
		fadeType = true;
	} else {
		dbox_selectMenu = !redesigned;
		showdialogbox = true;
	}
	if (!redesigned) {
	clearText();
	updateText(false);
	if (!rocketVideo_playVideo || ms().showBoxArt)
		clearBoxArt(); // Clear box art
	boxArtLoaded = false;
	rocketVideo_playVideo = true;
	}
	// Which items, in which order, and where the list sits: navSelectMenuItems.h
	const NavSelectMenu::Console console = selectMenuConsole();
	const NavSelectMenu::Items items = NavSelectMenu::items(console);
	int selCursorPosition = 0;
	const int maxCursors = items.lastCursor();
	int assignedOp[NavSelectMenu::MaxItems];
	for (int i = 0; i < NavSelectMenu::MaxItems; i++) assignedOp[i] = items.op[i];
	int asked = askedOn == HOME_THEN_PREFERENCES ? NavArb::ActPreferences : 0;
	for (int i = 0; i < items.count; i++) if (askedOn == HOME_THEN_ROW + unsigned(assignedOp[i])) { selCursorPosition = i; asked = NavArb::ActMenuChoose; }
	if (askedOn == HOME_THEN_SORT_BACK && items.valueRow() >= 0) { selCursorPosition = items.valueRow(); asked = NavArb::ActPrefPrevious; }
	const bool askedRow = asked == NavArb::ActMenuChoose || asked == NavArb::ActPrefPrevious;
	const int selIconYpos = items.iconY;
#if NAV_SELECT_SHEET
	if (redesigned) {
		navSelectViewValue(items.valueRow(), navRowHasGames() && !console.homeStayed, items.themeRow());
		navSelectViewPage(NavSelectSheet::Page::Menu, items.count, askedRow ? selCursorPosition : items.valueRow());
		// The bar stands on a line that can do no harm: the first press counts while the list is still coming in.
		if (items.valueRow() >= 0 && !asked) dialogInput.shown();
		snd().playSelect();
	}
#endif
	if (ms().theme == TWLSettings::EThemeSaturn) {
		while (!screenFadedIn()) { bgOperations(true); }
		dbox_selectMenu = true;
	} else {
		/* Entrance is awaited by the first complete text publication. */
	}
	int pressed = 0;
#if !HOME_GUEST
	struct ThemeLineEnds { ~ThemeLineEnds() { themeLineAt(false); } } themeLineEnds;
#endif
	bool sorted = false, sortDue = false;
	[[maybe_unused]] bool boxAgain = false;
	struct { NavOrder::By by = NavOrder::By::Name; std::string game; } opened;   // the order this began with, and the tile
	if (const int at = CURPOS + PAGENUM * 40; at < (int)dirContents[scrn].size() && getcwd(path, PATH_MAX)) opened = {navOrderInForce(path), navEntryIdentity(dirContents[scrn][at])};
	struct { NavOrder::By by; decltype(ms().sortMethod) method; } stood = {NavOrder::By::Name, ms().sortMethod};   // the order of the row before the press
	while (1) {
#if NAV_SELECT_SHEET
		if (redesigned) {
			SelectMenuWords words;
#if !HOME_GUEST
			themeLineAt(assignedOp[selCursorPosition] == NavSelectMenu::Theme);
#endif
			words.set(console, items);
			if (!navSelectViewText(STR_SELECT_MENU,words.hint,words.labels,words.values,assignedOp,words.footer)) {
				// Unsupported custom font: restore the complete Browse page.
				navSelectViewEnd(); inSelectMenu=false; return false;
			}
			if (sortDue) {   // the word has answered the press; now the row, and its title behind the sheet
				sortDue = false;
				const bool laid = navOrderRow(scrn, dirContents);
				navOrderTile = CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size() ? &dirContents[scrn][CURPOS + PAGENUM * 40] : nullptr;
				if (navOrderTile) navSelectViewBehind(navOrderTitle);
				if (!laid && getcwd(path, PATH_MAX)) {   // it stands as it stood, and so says the sheet: an order of the owner's is not taken for the one on the screen
					navOrderChoose(path, stood.by); ms().sortMethod = stood.method;
					continue;
				}
			}
		} else
#endif
		{
		int textYpos = selIconYpos + 4;
		int textXpos = ms().rtl() ? 256 - 64 : 64;
		Alignment align = ms().rtl() ? Alignment::right : Alignment::left;
		FontPalette pal = FontPalette::dialog;
		clearText();
		const bool canCreateFolder = (!console.homeGuest || console.homeStayed || console.homeWrites) && navLibraryEnabled() && !navLibraryRecent() && !ms().kioskMode && !navLibraryGrouping() && NavGames::letter() < 0;
		printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 8 : 16), canCreateFolder ? STR_FO_NEW_SHORTCUT : STR_SELECT_MENU, Alignment::center, pal);
		printSmall(false, ms().rtl() ? 256 - 24: 24, -2 + textYpos + (28 * selCursorPosition), ms().rtl() ? "<" : ">", align, pal);
		for (int i = 0; i <= maxCursors; i++) {
			if (assignedOp[i] == NavSelectMenu::Preferences || assignedOp[i] == NavSelectMenu::Back) {
				printSmall(false, textXpos, textYpos, assignedOp[i] == NavSelectMenu::Preferences ? "Preferences" : STR_BACK, align, pal);
			} else if (assignedOp[i] == NavSelectMenu::Paused) {
				printSmall(false, textXpos, textYpos, "Paused games", align, pal);
			} else if (assignedOp[i] == 0) {
				printSmall(false, textXpos, textYpos, (ms().consoleModel < 2) ? STR_LEAVE_TO_SYSTEM_MENU : STR_3DS_HOME_MENU, align, pal);
			} else if (assignedOp[i] == 1) {
				printSmall(false, textXpos, textYpos, STR_TWLMENU_SETTINGS, align, pal);
			} else if (assignedOp[i] == 2) {
				if (console.bothSdAndFlashcard) {
					if (ms().secondaryDevice) {
						printSmall(false, textXpos, textYpos, ms().showMicroSd ? STR_SWITCH_TO_MICRO_SD : STR_SWITCH_TO_SD, align, pal);
					} else {
						printSmall(false, textXpos, textYpos, STR_SWITCH_TO_SLOT_1, align, pal);
					}
				} else if (HG_GUEST_VALUE((isDSiMode() && !flashcardFound()) || (io_dldi_data->disc.features & FEATURE_SLOT_GBA), true)) {
					printSmall(false, textXpos, textYpos, slot1Empty() ? STR_NO_SLOT_1 : STR_LAUNCH_SLOT_1, align, pal);
				}
			} else if (assignedOp[i] == 3) {
				printSmall(false, textXpos, textYpos, "GBA Mode", align, pal);
			} else if (assignedOp[i] == 4) {
				printSmall(false, textXpos, textYpos, STR_OPEN_MANUAL, align, pal);
			}
			textYpos += 28;
		}
		printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 164 : 160), navLibraryEnabled() ? "\uE003 Preferences  \uE001 Back  \uE000 Select" : STR_SELECT_B_BACK_A_SELECT, Alignment::center, pal);
		updateText(false);
		}
		const u8 current_SCFG_MC = HG_GUEST_VALUE(REG_SCFG_MC, 0);
		// The input arbiter (navInput.h): this menu owns the pad. A SELECT tap
		// closes it, on release; SELECT+volume is the console's brightness and
		// closes nothing; keys under SELECT do nothing.
		dialogInput.shown();
		const bool first = asked != 0;
		if (first) { pressed = asked; asked = 0; }
		else do {
			navArbiterBrightnessService(dsiFeatures() && ms().consoleModel < 2);
			pressed = dialogInput.take();
#ifdef HOME_GUEST_HW
			if (boxAgain) updateBoxArt();
#endif
			if (!redesigned || !pressed) bgOperations(true);
#if defined(HOME_GUEST_HW) && defined(COLD_TILES)
			if (!pressed) coldPlaceTwoRests();
#endif
			if (sorted) refreshShoulders();   // the page line, if a clip still had the upper screen when the page changed
			if (HG_GUEST_VALUE(REG_SCFG_MC, 0) != current_SCFG_MC) {
				slot1Silent = false;
				break;
			}
#if !HOME_GUEST
			if (!pressed && redesigned && themeLineStep()) break;   // its keys say something else now
#endif
		} while (!pressed);
		// Resolve A through the same supported operations for both input routes.
#if NAV_SELECT_SHEET
        if (redesigned && !(first && askedRow)) selCursorPosition = pressed==NavArb::ActMenuChoose?navSelectViewChosen():navSelectViewRow();
#endif
        if (pressed == NavArb::ActMenuChoose) {
            if (assignedOp[selCursorPosition] == NavSelectMenu::Preferences) pressed = NavArb::ActPreferences;
            else if (assignedOp[selCursorPosition] == NavSelectMenu::Back) pressed = NavArb::ActMenuClose;
        }
#ifdef HOME_GUEST
        // Nothing is held any more. Where Home may not write: Preferences are kept with a note (homeNotes.h), and what no note takes the whole menu does.
        if (console.homeStayed && console.homeGuest && pressed == NavArb::ActPreferences && !HomeNotes::can() && homeThenAsk(HOME_THEN_PREFERENCES)) break;
        if (console.homeStayed && console.homeGuest && pressed == NavArb::ActNewFolder && homeThenAsk(HOME_THEN_NEW_FOLDER)) break;
#endif
        if ((pressed == NavArb::ActNewFolder) && (!console.homeGuest || console.homeWrites) && navLibraryEnabled() && !navLibraryRecent() && !ms().kioskMode && !navLibraryGrouping() && NavGames::letter() < 0) {
			navFileOpsConfirmVb = vblankCount;
			navNewFolderRequested = true;
			break;
		}
		if ((pressed == NavArb::ActPreferences) && navLibraryEnabled() && !ms().kioskMode) {
			navLibraryPreferences();
#if NAV_SELECT_SHEET
			if (redesigned) {
				showdialogbox=true; dbox_selectMenu=false;
				navSelectViewPage(NavSelectSheet::Page::Menu,items.count,selCursorPosition);   // its line with a value is still known
				continue;
			}
#endif
			break;
		}
#if NAV_SELECT_SHEET
		if (redesigned) selCursorPosition = pressed==NavArb::ActMenuChoose?navSelectViewChosen():navSelectViewRow();
		// Two lines with a value lie next to each other: it is the one the key was pressed on, wherever the bar is by now.
		if (redesigned && !first && (pressed == NavArb::ActPrefPrevious || pressed == NavArb::ActPrefNext)) {
			if (navSelectViewTurned() < 0) continue;
			selCursorPosition = navSelectViewTurned();
		}
#endif
		if (pressed == NavArb::ActMenuUp) {
			snd().playSelect();
			if (!redesigned) selCursorPosition--;
			if (selCursorPosition < 0)
				selCursorPosition = maxCursors;
		}
		if (pressed == NavArb::ActMenuDown) {
			snd().playSelect();
			if (!redesigned) selCursorPosition++;
			if (selCursorPosition > maxCursors)
				selCursorPosition = 0;
		}
		if (assignedOp[selCursorPosition] == NavSelectMenu::Sort
		    && (pressed == NavArb::ActMenuChoose || pressed == NavArb::ActPrefPrevious || pressed == NavArb::ActPrefNext)) {
#ifdef HOME_GUEST
			// Kept, now that nothing is held: the whole menu does it, and writes it.
			if (console.homeStayed && console.homeGuest && homeThenAsk(pressed == NavArb::ActPrefPrevious ? HOME_THEN_SORT_BACK : HOME_THEN_ROW + NavSelectMenu::Sort)) break;
#endif
			if (first) navSelectViewTurn(pressed == NavArb::ActPrefPrevious ? -1 : 0);   // Home asked: no key has drawn the sheet up
			snd().playSelect();
			if (!getcwd(path, PATH_MAX)) continue;
			stood = {navOrderInForce(path), ms().sortMethod};
			navOrderChoose(path, NavOrder::step(NavOrder::offered(navOrderHere(path)), stood.by, pressed == NavArb::ActPrefPrevious ? -1 : 1));
			HG_IF_WRITES((navDeferSaveSettings(), navChoiceDue = true));   // in Home it holds until Home closes, as its Preferences do
			sorted = sortDue = true;
			continue;
		}
#if !HOME_GUEST
		if (assignedOp[selCursorPosition] == NavSelectMenu::Theme) {
			if (pressed == NavArb::ActPrefPrevious || pressed == NavArb::ActPrefNext) {
				snd().playSelect();
				themeLineTurn(pressed == NavArb::ActPrefPrevious ? -1 : 1);
				continue;
			}
			if (pressed == NavArb::ActMenuChoose) {
				if (themeLineAnswers()) snd().playSelect();   // with the press: the change itself is in the next line
				const ThemeLine does = themeLineTake();
				if (does == ThemeLine::Ask) continue;
				if (does != ThemeLine::Restart) break;
			}
		}
#endif
		if (pressed == NavArb::ActMenuChoose) {
#if QUICK_SWAP && defined(HOME_GUEST)
            if (assignedOp[selCursorPosition] == NavSelectMenu::Paused && quickSwapFromRow()) { snd().playSelect(); break; }      // the sheet goes, and the choice comes in its place
#endif
#ifdef HOME_GUEST
            if (console.homeStayed && homeThenAsk(HOME_THEN_ROW + assignedOp[selCursorPosition])) break;
#ifdef HOME_GUEST_HW
            if (!console.homeStayed) {
                const int op = assignedOp[selCursorPosition];
#ifdef COLD_TILES
                if (op == NavSelectMenu::Settings || op == NavSelectMenu::Manual) {
                    snd().playSelect();
                    if (homePageOpens(op, redesigned)) break;
                } else
#endif
                if (op == NavSelectMenu::SystemMenu || op == NavSelectMenu::Device) {
                    homePageLeave(HOME_THEN_ROW + op, redesigned);
                    if (homeMenuStayed()) break;  // the exit itself was refused after Close
                    boxAgain = redesigned;        // the question has sent the game's box away: it comes again behind the list, as in the row
                    continue;
                }
            }
#endif
#endif
#ifdef HOME_GUEST   // nothing can be started beside a paused game; what is offered here asks above, and an exit that was refused stays in the list
            snd().playWrong(); continue;
#else
			const bool canChoose=assignedOp[selCursorPosition]!=NavSelectMenu::Device || slot1Answers();
#if NAV_SELECT_SHEET
			if (redesigned && canChoose) {
				snd().playSelect();
				navSelectViewEnd();
				// Settings, Manual and DSi Menu have older save paths. Flush the
				// shared owner here too, after departure, before any handoff.
				if (deferredSaveSettings) navFlushSaveSettings();
			}
#endif
			switch (assignedOp[selCursorPosition]) {
			case 0:
			default:
				exitToSystemMenu();
				break;
			case 1:
				launchSettings();
				break;
			case 2:
				if (canChoose) {
					switchDevice();
					inSelectMenu = false;
					return true;
				} else {
					snd().playWrong();
				}
				break;
			case 3:
				launchGba();
				break;
			case 4:
				launchManual();
				break;
#if !HOME_GUEST
			case NavSelectMenu::Theme:
				menuAgain(themeLineName());
				break;
#endif
			}
#endif
		}
#if NAV_SELECT_SHEET
		if (redesigned && !navSelectViewActive()) { inSelectMenu=false; return false; }
#endif
		if (pressed == NavArb::ActMenuClose) {
			snd().playBack();
			break;
		}
	};
#if NAV_SELECT_SHEET
	if (redesigned) {
		dialogInput.backToRow();
		if (sorted && !opened.game.empty() && getcwd(path, PATH_MAX) && navOrderInForce(path) == opened.by) navOrderBack(scrn, dirContents, opened.game);
		navOrderTile = sorted && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size() ? &dirContents[scrn][CURPOS + PAGENUM * 40] : nullptr;
		navSelectViewEnd(navOrderTile ? navOrderTitle : nullptr, HG_GUEST_VALUE(themeLiveUnder(), false)); inSelectMenu=false; return false;
	}
#endif
	showdialogbox = false;
	if (ms().theme == TWLSettings::EThemeSaturn) {
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		clearText();
		dbox_selectMenu = false;
		inSelectMenu = false;
		currentBg = 0;
		displayGameIcons = true;
		fadeType = true;
		snd().playStartup();
	} else {
		clearText();
		inSelectMenu = false;
	}
	updateText(false);
	return false;
}

static bool navFolderTiles[40] = {};
static bool navBackTiles[40] = {};   // the way out of an empty folder: a folder too, the one above
bool navBackTile(int index) { return index >= 0 && index < 40 && navBackTiles[index]; }
bool navFolderTile(int index) { return index>=0 && index<40 && navFolderTiles[index]; }

// ---------------------------------------------------------------------------
// V35 two-phase page fill: state, window, and the generation that makes a page
// flip or a directory change cancel cleanly.
// ---------------------------------------------------------------------------
bool navSlotReady[40] = {};   // read by navPageAhead.cpp and navGameIdentity.cpp too
namespace {
// 40 bools and a handful of counters: 88 bytes of bss. No allocation anywhere
// in this module, and no pointer into the listing is ever retained - every name
// is re-derived from dirContents at the moment it is used.
#ifdef HOME_GUEST
static u32 pendingIconSince[40];
#endif
// Bumped by navPageReset() on every listing or page rebuild. The streamer
// captures it and re-checks it immediately before it writes, so a slot that now
// belongs to a different page or a different directory can never be marked
// ready, and its icon can never be drawn into the new page's sprite bank.
u32 navPageGeneration = 0;
bool navTwoPhaseActive = false;
u32 navSlotsStreamed = 0, navSlotsOnDemand = 0, navSlotsCancelled = 0, navSlotsDeferred = 0;
u32 navTwoPhaseStartVb = 0, navTwoPhaseReadyVb = 0;
int navTwoPhaseWindow = 0, navTwoPhaseEntries = 0;

// The same window the icon loops use, written once so the two cannot drift
// apart. Six slots at most, which is also how many icon banks exist
// (iconTitle.cpp: spriteIdx = num % 6) - so this is not a tunable, it is the
// hardware's own limit on how many icons can be resident at a time.
void navSlotWindowAt(int tile, int &first, int &count) {
	if (tile <= 1) { first = 0; count = 5; }
	else if (tile <= 36) { first = tile - 2; count = 6; }
	else { first = 35; count = 5; }
}
void navSlotWindow(int &first, int &count) { navSlotWindowAt(CURPOS, first, count); }
bool navSlotInWindow(int i) { int f, c; navSlotWindow(f, c); return i >= f && i < f + c; }

// A separate line rather than more fields on `nav: page setup`: that line is
// already 154 characters at its worst and navLog() cuts at 158, so there is no
// room left on it. It is emitted once per page, when the streaming finishes or
// when a page flip or a new directory cancels it.
void navTwoPhaseReport(const char *why) {
	if (!navTrace() || !navTwoPhaseActive) return;
	// vblanks, not ticks: the same clock the rest of this analysis uses, and it
	// does not wrap the way navTicks() does across a whole folder entry.
	const unsigned readyMs = navTwoPhaseReadyVb ? unsigned((u32)(navTwoPhaseReadyVb - navTwoPhaseStartVb) * 1000u / 60u) : 0;
	const unsigned doneMs = unsigned((u32)(vblankCount - navTwoPhaseStartVb) * 1000u / 60u);
	char note[160];
	snprintf(note, sizeof(note), "nav: page phase2 %s entries=%d window=%d deferred=%lu streamed=%lu ondemand=%lu cancelled=%lu ready=%ums complete=%ums",
	         why, navTwoPhaseEntries, navTwoPhaseWindow,
	         (unsigned long)navSlotsDeferred, (unsigned long)navSlotsStreamed,
	         (unsigned long)navSlotsOnDemand, (unsigned long)navSlotsCancelled, readyMs, doneMs);
	navLogNote(note);
}

// Every reason the page is no longer the page being streamed goes through here:
// a new directory, a page flip, a reorder, any rebuilt listing.
void navPageReset(int entries) {
	if (navTwoPhaseActive) {
		for (int i = 0; i < 40; i++) if (!navSlotReady[i]) ++navSlotsCancelled;
		navTwoPhaseReport("cancelled");
	}
	++navPageGeneration;
	navGameForget();
#ifndef HG_PAINTED
	iconNewListing();   // the icon slots' pictures are the old listing's from here on
#endif
	// A new directory, a page flip, a reorder, any rebuilt listing: every folder
	// tile's answer goes back to "not established". The session cache survives,
	// so a folder already read is answered again without touching the card; a
	// folder whose contents changed was dropped from it when its own listing was
	// rebuilt (navFolderPreviewReconcile()).
	NavFolderPreview::resetPage();
	// Every slot's animation goes with its old entry: a shorter page leaves no
	// stale sequence playing in the slots it no longer fills (ports ce0b249df).
	for (int i = 0; i < 40; i++) {
		navSlotReady[i] = false;
#ifdef HOME_GUEST
        pendingIconSince[i]=0;
#endif
		clearBannerSequence(i);
	}
	navTwoPhaseActive = false;
	navSlotsStreamed = navSlotsOnDemand = navSlotsCancelled = navSlotsDeferred = 0;
	navTwoPhaseEntries = entries;
	int f, c; navSlotWindow(f, c); navTwoPhaseWindow = c;
}
void navTwoPhaseArm(u32 deferred) { navTwoPhaseActive = true; navSlotsDeferred = deferred; }
} // namespace

unsigned navPageNow() { return navPageGeneration; }
bool navSlotIsReady(int i) { return i >= 0 && i < 40 && navSlotReady[i]; }
static bool navRowHasGames() {
	if (navPageEntries) for (const DirEntry &e : *navPageEntries) if (!e.isDirectory) return true;
	return false;
}
bool navOnlyBackHere() { return navPageEntries && navPageEntries->size() == 1 && navPageEntries->front().name == ".."; }
static bool navRowFolders = true;   // ... as last looked at; Browse's row is, with every title in it
bool navRowHasFolders() {
	static u32 of = 0;   // a list of a thousand games is looked through once, not at every title
	if (NavGames::none()) return navRowFolders = false;   // a card without games: the search says so, whatever the row was before
	if (!navPageEntries) return true;
	if (of != navPageGeneration) { of = navPageGeneration; navRowFolders = hasFolder(*navPageEntries); }
	return navRowFolders;
}
struct NavPageEntriesEnd { ~NavPageEntriesEnd() { navPageEntries = nullptr; } };
// The name of the folder at this slot of the page; nothing for a game, the way back or a tile that is not read yet.
const char *navSlotFolder(int i) {
	const size_t at = i + PAGENUM * 40;
	return navSlotIsReady(i) && navPageEntries && at < navPageEntries->size() && (*navPageEntries)[at].isDirectory && (*navPageEntries)[at].name != ".." ? (*navPageEntries)[at].name.c_str() : nullptr;
}
std::string navSlotFile(int i) {
	const size_t at = i + PAGENUM * 40;
	return navSlotIsReady(i) && navPageEntries && at < navPageEntries->size() && !(*navPageEntries)[at].isDirectory ? (*navPageEntries)[at].name : std::string();
}
std::string navSlotPath(int i) {
	if (navSlotFile(i).empty()) return {};
	const DirEntry &e = (*navPageEntries)[i + PAGENUM * 40];
	if (!e.fullPath.empty()) return e.fullPath;
	std::string folder = ms().romfolder[ms().secondaryDevice];
	if (!folder.empty() && folder.back() != '/') folder += '/';
	return folder + e.name;
}
#ifdef WIDE_TILES
// Y opens a page for this folder: one of the folder one stands in, not a way out, not "Deleted".
bool folderTilesFor(int i) {
#if !defined(HOME_GUEST) || HOME_WRITES
	if (ms().theme != TWLSettings::EThemeDSi || ms().macroMode || ms().kioskMode || !navLibraryEnabled() || navLibraryRecent() || NavUndo::here() || navBackTile(i)) return false;
	const size_t at = i + PAGENUM * 40;
	if (i < 0 || i >= 40 || !navSlotIsReady(i) || !navPageEntries || at >= navPageEntries->size()) return false;
	const DirEntry &e = (*navPageEntries)[at];
	return e.isDirectory && e.name != ".." && navEntryHere(e);
#else
	return false;
#endif
}
#endif
std::string navSlotBeside(int i, uint8_t kind) {
	const std::string game = navSlotPath(i);
	return !game.empty() && ((*navPageEntries)[i + PAGENUM * 40].beside & kind) ? NavBeside::file(game, kind) : std::string();
}
bool navSlotBesideUnread(int i) { return !navSlotFile(i).empty() && (*navPageEntries)[i + PAGENUM * 40].beside == NavBeside::Ask; }
// Wall clock for the report, taken where the press commits, so "ready" and
// "complete" are measured from the press the owner actually made.
void navTwoPhaseBegin(void) { navTwoPhaseStartVb = vblankCount; navTwoPhaseReadyVb = 0; }
void navTwoPhaseRowReady(void) { if (!navTwoPhaseReadyVb) navTwoPhaseReadyVb = vblankCount; }

// What a folder tile shows instead of the pressed-in mark: the first game's own
// icon on a stack of cards (navFolderPreview.h). Nothing here touches the card.
// A folder already read this session is answered from memory and drawn with
// the page; any other folder is only QUEUED, and read in idle slices by
// navFolderTilePreviewService() below once the page is on screen.
//
// The policy handed over is everything getDirectoryContents() reads when the
// owner opens the folder - the same sort method, hidden-file setting, folder
// setting, extension list and entry cap - so the first game on the tile is
// the first game in the row inside it.
static NavFolderPreview::Policy navFolderPreviewPolicy(void) {
	NavFolderPreview::Policy policy;
	policy.sortMethod = navRowSort();
	policy.showHidden = ms().showHidden;
	policy.showDirectories = navFoldersShown();
	policy.extendedCapacity = dsiFeatures() || sys().dsDebugRam();
	policy.extensions = navActiveExtensionList.data();
	policy.extensionCount = (int)navActiveExtensionList.size();
	policy.libraryView = navLibraryEnabled();   // a hand-made order applies under every sort there
	return policy;
}

static void navFolderTileInstall(int slot, const u8 *icon) {
	sNDSBannerSlot &banner = bnriconTile[slot];
	tonccpy(banner.icon, icon, sizeof(banner.icon));
	tonccpy(banner.palette, icon + 512, sizeof(banner.palette));
	// The same colour-mode pass every other icon on this row gets; the
	// preview's own bytes are never modified, only this copy.
	convertIconPalette(&banner);
}

static void navFolderTileFill(const std::vector<DirEntry> &dirContents, int i) {
	const int idx = i + PAGENUM * 40;
	if (i < 0 || i >= 40 || idx < 0 || idx >= (int)dirContents.size()) return;
	NavFolderPreview::clearSlot(i);
	if (!isDirectory[i]) return;
	const std::string &name = dirContents[idx].name;
	if (name == ".." || NavGames::letterByPath(dirContents[idx].fullPath) >= 0) return;              // the Back tile is a navigation action, not a folder
	if (customIcon[i] > 0) return;         // a folder with its own picture keeps it, untouched
	// Only a seated DSi folder tile draws the picture (graphics.cpp
	// navFolderTileArt); anywhere else, reading the folder would be wasted card time.
	if (ms().theme != TWLSettings::EThemeDSi || !tex().folderShellSeated()) return;

	char path[PATH_MAX];
	if (!dirContents[idx].fullPath.empty()) {
		// Listed away from where it is (a folder carried up into its parent row).
		if (snprintf(path, sizeof(path), "%s", dirContents[idx].fullPath.c_str()) >= (int)sizeof(path)) return;
	} else {
		char cwd[PATH_MAX];
		if (!getcwd(cwd, sizeof(cwd))) return;
		const size_t cwdLen = strlen(cwd);
		const char *sep = (cwdLen && cwd[cwdLen - 1] == '/') ? "" : "/";
		if (snprintf(path, sizeof(path), "%s%s%s", cwd, sep, name.c_str()) >= (int)sizeof(path)) return;
	}
	const u8 *icon = NULL;
	if (NavFolderPreview::queue(i, path, dirContents[idx].fatTime, dirContents[idx].fileSize,
				    navFolderPreviewPolicy(), &icon) && icon)
		navFolderTileInstall(i, icon);
}

// One page slot, filled from the card exactly as the old all-at-once loop
// filled it - this IS that loop's body, moved out unchanged so the up-front
// path, the streamed path and the on-demand path cannot drift apart. The name
// is re-derived from the listing on every call and only passed down; nothing
// here retains a pointer into it. Contains no yield, which is what makes the
// generation re-check in navStreamPageSlot() a check rather than a race.
static bool slotReadCard = false;   // the slot filled last was read from the card, not from memory
static void navFillSlotBody(const std::vector<DirEntry> &dirContents, int i) {
	navPageEntries = &dirContents;
	const std::string &std_romsel_filename = dirContents[i + PAGENUM * 40].name;
	navSpanBegin(NavSpanInfoEntry);
	// Per entry, never all-or-nothing: an entry the catalogue cannot
	// vouch for opens its ROM exactly as it does today, and only that
	// entry does.
	slotReadCard = !navFillGameInfo(i + PAGENUM * 40, i) && !NavPageAhead::take(dirContents, i + PAGENUM * 40, i);
	if (slotReadCard) {
#ifdef HOME_GUEST
		const auto &de = dirContents[i + PAGENUM * 40];
		const std::string path = homeEntryPath(de);
		const bool cacheable = !de.isDirectory && path.compare(0, 4, "sd:/") == 0;
		if (!cacheable || !homeRestoreBanner(i, path, de.fileSize)) {
            ++hgVisit[HV_uncached];
#endif
		NavGameLocation source(isDirectory[i] ? std::string() : dirContents[i + PAGENUM * 40].fullPath);   // a folder's picture is read by its whole path
		// An entry that has no icons/<name>.bin or .png by the names read there at the
		// start is spared the two access() probes - two by-name lookups in icons/, one
		// to two pictures a tile - that would find that out; the rest of it runs.
		getGameInfo(isDirectory[i], std_romsel_filename.c_str(), i, false,
		            navIconKnownAbsent(std_romsel_filename.c_str()) || (isDirectory[i] && navEntryFolderIconKnownAbsent(i + PAGENUM * 40)));
#ifdef HOME_GUEST
		if (cacheable && source.valid()) homeRememberBanner(i, path, de.fileSize);
        } else ++hgVisit[HV_cached];
#endif
	}
	navSpanEnd(NavSpanInfoEntry);
	navGameForget();

	if (isDirectory[i]) {
		bnrWirelessIcon[i] = 0;
		navFolderTileFill(dirContents, i);
	} else {
		// The row's icon table (navListing.h), shared with the folder tile.
		bnrRomType[i] = NavListing::rowIconType(std_romsel_filename.c_str());

		if (bnrRomType[i] != 0) {
			bnrWirelessIcon[i] = 0;
			bnrSysSettings[i] = false;
			isValid[i] = true;
			isTwlm[i] = false;
			isDSiWare[i] = false;
			isHomebrew[i] = 0;
		}

		if (HG_GUEST_VALUE(dsiFeatures(), false) && !ms().macroMode && ms().showBoxArt == 2 && ms().theme != TWLSettings::EThemeHBL && !isDirectory[i]) {
			snprintf(boxArtPath, sizeof(boxArtPath), "%s:/_nds/TWiLightMenu/boxart/%s.png",
					 sys().isRunFromSD() ? "sd" : "fat",
					 dirContents[i + PAGENUM * 40].name.c_str());
			const std::string own = navSlotBeside(i, NavBeside::Cover);
			if (!own.empty() && own.size() < sizeof(boxArtPath) && access(own.c_str(), F_OK) == 0) strcpy(boxArtPath, own.c_str());
			else if ((bnrRomType[i] == 0) && (coverEnglishFirst(i) || access(boxArtPath, F_OK) != 0)) {
				NavGameIdentity::keptPath(boxArtPath, sizeof(boxArtPath), sys().isRunFromSD() ? "sd" : "fat", "boxart", navGameKey(i, Kept::Cover), ".png");
			}
			tex().loadBoxArtToMem(boxArtPath, i);
		}
	}

}

// The correctness path: nothing may read slot i's metadata until this returns.
// Synchronous by design - one slot, the same work one entry has always cost -
// so an A press can never act on half-filled launch flags. It also cannot act
// on a DIFFERENT entry: the slot index and the listing entry are the same two
// things they have always been, and the listing is final before this point.
static void navEnsureSlot(const std::vector<DirEntry> &dirContents, int i, bool picture) {
	if (i < 0 || i > 39 || navSlotReady[i]) return;
	const int idx = i + PAGENUM * 40;
	if (idx < 0 || idx >= (int)dirContents.size() || idx >= file_count) return;
	navFillSlotBody(dirContents, i);
    navSlotReady[i] = true;
#ifdef HOME_GUEST
    if (pendingIconSince[i] && navSlotInWindow(i)) navIconUpdate(dirContents,i);
#else
	// A tile filled here was drawn with the unread-game picture if it came into
	// view before the streamer reached it, and the streamer skips a slot that is
	// ready: without this the grey "?" stayed on a tile the cursor had walked
	// onto, for as long as it stayed in view. `picture` is false only where the
	// caller brings the pictures in itself (the page keys' glide).
	if (picture && navSlotInWindow(i)) navIconUpdate(dirContents, i);
#endif
    ++navSlotsOnDemand;
}

// The presentation path: an icon for a slot that has not streamed yet draws the
// placeholder iconUpdate() itself draws for an entry it could not read, and the
// streamer replaces it in place when the real data lands. Never a stall, and
// never a stale icon from the previous folder - the sprite bank is written on
// every call either way.
static void navIconUpdate(const std::vector<DirEntry> &dirContents, int i) {
	const int idx = i + PAGENUM * 40;
	if (i < 0 || i > 39 || idx < 0 || idx >= (int)dirContents.size()) return;
	#ifdef HOME_GUEST
    auto &pending=pendingIconSince;
    ++hgVisit[HV_icon_requests];
    if (navTwoPhaseActive && !navSlotReady[i]) {
        ++hgVisit[HV_placeholders];
        hgVisit[HV_last_placeholder]=idx;
        if (!pending[i]) pending[i]=__hg_vblank_count;
    } else {
        if (pending[i]) {
            ++hgVisit[HV_replaced];
            hgPeak(HV_icon_peak_wait,__hg_vblank_count-pending[i]);
            pending[i]=0;
        }
        if (!isDirectory[i] && !isValid[i]) ++hgVisit[HV_invalid];
    }
#endif
    if (navTwoPhaseActive && !navSlotReady[i]) { iconPlaceholder(dirContents[idx].isDirectory, i); return; }
	iconUpdate(dirContents[idx].isDirectory, dirContents[idx].name.c_str(), i);
}

// Nearest not-yet-filled slot to the cursor, alternating outwards. Recomputed
// every call instead of held in a queue, so moving the cursor re-aims the
// streamer for free and a page flip cannot leave a stale queue behind.
static int navNextPendingSlot(void) {
	for (int d = 0; d < 40; d++) {
		for (int side = 0; side < 2; side++) {
			const int i = CURPOS + (side ? -d : d);
			if (i >= 0 && i < 40 && i + PAGENUM * 40 < file_count && !navSlotReady[i]) return i;
			if (d == 0) break;
		}
	}
	return -1;
}

// One bounded step of a folder tile's own read, under the SAME budget verdict
// everything else in that block uses: only when the loop is idle, no input is
// pending and no other card work has taken this iteration's slot. Never during
// a page fill - the page is already on screen by the time this can run - and a
// step that did read the card takes the iteration's budget, so nothing after
// it in the same pass stacks another read on top.
//
// When a folder's answer lands, its icon goes into the slot's own banner. A
// slot inside the six-bank window has its bank reloaded through the ordinary
// path, which defers the upload to the VBlank window like every other icon; a
// slot outside it keeps the bytes and is uploaded by the ordinary cursor-step
// refresh when it comes into view (its bank belongs to another tile until
// then). The tile showed the plain folder until now and simply has a picture
// on it from the next frame: no flash, because nothing is cleared first.
void navFolderTilePreviewService(const std::vector<DirEntry> &dirContents, bool budgetAvailable) {
	// AFTER the page has filled, never during it. While the two-phase streamer
	// still has slots to fetch, the row itself is not finished and every card
	// slice belongs to it; a folder tile is decoration and waits its turn. When
	// the page was filled up front instead (navTwoPhase off, or a fast page)
	// this flag is already false and the first slice can run immediately.
	// What of the row is seen is whole by then: its pictures come before the tiles that are still beside the screen.
	int seenFirst = 0, seenCount = 0; navSlotWindow(seenFirst, seenCount);
	navFolderTilesMayRead = budgetAvailable && (!navTwoPhaseActive || NavFolderPreview::pendingInRange(seenFirst, seenCount));
	// Step after step for as long as there is time in this pass: a folder's picture is ten of them, and with one a pass the whole row stood blank for seconds.
	NavFolderPreview::Result r; const u32 began = ScreenClock::now(); bool read = false;
	do { r = NavFolderPreview::service(navFolderTilesMayRead, CURPOS); read |= r.touchedCard; } while (r.touchedCard && !r.changed && !navInputPending() && ScreenClock::us(began) < 2500);
	if (read) navTakeCardBudget();
	if (!r.changed || r.slot < 0 || r.slot >= 40) return;
	const int idx = r.slot + PAGENUM * 40;
	if (idx < 0 || idx >= (int)dirContents.size()) return;
	if (!isDirectory[r.slot]) return;
	if (r.icon) navFolderTileInstall(r.slot, r.icon);
	if (r.slot == CURPOS && navObjectFolderWanted()) navObjectAnnounce(dirContents[idx].name.c_str(), false);   // the folder on the top screen shows what its tile shows
	if (navSlotInWindow(r.slot)) iconUpdate(true, dirContents[idx].name.c_str(), r.slot);
	extern volatile bool navRowRedraw;
	navRowRedraw = true;   // a row at rest is not drawn again by itself: the picture waited for the next sheet
}

// The three readers the row uses besides readdir, lent to the folder tile so
// it answers from exactly what the row would read inside that folder.
// FAT_getAttr() hands its whole path to the filesystem, which walks it from the
// root on every call. The folders on this page are children of the folder the
// row is showing, so their entries are asked for relative to it - the same
// lookup the row itself makes for its own entries, minus the walk down.
static int navFolderPreviewAttributes(const char *path) {
	char cwd[PATH_MAX];
	if (getcwd(cwd, sizeof(cwd))) {
		const size_t n = strlen(cwd);
		const bool root = n && cwd[n - 1] == '/';     // "sd:/" keeps its slash
		if (n && !strncmp(path, cwd, n) && (root || path[n] == '/')) {
			const char *relative = path + n + (root ? 0 : 1);
			if (*relative) return FAT_getAttr(relative);
		}
	}
	return FAT_getAttr(path);
}
static struct dirent *navFolderPreviewEntry(DIR *dir, bool *known, int *attrs) {
	NavDirWalk walk(dir, false);
	NavDirWalk::Extra said;
	struct dirent *const entry = walk.next(said);
	*known = said.known; *attrs = said.attrs;
	return entry;
}
static void navFolderPreviewApplyOrder(const char *folder, int sortMethod, std::vector<NavListing::Entry> &entries) {
	navApplySortInputs(folder, sortMethod, entries);
}
// The folder's hand-made order, from the same store the row reads it from.
static bool navFolderPreviewSavedOrder(const char *folder, std::vector<std::string> &names) {
	return !navOrderIsAside(folder) && navOrderStore.get(folder, names);
}
static bool navFolderPreviewDirInfo(const char *folder, int *itemCount, std::string *firstName) {
	return NavListing::dirInfoListing(folder, itemCount, firstName);
}

// The truth about the folder the row has just listed, for the tile that stands
// for it in its parent: how many entries (not counting Back) and which game is
// first. A cached tile that would now look different is dropped here, which is
// what keeps a hide, an unhide, a delete or a reorder from ever leaving a stale
// tile behind - every one of them rebuilds this listing before the owner can
// go back up and look.
static void navFolderPreviewReconcile(const std::vector<DirEntry> &dirContents) {
	char cwd[PATH_MAX];
	if (!getcwd(cwd, sizeof(cwd))) return;
	if (dirInfoIniFound) { NavFolderPreview::forget(cwd); return; }   // listed a page at a time: no whole truth here
	int items = 0;
	const DirEntry *firstGame = nullptr;
	NavListing::summariseRow(dirContents, backFound, &items, &firstGame);
	const char *first = firstGame ? firstGame->name.c_str() : nullptr;
	// ...and the order of its sub-folders, for a tile above that looked in here
	// for its picture because it has no games of its own.
	const uint64_t trail = NavFolderPreview::folderTrail(dirContents);
	const uint64_t files = NavFolderPreview::fileTrail(dirContents);
	if (NavFolderPreview::reconcile(cwd, items, first, &trail, &files) && navTrace()) {
		char note[160];
		snprintf(note, sizeof(note), "nav: folder tile of %.96s changed; read again when shown", cwd);
		navLogNote(note);
	}
}

// One streamed slot per browse-loop iteration, under the SAME budget verdict
// navLogService() and the folder-contents scan use, and taking the iteration's
// one card slot the way the deferred settings flush does.
void navStreamPageSlot(const std::vector<DirEntry> &dirContents, bool budgetAvailable) {
	if (!navTwoPhaseActive || !budgetAvailable) return;
	const int i = navNextPendingSlot();
	if (i < 0) { navTwoPhaseReport("complete"); navTwoPhaseActive = false; return; }
	const u32 gen = navPageGeneration;
	navTakeCardBudget();
	if (navInputPending()) return;          // an edge landed: it wins, this slot waits
	if (gen != navPageGeneration) { ++navSlotsCancelled; return; }
	navFillSlotBody(dirContents, i);
	// Re-checked at WRITE time, not only before the work. navFillSlotBody() does
	// not yield today so this cannot fire; it is here so that it still cannot
	// fire if one day it does, rather than leaving the invariant to a comment.
	if (gen != navPageGeneration) { ++navSlotsCancelled; return; }
	navSlotReady[i] = true;
	++navSlotsStreamed;
	if (navSlotInWindow(i)) navIconUpdate(dirContents, i);   // placeholder -> real icon, in place
}

// Every entry of the page is filled from RAM: a ROM the catalogue serves, a
// folder whose icon the catalogue proved absent, or a folder whose icon verdict
// getGameInfo() already holds (folderIcons - every folder seen earlier this run
// but one with a .bin icon). Such a page reads nothing from the card, so it is
// set up in one go, like a catalogue page: no Now Loading, no two-phase
// streaming, and no bgOperations() between slots. That last one is what cost a
// revisited folder of folders ~30 ms of page setup on the owner's DSi (v59e28:
// `page setup fast=0 ... service=27663us` for fifteen folders whose icons were
// already in RAM). Stricter than navPageUsable()'s four-slow-entry allowance on
// purpose: it only ever adds pages that do no card I/O at all, so no page that
// reads the card loses the service calls it had.
static bool navPageAllResident(const std::vector<DirEntry> &dirContents, int first, int count) {
	if (count <= 0) return false;
	for (int i = first; i < first + count; i++) {
		if (i < 0 || i >= (int)dirContents.size()) return false;
		const DirEntry &e = dirContents[i];
		const bool resident = navEntryServes(i) || navEntryFolderIconKnownAbsent(i)
		                      || (e.isDirectory && navFolderInfoResident(e.name.c_str()));
		if (!resident) return false;
	}
	return true;
}

static bool folderLeft = false;   // the page that is set up next is the row a folder was left for
#if QUICK_SWAP && defined(HOME_GUEST)
static bool rowInOrder;      // the row is put in order behind the picture that comes, before the page
#endif
void getFileInfo(SwitchState scrn, const vector<vector<DirEntry>> &dirContents, bool reSpawnBoxes) {
	navSpanBegin(NavSpanInfoPage);
	const u32 pageStarted = navTrace() ? navTicks() : 0;
	u32 pageServiceTicks = 0, pageIconTicks = 0, pageServiceObjTicks = 0, pageServiceSndTicks = 0;
	auto pageService = [&](bool wait) {
#if QUICK_SWAP && defined(HOME_GUEST)
		if (rowInOrder) return;                 // out of sight after a hop: nothing on either screen waits for it, and it was most of the time
#endif
		const u32 start = navTrace() ? navTicks() : 0;
		const u32 obj0 = navBgOpsObjTicks, snd0 = navBgOpsSndTicks;
		bgOperations(wait);
		if (navTrace()) {
			pageServiceTicks += navTicks() - start;
			pageServiceObjTicks += navBgOpsObjTicks - obj0;
			pageServiceSndTicks += navBgOpsSndTicks - snd0;
		}
	};
	auto pageIcon = [&](int index) {
		const u32 start = navTrace() ? navTicks() : 0;
		navIconUpdate(dirContents[scrn], index);
		if (navTrace()) pageIconTicks += navTicks() - start;
	};
	// A page set up in one go (navFastPage below) reads nothing from the card, so
	// it skips the per-slot service - but it still services the frame once
	// whenever a new one has started, so the object on the top screen never
	// skips a frame while the page fills. At most one call per frame.
	// Out of a folder the row is what is waited for, and nothing upstairs moves yet: it lets the first new frame pass.
	const u32 frameServiceEvery = folderLeft && navTransitionHolding() ? 2 : 1;
	folderLeft = false;
	u32 frameServiceVb = vblankCount;
	auto frameService = [&]() {
		if (vblankCount - frameServiceVb < frameServiceEvery) return;
		if (navObjectFolderOpens() && navTransitionHolding()) {
			// The folder moves on a thread of its own and leaves this one two to three ms of a refresh: they are for the row it waits for.
			if (!snd().streamCanWait()) snd().updateStream();
			gameSfxTick(); gamePreviewExitTick(true);
			frameServiceVb = vblankCount;
			return;
		}
		pageService(false);
		frameServiceVb = vblankCount;
	};
	// Decided BEFORE the page is filled, because that is when the bar has to be
	// decided. Every entry catalogued means no ROM is opened at all, so there is
	// nothing for a progress bar to measure.
	const int navPageFirst = PAGENUM * 40;
	int navPageCount = file_count - navPageFirst;
	if (navPageCount > 40) navPageCount = 40;
	const bool navFastPage = navPageUsable(navPageFirst, navPageCount)
	                         || navPageAllResident(dirContents[scrn], navPageFirst, navPageCount);
	// Only the visible window is read before the page is shown (navTwoPhase): the white of the way in simply lasts
	// until it stands, without a loading page faded in and out between. So too on a card without the library's
	// catalogue, as every new one is: the page's two fades were longer there than all it waited for.
	const bool navShortWait = ms().navTwoPhase && ms().theme == TWLSettings::EThemeDSi;
	if (nowLoadingDisplaying && !navFastPage && !navShortWait) {
		clearText();
		showProgressBar = true;
		progressBarLength = 0;
		displayNowLoading(true);
	}
	if (reSpawnBoxes)
		spawnedtitleboxes = 0;
	// Phase one, no card access at all: what the row needs to be DRAWN, and
	// what any later key press needs to resolve correctly. Names and order came
	// from the directory scan and are already final and sorted before this.
	const bool navTwoPhase = ms().navTwoPhase && !navFastPage;
	int navWinFirst = 0, navWinCount = 0;
	navSlotWindow(navWinFirst, navWinCount);
	const bool restoredBrowseTurn = HG_GUEST_VALUE(false, navTransitionHolding());
    // Use the same complete visible window on every row. A parked
    // preview must not leave neighbouring slots waiting for an idle loop.
	navPageReset(navPageCount);
	navTwoPhaseWindow = navWinCount;
	for (int i = 0; i < 40; i++) {
		navFolderTiles[i] = navBackTiles[i] = false;
		if (i + PAGENUM * 40 >= file_count) continue;
		isDirectory[i] = dirContents[scrn][i + PAGENUM * 40].isDirectory;
		navBackTiles[i] = isDirectory[i] && dirContents[scrn][i + PAGENUM * 40].name == "..";
		navFolderTiles[i] = isDirectory[i] && (!navBackTiles[i] || navLibraryEnabled());
		if (reSpawnBoxes) spawnedtitleboxes++;
	}
	// Phase two, up front: only the slots the first visible screen needs. The
	// rest stay not-ready and are streamed from the browse loop's background
	// point. With NAV_TWO_PHASE = 0 this covers the whole page and nothing is
	// ever deferred, which is the A/B control on one build.
	int navDeferred = 0;
	for (int i = 0; i < 40; i++) {
		if (i + PAGENUM * 40 >= file_count) continue;
		if (navTwoPhase && !(i >= navWinFirst && i < navWinFirst + navWinCount)) { ++navDeferred; continue; }
		navFillSlotBody(dirContents[scrn], i);
		navSlotReady[i] = true;
		progressBarLength += (200/((file_count - (PAGENUM*40)) > 40 ? 40 : (file_count - (PAGENUM*40))));
		if (progressBarLength > 192) progressBarLength = 192;
		// A cached page is bounded memory work. Running the preview/case
		// renderer once per entry postpones the first row frame for no I/O;
		// once per new frame keeps the object moving.
		if (!navFastPage && slotReadCard && HG_GUEST_VALUE(true, !navTransitionHolding())) pageService(false);
		else frameService();
	}
	// Armed even when nothing was deferred, so BOTH arms of the A/B produce a
	// `nav: page phase2` line with the same fields and the control run is a
	// comparison rather than an absence. With deferred=0 every in-range slot is
	// already ready, the streamer finds nothing on its first call and reports
	// `complete` immediately, and navIconUpdate() never takes its placeholder
	// branch - so this costs one log line and changes no behaviour.
	navTwoPhaseArm((u32)navDeferred);
	if (nowLoadingDisplaying) {
		showProgressIcon = false;
		showProgressBar = false;
		progressBarLength = 0;
		// fadeType is NOT conditional on the bar: browseForFile waits on
		// screenFadedOut() straight after this, so skipping it would hang the
		// menu rather than speed it up.
		if (!navTransitionHolding() && !rowUnseen && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) fadeType = false; // Fade to white
	}
	// Load correct icons depending on cursor position. One frame apiece, so the
	// row draws each as it goes up - except while nothing of the row is drawn and
	// no icon goes up: a transition's held picture, or the carry's held row while
	// a drop is renumbered (navCarryRowHeld; the icons go up together when the
	// hold ends). Waited out there, the page's refill after a drop took ~6 frames
	// for nothing (22 with the top screen answering the landing, rig 2026-09-25).
	// Initial Home still shows the paused game; its complete-page gate publishes
	// the prepared row together after every icon and producer is ready.
	const bool iconWait = !navTransitionHolding() && !navCarryRowHeld() && !rowUnseen
	                   && !HG_GUEST_VALUE(homePageStill, homeMenuPreparing());
	// The selected tile's pageService just ran. During a held Recent -> Browse
	// turn, service the background at most once per NEW frame while the other
	// icon banks are queued; five unconditional calls kept the row hidden for
	// many VBlanks without making any of its icons more ready.
	if (restoredBrowseTurn) frameServiceVb = vblankCount;
	auto serviceIcon = [&]() {
		#ifdef HOME_GUEST
		if (navTransitionHolding()) return;
#endif
		if (navFastPage || restoredBrowseTurn) frameService();
		else pageService(iconWait);
	};
	if (CURPOS <= 1) {
		for (int i = 0; i < 5; i++) {
			if (i + PAGENUM * 40 < file_count) {
				serviceIcon();
				pageIcon(i);
			}
		}
	} else if (CURPOS >= 2 && CURPOS <= 36) {
		for (int i = 0; i < 6; i++) {
			if ((CURPOS - 2 + i) + PAGENUM * 40 < file_count) {
				serviceIcon();
				pageIcon(CURPOS - 2 + i);
			}
		}
	} else if (CURPOS >= 37 && CURPOS <= 39) {
		for (int i = 0; i < 5; i++) {
			if ((35 + i) + PAGENUM * 40 < file_count) {
				serviceIcon();
				pageIcon(35 + i);
			}
		}
	}
	if (navTrace()) {
		// 192 so snprintf never truncates ahead of navLog, which itself caps a
		// line at NAVLOG_LEN-2 = 158 and counts any cut in `diag queue
		// truncated=`. Worst case here (four-digit entries, eight-digit
		// microseconds) is 154 characters, so an overflow would be loud rather
		// than silent - but it does not happen at realistic values.
		char note[192];
		// service= is unchanged and still the whole bucket, so the existing
		// parsers keep working; svcObj/svcSnd/svcOther are the V34 split of it.
		const u32 svcTotal = navTicksToUs(pageServiceTicks);
		const u32 svcObj = navTicksToUs(pageServiceObjTicks);
		const u32 svcSnd = navTicksToUs(pageServiceSndTicks);
		const u32 svcOther = svcTotal > svcObj + svcSnd ? svcTotal - svcObj - svcSnd : 0;
		snprintf(note, sizeof(note), "nav: page setup fast=%d holding=%d entries=%d total=%luus service=%luus icons=%luus svcObj=%luus svcSnd=%luus svcOther=%luus",
		    navFastPage, navTransitionHolding(), navPageCount,
		    (unsigned long)navTicksToUs(navTicks() - pageStarted),
		    (unsigned long)svcTotal, (unsigned long)navTicksToUs(pageIconTicks),
		    (unsigned long)svcObj, (unsigned long)svcSnd, (unsigned long)svcOther);
		navLogNote(note);
	}
	navSpanEnd(NavSpanInfoPage);
}

static void pageShoulders() {
	showLshoulder = PAGENUM != 0;
	showRshoulder = file_count > 0 && PAGENUM < (file_count - 1) / 40;
}
// The page line on the upper screen, and the arrows below.
static void refreshShoulders() {
	if (shouldersRendered || gamePreviewOwnsTopScreen()) return;
	pageShoulders();
	// Its own words: an up/down press has put them up already, unless something has been drawn there since.
	const int view = navLibraryRecent();
#ifdef NAV_AHEAD
	navTransitionCorners(view, showLshoulder, showRshoulder);
#endif
	if (ms().theme != TWLSettings::EThemeHBL && !tex().pagerStands(view, tex().pagerKey(showLshoulder, showRshoulder)))
		tex().drawShoulders(showLshoulder, showRshoulder);
	shouldersRendered = true;
}

// The row in another order: order[i] is where the entry that belongs at i stands now. The frame is on the one that belongs at `goal`
// then, or stays on the one it has. Every tile goes to its place beside that one (graphics/navRowDeal.h). What this page has read
// goes with its tile, only what comes from another page is read. The next order may be asked for while the tiles still move. The
// title, the line over it and the bar are the caller's.
static bool navIconUploadsPending(void);
static void navRowReorder(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, const std::vector<int> &order, int goal = -1) {
	auto &row = contents[scrn];
	const int count = row.size(), chosen = PAGENUM * 40 + CURPOS, page = PAGENUM, dev = ms().secondaryDevice;
	if ((int)order.size() != count || chosen >= count) return;
	std::vector<int> place(count);
	for (int i = 0; i < count; ++i) place[order[i]] = i;
	const int target = goal >= 0 && goal < count ? goal : place[chosen], toPage = target / 40;
	const bool another = target != place[chosen];
	constexpr int Reach = NavRowDeal::Reach;
	s8 to[NavRowDeal::Places], from[NavRowDeal::Places];
	auto beside = [](int index, int page, int middle) { return index / 40 == page ? NavRowDeal::near(index - middle) : index < middle ? -Reach : Reach; };
	auto stands = [&](int slot, int page) { return slot >= 0 && slot < 40 && page * 40 + slot < count; };
	// Where the tiles stand now that the order before sent out of sight: one that is still on its way turns round if it comes back.
	static int sent[NavRowDeal::Places];
	static u32 sentIn = 0;
	const bool under = navTransitionDealing() && sentIn == navPageGeneration;
	auto before = [&](int index) -> int { for (int j = 0; under && j < NavRowDeal::Places; ++j) if (sent[j] == index) return NavRowDeal::Leaving + j - Reach; return 0; };
	for (int k = -Reach; k <= Reach; ++k) {
		to[k + Reach] = stands(CURPOS + k, page) ? beside(place[chosen + k], toPage, target) : NavRowDeal::Bare;
		from[k + Reach] = stands(target % 40 + k, toPage) ? beside(order[target + k], page, chosen) : NavRowDeal::Bare;
		if (std::abs(from[k + Reach]) == Reach) if (const int j = before(order[target + k])) from[k + Reach] = j;
	}
	if (another && std::abs(from[Reach]) > 1) {   // from so far away its picture is in the frame at once: until it came the frame stood empty, and with it the row
		for (int k = -Reach; k <= Reach; ++k) if (!to[k + Reach]) to[k + Reach] = k < 0 ? -Reach : Reach;
		from[Reach] = NavRowDeal::Bare;   // at rest in its place; 0 is wherever the tile that stood there has got to
	}
	for (int k = -Reach; k <= Reach; ++k) sent[k + Reach] = std::abs(to[k + Reach]) == Reach ? place[chosen + k] : -1;
	for (int n = 0; n < 6 && navIconUploadsPending(); n++) bgOperations(true);   // of the row that goes
	if (another) {   // for the upper screen it is a step. Last before the row is held: a pass between brings in the case of the tile that is left
		const bool right = target > place[chosen];
		gamePreviewRelease(true); gameCaseLeaveNow(); gameCaseLeave(true, right ? 1 : -1);
#if QUICK_SWAP_MENU || (defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6)
		navHeldStep(right);
#endif
		coverStepped();
	}
	const bool moves = navTransitionDeal(to);
	if (!moves) navCarryRowHold(true);

	s8 slot[40];
	bool folders = false;
	for (int i = 0; i < 40; ++i) {
		const int index = toPage * 40 + i, was = index < count ? order[index] : -1;
		slot[i] = was >= 0 && was / 40 == page && navSlotReady[was % 40] && ms().showBoxArt != 2 ? was % 40 : -1;
		if (was >= 0 && was != index && row[was].isDirectory) folders = true;
	}
	std::vector<DirEntry> next;
	next.reserve(count);
	for (int i : order) next.push_back(std::move(row[i]));
	row.swap(next);
	fileStartPos = 0;
	while (fileStartPos < count && row[fileStartPos].isDirectory) ++fileStartPos;

	sentIn = ++navPageGeneration;
#ifndef HG_PAINTED
	iconNewListing();
#endif
	NavPageAhead::drop();
	navGameForget();
	const SlotOrder slots(slot);
	bannerSlotsInOrder(slots);
	titleSlotsInOrder(slots, slot);
	PAGENUM = toPage; CURPOS = target % 40;
	int missing = 0;
	for (int i = 0; i < 40; ++i) {
		const int index = toPage * 40 + i;
		navSlotReady[i] = slot[i] >= 0;
		navFolderTiles[i] = navBackTiles[i] = false;
		if (index < count) {
			isDirectory[i] = row[index].isDirectory;
			navBackTiles[i] = isDirectory[i] && row[index].name == "..";
			navFolderTiles[i] = isDirectory[i] && (!navBackTiles[i] || navLibraryEnabled());
		}
		if (navSlotReady[i]) continue;
		clearBannerSequence(i);
		if (index < count) ++missing;
	}
	navReorderListing(order.data(), count);   // the same entries: the folder's index is not opened again
	if (!navLibraryRecent()) navFolderPreviewReconcile(row);
	if (folders || toPage != page) {   // a folder's picture is kept by slot too
		NavFolderPreview::resetPage();
		for (int i = 0; i < 40; ++i) if (navSlotReady[i] && isDirectory[i]) navFolderTileFill(row, i);
	}
	recalculateBoxesCount();
	spawnedtitleboxes = std::clamp(count - toPage * 40, 0, 40);
	titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
	titlewindowXdest[dev] = titlewindowXpos[dev] = CURPOS * 5;
	int first, seen;
	navSlotWindow(first, seen);
	for (int i = first; i < first + seen; ++i) {
		if (toPage * 40 + i >= count) continue;
		navEnsureSlot(row, i, false);
		navIconUpdate(row, i);
	}
	if (missing) navTwoPhaseArm(missing);
	reloadIconPalettes();
	for (int n = 0; n < 6 && navIconUploadsPending(); n++) bgOperations(true);   // the tiles come in with their pictures
	navHookChanged();
	boxArtLoaded = false;
	if (another) {
		navHistoryRemember(navHistoryFolder(), navEntryIdentity(row[target]), target);
		navRingCentre(target, count);
#ifdef HOME_GUEST
		homeSelection(row, target);
#else
		waitsSelection(row, target);
#endif
		navObjectAnnounce(row[target].name.c_str(), false);
	}
	if (toPage != page) {   // the arrows stand among the row's sprites: put right after it has moved in, they would stay as they were until it moves again
		pageShoulders(); shouldersRendered = false; refreshShoulders();
	}
	if (moves) navTransitionDealt(from);
	else navCarryRowHold(false);
}

// SELECT, "Sort" (selectMenu()): the row in the order that is in force now. A row of folders alone never changes with it, but
// one that was carried and is not to stay goes back too (`folders`).
static bool navOrderRow(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, bool folders) {
	std::vector<DirEntry> &listing = contents[scrn];
	if (!getcwd(path, PATH_MAX) || CURPOS + PAGENUM * 40 >= (int)listing.size()) return false;
	const std::string folder = path;
	const auto stands = [count = file_count, first = fileStartPos, up = backFound] { file_count = count; fileStartPos = first; backFound = up; recalculateBoxesCount(); return false; };
	int back = 0;
	std::vector<DirEntry> rows;
	if (NavGames::at() == NavGames::At::Folder) {
		back = !listing.empty() && listing.front().name == "..";
		rows.assign(listing.begin() + back, listing.end());
		for (DirEntry &e : rows) e.customPos = false;
		navOrderListing(folder.c_str(), rows);
	} else if (const int letter = NavGames::letter(); !navGamesListing(rows)) {   // the row and a letter are laid as they always are
		if (letter >= 0) { NavGames::goLetter(letter); return stands(); }
		rows = navGamesOwn(listing);
		for (DirEntry &e : rows) e.customPos = false;
		navOrderListing(folder.c_str(), rows);
		navGamesDress(rows);
	}
	if (rows.size() + back != listing.size()) return stands();   // it changed on the card meanwhile
	std::unordered_map<std::string, int> at;
	for (int i = back; i < (int)listing.size(); ++i) at[navEntryIdentity(listing[i])] = i;
	std::vector<int> order(back, 0);
	order.reserve(listing.size());
	for (const DirEntry &e : rows) {
		const auto was = at.find(navEntryIdentity(e));
		if (was == at.end()) return stands();
		order.push_back(was->second); at.erase(was);
	}
	for (int i = back; i < (int)order.size(); ++i) { listing[order[i]].position = rows[i - back].position; listing[order[i]].customPos = rows[i - back].customPos; }
	int first = -1;   // one that was carried and goes back keeps the frame
	for (int i = 0; !folders && first < 0 && i < (int)order.size(); ++i) if (!listing[order[i]].isDirectory) first = i;
	if (folders || navRowHasGames()) navRowReorder(scrn, contents, order, first);
	// The folders stand, but what looks out of them is in the new order too.
	if (!hasFolder(listing)) return true;
	NavFolderPreview::resetPage();
	for (int i = 0; i < 40; ++i) if (navSlotReady[i] && isDirectory[i]) navFolderTileFill(listing, i);
	boxArtLoaded = false;
	return true;
}

// The row stands as it stood when Sort began: the frame goes back to the game it was on.
static void navOrderBack(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, const std::string &game) {
	const auto &row = contents[scrn];
	std::vector<int> as(row.size());
	int goal = -1;
	for (int i = 0; i < (int)row.size(); ++i) { as[i] = i; if (goal < 0 && navEntryIdentity(row[i]) == game) goal = i; }
	if (goal >= 0 && goal != PAGENUM * 40 + CURPOS) navRowReorder(scrn, contents, as, goal);
}

static bool previousPage(SwitchState scrn, const vector<vector<DirEntry>> &dirContents) {
	if (CURPOS == 0 && !showLshoulder) {
		snd().playWrong();
		return false;
	}
	// No page before this one: the row glides to its first tile. It used to fade
	// the whole screen to white and back for a move inside the same page.
	if (!showLshoulder && movingApp == -1 && ms().theme == TWLSettings::EThemeDSi) {
		snd().playSwitch(55);
		moveCursor(false, dirContents[scrn], 0xFFFF, 0, true, 0);
		return false;
	}
	navSpanBegin(NavSpanPageFlip);
	navTwoPhaseBegin();   // the press the two-phase report measures from
	navFastFade = navEnabled() && ms().theme == TWLSettings::EThemeDSi;

	if (showLshoulder) { gameCaseLeave(true, -1); coverStepped(); navTransitionBegin(false, -1, true); NavPageAhead::leave(dirContents[scrn], PAGENUM - 1); }
	snd().playSwitch(55);
	if (!navTransitionHolding() && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
		navSpanBegin(NavSpanFadeOut);
		fadeType = false; // Fade to white
		for (int i = 0; i < 6; i++) {
			bgOperations(true);
		}
		navSpanEnd(NavSpanFadeOut);
	}
	if (showLshoulder)
		PAGENUM -= 1;
	CURPOS = 0;
	titleboxXdest[ms().secondaryDevice] = 0;
	titlewindowXdest[ms().secondaryDevice] = 0;
	titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice];
	titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice];
	if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) whiteScreen = true;
	if (ms().showBoxArt && !gameCaseOnStage() && !navObjectOnStage())   // what stands there leaves by its own motion: cleared, it was gone and there again (Home draws its way)
		clearBoxArt(); // Clear box art
	boxArtLoaded = false;
	bannerTextShown = false;
	rocketVideo_playVideo = true;
	shouldersRendered = false;
	currentBg = 0;
	showSTARTborder = false;
	stopSoundPlayed = false;
	clearText();
	updateText(false);
	navDeferSaveSettings();
	if (showLshoulder) {
		displayNowLoading();
	} else {
		// Load correct icons depending on cursor position
		if (CURPOS <= 1) {
			for (int i = 0; i < 5; i++) {
				if (i + PAGENUM * 40 < file_count) {
					bgOperations(true);
					navIconUpdate(dirContents[scrn], i);
				}
			}
		} else if (CURPOS >= 2 && CURPOS <= 36) {
			for (int i = 0; i < 6; i++) {
				if ((CURPOS - 2 + i) + PAGENUM * 40 < file_count) {
					bgOperations(true);
					navIconUpdate(dirContents[scrn], CURPOS - 2 + i);
				}
			}
		} else if (CURPOS >= 37 && CURPOS <= 39) {
			for (int i = 0; i < 5; i++) {
				if ((35 + i) + PAGENUM * 40 < file_count) {
					bgOperations(true);
					navIconUpdate(dirContents[scrn], 35 + i);
				}
			}
		}
		whiteScreen = false;
		fadeType = true; // Fade in from white
	}
	recalculateBoxesCount();
	if (!showLshoulder) navSpanEnd(NavSpanPageFlip);   // else: ends when the new page is up
	return showLshoulder;
}

static bool nextPage(SwitchState scrn, const vector<vector<DirEntry>> &dirContents) {
	if (CURPOS == (file_count - 1) - PAGENUM * 40 && !showRshoulder) {
		snd().playWrong();
		return false;
	}
	// No page after this one: the row glides to its last tile.
	if (!showRshoulder && movingApp == -1 && ms().theme == TWLSettings::EThemeDSi) {
		snd().playSwitch(200);
		moveCursor(true, dirContents[scrn], 0xFFFF, 0, true, last_used_box);
		return false;
	}
	navSpanBegin(NavSpanPageFlip);
	navTwoPhaseBegin();   // the press the two-phase report measures from
	navFastFade = navEnabled() && ms().theme == TWLSettings::EThemeDSi;

	if (showRshoulder) { gameCaseLeave(true, 1); coverStepped(); navTransitionBegin(false, 1, true); NavPageAhead::leave(dirContents[scrn], PAGENUM + 1); }
	snd().playSwitch(200);
	if (!navTransitionHolding() && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
		navSpanBegin(NavSpanFadeOut);
		fadeType = false; // Fade to white
		for (int i = 0; i < 6; i++) {
			bgOperations(true);
		}
		navSpanEnd(NavSpanFadeOut);
	}
	if (showRshoulder) {
		PAGENUM += 1;
		CURPOS = 0;
		titleboxXdest[ms().secondaryDevice] = 0;
		titlewindowXdest[ms().secondaryDevice] = 0;
	} else {
		CURPOS = (file_count - 1) - PAGENUM * 40;
		if (CURPOS < 0) CURPOS = 0;
		titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
		titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
	}
	titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice];
	titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice];
	if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) whiteScreen = true;
	if (ms().showBoxArt && !gameCaseOnStage() && !navObjectOnStage())   // what stands there leaves by its own motion: cleared, it was gone and there again (Home draws its way)
		clearBoxArt(); // Clear box art
	boxArtLoaded = false;
	bannerTextShown = false;
	rocketVideo_playVideo = true;
	shouldersRendered = false;
	currentBg = 0;
	showSTARTborder = false;
	stopSoundPlayed = false;
	clearText();
	updateText(false);
	navDeferSaveSettings();
	if (showRshoulder) {
		displayNowLoading();
	} else {
		// Load correct icons depending on cursor position
		if (CURPOS <= 1) {
			for (int i = 0; i < 5; i++) {
				if (i + PAGENUM * 40 < file_count) {
					bgOperations(true);
					navIconUpdate(dirContents[scrn], i);
				}
			}
		} else if (CURPOS >= 2 && CURPOS <= 36) {
			for (int i = 0; i < 6; i++) {
				if ((CURPOS - 2 + i) + PAGENUM * 40 < file_count) {
					bgOperations(true);
					navIconUpdate(dirContents[scrn], CURPOS - 2 + i);
				}
			}
		} else if (CURPOS >= 37 && CURPOS <= 39) {
			for (int i = 0; i < 5; i++) {
				if ((35 + i) + PAGENUM * 40 < file_count) {
					bgOperations(true);
					navIconUpdate(dirContents[scrn], 35 + i);
				}
			}
		}
		whiteScreen = false;
		fadeType = true; // Fade in from white
	}
	recalculateBoxesCount();
	if (!showRshoulder) navSpanEnd(NavSpanPageFlip);   // else: ends when the new page is up
	return showRshoulder;
}

#if defined(HOME_GUEST) && HOME_WRITES   // the work on files and its questions: never while something moves, and room is short here
#pragma GCC push_options
#pragma GCC optimize("Os")
#endif
// The menu's settings; a Home that may not write them leaves a note (homeNotes.h). Not kept: the wrong sound, and the question stays.
static bool keepDefaultFolder(const std::string &folder) {
#ifdef HOME_GUEST
	if (HG_WRITE_VALUE(false, true)) {
		if (!HomeNotes::keepFolder(ms().secondaryDevice, folder)) { snd().playWrong(); return false; }
		ms().defaultRomfolder[ms().secondaryDevice] = folder;
	} else
#endif
	{
		const std::string before = std::exchange(ms().defaultRomfolder[ms().secondaryDevice], folder);
		if (!ms().saveSettings() && !ms().saveSettings()) { ms().defaultRomfolder[ms().secondaryDevice] = before; snd().playWrong(); return false; }   // a write that failed once is no news
	}
	snd().playLaunch();
	return true;
}

// Opens a message box prompt to set/clear the default directory.
bool setDefaultDirectory(std::string_view directory_path)
{
	// Explicit pad ownership:
	// this loop scans the pad itself, so the key catcher must hand it over
	// and take it back re-synced, however few frames this lasts.
	NavDialogInput dialogInput(NavArb::CtxDialog);
	if (ms().kioskMode || !navFoldersShown())
		return false;

	if (ms().theme == TWLSettings::EThemeSaturn) {
		snd().playStartup();
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		currentBg = 1;
		displayGameIcons = false;
		fadeType = true;

		clearText();
		updateText(false);

		while (!screenFadedIn()) { bgOperations(true); }
		dbox_showIcon = false;

		printLarge(false, 0, 104, directory_path, Alignment::center);
	} else {
		dbox_showIcon = false;
		showdialogbox = true;

		clearText();
		updateText(false);

		/* Entrance is awaited by the first complete text publication. */

		dbox_showIcon = false;
		showdialogbox = true;

		printLarge(false, 0, 32, directory_path, Alignment::center);
	}

	int yPos = (ms().theme == TWLSettings::EThemeSaturn ? 30 : 98);

	std::string *str;
	bool alreadyDefault, noDefaultDir;
	noDefaultDir = ms().defaultRomfolder[ms().secondaryDevice] == "null";

	if (ms().defaultRomfolder[ms().secondaryDevice] != directory_path)
	{
		str = &STR_DEFAULT_DIR_SET;
		alreadyDefault = false;
	}
	else
	{
		str = &STR_DEFAULT_DIR_ALREADY;
		alreadyDefault = true;
	}

	printSmall(false, 0, yPos - ((calcSmallFontHeight(*str) - smallFontHeight()) / 2), *str, Alignment::center, FontPalette::dialog);
	if (!sys().isRegularDS()) {
		yPos = (ms().theme == TWLSettings::EThemeSaturn ? 96 : 64)-8;
		printSmall(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 96 : 64)-8, ms().secondaryDevice ? STR_LOCATION_SLOT_1 : (ms().showMicroSd ? STR_LOCATION_MICRO_SD : STR_LOCATION_SD), Alignment::center);
	}

	// The answers with the question: they came 90 passes behind it, four seconds with a case turning above, and X did nothing until then.
	if (!alreadyDefault)
		printSmall(false, 0, 160-16, STR_X_SET_DEFAULT_DIR, Alignment::center, FontPalette::dialog);
	std::string btn = (noDefaultDir ? "" : STR_Y_DISABLE + "    ") + STR_B_BACK;
	printSmall(false, 0, 160, btn, Alignment::center, FontPalette::dialog);
	updateText(false);
	int pressed = 0;
	while (true) {
		dialogInput.shown();
		pressed = dialogInput.take();
		updateBoxArt();
		bgOperations(true);

		// Back
		if (pressed == NavArb::ActDialogCancel) {
			snd().playBack();
			break;
		}
		// Clear default dir and save settings
		else if (!noDefaultDir && pressed == NavArb::ActDialogAlt) {
			if (!keepDefaultFolder("null")) continue;
			break;
		}
		// Set default dir and save settings
		else if (!alreadyDefault && (pressed == NavArb::ActDialogDontShow)) {
			if (!keepDefaultFolder(std::string(directory_path))) continue;
			break;
		}
	}

	if (ms().theme == TWLSettings::EThemeSaturn) {
		fadeType = false;	   // Fade to black
		for (int i = 0; i < 25; i++) {
			bgOperations(true);
		}
		clearText();
		updateText(false);
		currentBg = 0;
		displayGameIcons = true;
		fadeType = true;
		if (ms().theme == TWLSettings::EThemeSaturn) snd().playStartup();
	} else {
		clearText();
		updateText(false);
		for (int i = 0; i < 15; i++) { bgOperations(true); }

		if (ms().theme == TWLSettings::EThemeHBL) {
			dbox_showIcon = false;
		}
		showdialogbox = false;
	}

	return true;
}

// ---------------------------------------------------------------------------
// Reordering (owner decisions 2026-09-22). The rules are in navFolderOrder.h
// and are host-tested there; what is here is only how they look and sound.
// ---------------------------------------------------------------------------

// Decision 7: an order that cannot be saved says so, briefly, where the title
// goes - about two seconds, or until a key after the first half second.
static void navOrderNotice(const char *what, const char *after) {
    // Result lane under the bar. No nested pad loop, wait, or swallowed key.
    if (!hudNotice(0x201, what, after, HUD_P2, true))
        navLogNote("nav: order notice queue full; result retained in the operation log");
}

// An action that cannot be taken here answers with the wrong-answer sound and
// one plain line (lane L: never a dead button). The sound goes with the press;
// the line is the pill under the bar - no dialog, no wait, no swallowed key. A
// line is at most two rows of 24 letters (navHudNotice.cpp). Outside the
// library view there is no pill: the sound alone.
namespace NavRefusal {
enum Line { None, Back, Recent, Kiosk, HideOff, Fixed, Stays, Front, Letter, Nothing };
}
static void navRefuse(NavRefusal::Line line) {
	if (line == NavRefusal::None) return;
	snd().playWrong();
	if (!navLibraryEnabled()) return;
	const char *first = nullptr, *second = nullptr;
	switch (line) {
	case NavRefusal::Recent: first = "Recently played"; second = "can't be sorted"; break;
	case NavRefusal::HideOff: first = "Hiding and deleting are"; second = "turned off in Settings"; break;
	case NavRefusal::Fixed: first = "You can't add games"; second = "to this folder"; break;
	case NavRefusal::Front: first = "Folders always come"; second = "before games"; break;
	case NavRefusal::Letter: first = "This folder is always"; second = "sorted by name"; break;
	default: return;   // the sound says enough: the Back tile, a kiosk, a folder that stays, and nothing under the cursor to name
	}
	hudNotice(0x210 + line, first, second, HUD_P1, false);
}

// A destructive choice is never selected on entry. The prompt owns the pad
// only after its opening animation, so a drop's tail cannot confirm deletion.
static int navFileOpsQuestion(const std::string &message, const std::string &action = {}, const std::string &hide = {}, const std::string &detail = {},
                              const char16_t *close = nullptr, bool byX = false) {   // byX: X is the answer, 3
	NavDialogInput dialogInput(NavArb::CtxDialog);
	navInputEnable(false);
	dbox_showIcon = false;
	showdialogbox = true;
	/* Entrance is awaited by the first complete text publication. */
	int selected = 0;
	const int count = 1 + !action.empty() + !hide.empty();
	if (count == 1 && !byX) snd().playWrong(); // a refusal, not a confirmation choice (and with X there is a way on: no cross, which would stand in the long row of keys)
	// A choice list prints no control row; the sheet's strip names its keys.
	if (!close) close = u"\uE001 Close";
	NavFooterSheetRow footerRow(count > 1 ? u"\uE001 Cancel  \uE000 OK  \uE07D Choose" : close);
	std::vector<std::string> choices{STR_FO_CANCEL};
	if (!action.empty()) choices.push_back(action);
	if (!hide.empty()) choices.push_back(hide);
	const unsigned detailStart = vblankCount;
	for (;;) {
		clearText();
		// Keep the complete copy until the shared measured pass sees the detail
		// and choice rows. Pre-wrapping here discarded words before fitting.
        printSheetBody(false, 18, 32, detail.empty() ? 108 : 84, message, vblankCount-detailStart);
		// FEATURE: NAV_FILE_OPS_GAME_TITLES. Raw names are secondary only when
		// another game in that folder has the same displayed title. Long names
		// scroll within this smaller line so the full filename remains available.
		for (size_t at = 0, line = 0; at < detail.size() && line < 2; ++line) {
			const auto end = detail.find('\n', at);
			const auto full = FontGraphic::utf8to16(detail.substr(at, end == detail.npos ? detail.npos : end-at));
			const auto shown = NavGameTitle::window(full, vblankCount-detailStart,
			    [](std::u16string_view s) { return calcCompactSheetFontWidth(s); });
			printCompact(false, 18, 88 + int(line)*compactSheetFontHeight(), shown, Alignment::left, FontPalette::dialog);
			if (end == detail.npos) break;
			at = end + 1;
		}
		// A sheet that only says something has no list: there is nothing to
		// cancel, and the strip names the way on ("B Close", "A Restart").
		if (count > 1) for (int i = 0; i < count; ++i)
			printSmall(false, 18, 112 + 20 * i, (i == selected ? "> " : "  ") + choices[i], Alignment::left, FontPalette::dialog);
		else if (!navFooterEnabled()) printSmall(false, 0, 160, close, Alignment::center, FontPalette::dialog);   // a look without the strip
		updateText(false);
		dialogInput.shown();
		bgOperations(true);
		const unsigned intent = dialogInput.take();
		if (intent == NavArb::ActDialogCancel) { selected = 0; break; }
		if (intent == NavArb::ActDialogUp) selected = (selected + count - 1) % count;
		if (intent == NavArb::ActDialogDown) selected = (selected + 1) % count;
		if (byX) { if (intent == NavArb::ActDialogDontShow) { selected = 3; break; } continue; }
		if (intent == NavArb::ActDialogOk) { navFileOpsConfirmVb = vblankCount; break; }
	}
	showdialogbox = false;
	clearText(); updateText(false);
	bannerTextShown = false;
	return selected;
}

// The hide/delete prompt for a game (lane L, STATES.md section 6): one sheet,
// two screens.
//
// Screen 1 names the game and lists Hide (or Show) first and selected, then
// "Delete..." when the build and the folder allow it. B leaves; there is no
// Cancel row to scroll past.
//
// Screen 2 says what a delete does and takes it only from A held for about a
// second, shown as a bar that fills. The rules of the hold are
// navHoldConfirm.h's (a fresh press, no adding up, no other key, no stall).
// Here: any other key, a touch or a Power tap closes the whole prompt; so does
// the lid, on either screen (bgOperations() sleeps on it inside one pass, which
// the pass's length gives away); and the hold is read from the console's own
// pad (keysCurrent()), never from the keys a hook adds. A dialog is never
// handed a remote press either (navDialogTake() scans the pad itself).
// Returns 0: nothing, 1: delete, 2: hide or show.
SELDOM static int navHideDeletePrompt(const std::string &title, const std::string &detail, const std::string &hideWord, bool offerDelete, bool forGood) {
	constexpr int HoldFrames = NavHoldConfirm::HoldFrames, BarY = 136, BarH = 9;
	// The 3DS skin's sheet is narrower than the DSi skin's: keep clear of its edge.
	const int TextX = ms().theme == TWLSettings::ETheme3DS ? 28 : 18, BarX = TextX, BarW = 256 - 2 * TextX;
	constexpr u32 OtherKeys = KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_START | KEY_SELECT | KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_TOUCH;
	NavDialogInput dialogInput(NavArb::CtxDialog);
	navInputEnable(false);
	dbox_showIcon = false;
	showdialogbox = true;
	std::vector<std::string> rows{hideWord};
	if (offerDelete) rows.push_back(forGood ? STR_FO_DELETE_MORE : STR_FO_DELETE);
	const int count = int(rows.size());
	// The key hint sits in the strip at the sheet's foot on the DSi skin. The
	// other skins have no strip: there it is a line of the sheet.
	const bool strip = ms().theme == TWLSettings::EThemeDSi;
	std::u16string hint = count > 1 ? u"\uE001 Cancel  \uE000 OK  \uE07D Choose" : u"\uE001 Cancel  \uE000 Select";
	std::unique_ptr<NavFooterSheetRow> footer;
	if (strip) footer = std::make_unique<NavFooterSheetRow>(hint);
	// The question names the game. A very long title is cut there (the first
	// screen shows it whole), so that what a delete does is always on the same
	// page as the question and never a page turn away.
	std::u16string sure = FontGraphic::utf8to16(STR_FO_DELETE_SURE), named = FontGraphic::utf8to16(title);
	if (named.size() > 56) named = named.substr(0, 53) + u"...";
	if (const auto at = sure.find(u"%s"); at != sure.npos) sure.replace(at, 2, named);
	bool holding = false;
	int selected = 0, result = 0;
	NavHoldConfirm::State hold;
	unsigned shownAt = vblankCount, lastVb = vblankCount;
#if MENU_POWER_TAP_REPLY
	bool powerWas = powerReplyActive();
#endif
	for (;;) {
		if (navInputLidClosed()) break;   // before bgOperations() sleeps on it
		clearText();
		if (holding) printSheetBody(false, TextX, 32, detail.empty() ? 108 : 84, sure, vblankCount - shownAt);
		else printSheetBody(false, TextX, 32, detail.empty() ? 108 : 84, title, vblankCount - shownAt);
		for (size_t at = 0, line = 0; at < detail.size() && line < 2; ++line) {
			const auto end = detail.find('\n', at);
			const auto full = FontGraphic::utf8to16(detail.substr(at, end == detail.npos ? detail.npos : end - at));
			const auto shown = NavGameTitle::window(full, vblankCount - shownAt,
			    [](std::u16string_view s) { return calcCompactSheetFontWidth(s); });
			printCompact(false, TextX, 88 + int(line) * compactSheetFontHeight(), shown, Alignment::left, FontPalette::dialog);
			if (end == detail.npos) break;
			at = end + 1;
		}
		if (!strip) printSmall(false, 256 - TextX, 160, hint, Alignment::right, FontPalette::dialog);
		if (!holding) {
			for (int i = 0; i < count; ++i)
				printSmall(false, TextX, 112 + 20 * i, (i == selected ? "> " : "  ") + rows[i], Alignment::left, FontPalette::dialog);
			updateText(false);
		} else {
			printSmall(false, BarX, 116, STR_FO_HOLD_DELETE, Alignment::left, FontPalette::dialog);
			// The bar goes into the text page after the words are drawn and before
			// the page is published: an outline, filled from the left as A is held.
			updateText(false, false);
			const u8 ink = u8(4 * int(FontPalette::dialog) + 3);
			const int fill = hold.bar * (BarW - 4) / HoldFrames;
			for (int y = 0; y < BarH; ++y)
				for (int x = 0; x < BarW; ++x) {
					const bool edge = y == 0 || y == BarH - 1 || x == 0 || x == BarW - 1;
					const bool inside = y >= 2 && y < BarH - 2 && x >= 2 && x < 2 + fill;
					if (edge || inside) FontGraphic::textBuf[0][(BarY + y) * 256 + BarX + x] = ink;
				}
			fontTextTouched(false);
			navPresentTextIfChanged();
		}
		dialogInput.shown();
		const unsigned passVb = vblankCount;
		bgOperations(true);
		const unsigned intent = dialogInput.take();
		if (int(vblankCount - passVb) > NavHoldConfirm::AwayFrames) break;   // the menu slept: nothing is asked across a closed lid
		if (!holding) {
			if (intent == NavArb::ActDialogCancel) { snd().playBack(); break; }
			if (intent == NavArb::ActDialogUp) selected = (selected + count - 1) % count;
			if (intent == NavArb::ActDialogDown) selected = (selected + 1) % count;
			if (intent == NavArb::ActDialogOk) {
				if (selected == 0 || !forGood) { result = selected ? 1 : 2; navFileOpsConfirmVb = vblankCount; break; }
				holding = true;
				hold = NavHoldConfirm::State();
				shownAt = lastVb = vblankCount;
				hint = u"\uE001 Cancel";
				footer.reset();
				if (strip) footer = std::make_unique<NavFooterSheetRow>(hint);
			}
			continue;
		}
		const u32 raw = keysCurrent();
		bool powerTapped = false;
#if MENU_POWER_TAP_REPLY
		const bool powerNow = powerReplyActive();
		powerTapped = powerNow && !powerWas;
		powerWas = powerNow;
#endif
		const int frames = int(vblankCount - lastVb);
		lastVb = vblankCount;
		const auto held = hold.step((raw & KEY_A) != 0, raw & OtherKeys, frames, dboxStopped);
		if (held == NavHoldConfirm::Result::Waiting) navThingsHold(hold.held, NavHoldConfirm::HoldFrames);
		if (held == NavHoldConfirm::Result::Confirmed) { result = 1; navFileOpsConfirmVb = vblankCount; break; }
		if (held == NavHoldConfirm::Result::Left || intent == NavArb::ActDialogCancel || powerTapped) { snd().playBack(); break; }
	}
	footer.reset();
	showdialogbox = false;
	clearText(); updateText(false);
	bannerTextShown = false;
	return result;
}

static int navFileOpsQuestion(const NavFileOps::Refusal &refusal, const std::string &action = {}, const std::string &hide = {});
#if defined(HOME_GUEST) && !HOME_WRITES
static inline bool navOpenStands(const std::string &) { return false; }
#else
#ifdef HOME_GUEST
static bool homeCloseFirst(bool inside, bool answered = false);
#endif
// A game that is still open can not be moved, renamed, hidden or deleted, nor a folder that holds one: it could not go on any more. The page says which, its deed closes
// it (or all that lie in that folder), and nothing else happens: the row stands as it was, and the change can be asked for again.
static void navCloseFirst() {
	auto open = NavFileMenu::openHere();
	const bool inside = NavFileMenu::openInside();
	const bool one = std::all_of(open.begin(), open.end(), [&](const HomeOpenGame &g) { return NavFileOps::samePath(g.game, open[0].game); });   // (also twice, with two saves)
#ifdef HOME_GUEST
	// The one Home stands over goes last, for its ending is seen. By itself it is asked about as ever; where it can not be closed from here there is only the sentence.
	const bool held = std::any_of(open.begin(), open.end(), [](const HomeOpenGame &g) { return !g.number; });
	if (held && (open.size() == 1 || !homeMenuSwitchAvailable())) {
		if (!homeCloseFirst(inside)) navFileOpsQuestion(navFileOpsSay(NavFileOps::refuse(NavFileOps::Why::Busy, NavFileOps::nameOf(homeMenuPausedGameInfo()->ndsPath))));
		return;
	}
#endif
	std::string name = one ? NavFileMenu::openTitle(open[0]) : std::to_string(open.size());
	std::replace(name.begin(), name.end(), '\n', ' ');
	snd().playSelect();
	int said = PAGE_FILES(one ? pageFirst(name, inside, {}, {}) : pageSay(inside ? Say::FirstAllIn : Say::FirstAll, name));
	if (said < 0) {
		const std::string says = one ? navFileOpsSay(NavFileOps::refuse(NavFileOps::Why::Busy, name)) : replaceAll(STR_WHY_BUSY_MANY, "%s", name);
		said = navFileOpsQuestion(says, {}, {}, inside ? one ? STR_ASK_FIRST_IN : STR_WHY_BUSY_MANY_IN : STR_CLOSE_UNSAVED, u"\uE002 Close without saving   \uE001 Back", true) == 3;
	}
	if (said != 1) return;
	bool closed = true;
	for (const auto &g : open) if (HG_GUEST_VALUE(true, g.number)) closed = NavFileMenu::closeOpen(g) && closed;
	if (!closed) { navFileOpsQuestion(NavFileOps::refuse(NavFileOps::Why::CardError)); return; }
#ifdef HOME_GUEST
	if (held) homeCloseFirst(inside, true);
#endif
}
// Is this an open game (or its save), or a folder that holds one? Asked before a page of its own opens for the change. Said, and true.
static bool navOpenStands(const std::string &path) {
	if (NavFileMenu::openHere(path).empty()) return false;
	navCloseFirst();
	return true;
}
bool navOpenHolds(const std::string &path) { return !NavFileMenu::openHere(path).empty(); }      // for a folder's page (pageFolderMenu.cpp)
#endif
static int navFileOpsQuestion(const NavFileOps::Refusal &refusal, const std::string &action, const std::string &hide) {
#if !defined(HOME_GUEST) || HOME_WRITES
	if (refusal.why == NavFileOps::Why::Busy && !NavFileMenu::openHere().empty()) { navCloseFirst(); return 0; }
#endif
	if (const int said = PAGE_FILES(pageWhy(refusal), -1, true); said >= 0) return said;
	return navFileOpsQuestion(navFileOpsSay(refusal), action, hide, refusal.detail);
}

// A change that can neither be finished nor undone from here. Nothing may
// write to the card before the start-up recovery has looked at it, so the only
// way on is a restart, and the menu makes it: the line stays up until a key,
// then the console restarts the way a POWER tap always did, with nothing
// saved on the way out. (Before lane L this was an endless loop entered after
// the line had closed: a blank, frozen menu.)
[[noreturn]] static void navRestartConsole() {
#if MENU_POWER_TAP_REPLY
	powerReplyLeaving();
#endif
	controlTopBright = true;
	fadeType = false;
	snd().fadeOutStream();
	for (int i = 0; i < 40; i++) bgOperations(true);
	snd().stopStream();
	launchWaitForKeysUp();   // nothing held reaches the next start
	fifoSendValue32(FIFO_USER_02, 1);
	for (;;) swiWaitForVBlank();
}

[[noreturn]] static void navFileOpsRestartToFinish() {
#ifdef WIDE_TILES
	TilePages::drop();
#endif
	if (PAGE_FILES(pageSay(Say::Restart), -1, true) < 0)
		navFileOpsQuestion(navFileOpsSay(NavFileOps::refuse(NavFileOps::Why::Unfinished)), {}, {}, {}, u"\uE000 Restart");
	navLogNote("nav: file change unfinished; restarting for the start-up recovery");
#ifdef HOME_GUEST
	homeThenAsk(HOME_THEN_ONLY_COME);   // the whole menu puts it right as it starts, and says so
#if defined(HOME_GUEST_HW) && HOME_WRITES
	// A game is held: Home itself starts anew, out of what is on the card, and puts it right (navFileOpsRecover). The game waits on.
	if (!homeMenuStayed()) {
		const int at = CURPOS + PAGENUM * 40;
		const uint32_t tile = homeRow && at < (int)homeRow->size() ? homeThenTile((*homeRow)[at]) : 0;
		coverJobDrop(); gamePreviewRelease(true); gameSfxRelease();
		homeSoundFadeOut();
		controlTopBright = true; fadeType = false; fadeSleep = true;   // to black at once: the new one begins there
		for (int i = 0; i < 33; i++) bgOperations(true);
		for (;;) { homeMenuReopen(tile, true); swiWaitForVBlank(); }   // refused only while the way back to the game is under way
	}
#endif
#endif
	navRestartConsole();
}

// A start that came back: the screens return from the white it faded to, and it is said.
static void navStartFailedBack(const char *line) {
	navLogNote(line);
#ifndef HOME_GUEST
	homePaperEnd();
#endif
	whiteScreen = false;
	controlTopBright = true;
	fadeType = true;
	for (int i = 0; i < 30; i++) bgOperations(true);
}
[[maybe_unused]] static void navSystemMenuFailed() {
	const char *const line = "Couldn't open the DSi Menu.\nRestart your DSi to open it.";
	navStartFailedBack(line);
	if (PAGE_SHOW(pageSay(Say::DsiMenu), -1, true) < 0) navFileOpsQuestion(line, {}, {}, {}, u"\uE000 Restart");
	fadeType = false;
	for (int i = 0; i < 40; i++) bgOperations(true);
}

#ifndef HOME_GUEST
[[noreturn]] static void navNoSwitch(bool old) {
	navStartFailedBack("Couldn't switch to the other menu");
#ifdef WIDE_TILES
	if (pageShow(pageNoSwitch(old), -1, true) < 0)
#endif
	navFileOpsQuestion("Couldn't switch to TWiLight Menu++.", {}, {}, {}, u"\uE000 Restart");
	navRestartConsole();
}
#endif
[[noreturn]] static void navStartFailed(const char *what, int err) {
	char line[160];
	snprintf(line, sizeof(line), NAV_REFUSES && err == LAUNCH_REFUSED ? "Couldn't open %s.\n(Error %d)\nTry turning your DSi off and on."
	         : "Couldn't open %s.\nYour SD card may be missing\na file. (Error %d)", what, err);
	navStartFailedBack(line);
#ifdef WIDE_TILES
	Say page = Say::Count;
	for (const auto &[of, say] : {std::pair("the manual", Say::NoManual), {"Settings", Say::NoSettings}, {"the classic menu", Say::NoClassic}, {"the game card", Say::NoGameCard}}) if (!strcmp(what, of)) page = say;
	if (page == Say::Count || pageShow(pageNoStart(page, err, NAV_REFUSES && err == LAUNCH_REFUSED), -1, true) < 0)
#endif
	navFileOpsQuestion(line, {}, {}, {}, u"\uE000 Restart");
	navRestartConsole();
}

static bool navFileOpsReadEntry(const std::string &p, DirEntry &entry, bool &visible) {
	struct stat st;
	visible = false;
	if (stat(p.c_str(), &st) != 0) return errno == ENOENT;
	entry.name = NavFileOps::nameOf(p);
	entry.isDirectory = S_ISDIR(st.st_mode);
	entry.fileSize = st.st_size;
	entry.fatTime = st.st_mtime;
	const int attr = ms().showHidden ? 0 : FAT_getAttr(p.c_str());
	if (attr < 0) return false;
	visible = !NavListing::hiddenFromRow(entry.name.c_str(), attr, ms().showHidden)
	    && !NavListing::startsTheCard(NavFileOps::parentOf(p).c_str(), entry.name.c_str(), entry.isDirectory, ms().showHidden)
	    && NavListing::listedInRow(entry.name.c_str(), entry.isDirectory, navFoldersShown(), navActiveExtensionList);
	if (visible && NavListing::isMegaDriveName(entry.name.c_str())) {
		bool readError = false;
		visible = NavListing::megaDriveHeaderAccepted(p.c_str(), &readError);
		if (readError) return false;
	}
	return true;
}

static void navFileOpsRowsCommitted(const NavFileOps::Plan &plan) {
	navFileOpsRowsOk = navFileOpsRowsFollow(navFileOpsRows, plan, navFileOpsReadEntry) && navFileOpsRowsOk;
}

// The title panel and the words drawn for it (updateText(false, false)) reach the screen in one frame, with the sprites
// currentBg has just changed. Those are drawn by the VBlank handler and shown a frame later; the panel's picture and a page of
// text are shown at the VBlank after they are handed over: so that VBlank first, then both. What can be done before it is: the
// words are laid on their page meanwhile and handed over with the panel. After it, the two took longer than a frame when a tile
// had just come down, and the panel stood empty for one.
static void navPanelWithText() {
	const u32 at = vblankCount;
	navTextHold(true);
	navPresentTextIfChanged();
	while (vblankCount == at) swiWaitForVBlank();
	navBottomBgService();
	navTextHold(false);
	navFxService();   // the lift's cue goes with its first frame
}

static bool navFileOpsQueue(const NavFileOps::Outcome &out, const std::string &select,
                           const std::vector<DirEntry> &row, const std::vector<DirEntry> *origin = nullptr) {
	HG_UNWRITTEN_RETURN(false); // Refuse before queueing or promising a landing.
	if (out.refusal) {
		const auto message = navFileOpsSay(out.refusal);
		if (!message.empty()) navFileOpsQuestion(out.refusal);
		return false;
	}
	if (!navFileOpsBegin(out)) return false;
	navFileOpsRows.clear();
	navFileOpsRowsOk = true;
	navFileOpsSucceeded = false;
	const std::string cwd = getcwd(path, PATH_MAX) ? path : "";
	for (const auto &folder : {out.plan.from, out.plan.to}) {
		std::vector<DirEntry> kept;
		NavListingCache::Meta meta;
		if (NavListingCache::restore(folder.c_str(), navListingSignature(folder.c_str(), navActiveExtensionList), kept, meta))
			navFileOpsRows.keep(folder, kept);
	}
	navFileOpsRows.keep(cwd, NavGames::at() == NavGames::At::Row ? navGamesOwn(row) : row);
	if (origin && !NavFileOps::samePath(out.plan.from, cwd)) {
		// The UP carry's socket is virtual until the journal commits. Its
		// origin row is real, and is updated too for the next Enter/Back.
		auto *current = navFileOpsRows.find(cwd);
		current->entries.erase(std::remove_if(current->entries.begin(), current->entries.end(),
		    [&](const DirEntry &e) { return e.name == out.plan.name; }), current->entries.end());
		navFileOpsRows.keep(out.plan.from, *origin);
	}
	NavUndo::queued(out.plan, navFileOpsRows, navOrderStore);
	navFileOpsPrepared = false;
	navFileOpsProgress = NavUndo::quietly() || navBurstShows(out.plan) || out.plan.op == NavFileOps::Op::CreateFolder || out.plan.op == NavFileOps::Op::Rename ? STR_FO_WORKING : "";   // "": it is to be said (a new folder is seen, and so is a new name: nothing is "moving")
	navFileOpsSelect = select;
	navFileOpsStands = out.plan.op == NavFileOps::Op::Rename ? navObjectIdentity(out.plan.name.c_str()) : 0;
	gamePreviewRelease();
	if (navBurstShows(out.plan)) {   // its name stands until it is gone
		gameCaseOutline();
		if (out.plan.op == NavFileOps::Op::PutBack) { gameCaseLeave(); navObjectRelease(); }   // what stands there makes room at once: another thing comes
		if (const size_t at = CURPOS + PAGENUM * 40; !bannerTextShown && at < row.size()) navTitleBack(row[at]);
	}
	return true;
}

// The folder in the title box has this name: said before the card has it, and taken back if the card refuses.
// barStays: the bar's words stand on this picture, too, for while the card is written there is no other bar.
static void navRowNamed(const std::string &name, bool barStays = false) {
	clearText(false); titleUpdate(true, name, CURPOS);
	if (barStays) { updateText(false, false); navFooterRows(FontGraphic::textBuf[0] + 172 * 256); }
	updateText(false);
}
// B takes the last change back. A name is there with the key, before the card is asked anything.
static __attribute__((noinline)) void navTakesBack(const std::vector<DirEntry> &row) {
	const size_t at = CURPOS + PAGENUM * 40;
	std::string select = at < row.size() && row[at].isDirectory ? NavUndo::nameBefore() : std::string();
	const bool named = !select.empty();
	if (named) navRowNamed(select, true);
	const auto out = NavUndo::back(select);
	if (named && out.refusal) navRowNamed(row[at].name);      // before the message comes
	navFileOpsConfirmVb = vblankCount;
	const bool goes = navFileOpsQueue(out, select, row);
	if (named) barInText = goes;
	if (named && !goes && !out.refusal) navRowNamed(row[at].name);
}

// "Deleted" keeps 60 games. A 61st waits until its deletion can no longer be undone; then the oldest goes, by itself, in a calm moment.
static __attribute__((noinline)) void navDeletedMakesRoom(const std::vector<DirEntry> &row) {
	NavFileOps::Outcome out;
	const size_t at = CURPOS + PAGENUM * 40;
	if (NavUndo::makesRoom(out) && !navFileOpsQueue(out, at < row.size() ? row[at].name : "", row)) NavUndo::published(nullptr);
}

static bool navCardLooksOnly() {
	if (!sys().cardsAreReadOnly()) return false;
	if (PAGE_SHOW(pageSay(Say::CardCheck), -1, true) < 0) navFileOpsQuestion("There's a problem with your SD card. Check it on a computer before you play.");
	return true;
}

// "Show" for a name that begins with a dot: the rename that takes the dot away, from its save too, journaled as every other.
static NavFileOps::Outcome navShowDotName(const std::string &folder, const std::string &name) {
	return NavFileMenu::Planner().rename(folder, name, name.substr(1));
}

static std::vector<std::string> navFileOpsRow(const std::vector<DirEntry> &row) {
	return NavFolderOrder::namesOf(row, [](const DirEntry &e) -> const std::string & { return e.name; });
}

// The row on the screen as its folder's order by hand. The games' row shows more than the folder has, and less: what stands there from
// elsewhere is left out, and what the folder has and the row does not show (its games, when they stand in letters) keeps the order it had.
static std::vector<std::string> navRowOrder(const std::string &folder, const std::vector<DirEntry> &row) {
	if (NavGames::at() != NavGames::At::Row) return navFileOpsRow(row);
	std::vector<std::string> names = navFileOpsRow(navGamesOwn(row)), kept;
	navOrderStore.get(folder, kept);
	const size_t shown = names.size();
	for (const std::string &name : kept) if (std::find(names.begin(), names.begin() + shown, name) == names.begin() + shown) names.push_back(name);
	return names;
}
// The same for a file operation. One put aside is not on the screen: nothing of the row goes into it, and what is new goes to its end.
static std::vector<std::string> navFileOpsOrder(const std::string &folder, const std::vector<DirEntry> &row) {
	return navOrderStore.aside(folder) ? std::vector<std::string>() : navRowOrder(folder, row);
}

// What the card said to a change that was made behind a page (YourDsi::behind): once that page is gone.
static NavFileOps::Refusal navFileOpsUnsaid;
static void navFileOpsTells(const NavFileOps::Refusal &r) {
#ifdef WIDE_TILES
	if (TilePages::isOpen()) { navFileOpsUnsaid = r; return; }
#endif
	navFileOpsQuestion(r);
}
// A new folder in the row that stands. Nothing is written yet.
static NavFileOps::Outcome navNewFolder(const std::vector<DirEntry> &row) {
	if (!getcwd(path, PATH_MAX)) return NavFileOps::Outcome();
	const std::vector<DirEntry> before(row.begin(), row.begin() + std::min<size_t>(row.size(), CURPOS + PAGENUM * 40));
	const int at = navFileOpsRow(NavGames::at() == NavGames::At::Row ? navGamesOwn(before) : before).size();
	return NavFileMenu::Planner().createFolder(path, navFileOpsOrder(path, row), at);
}
static bool navFileOpsQuietStep(bool writeQuiet) {
	if (HG_WRITE_VALUE(false, !navBrowseWorks())) return false;   // Also covers the separate hide/unhide dispatch. (What has begun is seen through to its answer, also when the card stops taking it.)
	if (!writeQuiet || navInputPending() || navCardBudgetTaken()) return false;
	navTakeCardBudget();
	if (navInputPending()) return false;
	if (!navFileOpsPrepared) {
		navFlushSaveSettings();
		// On a full card the list of recent games cannot be saved: that must not stop a Delete, which makes the room. The list on the
		// card is read again afterwards.
		if ((navLibraryPending() && !navLibraryNoRoom()) || navHistoryPending() || deferredSaveSettings) {
			navFileOpsSession().cancelQueued();
			navFileOpsHiddenPath.clear();
			navFileOpsTells(NavFileOps::refuse(NavFileOps::Why::CardError));
			return true; // restore a virtual UP row even when no write began
		}
		navFileOpsPrepared = true;
	} else {
		bool finished = false;
		NavFileOps::Refusal notice;
		if (!navFileOpsHiddenPath.empty()) {
			const auto p = navFileOpsHiddenPath;
			const NavFileOps::Refusal refusal = NavFileMenu::hide(p, navFileOpsHiddenValue);
			navFileOpsHiddenFx = refusal ? 0 : (navFileOpsHiddenValue ? 2 : 1);
			notice = refusal;
			navFileOpsRowsOk = navFileOpsRowsFollow(navFileOpsRows, p, navFileOpsReadEntry) && navFileOpsRowsOk;
			navFileOpsHiddenPath.clear();
			finished = true;
		} else if (navFileOpsService(writeQuiet, navFileOpsRowsCommitted)) {
			finished = true;
			const auto &result = navFileOpsSession().result();
			navFileOpsSucceeded = result.kind == NavFileOps::Result::Done;
			if (result.kind != NavFileOps::Result::Done) {
				const auto &plan = navFileOpsSession().plan();
				notice = NavFileMenu::displayRefusal(result.refusal, plan.from, plan.to, plan.name, plan.title);
				if (plan.op == NavFileOps::Op::Rename) { navRowNamed(plan.name); barInText = false; navFooterService(true); }      // it keeps the name it had, and that stands there before the message comes
			}
			if (NAV_TEST_FAULT == 2 || result.kind == NavFileOps::Result::Unfinished || result.kind == NavFileOps::Result::Anomaly) {
				// Do not let background writers allocate over an unresolved
				// operation. A restart runs recovery before any of them.
				navFileOpsRestartToFinish();
			}
		}
		if (finished) {
			if (!navFileOpsRowsOk) {
				navFileOpsRestartToFinish(); // never activate an unverified row
			}
			navFileOpsFollowSettings();
			navOrderStore.setPath(""); navOrderStore.setPath(gameOrderIniPath);
			navLibraryReload();
			navDeferSaveSettings();
			if (const std::string line = navFileOpsSay(notice); !line.empty()) { navLogNote(line.c_str()); navFileOpsTells(notice); }
			// Publish in place, below. Never return to displayNowLoading().
			bannerTextShown = false;
			boxArtLoaded = false;
			navKeyCatcherViewChanging();
			return true;
		}
	}
	if (!navFileOpsHiddenPath.empty()) return false;      // hidden or shown, nothing moves: its name stays in the title box
	std::string progress = STR_FO_WORKING;
	const auto &operation = navFileOpsSession();
	if (operation.busy() && operation.plan().op == NavFileOps::Op::MoveAllOut && operation.total()) {
		char line[96];
		snprintf(line, sizeof(line), STR_FO_MOVING.c_str(), int(operation.moved()), int(operation.total()));
		progress = line;
	}
	if (progress != navFileOpsProgress) {
		navFileOpsProgress = progress;
		clearText(); writeBannerText(progress, progress); updateText(false);
	}
	return false;
}

#ifdef WIDE_TILES
void YourDsi::behind() {
	auto &f = yourDsiFolder;
	if (f.asked && !f.done) { const GameCaseSways on; navRingNewIteration(1); f.done = navFileOpsQuietStep(true); }
	if (f.tried || !f.row) return;
	f.tried = true;
	if (navLibraryBrowseNew() || YourDsi::rowDue() || YourDsi::sort(0) != yourDsiOrder.stood || themeLiveUnder()) return;     // another list, order or theme comes first: into that one
	filmStops(); navFileOpsConfirmVb = vblankCount;
	const auto out = navNewFolder(*f.row);
	f.asked = !out.refusal && !out.plan.name.empty() && navFileOpsQueue(out, out.plan.name, *f.row);      // else the row asks again, and says what is wrong
}
#endif

static void navFileOpsRowsAnnounce() {
	// Browse announces the result from here (updateBoxArt). A folder's contents
	// are read again: the one a carry went into now holds it, and one it made
	// has its real cards (the scan it had is of the folder before).
	carryResult.on = false;
	NavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);
	if (navLibraryEnabled() && navFoldersShown())
		for (auto &known : navFileOpsRows.rows) NavListing::wayUp(known.entries, !NavFileOps::isRoot(known.folder));   // emptied, or no longer empty
}

static void navFileOpsRowsStore() {
	// Publish only rows whose contents we knew before the operation or whose
	// new folder was created by it. Unknown/invalidated rows stay cache misses.
	for (const auto &kept : navFileOpsRows.rows) {
		if (!NavListingCache::onDevice(kept.folder.c_str(), sys().isRunFromSD() ? "sd:" : "fat:")) continue;
		if (NavFirstFolder::tookRoms && NavFileOps::isRoot(kept.folder)) continue;   // "roms" may have a game by now
		if (NavGames::at() != NavGames::At::Folder && NavFileOps::samePath(kept.folder, NavGames::home())) continue;   // it is not the folder's whole list
		NavListingCache::Meta meta;
		meta.fileCount = kept.entries.size();
		meta.backFound = !kept.entries.empty() && kept.entries[0].name == "..";
		while (meta.fileStartPos < meta.fileCount && kept.entries[meta.fileStartPos].isDirectory) ++meta.fileStartPos;
		NavListingCache::store(kept.folder.c_str(), navListingSignature(kept.folder.c_str(), navActiveExtensionList), kept.entries, meta);
	}
	navBrowseEntries.clear(); navBrowsePath.clear(); navRestoreBrowseListing = navBrowseOnlyGames = false;
}

// The last one went out of "Deleted": the folder closes by itself, as with B, with that game's tile still there. An empty page is never shown.
static bool navDeletedCloses() {
	if (!navFileOpsSucceeded || !NavUndo::leaves()) return false;
	if (navFileOpsSession().plan().op != NavFileOps::Op::PutBack) navBurstTake(&navFileOpsSession().plan(), CURPOS);
	navFileOpsRowsAnnounce();
	navFileOpsRowsStore();
	navFileOpsSelect.clear();
	NavUndo::published(&navFileOpsSession().plan());
	navFileOpsSucceeded = false;
	if (navBurstGoes(CURPOS)) while (navBurstRuns() && !navInputPending()) bgOperations(true);   // seen to its end, then the folder closes
	return true;
}

// The row shows `now` in the place of what it had, and the tiles that stay close up. FEATURE: NAV_FILE_OPS_SEAMLESS. Existing
// draw/texture hold protects the old row while index-keyed catalogue and banner slots change. No fade, clear of the screen,
// directory scan, or browser re-entry is involved. How long its pictures took. fileWork: files were changed.
static int navRowInPlace(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, std::vector<DirEntry> now, int selected, bool fileWork = false, int slide = 0) {
	// A row of games from many folders knows them by their paths.
	const auto same = [](const DirEntry &a, const DirEntry &b) { return a.name == b.name && (a.fullPath.empty() || b.fullPath.empty() || a.fullPath == b.fullPath); };
	// After a new name the bar comes back once, with its last words, in the picture in which the text layer's go. In between it
	// would say what a row that is just being put up can do, and an "Undo" that is over.
	const bool barWithTitle = fileWork && (barInText || (navFileOpsSucceeded && navFileOpsSession().plan().op == NavFileOps::Op::Rename));
	if (barWithTitle) navFooterAside(true);
	auto &row = contents[scrn];
	const auto before = std::move(row);
	const int oldIndex = PAGENUM * 40 + CURPOS;
	const int oldPage = PAGENUM, oldScroll = titleboxXpos[ms().secondaryDevice];
	const int oldCursor = CURPOS;
	navCarryRowHold(true /* file-operation table publication */);
	navCarryTarget(-2);   // the tile the carry went into is the result's now
	row = std::move(now);
	file_count = row.size();
	backFound = !row.empty() && row[0].name == "..";
	fileStartPos = 0;
	while (fileStartPos < file_count && row[fileStartPos].isDirectory) ++fileStartPos;
	PAGENUM = selected / 40; CURPOS = selected % 40;
#ifdef HOME_GUEST
	homeSelection(row, selected);   // no step brings it here: a folder made on the waiting game's tile is not that game
#endif
	recalculateBoxesCount();
	navRelistFolder(row);
	getFileInfo(scrn, contents, true);
	// FEATURE: NAV_FILE_OPS_PICTURE_PUBLICATION. A renamed path misses the
	// preview cache; a game-on-game folder has never been scanned. Page metadata
	// being ready therefore does NOT mean its folder pictures are ready. Keep
	// the old row AND texture banks held while the visible answers are resolved,
	// one existing bounded preview step per frame. New empty folders legitimately
	// resolve empty. A failed read terminates; it cannot deadlock publication.
	// The state machine always ends (bounded entries, failures terminate); the
	// frame cap is only a backstop, and hitting it is logged, never silent.
	int pictureFirst = 0, pictureCount = 0, pictureFrames = 0;
	navSlotWindow(pictureFirst, pictureCount);
	while (NavFolderPreview::pendingInRange(pictureFirst, pictureCount)) {
		if (++pictureFrames > 180) { navLogNote("nav: row in place: picture wait capped at 180 frames"); break; }
		const auto picture = NavFolderPreview::service(true, CURPOS);
		if (picture.touchedCard) navTakeCardBudget();
		if (picture.changed && picture.slot >= 0 && picture.slot < 40) {
			const int index = PAGENUM * 40 + picture.slot;
			if (index < file_count && isDirectory[picture.slot]) {
				if (picture.icon) navFolderTileInstall(picture.slot, picture.icon);
				if (navSlotInWindow(picture.slot)) iconUpdate(true, row[index].name.c_str(), picture.slot);
			}
		}
		bgOperations(true);
	}
	reloadIconPalettes();
	const int dev = ms().secondaryDevice;
	titleboxXpos[dev] = titleboxXdest[dev] = CURPOS * titleboxXspacing;
	titlewindowXpos[dev] = titlewindowXdest[dev] = CURPOS * 5;
	auto spread = [](int i, int cursor) { return i < cursor ? -7 : i > cursor ? 7 : 0; };
	for (int i = 0; i < 40; ++i) {
		int offset = 0;
		const int index = PAGENUM * 40 + i;
		if (!slide && index < file_count) {
			for (size_t j = 0; j < before.size(); ++j) if (same(before[j], row[index])) {
				const int oldSlot = int(j) - oldPage * 40;
				offset = (oldSlot - i) * titleboxXspacing - oldScroll + titleboxXpos[dev]
				    + spread(oldSlot, oldCursor) - spread(i, CURPOS);
				break;
			}
		}
		NavFileOpsRowMotion::state.offset[i] = slide ? slide * 92 : offset;
	}
	navHookChanged();
	// The selection moved in place, with no step to let the case go: a case the
	// carry kept on show (gameCase.cpp carryKept, kept until the preview answers
	// for its game) stayed on the top screen over the folder a drop had made
	// (rig, v59e41 + lane/carry-step2). Let it go; the new selection is
	// announced below as any other. Kept when the selection is still its entry.
	// A new name makes no other thing of it.
	const auto &plan = navFileOpsSession().plan();
	const bool renamed = fileWork && navFileOpsSucceeded && plan.op == NavFileOps::Op::Rename && !plan.insideOrder.empty() && !row.empty() && oldIndex < (int)before.size()
	    && before[oldIndex].name == plan.name && row[selected].name == plan.insideOrder.front();
	if (renamed && row[selected].isDirectory) { folderRenamed.was = navFileOpsStands; folderRenamed.name = row[selected].name; }
	if (!navBurstAbove() && !renamed && (row.empty() || (oldIndex < (int)before.size() && !same(row[selected], before[oldIndex])))) gameCaseLeave();
	shouldersRendered = false; bannerTextShown = false; boxArtLoaded = false;
	showSTARTborder = !row.empty(); displayGameIcons = true; currentBg = 1;
	if (fileWork) NavUndo::published(navFileOpsSucceeded ? &navFileOpsSession().plan() : nullptr);
	navBurstGo(CURPOS);
	if (navBurstRuns()) navKeyCatcherViewChanging(KEY_X | KEY_Y);   // from its first picture on no key is lost; A and START count from the moment the next one's name is there
	navInFolderCount();   // (a folder's title does not ask for it; before the row moves, since a row at rest is not drawn again for it: the number stood until the next step)
	// A new folder has its name with its tile, not when the others have made room.
	const auto title = [&] {
		clearText();
		if (!row.empty()) titleUpdate(row[selected].isDirectory, row[selected].name, CURPOS);
		updateText(false); bannerTextShown = !row.empty();
	};
	const bool created = fileWork && navFileOpsSucceeded && plan.op == NavFileOps::Op::CreateFolder;
	if (created || slide) title();
	navCarryRowHold(false /* publish row before its deferred icon upload */);
	bgOperations(true);
	while (NavFileOpsRowMotion::state.busy()) bgOperations(true);
	bgOperations(true); // the final 3D row reaches scanout one frame later
	if (!created && !slide) title();
	if (barWithTitle) { barInText = false; navFooterAside(false); navFooterService(true); }
	navKeyCatcherViewReady();
	while (navBurstRuns() && !navInputPending() && !navKeyCatcherBanked()) bgOperations(true);   // a key is taken while the pieces still fly
	navBurstHurry();
	if (fileWork) navFileOpsRowsStore();   // the lists for the next start: once the row shows it, not before
	return pictureFrames;
}

static void navFileOpsPublish(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents) {
	navBurstTake(navFileOpsSucceeded ? &navFileOpsSession().plan() : nullptr, CURPOS);
	navFileOpsRowsAnnounce();
	const std::string cwd = getcwd(path, PATH_MAX) ? path : "";
	auto *updated = navFileOpsRows.find(cwd);
	if (!updated) { navBurstEnd(); return; }
	const int oldIndex = PAGENUM * 40 + CURPOS;
	navCarryRowHold(true /* file-operation table publication */);   // from here: listed() counts the new row
	auto now = updated->entries;
	if (NavGames::at() == NavGames::At::Letter && std::none_of(now.begin(), now.end(), [](const DirEntry &e) { return !e.isDirectory; })) { NavGames::goLetter(-1); navGamesListing(now); }   // its last game went
	else if (NavGames::at() == NavGames::At::Row) navGamesDress(now);
	NavUndo::listed(now);
	int selected = std::min(oldIndex, std::max(0, int(now.size()) - 1));
	for (size_t i = 0; i < now.size(); ++i)
		if (!navFileOpsSelect.empty() && now[i].name == navFileOpsSelect) { selected = i; break; }
	navFileOpsSelect.clear();
	const int pictureFrames = navRowInPlace(scrn, contents, std::move(now), selected, true);
	// One line once the row shows the result (lane L): where a hidden game went,
	// and that a deleted game's save is still there.
	if (navFileOpsHiddenFx) {
		navFxPublished(navFileOpsHiddenFx == 2);
		if (navFileOpsHiddenFx == 2) hudNotice(0x220, navFileOpsHiddenFolder ? "Folder hidden" : "Game hidden", "Unhide it in Settings", HUD_P2, false);
		navFileOpsHiddenFx = 0;
	} else if (navFileOpsSucceeded) {
		const auto &p = navFileOpsSession().plan();
		navFileOpsDidFinish(p.op, p.to.c_str());
		if (p.op == NavFileOps::Op::DeleteGame) hudNotice(0x221, "Game deleted", "", HUD_P2, false);
		navFileOpsSucceeded = false;   // said once: the row may be read again without a change
	}
	char timing[128];
	snprintf(timing, sizeof(timing), "nav: fileops row confirm=%lu ready=%lu frames=%lu picture-wait=%d", (unsigned long)navFileOpsConfirmVb,
	    (unsigned long)vblankCount, (unsigned long)(vblankCount - navFileOpsConfirmVb), pictureFrames);
	navLogNote(timing);
	navFileOpsRows.clear();
}

#ifdef WIDE_TILES
// What was made behind a page, at once.
static void navFileOpsShows(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents) {
	if (navFileOpsUnsaid) navFileOpsQuestion(std::exchange(navFileOpsUnsaid, {}));
	navFileOpsPublish(scrn, contents);
}
#endif

#if defined(HOME_GUEST) && HOME_WRITES
#pragma GCC pop_options
#endif
// The games' row was found to be another one than the one that stands there (navGames.h). In Recent the other row is read again
// when it comes; in the row itself it changes in place, as after a file operation, and only if it is another list.
static void navGamesRenewed(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, const std::vector<std::string_view> &extensions, int slide = 0) {
	navRestoreBrowseListing = false; navTransitionForget(false);
	if (navLibraryRecent()) { NavGames::settle(); return; }
	if (!slide && ((NavGames::on() && NavGames::at() == NavGames::At::Folder) || dirInfoIniFound)) return;   // not on any more: the folder as ever
	auto &row = contents[scrn];
	const int at = PAGENUM * 40 + CURPOS, count = file_count, folders = fileStartPos;
	const bool back = backFound;
	if (!slide && (!NavGames::grouped() || NavGames::letter() >= 0) && at < (int)row.size() && !row[at].isDirectory) NavGames::goGame(row[at].fullPath.empty() ? NavFileOps::join(NavGames::home(), row[at].name) : row[at].fullPath);   // the letters are cut anew: the one with this game
	std::vector<DirEntry> now;
	getDirectoryContents(now, extensions);
	const bool same = now.size() == row.size() && std::equal(now.begin(), now.end(), row.begin(), [](const DirEntry &a, const DirEntry &b) { return a.name == b.name && a.fullPath == b.fullPath && a.isDirectory == b.isDirectory; });
	file_count = count; fileStartPos = folders; backFound = back; recalculateBoxesCount();
	if (same && !slide) return;
    if (NavGames::grouped() || slide) {
        int chosen = 0;
        if (at < (int)row.size()) for (size_t i = 0; i < now.size(); ++i)
            if (navEntryIdentity(row[at]) == navEntryIdentity(now[i])) { chosen = i; break; }
        file_count = now.size(); navInFolderRow(); file_count = count;
        navRowInPlace(scrn, contents, std::move(now), chosen, false, slide);
        return;
    }
 navFileOpsRows.clear();
	navFileOpsRows.keep(getcwd(path, PATH_MAX) ? path : "", NavGames::at() == NavGames::At::Row ? navGamesOwn(now) : now);
	navFileOpsSelect = at < (int)row.size() ? row[at].name : std::string();
	// The row of a heap becomes that of a letter: its folder is on the lower screen before the title is written, which then leaves it the name.
	file_count = now.size(); navInFolderRow(); file_count = count;
	navFileOpsPublish(scrn, contents);
	navFileOpsRows.clear();
}

#if defined(WIDE_TILES) && !defined(HOME_GUEST)
// The same place with another setting for what is seen in it: icons, folders, empty slots, hidden games. It changes in place, as after a file
// operation. false: the row has nothing to stand on or is still to be found, and comes as after a start.
// Keep the old row visible while a first-use index is being made. The
// dialog owns the buttons until the destination is ready. A second B
// cancels without ever dispatching a key on an obsolete path.
static bool navGroupReady(const std::vector<std::string_view> &extensions, const std::string &previous) {
    if (!navLibraryGrouping() || NavGames::on()) return true;
    const u32 start = vblankCount;
    NavDialogInput input(NavArb::CtxDialog);
    bool said = false, cancel = false;
    while (!NavGames::on() && NavGames::service(extensions)) {
        if (!said && vblankCount - start >= 12) {
            said = true;
            clearText(false);
            writeBannerText(u"Grouping games", u"Grouping games\n\uE001 Cancel", true);
            updateText(false);
            input.shown();
        }
        bgOperations(true);
        if (said && input.take() == NavArb::ActDialogCancel) { cancel = true; break; }
    }
    if (!cancel && NavGames::on()) return true;
    navLibraryGroupCancel();
    NavGames::init(); NavGames::goKey(previous);
    if (!cancel) hudNotice(0x223, "Couldn't group games", "Nothing was changed", HUD_P2, false);
    return false;
}
static bool navRowReadAgain(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, const std::vector<std::string_view> &extensions) {
	const auto &row = contents[scrn];
	const int at = PAGENUM * 40 + CURPOS;
	if (dirInfoIniFound || at >= (int)row.size() || (NavGames::on() && NavGames::none())) return false;
	std::vector<DirEntry> now;
	if (navLibraryRecent()) now = row;
	else {
		const int count = file_count, folders = fileStartPos;
		const bool back = backFound;
		getDirectoryContents(now, extensions);
		file_count = count; fileStartPos = folders; backFound = back; recalculateBoxesCount();
	}
	if (now.empty()) return false;
	int selected = std::min(at, int(now.size()) - 1);
	for (size_t i = 0; i < now.size(); ++i) if (now[i].name == row[at].name && (now[i].fullPath.empty() || row[at].fullPath.empty() || now[i].fullPath == row[at].fullPath)) { selected = i; break; }
	navRowInPlace(scrn, contents, std::move(now), selected);
	return true;
}
#endif

// A carry's two edges, one place each: carryRun() in browseForFile() calls
// these and nothing else does. From the one to the other the carry counts as
// Browse's control surface, although today's lift look clears the breadcrumb
// and footer (navHistory.cpp). It is claimed before the text goes and released only once
// the title is back.
//
// An owner carry - lifted by the owner's own X or Up, or his stylus - is his
// for its whole length: a hook's keys (common/navHooks.h) never start one, so
// every carry is an owner carry. Every way a carry ends passes through
// navCarryEnded(): a drop, B, a save that failed, Y on its way to the
// hide/delete prompt, the stylus let go. Closing the lid does not end a carry
// by itself - the console sleeps inside it and it goes on on waking - but a
// stylus carry finds the stylus gone then, and drops.
static bool navOwnerCarry = false;
static void navOwnerCarryChanged(bool carrying) {
	navHookCarry(carrying ? 1 : 0);
}
// While a carry is up the top screen's case/object paint gives way to a
// waiting arrow (gameCase.cpp gameCaseYield): the carried object's reaction is
// never what holds a step back, and the step's own slide starts first.
static bool navCarryYieldsTop() { return navInputPending(); }
// Any row icon still waiting for its VBlank upload window (iconTitle.cpp).
static bool navIconUploadsPending() {
	for (int bank = 0; bank < NDS_ICON_BANK_COUNT; bank++)
		if (iconUploadPending(bank)) return true;
	return false;
}
static void navCarryBegan(bool byOwner) {
	gameCaseYield = navCarryYieldsTop;
	navSetCarrySurface(true);
	navOwnerCarry = byOwner;
	if (byOwner) navOwnerCarryChanged(true);
}
// The carried entry's own object on the top screen answers the carry's beats
// (navObjectCarry.h): the folder, the plaque or Back through the object scene,
// the game case through gameCase.cpp - whichever is on the stage. A beat is a
// kick to springs; it never waits, and nothing here waits for it.
// `arg`: -1/+1 for a beat with a direction; the tile's lift height for a lift
// or a set-down, whose glide the object follows.
static bool navCarryTopBeat(NavObject::CarryEvent e, int arg) {
	return navObjectCarryBeat(int(e), arg) || gameCaseCarryBeat(int(e), arg);
}
static void navCarryEnded() {
	gameCaseYield = nullptr;
	if (navOwnerCarry) navOwnerCarryChanged(false);
	navOwnerCarry = false;
	navSetCarrySurface(false);
}

bool navBrowseWorks() { return navFileOpsSession().busy() || !navFileOpsHiddenPath.empty(); }

// What the shortcut rows depend on, as Browse sees it now (NavArb::F*): set on
// every pass of the browse loop, and free when nothing changed.
uint32_t navArbiterBrowseConditions() {
#ifdef HOME_GUEST
	// Its game closed: what it cannot do itself it asks the whole menu for. While one waits and Home may write, only that game's own
	// tile stays as it is (X asks "Close game?"); every other one is the menu's.
	uint32_t cond = homeMenuStayed() || HG_WRITE_VALUE(!homeMenuPausedSelection(), false) ? 0 : NavArb::FReadOnly;
#else
	uint32_t cond = 0;
#endif
	if (navLibraryEnabled()) cond |= NavArb::FLibrary;
	if (navHookHoldLive()) cond |= NavArb::FHookHold;
	if (ms().kioskMode) cond |= NavArb::FKiosk;
	if (dsiFeatures() && ms().consoleModel < 2) cond |= NavArb::FDsiBrightness;
	if (!ms().preventDeletion) cond |= NavArb::FCanDelete;
	if (NavUndo::offered()) cond |= NavArb::FUndo;
	if (navLibrarySelectionAction() == NavSelectionAction::Restore) cond |= NavArb::FDeleted;
	return cond;
}

// A game's name on the sheet: large on one line where it fits, small on one, else small on two.
static int homeEndName(int y, const std::string &name) {
    const std::u16string all = FontGraphic::utf8to16(name);
    if (calcLargeFontWidth(all) <= 220) { printLarge(false, 0, y, all, Alignment::center, FontPalette::dialog); return y + 22; }
    if (calcSmallFontWidth(all) <= 224) { printSmall(false, 0, y + 4, all, Alignment::center, FontPalette::dialog); return y + 22; }
    size_t cut = all.size();
    for (size_t at = all.find(u' '); at != all.npos && calcSmallFontWidth(std::u16string_view(all).substr(0, at)) <= 224; at = all.find(u' ', at + 1)) cut = at;
    std::u16string lines = all.substr(0, cut);   // one text: of two, the sheet sets the upper one in a smaller face, because the lower one is so near
    if (cut < all.size()) lines += u'\n' + NavGameTitle::window(all.substr(cut + 1), 0, [](std::u16string_view s) { return calcSmallFontWidth(s); });
    printSmall(false, 0, y - 2, lines, Alignment::center, FontPalette::dialog);
    return y + 29;   // the next text stands one dot lower than this: two lines of 16 dots fit above it
}
#if QUICK_SWAP && defined(HOME_GUEST)
static bool homeEndNow;      // the held game can not wait just now, and the question says so
struct HomeEndWords { const char *title, *between; std::string first, second; const char *below, *hint; };
static const HomeEndWords *homeEndWords;      // another question than Close and Switch: its words. A yes only comes back
#endif
static void homeEndSheet(const char *title, const char *between, const std::string &first, const std::string &second, const char *below, const char *hint) {
    clearText(false);
    printLarge(false, 0, 26, title, Alignment::center, FontPalette::dialog);
    int y = homeEndName(second.empty() ? 70 : 56, first);
    if (!second.empty()) { printSmall(false, 0, y + 1, between, Alignment::center, FontPalette::dialog); homeEndName(y + 17, second); }
    if (below) printSmall(false, 0, !second.empty() ? 134 : first.empty() ? 76 : 106, below, Alignment::center, FontPalette::dialog);
    if (hint) printSmall(false, 0, 162, hint, Alignment::center, FontPalette::dialog);
    updateText(false, !navTextAheadSheet());
}
#ifndef HOME_GUEST
// X on a game that Home let wait: the question is about that one, in Home's words, and it is closed and nothing else. After that X is the row's own again.
static bool waitingAsk(const std::vector<DirEntry> &row) {
	const int at = CURPOS + PAGENUM * 40;
	if (movingApp != -1 || at < 0 || at >= (int)row.size() || row[at].isDirectory) return false;
	std::string game = row[at].fullPath;
	if (navEntryHere(row[at])) { if (!getcwd(path, PATH_MAX)) return false; game = NavFileOps::join(path, row[at].name); }
	const auto open = NavFileMenu::openHere(game);
	if (open.empty()) return false;
	// The same game may wait twice, with two of its saves: A goes on with the one whose save is chosen now, and X closes that one.
	extern std::string savePathFor(const std::string &folder, const std::string &name);
	const std::string save = savePathFor(NavFileOps::folderForm(NavFileOps::parentOf(game)), NavFileOps::nameOf(game));
	const auto its = std::find_if(open.begin(), open.end(), [&](const HomeOpenGame &g) { return NavFileOps::samePath(g.save, save); });
	const HomeOpenGame &one = its == open.end() ? open[0] : *its;
	const std::string name = NavFileMenu::openTitle(one);
    const auto closeTile = [&] {
        if (!NavFileMenu::closeOpen(one)) return false;
#if QUICK_SWAP_MENU
        extern void menuPrintClose(int slot);
        if (printTile() && waitsNumber == one.number && navHeldOnStage()) {
            waitsAt = -1; waitsNumber = 0;
            navTitleBack(row[at]); navFooterService(true);   // the row's words anew, those at the foot with them: the page left the old ones in the text layer, under the sprites with the new
            menuPrintClose(CURPOS);
        }
#endif
        return true;
    };
	bool closed = true;
	snd().playSelect();
	if (const int said = PAGE_SHOW(pageLeave(name, {}, {}), CURPOS); said >= 0) {
		if (said == 1) closed = closeTile();
	} else {
		NavDialogInput input(NavArb::CtxDialog);
		showdialogbox = true; dbox_showIcon = false;
		homeEndSheet("Close game?", "", name, "", STR_CLOSE_UNSAVED.c_str(), "\uE001 Cancel    \uE000 Close");
		input.shown();
		unsigned answer;
		do { bgOperations(true); answer = input.take(); } while (answer != NavArb::ActDialogOk && answer != NavArb::ActDialogCancel);
		if (answer == NavArb::ActDialogOk) {
			snd().playSelect();
			closed = closeTile();
			if (closed) homeEndSheet("Closed", "", name, "", nullptr, nullptr);   // it leaves with its last word
		} else snd().playBack();
		showdialogbox = false;
		for (int i = 0; i < 12; ++i) bgOperations(true);
		clearText(false); updateText(false);
	}
	if (!closed) navFileOpsQuestion(NavFileOps::refuse(NavFileOps::Why::CardError));
	return true;
}
#endif
#ifdef HOME_GUEST
// Keep ownership until release. Neither the opening A nor a held Cancel
// may be reinterpreted by the next view.
static volatile bool homeClosePrompt;
bool homeClosePromptVisible() { return homeClosePrompt; }
#ifdef HOME_GUEST_HW
// The question stands over the row and nothing is answered yet: POWER is a no (homeQuestionTap, from Home's vertical
// blank). The sheet goes, and then the row's own way back puts Home aside. It used to end Home from here, and the next
// tap had to start it anew: 65 pictures of white.
static volatile bool homeAsks, homeAsksNo;
static volatile u32 homeAskedAt;
bool homeQuestionTap() { if (homeAsks && !homeAsksNo) { homeAskedAt = vblankCount; homeAsksNo = true; } return homeAsks; }
extern bool dboxInFrame;
extern float dbox_movespeed;
#endif
// The sheet stays through the scene and says what happens above it, on the scene's own beats.
static NavDialogInput *homeEndInput;   // the question's hold on the pad
static const std::string *homeEndNext;   // a Switch: the game that starts
static void homeEndDialogShown(const std::string &target, bool unavailable, const std::function<bool()> &leave, bool lost = false);
// What the row needs behind the sheet, made while the picture is pulled in: the game is given up by then, and that movement does not need the menu's thread.
static bool homeEndUnseen() {
    // From here on the folder one stands in is on the lower screen as in the menu (navInFolder.h): behind the sheet that still covers it,
    // and in the kept picture of the row of folders, so that the first way there is as quick as every other.
    // The line over the title that named the place goes with it, before the sheet does: making the folder takes some refreshes.
    if (!navLibraryRecent()) { navInFolderRow(); if (navInFolderStands() >= 0) d2UnderErase(navFolderLabelTop(), compactFontHeight()); }
    if (navLibraryRecent() && navBrowsePath == NavGames::key() && !navBrowseEntries.empty()) {
        const std::string saved = navHistoryName(navBrowsePath);
        const auto &row = navBrowseEntries;
        int at = std::clamp(navHistoryIndex(navBrowsePath, 0), 0, int(row.size()) - 1);
        for (size_t i = 0; !saved.empty() && i < row.size(); ++i) if (navEntryIdentity(row[i]) == saved) { at = i; break; }
        navInFolderBehind(row.size() == 1 && row[0].name == ".." ? 0 : row.size(), at + 1, navFolderLabelTop(), compactFontHeight());
    } else if (navLibraryRecent()) navTransitionForget(false);
    return false;
}
// A Switch: what the next start needs to know, if the question left no time for it; then its program is opened, to be read ahead.
static bool homeEndPlans() {
    if (homeEndNext && homeStartPlanPiece(*homeEndNext)) return true;
    if (homeEndNext) homeStartReadAhead(*homeEndNext);
    homeEndNext = nullptr; return false;
}
static void homeEndBeat(bool close, bool done) {
    if (done && close && homeMenuStayed()) {   // the lid has shut: the row is the player's again, and the box comes to its place above it
        homeEndSheet("Closed", "", homeEndingHeldTitle(), "", nullptr, nullptr);   // it leaves with its last word
        showdialogbox = homeClosePrompt = false;
        if (homeEndInput) homeEndInput->backToRow();   // what is pressed from here on is the row's, while the sheet still goes
        return;
    }
    if (!done) {
        homeEndSheet("Closing", "", homeEndingHeldTitle(), "", nullptr, nullptr);
    } else if (close) homeEndSheet("Closed", "", homeEndingHeldTitle(), "", nullptr, nullptr);
    else homeEndSheet("Starting", "", homeEndingTargetTitle(), "", nullptr, nullptr);
}
#if HOME_WRITES
static const bool *homeEndFirst;   // Close is asked for because the held game (true: its folder) is to be deleted, moved or renamed: the page says so, and X is its yes
static bool homeEndAnswered;       // ... and it was said yes to, with others of that folder
#else
constexpr const bool *homeEndFirst = nullptr;
constexpr bool homeEndAnswered = false;
#endif
static bool homeCanStart(const std::string &game) {      // a kind of file, and a name, that Home can hand on
    return game.size() >= 9 && (HomeSwitch::otherConsole(game) || !strcasecmp(game.c_str() + game.size() - 4, ".nds")) && HomeSwitch::recordPath(game).size() < HOME_SWITCH_PATH_BYTES;
}
static std::string homeHeldName() {                    // also where nothing has been asked yet
    const auto *const held = homeMenuPausedGameInfo();
    std::string name = held ? NavFileMenu::openTitle({held->ndsPath, "", 0}) : std::string();
    std::replace(name.begin(), name.end(), '\n', ' '); return name;
}
#ifdef WIDE_TILES
// The same as a page (pages/pageAsk.h). It stays through the scene as well: the question gives its place to a message that says what happens above.
static struct HomeEndSays *homeEndSays;
struct HomeEndSays final : TileSheet {
    bool fresh = false;
    ~HomeEndSays() { if (homeEndSays == this) homeEndSays = nullptr; }
    int lines() override { return 0; }
    void line(int, TileLine &) override {}
    TileGo closes() override { return {}; }
    bool pass() override { return std::exchange(fresh, false); }
    void say(const std::string &what, const std::string &game) { title = FontGraphic::utf8to16(what); name = FontGraphic::utf8to16(game); fresh = true; }
};
static void homeEndSaysNothing() { if (homeEndSays) { TilePages::drop(); bannerTextShown = false; } }
static void homeEndPageBeat(bool close, bool done) {
    if (done && close && homeMenuStayed()) {          // the lid has shut: the row is the player's again
        homeEndSaysNothing();
        if (homeEndInput) homeEndInput->backToRow();
    } else if (homeEndSays && done && !close) { homeEndSays->say(STR_HOME_STARTING, homeEndingTargetTitle()); TilePages::pass(); }      // the scene runs its own loop
}
// false: no page, and nothing has changed
static bool homeEndPage(const std::string &target, bool unavailable, const std::function<bool()> &leave, bool lost) {
    if (lost || unavailable) homeNotLeft();
    if (lost) return pageShow(pageSay(Say::SaveFailed), homeMenuPausedSelection() ? CURPOS : -1, true) >= 0;
    if (unavailable) {   // why: the held game can not be given up just now, the other one is of a kind that only the whole menu starts, or it can not start
        if (homeMenuStayed() || (!target.empty() && homeMenuSwitchAvailable() && homeCanStart(target))) return pageShow(pageSay(Say::Failed), -1, true) >= 0;
        return pageShow(target.empty() || !homeMenuSwitchAvailable() ? pageSay(Say::NotClosed) : pageSay(Say::Busy, homeHeldName()), -1, true) >= 0;
    }
    if (ms().theme != TWLSettings::EThemeDSi || showdialogbox) return false;
    bool yes = false;
    LastSave last; if (homeMenuSaveLost()) last.known = LastSave::Failed;
    const std::string other = target.empty() ? std::string() : navFileOpsTitle(CURPOS);
    coverJobDrop();
#ifdef HOME_GUEST
    // The page's look first: where it is still to be worked out it needs the place and the memory that the scene takes with homeEndingAsk(), and without it there is no page.
    const auto roomier = [] { gamePreviewRelease(true, true); gameSfxRelease(); gameCaseCoversGive(); };
    if (!themeLookNow()) { roomier(); themeLookNow(); }
#endif
    homeEndingAsk(target, other);         // before the page: it says the held game's name
    const auto message = [] {
        std::unique_ptr<HomeEndSays> says(new (std::nothrow) HomeEndSays);
        if (says) { homeEndSays = says.get(); says->icon = -1; says->say(STR_HOME_CLOSING, homeEndingHeldTitle()); }
        return says;
    };
    const auto deed = [&] {
        yes = true;
        auto says = message();
        return says ? TileGo::instead(std::move(says)) : TileGo::leave(1);
    };
    std::unique_ptr<TileSheet> page;
    const auto make = [&] {
    if (homeEndAnswered) { page = message(); yes = true; }
    else page = homeEndFirst ? pageFirst(homeEndingHeldTitle(), *homeEndFirst, last, deed) : pageLeave(homeEndingHeldTitle(), other.empty() ? target : other, last, deed);
    if (page) page->icon = -1;
    return page && TilePages::open(std::move(page));      // out of "Your DSi" it takes that page's place
    };
    NavDialogInput input(NavArb::CtxDialog);
    bool open = make();
#ifdef HOME_GUEST
    if (!open) { yes = false; roomier(); open = make(); }      // a preview or the row's covers had the memory
#endif
    if (!open) return false;
    snd().playSelect();
#ifdef HOME_GUEST_HW
    homeAsksNo = false; homeAsks = !gameCaseInDetails();
#endif
    if (yes) TilePages::pass();                          // answered before: the message is the first page
    while (!yes && TilePages::pass()) {
        input.shown();
        bgOperations(true);
#ifdef HOME_GUEST_HW
        if (homeAsksNo) { TilePages::drop(); break; }
#endif
        homeEndingStep();
        while (input.take()) {}
        if (!target.empty() && TilePage::stands() && homeEndingRests()) homeStartPlanPiece(target);      // what a start of the other game needs to know, while the player reads
    }
    if (!homeEndSays) TilePages::drop();                  // no memory for the message: the scene plays without words
    bannerTextShown = false;
#ifdef HOME_GUEST_HW
    { const auto ime = REG_IME; REG_IME = 0; if (homeAsksNo) yes = false; else homeAsks = false; REG_IME = ime; }      // a tap up to here is the answer
#endif
    if (!yes) { homeEndSaysNothing(); homeEndingCancel(); homeStartForget(); return true; }
    // The game is given up behind everything that can still refuse the next one, and before its ending is seen: the scene's time is the next game's already. After a
    // Close Home stays the menu. A start that only the whole menu can make leaves without giving up, and one that nothing can make is said here, and the game goes on.
    const bool ours = target.empty() || homeStartPlan(target);
    if (!target.empty() && homeStartNo) {
        homeEndSaysNothing(); homeEndingCancel(); homeStartForget();
        return pageShow(pageSay(Say::Failed), -1, true) >= 0;
    }
    homeEndingWhole();
    const bool gone = ours && homeMenuGiveUp();
    homeEndNext = gone && !target.empty() ? &target : nullptr;
    if (gone && target.empty()) {
        homeEndInput = &input;
        homeEndingPlay(homeEndPageBeat, homeEndUnseen);
        homeEndInput = nullptr;
        homeEndingStays();
        homeEndSaysNothing();
        navFooterBehindSheet();                           // the button line of the row above or below too: the first way there says its own at once, not "Resume"
        return true;
    }
    const bool whole = homeEndingPlay(homeEndPageBeat, homeEndPlans);
    homeEndNext = nullptr;
    if (!whole || leave()) for (;;) swiWaitForVBlank();   // the exit is on its way: the last picture stands
    homeEndingPutBack(); homeStartForget();
    homeEndSaysNothing();
    if (pageShow(pageSay(Say::NotClosed), -1, true) < 0) homeEndDialogShown(target, true, leave);      // refused after all: said once
    return true;
}
#endif
// Asks, and on a yes plays the ending (homeEnding.h) and closes: `leave` is the exit itself. Comes back when the
// answer was no, or with the refusal said. `target`: the other game's file, empty for Close.
// Not the held game but one that waits beside it (quickSwapPage.h), by its name: it only leaves its place.
#if QUICK_SWAP && defined(HOME_GUEST)
static const std::string *homeEndWaits;
#else
constexpr const std::string *homeEndWaits = nullptr;
#endif
// `lost`: nothing is asked, the player is told that the card refused the game's last save; seen whole before any key but POWER takes it away.
SELDOM static void homeEndDialogShown(const std::string &target, bool unavailable, const std::function<bool()> &leave, bool lost) {
    const bool close = target.empty(), nested = showdialogbox;
    homeClosePrompt = close;
    if (unavailable) { snd().playWrong(); navFxCancel(); }      // the sound alone: its cross belongs over a page's A, and this one has none
    else snd().playSelect();
#ifdef HOME_GUEST_HW   // a hardware visit: what is drawn in one frame is on the screen in the next
    extern volatile u32 vblankCount;
    #define hgVideoFramesShownOther() vblankCount
#endif
    if (!unavailable && !homeEndWaits) { coverJobDrop(); homeEndingAsk(target, target.empty() ? target : navFileOpsTitle(CURPOS)); }   // it may want the cover reader itself
    const u32 prior = hgVideoFramesShownOther();
    NavDialogInput input(NavArb::CtxDialog);
    showdialogbox = true;   // before its text: that is what makes the text the sheet's (navSheetTextReady)
    dbox_showIcon = false;
    navSheetWordsAsk(!unavailable);
    const char *const loses = homeMenuSaveLost() && !homeEndWaits ? "Your last save failed." : "Unsaved progress will be lost.";
    if (lost) homeEndSheet("Save failed", "", homeMenuPausedSelection() ? navFileOpsTitle(CURPOS) : std::string(), "", "Go back and save again.", "\uE000 OK");
    else if (unavailable) {
        clearText(false);
        // Why (words: PAUSED.md 8): the game that is held can not be given up just now, the other one is of a kind that only the whole menu starts, or it can not start.
        const bool held = !homeMenuStayed(), stuck = held && (close || !homeMenuSwitchAvailable());
        if (held && !stuck && !homeCanStart(target)) homeEndName(70, "Close " + homeHeldName() + " first");
        else {
            printLarge(false, 0, 56, stuck ? "Couldn't close the game" : "Couldn't start game", Alignment::center, FontPalette::dialog);
            printSmall(false, 0, 92, stuck ? "Resume and try again" : "Try again", Alignment::center, FontPalette::dialog);
        }
        printSmall(false, 0, 162, "\uE001 Back", Alignment::center, FontPalette::dialog);
        updateText(false);
    } else if (close && homeEndFirst) {
        const auto says = NavFileOps::refuse(NavFileOps::Why::Busy, homeEndingHeldTitle());
        clearText(false);
        printSheetBody(false, 18, 32, 84, navFileOpsSay(says), 0);
        printSmall(false, 18, 88, *homeEndFirst ? "It's in this folder." : loses, Alignment::left, FontPalette::dialog);
        printSmall(false, 0, 162, "\uE001 Back    \uE002 Close without saving", Alignment::center, FontPalette::dialog);
        updateText(false);
#if QUICK_SWAP && defined(HOME_GUEST)
    } else if (homeEndWords) { const HomeEndWords &w = *homeEndWords; homeEndSheet(w.title, w.between, w.first, w.second, w.below, w.hint);
#endif
    } else if (close) homeEndSheet("Close game?", "", homeEndWaits ? *homeEndWaits : homeEndingHeldTitle(), "", loses, "\uE001 Cancel    \uE000 Close");
    else homeEndSheet("Close game?", "can't stay paused while you play", homeEndingHeldTitle(), homeEndingTargetTitle(), loses, "\uE001 Cancel    \uE000 Close");      // (words: lanes/NUI-L/words/review/PAUSED.md 4)
    bool armed = false;
    // Allow cancellation throughout. Confirmation requires that every word
    // of the question was on the lower screen; the panel may still creep.
    const auto arms = [&] { if (!armed && (dboxStopped || navSheetWordsSeen()) && hgVideoFramesShownOther() - prior >= 2) { input.shown(); armed = true; return true; } return false; };
    unsigned choice;
    const unsigned Yes = close && homeEndFirst ? NavArb::ActDialogDontShow : NavArb::ActDialogOk;   // X, or A
#ifdef HOME_GUEST_HW
    homeAsksNo = false; homeAsks = !nested && !gameCaseInDetails();
    arms();   // the words were seen: a yes counts from now on, not after the first pass, in which the stage is taken over
#endif
    do {
        bgOperations(true);
#ifdef HOME_GUEST_HW
        if (homeAsksNo) { choice = NavArb::ActDialogCancel; break; }
#endif
        if (!homeEndWaits) homeEndingStep();
        choice = input.take();
        if (!arms() && armed && !unavailable && !close && choice != NavArb::ActDialogOk && choice != NavArb::ActDialogCancel && homeEndingRests()) homeStartPlanPiece(target);
    } while (!(armed && choice == Yes) && !(choice == NavArb::ActDialogCancel && (armed || !lost)));
#ifdef HOME_GUEST_HW
    #undef hgVideoFramesShownOther
    // A tap up to here is the answer; from here on it finds the other answers' ways (and ends Home, as before).
    { const auto ime = REG_IME; REG_IME = 0; if (homeAsksNo) choice = NavArb::ActDialogCancel; else homeAsks = false; REG_IME = ime; }
#endif
    navSheetWordsAsk(false);
    const bool yes = !unavailable && choice == Yes; bool refused = yes;
    if (yes && !homeEndWaits) {
        snd().playSelect();
        // The paused game is given up behind everything that can still refuse the next one, and before its ending is seen: after a Close Home stays the menu; a
        // Switch is that and then a start, as any after a Close: the scene's time is the next game's already. A start that only the menu can make
        // (homeStartWhy) leaves without giving up: until the loader has taken the Switch the paused game is whole, and goes on if it is refused.
        const bool ours = close || homeStartPlan(target);
        if (!close && homeStartNo) { homeEndingCancel(); homeStartForget(); }
        else {
        homeEndSheet("Closing", "", homeEndingHeldTitle(), "", nullptr, nullptr);   // with the press, also where the cartridges are still on their way
        homeEndingWhole();
        const bool gone = ours && homeMenuGiveUp();
        if (gone) navFooterBehindSheet();
        homeEndNext = gone && !close ? &target : nullptr;
        if (gone && close) {
            homeEndInput = &input;
            homeEndingPlay(homeEndBeat, homeEndUnseen);
            homeEndInput = nullptr;
            homeEndingStays();
            showdialogbox = nested; homeClosePrompt = false;
            clearText(false); updateText(false);
            return;
        }
        const bool whole = homeEndingPlay(homeEndBeat, homeEndPlans);
        homeEndNext = nullptr;
        if (!whole || leave()) for (;;) swiWaitForVBlank();   // the exit is on its way: the last picture stands
        homeEndingPutBack(); homeStartForget();
        }
    } else {
        if (choice == NavArb::ActDialogCancel) snd().playBack();   // with the press, and the cartridge turns back from then on
        else if (yes) { snd().playSelect(); refused = !leave(); }      // it has gone from the pile: Home stays
        if (!unavailable && !homeEndWaits) { homeEndingCancel(); homeStartForget(); }
#ifdef HOME_GUEST_HW
        const bool tapped = homeAsks;
#else
        constexpr bool tapped = false;
#endif
        if (!tapped && !nested) { showdialogbox = false; input.backToRow(); }   // the row has the pad while the sheet goes: the X or A right after a no asks again
        else if (!tapped) do { scanKeys(); bgOperations(true); } while (keysHeld() & (KEY_A | KEY_B | KEY_X));
    }
#ifdef HOME_GUEST_HW
    { const auto ime = REG_IME; REG_IME = 0; showdialogbox = nested; if (homeAsks) dbox_movespeed = 22; REG_IME = ime; }   // on the way to the game: out at the speed it came in with
#else
    showdialogbox = nested;
#endif
    homeClosePrompt = false;
    clearText(false); updateText(false);
#ifdef HOME_GUEST_HW
    // The sheet on its way out; one more tap is the same no. The loader ends the visit 60 pictures after the tap (31 with
    // the question at rest, in the emulator): when a file kept the tap waiting, the way back does not wait for the sheet.
    while (homeAsks && dboxInFrame && vblankCount - homeAskedAt < 32) bgOperations(true);
#endif
    if (refused) homeEndDialogShown(target, true, leave);   // refused after all: said once
}
static void homeEndDialog(const std::string &target, bool unavailable, const std::function<bool()> &leave, bool lost) {
#ifdef HOME_GUEST_HW
    if (homeMenuLandWaits()) return;   // a question that ends a game is never asked on a page that is not lit
#endif
#ifdef WIDE_TILES
    const bool paged = !homeEndWaits && homeEndPage(target, unavailable, leave, lost);
    if (!paged) homeNotLeft();
    if (!paged)
#endif
    homeEndDialogShown(target, unavailable, leave, lost);
#ifdef HOME_GUEST_HW
    if (homeAsks) { homeAsks = false; menuHomeBack(); }   // the pad is the row's again: back as from there
#endif
}

void homeAskClose() { homeEndDialog("", !homeMenuSwitchAvailable(), homeMenuClose); }   // for the options of a game: cheats

#if HOME_WRITES
static bool homeCloseFirst(bool inside, bool answered) {
    if (homeMenuStayed() || !homeMenuPausedGameInfo() || !homeMenuSwitchAvailable()) return false;   // it can not be closed from here: only the sentence
    homeEndFirst = &inside; homeEndAnswered = answered;
    homeEndDialog("", false, homeMenuClose);
    homeEndFirst = nullptr; homeEndAnswered = false;
    return true;
}
#endif

#if QUICK_SWAP && defined(HOME_GUEST)
static bool homeEndAsk(const HomeEndWords &words, const std::string &game, Say page) {
    snd().playSelect();
    if (const int said = PAGE_SHOW(pageSay(page, words.first, words.second)); said >= 0) return said == 1;
    bool yes = false;
    homeEndWords = &words; homeEndWaits = &words.first;
    homeEndDialog(game, false, [&] { return yes = true; });
    homeEndWaits = nullptr; homeEndWords = nullptr;
    while (yes && dboxInFrame) bgOperations(true);      // the sheet has gone before the scene comes
    return yes;
}
void homePlayFromMenu(const std::string &name, unsigned index);
// X with the frame on a game that waits: the question is about that one, and only that one is closed. (Before: always about the one that is held.)
static bool waitingAsk(const std::vector<DirEntry> &row) {
    const int at = CURPOS + PAGENUM * 40;
    if (movingApp != -1 || at < 0 || at >= (int)row.size() || row[at].isDirectory) return false;
    const std::string game = homeEntryPath(row[at]), name = navFileOpsTitle(CURPOS);
    if (quickSwapOf(game) <= 0) return false;
    if (homeMenuLandWaits()) return true;
    snd().playSelect();
    bool yes = false;
    if (const int said = PAGE_SHOW(pageLeave(name, {}, {}), CURPOS); said < 0) {
        homeEndWaits = &name; homeEndDialog("", false, [&] { return yes = true; }); homeEndWaits = nullptr;
    } else yes = said == 1;
    if (yes) {
        // Acquire the picture from the row arena while it still belongs to
        // this tile. Only the successful close commits us to the animation.
        const bool pictured = homeMenuOpenPicture() && navHeldOnStage();
        if (!quickSwapShut(game)) PAGE_SHOW(pageSay(Say::NotClosed), -1, true);
        else if (pictured) {
            homeSelection(row, at);
            navTitleBack(row[at]); navFooterService(true);   // the row's words anew, those at the foot with them (as in the menu)
            const HomeEndingGone gone{game, name, nullptr, 0, 0, 0, 0, nullptr, true};
            homeEndingHop({}, {}, &gone);
            homeEndingPlay([](bool, bool) {});
            homeEndingStays();
        }
    }
    homeSelection(row, at);                             // closed: its tile no longer says Resume
    return true;
}
// true: a sheet was up, and the title is to be drawn again.
static bool refusedAsk(const std::vector<DirEntry> &row) {
    const int at = CURPOS + PAGENUM * 40;
    if (movingApp != -1 || showdialogbox || at >= (int)row.size() || row[at].isDirectory) return false;
    const std::string game = homeEntryPath(row[at]);
    const int no = quickSwapAsks(game); if (!no) return false;
    NavGameLocation there(game); if (!there.valid()) return false;
    if (no == SwapAskCard) { homeEndDialog(game, true, [] { return false; }); return true; }
    if (no == SwapAskSaving) { homeEndAsk({"Still saving", "", homeHeldName(), "", "Resume it, then swap again.", "\uE001 Back"}, game, Say::Saving); return true; }
    if (no == SwapAskLost) {
        if (!homeEndAsk({"Couldn't resume", "", navFileOpsTitle(CURPOS), "", "It starts from your last save.", "\uE000 Play    \uE001 Back"}, game, Say::Unresumed)) { quickSwapLost(game); homeSelection(row, at); return true; }      // it does not wait any more: its place goes
        quickSwapLost(game); homeSelection(row, at);    // it starts like any other: its tile no longer says Resume
    }
    homeEndNow = no == SwapAskNotNow;
    homePlayFromMenu(row[at].name, at);                 // the running game can not wait: today's question
    homeEndNow = false; return true;
}
#endif

// The bar's place while a game starts, as gameLaunch.cpp has it. In Details the page keeps its own, unless the row stands there.
static bool startOverRow = false;
static void homeStartWords(const char *words) {
    if (gameCaseInDetails() && !startOverRow) return;
    if (!words) { navCancelInputEnd(); clearText(false); updateText(false); return; }
    std::unique_ptr<u8[]> row(new (std::nothrow) u8[256 * 172]);
    if (row) memcpy(row.get(), FontGraphic::textBuf[false], 256 * 172);
    if (!navCancelInputActive()) navCancelInputBegin();
    navFooterService();   // the bar's sprites go in the picture these words come in
    updateText(false, false);
    if (row) memcpy(FontGraphic::textBuf[false], row.get(), 256 * 172);
    memset(FontGraphic::textBuf[false] + 172 * 256, 0, 20 * 256);
    fontTextTouched(false);
    printSmall(false, 0, 174, words, Alignment::center, FontPalette::navFooter);
    updateText(false);
}

#ifdef HOME_GUEST_HW
// Prepare a complete request while the game is safe to resume. Only the X
// question can give it up. A refused Close or Cancel sends nothing.
static void homePageLeave(unsigned what, bool redesigned) {
    const bool box = showdialogbox;          // SELECT's list stands below; out of "Your DSi" there is nothing
    const auto &folder = ms().romfolder[ms().secondaryDevice];
    const std::string place = folder + "/" + NavGames::mark();
    const bool fits = place.size() + sizeof(HOME_THEN_FOLDER) - 1 < HOME_THEN_AT;
    const std::string here = fits ? place : "sd:/..";
    const unsigned at = CURPOS + PAGENUM * 40;
    const auto mark = fits && homeRow && at < homeRow->size() ? homeThenTile((*homeRow)[at]) : 0;
    HomeSwitchRequest request;
    const bool ready = homeMenuCanStay() && !homeMenuStayed() &&
        homeMenuPlan(request, here, mark, navLibraryRecent(), what);
#if NAV_SELECT_SHEET
    if (redesigned) navSelectViewSuspend(true);
#endif
    dbox_selectMenu = false;
    homeEndDialog("", !ready, [] { return false; });
    if (ready && homeMenuStayed()) {
        coverJobDrop(); gamePreviewRelease(true); gameSfxRelease();
        homeSoundFadeOut();
        for (int i = 0; i < 16; ++i) bgOperations(true);
        if (homeMenuSend(request)) for (;;) swiWaitForVBlank();
        homeSoundFadeBack();
        snd().playWrong();
    }
#if NAV_SELECT_SHEET
    if (redesigned) navSelectViewSuspend(false);
#endif
    showdialogbox = box;
    dbox_selectMenu = box && !redesigned;
}
#ifdef COLD_TILES
// Settings or the manual over the waiting game. False: it could not come, and nothing has changed.
static bool homePageOpens(int op, bool redesigned) {
    if (deferredSaveSettings || navLibraryPending() || navHistoryPending()) navFlushSaveSettings();      // Home is built anew after a change there, and what still waits to be written would be gone
    if (op == NavSelectMenu::Manual) return HomePage::manual();
    using HomePage::Result;
    const Result result = HomePage::settings();
    if (result == Result::System || result == Result::SystemChanged) homePageLeave(HOME_THEN_SYSTEM_SETTINGS, redesigned);
    else if (result == Result::Updates || result == Result::UpdatesChanged) homePageLeave(HOME_THEN_UPDATES, redesigned);
    if (result == Result::Changed || result == Result::SystemChanged || result == Result::UpdatesChanged) {
        const unsigned at = CURPOS + PAGENUM * 40;
        homeMenuReopen(homeRow && at < homeRow->size() ? homeThenTile((*homeRow)[at]) : 0);
        HomePage::visible = false;   // not now: Home goes on as it is
    }
    return result != Result::Failed;
}
#endif
#endif

bool homeThenAsk(unsigned what) {
    if (!homeMenuStayed()) return false;
    const int at = CURPOS + PAGENUM * 40;
    const DirEntry *const tile = homeRow && at < (int)homeRow->size() ? &(*homeRow)[at] : nullptr;
    if (what == HOME_THEN_X && (!tile || ms().kioskMode || tile->name == "..")) return false;
    // Its folder is enough, and its letter if the row stands in one: the tile itself is known by its mark. So a long name goes as well as a short one.
    const std::string here = ms().romfolder[ms().secondaryDevice] + "/" + NavGames::mark();
    snd().playSelect();
    coverJobDrop(); gamePreviewRelease(true); gameSfxRelease();
    homeSoundFadeOut();
    for (int i = 0; i < 16; ++i) bgOperations(true);   // the music's way out
    if (homeMenuAsk(here, tile ? homeThenTile(*tile) : 0, navLibraryRecent(), what)) for (;;) swiWaitForVBlank();   // the exit is on its way
    homeSoundFadeBack();
    return false;
}

// As every start: its cartridge comes, stands, dives and clicks in (homeEnding.h), and its colour takes over from there.
#if QUICK_SWAP && defined(HOME_GUEST)
std::string homeRowPath();
#endif
static void homeStartAlone(const std::string &selected, unsigned index, bool keeps) {
    const auto never = [] { return false; };
    coverJobDrop();
#if QUICK_SWAP && defined(HOME_GUEST)
    if (keeps) {      // the held one stays, and its memory is its own: of the start only the launch voice is read ahead
        HomeEndingGone gone; const bool goes = quickSwapLent(gone);      // six were open: the one chosen for it is pulled in, and its cartridge comes out before this one's
        homeEndingHop(selected, strcasecmp(homeRowPath().c_str(), selected.c_str()) ? homeEndingTitleOf(selected) : navFileOpsTitle(CURPOS), goes ? &gone : nullptr);      // (out of the choice: its tile may be in another row)
        // From the row it is the start as the menu has it, and B calls it back until its cartridge dives: the held game is still whole, and the place it was
        // to wait in is given back by the caller (quickSwapKept).
        if (!goes && !strcasecmp(homeRowPath().c_str(), selected.c_str())) {
            homeStartForget(); homeAheadHops();
            const bool whole = homeEndingPlay([](bool, bool) {}, nullptr, homeStartWords);
            if (homeEndingCalledBack()) { homeStartWords(nullptr); return; }
            if (!whole || homeMenuSwitchSelection(selected, index)) for (;;) swiWaitForVBlank();   // the exit is on its way
            homeEndingPutBack(); homeStartWords(nullptr); homeStartForget();
            homeEndDialog(selected, true, never);
            return;
        }
        homeStartWords("Starting game");
        if (goes) homeEndingWhole();
        homeStartForget(); homeAheadHops();
        for (u32 last = vblankCount; homeStartPlanPiece(selected);) if (vblankCount - last >= 2) { bgOperations(true); last = vblankCount; }
        homeStartReadAhead(selected);      // the launch voice alone (homeAheadBegin): it comes with the click
        if (!homeEndingPlay([](bool, bool) {}) || homeMenuSwitchSelection(selected, index)) for (;;) swiWaitForVBlank();   // the exit is on its way
        homeEndingPutBack(); homeStartWords(nullptr); homeStartForget();
        homeEndDialog(selected, true, never);
        return;
    }
#endif
    homeEndingAsk(selected, navFileOpsTitle(CURPOS));
    homeStartForget();
    const bool whole = homeEndingPlay([](bool, bool) {}, nullptr, homeStartWords);
    if (homeEndingCalledBack()) { homeStartWords(nullptr); return; }
    if (!whole || homeMenuSwitchSelection(selected, index)) for (;;) swiWaitForVBlank();   // the exit is on its way
    homeEndingPutBack(); homeStartWords(nullptr); homeStartForget();
    homeEndDialog(selected, true, never);
}

// Both callers hold NavGameLocation for the exact selected entry.
void homePlayFromMenu(const std::string &name, unsigned index) {
    const auto never = [] { return false; };
    if (!getcwd(path, PATH_MAX)) { homeEndDialog(name, true, never); return; }
    std::string selected(path);
    if (!selected.empty() && selected.back() != '/') selected += '/';
    selected += name;
    if (homeMenuResumeSelection(selected)) return;
    const bool available = homeMenuSwitchAvailable() && homeCanStart(selected);
    if (homeMenuStayed()) {   // no game is held any more: nothing to ask
        // A kind of file, or a name, that only the whole menu starts: it does, on this tile.
        if (!available || HomeSwitch::recordPath(selected).size() >= HOME_SWITCH_PATH_BYTES) { if (gamePreviewFilmUp()) { gamePreviewRelease(true, true); gameSfxRelease(); } if (!homeThenAsk(HOME_THEN_START)) homeEndDialog(selected, true, never); return; }
        homeStartAlone(selected, index, false);
        return;
    }
#if QUICK_SWAP && defined(HOME_GUEST)
    // The held game stays open, and nothing is asked. Six are open: the one left longest ago goes, and one is told before. It can not wait: today's question.
    if (available && !homeEndNow) {
        if (quickSwapFull(selected, navFileOpsTitle(CURPOS))) return;      // (its page opens in the next pass, and leads back here)
        int kept = quickSwapKeep(false, selected);
        if (kept == SwapFull) {
            if (!homeEndAsk({"Six games are open", "closes, and this one starts:", homeEndingTitleOf(quickSwapOldest()), navFileOpsTitle(CURPOS), "Unsaved progress will be lost.", "\uE001 Cancel    \uE000 Start"}, selected, Say::Sixth)) return;
            kept = quickSwapKeep(true, selected);
        }
        if (kept == SwapKept) { homeStartAlone(selected, index, true); quickSwapKept(); return; }      // (it comes back only if nothing started)
        homeEndNow = kept == SwapNotNow;
    }
    homeEndDialog(selected, !available, [&] { return homeMenuSwitchSelection(selected, index); });
    homeEndNow = false;
#else
    homeEndDialog(selected, !available, [&] { return homeMenuSwitchSelection(selected, index); });
#endif
}
void homePlayFromHand(const std::string &name, unsigned index) {
    const NavFooterListFree bar;
    startOverRow = true; homePlayFromMenu(name, index); startOverRow = false;
}
#endif

#ifndef HOME_GUEST
// Rows of SELECT that leave the menu, chosen in a Home that had closed its game: before a page is shown.
static void homeThenLeave() {
	if (homeSwitchThen() == HOME_THEN_SYSTEM_SETTINGS) {
		homeSwitchThenDone();
		navFlushSaveSettings();
#ifdef WIDE_TILES
		leaveToSystemSettings();
#else
		dsiLaunchSystemSettings();
#endif
		return;
	}
	if (homeSwitchThen() == HOME_THEN_UPDATES) {
		homeSwitchThenDone();
#if PORCH_UPDATES && defined(WIDE_TILES)
		leaveToUpdates(true);
#endif
		return;
	}
	if (sys().cardsAreReadOnly()) return;   // Settings and the manual say so and wait for B: on the page, not before it
	const int row = int(homeSwitchThen()) - int(HOME_THEN_ROW);
	if (row != NavSelectMenu::SystemMenu && row != NavSelectMenu::Settings && row != NavSelectMenu::Manual) return;
#ifdef WIDE_TILES
	if (row == NavSelectMenu::Settings && yourDsiHere()) return;      // pages over the row: the browse loop opens them
#endif
	homeSwitchThenDone();
	navFlushSaveSettings();   // as the sheet's own rows do
	if (row == NavSelectMenu::Settings) launchSettings();
	else if (row == NavSelectMenu::Manual) launchManual();
	else exitToSystemMenu();
}
#endif

#if QUICK_SWAP && defined(HOME_GUEST)
// A hop leaves, and nothing leads back from here: the game that comes is the first tile from now on, the one Home came from the second. In place (as a
// tile that was carried: seatInRow) and out of sight, so the next POWER finds the row as it is to be: put in order then, the page came ten refreshes later.
static std::vector<std::vector<DirEntry>> *rowsUp; static SwitchState *rowsAt;      // browseForFile's
void homeRowHop(const char *comes) {
	const SwitchState scrn = *rowsAt; auto &dirContents = *rowsUp; auto &listing = dirContents[scrn];
	if (!navLibraryRecent() || PAGENUM || movingApp != -1) return;
	int tile = -1, to = -1;
	for (int i = 0; tile < 0 && i < 40 && i < (int)listing.size(); i++) {
		if (listing[i].isDirectory) continue;
		const std::string path = homeEntryPath(listing[i]);
		if (to < 0 && homeMenuIsPausedPath(path)) to = i;
		else if (!strcasecmp(path.c_str(), comes)) tile = i;
	}
	if (to < 0 || tile < to) return;
	const bool chosen = tile == CURPOS;
	navCarryRowHold(true);
	std::rotate(listing.begin() + to, listing.begin() + tile, listing.begin() + tile + 1);
	navRelistFolder(listing);
	if (chosen) CURPOS = to;
	rowInOrder = true; getFileInfo(scrn, dirContents, false); rowInOrder = false;
	if (chosen) {
		titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice] = to * titleboxXspacing;
		titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice] = to * 5;
		boxArtLoaded = false;
		gameCaseLeaveNow();
	}
	if (CURPOS == to) {
		navHistoryRemember(navHistoryFolder(), navEntryIdentity(listing[to]), to);
		clearText(false); titleUpdate(false, listing[to].name, to); updateText(false); bannerTextShown = true;
	}
	navCarryRowHold(false);
}
// The path of the tile Home stands on.
std::string homeRowPath() {
	const auto &row = (*rowsUp)[*rowsAt]; const int at = CURPOS + PAGENUM * 40;
	return movingApp != -1 || at < 0 || at >= (int)row.size() || row[at].isDirectory ? std::string() : homeEntryPath(row[at]);
}
// The game whose tile the frame is on was closed in the choice: the tile says Play and its box is what stands above it, as after a Close in the row. Here, unseen,
// before the page comes back. (It said Resume, under its last picture, until the frame had gone to another tile.)
void homeTileClosed() {
	if (!homeMenuPausedSelection() || quickSwapOf(homeRowPath()) >= 0) return;
	homeMenuSelect(homeRowPath()); homeCardStand();
	navHeldDrop(); navObjectReset(); boxArtLoaded = false;
	navFooterBehindSheet(); for (int i = 0; i < 4; ++i) bgOperations(true, false);
}
// Another game runs than at the last visit: "Recently played" has it first from now on.
static void heldIsFirst() {
	const auto *const held = homeMenuPausedGameInfo(); if (!held || !quickSwapMoved()) return;      // (closed in the choice: none is held)
	const bool recent = navLibraryRecent();
	navLibraryHeld(held->ndsPath); navLibraryViewOnly(recent);
}
#endif
std::string browseForFile(const std::vector<std::string_view> extensionList) {
	// The folder-contents accessor (navFolderContents.h) needs the SAME
	// active policy this call is about to use for the listing itself, not an
	// assumed default - see navObjectFolderContentsAnnounce().
	navActiveExtensionList = extensionList;
	// The console's events for the HUD (navInput.h): the volume level can be
	// watched once the power chip can be read, as the volume HUD reads it.
	navConsoleEventsEnable(dsiFeatures() && !sys().i2cBricked());
#if QUICK_SWAP && defined(WIDE_TILES)
	YourDsi::parts.paused = quickSwapCount;
#endif
	{
		// The folder tile reads a folder the way this row would: FAT
		// attributes, the three order files and dirInfo.twlm.ini, all through
		// the row's own readers (navFolderPreviewAttributes() and below). The
		// 3D folder's papers use the same hidden bit, so a game hidden with the
		// menu is on neither.
		NavFolderPreview::Source source;
		source.attributes = navFolderPreviewAttributes;
		source.entry = navFolderPreviewEntry;
		source.applyOrder = navFolderPreviewApplyOrder;
		source.savedOrder = navFolderPreviewSavedOrder;
		source.dirInfo = navFolderPreviewDirInfo;
		source.clock = navTicks;                       // modular system-clock units
		source.clockPerMs = 33514;                     // 33513982 Hz (navTrace.cpp navTicksToUs)
		NavFolderPreview::setSource(source);
		NavFolderContents::setAttributeReader(navFolderPreviewAttributes);
		NavFolderContents::setOrderReader(navFolderFirstNames);
		NavFolderContents::setFolderReader(navFolderStanding);
		navObjectPrepare();                            // the folder's working memory, before the room that is left is looked at below
	}
	if (ms().theme == TWLSettings::EThemeDSi) gameCasePrepare();   // and the open case's
	// Take the box-art scratch FIRST, so the heap probe below measures what is
	// really left rather than 384KB that drawBoxArt is going to claim later.
	tex().reserveBoxArtScratch();
	// The heap probe runs here on purpose: after the theme, the fonts, the
	// de-band buffer set, the photo buffer and now the box-art scratch are
	// allocated, and before the preview's 482KB - which is exactly the point
	// nav_design.md 3.1 sizes the tiers against.
	navInit();
	// Say so, once per browse session, when the rig latency knob is on. A log
	// taken with NAV_IO_DELAY_US set is not a measurement of this machine, and
	// nothing else in the log would reveal it.
	if (navTrace() && ms().navIoDelayUs > 0) {
		char note[112];
		snprintf(note, sizeof(note), "nav: RIG artificial card latency on, %dus per listing step; timings are NOT this machine's",
		         ms().navIoDelayUs);
		navLogNote(note);
	}
	navLibraryInit();
#ifndef HOME_GUEST
	// What was chosen in Home goes into the menu's files, at its first page alone: a menu without its library (another theme) takes over
	// the settings' half only, the notes stay for the menu that has one, and every page would write settings.ini again.
	static bool notesAsked = false;
	if (!notesAsked && HomeNotes::waiting()) { homeNotesDue = true; navDeferSaveSettings(); }
	notesAsked = true;
#endif
	if (navFileOpsFollowSettings()) navDeferSaveSettings();
	auto &fileOpsContext = navFileOpsContext();
	fileOpsContext.gameExtensions.clear();
	for (const auto ext : extensionList) fileOpsContext.gameExtensions.emplace_back(ext);
	#ifdef WIDE_TILES
	std::vector<NavFileOpsNews> news;
	const std::string recoveredFileOps = navFileOpsBootNotice(true, &news);
#else
	const std::string recoveredFileOps = navFileOpsBootNotice(true);
#endif
	if (!recoveredFileOps.empty()) {
		navLogNote(recoveredFileOps.c_str());
		fadeType = true;      // nothing has faded in yet: without this the message waits for its key on a white screen
#ifdef START_PICTURE
		while (startPictureUp) bgOperations(true);   // the start's scene ends first (200 refreshes at the most): the A that skips it must not answer a sheet nobody has seen
#endif
#ifdef WIDE_TILES
		bool said = !news.empty() || sys().cardsAreReadOnly();
		for (const auto &one : news) if (auto page = pageNews(one.what, one.where)) said = pageShow(std::move(page), -1, true) >= 0 && said;
		if (said && sys().cardsAreReadOnly()) said = pageShow(pageSay(Say::CardCheck), -1, true) >= 0;
		if (!said)
#endif
		navFileOpsQuestion(recoveredFileOps, {}, {}, navFileOpsBootDetail());
		fadeType = false;     // and white again: the first page is built unseen and fades in as on every start
		while (!screenFadedOut()) bgOperations(true);
	}
	if (!navLibraryRecent()) navLibraryRememberBrowse();
	if (homeSwitchLaunchPending()) navLibraryBrowseForLaunch(homeSwitchFolder());
#ifndef HOME_GUEST
	else if (homeSwitchThen()) {
		if (homeSwitchThenRecent()) navLibraryViewOnly(true); else { NavGames::goMark(homeSwitchName()); navLibraryBrowseForLaunch(homeSwitchFolder()); }   // else the letter the menu itself was last in
		homeThenLeave();
	}
#endif
	displayNowLoading();
	gameOrderIniPath = std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/extras/gameorder.ini";
	navOrderStore.setPath(gameOrderIniPath);
	recentlyPlayedIniPath = std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/extras/recentlyplayed.ini";
	timesPlayedIniPath = std::string(sys().isRunFromSD() ? "sd" : "fat") + ":/_nds/TWiLightMenu/extras/timesplayed.ini";

	bool displayBoxArt = ms().showBoxArt;

	int pressed = 0;
	int held = 0;
	SwitchState scrn(3);
	vector<vector<DirEntry>> dirContents(scrn.SIZE);
#if QUICK_SWAP && defined(HOME_GUEST)
	rowsUp = &dirContents; rowsAt = &scrn;
#endif
	NavPageEntriesEnd entriesEnd;   // gone before the listing is

	// Where the selection was a pass ago, for navHookChanged(): compared once a pass instead of at each of the
	// 20+ places in this function that move it.
	int prevGenCurpos = CURPOS, prevGenPagenum = PAGENUM;

	navSpanBegin(NavSpanDirScan);
	getDirectoryContents(dirContents[scrn], extensionList);
	navSpanEnd(NavSpanDirScan);
	navHookChanged();
	// Prepare the existing Recent catalogue under the initial loading screen.
	// Its builder temporarily replaces idxBuf, so this must precede the normal
	// active-folder relist below. Never change the selected view to warm it.
	static bool warmedRecent=false;
#ifdef NAV_AHEAD
	// The other row, whole, while the screens are still white: its listing, its place and its picture, so that the first up/down
	// press has both rows at hand like every later one.
	bool warmedOther = false;
	navStartAt("the other row");
	if (!warmedRecent && navLibraryEnabled() && !homeSwitchLaunchPending()) {
		warmedRecent = true;
		warmedOther = true;
		const u32 start = navTicks();
		const bool shown = navLibraryRecent();
		const bool icons = displayGameIcons, border = showSTARTborder;
		if (!shown) navBrowseKeep(dirContents[scrn]);
		navLibraryViewOnly(!shown);
		vector<vector<DirEntry>> other(scrn.SIZE);
		int behindAt = 0;   // the place in Browse behind Recent, from 1
		getDirectoryContents(other[scrn], extensionList);
		if (!other[scrn].empty() && !dirInfoIniFound) {
			if (shown) navBrowseKeep(other[scrn]);
			navHistoryInit();
			const std::string folder = navHistoryFolder(), saved = navHistoryName(folder);
			int at = navHistoryIndex(folder, shown ? CURPOS + PAGENUM * 40 : 0);
			for (size_t i = 0; !saved.empty() && i < other[scrn].size(); ++i) if (navEntryIdentity(other[scrn][i]) == saved) { at = i; break; }
			at = std::max(0, std::min(at, (int)other[scrn].size() - 1));
			PAGENUM = at / 40; CURPOS = at % 40;
			recalculateBoxesCount();
			titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
			titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
			navRelistFolder(other[scrn], !shown);
#ifdef START_PICTURE
			startPictureOnWay(StartFly);
#endif
			getFileInfo(scrn, other, true);
			reloadIconPalettes();
			navEnsureSlot(other[scrn], CURPOS);
			displayGameIcons = showSTARTborder = true;
			extern int titleboxYposDropDown[5];   // the tiles wait above the screen for their fall: at rest for the picture
			int fall[5];
			for (int i = 0; i < 5; ++i) { fall[i] = titleboxYposDropDown[i]; titleboxYposDropDown[i] = 0; }
#ifdef HOME_GUEST
			homeSelection(other[scrn], at);   // "Resume" on the waiting game's tile and in the bar, not "Play"
#endif
			clearText(false);
			titleUpdate(other[scrn][at].isDirectory, other[scrn][at].name, CURPOS);
			updateText(false);
			const bool whole = navTransitionKeep(!shown);
			if (shown && whole) behindAt = at + 1;
			// Its page line and its button hints with it.
			navTransitionCorners(!shown, PAGENUM != 0, file_count > 0 && PAGENUM < (file_count - 1) / 40);
			if (ms().theme == TWLSettings::EThemeDSi) tex().drawShoulders(PAGENUM != 0, file_count > 0 && PAGENUM < (file_count - 1) / 40);
			gameCaseViewRests(!shown, CURPOS);
			navArbiterOwn(shown ? NavArb::CtxBrowse : NavArb::CtxRecent);
			navArbiterConditions(navArbiterBrowseConditions());
			navFooterKeep();
#ifdef HOME_GUEST
			homeMenuSelect({});               // the shown row says its own below
#endif
			for (int i = 0; i < 5; ++i) titleboxYposDropDown[i] = fall[i];
			clearText(false);
			updateText(false);
			displayGameIcons = icons; showSTARTborder = border;
			if (navTrace()) { char note[96]; snprintf(note, sizeof(note), "nav: other row kept=%d time=%luus", whole, (unsigned long)navTicksToUs(navTicks() - start)); navLogNote(note); }
		}
		navPageEntries = nullptr;
		navLibraryViewOnly(shown);
		// The folder Browse stands in belongs to that picture: the first way down brings it along, not only the row that lands.
		if (behindAt) navInFolderBehind(other[scrn].size() == 1 && other[scrn][0].name == ".." ? 0 : other[scrn].size(), behindAt, navFolderLabelTop(), compactFontHeight());
		navRestoreBrowseListing = !shown;   // the shown row's own listing again, from memory
		getDirectoryContents(dirContents[scrn], extensionList);
	}
#endif
#ifdef START_PICTURE
	startPictureOnWay(StartFly);     // a page without another row
	navStartAt("the page flies in");
#endif
	if (!warmedRecent && !homeSwitchLaunchPending()) {   // a Switch launches before Recent could be shown
		warmedRecent=true;
		if (!navLibraryRecent()) {
			std::vector<DirEntry> recent;
			navRecentListing(recent,extensionList);
			const u32 start=navTrace()?navTicks():0;
			if (!recent.empty()) navRelistFolder(recent,true);
			if (navTrace()) {
				char note[96];snprintf(note,sizeof(note),"nav: startup Recent warm entries=%u time=%luus",unsigned(recent.size()),(unsigned long)navTicksToUs(navTicks()-start));navLogNote(note);
			}
		}
	}
	navHistoryInit();
	const std::string navFolder = navHistoryFolder();
	const std::string navSavedName = navHistoryName(navFolder);
	int navSavedIndex = navHistoryIndex(navFolder, navLibraryRecent() ? 0 : CURPOS + PAGENUM * 40);
	if (!navSavedName.empty()) {
		for (size_t i = 0; i < dirContents[scrn].size(); ++i)
			if (navEntryIdentity(dirContents[scrn][i]) == navSavedName) { navSavedIndex = i; break; }
	}
	// Home's Switch (homeSwitch.h): the cursor goes on the target, and the first
	// pass of the loop below launches it.
	bool switchLaunch = false;
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
	bool folderPageDue = false;
#endif
	if (homeSwitchLaunchPending()) {
		for (size_t i = 0; i < dirContents[scrn].size(); ++i)
			if (!dirContents[scrn][i].isDirectory && dirContents[scrn][i].name == homeSwitchName()) {
				navSavedIndex = i;
				switchLaunch = true;
				break;
			}
		if (!switchLaunch) homeSwitchFinish(false, "not in the listing");
	}
#ifdef HOME_GUEST_HW
	uint32_t reopenedTile;
	if (homeMenuReopenTile(reopenedTile)) {
		for (size_t i = 0; i < dirContents[scrn].size(); ++i)
			if (homeThenTile(dirContents[scrn][i]) == reopenedTile) { navSavedIndex = i; break; }
#ifdef WIDE_TILES
		themeLookNow();                              // it may be another theme now: its pages are ready before the screens are lit
#endif
	}
#endif
	bool homeAsked = homeSwitchThen() != 0;
	const u32 homeAskedFrom = vblankCount;
	if (homeAsked) {
		bool there = false;
		for (size_t i = 0; i < dirContents[scrn].size() && !there; ++i)
			if (homeSwitchThenIs(homeThenTile(dirContents[scrn][i]))) { navSavedIndex = i; there = true; }
		if (const unsigned then = homeSwitchThen(); !there && (then == HOME_THEN_X || then == HOME_THEN_START || (then >= HOME_THEN_RENAME && then <= HOME_THEN_CHEATS))) { homeSwitchThenDone(); homeAsked = false; }   // never another tile
		if (homeSwitchThen() == HOME_THEN_PLACE) { homeSwitchThenDone(); homeAsked = false; }   // that was all
	}
	navSavedIndex = std::max(0, std::min(navSavedIndex, (int)dirContents[scrn].size() - 1));
	PAGENUM = navSavedIndex / 40;
	CURPOS = navSavedIndex % 40;
	recalculateBoxesCount();
	titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
	titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;

	if (CURPOS > last_used_box)
	{
		CURPOS = last_used_box;
		titleboxXpos[ms().secondaryDevice]     = CURPOS * titleboxXspacing;
		titleboxXdest[ms().secondaryDevice]    = CURPOS * titleboxXspacing;
		titlewindowXpos[ms().secondaryDevice]  = CURPOS * 5;
		titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
	}

	bool navListingLoaded = false;
	while (1) {
		// V57k. One call for every path that builds a page: the initial listing,
		// a page flip that broke out of the inner loop, and the re-entry after a
		// directory change (browseForFile is re-entered from its caller, so that
		// path arrives here too). It arms the A/B catcher if nobody owns it yet,
		// re-syncs it if a modal loop was reading the pad, and marks the view
		// unsettled - a commit that already announced itself keeps its own state,
		// including a B it banked while the page was being rebuilt.
		navKeyCatcherViewBuilding();
		// Mutates the listing (dirInfo.twlm.ini only, so latent on these cards)
		// and therefore has to be followed by a relist for the same reason the
		// move-app reorder does: the map is keyed by live index.
		navSpanBegin(NavSpanDirUpdate);
		updateDirectoryContents(dirContents[scrn]);
		navSpanEnd(NavSpanDirUpdate);
		navSpanBegin(NavSpanRelist);
		if (!navListingLoaded || dirInfoIniFound) navRelistFolder(dirContents[scrn]);
		navListingLoaded = true;
		navSpanEnd(NavSpanRelist);
		getFileInfo(scrn, dirContents, true);
		navSpanBegin(NavSpanIconPalettes);
		reloadIconPalettes();
		navSpanEnd(NavSpanIconPalettes);
#ifdef NAV_AHEAD
		if (warmedOther) {
			// The button line was last asked for by the other row, for its picture: this row's own again, before the screens come up.
			navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);
			navArbiterConditions(navArbiterBrowseConditions());
			navFooterService(true);   // its final words: nobody has moved to this tile
			// And its page line: the other row's was drawn for its picture, and stood on the top screen until this row was drawn.
			if (ms().theme == TWLSettings::EThemeDSi) tex().drawShoulders(PAGENUM != 0, file_count > 0 && PAGENUM < (file_count - 1) / 40);
			warmedOther = false;
		}
#endif
		// Deliberate, not overhead: the page is not shown until the fade that was
		// started on the press has finished. It is measured so that folder entry's
		// total can be split into work and waiting, which is the whole question
		// behind 727ms against a 250-350ms expectation.
		navSpanBegin(NavSpanFadeWait);
		// Initial Home is still behind the exact paused capture. Its complete
		// page has a separate producer/commit gate and D1 owns publication;
		// an invisible boot fade must never hold that gate.
		if (HG_GUEST_VALUE(true, !homeMenuPreparing()) && !navTransitionHolding() && !rowUnseen &&
		    ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
			while (!screenFadedOut()) { swiWaitForVBlank(); }
		}
		navSpanEnd(NavSpanFadeWait);
		// 17d item 3: what the page actually shows, one line, gradeable by diff.
		navLogPageContents(dirContents[scrn]);
		navSpanEnd(NavSpanFolderEnter);
		navSpanEnd(NavSpanPageFlip);
		nowLoadingDisplaying = false;
		whiteScreen = false;
		if (switchLaunch) {
			// The page stays hidden: no fade-in, no drop-down, no music.
#ifdef HOME_GUEST
		} else if (homeMenuPreparing()) {
			fadeType = true;
			musicplaying = true; // guest is silent; skip boot jingle/dropdown
#endif
#if defined(HOME_GUEST_HW) || QUICK_SWAP_MENU
		} else if (rowUnseen) {
			rowUnseen = false;
			fadeType = true;
#endif
		} else if (navTransitionHolding()) {
			fadeType = true;
		} else if (!musicplaying && ms().theme == TWLSettings::EThemeDSi) {
			// Slow fade in from white. The hardware is full white from 16 of the counter's 31 on: starting at 31 kept the
			// finished menu out of sight for 45 frames, and the tiles fell in there. Both screens come up together.
			extern int screenBrightness;
			screenBrightness = std::min(screenBrightness, 17);
			controlTopBright = true;
			fadeSpeed = false;
			fadeType = true;
			dropDown = true;
			// The row can be seen from here on, and an arrow pressed at it while its tiles still fall is not lost: the loop
			// below finds it as soon as the chosen tile has landed.
#ifdef START_PICTURE
			if (!startPictureUp)   // the start's scene stands over the row, and the key that ends it is not for the row: below
#endif
			if (!switchLaunch) navInputEnable(true);
			bgOperations(true);
		} else {
			fadeType = true; // Fade in from white
			for (int i = 0; i < 5; i++) {
				bgOperations(true);
			}
		}
		navFastFade = false;
		displayGameIcons = true;
		clearText(false);
		updateText(false);

		if (!musicplaying && ms().theme != TWLSettings::EThemeSaturn && !switchLaunch) {
			startAirMusic([] { snd().menuShows(); });	// not while the porch is still there

			controlTopBright = true;
			// The selected tile's frame and name wait for the tile itself.
			while (!screenFadedIn() || !dropDownLanded(CURPOS)) {
				swiWaitForVBlank();
#ifndef HOME_GUEST
				snd().loadOn();
#endif
#ifdef START_PICTURE
				if (!startPictureUp && ms().theme == TWLSettings::EThemeDSi) navInputEnable(true, true);   // the scene has gone: from here on; what is still held ended it
#endif
			}
			// An arrow waits already: the name and its window first, or the row that is asked for writes on the bare wallpaper.
			if (navInputPending() && !bannerTextShown && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()) {
				showSTARTborder = true;   // before: all of it comes in one refresh
				navTitleBack(dirContents[scrn][CURPOS + PAGENUM * 40]);
			}
			musicplaying = true;
		}

		if (topFadeInAfterRefusedLaunch) {
			// Back from a refused launch with both screens white: the top fades in with the bottom first.
			topFadeInAfterRefusedLaunch = false;
			if (!switchLaunch) { controlTopBright = true; while (!screenFadedIn()) { swiWaitForVBlank(); } }
		}
#ifndef HOME_GUEST
		extern void startMarkMenuIsThere(void);
		if (!switchLaunch) startMarkMenuIsThere();	// keys count from here on
#ifdef START_PICTURE
		startPictureAfter();
#endif
#endif
		controlTopBright = switchLaunch; // kept white with the bottom screen until the launch
		fadeSpeed = true; // Fast fade speed
		bool gameTapped = false;
		bool dsiBinariesChecked = false;
		bool hasDsiBinaries = true;
		bool apChecked = false;
		bool checkedDSiWareCompatibleB4DS = false;
		dsiWareRAMLimitMsgPrepped = false;
		int infoCheckTimer = 0;
		bool hasAP = false;

		// Per-title sound: track which entry the cursor is on and how long it
		// has rested there. Comparing the resolved entry index (rather than
		// hooking each individual move) catches d-pad, touch drag and paging
		// alike, and it resets naturally when the directory changes because
		// these live inside the outer loop.
		int sfxLastSel = -1;
		// Sort may have put the frame on another game: what was found out for the start is the last one's.
		auto sheetMenu = [&] {
			const u32 row = navPageGeneration;
			const bool leaves = selectMenu(scrn, dirContents);
			if (row != navPageGeneration) {
				dsiBinariesChecked = apChecked = checkedDSiWareCompatibleB4DS = dsiWareRAMLimitMsgPrepped = hasAP = false;
				infoCheckTimer = 0; sfxLastSel = -1;
			}
			navArtworkFollow();
			return leaves;
		};
        u32 sfxWakeGeneration = menuWakeGeneration();
		int sfxRestFrames = 0;
		bool sfxClipStarted = false;
		// The rest timer on the WALL CLOCK. sfxRestFrames counts browse-loop
		// iterations, so the real rest was 480ms at 50 it/s and 700ms at 34 -
		// the one thing on this path that was not on the same clock the video
		// follows. Rule zero says video follows the wall clock; so does this.
		u32 sfxRestVb = vblankCount;
		bool sfxPreviewStarted = false;
		// The selected game's clip once the row has rested. Asked in every pass of the row, and of a page that lies over it (rowAbove).
		const auto clipOfRest = [&] {
			if ((ms().gameSfx != 0 || ms().gamePreview != 0) &&
#if QUICK_SWAP_MENU
                !printTile() &&
#endif
                HG_GUEST_VALUE(true, !homeMenuPausedSelection())) {
				const int sfxSel = CURPOS + PAGENUM * 40;
				if (sfxSel != sfxLastSel) {
					// Cursor moved: drop the old clip straight away so
					// it fades while the user is still scrolling.
					sfxLastSel = sfxSel;
					sfxRestFrames = 0;
					sfxRestVb = vblankCount;
					sfxClipStarted = false;
					sfxPreviewStarted = false;
					gameSfxRelease();
				} else if (!dirContents[scrn].at(sfxSel).isDirectory) {
					if (sfxRestFrames <= GAMESFX_REST_FRAMES) sfxRestFrames++;

					// The preview goes first, and the clip's file is not
					// opened until the preview has stopped touching the
					// card. Firing both on the same frame stacked their
					// directory lookups into one iteration, and the
					// browse loop only polls keys once per iteration -
					// which is what made quick d-pad taps go missing.
					// The short rest is only taken when the preview will
					// not have to wait on the card: frame 0 resident, or
					// the catalogue saying there is no clip.pv at all.
					// Anything else behaves exactly as it does today, so
					// a preview is never started that then stalls.
					// Preview-first browsing should not wait longer merely because
					// this folder has no resident catalogue entry. Its incremental
					// loader remains cancellable; quiet time is a wall-clock measure.
					const bool navShortRest = navShortRestOk(sfxSel) || (navLibraryEnabled() && ms().gamePreview);
					// And not before the menu's music is read: a clip's sound rides on it. Nor while a folder opens and its row
					// is not there yet. From then on folder and cartridges go by themselves, and what its first game shows is made ready behind
					// them, without a rest: it comes when the folder has gone (gamePreview.cpp, stageLeaving).
					const bool restDone = !homeNotesDue && !snd().reading() && !navObjectFolderHolds() && (navObjectFolderBrings() ? true : navShortRest
					                          ? ((vblankCount - sfxRestVb) >= (u32)ms().navRestVblanks)
					                          : (sfxRestFrames >= GAMESFX_REST_FRAMES));
					const bool wantPreview = restDone && !sfxPreviewStarted && !navChoiceDue;
					const bool wantClip = restDone && sfxPreviewStarted
					                      && !sfxClipStarted && (!gamePreviewBusy() || gamePreviewCanPrepareAudio());

					if (wantPreview || wantClip) {
						// Strip the extension to get the lookup name.
						const std::string &sfxName = dirContents[scrn].at(sfxSel).name;
						char sfxStem[192];
						size_t sfxCut = sfxName.find_last_of('.');
						if (sfxCut == std::string::npos || sfxCut == 0) sfxCut = sfxName.size();
						if (sfxCut < sizeof(sfxStem)) {
							memcpy(sfxStem, sfxName.c_str(), sfxCut);
							sfxStem[sfxCut] = 0;
							if (wantPreview) {
								// Navigation history already has an idle-time save and is
								// flushed on launch/exit. Do not rewrite it in the short
								// preview-start window on every cursor move.
								gamePreviewMarkRest();
								// Frame 0 out of RAM when the ring has
								// it: straight into the ease-in on THIS
								// iteration with no card read, which is
								// the difference between the owner's
								// 150ms and half a second.
								if (!(navF0Ready(sfxSel) && !(besideExact(dirContents[scrn].at(sfxSel).beside) & NavBeside::Preview)
								      && gamePreviewPrimeFrame0(sfxStem, navF0Frame(sfxSel),
								                               navF0Palette(sfxSel), navF0Fps(sfxSel),
								                               navF0FrameCount(sfxSel))))
									gamePreviewSelect(sfxStem);
								sfxPreviewStarted = true;
							} else {
								gameSfxSelect(sfxStem, navGameKey(CURPOS, Kept::Sound));
								sfxClipStarted = true;
							}
						} else {
							// Unusable name: stop retrying BOTH. The old
							// guard only stopped the clip, which worked
							// because wantPreview fired on one exact
							// iteration count; it is now edge-triggered
							// on a flag, so the flag has to be set here
							// too or neither would ever start.
							sfxPreviewStarted = true;
							sfxClipStarted = true;
						}
					}
				}
			}
		};
#ifdef WIDE_TILES
		const RowRests alive([&](bool again) {
			const int at = CURPOS + PAGENUM * 40;
			if (at >= (int)dirContents[scrn].size()) return;
			boxArtFound = true; boxArtFilename = dirContents[scrn].at(at).name.c_str();     // a carry may have put the list in another order since the row said so
			if (again && !gamePreviewOwnsTopScreen()) sfxLastSel = -1;      // as after a move: the rest is counted anew
			clipOfRest();
			if (again && HG_GUEST_VALUE(gameCaseStandsHere(), false)) sfxRestVb -= ms().navRestVblanks;      // back from its box: nobody is on the way to another game, the clip is looked for at once
		});
#endif
		bool pageCounterBelow = navPageOnBottom();
		// A row with nothing in it says so where a title stands: nothing played yet, or a new card.
		// Asked each time: the search that finds no games ends while the row is on show (navGamesRenewed). Home stands over a game.
		auto emptyRowSpeaks = [] {
			navNoGamesRow = HG_GUEST_VALUE(!navLibraryRecent() && file_count == 0 && NavGames::none(), false);
			return navLibraryRecent() || navNoGamesRow;
		};
		auto drawEmptyRow = [&] {
			if (navNoGamesRow) writeBannerText(u"No games on this card yet", u"No games on this card yet\nCopy games to the SD card with a computer", true);
			else writeBannerText("No games played yet", "No games played yet");   // set as every title, with the line over it
			bannerTextShown = true;
		};
#ifndef HOME_GUEST
		// Another theme (themeLive.h): what the page shows, while nothing of it is seen, and then all of it.
		auto themeArrives = [&] {
			themeDidAt("page");
			navDeferSaveSettings(); navChoiceDue = true;   // chosen by hand: on the card before the next clip
			// The page's own things in the new letters, beneath the picture that still stands, and then all of it at once.
			// The lower screen first: the circle opens over it (graphics/themeCircle.h) and is not at the upper one before that is drawn too.
			boxArtLoaded = bannerTextShown = shouldersRendered = false;
			if (CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()) navTitleBack(dirContents[scrn].at(CURPOS + PAGENUM * 40));
			else { clearText(false); if (emptyRowSpeaks()) drawEmptyRow(); updateText(false); }   // the list's words may still stand there
			themeDidAt("title");
			int firstIcon, icons;                                       // a theme may bring its own for a file without a picture
			navSlotWindow(firstIcon, icons);
			for (int i = firstIcon; i < firstIcon + icons; i++) navIconUpdate(dirContents[scrn], i);
			themeDidAt("icons");
			for (int i = 0; i < 12 && (!i || !navFooterCommitted()); ++i) { navFooterService(true); bgOperations(true); }
			themeLiveLower();
			graphicsThemeTop();
			refreshShoulders();
			themeDidAt("top");
			const bool cover = boxArtFound && ms().showBoxArt && !gamePreviewSuppressCover();   // else its clip comes, later
			for (int i = 0; i < 24 && (!i || !navFooterCommitted() || (cover && !boxArtLoaded) || !navObjectDressed()); ++i) {
				navRingCentre(CURPOS + PAGENUM * 40, (int)dirContents[scrn].size());
				updateBoxArt();
				navFooterService(true);
				bgOperations(true);
			}
			themeLiveShow();
			sfxLastSel = -1; sfxRestFrames = 0; sfxRestVb = vblankCount; sfxPreviewStarted = sfxClipStarted = false;
		};
#endif

#ifndef HOME_GUEST
        while (homeWaitsAhead()) { }         // before the row stands: no tile's word changes under one's eyes
        waitsSelection(dirContents[scrn], CURPOS + PAGENUM * 40);
#endif
#ifdef HOME_GUEST
        homeSelection(dirContents[scrn], CURPOS + PAGENUM * 40);
        homeRow = &dirContents[scrn];
        if (homeMenuPreparing()) {
            navInFolderRow();                       // before the title: the folder has the name and the count
            currentBg = 1;
            displayGameIcons = file_count != 0;
            showSTARTborder = CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size();
            if (showSTARTborder) {
                const auto &entry = dirContents[scrn][CURPOS + PAGENUM * 40];
                titleUpdate(entry.isDirectory, entry.name, CURPOS);
                bannerTextShown = true;
            } else if (emptyRowSpeaks()) drawEmptyRow();
            refreshShoulders();
            updateText(false);
            // Footer production reads the same live owner/conditions as
            // Browse's input loop; install them before preparing Home.
            navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);
            navArbiterConditions(navArbiterBrowseConditions());
            homeMenuPageReady();
        }
#endif

		// Up/down: the rows move first, the rest is done meanwhile.
		// unseen: behind Home's closed page, without the motion and its sound.
		auto turnRow = [&](bool nextRecent, auto &&before, bool unseen = false) {
#if QUICK_SWAP
            navHeldVertical(!nextRecent);
            if (!unseen && otherRowElsewhere(dirContents[scrn], nextRecent)) navHeldGoes();      // the card or the folder goes with the press, not when the other row has been read
#endif
			if (unseen) navTransitionKeep(!nextRecent); else navTransitionBegin(true, nextRecent ? -1 : 1);      // (its picture has the icons of the row on screen, and the next row's go over them)
			before();
			if (nextRecent) {
				navTraceHud(1, 0x4001);
				navLibraryRememberBrowse();
				navTraceHud(1, 0x4002);
				if (!dirInfoIniFound) navBrowseKeep(dirContents[scrn]);
			} else navRestoreBrowseListing = true;
			navTraceHud(1, 0x4003);
			if (gameCaseStaysAcross()) gameCaseStayAcross(); else gameCaseLeave(true);
			navTraceHud(1, 0x4004);
			// The Browse/Recent row swap replaces the page too, by one that is seen coming: what is pressed now is for it.
			// Nobody sees the one behind Home's closed page: nothing pressed in the dark is for it.
			navKeyCatcherViewChanging(unseen ? 0 : navKeyCatcherKeys());
			navTraceHud(1, 0x4005);
			navInputEnable(true);
			navLibrarySetRecent(nextRecent);
			navTraceHud(1, 0x4006);
			navRingAbandon(); if (!unseen) snd().playSelect();
			navTraceHud(1, 0x4007);
			clearText(); updateText(false); showSTARTborder = bannerTextShown = boxArtLoaded = shouldersRendered = false;
			navDeferSaveSettings();
			if (!unseen) navInputTurnsAhead();
		};
		// The presses the rows have answered already (navTransitionTurnAhead): two of them lead back to this very row. True: one
		// is left, and the other row is the one to read.
		auto rowTurnedOn = [&] {
			navInputTurnsAhead();
			while (const unsigned ahead = navTransitionAhead()) {
				const unsigned key = navInputPoll(nullptr);
				if (key != (navLibraryRecent() ? KEY_DOWN : KEY_UP)) { navTransitionCaughtUp(ahead, true); break; }
				if (ahead == 1) return true;
				navInputPoll(nullptr); navTransitionCaughtUp(2, false); snd().playSelect();
			}
			return false;
		};

        navInFolderRow();
        navFolderBringRow(dirContents[scrn], true);
        navObjectRowComes(PAGENUM ? -1 : !dirContents[scrn].empty() && dirContents[scrn][0].name == "..");   // before its first picture
        if (navTransitionHolding()) {
            if (rowTurnedOn()) { turnRow(!navLibraryRecent(), [] {}); return "null"; }
            currentBg = 1;
            displayGameIcons = file_count != 0;
            showSTARTborder = CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size();
            if (showSTARTborder) {
                const auto &entry = dirContents[scrn][CURPOS + PAGENUM * 40];
                titleUpdate(entry.isDirectory, entry.name, CURPOS);
                bannerTextShown = true;
                if (entry.isDirectory && navObjectFolderAwaited(navObjectIdentity(entry.name.c_str()))) navObjectAnnounce(entry.name.c_str(), false);   // the folder just left rises with its row, not after it
            } else if (emptyRowSpeaks()) drawEmptyRow();
            updateText(false);
            navTwoPhaseRowReady();
            navTraceState("navigation.row.ready");
            navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);
            navArbiterConditions(navArbiterBrowseConditions());
            // Its page line and page arrows too. Into a folder that is still opening they come right after the row: it waits for nothing that can follow.
            const bool rowFirst = navObjectFolderOpens();
            if (!rowFirst) { refreshShoulders(); navFooterWithRow(); }
            while (!navTransitionPlay(ms().theme != TWLSettings::EThemeDSi ? 0 : navLibraryRecent() ? KEY_DOWN : KEY_UP, gameCaseStaysAcross() ? NavEarlySameTop : 0, CURPOS))
                if (rowTurnedOn()) { turnRow(!navLibraryRecent(), [] {}); return "null"; }
            if (rowFirst) { navFooterWithRow(); refreshShoulders(); }
            navThingsRowChanges();
        }

		while (1) {
			// V57k. The page is up and this loop is about to take input: from
			// here an A edge acts on what the player can actually see. It also
			// takes the pad back from any modal loop that ran in the previous
			// outer pass, re-syncing the level so a key that loop is still
			// holding is not read as a fresh press.
			navKeyCatcherViewReady();
			// The input arbiter (navInput.h): this loop owns the pad, as Browse
			// or Recent. Free when it already did; after a dialog or the
			// carry, keys still held from there are stale here until let go.
			navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);
			navKeyTraceDrain();
			if (switchLaunch) stopSoundPlayed = true;   // nothing settles on a page nobody sees
			if (!stopSoundPlayed) {
				if (ms().theme == TWLSettings::EThemeDSi &&
					 CURPOS + PAGENUM * 40 <= ((int)dirContents[scrn].size() - 1)) {
					needToPlayStopSound = true;
				}
				stopSoundPlayed = true;
			}

			refreshShoulders();

			// u8 current_SCFG_MC = REG_SCFG_MC;

			// Power saving loop. Only poll the keys once per frame and sleep the CPU if there is nothing
			// else to do
			do {
				// Home's Switch: no key is read before the launch below; one pressed
				// during the hidden start must not move the cursor off the target.
				if (switchLaunch) { pressed = held = 0; break; }
				// What Home asked for, once the tile has its title. An empty folder never has one; and nothing waits for ever.
				if (homeAsked && (bannerTextShown || dirContents[scrn].empty() || vblankCount - homeAskedFrom > 600)) { pressed = held = 0; break; }
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
				if (folderPageDue) {      // Y on a folder in hand: back in the row it opens its page, as Y does there
					folderPageDue = false; showSTARTborder = true;
					navTitleBack(dirContents[scrn].at(CURPOS + PAGENUM * 40));
					pressed = held = KEY_Y; break;
				}
#endif
				{
					// One place says how long the PREVIOUS iteration cost, which
					// is the ring's back-off signal, and snapshots the clip's
					// refill counter so the ring can tell whether
					// gameSfxService() has already spent this iteration's one
					// card read.
					static u32 navPrevIterVb = 0;
					const u32 navNowVb = vblankCount;
					navRingNewIteration(navPrevIterVb ? (navNowVb - navPrevIterVb) : 1);
					navPrevIterVb = navNowVb;
				}
				navArbiterConditions(navArbiterBrowseConditions());
				navInputEnable(ms().theme == TWLSettings::EThemeDSi);
				scanKeys();
				pressed = keysDown();
				held = keysDownRepeat();
				// What the input arbiter has decided is not this loop's to read
				// again: SELECT, and every key held under it (its combo, or
				// nothing); a shoulder it holds back for the L+R hold.
				{
					const unsigned navDecided = navArbiterJudge();
					pressed &= ~navDecided;
					held &= ~navDecided;
				}
				unsigned navMove = 0;
				bool navMoveRepeat = false;
				if (ms().theme == TWLSettings::EThemeDSi) {
					// One press a pass, in the order they went down: a button behind an arrow means the tile the arrow leads to.
					if (!navInputButtonFirst()) navMove = navInputPoll(&navMoveRepeat);
					pressed = (pressed & ~NavDpad::Mask) | navMove;
					held = (held & ~NavDpad::Mask) | navMove;
				}
				// The lid is not a press. bgOperations() below puts the menu to
				// sleep (customSleep) and wakes it where it was; read here as a
				// key, closing the lid broke out to the release further down,
				// which let go of the title's preview and clip before the sleep
				// could hold them - the "starts over after the lid" (lane/lid-audit).
				pressed &= ~KEY_LID;
				held &= ~KEY_LID;
				if (CURPOS != prevGenCurpos || PAGENUM != prevGenPagenum) {
					navHookChanged();
					prevGenCurpos = CURPOS;
					prevGenPagenum = PAGENUM;
				}
				// V57k. ONE catcher owns KEY_A and KEY_B for this loop, and it is
				// armed continuously from the moment this browse state machine starts
				// building a page until a launch hands control away. Assignment, not
				// OR: libnds's own keysDown() is REPLACED for these two keys rather
				// than merged with them, and that is deliberate.
				//
				// Merging loses presses two ways. First, keysDown() can report A and
				// B in the same iteration - one iteration is often longer than the
				// gap between two presses, the operator's own traces contain
				// iterations of 152ms, 213ms and 227ms against a ~220ms A-to-B
				// interval - and this pass acts on one of them and throws the other
				// away with its local `pressed` when it returns to rebuild the page.
				// The catcher hands over the OLDER one and keeps the other banked for
				// the next iteration, so both act, in the order they were pressed.
				// Second, the prologue of a page rebuild runs no scanKeys() at all,
				// so keysDown() there compares the first scan of the NEW page against
				// the last scan of the old one: an A pressed while the folder was
				// opening and still held when it finishes is reported as a fresh
				// press and activates whatever the new page put under the cursor. The
				// catcher saw that edge and discarded it by the rule, and replacing
				// the bits is what makes that stick.
				//
				// Nothing is lost by the replacement: the catcher is sampled every
				// VBlank while it is armed, and it is armed at every point this line
				// is reached, so it has already seen every edge keysDown() could
				// report here - and it also samples once more inside the take, for an
				// edge that arrived since the last VBlank.
				//
				// `late` means the edge crossed a view change, which for B is exactly
				// what the V43 Back latch existed to do; the log lines keep their old
				// wording so the operator's traces still read the same. An A is never
				// late: a view change discards it (see navInput.h).
				{
					bool navLateEdge = false;
					const unsigned navCaught = navMove ? 0 : navKeyCatcherTake(navLateEdge);
					// Every key the catcher owns (navKeyCatcherKeys: A, B, X, Y, START).
					pressed = (pressed & ~navKeyCatcherKeys()) | navCaught;
					held    = (held    & ~navKeyCatcherKeys()) | navCaught;
					if (navCaught && navTrace()) {
						if (navLateEdge) navLogNote("nav: back latch delivered");
						else {
							char note[64];
							snprintf(note, sizeof(note), "nav: idle latch delivered keys=%u", navCaught);
							navLogNote(note);
						}
					}
				}
				// The pen before the two places below that take every key away: a waiting tap is one of them.
				touchRead(&touch);
#ifdef START_PICTURE
				if (const unsigned hurried = startPictureHurried() | (startPictureHasPen() ? KEY_TOUCH : 0)) { pressed &= ~hurried; held &= ~hurried; }
#endif
				if (int x, y; navPenTake(x, y, pressed)) { touch.px = x; touch.py = y; pressed |= KEY_TOUCH; held |= KEY_TOUCH; }
#ifdef HOME_GUEST_HW
				// In "Recently played" B closes Home (the hook in menuHome.cpp): it is not the menu's. There
				// the menu's own B leaves the row, and this pass took it before the
				// screen wait: a kept Home came back with the selection moving by itself (emulator).
				// And once Home is being put aside, no key is the menu's.
				// A B that had to wait behind another button was passed over there: it closes Home from here.
				if (menuHomeAsideDue()) pressed = held = 0;
#if QUICK_SWAP && defined(HOME_GUEST)
				else if (quickSwapWanted() || quickSwapUp()) pressed = held = 0;      // the choice's (and what it had is gone from the queues: quickSwapPage.cpp keysGone)
#endif
				else if ((pressed & KEY_B) && menuHomeBackIsGame()) { menuHomeBack(); pressed = held = 0; }
#endif
				// The input arbiter's decisions for this pass (navInput.h). The
				// shoulders' pages already came through the D-pad queue above. L+R
				// held through its 0.5 s ring is a hook's (common/navHooks.h). SELECT: a tap
				// opens the SELECT menu, SELECT+X the default folder, both in the dispatch
				// below.
				navArbiterBrightnessService(dsiFeatures() && ms().consoleModel < 2);
				for (unsigned action; (action = navArbiterTake()) != 0;) {
					if (action == NavArb::ActHookHold) navHookHoldDone();
					else if (action == NavArb::ActSelectMenu) navSelectMenuRequested = true;
					else if (action == NavArb::ActDefaultFolder) navDefaultFolderRequested = true;
				}
				navHookHoldRing(navArbiterRing());
				// A hook adds its keys after the catcher, so that an A or B of its own is not masked out above.
				navHookKeys(keysHeld(), &pressed, &held);
				if (NavDpad::freshHorizontal(pressed, navMove, navMoveRepeat,
				                             navHookOtherKeys()))
					edgeBumpSoundPlayed = false;
				if (homeAsked) { pressed = held = 0; navSelectMenuRequested = navDefaultFolderRequested = false; }   // nor a key before it
				const u32 physicalKeys = keysHeld(); const bool physicalKeysHeld = physicalKeys != 0; porchUpdatesPass(pressed || held || (physicalKeys & ~KEY_LID));
				navHookStandsOn(CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size() ? CURPOS + PAGENUM * 40 + 1 : 0);
				if (pressed || held || physicalKeysHeld) {
					navDeferredSaveActivity(); navHistoryActivity();
				}
				const bool fileOpsBusy = navBrowseWorks();
				if (fileOpsBusy) {
					pressed = held = 0;
					navSelectMenuRequested = navDefaultFolderRequested = false;
					carryResultService();   // the top screen shows a carry's result meanwhile
				}
#ifdef HOME_GUEST_HW
				// Home's page is still dark (the landing below lights it): no key acts on what nobody sees. X and A would ask
				// their questions there, and the next A, pressed because the screen stays dark, would be the yes.
				if (homeMenuLandWaits()) {
					pressed = held = 0;
					navSelectMenuRequested = navDefaultFolderRequested = false;
				}
#endif
				// A button pressed before the title is back (a sheet has just gone): the title first, or its answer does not know the tile.
				if (!fileOpsBusy && !bannerTextShown && (held & (KEY_A | KEY_Y | KEY_X | KEY_START)) && navLibraryEnabled()
				    && ms().theme == TWLSettings::EThemeDSi && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()) {
					navTitleBack(dirContents[scrn].at(CURPOS + PAGENUM * 40));
				}
				if (!fileOpsBusy) {
					if (held || navSelectMenuRequested || navDefaultFolderRequested) break;
					if (navNewFolderRequested || (bannerTextShown && !physicalKeysHeld && porchUpdatesAsks())) break;
#if NAV_RENAME_PROTOTYPE
					if (navRenameRequested) break;
#endif
				}

				if (!fileOpsBusy) {
				boxArtFound = ((CURPOS + PAGENUM * 40) < ((int)dirContents[scrn].size()));
				if (boxArtFound) {
					boxArtFilename = dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str();
					navHistoryRemember(navHistoryFolder(), navEntryIdentity(dirContents[scrn][CURPOS + PAGENUM * 40]), CURPOS + PAGENUM * 40);
				}
				navRingCentre(CURPOS + PAGENUM * 40, (int)dirContents[scrn].size());
				updateBoxArt();
				if (navInputPending()) continue;
				if (ms().theme < 4) {
					while (dboxInFrame) {
						bgOperations(true);
					}
				}
				dbox_showIcon = false;
				dbox_selectMenu = false;

				if (ms().macroMode && ms().theme == TWLSettings::EThemeSaturn) {
					printSmall(false, 4, 4, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
					printSmall(false, 256-4, 4, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
				}
				if (CURPOS + PAGENUM * 40 < ((int)dirContents[scrn].size())) {
					const bool windowOpens = ms().theme == TWLSettings::EThemeDSi && currentBg != 1;
					currentBg = (ms().theme == TWLSettings::EThemeSaturn ? 0 : 1), displayBoxArt = ms().showBoxArt;
					if (!bannerTextShown) {
						navEarlyDisarm();   // a half-written title is no picture to keep
						clearText();
						titleUpdate(dirContents[scrn].at(CURPOS + PAGENUM * 40).isDirectory,
								dirContents[scrn].at(CURPOS + PAGENUM * 40).name, CURPOS);
						bannerTextShown = true;
						if (windowOpens) { updateText(false, false); navPanelWithText(); }   // the panel, its title and the frame in one refresh
					}

                    if (sfxWakeGeneration != menuWakeGeneration()) {
                        sfxWakeGeneration = menuWakeGeneration();
                        sfxLastSel = -1;
                        sfxClipStarted = sfxPreviewStarted = false;
                        sfxRestFrames = 0;
                        sfxRestVb = vblankCount;
                    }
					clipOfRest();
#ifndef HOME_GUEST
                    // Only prefetch launch checks in the ordinary menu.
                    // Scanning the options store here stalls a playing clip.
                    // The launch and Options paths still do their own checks.
                    // And never while a preview or its sound is wanted or runs: these
                    // checks hold the loop for a long time (the freeze half a second
                    // into nearly every preview). A launch then does them.
					if ((infoCheckTimer < 30) && (bnrRomType[CURPOS] == 0) && (isHomebrew[CURPOS] == 0)
					    && (infoCheckTimer < 29 || ((sfxPreviewStarted || (!ms().gamePreview && ms().gameSfx == 0))
					        && !gamePreviewBusy() && !gamePreviewOwnsTopScreen() && !gameSfxPriming() && !gameSfxAudible()))) {
						if (!isDSiWare[CURPOS]) {
							// The options store is 256 KB to search: a piece a pass, or the box above stands and a key waits.
							bool searched = infoCheckTimer < 29;
							if (!searched && !navInputPending() && !navCardBudgetTaken()) {
								const GameCaseSways on;
								searched = !perGameSettingsAhead(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
								navTakeCardBudget();
							}
							if (searched) infoCheckTimer++;
							if (infoCheckTimer == 30) {
								const GameCaseSways on;   // nds-bootstrap's files and the list in them
								if (!dsiBinariesChecked) {
									hasDsiBinaries = checkDsiBinaries(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str(), CURPOS);
								}
								dsiBinariesChecked = true;
								if (!apChecked && checkIfShowAPMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name)) {
									hasAP = checkRomAP(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str(), CURPOS, [] { return !navInputPending(); });
								}
								apChecked = !navInputPending();   // a key ended it: a start asks for itself
							}
						} else if (isDSiWare[CURPOS] && ((!dsiFeatures() && (!sdFound() || !ms().dsiWareToSD)) || bs().b4dsMode) && ms().secondaryDevice) {
							infoCheckTimer++;
							if (infoCheckTimer == 30) {
								if (!checkedDSiWareCompatibleB4DS) {
									dsiWareCompatibleB4DS();
								}
								checkedDSiWareCompatibleB4DS = true;
								if (!dsiWareRAMLimitMsgPrepped) {
									dsiWareRAMLimitMsgPrep();
								}
							}
						}
					}
#endif
				} else {
					if (displayBoxArt && !rocketVideo_playVideo) {
						if (!navObjectOnStage()) clearBoxArt();   // a folder on its way out gives the screen back itself
						displayBoxArt = false;
					}
					navObjectRelease(); // nothing selected: no object
					if (ms().gameSfx != 0 && sfxLastSel != -1) { sfxLastSel = -1; sfxRestFrames = 0; sfxRestVb = vblankCount; sfxPreviewStarted = false; gameSfxRelease(); }
					if (emptyRowSpeaks()) {
						currentBg = 1; displayGameIcons = false;
						if (!bannerTextShown) { clearText(false); drawEmptyRow(); }
					} else {
						bannerTextShown = false; clearText(false); currentBg = 0;
					}
					showSTARTborder = rocketVideo_playVideo = (ms().theme == TWLSettings::ETheme3DS ? true : false);
				}
				if (ms().theme == TWLSettings::EThemeHBL) {
					printLarge(false, 0, 142, "^", Alignment::center, FontPalette::overlay);
					printSmall(false, 4, 174, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
					printSmall(false, 256-4, 174, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
				} else if (ms().macroMode && ms().theme != TWLSettings::EThemeSaturn) {
					printSmall(false, 4, 152, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
					printSmall(false, 256-4, 152, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
				}
#if !defined(HOME_GUEST) || HOME_WRITES
				if (const int at = CURPOS + PAGENUM * 40; bannerTextShown && !held && !physicalKeysHeld && !navTransitionActive() && at < (int)dirContents[scrn].size()
				    && navLiftHintDue(navEntryHere(dirContents[scrn][at]) && !dirInfoIniFound)) { clearText(false); titleUpdate(dirContents[scrn][at].isDirectory, dirContents[scrn][at].name, CURPOS); }
#endif
				updateText(false);
#ifdef HOME_GUEST
                // After a no the cartridge turns back above the row that stands again: nothing else in this time, until a key comes.
                while (homeEndingTurnsBack() && !navInputPending()) bgOperations(true);
#endif
                // A relisted Recent/reset result belongs to the new visible row.
                if (!whiteScreen && screenFadedIn() && !navTransitionActive()) navFxListingReady();
				buttonArrowTouched[0] = ((keysHeld() & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, false));
				buttonArrowTouched[1] = ((keysHeld() & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, true));
				// Audio before video, every tick. The clip's ring drains in
				// real time on the audio thread whether or not this loop keeps
				// up, and the video's 12KB reads can stretch an iteration well
				// past a frame - so the small sequential clip read gets the
				// card first, unconditionally.
				gameSfxService();
				if (navInputPending()) continue;
#ifdef HOME_GUEST
                // One visible neighbour can claim this pass before a clip
                // takes the card. Do not block a pending navigation edge.
                if (navTwoPhaseActive && !navCardBudgetTaken() && !cardRunBusy()) {
                    const int next=navNextPendingSlot();
                    if (next>=0 && navSlotInWindow(next)) {
                        navStreamPageSlot(dirContents[scrn],true);
                        if (navInputPending()) continue;
                    }
                }
#endif
                gamePreviewTick();
#ifdef WIDE_TILES
				if (!held && !physicalKeysHeld && !fileOpsBusy && !navTransitionActive() && !navInputPending() && !navCardBudgetTaken() && !cardRunBusy() && vblankCount - sfxRestVb > 20
				    && !navFoldersWait() && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()) {
#if HOME_UPDATES && defined(PORCH_ONLINE)
					homeUpdatesServer();
#endif
					if (gameTilesFor(CURPOS)) gameTilesAhead(navSlotPath(CURPOS), dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
					if (folderTilesFor(CURPOS)) folderTilesAhead(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
					else folderTilesForget();
				}
				if (fileOpsBusy) folderTilesForget();
#endif
				{
					// A box that a press sent away with nothing else chosen (a touch beside the tiles) comes back with the
					// answer that this game has no clip.
					static bool boxSpokenFor = false;
					const bool now = gamePreviewCaseFallback();
					if (now && !boxSpokenFor && boxArtLoaded && ms().theme == TWLSettings::EThemeDSi && navLibraryEnabled() && !gameCaseHasStage() && !navObjectOnStage()) boxArtLoaded = false;
					boxSpokenFor = now;
				}
				if (navInputPending()) continue;
				// Preview exit can finish inside this idle loop, without another
				// key edge returning us to the outer loop's initial refresh.
				refreshShoulders();
				if (pageCounterBelow != navPageOnBottom()) {
					pageCounterBelow = navPageOnBottom();
					// The idle loop can run without another key press. Restore
					// the shoulders/counter now, not only at the outer input loop.
					if (!gamePreviewOwnsTopScreen()) {
						showLshoulder = PAGENUM != 0;
						showRshoulder = file_count > 0 && PAGENUM < (file_count - 1) / 40;
						tex().drawShoulders(showLshoulder, showRshoulder);
						shouldersRendered = true;
					}
				}
				// Last, after both of the readers that have priority over it,
				// and it stands down entirely unless every gate holds.
				navRingCentre(CURPOS + PAGENUM * 40, (int)dirContents[scrn].size());
				// (Past games with clips the case stands in plain paper and nobody sees their covers: read all the same, each step of the
				// row waited a refresh and a half for them.)
				const bool coversRead = gameCaseCoversStep();   // the row's covers: ahead of the flat ones
				if (keysHeld() & (KEY_LEFT | KEY_RIGHT)) { if (!gameCaseRowOnly() && !gameCaseRowCovers()) navRingSlideService(); }
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
				// (what the new selection shows comes after the waiting game's card has gone: some eight refreshes)
				else if (navHeldLeaves() && vblankCount - sfxRestVb < 20) {}
#endif
				// Covers for the row of a folder that is just opening: not before the row is there. Nor beside its first game's own artwork, which takes a cover's place.
				else if (navObjectFolderHolds() || gameCaseFirstReads()) {}
				else if (!coversRead && !gameCaseUsedCard()) navRingService();
				navSwapPixelsPoll();
				// Both things guarded by this are card WRITERS - an INI rewrite and a log append,
				// both through libfat - so they get the same quiesce rule as the ring's reads:
				// nothing of ours starts while the ARM7 still has a chunk of somebody else's
				// transfer in flight. Like the ring's gate 5, !cardRunBusy() is expected to be
				// redundant today - cardRunBusy() can only be true while gamePreviewBusy() or
				// gamePreviewOwnsTopScreen() is already true - and it is here for the same
				// reason: it is what keeps the rule true if that ever stops holding.
				} // File operations do not restart a preview while waiting to write.
				const bool navIdle = !held && !physicalKeysHeld && !gamePreviewBusy() && !gameSfxPriming()
				                     && !gamePreviewOwnsTopScreen() && !cardRunBusy() && !navInputPending()
				                     ;
				// The WRITERS below (history, settings, the log) also wait until
				// nothing is animating: a history save is 40-75 ms and a settings
				// save 90-110 ms of frozen main loop, and in v59e28 one of each
				// landed in the middle of Back's hop - the stutter the owner saw.
				// "Quiet" means the top-screen object will stay still for the next
				// half second (no transition, no Back, no paper in the air or about
				// to pop) and the row is not sliding. Reads - the folder contents
				// scan, page streaming - keep going: arrivals need them. The folder
				// tiles' reads are the exception: they are decoration, and wait for
				// the same stillness as the writers (see below).
#if MENU_POWER_TAP_REPLY
				// ...and the POWER-tap reply is not on screen: a 40-110 ms write
				// would freeze its "?" mid-hop.
				const bool writeQuiet = navIdle && !navTransitionActive() && navObjectQuietFor(30) && !powerReplyActive()
#if QUICK_SWAP && defined(HOME_GUEST)
                    && !menuHomeHopDue()
#endif
                    ;
#else
#if QUICK_SWAP && defined(HOME_GUEST)
				// Once the loader has said yes to a swap the card takes nothing more: what waits is written at the next visit. (Tried all the same,
				// it held the swap up for three seconds, and a Home with a refused write is not kept: the next one began from nothing.)
				const bool writeQuiet = navIdle && !navTransitionActive() && navObjectQuietFor(30) && !menuHomeHopDue();
#else
				const bool writeQuiet = navIdle && !navTransitionActive() && navObjectQuietFor(30);
#endif
#endif
#ifndef HOME_GUEST
				if (!held && !physicalKeysHeld) navSpareMemory();   // also while a clip runs
#endif
#ifdef HOME_GUEST_HW
				if (writeQuiet) topHeldPhotoStep(24);      // quick swap or a page had the room of the held card's small picture: it is there again before the row goes back to that card
#endif
				// FEATURE: NAV_FILE_OPS_WIRING. Both journal start and next are
				// writers. No accepted plan reaches either before this gate.
				if (fileOpsBusy && writeQuiet && !navInputPending() && !navCardBudgetTaken()) {
					if (navFileOpsQuietStep(writeQuiet)) {
						if (navFileOpsUnsaid) navFileOpsQuestion(std::exchange(navFileOpsUnsaid, {}));
						if (navDeletedCloses()) { pressed = held = KEY_B; continue; }
						navFileOpsPublish(scrn, dirContents);
						sfxLastSel = -1; sfxRestFrames = 0; sfxRestVb = vblankCount;
						sfxPreviewStarted = sfxClipStarted = false;
						dsiBinariesChecked = apChecked = checkedDSiWareCompatibleB4DS = false;
						infoCheckTimer = 0;
					}
				}
				// Whatever is written here holds the menu up, history and settings for a dozen refreshes: the box above sways on meanwhile (GameCaseSways).
#ifdef HOME_GUEST_HW
				if (menuHomeAsideDue()) ;      // the game waits for its memory: what is still due is written at the next visit
				else
#endif
				if (!fileOpsBusy && writeQuiet && !navInputPending() && !navCardBudgetTaken() && navHistoryPending()) { const GameCaseSways on; navHistorySave(); }
				if (!fileOpsBusy && writeQuiet && movingApp == -1 && !navInputPending() && !navCardBudgetTaken()) navDeletedMakesRoom(dirContents[scrn]);
#ifndef HOME_GUEST
				if (themeLiveBusy()) { sfxRestFrames = 0; sfxRestVb = vblankCount; }     // the clip after the theme's sounds
				themeLiveService(!fileOpsBusy && !navInputPending() && !navCardBudgetTaken(), !held && !physicalKeysHeld, !fileOpsBusy && writeQuiet && !navInputPending() && !navCardBudgetTaken(),
					!fileOpsBusy && !held && !physicalKeysHeld && gamePreviewClipUp() && !navTransitionActive() && !navInputPending() && !navCardBudgetTaken());
#endif
#ifndef HOME_GUEST
				if (themeLiveUnder() || (!held && !physicalKeysHeld && !fileOpsBusy && !navTransitionActive() && !navInputPending() && themeLiveDue())) themeArrives();
#endif
				// Persist only after two seconds without navigation activity. The
				// unsigned subtraction remains correct when vblankCount wraps.
				const u32 deferredSaveQuietVb = vblankCount;
				// What was chosen in Home goes into the files as soon as the page stands, and the first clip waits for it: nothing
				// is written under one. Once, also when the card takes nothing.
				if (deferredSaveSettings && writeQuiet
				    && (homeNotesDue || (u32)(deferredSaveQuietVb - deferredSaveActivityVb) >= (navChoiceDue ? navChoiceQuietVblanks : deferredSaveRefused ? deferredSaveAgainVblanks : deferredSaveQuietVblanks))
				    && !navInputPending() && !navCardBudgetTaken()) {
					static unsigned deferredFlushTraceCount = 0;
					const bool traceFlush = navTrace() && deferredFlushTraceCount < 12;
					const u32 flushEntryVb = traceFlush ? vblankCount : 0;
					const bool pendingBefore = traceFlush && navInputPending();
					const u32 flushStart = traceFlush ? navTicks() : 0;
					navTakeCardBudget();
					if (navInputPending()) continue;
					bool lost; { const GameCaseSways on; lost = navFlushSaveSettings(); }
					if (lost) navOrderNotice("Couldn't save", "your changes");
					if (traceFlush) {
						const u32 flushExitVb = vblankCount;
						const bool pendingAfter = navInputPending();
						char note[112];
						snprintf(note, sizeof(note), "nav: deferred flush q=%d/%d %lu->%luVB %luus",
						         pendingBefore ? 1 : 0, pendingAfter ? 1 : 0,
						         (unsigned long)flushEntryVb, (unsigned long)flushExitVb,
						         (unsigned long)navTicksToUs(navTicks() - flushStart));
						navLogNote(note);
						deferredFlushTraceCount++;
					}
				}
				// Not in the else: a pending deferred save would otherwise
				// starve the log for as long as it stayed pending. The card
				// budget is what keeps the two from colliding, not the branch.
				// The log has no waiting time of its own, as the history and the settings have: between two quick steps the object above
				// was still, and a write took three refreshes from the box that came next.
				// Only when the row runs: after a single step a game's clip starts nine refreshes later, and the log is not written beside it.
				static int stoodAt = -1; static u32 stoodVb = 0, stepVb = 0; static bool rowRan = false;
				if (const int at = CURPOS + PAGENUM * 40; at != stoodAt) { rowRan = vblankCount - stepVb < 24; stoodAt = at; stoodVb = stepVb = vblankCount; }
				const bool boxArrives = gameCaseArrives(); if (boxArrives) stoodVb = vblankCount;
				{ const GameCaseSways on(navLogDue()); navLogService(writeQuiet && !boxArrives && (!rowRan || vblankCount - stoodVb >= 30) && !navInputPending() && !navCardBudgetTaken()); }
				// Same budget verdict as navLogService() above, same arbitrated
				// point: a still-selected folder's children scan advances here,
				// once per main-loop iteration, never from the announcement
				// that started it (see navObjectFolderContentsAnnounce()).
				// The picture on the front of the folder that stands above comes before what is in it.
				const bool frontFirst = navObjectFolderStands() && NavFolderPreview::pendingInRange(CURPOS, 1);
				if (!frontFirst) navObjectFolderContentsService(navIdle && !navInputPending() && !navCardBudgetTaken());
				// The row's own folder tiles: the same one-step-per-pass rule and the
				// same card budget, but only once the object is quiet - the writers'
				// gate, not the reads'. A tile's picture is decoration; the owner's
				// bar is no stutter from a press to the end of any animation, so its
				// card reads never run during Back's crouch, charge or hop, an Enter,
				// an arrival or a row slide. (A carry is its own loop and never gets
				// here.) folder_tile_preview_test.py holds this call to that gate.
				// Except an object that goes on for as long as it stands (the open folder's papers): once the row has rested the tile
				// is read beside it, a step of 3 ms at the most (NavFolderPreview::StepBudgetMs). It stayed blank for good.
				// And beside the folder that comes back by itself, as soon as the row stands: out of a folder of folders the row is one not
				// yet seen, and its pictures came three quarters of a second after it.
				// And as soon as one stands up there: what still moves of it goes on by itself.
				const bool tileQuiet = writeQuiet || (navIdle && !navTransitionActive() && (vblankCount - sfxRestVb >= 30 || navObjectFolderReturns() || navObjectFolderStands()));
				navFolderTilePreviewService(dirContents[scrn], tileQuiet && !navInputPending() && !navCardBudgetTaken());
				// Then the rest of the row, before all that is only made ready for a key: behind that it stood blank for as long as there was any of it.
				navStreamPageSlot(dirContents[scrn], navIdle && !navInputPending() && !navCardBudgetTaken() && !(gameCaseComesWithStep() && vblankCount - coverStepVb < 40));
#ifdef NAV_AHEAD
				// Home reads its clip a piece in every pass: what is to be ready before a press gets one pass in five refreshes beside it.
				// The menu does so beside a clip that leaves no pass free (big pictures, each read in the pass that shows the one before):
				// its Details were never ready, and Y stood for seventeen refreshes.
				static u32 squeezedAt = 0, cardFreeAt = 0;
				if (!navCardBudgetTaken()) cardFreeAt = vblankCount;
				const bool squeeze = gamePreviewOwnsTopScreen() && vblankCount - squeezedAt >= 5 && HG_GUEST_VALUE(vblankCount - cardFreeAt >= 8, true);
				auto cardTaken = [&] { return (navCardBudgetTaken() && !squeeze) || navObjectFolderOpens() || gameCaseFirst(); };   // (what is not asked for yet waits for the last cartridge, and for the first box)
				auto cardTake = [&] { if (squeeze) squeezedAt = vblankCount; navTakeCardBudget(); };
				bool squeezed = false;
				if (!isDirectory[CURPOS]) { navIndexAheadRests(); NavPageAhead::rests(); }   // at once, not after the rest: Y may come first
				// The lists of the folder around this one and of the selected folder, before B or A asks for them.
				static u32 listedAt = 0;   // beside a running clip a step every fourth refresh
				static u32 stoodIn = 0;
				auto listsMayRead = [&] { return !navTransitionActive() && vblankCount - sfxRestVb >= 24 && vblankCount - listedAt >= (gamePreviewOwnsTopScreen() ? 4u : 1u)
				    && navLibraryEnabled() && navFoldersShown() && !ms().secondaryDevice && !held && !physicalKeysHeld
				    && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy() && !navInputPending() && !cardTaken(); };
				auto belowReads = [&](size_t upto) { if (navLibraryRecent() && listsMayRead() && foldersBelow.step(upto)) { cardTake(); squeezed = squeeze; listedAt = vblankCount; } };
				if (!navLibraryRecent()) foldersBelow.forget();
				belowReads(1);
				if (!squeezed && listsMayRead()) {
					const std::string &here = ms().romfolder[ms().secondaryDevice];
					const size_t root = here.find(":/"), cut = here.find_last_of('/', here.size() - 2);
					std::string parent, child;
					if (root != std::string::npos && here.size() > root + 2) parent = here.substr(0, cut <= root + 1 ? root + 2 : cut);
					if (NavGames::on()) {   // B leads to the row, whose folder may lie elsewhere; one with letters needs no list
						if (NavGames::at() != NavGames::At::Folder) parent.clear();
						else if (NavGames::folderEndsInRow(here)) parent = NavGames::row().letters.empty() ? NavGames::home() : std::string();
					}
					if (navLibraryRecent()) { const bool known = foldersBelow.list(); parent = known ? std::string() : FoldersBelow::place(); if (known) child = foldersBelow.next(); }
					if (!parent.empty() && !listAhead.dir) { listAhead.inside = here.substr(cut + 1); if (listAhead.inside.back() == '/') listAhead.inside.pop_back(); }
					if (const int at = CURPOS + PAGENUM * 40; !navLibraryRecent() && at < (int)dirContents[scrn].size() && isDirectory[CURPOS] && dirContents[scrn][at].name != ".." && NavGames::letterByPath(dirContents[scrn][at].fullPath) < 0)
						child = !navEntryHere(dirContents[scrn][at]) ? dirContents[scrn][at].fullPath : here + (here.back() == '/' ? "" : "/") + dirContents[scrn][at].name;
					if (child.empty()) listAhead.walked.clear();   // back on it later: once more, others have used that memory
					static u32 staysAt = 0;
					if (!child.empty() && vblankCount - staysAt >= 16) { staysAt = vblankCount; navInFolderAheadStays(); }
					if (listAhead.service(parent, child, extensionList)) { cardTake(); squeezed = squeeze; listedAt = vblankCount; }
					else if (static std::string stood; HG_GUEST_VALUE(true, homeMenuStayed()) && (stood != child || stoodIn != navPageGeneration)) {   // all of it lies ready: now what one sees of the folder from within
						stood = child; stoodIn = navPageGeneration;
						std::vector<DirEntry> rows; NavListingCache::Meta meta;
						if (!child.empty() && NavListingCache::restore(child.c_str(), navListingSignature(child.c_str(), extensionList), rows, meta)) {
							navInFolderAhead(child, rows.size() == 1 && rows[0].name == ".." ? 0 : meta.fileCount);
							const std::string last = navHistoryKept(child);   // as browseForFile finds the place
							int at = 0, first, count;
							if (!last.empty()) for (int i = 0; i < (int)rows.size(); ++i) if (navEntryIdentity(rows[i]) == last) { at = i; break; }
							navSlotWindowAt(at % 40, first, count);
							NavPageAhead::within(child, rows, at, at - at % 40 + first, count);
						}
					}
				}
#endif
#ifdef COLD_TILES
				// Home's loaded pieces go before all that is read ahead of a key: the keys themselves need them (coldTiles.cpp), and the names below take seconds. 210 KB, some 14 passes.
				static u32 coldAt = 0;
				coldListNear(!yourDsiHere());
				const bool besideClip = gamePreviewOwnsTopScreen() && !held && !physicalKeysHeld && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy()
				                        && !navTransitionActive() && vblankCount - sfxRestVb >= 24 && vblankCount - coldAt >= 4;
				if (coldPageService((writeQuiet || besideClip) && !navInputPending() && !(besideClip ? cardTaken() || squeezed : navCardBudgetTaken()), !besideClip)) { cardTake(); coldAt = vblankCount; }
#endif
#ifdef NAV_AHEAD
				if (!squeezed) belowReads(6);
				// What Details says of this game, ready before Y asks: a step a pass, and wide apart while its clip runs.
				static u32 saidAt = 0;
				if (!held && !physicalKeysHeld && ms().theme == TWLSettings::EThemeDSi && !navTransitionActive() && !gamePreviewBusy() && !gameSfxPriming()
				    && !cardRunBusy() && !navInputPending() && !cardTaken() && !squeezed && vblankCount - sfxRestVb >= 14
				    && vblankCount - saidAt >= (gamePreviewOwnsTopScreen() ? 6u : 1u)) {
					const int here = CURPOS + PAGENUM * 40;
					if (here < (int)dirContents[scrn].size() && navSlotIsReady(CURPOS) && !isDirectory[CURPOS] && isValid[CURPOS]) {
						const GameCaseSways on(gameOverviewReads(dirContents[scrn][here].name));   // on a slow card one step is several refreshes
						if (gameOverviewAhead(dirContents[scrn][here].name)) { cardTake(); squeezed = squeeze; saidAt = vblankCount; }
					}
				}
#ifdef HOME_GUEST
				// After a Close, the label of the game the row rests on: a start moves at once then, as in the menu. Before the names: they take seconds.
				if (!held && !physicalKeysHeld && !navTransitionActive() && !gameSfxPriming() && !cardRunBusy() && !navInputPending() && !cardTaken() && !squeezed
				    && vblankCount - sfxRestVb >= 14 && ((!gamePreviewBusy() && homeAheadRests()) || homeEndingAhead())) { cardTake(); squeezed = squeeze; }
#endif
				// The names in the menu's folders of one file a game, once, in the passes that Details leaves free: from then on what is not there is not looked for (navKeptNames.h).
				static u32 namesAt = 0;
				if (!held && !physicalKeysHeld && !navTransitionActive() && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy() && !navInputPending() && !cardTaken() && !squeezed
				    && vblankCount - sfxRestVb >= 14 && vblankCount - namesAt >= (gamePreviewOwnsTopScreen() ? 4u : 1u) && NavKeptNames::readPiece(HG_GUEST_VALUE(gamePreviewOwnsTopScreen() ? 2500 : 7000, 2500))) { cardTake(); squeezed = squeeze; namesAt = vblankCount; }
#endif
				static u32 stillAt = 0;
#if defined(NAV_AHEAD) && !defined(HOME_GUEST)
				// The picture that a game that waits comes back with, ready before A: some thirty small steps, once the tile has rested. A key ends the painter below: it has much memory.
				if (held || physicalKeysHeld) homeWaitsPaintEnd();
				else if (!navTransitionActive() && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy() && !navInputPending() && !cardTaken() && !squeezed && vblankCount - sfxRestVb >= 14
				    && vblankCount - stillAt >= (gamePreviewOwnsTopScreen() ? 3u : 1u) && (launchStillAhead(navTileWaits() ? waitsNumber : 0)
				        || (navTileWaits() ? homeWaitsReady(dirContents[scrn].at(CURPOS + PAGENUM * 40)) : homeWaitsCheckAhead(0, {}, {}, "")))) { cardTake(); squeezed = squeeze; stillAt = vblankCount; }
#endif
				// Which folders hold the games: found again behind a start and after a change, a step of 3 ms while the row lies still.
				// Behind what is seen: the tiles still to be read and the folders' pictures. They stood blank for two seconds and a half
				// longer while it went first. Only a row that is not known yet is found before them: it will be another one.
				static u32 foundAt = 0;
				const bool rowFills = NavGames::on() && (navTwoPhaseActive || NavFolderPreview::pendingInRange(CURPOS - 4, 9));
				if (!rowFills && !held && !physicalKeysHeld && !navTransitionActive() && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy() && !navInputPending() && !navCardBudgetTaken() && !navObjectFolderOpens()
				    && vblankCount - sfxRestVb >= 40 && vblankCount - foundAt >= (gamePreviewOwnsTopScreen() ? 4u : 1u) && NavGames::service(extensionList)) {
					navTakeCardBudget(); foundAt = vblankCount;
					if (NavGames::renewed()) navGamesRenewed(scrn, dirContents, extensionList);
				}
				else if (!held && !physicalKeysHeld && !navLibraryRecent() && writeQuiet && !navInputPending() && !navCardBudgetTaken() && navPlayedAhead()) navTakeCardBudget();
				// Same budget verdict, same point: one deferred page slot per
				// iteration. It stands down completely while a key is held
				// (navIdle is false) or an edge is queued, so streaming can
				// never make the browser feel slower than it already is.
				navStreamPageSlot(dirContents[scrn], navIdle && !navInputPending() && !navCardBudgetTaken() && !(gameCaseComesWithStep() && vblankCount - coverStepVb < 40));   // the box first (updateBoxArt)
				// Then what L and R land on, a step a pass; not beside a running clip (navIdle), nor while the card makes a change: that
				// one shows a game of its own out of slot 40.
				static u32 besideAt = 0;
				if (navIdle && !fileOpsBusy && !navTwoPhaseActive && movingApp == -1 && !held && !physicalKeysHeld && ms().theme == TWLSettings::EThemeDSi && !navTransitionActive()
				    && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy() && !navInputPending() && !navCardBudgetTaken() && vblankCount - sfxRestVb >= 24
				    && vblankCount - besideAt >= 2 && NavPageAhead::step(dirContents[scrn])) {
					navTakeCardBudget(); besideAt = vblankCount;
				}
				// Cold pages (coldPages.h): one 4 KB chunk per pass, last, only while the
				// writers' stillness holds and no other reader used the card this pass, so
				// a page is in before the press that needs it and no animation waits.
				// A running clip leaves room for one now and then: the menu and Details asked for over it start with the press too.
#ifndef COLD_TILES
				static u32 coldAt = 0;
				const bool besideClip = gamePreviewOwnsTopScreen() && !held && !physicalKeysHeld && !gamePreviewBusy() && !gameSfxPriming() && !cardRunBusy()
				                        && !navTransitionActive() && vblankCount - sfxRestVb >= 24 && vblankCount - coldAt >= 4;
#ifdef NAV_AHEAD
				if (coldPageService((writeQuiet || besideClip) && !gameCaseFirst() && !navInputPending() && !(besideClip ? cardTaken() || squeezed : navCardBudgetTaken()))) { cardTake(); coldAt = vblankCount; }
#else
				if (coldPageService((writeQuiet || besideClip) && !gameCaseFirst() && !navInputPending() && !navCardBudgetTaken())) { navTakeCardBudget(); coldAt = vblankCount; }
#endif
#endif
#ifndef HOME_GUEST
				// The places for games that wait, made once, a few sectors in a pass; then the lower pictures of those that do. While a card lacks them beside a running clip too, for where every
				// game has one nothing would ever be written: there in the pass a clip gives away (squeeze, above; it uses the card in every other one),
				// when its next picture is ready. Else in the rest after everything else.
				{
					static u32 placedAt = 0;
					const bool lack = vblankCount - sfxRestVb >= 24 && (homePlacesLack() || homeWaitsPaints()), beside = lack && gamePreviewOwnsTopScreen() && !held && !physicalKeysHeld && !gamePreviewBusy()
					           && !gameSfxPriming() && !cardRunBusy() && !navTransitionActive() && gamePreviewHasTime();
#ifdef NAV_AHEAD
					const bool taken = beside ? cardTaken() || squeezed : navCardBudgetTaken();
#else
					const bool taken = navCardBudgetTaken();
#endif
					if (!taken && (beside ? vblankCount - placedAt >= homePlacesEvery() : writeQuiet && (lack ? vblankCount - placedAt >= 6
					           : !deferredSaveSettings && (u32)(vblankCount - deferredSaveActivityVb) >= deferredSaveQuietVblanks))
					    && !fileOpsBusy && sdFound() && !sys().cardsAreReadOnly() && !navInputPending() && (homePlacesMake() || (vblankCount - stillAt >= 8 && homeWaitsPaint()))) {
#ifdef NAV_AHEAD
						cardTake(); squeezed = squeeze;
#else
						navTakeCardBudget();
#endif
						placedAt = vblankCount;
					}
					static bool waitsSeen = false;      // which games wait: so that A finds it known
					if (!waitsSeen && writeQuiet && !navCardBudgetTaken() && !fileOpsBusy && sdFound() && !navInputPending()) { waitsSeen = !homeWaitsAhead(); navTakeCardBudget(); }
				}
#endif
#ifndef HOME_GUEST
				// Last of all, and only in a pass nobody above used: the covers the row's own file lacks. Before the boxes: to draw those of a page takes
				// minutes, each pass of it has the card, and until the last was drawn none of them came into that file.
				if (writeQuiet && !gameCaseFirst() && vblankCount - stoodVb >= 30 && !navInputPending() && !navCardBudgetTaken() && gameCaseCoversMake()) navTakeCardBudget();
#endif
				// And the boxes of the rows without art, ahead of the press.
				{ const GameCaseSways on(GameCaseDrawn::writesNext()); if (GameCaseDrawn::service(writeQuiet && !gameCaseFirst() && !navInputPending() && !navCardBudgetTaken(), CURPOS, &drawnAheadLook)) navTakeCardBudget(); }
#ifdef HOME_GUEST
				if (writeQuiet && !navInputPending() && !navCardBudgetTaken() && homeEndingAhead(CURPOS)) navTakeCardBudget();
#endif
				navIsrGuard();
#if defined(HOME_GUEST_HW) || QUICK_SWAP_MENU
				// A kept Home comes up again on the held game's tile when that tile is in the row that is
				// up: the row is put there without its slide (the jump makes no select sound) while both
				// screens are still black, and only then is the page lit. From a row that does not hold the
				// game (Home was left in another folder, or on the row of folders) it goes to "Recently
				// played" first, where that game is the first tile; DOWN leads back to where it was left.
				const auto standOn = [&](int tile) {      // out of sight
					const auto &row = dirContents[scrn];
					if (tile >= 0 && tile != CURPOS && movingApp == -1) {
						const bool right = tile > CURPOS;
						titleboxXpos[ms().secondaryDevice] = tile * titleboxXspacing;
						titlewindowXpos[ms().secondaryDevice] = tile * 5;
						moveCursor(right, row, 0xFFFF, 0, true, tile);
						titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice];
						titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice];
						// The case of the tile that was left is gone at once, not by its motion, and the
						// row's sprites are drawn at the new place before the page is lit (emulator: the
						// first lit frame still showed the old row and the old case shrinking).
						gameCaseLeaveNow();
						// The row stands there already, so the jump took the tiles in view for loaded: after a
						// long walk along the row they were six others', and stayed grey.
						int first, count;
						navSlotWindow(first, count);
						for (int i = first; i < first + count; i++) navIconUpdate(row, i);
						swiWaitForVBlank();
						swiWaitForVBlank();
					}
				};
#endif
#if QUICK_SWAP_MENU
				// POWER twice: the page of the paused games (quickSwapPage.h), until it is left. Behind it the row goes to the tile of the one that was chosen, and that starts as any other.
				if (quickSwapWanted() && movingApp == -1 && !showdialogbox && !applaunch && !navTransitionActive()
#if NAV_SELECT_SHEET
				    && !navSelectViewActive()
#endif
				    ) {
					quickSwapRun();
					swapStarts = quickSwapStarts(); swapLooks = 0;
				}
				if (quickSwapHomes()) {
					const auto &row = dirContents[scrn];
					int tile = -1;
					for (int i = 0; !swapStarts.empty() && i < 40 && i + PAGENUM * 40 < (int)row.size(); i++) {
						const DirEntry &e = row[i + PAGENUM * 40];
						if (!e.isDirectory && !strcasecmp(homeEntryPath(e).c_str(), swapStarts.c_str())) { tile = i; break; }
					}
					if (!swapStarts.empty() && tile < 0 && navLibraryEnabled() && swapLooks < 2) {
						// Not in this row: in "Recently played", else in its own folder.
						rowUnseen = true;
						const size_t cut = swapStarts.rfind('/') + 1;
						if (swapLooks++ == 0 && !navLibraryRecent()) {
							navHistoryRemember("recent:/", swapStarts, 0);
							turnRow(true, [] {}, true);
						} else {
							swapLooks = 2;
							navLibraryBrowseForLaunch(swapStarts.substr(0, cut));
							NavGames::goGame(swapStarts);
							navHistoryRemember(NavGames::key(), NavGames::grouped() ? swapStarts : swapStarts.substr(cut), 0);
							navInputEnable(true); clearText(); updateText(false); showSTARTborder = bannerTextShown = boxArtLoaded = shouldersRendered = false;
						}
						gameCaseLeaveNow();
						return "null";
					}
					standOn(tile);
					waitsSelection(row, CURPOS + PAGENUM * 40);      // (closed on the page: its tile says Play again)
					for (int i = 0; i < 6 && (i < 2 || tex().bgSubCommitQueued()); i++) { gameCaseTick(); navFooterService(true); swiWaitForVBlank(); }
					swapGoes = tile >= 0; swapStarts.clear(); bannerTextShown = false;
					if (swapGoes) { showSTARTborder = true; navTitleBack(row[tile + PAGENUM * 40]); }      // A counts only under its name
					quickSwapToRow();
					if (swapGoes) { pressed = held = 0; break; }
				}
#endif
#ifdef HOME_GUEST_HW
				if (homeMenuLandTake()) {
					const auto &row = dirContents[scrn];
					int tile = -1;
#if QUICK_SWAP && defined(HOME_GUEST)
					const std::string lands = quickSwapHomes() ? quickSwapLandOn() : "";      // the game the loader would not give
#endif
					for (int i = 0; i < 40 && i + PAGENUM * 40 < (int)row.size(); i++) {
						const DirEntry &e = row[i + PAGENUM * 40];
#if QUICK_SWAP && defined(HOME_GUEST)
						if (!e.isDirectory && (lands.empty() ? homeMenuIsPausedPath(homeEntryPath(e)) : !strcasecmp(homeEntryPath(e).c_str(), lands.c_str()))) { tile = i; break; }
#else
						if (!e.isDirectory && homeMenuIsPausedPath(homeEntryPath(e))) { tile = i; break; }
#endif
					}
#if QUICK_SWAP && defined(HOME_GUEST)
					quickSwapWay[2] = __hg_vblank_count;
					heldIsFirst();
					quickSwapWay[3] = __hg_vblank_count;
#endif
					if (tile < 0 && navLibraryEnabled() && !navLibraryRecent() && movingApp == -1 && homeMenuLandInRecent()) {
						rowUnseen = true;
						turnRow(true, [] {}, true);
						gameCaseLeaveNow();   // told to go by the turn: gone at once, nobody sees it go
						return "null";
					}
					standOn(tile);
#if HG_SAYS_ABI_MINOR >= 6
					// The top picture as it will rest, before the page is lit: the held game's card in it and
					// nothing of the tile that was left (emulator: the old case showed for a frame after the
					// stroke, then the bare theme, then the card).
#if QUICK_SWAP && defined(HOME_GUEST)
					if (tile >= 0 && !lands.empty() && quickSwapPicture(quickSwapOf(lands))) homeMenuSelect(lands);      // another game than the held one: its picture, from the first refresh
#endif
					homeCardStand();
#if QUICK_SWAP && defined(HOME_GUEST)
					quickSwapWay[7] = __hg_vblank_count;
#endif
					for (int i = 0; i < 6 && (i < 2 || tex().bgSubCommitQueued() || gameCaseOnStage()); i++) {
						gameCaseTick();         // the case that was told to go goes behind the photo, not after it
						navFooterService(true);
						swiWaitForVBlank();
					}
#endif
#if QUICK_SWAP && defined(HOME_GUEST)
					quickSwapWay[5] = __hg_vblank_count;
					if (tile >= 0 && CURPOS == tile) homeMenuSelect(homeEntryPath(dirContents[scrn][tile + PAGENUM * 40]));      // it stands on the held game: the next visit need not look for it
#endif
					menuHomeLanded();
#if QUICK_SWAP && defined(HOME_GUEST)
					quickSwapWay[4] = __hg_vblank_count;
#endif
				}
				if (homeMenuSaveLostDue()) break;
#endif
				if (rowAhead && !navInputPending()) {   // every press answered: the row belongs to the selection, whatever became of them
					rowAhead = 0;
					titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
					titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
					if (rowAheadTile != CURPOS) {        // a press that came to nothing: the six banks are those of where it would have led
						int first, count; navSlotWindowAt(CURPOS, first, count);
						for (int i = first; i < first + count; i++) navIconUpdate(dirContents[scrn], i);
					}
				}
#if QUICK_SWAP && defined(HOME_GUEST)
				// POWER twice, or A on a game that waits: the choice between the open games, until it is closed (quickSwapPage.h).
				if (quickSwapWanted() && movingApp == -1 && !showdialogbox
#if NAV_SELECT_SHEET
				    && !navSelectViewActive()
#endif
				    ) {
					quickSwapRun();
					const std::string starts = quickSwapStarts();
					if (!starts.empty()) for (int i = 0; i < 40 && i + PAGENUM * 40 < (int)dirContents[scrn].size(); i++) {
						const DirEntry &e = dirContents[scrn][i + PAGENUM * 40];
						if (e.isDirectory || strcasecmp(homeEntryPath(e).c_str(), starts.c_str())) continue;
						standOn(i); homeSelection(dirContents[scrn], i + PAGENUM * 40); break;
					}
					if (starts.empty()) { homeMenuChoiceEnds(); continue; }
					quickSwapToRow();
					NavGameLocation there(starts);
					if (there.valid()) { homePlayFromMenu(starts.substr(starts.rfind('/') + 1), CURPOS + PAGENUM * 40); bannerTextShown = false; }
					continue;
				}
				if (navIdle) heldIsFirst();
				// Behind what the folder above has in it: that is seen now. Piece by piece between them its games came twenty refreshes later than in the menu.
				if (!held && !physicalKeysHeld && !cardRunBusy() && !navInputPending() && !gamePreviewOwnsTopScreen() && !navCardBudgetTaken() && !NavFolderContentsCoordinator::reads()) quickSwapAhead(homeRowPath(), navIdle);
				if (refusedAsk(dirContents[scrn])) { bannerTextShown = false; continue; }
#endif
				// The arrows' movements may start in the refresh that reads them (navEarly.h), if nothing else is going on
				// and the tiles they bring into view have been read.
				if (navLibraryEnabled() && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && movingApp == -1 && !showdialogbox
				    && !dboxInFrame && !whiteScreen && screenFadedIn() && displayGameIcons && bannerTextShown && !held && !physicalKeysHeld
				    && !navInputPending() && !navSelectMenuRequested && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()
				    ) {
					auto read = [&](int dir) {
						for (int i = 1; i <= 3; ++i) { const int s = CURPOS + dir * i; if (s >= 0 && s <= last_used_box && !navSlotIsReady(s)) return false; }
						return true;
					};
#ifdef NAV_AHEAD
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
					// (45: another owner of the stage may keep the card waiting for long)
					const bool cardComes = navHeldComes() && vblankCount - sfxRestVb < 45;
#else
					constexpr bool cardComes = false;
#endif
					// The neighbours' titles ahead, one a pass, once the row and the top screen have come to rest.
					if (!cardComes && vblankCount - sfxRestVb >= 12 && titleboxXpos[ms().secondaryDevice] == titleboxXdest[ms().secondaryDevice] && !navTransitionActive() && !gameCaseLeaving())
						for (int way = 1; way >= 0; --way) {
							static int at; static const DirEntry *entry;
							at = CURPOS + (way ? 1 : -1);
							const int i = at + PAGENUM * 40;
							if (at < 0 || at > last_used_box || i >= (int)dirContents[scrn].size() || !navSlotIsReady(at)
							    || navSideWordsHave(way, navEarlyWordKey(navPageGeneration, at))) continue;
							entry = &dirContents[scrn][i];
							if (navSideWordsDraw(way, navEarlyWordKey(navPageGeneration, at), [] { clearText(false); titleUpdate(entry->isDirectory, entry->name, at); updateText(false, false); })) break;
						}
#endif
#ifdef NAV_AHEAD
					static u32 menuFor = 0;   // the rest the SELECT menu was seen to for
					if (vblankCount - sfxRestVb >= 30 && !navTransitionActive() && !gameCaseLeaving() && !gameCaseFirst() && navObjectQuietFor(12)) {   // (it may read the card: never while the object on the top screen is still arriving)
						const DirEntry &here = dirContents[scrn][CURPOS + PAGENUM * 40];
#if NAV_RENAME_PROTOTYPE && (!defined(HOME_GUEST) || HOME_WRITES)   // not in a Home that writes nothing: a folder has no sheet of its own there
						if (here.isDirectory && here.name != ".." && !navLibraryRecent() && navEntryHere(here)) navRenameMenuAhead(here.name);
						else
#endif
						if (menuFor != sfxRestVb && selectMenuAhead()) menuFor = sfxRestVb;
					}
#endif
					// The buttons that turn the whole row start with its last picture; a row that has just come to rest may have none.
					extern volatile bool navRowRedraw;
					static u32 pictureAsked = 0;
					if (!navTransitionActive() && !navTransitionKept() && vblankCount - pictureAsked >= 8) { pictureAsked = vblankCount; navRowRedraw = true; }
					unsigned foldersSheet = 0;
					unsigned aside = 0;   // the buttons that turn the whole row, as their own answers below ask
					if (!navLibraryRecent() && navSlotIsReady(CURPOS)) {
						const std::string &here = ms().romfolder[ms().secondaryDevice];
						if (NavGames::at() == NavGames::At::Row) {}   // B turns to Recent there, as up does
						else if (navFoldersShown() && here.size() > here.find('/') + 1 && !NavUndo::offered()) aside |= KEY_B;   // not at the card's root
						if (isDirectory[CURPOS] && showSTARTborder) aside |= KEY_A;
						if (showLshoulder) aside |= KEY_L;
						if (showRshoulder) aside |= KEY_R;
					}
					unsigned glides = 0;
					if (!showLshoulder && CURPOS > 0 && read(-1)) { aside |= KEY_L; glides |= NavEarlyLGlides; }
					if (!showRshoulder && CURPOS < last_used_box && read(1)) { aside |= KEY_R; glides |= NavEarlyRGlides; }
#ifdef NAV_AHEAD
					// The sheets SELECT and Y bring up, when their pages are drawn and nothing moves.
					if (!cardComes && vblankCount - sfxRestVb >= 16 && !navTransitionActive()) {
						const DirEntry &here = dirContents[scrn][CURPOS + PAGENUM * 40];
						const bool folder = NAV_RENAME_PROTOTYPE && folderHasSheet() && HG_WRITE_VALUE(true, homeMenuStayed()) && here.isDirectory && here.name != ".." && !navLibraryRecent() && navEntryHere(here);
#ifdef WIDE_TILES
						const bool list = !yourDsiHere();      // the page of wide tiles comes by itself, not on a sheet
#else
						constexpr bool list = true;
#endif
						if (folder ? HG_WRITE_VALUE(navRenameMenuKept(here.name), false) && navSheetEarlyReady(NavSheetFolder) : list && navSelectViewEarlyReady() && navSheetEarlyReady(NavSheetSelect)) aside |= KEY_SELECT;
						if (folder) foldersSheet = NavEarlyFolderSheet;
#ifndef WIDE_TILES      // its page of wide tiles comes by itself, not on a sheet (pages/pageGameMenu.cpp)
						if (!NavUndo::here() && gameOverviewEarlyReady(here.name) && isValid[CURPOS] && !isTwlm[CURPOS] && !isDirectory[CURPOS] && !ms().kioskMode && showSTARTborder
						    && navSheetEarlyReady(NavSheetDetails)) aside |= KEY_Y;
#endif
					}
#endif
					static unsigned restsAt = 0;
					if (const unsigned at = navEarlyWordKey(navPageGeneration, CURPOS); at != restsAt && navSlotIsReady(CURPOS) && !navRowMoves()) {   // (its name is kept: no guess)
						restsAt = at; gameCaseViewRests(navLibraryRecent(), CURPOS);
#ifdef HOME_GUEST
						if (homeMenuIsPausedPath(homeEntryPath(dirContents[scrn][CURPOS + PAGENUM * 40]))) homeEndingKnow(navFileOpsTitle(CURPOS));   // Close asks by it at once
#endif
					}
					navEarlyArm((navLibraryRecent() ? KEY_DOWN : KEY_UP) | (read(1) ? KEY_RIGHT : 0) | (read(-1) ? KEY_LEFT : 0) | NavEarlyPen | aside,
					            (CURPOS == 0 ? NavEarlyLeftEnd : 0) | (CURPOS >= last_used_box ? NavEarlyRightEnd : 0)
					            | (navBackTile(CURPOS) ? NavEarlyABack : 0) | (gameCaseStaysAcross() ? NavEarlySameTop : 0) | foldersSheet | glides, CURPOS, navPageGeneration);
				}
#ifdef NAV_AHEAD
				if (navSheetEarlyStale()) navEarlyCancel();
#endif
				bgOperations(true, true);
#ifdef HOME_GUEST_HW
				// A kept Home was put aside inside that call and is back: the keys this pass read before
				// it belong to the visit before (the B that closed it would leave "Recently played" now;
				// emulator: the selection moved by itself after every come-back).
				if (homeMenuBackTake()) { navEarlyDisarm(); navEarlyCancel(); pressed = held = 0; sfxLastSel = -1; }   // the preview ended with the last visit: from its rest again
#endif
				// One point to the same point next time IS the iteration, and
				// the browse loop polls the keys once per iteration - so this
				// span is the input latency, not a component of it.
				navSpanEnd(NavSpanIter);
				navSpanBegin(NavSpanIter);
				/*if (REG_SCFG_MC != current_SCFG_MC) {
					break;
				}*/
			} while (!held);
			navEarlyDisarm();   // it stands through the whole waiting pass, the previews' reading too
			if (navEarlyStarted() == KEY_SELECT ? !navSelectMenuRequested : navEarlyStarted() && (unsigned)held != navEarlyStarted()) navEarlyCancel();
			// V57k. Everything below this line can change the view - a page
			// flip, a folder change, a launch. The catcher STAYS ARMED here.
			// This is the fix: the old code disarmed at this point and re-armed
			// only at the next inner iteration, and disarm() also threw away an
			// edge that had already been banked, so the whole outer pass and
			// the whole re-entry prologue of a folder change were a span with
			// no scanKeys() and no catcher. An 80ms A that began and ended
			// inside it was seen by nobody.
			//
			// The page is still SETTLED here: it is the one the player is
			// looking at, and the work immediately below is the part of the
			// pass that blocks - navEnsureSlot() can go to the card, and
			// navTransitionFinish() sleeps on at least two vblanks. A press
			// banked across that acts on the page it was aimed at. The catcher
			// stands down further down, at the first point a modal loop can
			// take the pad, and each view-replacing commit announces itself.

			if (navSelectMenuRequested || navDefaultFolderRequested) NavUndo::pressed(KEY_SELECT);   // these keys are no longer in `pressed`
			if (NavUndo::pressed(pressed)) {   // B takes the last change back
				pressed = held = 0;
				navTransitionFinish(); gamePreviewRelease();
				navOrderKeepAsides();
				if (NavUndo::backOrder(navOrderStore)) { snd().playBack(); navOrderRow(scrn, dirContents, true); bannerTextShown = false; continue; }
				navTakesBack(dirContents[scrn]);
				continue;
			}
			if (NavUndo::here() && (pressed & KEY_Y)) { navRefuse(NavRefusal::Kiosk); pressed &= ~KEY_Y; held &= ~KEY_Y; if (!pressed && !held) continue; }   // Details would start it
			// Under Games B leads out, a step each: a folder, the row of folders, Recent. There it does nothing.
			if (navLibraryRecent() && NavGames::on() && ((pressed | held) & KEY_B)) { for (auto *keys : {&pressed, &held}) *keys &= ~KEY_B; if (!pressed && !held) continue; }

			// An edge bump does not select anything new. In particular it must
			// not cancel the video or reset its rest timer on every repeated tap.
			if (navLibraryEnabled() && ((held == KEY_LEFT && CURPOS == 0)
			    || (held == KEY_RIGHT && CURPOS >= last_used_box))) {
				moveCursor(held == KEY_RIGHT, dirContents[scrn]);
				continue;
			}

            // A native game launch owns a reversible presentation. Keep its
            // preview alive until that transaction decides to commit or cancel.
            // Two-phase safety choke point. Every one of this function's ~90
            // reads of per-slot metadata is indexed by CURPOS and happens below
            // this line in the same iteration, so filling this one slot here
            // makes all of them safe by construction. CURPOS only changes again
            // inside moveCursor(), which ensures its own new slot.
            navEnsureSlot(dirContents[scrn], CURPOS);
            const bool nativeLaunchView=navLibraryEnabled() && gameCaseAvailable() && !NavUndo::here() &&
                ms().theme==TWLSettings::EThemeDSi && !ms().macroMode &&
                CURPOS>=0 && CURPOS<40 && isValid[CURPOS] && !isDirectory[CURPOS] &&
                bnrRomType[CURPOS]==0 && !isTwlm[CURPOS];
			bool retainedForLaunch=nativeLaunchView && bannerTextShown && showSTARTborder &&
				((pressed&(KEY_A|KEY_START)) || ((pressed&KEY_TOUCH) && touch.px>=96 && touch.px<160 && touch.py>76 && touch.py<164));
#ifdef HOME_GUEST
			retainedForLaunch = retainedForLaunch && homeMenuStayed() && gamePreviewFilmUp();   // the start's scene begins with it; beside a held game A asks, and the preview ends for that
#endif
			// A direction that leads nowhere - no row there, no page, the end of the row - leaves the clip and the box as they are.
			// Told that the player had moved, they went, and nothing brought back the box of a tile that was never left.
			const bool leadsNowhere = navLibraryEnabled() && ms().theme == TWLSettings::EThemeDSi && movingApp == -1 && !navSelectMenuRequested
			    && held && (!((held | pressed) & ~NavDpad::Mask) || ((held | pressed) == KEY_TOUCH && touch.py <= 76))   // or a touch on the title
			    && !(pressed & (navLibraryRecent() ? KEY_DOWN : KEY_UP))
			    && !((held & (KEY_LEFT | KEY_L)) && CURPOS > 0) && !((held & (KEY_RIGHT | KEY_R)) && CURPOS < last_used_box)
			    && !((held & KEY_L) && PAGENUM > 0) && !((held & KEY_R) && PAGENUM < (file_count - 1) / 40);
			auto releasePresentation=[&] {
				if (leadsNowhere) return;
#ifdef WIDE_TILES
				const bool tiles = (pressed & KEY_Y) && !(held & ~KEY_Y), boxComes = tiles && gameTilesFor(CURPOS) && gameTilesBoxComes(navSlotPath(CURPOS));
				if (tiles && !boxComes && (gameTilesFor(CURPOS) || folderTilesFor(CURPOS))) return;   // its page comes over the row alone: what stands above goes on
#else
				constexpr bool boxComes = false;
#endif
				const bool traceRelease = navTrace();
				const bool previewOwned = traceRelease && gamePreviewOwnsTopScreen();
				const u32 releaseEntryVb = traceRelease ? vblankCount : 0;
				const u32 releaseStarted = traceRelease ? navTicks() : 0;
				const bool moves = (held&(KEY_LEFT|KEY_RIGHT|KEY_UP|KEY_DOWN|KEY_L|KEY_R|KEY_TOUCH))!=0;
				// A press that does not move the selection leaves its game without a preview, and its box where it is.
				// Into Details the clip's last picture fades as the page comes up, as it does under a step.
				// Not where the page has to be read first: the press would show nothing at all until then.
				const bool withPage = boxComes || ((pressed & KEY_Y) && navEarlyStarted() == KEY_Y);
				if (withPage) gamePreviewReleaseHeld();
				gamePreviewRelease(moves || navSelectMenuRequested || (pressed & (KEY_Y | KEY_B | KEY_SELECT | KEY_X | HG_GUEST_VALUE(0, KEY_A))), !moves);
				gamePreviewExitHold(withPage ? 30 : 0);   // until Details has read its box; it says when
				sfxRestFrames=0;sfxRestVb=vblankCount;sfxClipStarted=sfxPreviewStarted=false;
				if((pressed&KEY_A) && !HG_GUEST_VALUE(false, true))gameSfxDuck();else gameSfxRelease();
				static unsigned releaseCrossingNotes = 0;
				if (traceRelease && releaseCrossingNotes < 12 && vblankCount != releaseEntryVb) {
					char note[112];
					snprintf(note, sizeof(note), "nav: release own=%d %lu->%luVB %luus",
					         previewOwned ? 1 : 0, (unsigned long)releaseEntryVb,
					         (unsigned long)vblankCount,
					         (unsigned long)navTicksToUs(navTicks() - releaseStarted));
					navLogNote(note);
					releaseCrossingNotes++;
				}
			};
            if (held & (KEY_UP|KEY_DOWN|KEY_B)) navTraceState("navigation.input", held, pressed);
            // Directional input never snaps a running row slide to its endpoint:
            // a Browse/Recent toggle continues or reverses it inside
            // navTransitionBegin, a cursor step rides on the live row, and an
            // inert direction changes nothing. Buttons that commit an action
            // still settle the slide at the committed selection first.
            const bool commitInput = !navLibraryEnabled()
                || (pressed & (KEY_A | KEY_START | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_SELECT | KEY_TOUCH))
                || ((pressed & KEY_B) && !navLibraryRecent() && NavGames::at() != NavGames::At::Row);
            if (commitInput) navRowEnds();   // what it does is done with the game itself, never with a guess
            if (commitInput) navTransitionFinish();
			const bool horizontalNavInput = ms().theme == TWLSettings::EThemeDSi
			    && movingApp == -1
			    && ((held & (KEY_LEFT | KEY_RIGHT))
			        || (!navLibraryEnabled() && (held & KEY_TOUCH)
			            && (navPageArrowTouched(touch.px, touch.py, false)
			                || navPageArrowTouched(touch.px, touch.py, true))));
			// A directional edge commits the new selection before the old preview's
			// synchronous top-screen restoration.  The VBlank input queue keeps any
			// later physical edges; this only changes when presentation cleanup runs.
			// Up/down likewise: the rows start to move before the preview's last picture is copied for its fade.
			const bool rowTurn = navLibraryEnabled() && movingApp == -1 && !navSelectMenuRequested
			    && (pressed & (navLibraryRecent() ? KEY_DOWN | KEY_B : NavGames::at() == NavGames::At::Row ? KEY_UP | KEY_B : KEY_UP));
			if(!retainedForLaunch && !horizontalNavInput && !rowTurn)releasePresentation();

			// V57k. From here on this pass can hand the pad to a loop that scans
			// it itself - the footer's select menu, the dialogs below, the
			// per-game settings screen, the launch hand-off. The catcher stands
			// down so that nothing it banks can be delivered a second time by
			// this loop after that owner has already acted on it; the next
			// navKeyCatcherViewReady() or navKeyCatcherViewChanging() takes the
			// pad back and re-syncs the level, so a key the modal is still
			// holding is not read as a fresh press. Everything above this line
			// stays covered, including the blocking navEnsureSlot() and
			// navTransitionFinish().
			//
			// moveCursor()'s own scanKeys() repeat loop, above, is deliberately
			// NOT behind this: it acts on Left/Right and touch only, never on A
			// or B, so an A pressed during a held scroll is still caught here
			// and still lands on the entry the scroll left the cursor on.
			navKeyCatcherSuspend();
#if QUICK_SWAP && defined(HOME_GUEST_HW) && defined(WIDE_TILES)
			if (pressed & KEY_Y) homePageMakeRoom();
#endif

#if NAV_RENAME_PROTOTYPE
			navRenameSelected.clear();
			const int renameAt = CURPOS + PAGENUM * 40;
			if (HG_WRITE_VALUE(true, homeMenuStayed()) && navLibraryEnabled() && !navLibraryRecent() && !ms().kioskMode
			    && renameAt >= 0 && renameAt < int(dirContents[scrn].size())) {
				const auto &entry = dirContents[scrn][renameAt];
				if (entry.isDirectory && entry.name != ".." && navEntryHere(entry)) navRenameSelected = entry.name;
			}
#endif
			if (navLibraryEnabled() && (pressed & KEY_TOUCH) && touch.py >= 171) {
				pressed = held = navLibraryFooterAction(touch.px);
#ifdef HOME_GUEST_HW
				// "Resume" on the bar: the pad's B was the game's before the screen wait above, this one was a pen until now.
				if ((pressed & KEY_B) && menuHomeBackIsGame()) { menuHomeBack(); pressed = held = 0; }
#endif
				if (pressed == KEY_SELECT) {
					if (sheetMenu()) return "null";
					bannerTextShown = false; pressed = held = 0;
#ifndef HOME_GUEST
					if (themeLiveUnder()) themeArrives();
#endif
				}
			}
#ifndef HOME_GUEST
			// A Home that had closed its game wants this of the whole menu (home_then.h).
			perGameSettingsAsked = 0;   // asked once: a page that did not open is not opened by the next Y
#if QUICK_SWAP_MENU
			if (swapGoes) { swapGoes = false; pressed = held = KEY_A; }      // chosen on the page of the paused games
			else quickSwapMenuOver();      // B may have come before the start asked which one goes: the next A was taken for that start, and called off as well
#endif
			if (homeAsked) {
				homeAsked = false;
				const unsigned then = homeSwitchThen();
				homeSwitchThenDone();
				if (then == HOME_THEN_X) pressed = held = KEY_X;
				else if (then == HOME_THEN_START) pressed = held = KEY_A;
				else if (then == HOME_THEN_NEW_FOLDER) navNewFolderRequested = true;
				else if (then == HOME_THEN_DEFAULT) navDefaultFolderRequested = true;
				else if (then == HOME_THEN_RENAME) navRenameRequested = !navRenameSelected.empty();
				else if (then == HOME_THEN_OPTIONS || then == HOME_THEN_CHEATS) { pressed = held = KEY_Y; perGameSettingsAsked = then == HOME_THEN_CHEATS ? 2 : 1; }
#ifdef WIDE_TILES
				else if (then == HOME_THEN_SETTINGS && yourDsiHere()) navSelectMenuRequested = YourDsi::moreAsked = true;
#endif
				else if (then != HOME_THEN_ONLY_COME) navSelectMenuRequested = true, selectOn = then;   // or a row that is not done unseen: the sheet, and the row
			}
			if ((pressed & KEY_X) && waitingAsk(dirContents[scrn])) {
				waitsSelection(dirContents[scrn], CURPOS + PAGENUM * 40);      // closed: its tile says Play again
				pressed = held = 0; bannerTextShown = false; continue;
			}
#else
#ifdef HOME_GUEST_HW
			if (homeMenuSaveLostTake()) {
				homeEndDialog("", true, [] { return false; }, true);
				bannerTextShown = false;
				continue;
			}
#endif
#if QUICK_SWAP && defined(HOME_GUEST)
			if ((pressed & KEY_X) && waitingAsk(dirContents[scrn])) { bannerTextShown = false; continue; }
#endif
			if ((pressed & KEY_X) && !homeMenuStayed() && HG_WRITE_VALUE(homeMenuPausedSelection(), true)) {
				homeEndDialog("", !homeMenuSwitchAvailable(), homeMenuClose);
				bannerTextShown = false;
				continue;
			}
			// "Remove from Recent?" is asked and kept here. can() reads the card again after a read that failed: only at the press.
			if ((pressed & KEY_X) && HG_WRITE_VALUE(false, true) && !(navLibraryRecent() && HomeNotes::can()) && !homeThenAsk(HOME_THEN_X)) { snd().playWrong(); pressed &= ~KEY_X; held &= ~KEY_X; }
			if (navDefaultFolderRequested && HG_WRITE_VALUE(false, true) && !(homeMenuStayed() && HomeNotes::can())) { navDefaultFolderRequested = false; homeThenAsk(HOME_THEN_DEFAULT); }
#endif
			// SELECT, decided by the input arbiter: a tap (let go within 0.5 s,
			// nothing pressed under it, no brightness change) opens the SELECT
			// menu; SELECT+X sets or clears the default folder. SELECT+volume is
			// the console's own brightness and opens nothing. D-IA2: SELECT with
			// LEFT/RIGHT no longer pages and with UP/DOWN no longer switches
			// device - L/R page, and the SELECT menu switches device. Keys that
			// came in with the decision belong to what it opens.
			if (navDefaultFolderRequested) {
				navDefaultFolderRequested = false;
				pressed = held = 0;
				bannerTextShown = false;
				navTransitionFinish();
				setDefaultDirectory(ms().romfolder[ms().secondaryDevice]);
			}
			if (!pressed && !held && porchUpdatesAsks()) { bannerTextShown = false; navTransitionFinish(); porchUpdatesQuestion(); continue; }      // the page was left alone: Porchlight's one question
			if (navSelectMenuRequested) { // Shared menu; guest items admit only local, supported actions
				navSelectMenuRequested = false;
				pressed = held = 0;
				bannerTextShown = false;
				navTransitionFinish();
				if (ms().theme == TWLSettings::EThemeDSi || ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL) {
					if (HG_GUEST_VALUE(ms().showSelectMenu || ms().theme == TWLSettings::EThemeDSi, true)) {   // Porchlight: always, on one screen (the older list) too. Home: in every look, the classic menu is another program and a game waits
						if (sheetMenu()) {
							clearText();
							updateText(false);
							showdialogbox = false;
							dbox_selectMenu = false;
							if (ms().theme == TWLSettings::EThemeSaturn) currentBg = 0;
							return "null";
						}
#ifndef HOME_GUEST
						if (themeLiveUnder()) themeArrives();   // it came under the list: its page before anything else, a film above all
#endif
#ifdef WIDE_TILES
						if (yourDsiOrder.due) {
							yourDsiSorts(scrn, dirContents);
							dsiBinariesChecked = apChecked = checkedDSiWareCompatibleB4DS = dsiWareRAMLimitMsgPrepped = hasAP = false; infoCheckTimer = 0; sfxLastSel = -1;      // as sheetMenu() does it
						}
						if (!gamePreviewOwnsTopScreen()) { sfxRestFrames = 0; sfxRestVb = vblankCount; sfxClipStarted = sfxPreviewStarted = false; }   // the clip begins again
#endif
					} else {
						launchDsClassicMenu();
					}
				}
			}
#if NAV_RENAME_PROTOTYPE
#ifdef HOME_GUEST
			if (navRenameRequested && HG_WRITE_VALUE(false, true)) {   // the whole menu renames: its sheet, on this folder
				navRenameRequested = false;
				pressed = held = 0;
				bannerTextShown = false;
				if (!homeThenAsk(HOME_THEN_RENAME)) snd().playWrong();
				continue;
			}
#endif
			if (HG_WRITE_VALUE(navRenameRequested, false)) {
				navRenameRequested = false;
				pressed = held = 0;
				gamePreviewRelease();
				if (getcwd(path, PATH_MAX) && !navOpenStands(NavFileOps::join(path, navRenameSelected))) {
					// Its sheet comes over a row that has its title, and leaves one that has it.
					if (navLibraryEnabled() && ms().theme == TWLSettings::EThemeDSi && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size())
						navTitleBack(dirContents[scrn].at(CURPOS + PAGENUM * 40));
					const auto out = navRenameFolder(path, navRenameSelected);
					if (!out.refusal) {
						navFileOpsConfirmVb = vblankCount;
						navFileOpsQueue(out, out.plan.insideOrder.front(), dirContents[scrn]);
					}
				}
				continue;
			}
#endif
			// Games or All files first: a folder asked for on the same visit is made in the row that comes (the request waits), not with this one's places.
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
			if (const bool again = YourDsi::rowAnew(), other = navLibraryBrowseChanged(); other || again) {
#else
			if (navLibraryBrowseChanged()) {
#endif
				pressed = held = 0;
				#if defined(WIDE_TILES) && !defined(HOME_GUEST)
                const int slide = navLibraryGroupSlide();
                const std::string previous = slide ? NavGames::key() : std::string();
#endif
                NavGames::init(); NavGames::settle();
                navRestoreBrowseListing = false; navTransitionForget(false);
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
                if (slide && !navLibraryRecent() && !dirInfoIniFound) {
                    const NavFooterListHold keepBar;
                    YourDsi::filmStops();
                    if (navGroupReady(extensionList, previous)) navGamesRenewed(scrn, dirContents, extensionList, slide);
                    else {
                        const int at = PAGENUM * 40 + CURPOS;
                        if (at < (int)dirContents[scrn].size()) navTitleBack(dirContents[scrn][at]);
                    }
                    navDeferSaveSettings();
                    dsiBinariesChecked = apChecked = checkedDSiWareCompatibleB4DS = dsiWareRAMLimitMsgPrepped = hasAP = false; infoCheckTimer = 0; sfxLastSel = -1;
                    continue;
                }
                if (!other && navRowReadAgain(scrn, dirContents, extensionList)) {
					dsiBinariesChecked = apChecked = checkedDSiWareCompatibleB4DS = dsiWareRAMLimitMsgPrepped = hasAP = false; infoCheckTimer = 0; sfxLastSel = -1;      // as after an order
					continue;
				}
#endif
				if (!navLibraryRecent()) { navDeferSaveSettings(); return "null"; }
			}
			if (HG_WRITE_VALUE(navNewFolderRequested, (navNewFolderRequested = false))) {
				navNewFolderRequested = false;
				pressed = held = 0;
				if (getcwd(path, PATH_MAX)) {
					const auto out = navNewFolder(dirContents[scrn]);
					navFileOpsQueue(out, out.plan.name, dirContents[scrn]);
				}
				continue;
			}
			const bool changeView = navLibraryEnabled() &&
			    (pressed & (navLibraryRecent() ? KEY_DOWN | KEY_B : NavGames::at() == NavGames::At::Row ? KEY_UP | KEY_B : KEY_UP));
			if (changeView) {
				navTraceState("navigation.row.begin", held, pressed);
				navTraceHud(1, 0x4000);
				navVbSpanBegin(NavVbRowToSlide);
				turnRow(!navLibraryRecent(), [&] { if (rowTurn && !retainedForLaunch) releasePresentation(); });
				return "null";
			}

			if (rowTurn && !retainedForLaunch) releasePresentation();   // the press was not used for a row after all
			bool cartridgePlay = false;
			// The game's scene begins in its own colours where nds-bootstrap starts it: a DSiWare title only if it does.
			// two null: only whether it does, so that Home holds the program.
			auto startColours = [&](const std::string &name, u16 *two) {
				const bool loader = !ms().secondaryDevice && dsiFeatures() && extension(name, {".nds", ".dsi", ".ids", ".srl", ".app"})
					&& (isDSiWare[CURPOS] ? !isHomebrew[CURPOS] && ((perGameSettings_dsiwareBooter == -1 ? ms().dsiWareBooter : perGameSettings_dsiwareBooter)
							|| sys().arm7SCFGLocked() || ms().consoleModel > 0)
					                      : !isHomebrew[CURPOS] || homebrewLoader());
				return (loader || heldInEmulator(name.c_str())) && (!two || (!ms().esrbRatingScreen && gameWaitPaper(CURPOS, two)));
			};
			bool checkedAhead = false;       // the checks are through already (staysOpen)
			bool playedNoted = false;        // likewise what was played and how often
			auto notePlayed = [&](const std::string &name) {
				if (!playedMarkBegin(sys().isRunFromSD())) return;

				CIniFile recentlyPlayedIni(recentlyPlayedIniPath);
				std::vector<std::string> recentlyPlayed;

				getcwd(path, PATH_MAX);
				recentlyPlayedIni.GetStringVector("RECENT", path, recentlyPlayed, ':'); // : isn't allowed in FAT-32 names, so its a good deliminator

				std::vector<std::string>::iterator it = std::find(recentlyPlayed.begin(), recentlyPlayed.end(), name);
				if (it != recentlyPlayed.end()) {
					recentlyPlayed.erase(it);
				}

				recentlyPlayed.insert(recentlyPlayed.begin(), name);

				recentlyPlayedIni.SetStringVector("RECENT", path, recentlyPlayed, ':');
				recentlyPlayedIni.SaveIniFile(recentlyPlayedIniPath);
				recentlyPlayed.clear();

				CIniFile timesPlayedIni(timesPlayedIniPath);
				timesPlayedIni.SetInt(path, name, (timesPlayedIni.GetInt(path, name, 0) + 1));
				timesPlayedIni.SaveIniFile(timesPlayedIniPath);
				playedMarkEnd(sys().isRunFromSD());
			};
			unsigned stays = 0;              // this game waits and goes on: where its picture is (graphics/launchStill.h)
#if QUICK_SWAP_MENU
			bool replacementNoted = false;
#endif
			auto prepareGameLaunch = [&](const GameLaunchService &service) -> bool {
				if (checkedAhead) { checkedAhead = false; return true; }
				stays = 0;
				// Launching: ms().romfolder feeds the save path, so the INI
				// has to be on the card before nds-bootstrap takes over, and
				// nothing of ours may be reading the card when nds-bootstrap
				// does.
				if (service && !service()) return false;
				dsModeForced = false;	// a start that was called off left it set for the next game
				navFlushSaveSettings();
#ifndef HOME_GUEST
#ifdef WIDE_TILES
				themeLookSettleNow();
				themeLookDrop();
#endif
				themePackSettleNow();
#endif
				if (service && !service()) return false;
				navRingAbandon();
#ifndef HOME_GUEST
				navStartNoteFor(navSlotPath(CURPOS));
#endif
                // The directory/banner cache can outlive a moved game. Check
                // the actual source before any helper assumes fopen succeeded.
                FILE *launchFile = fopen(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str(), "rb");
                unsigned char firstByte;
                const bool readable = launchFile && fread(&firstByte, 1, 1, launchFile) == 1;
                if (launchFile) fclose(launchFile);
                if (!readable) {
#ifndef HOME_GUEST
                    if (navStartNoteShows() && !gameCaseInDetails()) {
                        navStartFailed(NavStartWhy::Gone); snd().playWrong();
                        bannerTextShown = false;   // the title box says it
                        return false;
                    }
#endif
                    if (PAGE_SHOW(pageSay(HG_GUEST_VALUE(Say::Gone, Say::Unreadable)), CURPOS, true) >= 0) return false;
                    NavDialogInput missingInput(NavArb::CtxDialog);
                    snd().playWrong(); showdialogbox = true; dbox_showIcon = false;
                    clearText(false); updateText(false);
                    /* Entrance is awaited by the first complete text publication. */
                    printLarge(false, 0, 32, "Can't open this game", Alignment::center, FontPalette::dialog);
                    printSmall(false, 0, 70, "File missing or damaged", Alignment::center, FontPalette::dialog);
                    printSmall(false, 0, 162, "\uE001 Back", Alignment::center, FontPalette::dialog);
                    updateText(false);
                    do { bgOperations(true); } while (missingInput.take() != NavArb::ActDialogCancel);
                    if (!gameCaseInDetails()) {
                        showdialogbox = false; clearText(false); updateText(false);
                        for (int i = 0; i < 12; ++i) bgOperations(true);
                    }
                    return false;
                }

#if defined(WIDE_TILES) && !defined(HOME_GUEST)
				startSaid = 0;
				bool optionsUnread = false;
#endif
				if (isValid[CURPOS] && !isTwlm[CURPOS]) {
					loadPerGameSettings(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
					optionsUnread = bnrRomType[CURPOS] == 0 && homeSettingsError()[0];
#endif
				}
#ifndef HOME_GUEST
				// Home let this game wait, and it goes on when it is started. One that can not (another version, a new save, a damaged place) says so here, once.
				char here[PATH_MAX];
				if (isValid[CURPOS] && !isTwlm[CURPOS] && !isHomebrew[CURPOS] && !ms().secondaryDevice && getcwd(here, sizeof here)) {
					extern std::string savePathFor(const std::string &folder, const std::string &name);
					std::string whole = here;
					if (whole.empty() || whole.back() != '/') whole += '/';
					const std::string &name = dirContents[scrn].at(CURPOS + PAGENUM * 40).name, save = savePathFor(whole, name);
					const bool nightly = perGameSettings_bootstrapFile == -1 ? ms().bootstrapFile : perGameSettings_bootstrapFile;
					whole += name;
					const HomeWaits waits = homeWaits(whole, save, nightly ? "sd:/_nds/nds-bootstrap-nightly.nds" : "sd:/_nds/nds-bootstrap-release.nds");
					if (waits == HomeWaits::GoesOn) stays = homeWaitsPicture(whole, save);
#if QUICK_SWAP_MENU
					// It takes a place, and there is none left: the page of the paused games asks which one is to close, and the start comes back here. That one goes on waiting until this one has really run.
					const bool dsi = isDSiWare[CURPOS] || (checkIfDSiMode(name) && unitCode[CURPOS]);      // (a DS game set to DSi mode is an ordinary one with the fast clock, conf_sd.cpp of the loader)
					if (waits == HomeWaits::No && !dsi && quickSwapFull(whole, navFileOpsTitle(CURPOS))) return false;
					if (const int closes = quickSwapMenuFrees(whole)) {
						if (closes < 0) { navKeyCatcherResync(); return false; }  // B while the selected picture was still being pulled in, and that is all it does: pressed after the page it waited in the row's queue as well, and left the folder
						if (!homePlaceCloses(closes, whole)) { snd().playWrong(); return false; }
						replacementNoted = true;
					}
#endif
					if (waits == HomeWaits::Lost) {
						NavDialogInput lostInput(NavArb::CtxDialog);
						snd().playWrong(); showdialogbox = true; dbox_showIcon = false;
						clearText(false); updateText(false);
						printLarge(false, 0, 32, "Couldn't resume", Alignment::center, FontPalette::dialog);
						printSmall(false, 0, 70, "It starts from your last save", Alignment::center, FontPalette::dialog);
						printSmall(false, 0, 162, "\uE000 Play   \uE001 Back", Alignment::center, FontPalette::dialog);
						updateText(false);
						lostInput.shown();
						unsigned answer;
						do { bgOperations(true); answer = lostInput.take(); } while (answer != NavArb::ActDialogOk && answer != NavArb::ActDialogCancel);
						if (!gameCaseInDetails()) {
							showdialogbox = false; clearText(false); updateText(false);
							for (int i = 0; i < 12; ++i) bgOperations(true);
						}
						if (answer != NavArb::ActDialogOk) return false;
						homeWaitsNoMore(whole, save);
						if (service && !service()) return false;
					}
				}
#endif
				if (service && !service()) return false;
				bool proceedToLaunch = true;
				if (!isValid[CURPOS] || isTwlm[CURPOS] || (isUnlaunch[CURPOS] && ms().theme == TWLSettings::ETheme3DS) || (!isDSiWare[CURPOS] && (!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice && bnrRomType[CURPOS] == 0 && gameTid[CURPOS][0] == 'D' && unitCode[CURPOS] == 3 && requiresDonorRom[CURPOS] != 51)
				|| (isDSiWare[CURPOS] && ((((!dsiFeatures() && (!sdFound() || !ms().dsiWareToSD)) || bs().b4dsMode) && ms().secondaryDevice && (checkedDSiWareCompatibleB4DS ? !savedDSiWareCompatibleB4DS : !dsiWareCompatibleB4DS()))
				|| (isDSiMode() && memcmp(io_dldi_data->iface_name, "CycloDS iEvolution", 18) != 0 && sys().arm7SCFGLocked() && !sys().dsiWramAccess() && !gameCompatibleMemoryPit())))
				|| (bnrRomType[CURPOS] == 1 && (!ms().secondaryDevice || dsiFeatures() || ms().gbaBooter == TWLSettings::EGbaGbar2) && checkForGbaBiosRequirement())) {
					if (isDSiWare[CURPOS] && ((!dsiFeatures() && (!sdFound() || !ms().dsiWareToSD)) || bs().b4dsMode) && ms().secondaryDevice) {
						checkedDSiWareCompatibleB4DS = true;
					}
					proceedToLaunch = cannotLaunchMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
				}
				if (service && !service()) return false;
				const bool useBootstrapAnyway = ((perGameSettings_fcGameLoader == -1 ? (ms().fcGameLoader == TWLSettings::ENdsBootstrap) : (perGameSettings_fcGameLoader == TWLSettings::ENdsBootstrap)) || !ms().secondaryDevice);
				if (proceedToLaunch && useBootstrapAnyway && bnrRomType[CURPOS] == 0 && !isDSiWare[CURPOS]
				 && isHomebrew[CURPOS] == 0
				 && checkIfDSiMode(dirContents[scrn].at(CURPOS + PAGENUM * 40).name)) {
					if (!dsiBinariesChecked && dsiFeatures() && (!ms().secondaryDevice || !bs().b4dsMode)) {
						hasDsiBinaries = checkDsiBinaries(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str(), CURPOS);
						dsiBinariesChecked = true;
					}

					// A game for both consoles whose file holds no DSi programs simply starts as a DS game.
					// One for the DSi alone cannot: there the question stays.
					if (!hasDsiBinaries && unitCode[CURPOS] != 3) {
						dsModeForced = true;
					} else if (!hasDsiBinaries) {
						proceedToLaunch = dsiBinariesMissingMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
					}
				}
				if (service && !service()) return false;
				if (proceedToLaunch && (useBootstrapAnyway || ((!dsiFeatures() || bs().b4dsMode) && isDSiWare[CURPOS])) && bnrRomType[CURPOS] == 0 && !dsModeForced && isHomebrew[CURPOS] == 0) {
					proceedToLaunch = checkForCompatibleGame(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
					if (proceedToLaunch && requiresDonorRom[CURPOS]) {
						const char* pathDefine = "DONORTWL_NDS_PATH"; // SDK5.x (TWL)
						if (requiresDonorRom[CURPOS] == 52) {
							pathDefine = "DONORTWLONLY_NDS_PATH"; // SDK5.x (TWL)
						} else if (requiresDonorRom[CURPOS] > 100) {
							pathDefine = "DONORTWL0_NDS_PATH"; // SDK5.0 (TWL)
							if (requiresDonorRom[CURPOS] == 152) {
								pathDefine = "DONORTWLONLY0_NDS_PATH"; // SDK5.0 (TWL)
							}
						} else if (requiresDonorRom[CURPOS] == 20) {
							pathDefine = "DONOR20_NDS_PATH"; // SDK2.0
						}
						std::string donorRomPath;
						const char *bootstrapinipath = sys().isRunFromSD() ? BOOTSTRAP_INI : BOOTSTRAP_INI_FC;
						int bstrap_dsiMode = (perGameSettings_dsiMode == -1 ? DEFAULT_DSI_MODE : perGameSettings_dsiMode);
						CIniFile bootstrapini(bootstrapinipath);
						donorRomPath = bootstrapini.GetString("NDS-BOOTSTRAP", pathDefine, "");
						bool donorRomFound = (((!dsiFeatures() || bs().b4dsMode) && requiresDonorRom[CURPOS] != 20 && ms().secondaryDevice && access("fat:/_nds/nds-bootstrap/b4dsTwlDonor.bin", F_OK) == 0)
											|| strncmp(donorRomPath.c_str(), "nand:", 5) == 0 || (donorRomPath != "" && access(donorRomPath.c_str(), F_OK) == 0));
						if (!donorRomFound && requiresDonorRom[CURPOS] != 20 && requiresDonorRom[CURPOS] < 100) {
							pathDefine = "DONORTWL0_NDS_PATH"; // SDK5.0 (TWL)
							if (requiresDonorRom[CURPOS] == 52) {
								pathDefine = "DONORTWLONLY0_NDS_PATH"; // SDK5.0 (TWL)
							}
							donorRomPath = bootstrapini.GetString("NDS-BOOTSTRAP", pathDefine, "");
							donorRomFound = (strncmp(donorRomPath.c_str(), "nand:", 5) == 0 || (donorRomPath != "" && access(donorRomPath.c_str(), F_OK) == 0));
						}
						if (!donorRomFound && (!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice && requiresDonorRom[CURPOS] != 20 && memcmp(gameTid[CURPOS], "KUB", 3) != 0) {
							pathDefine = "DONOR5_NDS_PATH"; // SDK5.x (NTR)
							donorRomPath = bootstrapini.GetString("NDS-BOOTSTRAP", pathDefine, "");
							donorRomFound = (donorRomPath != "" && access(donorRomPath.c_str(), F_OK) == 0);
							if (!donorRomFound) {
								pathDefine = "DONOR5_NDS_PATH_ALT"; // SDK5.x (NTR)
								donorRomPath = bootstrapini.GetString("NDS-BOOTSTRAP", pathDefine, "");
								donorRomFound = (donorRomPath != "" && access(donorRomPath.c_str(), F_OK) == 0);
							}
						}
						if (!donorRomFound
						&& (requiresDonorRom[CURPOS] == 20 || requiresDonorRom[CURPOS] == 51 || requiresDonorRom[CURPOS] == 151
						|| (requiresDonorRom[CURPOS] == 52 && (isDSiWare[CURPOS] || bstrap_dsiMode > 0)) || requiresDonorRom[CURPOS] == 152)
						) {
							proceedToLaunch = donorRomMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
						}
					}
					if (proceedToLaunch && !apChecked && !isDSiWare[CURPOS] && checkIfShowAPMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name)) {
						hasAP = checkRomAP(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str(), CURPOS, service);
						if (service && !service()) return false;
						apChecked = true;
					}
					if (proceedToLaunch && isDSiWare[CURPOS] && (!dsiFeatures() || bs().b4dsMode) && ms().secondaryDevice) {
						if (!dsiFeatures() && !sys().isRegularDS()) {
							proceedToLaunch = dsiWareInDSModeMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
						}
						if (proceedToLaunch) {
							proceedToLaunch = dsiWareRAMLimitMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
							if (!proceedToLaunch) {
								// Re-prep in case the Memory Expansion Pak has been inserted after being told to do so
								dsiWareRAMLimitMsgPrepped = false;
								infoCheckTimer = 0;
							}
						}
					}
				} else if (isHomebrew[CURPOS] == 1) {
					loadPerGameSettings(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
					if (requiresRamDisk[CURPOS] && perGameSettings_ramDiskNo == -1) {
						proceedToLaunch = false;
						ramDiskMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
					}
				} else if (bnrRomType[CURPOS] == 7) {
					if (ms().mdEmulator == TWLSettings::EMegaDriveJenesis && getFileSize(
						dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str()) >
						0x300000) {
						proceedToLaunch = false;
						mdRomTooBig();
					}
				} else if ((bnrRomType[CURPOS] == 8 || (bnrRomType[CURPOS] == 11 && ms().smsGgInRam))
						&& isDSiMode() && memcmp(io_dldi_data->iface_name, "CycloDS iEvolution", 18) != 0 && sys().arm7SCFGLocked()) {
					proceedToLaunch = cannotLaunchMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
				}
				if (service && !service()) return false;
#ifndef HOME_GUEST
				if (proceedToLaunch && bnrRomType[CURPOS] == 0 && isHomebrew[CURPOS] == 0 && !isDSiWare[CURPOS])
					proceedToLaunch = saveLeftOnGameCardMsg(dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
#endif
#ifdef WIDE_TILES
#ifndef HOME_GUEST
				// What the start would ask on a white screen (main.cpp) is asked here, over the row.
				if (proceedToLaunch && optionsUnread) if (const int said = pageShow(pageSay(Say::NoOptions), CURPOS, true); said >= 0) {
					pressed = 0; startSaid |= StartSaidOptions; proceedToLaunch = said;
				}
				if (proceedToLaunch && isDSiWare[CURPOS] && newSaveDue(navSlotPath(CURPOS))) if (const int said = pageShow(pageSay(Say::NewSave), CURPOS); said >= 0) {
					pressed = 0; startSaid |= StartSaidNewSave; proceedToLaunch = said;
				}
#endif
				if (proceedToLaunch && hasAP) if (const int said = pageShow(pageChoice(STR_SAY_FREEZE, STR_SAY_FREEZE_WHY, {STR_SAY_START, STR_SAY_FREEZE_QUIET}), CURPOS, true); said >= 0) {
					hasAP = false; pressed = 0;
					if (!said) proceedToLaunch = false;
					else if (said == 2) dontShowAPMsgAgain(dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
				}
#endif
				if (proceedToLaunch && hasAP) {
                    NavDialogInput dialogInput(NavArb::CtxDialog);
					if (ms().theme == TWLSettings::EThemeSaturn) {
						snd().playStartup();
						fadeType = false;	   // Fade to black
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
					if (ms().theme == TWLSettings::EThemeSaturn) {
						while (!screenFadedIn()) { swiWaitForVBlank(); }
						dbox_showIcon = true;
						snd().playWrong();
					} else {
						for (int i = 0; i < 30; i++) { bgOperations(true); }
					}
					titleUpdate(dirContents[scrn].at(CURPOS + PAGENUM * 40).isDirectory,
							dirContents[scrn].at(CURPOS + PAGENUM * 40).name,
							CURPOS);
					printSmall(false, 0, 72, STR_AP_USE_LATEST, Alignment::center, FontPalette::dialog);
					printSmall(false, 0, 160, navLaunchWarningHint(), Alignment::center, FontPalette::dialog);
					updateText(false);
					pressed = 0;
					unsigned warningAction = 0;
                    dialogInput.shown();
					while (1) {
						warningAction = dialogInput.take();
						updateBoxArt();
						bgOperations(true);
						if (warningAction == NavArb::ActDialogOk) {
							pressed = 0;
							break;
						} else if (warningAction == NavArb::ActDialogCancel) {
							snd().playBack();
							proceedToLaunch = false;
							pressed = 0;
							break;
						} else if (warningAction == NavArb::ActDialogDontShow) {
							dontShowAPMsgAgain(
								dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
							pressed = 0;
							break;
						}
					}
					showdialogbox = false;
					if (ms().theme == TWLSettings::EThemeSaturn) {
						fadeType = false;	   // Fade to black
						for (int i = 0; i < 25; i++) {
							bgOperations(true);
						}
						clearText();
						updateText(false);
						currentBg = 0;
						displayGameIcons = true;
						fadeType = true;
						snd().playStartup();
						if (proceedToLaunch) {
							while (!screenFadedIn()) { bgOperations(true); }
						}
					} else {
						clearText();
						updateText(false);
						for (int i = 0; i < (proceedToLaunch ? 20 : 15); i++) {
							bgOperations(true);
						}
					}
					dbox_showIcon = false;
				}

				if (service && !service()) return false;

				return proceedToLaunch && (!service || service());
			};

			// ---- Reordering: lift, carry, drop (owner decisions, 2026-09-22) ----
			// In Browse, X lifts the selected entry and it STAYS lifted: Left/Right
			// move it, L/R a page, A or X drop it, B puts it back where it came from,
			// Y puts it back and opens the hide/delete prompt for it. Touching and
			// holding a tile for about 0.4 s lifts it too; the stylus then carries
			// it and letting go drops it. Outside the DSi library view the stock
			// trigger stays (Up, Custom sort only) and lands in the same carry.
			// What may happen is decided in navFolderOrder.h (host-tested); what is
			// here is how it looks: today's lift, arrow and gap.
			using NavFolderOrder::CarryEnd;
			const bool carryHere = HG_WRITE_VALUE(true, false) && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL
			    && !navLibraryRecent() && !dirInfoIniFound;
			const bool carryByX = carryHere && navLibraryEnabled() && !ms().kioskMode && !NavUndo::here();
			const bool carryByUp = carryHere && !navLibraryEnabled() && ms().sortMethod == TWLSettings::ESortCustom;
			const bool backTileFirst = !dirContents[scrn].empty() && dirContents[scrn].front().name == "..";
			// Where the library view offers no lift, touch-and-hold says why (lane L).
			// X has its own answers there: see the X refusals below the prompts.
			const NavRefusal::Line holdRefusal = HG_WRITE_VALUE(!navLibraryEnabled() || carryByX, true) ? NavRefusal::None
			    : ms().kioskMode || NavUndo::here() ? NavRefusal::Kiosk : navLibraryRecent() ? NavRefusal::Recent : NavRefusal::Fixed;
			bool carryHidePrompt = false;   // set when Y put the entry back for the hide/delete prompt below
			auto carryRefuseBack = [&] {
				// Decision 4: the Back tile is never lifted. Motion and sound pass hook: refusal.
				navRefuse(NavRefusal::Back);
				navBackTileShake();
				navFxFire(NavFx::Beat::BackRefuse, 128, 148, 1, 1);
				navLogNote("nav: carry refused, the Back tile never moves");
				navCarryTopBeat(NavObject::CarryEvent::Refuse);   // and its arrow on the top screen shakes its "no"
			};
			// byOwner: lifted by the owner's own key or stylus, not by a hook's
			// remote key (see navCarryBegan()).
			auto carryRun = [&](bool byTouch, bool byOwner) -> CarryEnd {
				HG_UNWRITTEN_RETURN(CarryEnd::None); // No lift, dwell, drop or cue without storage writes.
				std::vector<DirEntry> &listing = dirContents[scrn];
				const std::string fileOpsOriginFolder = getcwd(path, PATH_MAX) ? path : "";
				std::string fileOpsCarryFolder = fileOpsOriginFolder;
				const auto fileOpsOriginListing = listing;
				const int fileOpsOriginIndex = PAGENUM * 40 + CURPOS;
				if (fileOpsOriginIndex < 0 || fileOpsOriginIndex >= (int)listing.size()) return CarryEnd::None;
				if (navLibraryGrouping() && !navLibraryRecent()) { hudNotice(0x222, "Switch to My folders", "to move games", HUD_P2, false); return CarryEnd::None; }
    if (!navEntryHere(listing[fileOpsOriginIndex])) { navRefuse(NavRefusal::Stays); return CarryEnd::None; }   // a letter, or what lies elsewhere on the card
				const DirEntry fileOpsCarried = listing[fileOpsOriginIndex];
				const int fileOpsFromLetter = NavGames::letter();   // a place in the row's own folder: up out of it is the row
				bool fileOpsParentRow = false;
				NavFolderOrder::Carry carry;
				switch (carry.begin(PAGENUM * 40 + CURPOS, (int)listing.size(), backTileFirst)) {
				case NavFolderOrder::Carry::Lift::BackTile: carryRefuseBack(); return CarryEnd::None;
				case NavFolderOrder::Carry::Lift::Nothing: return CarryEnd::None;
				case NavFolderOrder::Carry::Lift::Ok: break;
				}
				if (!byTouch && !ms().liftKnown) { ms().liftKnown = true; navDeferPreferencesSave(); }   // X has lifted: "X Move" is not said again (navLiftHint.h). Written before the next clip, not after it
				const int dev = ms().secondaryDevice;
				navEnsureSlot(listing, CURPOS);   // the raised copy is drawn from this slot's tables
				const std::string fileOpsCarriedTitle = navFileOpsTitleLine(CURPOS); // names the folder
				if (navTrace()) {
					char note[160];
					snprintf(note, sizeof(note), "nav: carry lift %d by %s%s %.96s", carry.origin, byTouch ? "stylus" : "key",
					         byOwner ? "" : " (hook)", listing[carry.origin].name.c_str());
					navLogNote(note);
				}

				// Decision 8, and the owner's own carry: see navCarryBegan(). Claimed
				// before the text goes and released only once the title is back.
				navCarryBegan(byOwner);

				// Every key counts from here, including those pressed while the lift or
				// a step animates and those right behind the X: the arrows, L and R wait in
				// the VBlank queue, A, B, X and Y in a latch sampled at VBlank too. Keys
				// already down now are held, not pressed.
				navInputEnable(true);
				navCarryButtonsBegin(KEY_A | KEY_B | KEY_X | KEY_Y);

				// Lift. Motion and sound pass hook: lift.
				bannerTextShown = false;
				// The DSi theme's carry background (bottom_moving) has the raised
				// tile's socket drawn into it - an empty box with a dot where the
				// tile hangs - and that socket is only ever meant to be seen under
				// the tile. Shown from the first frame of the lift, it stood empty
				// above the row until the tile rose over it (and again under the
				// falling tile at the drop): the "glitch around the lift spot"
				// (lane/carry-motion-1). Its gap dots were the rest of it (see the
				// lift's end): on the DSi theme the plain bottom stays up throughout.
				const int carryBg = ms().theme == TWLSettings::EThemeDSi ? 0 : 2;
				// How far it rises: needed in the step that publishes it (the lift
				// starts with it).
				const int liftTop = ms().theme == TWLSettings::ETheme3DS ? 64 : 82;
				// Snapshot the raised tile's appearance from the slot it is being
				// lifted OUT of, while that slot is still the right one (see the
				// declarations in this file for why the index cannot be recomputed
				// later) - and all of it BEFORE movingApp says there is a raised tile:
				// the VBlank handler draws one from the frame movingApp is set.
				movingAppIsDir = listing[carry.origin].isDirectory;
				movingAppFolderTile = navFolderTile(CURPOS);
				movingAppCustomIcon = customIcon[CURPOS];
				NavFolderPreview::copySlot(CURPOS, 40);
				movingAppSysSettings = bnrSysSettings[CURPOS];
				// Its own icon (slot 40) is read from the card below, which takes
				// frames; until it is uploaded the raised copy draws the lifted slot's.
				// Before 2026-09-23 it drew sprite 6 as it was - the unknown-game "?"
				// for the first frame of every lift.
				movingAppIconSlot = CURPOS;
				{
					// One step for the VBlank handler: the raised tile and its lift.
					// The row keeps its resting spacing while the tile rises and
					// parts under it (navCarryMotion.h lifting()); it is handed the
					// carry's spacing once it is up, where the two layouts meet.
					const int irq = enterCriticalSection();
					showSTARTborder = false;
					currentBg = carryBg;
					movingApp = carry.origin;
					titleboxXspacing = 58;
					titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
					navCarryLift(liftTop);
					navFxFire(NavFx::Beat::Lift, 128, 148, 1, 1);
					leaveCriticalSection(irq);
				}
				// The title panel and its words go in the frame the tile leaves the row.
				clearText();
				updateText(false, false);
				navPanelWithText();
				// The top screen's object is picked up with it (navObjectCarry.h). It
				// is the carried entry's own: a stylus may lift a tile other than the
				// selection (the touch path moves CURPOS to it first), so its object
				// is announced here - a repeat of the selection's own changes nothing.
				navObjectAnnounce(listing[carry.origin].name.c_str(), false);
				const bool topHeld = navCarryTopBeat(NavObject::CarryEvent::Lift, liftTop);
				if (!topHeld && !navObjectOnStage() && !tex().flatArtWritten() && !navBurstOnStage())   // (what flies there clears up itself: wiped, it was gone for four refreshes and there again)
					// Nothing of the carried entry's is live up there (a game whose case
					// has not come yet, or went with a preview): no stale picture is left
					// standing for the whole carry.
					clearBoxArt();
				if (!topHeld && !movingAppIsDir) gameCaseInHand();   // its clip has gone: its box comes
				// The borrowed icon is already rising. Let its cue go before
				// either bgOperations or the cold icon read can occupy the CPU.
				navFxLiftReady();
				getGameInfo(listing[movingApp].isDirectory, listing[movingApp].name.c_str(), -1);
				followBannerSequence(40, CURPOS);   // an animated icon goes on in the raised tile, it does not start over
				// getGameInfo() just reset the raised tile's own banner; a folder
				// tile's first-game picture lives in the slot it was lifted from
				// (already colour-converted), so it is carried across with the
				// cards rather than drawn from a cleared or older banner.
				if (listing[movingApp].isDirectory && NavFolderPreview::hasIcon(40)) {
					tonccpy(bnriconTile[40].icon, bnriconTile[CURPOS].icon, sizeof(bnriconTile[40].icon));
					tonccpy(bnriconTile[40].palette, bnriconTile[CURPOS].palette, sizeof(bnriconTile[40].palette));
				}
				iconUpdate(listing[movingApp].isDirectory, listing[movingApp].name.c_str(), -1);
				// Queued for the VBlank window (loadIcon() defers while a carry is on
				// screen): the raised copy takes its own icon once it is uploaded.
				auto carryIconReady = [] {
					if (movingAppIconSlot >= 0 && !iconUploadPending(6)) movingAppIconSlot = -1;
				};
				carryIconReady();
				// The lift runs on the VBlank handler from the step above (it has been
				// rising while the card was read); wait for it to be up.
				while (!navCarryLiftStill()) {
					bgOperations(true);
					carryIconReady();
				}
				{
					// Up: the carry's layout, which the lift's last pose already draws.
					const int irq = enterCriticalSection();
					movingAppYpos = liftTop;
					titleboxXspacing = 76;
					titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
					navCarryLiftEnd();
					leaveCriticalSection(irq);
				}
				// On the DSi theme the plain bottom stays up for the whole carry. Its
				// carry background (bottom_moving) is a still picture of a still row:
				// the socket, and a dot in each gap of the carry's layout. Since the
				// row glides (lane/carry-motion-1) the tiles slide over those dots at
				// every step, so they blinked on and off around the lifted tile - the
				// "particles" at the lift spot (v59e40 rig, 2026-09-25) - and popped
				// in, all at once, the frame the tile was up. The arrow is the carry's
				// one mark, and it moves with the tile (graphics.cpp carryArrowOut).
				// Other themes keep theirs (they set it at the lift, above).
				showMovingArrow = true;
				// Explicit pad ownership:
				// the loop below scans the pad itself, so the key catcher hands it over
				// and takes it back re-synced.
				navKeyCatcherResync(true);
				// The input arbiter's carry: L and R turn the page on their press
				// (the lock is not live here), and the X that lifted is stale.
				navArbiterOwn(NavArb::CtxCarry);

				// A sound goes out with its picture. What a step or a bump changes now
				// is drawn by the next VBlank and put on screen at the one after, so its
				// sound waits for that second VBlank and starts as the picture does.
				// Played at once, the step's click came two frames before the row moved.
				enum class CarrySound { None, Select, End, Wrong };
				CarrySound carrySound = CarrySound::None;
				u32 carrySoundAt = 0;
				auto carrySoundService = [&](bool now) {
					if (carrySound == CarrySound::None) return;
					if (!now && (int32_t)(vblankCount - carrySoundAt) < 0) return;
					if (carrySound == CarrySound::Select) snd().playSelect();
					else if (carrySound == CarrySound::End) rowEndSound();
					else snd().playWrong();
					carrySound = CarrySound::None;
				};
				auto carrySoundWithPicture = [&](CarrySound sound) {
					carrySoundService(true);   // one still waiting goes first
					carrySound = sound;
					carrySoundAt = vblankCount + 2;
				};
				// Where a drop goes (navFolderOrder.h CarryDwell): into the gap it is in, or
				// into the tile it last stepped over once that tile has opened to receive it.
				NavFolderOrder::CarryDwell dwell;
				u32 dwellVb = vblankCount;   // the dwell counts VBlanks
				// The bar says which drop A makes now, and what B does (the lead's design,
				// 2026-09-25: no guessing between a reorder and a file operation).
				const char *footerDrop = nullptr;
				auto carryFooter = [&] {
					const char *drop = dwell.open >= 0 ? (listing[dwell.open].isDirectory ? "Put in folder" : "Make a folder")
					                 : fileOpsParentRow ? "Move out of folder" : carry.moved() ? "Put here" : "Put back";
					if (drop == footerDrop) return;
					footerDrop = drop;
					// The bar's sprites take the words at once (graphics/navFooter.h):
					// no text page is republished for a word.
					// Down goes with the word it does: it puts down, and in the row above it goes back.
					navLibraryCarryFooter(drop, dwell.open >= 0 || fileOpsParentRow ? "Back" : "Cancel",
					                      !fileOpsParentRow ? 1 : dwell.open >= 0 ? 0 : -1);
				};
				// A tile that can take the carried entry: any folder (it goes in; the Back
				// tile never opens), or a game when a game is carried in its own row (they
				// make a folder there, so not one that only stands here and lies elsewhere).
				// What the card refuses is still refused when it is dropped.
				auto receives = [&](int index) {
					const DirEntry &e = listing[index];
					if (e.name == ".." || NavGames::letterByPath(e.fullPath) >= 0) return false;
					if (e.isDirectory) return true;
					return navEntryHere(e) && !fileOpsParentRow && !listing[carry.origin].isDirectory && fileOpsFromLetter < 0;
				};
				// The tile comes under the entry (the row glides half a pitch) and opens;
				// closed, the row glides back to the gap and the tile shuts.
				auto openTarget = [&] {
					titleboxXdest[dev] = CURPOS * titleboxXspacing - dwell.hoverShift();
					navCarryTarget(dwell.open);
					carryFooter();
				};
				auto closeTarget = [&] {
					if (!dwell.close()) return;
					titleboxXdest[dev] = CURPOS * titleboxXspacing;
					navCarryTarget(-1);
					carryFooter();
				};
				// Decision 5: both ends of the row answer the same way.
				auto bump = [&](int dir) {
					navCarryNudge(dir);
					navCarryTopBeat(NavObject::CarryEvent::Bump, dir);
					carrySoundWithPicture(ms().theme == TWLSettings::EThemeDSi ? CarrySound::End : CarrySound::Wrong);
				};
				// The row has six picture banks (tile i is drawn from bank i % 6). A tile's
				// picture goes in only once the tile that has its bank is out of view:
				// two quick steps used to empty the tile still leaving at the edge.
				auto carryInView = [&](int i, int ahead = 0) {   // ahead: px further along the row's way
					const int x = 96 + titleboxXspacing / 2 + (i < carry.origin - PAGENUM * 40 ? i : i - 1) * titleboxXspacing - titleboxXpos[dev];
					return i != carry.origin - PAGENUM * 40 && x > -56 - std::max(0, -ahead) && x < 256 + std::max(0, ahead);
				};
				auto carryPicture = [&](int i, int had) {
					if (i < 0 || i > 39) return;
					for (int n = 0; n < 12 && had >= 0 && had < 40 && carryInView(had) && titleboxXpos[dev] != titleboxXdest[dev]; n++) swiWaitForVBlank();
					navIconUpdate(listing, i);
				};
				auto step = [&](int dir) {
					// Motion and sound pass hook: step. moveCursor() slides the row under
					// the raised tile - one step, never past this page's first or last
					// slot - and the select sound goes with the slide's first frame. Keys
					// that come in while it slides wait in the queue for their own pass.
					closeTarget();   // a step goes on from the gap
					edgeBumpSoundPlayed = false;
					const int from = CURPOS;
					moveCursor(dir > 0, listing, carry.lastSlot(carry.page()), carry.firstSlot(carry.page()), true);
					carry.follow(PAGENUM * 40 + CURPOS);
					if (edgeBumpSoundPlayed) bump(dir);   // refused inside moveCursor()
					else if (CURPOS != from && ms().theme == TWLSettings::EThemeDSi) {
						carrySoundWithPicture(CarrySound::Select);
						navFxFire(NavFx::Beat::Step, 128, 148, dir, 1);
					}   // elsewhere moveCursor() played it with its own slide
					if (!edgeBumpSoundPlayed && CURPOS != from) navCarryTopBeat(NavObject::CarryEvent::Step, dir);
					if (CURPOS != from) dwell.stepped(dir);
					carryFooter();
					if (CURPOS != from && ms().theme == TWLSettings::EThemeDSi) carryPicture(CURPOS + 2 * dir, CURPOS - 4 * dir);
				};
				// The other page: its row slides in under the carried tile, which stays
				// where it is, as Browse's L and R do. The listing itself has not changed,
				// so nothing is rescanned; only the page's own tables are filled.
				auto slidePage = [&](int page, int slot) {
					// The raised tile may still borrow its icon from the page that goes.
					for (int n = 0; n < 12 && movingAppIconSlot >= 0; n++) { bgOperations(true); carryIconReady(); }
					if (movingAppIconSlot >= 0 || !navTransitionBegin(false, page < PAGENUM ? -1 : 1, true)) return false;
					PAGENUM = page;
					CURPOS = slot;
					titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
					titlewindowXdest[dev] = titlewindowXpos[dev] = CURPOS * 5;
					recalculateBoxesCount();
					getFileInfo(scrn, dirContents, true);
					displayGameIcons = true;
					reloadIconPalettes();
					for (int n = 0; n < 6 && navIconUploadsPending(); n++) bgOperations(true);   // the row comes in with its pictures
					shouldersRendered = false;
					refreshShoulders();   // the page line and the page arrows go with it
					navTransitionPlay();
					return true;
				};
				// Themes without the slide: to white, the other page, back.
				auto showPage = [&](int page, int slot, int switchSound) {
					if (switchSound) snd().playSwitch(switchSound);
					if (slidePage(page, slot)) return;
					if (switchSound) navFxFire(NavFx::Beat::Page, 128, 148, page < PAGENUM ? -1 : 1);
					fadeType = false; // Fade to white
					for (int i = 0; i < 6; i++) {
						bgOperations(true);
					}
					PAGENUM = page;
					CURPOS = slot;
					titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
					titlewindowXdest[dev] = titlewindowXpos[dev] = CURPOS * 5;
					whiteScreen = true;
					shouldersRendered = false;
					displayNowLoading();
					recalculateBoxesCount();
					getFileInfo(scrn, dirContents, true);
					while (!screenFadedOut()) {
						bgOperations(true);
					}
					nowLoadingDisplaying = false;
					whiteScreen = false;
					displayGameIcons = true;
					fadeType = true; // Fade in from white
					for (int i = 0; i < 5; i++) {
						bgOperations(true);
					}
					reloadIconPalettes();
					clearText();
					updateText(false);
				};
				// What the keys ask for (NavFolderOrder::CarryKeys, host-tested),
				// carried out here.
				auto act = [&](NavFolderOrder::CarryMove m) {
					switch (m.kind) {
					case NavFolderOrder::CarryMove::Step: step(m.dir); break;
					case NavFolderOrder::CarryMove::Bump: bump(m.dir); break;
					case NavFolderOrder::CarryMove::Turn:
						if (carry.turn(m.dir)) { closeTarget(); dwell.turned(); navCarryTopBeat(NavObject::CarryEvent::Turn, m.dir); showPage(carry.page(), carry.slot(), m.dir < 0 ? 55 : 200); footerDrop = nullptr; carryFooter(); }
						break;
					default: break;
					}
				};
				auto nextKey = [](unsigned &key, bool &repeat) {
					key = navInputPoll(&repeat);
					return key != 0;
				};

				constexpr unsigned carryButtons = KEY_A | KEY_B | KEY_X | KEY_Y;
				NavFolderOrder::TouchDrag drag;
				if (byTouch) drag.begin(touch.px);
				NavFolderOrder::CarryKeys keys;
				const bool canPrompt = !ms().kioskMode && !ms().preventDeletion;
				// The frame's wait, answered early by the d-pad. An arrow is taken the
				// moment it goes down rather than at the next VBlank: step() sets the
				// slide's target at once, so the VBlank ending THIS frame already draws
				// the row moving, and the 3D picture a VBlank draws is on screen the
				// frame after. Sleeping in swiWaitForVBlank() put every step a frame
				// later than that (2026-09-23: key f1110, first moved frame f1113).
				// A, B, X and Y stay on their VBlank latch.
				auto carryWaitFrame = [] {
					RENDER_PROBE_FRAME_DONE();   // the emulator probe's frame end (renderProbe.h)
					const u32 frame = vblankCount;
					while (vblankCount == frame && !navInputPending()) swiDelay(1000);   // ~60 us a look
				};
				// Another row under the raised tile: how far the frame may go in it, and how many of its boxes hold something.
				auto carryRowCounts = [&] {
					recalculateBoxesCount();
					spawnedtitleboxes = std::clamp(file_count - PAGENUM * 40, 0, 40);
				};
				// Card-operation hook: UP changes only the row being browsed. A
				// temporary hidden row entry gives the existing carry its socket;
				// the raised icon remains slot 40, from the original real file.
				auto fileOpsLiftParent = [&] {
					if (NavFileOps::isRoot(fileOpsCarryFolder) || NavGames::at() == NavGames::At::Row) { snd().playWrong(); return; }
					const std::string parent = fileOpsFromLetter >= 0 || (NavGames::on() && NavGames::folderEndsInRow(fileOpsCarryFolder)) ? NavGames::home() : NavFileOps::parentOf(fileOpsCarryFolder);
					if (chdir(parent.c_str()) != 0) { snd().playWrong(); return; }
					fileOpsCarryFolder = parent;
					if (NavGames::on()) { NavGames::goLetter(-1); ms().romfolder[dev] = parent; }   // its list is that of the row
					fileOpsParentRow = true; navInFolderLifted(true);
					navCarryRowHold(true);
					getDirectoryContents(listing, extensionList);
					const bool back = !listing.empty() && listing[0].name == "..";
					// The entry is not in this folder until the card has moved it: its
					// slot reads its banner and its folder picture from where it is
					// (DirEntry::fullPath, as a Recent entry does). Read from here, the
					// tile it is set down as showed no picture at all from the landing
					// until the result was published (rig: 28 frames of an empty tile).
					DirEntry carried = fileOpsCarried;
					carried.fullPath = NavFileOps::join(fileOpsOriginFolder, fileOpsCarried.name);
					listing.insert(listing.begin() + (back ? 1 : 0), carried);
					file_count = listing.size();
					carry.begin(back ? 1 : 0, listing.size(), back);
					movingApp = carry.origin;
					PAGENUM = 0; CURPOS = carry.slot();
					carryRowCounts();   // with the carried one in it
					navRelistFolder(listing);
					getFileInfo(scrn, dirContents, false);
					titleboxXpos[dev] = titleboxXdest[dev] = CURPOS * titleboxXspacing;
					titlewindowXpos[dev] = titlewindowXdest[dev] = CURPOS * 5;
					navCarryRowHold(false);
					shouldersRendered = false; refreshShoulders();   // that row's page line and arrows
					navHookChanged();
				};
				CarryEnd end = CarryEnd::None;
				carryFooter();   // the bar says which drop A makes
				clearText();     // and the title panel's words leave with the lift
				updateText(false);
				// The lid closing, or a Power tap, ends the carry as B does (lane L):
				// the entry goes back to where it was lifted and nothing is written.
				// Before, a key carry slept and woke still lifted, and a stylus carry
				// read the stylus as let go and dropped - an order saved, or a folder
				// made, on a closing lid. The lid is read at the end of each pass, before
				// the next pass's bgOperations() sleeps on it and comes back with it
				// open; a tap is the reply's rising edge, so a reply already showing
				// when the lift began ends nothing.
				bool carryLidShut = navInputLidClosed();
#if MENU_POWER_TAP_REPLY
				bool carryPowerWas = powerReplyActive();
#endif
				while (end == CarryEnd::None) {
					// Browse's order: the frame's wait first, then the keys.
					bgOperations(false);
					carryWaitFrame();
					carrySoundService(false);
					carryIconReady();
					navRingNewIteration(1);   // this pass's one card slot (as gameOverview's loop does)
					scanKeys();
					pressed = keysDown();
					held = keysDownRepeat();
					// A, B, X and Y from the latch; the arrows, L and R from the queue,
					// one press or a held arrow's repeat per pass.
					const unsigned buttons = navCarryButtonsTake();
					bool repeat = false;
					const unsigned move = navInputPoll(&repeat);
					pressed = (pressed & ~(NavDpad::Mask | carryButtons)) | buttons | move;
					held = (held & ~(NavDpad::Mask | carryButtons)) | buttons | move;
					// The browse loop's own two steps in its own order: a moved selection
					// first, then a hook's keys.
					if (CURPOS != prevGenCurpos || PAGENUM != prevGenPagenum) {
						navHookChanged();
						prevGenCurpos = CURPOS;
						prevGenPagenum = PAGENUM;
					}
					const u32 padHeld = keysHeld();   // read once a pass (the dwell reads it too)
					navHookKeys(padHeld, &pressed, &held);
					touchRead(&touch);

					// Held over a tile open to receive it, any key but those that put the entry
					// down (A, X, Down) closes it first: Left, Right, L or R then moves on from
					// the gap, Y goes on to its prompt, Up to the parent row, and B only closes
					// it - the entry stays carried. In the row above Down is B's.
					const unsigned leave = KEY_B | (fileOpsParentRow ? KEY_DOWN : 0);
					if (dwell.open >= 0 && (pressed & (leave | KEY_Y | (NavDpad::Mask & ~KEY_DOWN)))) {
						closeTarget();
						pressed &= ~leave; held &= ~leave;
					}
					if (navLibraryEnabled() && (pressed & KEY_UP) && !(pressed & KEY_B)) {
						fileOpsLiftParent();
						dwell.turned(); footerDrop = nullptr; carryFooter();   // another row: nothing stepped over yet
						pressed &= ~KEY_UP; held &= ~KEY_UP;
					}
					bool carryPutBack = carryLidShut;
#if MENU_POWER_TAP_REPLY
					const bool carryPowerNow = powerReplyActive();
					const bool carryPowerTapped = carryPowerNow && !carryPowerWas;
					carryPowerWas = carryPowerNow;
					carryPutBack = carryPutBack || carryPowerTapped;
#endif
					CarryEnd asked = CarryEnd::None;
					if (carryPutBack) {
						asked = CarryEnd::Cancelled;   // before the stylus is read as let go
						navLogNote(carryLidShut ? "nav: carry put back, the lid closed" : "nav: carry put back, Power tapped");
					} else if (pressed & KEY_B) asked = CarryEnd::Cancelled;   // also during a stylus drag
					else if (pressed & (KEY_A | KEY_X)) asked = CarryEnd::Dropped;
					else if (pressed & KEY_Y) {
						if (canPrompt) asked = CarryEnd::HidePrompt;
						else navRefuse(NavRefusal::HideOff);   // no hide/delete prompt on this console; it stays lifted
					}
					if (asked == CarryEnd::None && byTouch && !(keysHeld() & KEY_TOUCH)) asked = CarryEnd::Dropped;   // let go to drop
					if (asked == CarryEnd::Dropped || asked == CarryEnd::Cancelled) navFileOpsConfirmVb = vblankCount;

					// The queue's key and any remote one. The entry was lifted, so Down puts it
					// down, as A does; it waits its turn behind the arrows pressed before it.
					const unsigned arrows = pressed & NavDpad::Mask;
					keys.above = fileOpsParentRow;
					end = keys.pass(asked, arrows, repeat && arrows == move, carry, nextKey, act);
					if (end != CarryEnd::None && asked != end) navFileOpsConfirmVb = vblankCount;
					if (end == CarryEnd::None && !(arrows & (KEY_LEFT | KEY_RIGHT | KEY_L | KEY_R))
					    && byTouch && (keysHeld() & KEY_TOUCH) && titleboxXpos[dev] == titleboxXdest[dev]) {
						// Drag along the row to move it; the row steps at the screen edges.
						// Paced by the step itself: the next one is asked for once this
						// slide has arrived (a step no longer blocks until it does).
						const int dir = drag.want(touch.px);
						if (!dir) drag.pushBumped = false;
						else if (carry.canStep(dir)) { step(dir); drag.pushBumped = false; }
						else if (!drag.pushBumped) { bump(dir); drag.pushBumped = true; }
					}
					// Still in the gap: the tile it last stepped over opens after the dwell.
					// Never while a key is down or waiting, or while the row still glides.
					if (end == CarryEnd::None && navLibraryEnabled()) {
						constexpr unsigned carryKeys = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | NavDpad::Mask;
						const bool keyDown = ((padHeld | pressed) & carryKeys) || navInputPending();
						const int frames = int(vblankCount - dwellVb);
						dwellVb = vblankCount;
						if (dwell.tick(carry, titleboxXpos[dev] == titleboxXdest[dev], keyDown, frames, receives)) openTarget();
					}
					// The page's slots the page turn left to be read (two-phase fill):
					// one per pass, as Browse's own loop streams them, so a turned page
					// fills in while its entry is still carried. Before 2026-09-23 the
					// carry never streamed, and every tile past the first screen stayed
					// the unknown-game picture until the drop.
					if (end == CarryEnd::None)
						navStreamPageSlot(listing, !navInputPending() && !navCardBudgetTaken());
					carryLidShut = navInputLidClosed();   // before the next pass's bgOperations()
				}
				navCarryButtonsEnd();
				navLibraryCarryFooter(nullptr, nullptr);
				clearText();
				updateText(false);
				if (end != CarryEnd::Dropped) closeTarget();
				// A drop onto the tile open to receive it is a file operation; anything else
				// is a drop in the gap.
				const int into = end == CarryEnd::Dropped ? dwell.open : -1;
				carrySoundService(true);   // a step's sound still due when the carry ended
				// The press that ends the carry is answered by the next VBlank: the
				// arrow starts back in under the tile at once (graphics.cpp
				// carryArrowOut, drawn by the handler), while a drop somewhere new
				// is still being saved - before 2026-09-25 nothing moved on either
				// screen for the ~10 frames the save and the refill take.
				showMovingArrow = false;

				// Touch-down (navCarryMotion.h): the row takes its resting spacing in
				// the same step the landing starts - drawn, until the tile is down, with
				// every tile exactly where the carry had it - then the tile falls into
				// its seat and the row closes up around it. Motion and sound pass
				// hook: touch-down (the landing's contact frame).
				// `beat`: what the top screen's object does as the tile touches down -
				// Place (somewhere new) or PutBack (where it was, or home again).
				// `contact`/`saved`: the FX layer's beats for the same touch-down,
				// scheduled on the landing's own contact frame (navFxCarryLanding).
				// `into`: the listing index of the tile it is held over, open to receive it,
				// when it goes into that tile (navFolderOrder.h CarryDwell); -1: into its seat.
				auto lower = [&](NavObject::CarryEvent beat, NavFx::Beat contact = NavFx::Beat::Land, bool saved = false, int into = -1) {
					showMovingArrow = false;
					// The socket leaves with the carry's background before the tile
					// starts down (the background reaches the screen a frame ahead
					// of the 3D row), so it is never seen empty; see the lift.
					if (ms().theme == TWLSettings::EThemeDSi) currentBg = 0;
					// A step no longer waits for its slide, so a drop can come while the
					// row is still sliding: it finishes under the raised tile first.
					// So does a page: the slide lands, then the tile comes down on it.
					for (int i = 0; i < 45 && (titleboxXpos[dev] != titleboxXdest[dev] || navTransitionActive()); i++) bgOperations(true);
					if (into >= 0) {
						// Into the tile it is held over: the page becomes the row without the
						// entry, that tile selected - under the held row, and nothing on screen
						// moves, since the tile is already under it - and the landing starts in
						// the step that lets the row go (graphics.cpp draws it from there). The
						// card and the operation's own copy of the row are untouched; the result
						// is published in place once the card has it (navFileOpsPublish).
						gameCasePausePaint(true);
						navCarryRowHold(true);
						const int row = into > carry.origin ? into - 1 : into;
						listing.erase(listing.begin() + carry.origin);
						file_count = listing.size();
						backFound = !listing.empty() && listing[0].name == "..";
						fileStartPos = 0;
						while (fileStartPos < file_count && listing[fileStartPos].isDirectory) ++fileStartPos;
						CURPOS = row - PAGENUM * 40;
						movingApp = row;
						recalculateBoxesCount();
						navRelistFolder(listing);
						navHookChanged();
						getFileInfo(scrn, dirContents, true);
						reloadIconPalettes();
						gameCasePausePaint(false);
						carryResult.slot = CURPOS;
					}
					{
						const int irq = enterCriticalSection();
						titleboxXspacing = 58;
						titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
						titlewindowXdest[dev] = titlewindowXpos[dev] = CURPOS * 5;
						navCarryLand(movingAppYpos, into >= 0);
						if (into >= 0) { navCarryTargetMoved(movingApp); navCarryRowHold(false); }
						const unsigned contactFrame = navFxCarryLanding(movingAppYpos, contact, saved);
						if (contact == NavFx::Beat::SilentLand) navBackTileShake(CURPOS, contactFrame + 1);
						leaveCriticalSection(irq);
					}
					// Its object comes down with it and answers at the contact. Gone into
					// another tile, it lets go as it comes down, and from this step the top
					// screen shows what it went into (carryResult, with updateBoxArt above).
					navCarryTopBeat(beat, movingAppYpos);
					if (into >= 0 && carryResult.on) navFolderReceive(carryResult.made);   // what the folder that comes takes in
					if (into >= 0) { gameCaseLeave(); carryResultService(); }
					// (The case letting go releases a wanted object on its way out: the
					// result is offered again every pass until it holds.)
					if (into >= 0) while (!navCarryLandStill()) { bgOperations(true); carryResultService(); }
					while (!navCarryLandStill()) bgOperations(true);
					// The 3D picture a VBlank draws is on screen a frame after the 2D
					// layers written behind it: one more frame, so the landing's last
					// pose is up before any text is (the title, or the notice - which
					// used to show a frame before the row had closed).
					bgOperations(true);
					movingAppYpos = 0;
					// The page's icons are up before the raised copy hands the row back.
					if (into >= 0) for (int i = 0; i < 6 && navIconUploadsPending(); i++) bgOperations(true);
				};
				// Back to its own page and slot while still raised, so it is seen
				// going home.
				auto goHome = [&] {
					if (carry.moved()) navFxFire(NavFx::Beat::Home, 128, 148, carry.origin < carry.target ? -1 : 1, 1);
					if (fileOpsParentRow) {
						if (chdir(fileOpsOriginFolder.c_str()) != 0) {
							navLogNote("nav: carry origin is no longer readable");
							return;
						}
						if (NavGames::on()) { ms().romfolder[dev] = fileOpsOriginFolder; NavGames::goLetter(fileOpsFromLetter); }
						navCarryRowHold(true); // restore the source row, not a reorder drop
						listing = fileOpsOriginListing;
						file_count = listing.size();
						carry.begin(fileOpsOriginIndex, listing.size(), !listing.empty() && listing[0].name == "..");
						movingApp = carry.origin;
						PAGENUM = carry.page(); CURPOS = carry.slot();
						// What the reading of the row above left behind is of that row: its first game, its kind of list, its length, its place under the tile.
						backFound = !listing.empty() && listing[0].name == "..";
						dirInfoIniFound = false;   // such a list lifts nothing
						for (fileStartPos = 0; fileStartPos < file_count && listing[fileStartPos].isDirectory;) ++fileStartPos;
						carryRowCounts();
						navRelistFolder(listing);
						getFileInfo(scrn, dirContents, false);
						titleboxXpos[dev] = titleboxXdest[dev] = CURPOS * titleboxXspacing;
						titlewindowXpos[dev] = titlewindowXdest[dev] = CURPOS * 5;
						navCarryRowHold(false);
						shouldersRendered = false; refreshShoulders();
						fileOpsCarryFolder = fileOpsOriginFolder;
						fileOpsParentRow = false; navInFolderLifted(false);
					}
					carry.cancel();
					if (carry.page() != PAGENUM) {
						navCarryTopBeat(NavObject::CarryEvent::Turn, carry.page() > PAGENUM ? 1 : -1);
						showPage(carry.page(), carry.slot(), 0);
					} else if (CURPOS != carry.slot()) {
						// It glances back the way it is going home.
						navCarryTopBeat(NavObject::CarryEvent::Home, carry.slot() > CURPOS ? 1 : -1);
						// The banks hold the tiles around the place it leaves: each tile's
						// picture is brought in as the way home comes to it, and the resting
						// row's whole at the end. Nothing did, and from three tiles away the
						// row stood at home with empty tiles until the next key.
						int bank[6] = {-1, -1, -1, -1, -1, -1};
						for (int i = 0; i < 40; i++) if (carryInView(i)) bank[i % 6] = i;
						auto bring = [&](int i) {
							if (i + PAGENUM * 40 >= (int)listing.size() || bank[i % 6] == i || (bank[i % 6] >= 0 && carryInView(bank[i % 6]))) return;
							bank[i % 6] = i;
							navIconUpdate(listing, i);
						};
						const int ahead = carry.slot() > CURPOS ? titleboxXspacing : -titleboxXspacing;
						CURPOS = carry.slot();
						titleboxXdest[dev] = CURPOS * titleboxXspacing;
						titlewindowXdest[dev] = CURPOS * 5;
						for (int n = 0; n < 45 && titleboxXpos[dev] != titleboxXdest[dev]; n++) {
							for (int i = 0; i < 40; i++) if (carryInView(i, ahead)) bring(i);
							bgOperations(true);
						}
						int first, count;
						navSlotWindow(first, count);
						for (int i = first; i < first + count; i++) bring(i);
					}
				};
				// Down and still somewhere new: the listing is renumbered (`reorder`,
				// unless drop() already did) and the row takes it. entryMap[] and every
				// ring slot are keyed by live listing index, so without this the
				// getFileInfo() below fills boxes from the records of the wrong rows -
				// wrong icon, title, TID and DSiWare flags - and the next move swaps in
				// the wrong cover. The row holds its last picture while its tables are
				// refilled in the new order (navCarryRowHold()): drawn meanwhile, it
				// mixed the two orders for the frames the refill takes. The top screen
				// holds for those few frames too (its clock picks up where it stopped):
				// painted through them, every service pass of the refill waited on a
				// case picture, and it took 22 frames instead of 3 (rig, 2026-09-25).
				auto seatInRow = [&](auto reorder) {
					gameCasePausePaint(true);
					navCarryRowHold(true);
					reorder();
					movingApp = carry.target;   // the raised copy is the entry at its new index now
					navRelistFolder(listing);
					navHookChanged();
					getFileInfo(scrn, dirContents, false);
					navCarryRowHold(false);
					gameCasePausePaint(false);
					// The page's new icons go up the VBlank after the row is drawn
					// again (the hold's second step), a few a VBlank: they are up before
					// the raised copy hands over to the row. Handed over at once, a
					// neighbour folder's picture never came (rig v4-v8: the tile beside
					// the drop stayed a plain folder).
					for (int i = 0; i < 6 && navIconUploadsPending(); i++) bgOperations(true);
				};
				bool saveFailed = false, topLetGo = false;
				std::vector<std::string> overAside;   // this row by name, when an earlier order of the owner's lies aside (Sort): asked once it is down
				NavFileOps::Refusal fileOpsRefusal;
				// A letter has the order of the names, and in the row the folders stand before the games: a drop in a gap that would
				// have it otherwise goes home and says so.
				NavRefusal::Line noGap = NavRefusal::None;
				if (end == CarryEnd::Dropped && into < 0 && NavGames::on()) {
					if (fileOpsFromLetter >= 0) { if (fileOpsParentRow || carry.moved()) noGap = NavRefusal::Letter; }
					else if (!fileOpsParentRow && carry.moved() && NavGames::at() == NavGames::At::Row) {
						int first = 0, count = 0;   // its own kind, of those that lie here
						for (int i = 0; i < (int)listing.size(); ++i) if (listing[i].isDirectory == fileOpsCarried.isDirectory && navEntryHere(listing[i])) { if (!count) first = i; ++count; }
						if (carry.target < first || carry.target >= first + count) noGap = NavRefusal::Front;
					}
				}
				if (noGap != NavRefusal::None) {
					goHome();
					lower(NavObject::CarryEvent::PutBack, NavFx::Beat::SilentLand);
					navRefuse(noGap);
				} else if (end == CarryEnd::Dropped && navLibraryEnabled() && (fileOpsParentRow || into >= 0)) {
					// Card-operation hook: read-only planning BEFORE landing. Never
					// move the on-screen object to a destination the card refuses.
					NavFileMenu::Planner planner;
					NavFileOps::Outcome out;
					std::string select = fileOpsCarried.name;
					// Onto the tile open to receive it, or (a carry lifted UP into the parent
					// row) into the gap it is in.
					const auto &target = listing[into >= 0 ? into : carry.target];
					if (into >= 0 && target.isDirectory && target.name != "..") {
						out = planner.move(fileOpsOriginFolder, fileOpsCarried.name, navEntryHere(target) ? NavFileOps::join(fileOpsCarryFolder, target.name) : target.fullPath);
						select = target.name;
					} else if (fileOpsParentRow) {
						auto row = listing;
						NavFolderOrder::move(row, carry.origin, carry.target);
						out = planner.move(fileOpsOriginFolder, fileOpsCarried.name, fileOpsCarryFolder, navFileOpsOrder(fileOpsCarryFolder, row));
					} else {
						navEnsureSlot(listing, into - PAGENUM * 40);
						out = planner.dropCreate(fileOpsOriginFolder, fileOpsCarried.name, target.name, fileOpsCarriedTitle, navFileOpsTitleLine(into - PAGENUM * 40));
						select = out.plan.name;
					}
					bool placed = false;
					if (out.refusal) {
						closeTarget();
						fileOpsRefusal = out.refusal;
						goHome();
					} else {
						// Not queued (its reason is already on screen): it goes home.
						placed = navFileOpsQueue(out, select, listing, &fileOpsOriginListing);
						if (!placed) { closeTarget(); goHome(); }
						ms().romfolder[dev] = fileOpsCarryFolder;
					}
					// Into a tile, the top screen shows the result from the landing on:
					// the folder it goes into, or the one being made (carryResult).
					if (placed && into >= 0) {
						carryResult.on = true;
						carryResult.made = !target.isDirectory;
						carryResult.name = select;
						carryResult.cards = 0;
					}
					// The top screen's object sets down where the card will take it,
					// or goes home with it when the card refuses.
					lower(placed ? NavObject::CarryEvent::Place : NavObject::CarryEvent::PutBack, NavFx::Beat::Land, false, placed ? into : -1);
					if (placed && into >= 0) topLetGo = true;
					// Until the card's result is published in place (navFileOpsPublish,
					// which eases the row from what is on screen to the result), the row
					// stays as the carry left it: the entry where it was set down, its
					// neighbours closed up around it. Handed back in the listing's old
					// order, the set-down tile turned into its neighbour and the entry
					// jumped back to where it was lifted from, every tile between sliding
					// a slot in one frame (rig, v59e41 candidate). Only the row in RAM is
					// renumbered; the card, the saved order and the operation's own rows
					// are untouched (navFileOpsQueue kept its own copy of the listing
					// above), and Browse takes no input until the operation has published.
					if (placed && into < 0 && carry.moved()) seatInRow([&] { NavFolderOrder::move(listing, carry.origin, carry.target); });
				} else if (end == CarryEnd::Dropped && carry.moved()) {
					// Motion and sound pass hook: drop. The entry stays up while its new
					// order is saved and settles only once that is proved on the card
					// (decision 7). If it cannot be saved, it is seen going home still
					// raised, and settles there.
					const std::string folder = getcwd(path, PATH_MAX) ? path : "";
					// The top screen holds still (it is held up, waiting for the set-down)
					// while the order is saved: its object or case would otherwise be
					// re-rendered by every service pass of that work and hold the
					// set-down back (7 frames for a case on the rig when the page's
					// refill came first too). Its clock picks up where it stopped.
					gameCasePausePaint(true);
					// Saved first; the listing changes only once the new order is
					// proved on the card.
					const auto result = NavFolderOrder::drop(listing, carry,
					    [](const DirEntry &e) -> const std::string & { return e.name; },
					    [&](const std::vector<std::string> &names) {
						    if (folder.empty()) return false;
						    std::vector<std::string> laid = names;
						    if (NavGames::at() == NavGames::At::Row) {
							    auto row = listing;
							    NavFolderOrder::move(row, carry.origin, carry.target);
							    laid = navRowOrder(folder, row);
						    }
						    if (navOrderIsAside(folder.c_str())) { overAside = laid; return true; }
						    navOrderKeepAsides();
						    NavUndo::ordering(folder, navOrderStore);
						    return navOrderSave(navOrderStore, folder, laid);
					    });
					gameCasePausePaint(false);
					if (result == NavFolderOrder::Drop::Saved) {
						// Proved on the card: it comes down at once, its object with it.
						// The row under it is drawn from the page's old tables in the
						// carry's own order - the new one (movingApp is still the slot
						// it was lifted from: NavCarryMotion::blendSlot) - so nothing
						// waits for the page to be renumbered and refilled. Before
						// 2026-09-25 that came first, and the tile hung in the air for
						// the ~6 frames it took in the rig (more on a card), the top
						// screen held still with it. The FX layer's contact dust and its
						// saved glint ride this landing too (navFxCarryLanding): the order
						// is proved on the card, so the glint is due as it touches down.
						if (overAside.empty()) NavUndo::ordered();
						lower(NavObject::CarryEvent::Place, NavFx::Beat::Land, overAside.empty());
						// Down and still: the listing was renumbered by the save (drop()).
						seatInRow([] {});
					} else {
						// Nothing changed, on the card or in the listing: it goes home
						// and the notice below says why.
						saveFailed = true;
						goHome();
						lower(NavObject::CarryEvent::PutBack, NavFx::Beat::SilentLand);
					}
					if (navTrace()) {
						char note[128];
						snprintf(note, sizeof(note), "nav: carry drop %d->%d %s", carry.origin, carry.target,
						         saveFailed ? "SAVE FAILED, previous order kept" : overAside.empty() ? "saved" : "asked, one lies aside");
						navLogNote(note);
					}
				} else if (end == CarryEnd::Dropped) {
					// Motion and sound pass hook: drop (where it was).
					lower(NavObject::CarryEvent::PutBack);
				} else {
					// Motion and sound pass hook: cancel (B, or Y on its way to the prompt).
					if (end == CarryEnd::Cancelled) snd().playBack();
					goHome();
					lower(NavObject::CarryEvent::PutBack, NavFx::Beat::HomeLand);
					navLogNote(end == CarryEnd::Cancelled ? "nav: carry cancelled" : "nav: carry put back for hide/delete");
				}

				{
					// The raised copy hands over to the row's own tile, which is drawn at
					// the same place: one step for the VBlank handler.
					const int irq = enterCriticalSection();
					movingApp = -1;
					movingAppIconSlot = -1;
					navCarryLandEnd();
					titleboxXspacing = 58;
					titleboxXdest[dev] = titleboxXpos[dev] = CURPOS * titleboxXspacing;
					titlewindowXdest[dev] = titlewindowXpos[dev] = CURPOS * 5;
					leaveCriticalSection(irq);
				}
				navEnsureSlot(listing, CURPOS);
#ifdef HOME_GUEST
				homeSelection(listing, CURPOS + PAGENUM * 40);   // no step brought it here: carried past the waiting game and home again it is not that game
#endif
				// The top screen is asked for again only if the carry did not keep
				// it: a case or object that was carried is still there, and asking
				// again cleared the case's picture for the two frames its art took to
				// decode (rig, same-spot drop).
				if (!topHeld || topLetGo) boxArtLoaded = false;
				// Decision 7: a drop that could not be saved says so, where the title
				// goes, while the carry still counts as the control surface.
				if (saveFailed) navOrderNotice("Couldn't save the order", "");
				if (fileOpsRefusal) navFileOpsQuestion(fileOpsRefusal);
				bool glidesBack = false;
				if (!overAside.empty() && getcwd(path, PATH_MAX)) {
					const std::string folder = path;
					int said = PAGE_FILES(pageSay(Say::Replace));
					if (said < 0) said = navFileOpsQuestion("Replace your custom order?", "Replace");
					const bool replace = said == 1;
					if (replace) navOrderKeepAsides();
					if (!replace || !navOrderSave(navOrderStore, folder, overAside)) {   // saved, it is no longer aside
						if (replace) navOrderNotice("Couldn't save the order", "");
						glidesBack = true;
					}
				}
				// The title goes back before the carry stops claiming to be the
				// control surface, so Browse is one again first.
				const bool titled = CURPOS + PAGENUM * 40 < (int)listing.size();
				if (!titled) showSTARTborder = false;
				else {
					clearText();
					// Gone into a tile: the panel says what is happening (the operation's
					// own line, navFileOpsQuietStep) - not the title of the tile it went
					// into, which is on its way to being the result the top screen shows.
					if (carryResult.on) { navFileOpsProgress = STR_FO_WORKING; writeBannerText(navFileOpsProgress, navFileOpsProgress); }
					else titleUpdate(listing[CURPOS + PAGENUM * 40].isDirectory, listing[CURPOS + PAGENUM * 40].name, CURPOS);
					bannerTextShown = true;
					updateText(false, false);
					showSTARTborder = true;
					currentBg = 1;
					navPanelWithText();   // the panel and its title, in one frame
				}
				navCarryEnded();
				// To the order that is in force: once the panel is back, which does not change while a row moves.
				if (glidesBack) navOrderRow(scrn, dirContents, true);
				if (end == CarryEnd::Cancelled) {
					char timing[128];
					snprintf(timing, sizeof(timing), "nav: fileops cancel confirm=%lu ready=%lu frames=%lu", (unsigned long)navFileOpsConfirmVb,
					    (unsigned long)vblankCount, (unsigned long)(vblankCount - navFileOpsConfirmVb));
					navLogNote(timing);
				}
				return end;
			};

			// A on a game that waits, from the row or from Details: no cartridge, for it is in already. The checks while the menu stands as it is, then its own picture.
			GameLaunchStays staysOpen;
#ifndef HOME_GUEST
			staysOpen.waits = [&]() -> bool {
				char here[PATH_MAX];
				if (!isValid[CURPOS] || isTwlm[CURPOS] || isHomebrew[CURPOS] || ms().secondaryDevice || !getcwd(here, sizeof here)) return false;
				std::string whole = here;
				if (whole.empty() || whole.back() != '/') whole += '/';
				return homeWaitsHere(whole + dirContents[scrn].at(CURPOS + PAGENUM * 40).name);
			};
			staysOpen.picture = [&] { return stays; };
			staysOpen.checked = [&] { checkedAhead = true; };
			staysOpen.sure = [&] {     // while its colour opens: what else would hold the picture up after it
				extern bool homeSwitchCheatsFit(const std::string &name);
				extern void writeSoftResetId(void);
				const std::string &name = dirContents[scrn].at(CURPOS + PAGENUM * 40).name;
				if (ms().updateRecentlyPlayedList) { notePlayed(name); playedNoted = true; }
				homeSwitchCheatsFit(name);         // (what has no room is asked where it always is)
				writeSoftResetId();
			};
#endif
			if ((pressed & KEY_Y) && ms().theme == TWLSettings::EThemeDSi && !ms().macroMode
			    && !ms().kioskMode && isValid[CURPOS] && !isTwlm[CURPOS] && !isDirectory[CURPOS]
			    && bannerTextShown && showSTARTborder) {
				navEarlyTake(KEY_Y);
				navTraceState("details.begin", keysHeld(), pressed);
				if (navTrace()) {
					char note[128];
					snprintf(note, sizeof(note), "details game=%.4s file=%.96s", gameTid[CURPOS],
					         dirContents[scrn].at(CURPOS + PAGENUM * 40).name.c_str());
					navLogNote(note);
				}
				NavGameLocation source(dirContents[scrn].at(CURPOS + PAGENUM * 40).fullPath);
#ifdef WIDE_TILES
				const bool play = source.valid() && gameTiles(navSlotPath(CURPOS), dirContents[scrn].at(CURPOS + PAGENUM * 40).name, &hasDsiBinaries, &dsiBinariesChecked
				               GAME_TILES_START(prepareGameLaunch, [&](u16 *two) { return startColours(dirContents[scrn].at(CURPOS + PAGENUM * 40).name, two); }, &cartridgePlay));
				if (play) { titleUpdate(false, dirContents[scrn].at(CURPOS + PAGENUM * 40).name, CURPOS); updateText(false, false); retainedForLaunch = HG_GUEST_VALUE(false, nativeLaunchView); }
				else if (!gamePreviewOwnsTopScreen() && !gamePreviewBusy()) { sfxRestFrames = 0; sfxClipStarted = sfxPreviewStarted = false; }   // the manual or the options had the upper screen: the clip begins again
#else
				const bool play = source.valid() && gameOverview(dirContents[scrn].at(CURPOS + PAGENUM * 40).name,
				                               &hasDsiBinaries, &dsiBinariesChecked, prepareGameLaunch,
				                               [&](u16 *two) { return startColours(dirContents[scrn].at(CURPOS + PAGENUM * 40).name, two); }, staysOpen);
#endif
#ifdef NAV_AHEAD
				navSheetEarlyBack();   // nothing, unless the page did not come
#endif
				navTraceState("details.end", keysHeld(), play ? KEY_A : 0);
				navDeferredSaveActivity(); navHistoryActivity();
#ifndef WIDE_TILES      // the page has checked nothing: the row does, as for its own A
				// The modal ran these same checks before seating the cartridge.
				cartridgePlay = play;
#endif
				pressed = held = play ? KEY_A : 0;
				bannerTextShown = play;
				sfxRestVb = vblankCount;
			}

			int folderWants = 0;
#ifdef WIDE_TILES
			if ((pressed & KEY_Y) && bannerTextShown && showSTARTborder && folderTilesFor(CURPOS) && getcwd(path, PATH_MAX)) {
				std::unique_ptr<NavFileOps::Outcome> renamed;
				folderWants = folderTiles(NavFileOps::join(path, dirContents[scrn].at(CURPOS + PAGENUM * 40).name), renamed);
				navDeferredSaveActivity(); navHistoryActivity();
				bannerTextShown = folderWants;                     // the title box is the row's again: its words come back by themselves, or at once where something goes on with them
				if (renamed) {                                     // seen at once, for the card takes a second. The bar's words stand on this picture too, as on the page's last one: they go when "Undo" comes
					navRowNamed(renamed->plan.insideOrder.front(), true);
				}
				else if (folderWants) { titleUpdate(true, dirContents[scrn].at(CURPOS + PAGENUM * 40).name, CURPOS); updateText(false, false); }
				pressed = held = folderWants == FolderPage::Open ? KEY_A : 0;
				sfxRestVb = vblankCount;
				if (renamed) {
					navFileOpsConfirmVb = vblankCount;
					barInText = navFileOpsQueue(*renamed, renamed->plan.insideOrder.front(), dirContents[scrn]);
					continue;
				}
				if (folderWants == FolderPage::Rename) { navRenameRequested = true; continue; }      // on the sheet: the page to write on is not there
				if (folderWants > FolderPage::Hide) folderWants = 0;
			}
#endif
			// Home's Switch (homeSwitch.h): the player chose this game in Home and
			// confirmed it there. The launch checks run here as for any launch;
			// like a launch from Details, there is no lead-in (the launch sound comes with homeSwitchFinish) and
			// no "saving" screen, and the Startup block below commits it.
			if (switchLaunch) {
				switchLaunch = false;
				homeSwitchChecks();
				const bool play = navSlotIsReady(CURPOS) && prepareGameLaunch({});
#ifndef HOME_GUEST
				u16 two[2];
				if (play && stays) {
					launchStillGo(stays, gameWaitPaper(CURPOS, two) ? two : nullptr, nullptr);
				}
#endif
				homeSwitchFinish(play, play ? "committed" : "a launch check declined");
				if (!play) {
					clearText(); updateText(false); showSTARTborder = bannerTextShown = boxArtLoaded = shouldersRendered = false;
					return "null";   // the ordinary menu, shown by the page build it re-enters
				}
				cartridgePlay = true;
				pressed = held = KEY_A;
				bannerTextShown = showSTARTborder = true;
			}

			buttonArrowTouched[0] = ((keysHeld() & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, false));
			buttonArrowTouched[1] = ((keysHeld() & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, true));

			if ((held & KEY_LEFT) || ((held & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, false))) { // Left or button arrow (DSi theme)
				navKeyCatcherViewReady();   // no one else reads the pad in a step, and it may read the next tiles from the card
				moveCursor(false, dirContents[scrn]);
				if (!retainedForLaunch && horizontalNavInput) releasePresentation();
				dsiBinariesChecked = false;
				apChecked = false;
				checkedDSiWareCompatibleB4DS = false;
				dsiWareRAMLimitMsgPrepped = false;
				infoCheckTimer = 0;
			} else if ((held & KEY_RIGHT) || ((held & KEY_TOUCH) && navPageArrowTouched(touch.px, touch.py, true))) { // Right or button arrow (DSi theme)
				navKeyCatcherViewReady();
				moveCursor(true, dirContents[scrn]);
				if (!retainedForLaunch && horizontalNavInput) releasePresentation();
				dsiBinariesChecked = false;
				apChecked = false;
				checkedDSiWareCompatibleB4DS = false;
				dsiWareRAMLimitMsgPrepped = false;
				infoCheckTimer = 0;
			} else if ((((pressed & ~navHookOtherKeys() & KEY_X) && carryByX) || ((pressed & ~navHookOtherKeys() & KEY_UP) && carryByUp))
			           && CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()) { // Lift and carry (DSi & 3DS themes)
				// Only the owner's own X or Up lifts: a hook's key never starts a carry.
				carryHidePrompt = carryRun(false, true) == CarryEnd::HidePrompt;
				// The carry used this pass's keys. Nothing below may act on them:
				// the A or X that dropped it would launch or prompt, the B that
				// cancelled it would leave the folder.
				pressed = held = 0;
			} else if (!navLibraryEnabled() && (pressed & KEY_TOUCH) && touch.py > 171 && touch.px >= 19 && touch.px <= 236 && ms().theme == TWLSettings::EThemeDSi) { // Scroll bar (DSi theme)
				touchPosition startTouch = touch;
				showSTARTborder = false;
				titleboxXspeed = 3;
				scrollWindowTouched = true;

				dsiBinariesChecked = false;
				apChecked = false;
				checkedDSiWareCompatibleB4DS = false;
				dsiWareRAMLimitMsgPrepped = false;
				infoCheckTimer = 0;

				int prevPos = CURPOS;
				while (1) {
					scanKeys();
					touchRead(&touch);
					bgOperations(true);

					if (keysHeld() & KEY_TOUCH) {
						titlewindowXdest[ms().secondaryDevice] = std::clamp(touch.px - 30, 0, 192);
						titleboxXdest[ms().secondaryDevice] = std::clamp((touch.px - 30) * titleboxXspacing / 5 - 28, 0, titleboxXspacing * last_used_box);
					} else {
						int dest = (titleboxXdest[ms().secondaryDevice] + 28) / titleboxXspacing;
						titlewindowXdest[ms().secondaryDevice] = dest * 5;
						titleboxXdest[ms().secondaryDevice] = dest * titleboxXspacing;

						if (titleboxXdest[ms().secondaryDevice] == titleboxXpos[ms().secondaryDevice])
							break;
					}

					prevPos = CURPOS;
					CURPOS = std::clamp((titleboxXpos[ms().secondaryDevice] + 28) / titleboxXspacing, 0, last_used_box);

					// Load icons
					if (prevPos != CURPOS) {
						for (int i = 0; i < 6; i++) {
							const int pos = (CURPOS - 2 + i);
							if (pos >= 0 && pos + PAGENUM * 40 < file_count) {
								navIconUpdate(dirContents[scrn], pos);
							}
						}
					}

					if (CURPOS + PAGENUM * 40 < ((int)dirContents[scrn].size())) {
						currentBg = 1;
						clearText();
						titleUpdate(dirContents[scrn][CURPOS + PAGENUM * 40].isDirectory,
									dirContents[scrn][CURPOS + PAGENUM * 40].name,
									CURPOS);
						bannerTextShown = true;
						updateText(false);
					} else {
						clearText();
						updateText(false);
						currentBg = 0;
					}
				}
				scrollWindowTouched = false;
				titleboxXspeed = 8;

				waitForNeedToPlayStopSound = 1;
				snd().playSelect();
				boxArtLoaded = false;
				bannerTextShown = false;
				settingsChanged = true;
				touch = startTouch;
				if (CURPOS + PAGENUM * 40 < ((int)dirContents[scrn].size()))
					showSTARTborder = true;
			} else if ((pressed & KEY_TOUCH) && touch.py > 76 && touch.py < (ms().theme == TWLSettings::EThemeDSi ? 164 : 144)) { // Dragging icons
				touchPosition startTouch = touch;

				dsiBinariesChecked = false;
				apChecked = false;
				checkedDSiWareCompatibleB4DS = false;
				dsiWareRAMLimitMsgPrepped = false;
				infoCheckTimer = 0;

				bool tapped = false;
				bool dsiCursorMove = false;
				// Touch and hold a tile about 0.4 s to lift it (decision 3, Browse in
				// the library view). A hold has to survive a resting stylus, so it
				// allows a little more wobble than the 2px that otherwise starts a drag.
				const bool holdLifts = carryByX || holdRefusal != NavRefusal::None;
				const int dragSlop = holdLifts || navLibraryEnabled() ? NavFolderOrder::HoldSlopPx : 2;
				const u32 touchDownVb = vblankCount;
				bool holdLift = false, aside = false;
				navEarlyPenLoop(true);
				while (1) {
					bgOperations(true);   // some three refreshes in Home: what is read before it is old behind it
#ifdef HOME_GUEST_HW
					if (homeMenuBackWaits()) { aside = true; break; }   // Home was closed with the pen on the tile, and this is the next visit: no tap
#endif
					scanKeys();
					touchRead(&touch);

					if (!(keysHeld() & KEY_TOUCH)) {
						tapped = true;
						break;
					} else if (touch.px < startTouch.px - dragSlop
							|| touch.px > startTouch.px + dragSlop) {
						break;
					} else if (holdLifts && (u32)(vblankCount - touchDownVb) >= NavFolderOrder::HoldLiftVblanks) {
						holdLift = true;
						break;
					}
				}

				const int penBy = navEarlyPenLoop(false);   // the row has set off already
				if (penBy) tapped = true, holdLift = false;
				if (aside) {
					pressed = held = 0;
					dsiCursorMove = true;   // nothing of this touch is left
				} else if (holdLift) {
					// The tile under the stylus, by the same zones a tap uses.
					const int slot = CURPOS + NavFolderOrder::rowTouchOffset(startTouch.px);
					const int index = PAGENUM * 40 + slot;
					if (slot >= 0 && slot <= last_used_box && index < (int)dirContents[scrn].size()) {
						if (holdRefusal != NavRefusal::None) {
							navRefuse(holdRefusal);
							// The hold is answered; letting go is not a tap on the tile.
							do { scanKeys(); bgOperations(true); } while (keysHeld() & KEY_TOUCH);
						} else if (index == 0 && backTileFirst) {
							carryRefuseBack();
						} else {
							if (slot != CURPOS) {
								CURPOS = slot;   // the lift re-centres the row on it
								navEnsureSlot(dirContents[scrn], CURPOS);
								gameCaseLeave();   // the selection's case is not the carried entry's (carryRun announces its object)
							}
							carryHidePrompt = carryRun(true, true) == CarryEnd::HidePrompt;   // the stylus is the owner's
						}
					}
					pressed = held = 0;   // as for X: nothing below acts on this touch
				} else if (tapped) {
					const int moveBy = penBy ? penBy : NavFolderOrder::rowTouchOffset(startTouch.px);

					if (moveBy == 0) {
						gameTapped = bannerTextShown && showSTARTborder;
					} else if (ms().theme == TWLSettings::EThemeDSi) {
						// The tile beside, or the one behind it: the same step as the keys', two tiles in one glide.
						// On the bare ground beside the last one it does nothing: the row gives only to a key.
						const int to = CURPOS + moveBy;
						if (to < 0 || to > last_used_box) {}
						else if (moveBy == -1 || moveBy == 1) moveCursor(moveBy > 0, dirContents[scrn]);
						else {
							snd().playSelect();
							moveCursor(moveBy > 0, dirContents[scrn], 0xFFFF, 0, true, to);
						}
						dsiCursorMove = true;
					} else if (ms().theme != TWLSettings::EThemeSaturn) {
						CURPOS = std::clamp(CURPOS + moveBy, 0, last_used_box);

						// Load icons
						for (int i = 0; i < 6; i++) {
							const int pos = (CURPOS - 2 + i);
							if (pos >= 0 && pos + PAGENUM * 40 < file_count) {
								navIconUpdate(dirContents[scrn], pos);
							}
						}
					}
				} else if (ms().theme != TWLSettings::EThemeSaturn) {
					draggingIcons = true;
					int prevPos = CURPOS;
					showSTARTborder = false;
					navEarlyPull(touch.px);

					while (1) {
						scanKeys();
						touchRead(&touch);
						bgOperations(true);
#ifdef HOME_GUEST_HW
						if (homeMenuBackWaits()) break;   // Home was closed with the row in the hand
#endif

						if (!navEarlyPulls()) {   // let go: the refresh of the lift has sent it to its tile
							titleboxXspeed = 6;
							titlewindowXdest[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice] / titleboxXspacing * 5;

							int prevPos;
							do {
								scanKeys();
								if (keysDown() & KEY_TOUCH)
									touchRead(&touch);
								swiWaitForVBlank();

								prevPos = CURPOS;
								CURPOS = std::clamp((titleboxXpos[ms().secondaryDevice] + 28) / titleboxXspacing, 0, last_used_box);

								if (CURPOS != prevPos) {
									// Load icons
									for (int i = 0; i < 6; i++) {
										int pos = (CURPOS - 2 + i);
										if (pos >= 0 && pos + PAGENUM * 40 < file_count) {
											navIconUpdate(dirContents[scrn], pos);
										}
									}

									clearText();
									if (CURPOS + PAGENUM * 40 < ((int)dirContents[scrn].size())) {
										currentBg = 1;
										titleUpdate(dirContents[scrn][CURPOS + PAGENUM * 40].isDirectory,
													dirContents[scrn][CURPOS + PAGENUM * 40].name,
													CURPOS);
									} else {
										currentBg = 0;
									}
									if (ms().theme == TWLSettings::EThemeHBL) {
										printLarge(false, 0, 142, "^", Alignment::center, FontPalette::overlay);
										printSmall(false, 4, 174, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
										printSmall(false, 256-4, 174, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
									} else if (ms().macroMode && ms().theme != TWLSettings::EThemeSaturn) {
										printSmall(false, 4, 152, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
										printSmall(false, 256-4, 152, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
									}
									updateText(false);
								}
							} while (titleboxXdest[ms().secondaryDevice] != titleboxXpos[ms().secondaryDevice] && !(keysHeld() & KEY_TOUCH));

							// Wait a little bit to give time to re-grab
							for (const u32 since = vblankCount; (u32)(vblankCount - since) < 10 && !(keysHeld() & KEY_TOUCH);) {   // (refreshes: a round is three of them in Home)
								bgOperations(true);
								scanKeys();
							}

							if (keysHeld() & KEY_TOUCH) {
								touchRead(&touch);
								draggingIcons = true;
								navEarlyPull(touch.px);
								titleboxXspeed = 3;
								continue;
							}

							break;
						}

						titlewindowXdest[ms().secondaryDevice] = std::clamp(titleboxXdest[ms().secondaryDevice] * 5 / titleboxXspacing, 0, 192);
						CURPOS = std::clamp((titleboxXpos[ms().secondaryDevice] + 28) / titleboxXspacing, 0, last_used_box);

						if (prevPos != CURPOS) {
							// Load icons
							for (int i = 0; i < 6; i++) {
								int pos = (CURPOS - 2 + i);
								if (pos >= 0 && pos + PAGENUM * 40 < file_count) {
									navIconUpdate(dirContents[scrn], pos);
								}
							}
						}

						clearText();
						if (CURPOS + PAGENUM * 40 < ((int)dirContents[scrn].size()) && titleboxXdest[ms().secondaryDevice] > -28 && titleboxXdest[ms().secondaryDevice] < titleboxXspacing * 39 + 28) {
							currentBg = 1;
							titleUpdate(dirContents[scrn][CURPOS + PAGENUM * 40].isDirectory,
										dirContents[scrn][CURPOS + PAGENUM * 40].name,
										CURPOS);
						} else {
							currentBg = 0;
						}
						if (ms().theme == TWLSettings::EThemeHBL) {
							printLarge(false, 0, 142, "^", Alignment::center, FontPalette::overlay);
							printSmall(false, 4, 174, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
							printSmall(false, 256-4, 174, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
						} else if (ms().macroMode && ms().theme != TWLSettings::EThemeSaturn) {
							printSmall(false, 4, 152, (showLshoulder ? STR_L_PREV : STR_L), Alignment::left, FontPalette::overlay);
							printSmall(false, 256-4, 152, (showRshoulder ? STR_NEXT_R : STR_R), Alignment::right, FontPalette::overlay);
						}
						updateText(false);

						prevPos = CURPOS;
					}
					draggingIcons = false;
				}

				if (!dsiCursorMove && !holdLift) {   // a carry leaves the row as it should be
					titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
					titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
					boxArtLoaded = false;
					settingsChanged = true;
					bannerTextShown = false;
					titleboxXspeed = (ms().theme == TWLSettings::EThemeDSi) ? 8 : 3;
#ifdef HOME_GUEST
					homeSelection(dirContents[scrn], CURPOS + PAGENUM * 40);   // the row was pulled here
#endif
					touch = startTouch;
					needToPlayStopSound = true;
					if (!gameTapped && CURPOS + PAGENUM * 40 < ((int)dirContents[scrn].size())) {
						showSTARTborder = (ms().theme == TWLSettings::ETheme3DS ? true : false);
					}
				}
			}

			if (CURPOS < 0)
				ms().cursorPosition[ms().secondaryDevice] = 0;
			else if (CURPOS > 39)
				ms().cursorPosition[ms().secondaryDevice] = last_used_box;

            if (navTrace() && (pressed&(KEY_A|KEY_START))) {
                char note[160];
                snprintf(note,sizeof(note),"nav: activate key=%x shown=%d border=%d pos=%d count=%d dir=%d action=%d",
                    pressed,bannerTextShown,showSTARTborder,CURPOS,file_count,
                    CURPOS>=0 && CURPOS<40 ? isDirectory[CURPOS] : 0,static_cast<int>(navLibrarySelectionAction()));
                navLogNote(note);
            }
			// Startup...
			if ((((pressed & KEY_A) || (pressed & KEY_START) || (ms().theme == TWLSettings::ETheme3DS && (pressed & KEY_TOUCH) && touch.py > 171)) && bannerTextShown && showSTARTborder) || gameTapped) {
				gameTapped = false;   // one tap, one answer: every way out of here goes on with the row
				bannerTextShown = false; // Redraw title when done
				// The ensure above cannot leave this false. If it ever did,
				// refuse rather than act on another entry's flags.
				if (!navSlotIsReady(CURPOS)) { navLogNote("nav: activate refused, slot not ready"); snd().playWrong(); continue; }
				DirEntry *entry = &dirContents[scrn].at(CURPOS + PAGENUM * 40);
				NavGameLocation source(entry->isDirectory ? std::string() : entry->fullPath);
				if (!source.valid()) { snd().playWrong(); continue; }
				const int intoLetter = entry->isDirectory ? NavGames::letterByPath(entry->fullPath) : -1;
				// The row and its letters stand before the card has been asked again: what has gone since is found out here.
				// (Not for a folder whose list lies ready: it was read from the card while the row rested on it, and chdir() below walks there anyway.)
				const auto listReady = [&] {
					const std::string &here = ms().romfolder[ms().secondaryDevice], way = !navEntryHere(*entry) ? entry->fullPath : here + (here.back() == '/' ? "" : "/") + entry->name;
					return entry->isDirectory && NavListingCache::has(way.c_str(), navListingSignature(way.c_str(), extensionList));
				};
				if (NavGames::on() && NavGames::at() != NavGames::At::Folder && intoLetter < 0 && !listReady() && access((navEntryHere(*entry) ? entry->name : entry->fullPath).c_str(), F_OK) != 0) { NavGames::look(); snd().playWrong(); bannerTextShown = true; continue; }
				if (entry->isDirectory) {
					// Enter selected directory
					navSpanBegin(NavSpanFolderEnter);
					navTwoPhaseBegin();   // the press the two-phase report measures from
					navFastFade = navEnabled() && ms().theme == TWLSettings::EThemeDSi;
					// Bound to this entry's identity at the press edge; the scene rejects a mismatch.
					// Out of an empty folder: what stands on top is that folder, and its tile is where the row above lands. It stays.
					if (entry->name != "..") navObjectCommit(NavObjectEnter, navObjectIdentity(entry->name.c_str()));
					else if (navObjectFolderPops()) { navFolderBringRow(dirContents[scrn]); navObjectCommit(NavObjectReturn, 0); }   // (it stands open: its games go back into it)
					// V57k: was navBackLatchArm(), which armed a B-only latch and
					// left A uncovered for the whole re-entry. The catcher stays
					// armed across it; the difference is the rule, not the
					// coverage - a B banked here is delivered on the new page
					// exactly as V43 made it, an A banked here is discarded.
					gameCaseLeave(); navKeyCatcherViewChanging(entry->name == ".." ? navKeyCatcherKeys() : KEY_X | KEY_Y); folderLeft = entry->name == ".."; navTransitionBegin(false, folderLeft ? -1 : 1);
					navRingAbandon();
					(ms().theme == TWLSettings::EThemeSaturn) ? snd().playLaunch() : snd().playSelect();
					if (navObjectFolderPops()) {}   // heard as it moves (navFolderSounds.h)
					else if (entry->name == "..") navThingsFolderShuts(); else if (navObjectOnStage()) snd().playThing(NavThings::FolderOpen);
					navObjectFolderBegins();
					if (!navTransitionHolding() && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
						navSpanBegin(NavSpanFadeOut);
						fadeType = false; // Fade to white
						for (int i = 0; i < 6; i++) {
							bgOperations(true);
						}
						navSpanEnd(NavSpanFadeOut);
					}
					ms().pagenum[ms().secondaryDevice] = 0;
					ms().cursorPosition[ms().secondaryDevice] = 0;
					titleboxXdest[ms().secondaryDevice] = 0;
					titlewindowXdest[ms().secondaryDevice] = 0;
					titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice];
					titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice];
					if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) whiteScreen = true;
					// entry->isDirectory is always object-owned (Folder or the
					// Back entry - see navObjectKindFor()), so no box art was
					// ever drawn for this row and clearBoxArt()'s own pixel
					// redraw has nothing of its own to clear here. The
					// bgOperations() loop just above already let the object's
					// own flap/travel/reveal advance and paint real frames
					// (navObjectTick, called from gameCaseTick each of those
					// iterations) - calling clearBoxArt() here unconditionally
					// stomped that in-progress paint with the plain theme
					// background on every Enter, native-observed as the
					// object's own opening pose going stale/blank before the
					// content reveal could ever be seen. Only the bookkeeping
					// clearBoxArt() also does (boxArtWidth/Height back to 0)
					// still applies; the object's own transition-in composite
					// (`full` in navObjectTick(), gated on !lastPaintValid)
					// already redraws the whole arena from scratch whenever
					// it becomes visible after anything else owned the stage.
					if (ms().showBoxArt) {
						extern uint boxArtWidth, boxArtHeight;
						boxArtWidth = boxArtHeight = 0;
					}
					boxArtLoaded = false;
					shouldersRendered = false;
					currentBg = 0;
					showSTARTborder = false;
					stopSoundPlayed = false;
					clearText();
					updateText(false);
					std::string child = ms().romfolder[ms().secondaryDevice];
					while (!child.empty() && child.back() == '/') child.pop_back();
					child = child.substr(child.find_last_of('/') + 1);
					if (intoLetter >= 0) { NavGames::goLetter(intoLetter); navDeferSaveSettings(); return "null"; }
					if (entry->name != "..") NavGames::entered(ms().romfolder[ms().secondaryDevice]);
					chdir((navEntryHere(*entry) ? entry->name : entry->fullPath).c_str());
					if (entry->name == "..") navHistoryRemember(std::string(getcwd(path, PATH_MAX)), child, 0);
					ms().romfolder[ms().secondaryDevice] = std::string(getcwd(path, PATH_MAX));
					navDeferSaveSettings();
					return "null";
				} else {
#ifdef HOME_GUEST
					homePlayFromMenu(entry->name, CURPOS + PAGENUM * 40);
					continue;
#else
					if (NavUndo::here()) {   // it is put back, not started
						pressed = held = 0; gameTapped = false; gamePreviewRelease();
						navFileOpsConfirmVb = vblankCount;
						navFileOpsQueue(NavUndo::restore(*entry, navFileOpsTitle(CURPOS)), "", dirContents[scrn]);
						continue;
					}
#endif
                    bool proceedToLaunch=cartridgePlay;
                    if(!cartridgePlay && nativeLaunchView) {
                        proceedToLaunch=gameLaunchFromCarousel(prepareGameLaunch,[&](u16 *two) { return startColours(entry->name, two); }, staysOpen);
                        cartridgePlay=proceedToLaunch;
                        retainedForLaunch=false;
                        if(!proceedToLaunch) {
                            pressed=held=0;gameTapped=false;
                            scanKeys();
                            // The start's scene sent the box away. A clip comes back by itself; without one, or with previews off, the box is asked for here.
                            if(!gamePreviewSuppressCover() && !gameCaseStandsHere()) boxArtLoaded=false;
                        }
                    } else if(!cartridgePlay) proceedToLaunch=prepareGameLaunch({});

					if (proceedToLaunch) {
						navLibraryRecordLaunch(entry->name);
						source.keepForLaunch();
						if (!cartridgePlay) snd().playLaunch();
						controlTopBright = true;
						applaunch = true;
						// a game of the card: from here on it is only written down what is started, and with what
						const bool inEmulator = heldInEmulator(entry->name.c_str());
						gameWaitChosen(CURPOS, inEmulator || homebrewLoader());
						if (inEmulator || (!ms().secondaryDevice && dsiFeatures() && !isDSiWare[CURPOS] && (!isHomebrew[CURPOS] || homebrewLoader())
						 && extension(entry->name, {".nds", ".dsi", ".ids", ".srl", ".app"}))) gameWaitMelt(CURPOS);   // nothing where the start's card brings the colour

						if (ms().theme == TWLSettings::EThemeDSi) {
							applaunchprep = !cartridgePlay;
							if(!cartridgePlay) currentBg = 0;
							showSTARTborder = cartridgePlay;   // the frame fades with its tile
							if (!cartridgePlay) {
								clearText(false); // Clear title
								updateText(false);
							}

							fadeSpeed = cartridgePlay; // Short finish after the shared seating cue
						}
						if (ms().theme == TWLSettings::EThemeHBL) {
							currentBg = 0;
							snd().fadeOutStream();
						} else if (ms().theme != TWLSettings::EThemeSaturn) {
							if (!launchCardOn()) fadeType = false;		  // Fade to white
							snd().fadeOutStream();

							// Clear screen with white
							rocketVideo_playVideo = false;
							tex().unloadRotatingCubes();
						}

						if (ms().updateRecentlyPlayedList) {
							while (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL && !launchCardOn() && !screenFadedOut()) {
								swiWaitForVBlank();
							}
							if (!cartridgePlay && !inEmulator) {   // no page before a scene
								clearText();
								printLarge(false, 0, (ms().theme == TWLSettings::EThemeSaturn ? 72 : 88), STR_NOW_SAVING, Alignment::center);
								updateText(false);
								if (ms().theme == TWLSettings::EThemeHBL) {
									displayGameIcons = false;
									showProgressIcon = true;
								} else if (ms().theme != TWLSettings::EThemeSaturn) {
									fadeSpeed = true; // Fast fading
									whiteScreen = true;
									tex().clearTopScreen();
									fadeType = true; // Fade in from white
									for (int i = 0; i < 25; i++) {
										swiWaitForVBlank();
									}
									showProgressIcon = true;
								}

							}

							if (!dsiFeatures()) {
								// Free some RAM space to avoid possible memory leaks
								snd().unloadStream();
								snd().unloadSfxData();
								tex().unloadPhotoBuffer();
							}

							if (!playedNoted) notePlayed(entry->name);

							if (ms().sortMethod == TWLSettings::ESortRecent) {
								// Set cursor pos to the first slot that isn't a directory so it won't be misplaced with recent sort
								ms().saveCursorPosition[ms().secondaryDevice] = fileStartPos;
							}

							if (ms().theme == TWLSettings::EThemeHBL) {
								displayGameIcons = true;
							} else if (ms().theme != TWLSettings::EThemeSaturn && !launchCardOn()) {
								showProgressIcon = false;
								fadeType = false;	   // Fade to white
							}
						}

						// Return the chosen file.
						// V57k: the catcher goes fully off at the hand-off. It
						// has been suspended since the top of this pass, so
						// nothing can be banked here in any case - this makes
						// that explicit. No A may survive into the launch and
						// fire a second one, and none may be left waiting.
						navKeyCatcherEnd();
						return entry->name;
					}
				}
			}
#if QUICK_SWAP_MENU
			// A successful start returned the filename above. B can still cancel after the
			// checks, while the cartridge is moving. Never carry that choice into a retry.
			if (replacementNoted) homePlaceNotesEnd("");
#endif
            if(retainedForLaunch)releasePresentation();
			gameTapped = false;

#ifndef HOME_GUEST   // what its corner buttons start is the menu's
			if (ms().theme == TWLSettings::ETheme3DS) {
				int topIconXpos = 116;
				for (int i = 0; i < 3; i++) {
					topIconXpos -= 16;
				}
				int savedTopIconXpos[5] = {0};
				int topIconOp[5] = {0};
				int topIconCount = 5;
				if ((isDSiMode() && sdFound()) || bothSDandFlashcard() || (io_dldi_data->disc.features & FEATURE_SLOT_GBA)) {
					//for (int i = 0; i < 2; i++) {
						topIconXpos -= 16;
					//}
					for (int i = 0; i < 5; i++) {
						savedTopIconXpos[i] = topIconXpos;
						topIconXpos += 32;
					}

					topIconOp[0] = 0;
					topIconOp[1] = 2;
					topIconOp[2] = 3;
					topIconOp[3] = 4;
					topIconOp[4] = 5;
				} else if (ms().gbaBooter == TWLSettings::EGbaNativeGbar2) {
					// for (int i = 0; i < 2; i++) {
						topIconXpos -= 16;
					//}
					for (int i = 0; i < 5; i++) {
						savedTopIconXpos[i] = topIconXpos;
						topIconXpos += 32;
					}

					topIconOp[0] = 1;
					topIconOp[1] = 2;
					topIconOp[2] = 3;
					topIconOp[3] = 4;
					topIconOp[4] = 5;
				} else {
					topIconCount = 4;
					for (int i = 0; i < 4; i++) {
						savedTopIconXpos[i] = topIconXpos;
						topIconXpos += 32;
					}

					topIconOp[0] = 2;
					topIconOp[1] = 3;
					topIconOp[2] = 4;
					topIconOp[3] = 5;
				}

				// Launch TWLMenu++ Settings by touching corner button
				if ((pressed & KEY_TOUCH) && touch.py >= 0 && touch.py <= 26 && touch.px >= 0 && touch.px <= 44) {
					if (ms().kioskMode) {
						snd().playWrong();
					} else {
						launchSettings();
					}
				} else

				// Exit to system menu by touching corner button
				if ((pressed & KEY_TOUCH) && touch.py >= 0 && touch.py <= 26 && touch.px >= 212 && touch.px <= 255 && !sys().isRegularDS()) {
					exitToSystemMenu();
				} else

				for (int i = 0; i < topIconCount; i++) {
					if ((pressed & KEY_TOUCH) && touch.py >= 0 && touch.py <= 26 && touch.px >= savedTopIconXpos[i] && touch.px < savedTopIconXpos[i] + 24) {
						switch (topIconOp[i]) {
							case 0: { // Switch devices or launch Slot-1 by touching button
								if (ms().secondaryDevice || slot1Answers()) {
									switchDevice();
									return "null";
								} else {
									snd().playWrong();
								}
							} break;
							case 1: // Launch GBA
								launchGba();
								break;
							case 2: // Launch Pictochat
								launchPictochat(dirContents[scrn]);
								break;
							case 3: // Launch DS Download Play
								launchDownloadPlay(dirContents[scrn]);
								break;
							case 4: // Launch Internet Browser
								launchInternetBrowser(dirContents[scrn]);
								break;
							case 5: // Open the manual
								launchManual();
								break;
							default:
								snd().playWrong();
								break;
						}
						break;
					}
				}
			}
#endif

			// page switch
			// V57k: a page flip replaces the whole row, so it announces itself
			// like the folder commits do. The rebuild happens at the top of the
			// outer loop, after the break.
			if (pressed & KEY_L) {
				navKeyCatcherViewChanging(navKeyCatcherKeys());
				if (previousPage(scrn, dirContents)) {
					break;
				}
			} else if (pressed & KEY_R) {
				navKeyCatcherViewChanging(navKeyCatcherKeys());
				if (nextPage(scrn, dirContents)) {
					break;
				}
			}

			if ((pressed & KEY_B) && navFoldersShown() && !navLibraryRecent()) {
				// Go up a directory
				// Capture the outgoing owner before commit/fade can advance it.
				const bool returningObject = navObjectOnStage();
				navSpanBegin(NavSpanFolderEnter);
				navTwoPhaseBegin();   // the press the two-phase report measures from
				navFastFade = navEnabled() && ms().theme == TWLSettings::EThemeDSi;
				const bool stays = navLibraryEnabled() && navBackTile(CURPOS) && !navObjectFolderPops();   // an empty folder: see A on the Back tile above
				gameCaseLeave(); navKeyCatcherViewChanging(navKeyCatcherKeys()); folderLeft = true; navTransitionBegin(false, -1);   // the row moves first
				if (!stays) navFolderBringRow(dirContents[scrn]);
				if (!stays) navObjectCommit(NavObjectReturn, 0); // parent: a stage direction, not an item
				// A folder or plaque on stage crouches before it hops away (the hop
				// plays once the parent's selection is known). The crouch is drawn
				// here, every frame, before the listing starts: during the listing
				// the object is drawn one frame in four at best, which turned the
				// first crouch into a snap (owner, 2026-09-22). About 117 ms, and
				// only when something is actually crouching.
				for (int i = 0; !stays && i < 12 && navObjectCrouching(); ++i) bgOperations(true);
				// V57k: was navBackLatchArm(); same coverage for B, plus A.
				navRingAbandon();
				snd().playBack();
				if (!navObjectFolderPops()) navThingsFolderShuts();
				if (!navTransitionHolding() && ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
					navSpanBegin(NavSpanFadeOut);
					fadeType = false; // Fade to white
					for (int i = 0; i < 6; i++) {
						bgOperations(true);
					}
					navSpanEnd(NavSpanFadeOut);
				}
				PAGENUM = 0;
				CURPOS = 0;
				titleboxXdest[ms().secondaryDevice] = 0;
				titlewindowXdest[ms().secondaryDevice] = 0;
				titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice];
				titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice];
				if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) whiteScreen = true;
				if (ms().showBoxArt) {
					if (returningObject || gameCaseOnStage()) {   // a box too: it shrinks away by itself
						// As on A/Back above, preserve the object's live return
						// paint. clearBoxArt() would restore the photo over it.
						extern uint boxArtWidth, boxArtHeight;
						boxArtWidth = boxArtHeight = 0;
					} else {
						clearBoxArt(); // Non-object covers still need their clear.
					}
				}
				boxArtLoaded = false;
				bannerTextShown = false;
				rocketVideo_playVideo = true;
				shouldersRendered = false;
				currentBg = 0;
				showSTARTborder = false;
				stopSoundPlayed = false;
				clearText();
				updateText(false);
				std::string child = ms().romfolder[ms().secondaryDevice];
				while (!child.empty() && child.back() == '/') child.pop_back();
				child = child.substr(child.find_last_of('/') + 1);
				if (NavGames::at() == NavGames::At::Letter) { child = NavGames::key(); NavGames::goLetter(-1); }
				else if (const std::string here = ms().romfolder[ms().secondaryDevice]; NavGames::on() && NavGames::folderEndsInRow(here) && chdir(NavGames::home().c_str()) == 0) {
					if (const std::string in = NavGames::folderInRow(here); !in.empty()) {
						// Use the spelling from the row. A saved path can differ in case on FAT.
						if (here != in && !strcasecmp(here.c_str(), in.c_str())) {
							// History keys retain their original spelling. Keep this visit's tile on re-entry.
							const std::string last = navHistoryKept(here);
							if (!last.empty()) navHistoryRemember(in, last, navHistoryIndex(here, 0));
						}
						child.assign(in, in.rfind('/') + 1);
						if (in != NavGames::home() + (NavGames::home().back() == '/' ? "" : "/") + child) child = in;
					}
				}
				else chdir("..");
				if (NavUndo::here() && child == NavFileOps::DeletedFolder) child = ms().romfolder[ms().secondaryDevice];   // its entry too
				navHistoryRemember(NavGames::grouped() ? NavGames::key() : std::string(getcwd(path, PATH_MAX)), child, NavUndo::here() ? 9999 : 0);   // empty, it is gone: then the last one

				ms().romfolder[ms().secondaryDevice] = std::string(getcwd(path, PATH_MAX));
				navDeferSaveSettings();
				return "null";
			}

			// X that nothing below will answer says so (lane L: never a dead
			// button): nothing under the cursor, the kiosk setting, hiding and
			// deleting turned off, the Back tile. And only the owner's own X opens
			// a prompt, never a hook's. Where Home may not write, every other X is answered above.
			const unsigned ownX = HG_WRITE_VALUE(pressed & ~navHookOtherKeys() & KEY_X, navLibraryRecent() ? pressed & KEY_X : 0u);
			if (ownX && !carryHidePrompt) {
				const int at = CURPOS + PAGENUM * 40;
				NavRefusal::Line line = NavRefusal::None;
				if (at >= (int)dirContents[scrn].size()) line = NavRefusal::Nothing;
				else if (ms().kioskMode) line = NavRefusal::Kiosk;
				else if (navLibraryRecent() || carryByX) {}   // "Remove from Recent?" below; the lift above
				else if (ms().preventDeletion) line = NavRefusal::HideOff;
				else if (dirContents[scrn].at(at).name == "..") line = NavRefusal::Back;
				if (line != NavRefusal::None) {
					navRefuse(line);
					pressed &= ~KEY_X; held &= ~KEY_X;
				}
			}

            if (ownX && (pressed & KEY_X) && navLibraryRecent() && !ms().kioskMode
                && bannerTextShown && showSTARTborder) {
                const auto &entry = dirContents[scrn].at(CURPOS + PAGENUM * 40);
                if (navLibraryRemoveRecent(entry.fullPath)) {
                    // As a game that is deleted: its tile goes and the others close up. Browse's location is untouched.
                    gamePreviewRelease(); gameSfxRelease();
                    const int at = CURPOS + PAGENUM * 40;
                    auto left = dirContents[scrn];
                    left.erase(left.begin() + at);
                    navRowInPlace(scrn, dirContents, left, std::min(at, std::max(0, int(left.size()) - 1)));
                    navFxPublished(true);
                    sfxLastSel = -1; sfxRestFrames = 0; sfxRestVb = vblankCount; sfxPreviewStarted = sfxClipStarted = false;
                    dsiBinariesChecked = apChecked = checkedDSiWareCompatibleB4DS = false; infoCheckTimer = 0;   // of the game that went
                    pressed = held = 0;
#ifdef HOME_GUEST
                    homeSelection(dirContents[scrn], CURPOS + PAGENUM * 40);
#endif
                    continue;
                }
                bannerTextShown = false;
                continue;
            }

			// (un)Hide file/folder. In the library's Browse view X lifts the entry
			// instead, and this prompt is reached from the carry with Y once the
			// entry is back in its place (carryHidePrompt). Everywhere else - other
			// themes, dirInfo folders - X opens it as it always did.
			if (HG_WRITE_VALUE(true, false) && (((ownX & pressed) && !carryByX) || carryHidePrompt || folderWants) && !navLibraryRecent() && !ms().kioskMode && !ms().preventDeletion
			&& (carryHidePrompt || folderWants || (bannerTextShown && showSTARTborder))
			&& CURPOS + PAGENUM * 40 < (int)dirContents[scrn].size()
			&& dirContents[scrn].at(CURPOS + PAGENUM * 40).name != "..") {
				// The ensure above cannot leave this false. If it ever did,
				// refuse rather than act on another entry's flags.
				if (!navSlotIsReady(CURPOS)) { navLogNote("nav: activate refused, slot not ready"); snd().playWrong(); continue; }
				DirEntry *entry = &dirContents[scrn].at((PAGENUM * 40) + (CURPOS));
				// Outside the library view (another skin, or one screen only) X used to
				// open the stock prompt, where one press of A removed the game file at
				// once and outside the journal. A game now takes the same two screens
				// and the same journal as in the library, on every skin whose prompts
				// are sheets; on the two that fade to a page of their own the stock
				// prompt stays and offers Hide only (below). Folders and the menu's own
				// entries keep the stock prompt, which never offered to delete them.
				const bool sheetSkin = ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL;
				if (navLibraryEnabled() || (sheetSkin && !entry->isDirectory && !isTwlm[CURPOS])) {
					// Y after a carry: the item is already back in its source row.
					// Plan the delete before showing the choice, including a complete
					// contents check. Non-empty folders offer moving, never removal.
					if (!getcwd(path, PATH_MAX)) continue;
					const std::string folder = path, name = entry->name;
					if (NavUndo::here() && !entry->isDirectory) {   // "Delete forever?"
						gamePreviewRelease();
						const std::string title = navFileOpsTitle(CURPOS).empty() ? NavGameTitle::stem(name) : navFileOpsTitle(CURPOS);
						const bool yes = NavUndo::removes(title);
						navFileOpsConfirmVb = vblankCount;
						bannerTextShown = false;   // its own title comes back with the row
						if (yes && !navFileOpsQueue(NavFileMenu::Planner().removeForGood(folder, name, title), "", dirContents[scrn])) NavUndo::published(nullptr);
						bannerTextShown = false; pressed = held = 0;
						continue;
					}
#if defined(WIDE_TILES) && !defined(HOME_GUEST)
					if (carryHidePrompt && folderTilesFor(CURPOS)) { folderPageDue = true; continue; }
#endif
#if NAV_RENAME_PROTOTYPE && !defined(HOME_GUEST)
					if (carryHidePrompt && entry->isDirectory) {
						const int choice = navRenameFolderMenu(name, true);
						if (choice == 0) continue;
						if (choice == 1) {
							if (navOpenStands(NavFileOps::join(folder, name))) { pressed = held = 0; continue; }
							gamePreviewRelease();
							const auto rename = navRenameFolder(folder, name);
							if (!rename.refusal) {
								navFileOpsConfirmVb = vblankCount;
								navFileOpsQueue(rename, rename.plan.insideOrder.front(), dirContents[scrn]);
							}
							pressed = held = 0;
							continue;
						}
					}
#endif
					NavFileMenu::Planner planner;
					bool forGood = false;   // it has to be asked: "Deleted" has no room
					auto out = entry->isDirectory ? planner.deleteFolder(folder, name) : NavUndo::remove(folder, name, navFileOpsTitle(CURPOS), forGood);
					const bool nonempty = out.refusal.why == NavFileOps::Why::NotEmpty;
					if (out.refusal && !nonempty) { navFileOpsQuestion(out.refusal); continue; }
					NavFileOps::Info info;
					const std::string full = NavFileOps::join(folder, name);
					if (!navFileOpsIo().info(full, info) || !info.exists) continue;
					const bool wasHidden = info.hidden || (!name.empty() && name[0] == '.');
					const auto label = entry->isDirectory ? NavFileDisplay::Label{name,{}}
					    : NavFileMenu::gameName(folder, name, out.plan.title);
					const std::string question = replaceAll(STR_FO_DELETE_FOLDER, "%s", label.title);
					// A game: Hide first, Delete behind a second screen and a held A. Not
					// offered where the build leaves it out, or in a folder whose list of
					// games is fixed (its list would keep naming the file). A folder keeps
					// its plain choice: an empty one has nothing to lose, a full one is
					// never removed.
					int choice = folderWants ? folderWants : -1;      // the folder's own page has answered already
#ifdef WIDE_TILES
					if (choice < 0) {
						std::function<std::unique_ptr<TileSheet>()> asks;      // a game goes to "Deleted" and can come back: nothing to ask, unless it has no room there
						if (nonempty) asks = [&] { return pageWhy(out.refusal); };
						else if (entry->isDirectory) asks = [&] { return pageSay(Say::FolderEmpty, label.title); };
						else if (forGood) asks = [&] { return pageSay(Say::Delete, label.title); };
						choice = pageShow(pageRemove(label.title, label.detail, wasHidden ? STR_FO_SHOW : STR_FO_HIDE, entry->isDirectory || (NAV_DELETE && !dirInfoIniFound), std::move(asks)), CURPOS, false, rowAboveInHand);
						if (choice > 0) navFileOpsConfirmVb = vblankCount;
					}
#endif
					if (choice < 0) choice = !entry->isDirectory
					    ? navHideDeletePrompt(label.title, label.detail, wasHidden ? STR_FO_SHOW : STR_FO_HIDE, NAV_DELETE && !dirInfoIniFound, forGood)
					    : navFileOpsQuestion(nonempty ? navFileOpsSay(out.refusal) : question,
					        nonempty ? STR_FO_MOVE_ALL : STR_FO_DELETE, wasHidden ? STR_FO_SHOW : STR_FO_HIDE, label.detail);
					if (choice && navOpenStands(full)) { pressed = held = 0; continue; }
					if (choice == 1) {
						if (nonempty) {
							std::vector<std::string> insideOrder;
							navOrderStore.get(full, insideOrder);
							out = planner.moveAllOut(folder, name, insideOrder);
						}
						navFileOpsQueue(out, "", dirContents[scrn]);
					} else if (choice == 2 && wasHidden && name[0] == '.') {
						// Hidden by the dot its name begins with: a rename, and its save goes by the same name.
						const auto shown = navShowDotName(folder, name);
						navFileOpsQueue(shown, shown.refusal ? std::string() : shown.plan.insideOrder.front(), dirContents[scrn]);
					} else if (choice == 2) {
						navFileOpsRows.clear(); navFileOpsRows.keep(folder, NavGames::at() == NavGames::At::Row ? navGamesOwn(dirContents[scrn]) : dirContents[scrn]);
						navFileOpsRowsOk = true; navFileOpsSucceeded = false;
						navFileOpsHiddenPath = full;
						navFileOpsHiddenValue = !wasHidden; navFileOpsHiddenFolder = entry->isDirectory;
						navFileOpsPrepared = false;
						gamePreviewRelease();
					}
					pressed = held = 0;
					continue;
				}
				// No delete from here any more (see above): the prompt never has
				// FCanDelete, so its A does nothing and its hint does not name it.
				constexpr bool stockDelete = false;
				NavDialogInput promptInput(NavArb::CtxPrompt,
				    stockDelete && !isTwlm[CURPOS] && !isDirectory[CURPOS] && !ms().preventDeletion ? NavArb::FCanDelete : 0);
				navInputEnable(false);
				bool unHide = (FAT_getAttr(entry->name.c_str()) & ATTR_HIDDEN || (strncmp(entry->name.c_str(), ".", 1) == 0 && entry->name != ".."));
				if (ms().theme == TWLSettings::EThemeSaturn) {
					snd().playStartup();
					fadeType = false;	   // Fade to black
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
				if (ms().theme == TWLSettings::EThemeSaturn) {
					while (!screenFadedIn()) { bgOperations(true); }
					dbox_showIcon = true;
				} else {
					/* Entrance is awaited by the first complete text publication. */
				}
				snprintf(fileCounter, sizeof(fileCounter), "%i/%i", (CURPOS + 1) + PAGENUM * 40,
					 file_count);
				titleUpdate(dirContents[scrn].at(CURPOS + PAGENUM * 40).isDirectory,
						dirContents[scrn].at(CURPOS + PAGENUM * 40).name, CURPOS);
				dirContName = dirContents[scrn].at(CURPOS + PAGENUM * 40).name;
				// Sliding sheets defer to the shared font-measured fit.
				if ((ms().theme == TWLSettings::EThemeSaturn || ms().theme == TWLSettings::EThemeHBL)
					&& strlen(dirContName.c_str()) > 38) {
					// Truncate to 35, 35 + 3 = 38 (because we append "...").
					dirContName.resize(35, ' ');
					size_t first = dirContName.find_first_not_of(' ');
					size_t last = dirContName.find_last_not_of(' ');
					dirContName = dirContName.substr(first, (last - first + 1));
					dirContName.append("...");
				}
				const int edge = sheetSkin ? 24 : 16;   // the 3DS box begins at 16
				if (!sheetSkin || !entry->isDirectory) printSmall(false, edge, 66, dirContName, Alignment::left, FontPalette::dialog);   // a folder's name is the title already
				printSmall(false, edge, 160, fileCounter, Alignment::left, FontPalette::dialog);
				if (isTwlm[CURPOS]) {
					if (unHide)
						printSmall(false, 0, 112, STR_ARE_YOU_SURE_UNHIDE_TITLE, Alignment::center, FontPalette::dialog);
					else
						printSmall(false, 0, 112, STR_ARE_YOU_SURE_HIDE_TITLE, Alignment::center, FontPalette::dialog);
				} else if (isDirectory[CURPOS]) {
					if (unHide)
						printSmall(false, 0, 112, STR_ARE_YOU_SURE_UNHIDE, Alignment::center, FontPalette::dialog);
					else
						printSmall(false, 0, 112, STR_ARE_YOU_SURE_HIDE, Alignment::center, FontPalette::dialog);
				} else {
					if (unHide)
						printSmall(false, 0, 112, stockDelete ? STR_ARE_YOU_SURE_DELETE_UNHIDE : STR_ARE_YOU_SURE_UNHIDE_TITLE, Alignment::center, FontPalette::dialog);
					else
						printSmall(false, 0, 112, stockDelete ? STR_ARE_YOU_SURE_DELETE_HIDE : STR_ARE_YOU_SURE_HIDE_TITLE, Alignment::center, FontPalette::dialog);
				}
				updateText(false);
				bool cancelled = false;
				for (int i = 0; i < 90; i++) {
					bgOperations(true);
					// B is live through the intro; nothing else is until the answers are up.
					if (promptInput.take() == NavArb::ActPromptCancel) { snd().playBack(); cancelled = true; break; }
				}
				if (!cancelled) {
					if (!stockDelete || isTwlm[CURPOS] || isDirectory[CURPOS]) {
						printSmall(false, 256 - edge, 160, (unHide ? STR_Y_UNHIDE : STR_Y_HIDE) + "  " + STR_B_NO, Alignment::right, FontPalette::dialog);
					} else {
						printSmall(false, 256 - edge, 160, (unHide ? STR_Y_UNHIDE : STR_Y_HIDE) + "  " + STR_A_DEL + "  " + STR_B_NO, Alignment::right, FontPalette::dialog);
					}
					updateText(false);
				}
				promptInput.shown();
				unsigned promptAction = 0;
				while (!cancelled) {
					do {
						promptAction = promptInput.take();
						bgOperations(true);
					} while (!promptAction);

					if (stockDelete && (promptAction == NavArb::ActDeleteGame) && !isTwlm[CURPOS] && !isDirectory[CURPOS]) {
						snd().playLaunch();
						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							fadeType = false; // Fade to white
							for (int i = 0; i < 30; i++) {
								bgOperations(true);
							}
							whiteScreen = true;
						}
						remove(dirContents[scrn]
							   .at(CURPOS + PAGENUM * 40)
							   .name.c_str()); // Remove game/folder
						if (ms().showBoxArt)
							clearBoxArt(); // Clear box art
						boxArtLoaded = false;
						bannerTextShown = false;
						rocketVideo_playVideo = true;
						shouldersRendered = false;
						currentBg = 0;
						showSTARTborder = false;
						stopSoundPlayed = false;
						clearText();
						updateText(false);
						showdialogbox = false;
						dbox_showIcon = false;
						ms().saveSettings();
						settingsChanged = false;
						return "null";
					}

					if (promptAction == NavArb::ActPromptCancel) {
						snd().playBack();
						break;
					}

					if (promptAction == NavArb::ActHideToggle) {
						snd().playLaunch();
						if (ms().theme != TWLSettings::EThemeSaturn && ms().theme != TWLSettings::EThemeHBL) {
							fadeType = false; // Fade to white
							for (int i = 0; i < 30; i++) {
								bgOperations(true);
							}
							whiteScreen = true;
						}

						// Remove leading . if it exists
						if ((strncmp(entry->name.c_str(), ".", 1) == 0 && entry->name != "..")) {
							const std::string here = getcwd(path, PATH_MAX) ? path : "";
							navFlushSaveSettings();
							if (navFileOpsBegin(navShowDotName(here, entry->name)))
								while (navFileOpsSession().busy()) navFileOpsService(true);
							navFileOpsFollowSettings();
							navLibraryReload();
						} else { // Otherwise toggle the hidden attribute bit
							sys().onTheCardToo(entry->name.c_str(), FAT_setAttr(entry->name.c_str(), FAT_getAttr(entry->name.c_str()) ^ ATTR_HIDDEN));
						}

						// A hidden game leaves the Recent list (owner decision row 104), and
						// an unhide brings it back on the next snapshot. The entry's history
						// stays stored - a hide is a view concern, not a deletion - so only
						// the Recent snapshot is invalidated; the row asks the card again
						// (at most 20 entries) the next time Recent is shown. Files only:
						// a folder's own hide bit never changes whether the games inside it
						// are hidden.
						if (!isDirectory[CURPOS]) {
							std::string navHiddenPath = entry->fullPath;
							if (navHiddenPath.empty()) {
								if (getcwd(path, PATH_MAX)) {   // (the file's own: 1 KB here would lie under everything this function calls)
									navHiddenPath = path;
									if (navHiddenPath.back() != '/') navHiddenPath += '/';
									navHiddenPath += entry->name;
								}
							}
							navLibraryOnHide(navHiddenPath);
						}

						if (ms().showBoxArt)
							clearBoxArt(); // Clear box art
						boxArtLoaded = false;
						bannerTextShown = false;
						shouldersRendered = false;
						currentBg = 0;
						showSTARTborder = false;
						stopSoundPlayed = false;
						clearText();
						updateText(false);
						showdialogbox = false;
						dbox_showIcon = false;
						ms().saveSettings();
						settingsChanged = false;
						return "null";
					}
				}
				showdialogbox = false;
				if (ms().theme == TWLSettings::EThemeHBL) {
					dbox_showIcon = false;
				}
				if (ms().theme == TWLSettings::EThemeSaturn) {
					fadeType = false;	   // Fade to black
					for (int i = 0; i < 25; i++) {
						bgOperations(true);
					}
					clearText();
					updateText(false);
					currentBg = 0;
					displayGameIcons = true;
					fadeType = true;
					if (ms().theme == TWLSettings::EThemeSaturn) snd().playStartup();
				} else {
					clearText();
					updateText(false);
					for (int i = 0; i < 15; i++) { bgOperations(true); }
				}
				dbox_showIcon = false;
				bannerTextShown = false;
			}

			if ((pressed & KEY_Y) && !ms().kioskMode && isValid[CURPOS] && !isTwlm[CURPOS] && !isDirectory[CURPOS] && bannerTextShown && showSTARTborder && HG_GUEST_VALUE(true, homeMenuStayed() || bnrRomType[CURPOS] == 0)) {
				perGameSettings(dirContents[scrn].at(CURPOS + PAGENUM * 40).name, &hasDsiBinaries, &dsiBinariesChecked);
				bannerTextShown = false;
			}

		}
	}
}

#ifndef HOME_GUEST
#include "../../../universal/home_guest/include/homeGuestAbi.h"
#include "graphics/draw2d.h"
#include <fcntl.h>
#include <malloc.h>
#include <memory>
// HOME'S PAGE, AHEAD (homeGuestAbi.h section 6f, "the first visit"). A program that owns all of the console's memory gets Home from the card
// at every visit, and that takes its second. So a picture of the page Home will open with goes along with the program: the loader shows it at
// the first tap, and Home takes its place behind it. The menu makes it with the code Home has, while both screens show nothing but the
// colour of the next scene (homePaper.c): that row as the live one, the started game chosen, Home's words, nothing that moves.
// Home adds up its own page all the same, and keeps that one if this was another.
volatile bool homePageStill = false;
static struct { bool made = false, recent, white, icons, border, leaving, left, right; int cursor, page, ground; } pageAhead;

// The page's place in the loader's file, which the loader makes at the first start there is. below 0: there is none.
static int pageAheadFile(u32 sector) {
	const int f = open("sd:" HGA_PAGE_FILE, O_RDWR);
	struct stat st;
	if (f >= 0 && (fstat(f, &st) != 0 || st.st_size < off_t(HGA_PAGE_FILE_HEAD + 1) * 512 || lseek(f, sector * 512, SEEK_SET) != off_t(sector * 512))) { close(f); return -1; }
	return f;
}
// This start has no page. One that is still there belongs to a start that came to nothing.
static void pageAheadNone() {
	const int f = pageAheadFile(HGA_PAGE_FILE_HEAD);
	if (f < 0) return;
	HomeGuestPageHead head;
	if (read(f, &head, sizeof(head)) == ssize_t(sizeof(head)) && head.magic == HGA_PAGE_MAGIC && lseek(f, HGA_PAGE_FILE_HEAD * 512, SEEK_SET) >= 0) {
		memset(&head, 0, sizeof(head));
		write(f, &head, sizeof(head));
	}
	close(f);
}
static bool pageAheadKeep(const char *program) {
	static_assert(HGA_PAGE_FILE_HEAD == HGA_PAGE_FILE_ROWS + HGA_PAGE_ROWS && HGA_PAGE_ROW_BYTES == 512);
	constexpr size_t Rows = HGA_PAGE_ROWS * HGA_PAGE_ROW_BYTES;
	const std::unique_ptr<u8, void (*)(void *)> all(static_cast<u8 *>(memalign(32, Rows + sizeof(HomeGuestPageHead))), free);
	if (!all) return false;
	HomeGuestPageHead head = {};
	{
		FILE *const its = fopen(program, "rb");
		u32 words[27];
		const bool read = its && fread(words, 1, sizeof(words), its) == sizeof(words);
		if (its) fclose(its);
		if (!read) return false;
		head.program[0] = words[0x0C / 4];
		head.program[1] = words[0x68 / 4];
	}
	int begun = 0;
	for (int tries = 0; tries < 30 && !begun; ++tries) begun = d2PageBegin();
	if (begun > 0) for (int row = 0; row < int(HGA_PAGE_ROWS); row += D2PageRows)
		tonccpy(all.get() + row * HGA_PAGE_ROW_BYTES, d2PageDots(row, head.sum), D2PageRows * HGA_PAGE_ROW_BYTES);
	d2PageEnd();
	if (begun <= 0) return false;
	head.sum = hgaPageNumber(head.sum, navLibraryRecent() ? HGA_PAGE_BACK : 0);
	head.magic = HGA_PAGE_MAGIC;
	head.plain = 0x8000u | d2BaseLeading();
	memcpy(all.get() + Rows, &head, sizeof(head));
	const int f = pageAheadFile(HGA_PAGE_FILE_ROWS);
	if (f < 0) return false;
	const bool written = write(f, all.get(), Rows + sizeof(head)) == ssize_t(Rows + sizeof(head));   // whole sectors in one go, straight from memory
	return close(f) == 0 && written;
}

// program: the file the loader is given. Afterwards the live row is Home's, and CURPOS is the started game's place in it.
// bare: a start without the menu around it (one game after the other), which has neither row nor theme.
// NOT YET: 12 to 15 refreshes at every such start, for the first tap only; no start gets longer. It comes back when it costs none (a picture that
// still fits kept, the rest drawn while the row rests). Until then the first tap shows the theme's plain colour (HOME_PLAIN_KEY) till Home stands.
#ifndef HOME_PAGE_AHEAD
#define HOME_PAGE_AHEAD 0
#endif
void homePageAhead(const std::vector<std::string_view> &extensionList, const char *program, bool bare) {
	if (!HOME_PAGE_AHEAD) return;
	extern int titleboxYmovepos, titleboxYposDropDown[5];
	extern volatile bool navRowRedraw;
	pageAhead.made = false;
	const std::string path = navLibraryLaunched();
	if (bare || path.compare(0, 4, "sd:/") != 0 || ms().theme != TWLSettings::EThemeDSi || ms().macroMode || !navLibraryEnabled() || !homePaperOn()
	 || access("sd:/_nds/nds-bootstrap/home/guest.hgi", F_OK) != 0) { pageAheadNone(); return; }
	const u32 start = navTicks();
	if (showdialogbox || dboxInFrame) {   // a page still lies over the row: gone with the next picture, for nobody sees it go
		extern float dbox_Ypos;
		showdialogbox = false;
		dbox_Ypos = 192;
	}
	gameOverviewLeft();                   // (and Details has the theme's colours)
	pageAhead = {true, navLibraryRecent(), whiteScreen, displayGameIcons, showSTARTborder, applaunchprep, showLshoulder, showRshoulder, CURPOS, PAGENUM, currentBg};
	homePageStill = true;
	if (!pageAhead.recent) navBrowseOnlyGames = navPlaceKind() == NavPlace::Kind::Top && !navRowFolders;   // what lies below Recent: the row this start came out of
	const bool recent = navLibraryHomeRecent(path);
	navLibraryViewOnly(recent);
	SwitchState scrn(1);
	vector<vector<DirEntry>> rows(scrn.SIZE);
	NavPageEntriesEnd entriesEnd;
	getDirectoryContents(rows[scrn], extensionList);
	int at = -1;
	for (size_t i = 0; at < 0 && i < rows[scrn].size(); ++i) {
		const DirEntry &e = rows[scrn][i];
		if (!e.isDirectory && (recent ? e.fullPath == path : e.name == path.substr(path.rfind('/') + 1))) at = i;
	}
	bool kept = false;
	if (at >= 0) {
		PAGENUM = at / 40; CURPOS = at % 40;
		showLshoulder = PAGENUM != 0;   // a row sorted by the last start has just been sorted anew
		showRshoulder = PAGENUM < (file_count - 1) / 40;
		recalculateBoxesCount();
		titleboxXpos[ms().secondaryDevice] = titleboxXdest[ms().secondaryDevice] = CURPOS * titleboxXspacing;
		titlewindowXpos[ms().secondaryDevice] = titlewindowXdest[ms().secondaryDevice] = CURPOS * 5;
		navRelistFolder(rows[scrn], recent);
		getFileInfo(scrn, rows, true);
		reloadIconPalettes();
		navEnsureSlot(rows[scrn], CURPOS);
		for (int i = 0; i < 40; ++i) restartBannerSequence(i);
		whiteScreen = applaunchprep = showProgressIcon = showProgressBar = false;
		titleboxYmovepos = 0;
		for (int &fall : titleboxYposDropDown) fall = 0;
		currentBg = 1;
		displayGameIcons = showSTARTborder = true;
		clearText(false);
		titleUpdate(false, rows[scrn][at].name, CURPOS);
		updateText(false);
		navArbiterOwn(recent ? NavArb::CtxRecent : NavArb::CtxBrowse);
		navArbiterConditions(navArbiterBrowseConditions());
		int pictures = 0;
		do {
			navBottomBgService();
			navFooterService(true);
			navRowRedraw = true;
			swiWaitForVBlank();
		} while ((tex().bgMainCommitQueued() || !navFooterCommitted()) && ++pictures < 20);
		swiWaitForVBlank();   // the scene drawn at the last blank
		kept = pictures < 20 && pageAheadKeep(program);
	} else {   // the row was not touched
		pageAhead.made = false;
		navLibraryViewOnly(pageAhead.recent);
	}
	homePageStill = false;
	if (!kept) pageAheadNone();
	char note[96];
	snprintf(note, sizeof(note), "nav: Home's page ahead kept=%d row=%d at=%d time=%luus", kept, recent, at, (unsigned long)navTicksToUs(navTicks() - start));
	navLogNote(note);
}

// The program did not start: no page of it, and the row as it was.
void homePageAheadBack() {
	if (!pageAhead.made) return;
	pageAhead.made = false;
	pageAheadNone();
	navLibraryViewOnly(pageAhead.recent);
	CURPOS = pageAhead.cursor; PAGENUM = pageAhead.page; currentBg = pageAhead.ground;
	whiteScreen = pageAhead.white; displayGameIcons = pageAhead.icons; showSTARTborder = pageAhead.border; applaunchprep = pageAhead.leaving;
	showLshoulder = pageAhead.left; showRshoulder = pageAhead.right;
	navFooterAway();   // its words were Home's, and a start has none of its own
}
#endif
