// The menu as Home (Stages 2 and 3 of STUDY-A-MENU-AS-HOME.md): what main()
// runs when this menu is built as the Home guest (make guest) and entered by
// the Home supervisor while a DS game is paused.
//
// It is the menu's own start-up, on the guest platform:
//   - its files through the SD service (the menu's disc interface, my_sd.c,
//     calls hgSd.c in a guest) and its NitroFS from its own .nds;
//   - its settings, theme, fonts and language, loaded by the menu's own code;
//   - its screens drawn by the menu's own code into the guest's RAM display
//     hardware (common/homeGuestVideo.h), composed and presented on both
//     screens by the Home display backend (hgVideo.c: present() and, with ABI
//     2.3, present2(), DECISIONS row 177);
//   - the clock, the battery and the volume, which only the ARM7 can read,
//     from the Home service's status line (ABI 2.2 section 3b): time() and
//     the menu's own status handler, as its ARM7 feeds them outside Home.
// Then (Stage 3) the menu's own browse loop, as main.cpp runs it: graphicsInit()
// and iconManagerInit(), then browseForFile() in the folder the paused game was
// launched from - the carousel, folders, a game's Details, its manual and its
// case, with the menu's own input, drawing and animations. Its VBlank handler
// runs from hgVBlankHook (the runtime's VBlank interrupt keeps counting and
// stays first), and the presenter thread (hgVideo.c) shows every frame it makes
// on both screens, whatever the main loop is doing.
//
// B at Home's top level (the view Home opened on, nothing open, nothing
// carried) leaves Home, answered from the VBlank interrupt on the frame after
// the press (HGA_EXIT_RESUME: the supervisor gives the game back). Anywhere
// else B is the menu's own (back, close). Selecting the captured paused ROM
// also resumes through that same exit. What Home cannot do yet is refused
// quietly where the menu would start it (guest guards, each commented): a game
// launch, the SELECT menu, Settings and the other apps, a game's DS options,
// file operations; the card is read-only (navFsHooks.cpp); there is no sound
// through the paused mixer. The independent DSP is optional.
#if defined(HOME_GUEST) && !defined(HOME_GUEST_HELLO)
#include "../quickSwapPage.h"
#include "common/homePageSettings.h"
#include "navThings.h"
#include "navAdpcm.h"
#include "navStepLoud.h"
#include "sound.h"
#include "navPowerReply.h"
#include "common/motion_model.h"
#include "graphics/topSprites.h"
#include "graphics/draw2d.h"
#include <nds.h>
#include <string>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "common/bootstrapsettings.h"
#include "common/flashcard.h"
#include "graphics/ThemeConfig.h"
#include "graphics/ThemeTextures.h"
#include "graphics/themePackIo.h"
#include "graphics/themefilenames.h"
#include "graphics/fontHandler.h"
#include "graphics/graphics.h"
#include "graphics/navFooter.h"
#include "language.h"
#include "menuOwnFiles.h"
#include "navInput.h"
#include "navHudLayer.h"
#include "common/navInputArbiter.h"
#include "common/arm7status.h"
#include "common/navInputArbiter.h"
#include "fileBrowse.h"
#include "gamePreview.h"
#include "hand.h"
#include "gameSfx.h"
#include "streamingaudio.h"
#include "graphics/iconHandler.h"
#include "common/homeNotes.h"
#include "pagePaper.h"
#include "navLibrary.h"
#include "navGames.h"
#include "navTransition.h"
#include "navFileOpsMenu.h"
#include "homeGuestRuntime.h"
#include "homeGuestInput.h"
#include "homeGuestSelection.h"
#include "menuHome.h"
#include "homePage.h"
#include "homeWayBack.h"
#include "home_switch.h"
#include "home_then.h"
#include "home_close.h"
#include "gameWait.h"
#include "homeSwitchRules.h"
#include "homeAhead.h"
#include "homeCircle.h"
#include "hgVoice7.h"
#include "homeGuest/homeStart.h"
#include "ndsheaderbanner.h"
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
#include "homeGuestAbi.h"
#include "navTrace.h"
#endif
#include "cardRun.h"
#include <cstdio>
#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <memory>
#include <vector>
#include <string_view>

// report.exitDetail: 'M' | how far the start-up got | the keys that closed Home
enum : u32 {
	MENU_HOME_TAG      = 0x4D000000u,
	MENU_HOME_FS       = 1u << 0,   // the card mounted through the SD service
	MENU_HOME_NITRO    = 1u << 1,   // its own NitroFS
	MENU_HOME_SETTINGS = 1u << 2,
	MENU_HOME_FILES    = 1u << 3,   // the menu's own files are there
	MENU_HOME_THEME    = 1u << 4,   // theme, fonts, language loaded
	MENU_HOME_TOP      = 1u << 5,   // its top screen composed
	MENU_HOME_SHOWN    = 1u << 6,   // and presented
	MENU_HOME_KEY      = 1u << 7,   // closed by B
	MENU_HOME_BROWSE   = 1u << 8,   // the browse loop ran
	MENU_HOME_LID      = 1u << 9,   // closed by the lid (hardware guest)
};

extern bool useTwlCfg;
extern "C" void volBatSdCallback(u32 status, void *userdata);   // systemdetails.cpp
void bottomBgLoad(int drawBubble, bool init);                    // graphics.cpp
void vBlankHandler();                                            // graphics.cpp
void ClearBrightness(void);                                      // graphics.cpp
extern bool whiteScreen;                                         // main.cpp
extern bool showdialogbox;                                       // graphics.cpp
extern int movingApp;                                            // fileBrowse.cpp

static u32 s_detail = MENU_HOME_TAG;
static u32 s_statusSeq = ~0u;

// Where the start-up's time and memory go (a reading aid for the rig: the
// frame count, the SD sectors read and the heap in use at each step, in the
// guest's memory, which a savestate taken in Home shows; tools read it by this
// symbol).
enum { MARK_ENTRY, MARK_FS, MARK_SETTINGS, MARK_FILES, MARK_VIDEO, MARK_FONTS, MARK_THEME, MARK_TOP, MARK_SHOWN,
       MARK_BROWSE, MARK_ROW, MARK_READY, MARK_COUNT };
extern "C" {
extern volatile u32 __hg_vblank_count;
extern u32 __hg_sd_sectors, __hg_sd_requests, __hg_sd_lines;
volatile u32 hgMenuHomeMarks[MARK_COUNT][5];
}
// Profiling builds (HG_PROFILE=1): a named point in the start-up, read back by
// the lane's profile tool with the VBlank, the line and the SD sectors so far.
#ifdef HG_PROFILE
#define HG_NOTE(text) hgProfileNote((text), 0, 0)
#else
#define HG_NOTE(text) ((void)0)
#endif

#ifdef HOME_GUEST_HW
// The loader's scene goes on while Home gets ready before the game (hand.h): its last beads fly onto the picture that
// stands, a step each vertical blank, and once Home is nearly ready the iron goes over it. The tables are read once: the
// block's own memory is slow, and what is drawn for them is time that the start would be longer.
#define HAND_SCENE 1                       // 0: the picture stands still until Home is ready, as it did
static bool s_nearlyReady;
#if HAND_SCENE
static bool handThere(volatile Hand *there) { return there->magic == HAND_MAGIC && there->n <= 1012 && there->first <= there->n; }
// Home's memory is being cleared (hgStartup.c): on the block itself, no global.
extern "C" __attribute__((target("arm"), noinline)) u32 hgStandsStep()
{
	Hand *const there = (Hand *)HAND_AT;
	if (!handThere(there)) return 0;
	there->go = 0;
	handStep((vu16 *)0x06820000, there, HAND_UNDER);
	return handWord(there);
}
#endif
__attribute__((target("arm"), noinline)) static void handScene()
{
#if HAND_SCENE
	static Hand hand;
	static u8 state;                       // 1: there is none, 2: it goes on
	volatile Hand *const there = (volatile Hand *)HAND_AT;
	if (!state) {
		state = hgScreenWords.stands && handThere(there) ? 2 : 1;
		if (state == 2) for (u32 i = 0; i < sizeof(Hand) / 4; i++) ((u32 *)&hand)[i] = ((volatile u32 *)there)[i];   // with what hgStandsStep has in the air
	}
	if (state != 2) return;
	hand.go = s_nearlyReady;
	handStep((vu16 *)0x06820000, &hand, HAND_UNDER);
	hgSdWord(handWord(&hand));             // and their sound, if the loader has one
	for (u32 i = 1; i < HAND_SAYS / 4 + 1; i++) ((volatile u32 *)there)[i] = ((u32 *)&hand)[i];
#endif
}
#endif

static void mark(int step)
{
#ifdef HOME_GUEST_HW
	if (step == MARK_BROWSE) s_nearlyReady = true;
#endif
	HgHeapStats h;
	hgHeapGetStats(&h);
	hgMenuHomeMarks[step][0] = __hg_vblank_count;
	hgMenuHomeMarks[step][1] = __hg_sd_sectors;
	hgMenuHomeMarks[step][2] = h.used;
	hgMenuHomeMarks[step][3] = __hg_sd_requests;
	hgMenuHomeMarks[step][4] = __hg_sd_lines;   // scanlines spent waiting for SD sectors
#ifdef HOME_GUEST_HW
	// The same into the visit's record (homeGuestRuntime.h): where the start-up stands, in the order it happens.
	static const u8 order[MARK_COUNT] = {HG_HW_STEP_MAIN, HG_HW_STEP_FS, HG_HW_STEP_SETTINGS, HG_HW_STEP_FILES, HG_HW_STEP_VIDEO,
		HG_HW_STEP_FONTS, HG_HW_STEP_THEME, HG_HW_STEP_TOP, HG_HW_STEP_SHOWN, HG_HW_STEP_BROWSE, HG_HW_STEP_ROW, HG_HW_STEP_READY};
	if (!hgHwVisitClosing()) hgHwStep(order[step]);
	hgHwCounter(4, __hg_sd_sectors);
	hgHwCounter(5, h.used);
	if (step == MARK_READY) hgHwCounter(6, hgHwVisitFrame());
	// What splits a console's start-up time into waiting for the card and everything else.
	hgHwCounter(8, __hg_sd_lines);
	hgHwCounter(9, __hg_sd_requests);
	// And where the prepared theme came from (ThemePackWhy, the top four bits: 8 is the loader's memory; 0, a build before
	// this one). Everything else costs the card's reads in every start, and nothing on the screen says so.
	if (step == MARK_THEME) hgHwCounter(10, (hgHwVisitFrame() & 0xFF) | (__hg_sd_lines & 0xFFFFF) << 8 | themePackLastLoad.why << 28);
	// The hidden visit plays nothing, so its two sound words say at which picture the other steps ended, a byte each: FILES,
	// VIDEO, FONTS, TOP | SHOWN, BROWSE, ROW, READY. Only a console shows where the processor's share of the time goes.
	if (hgHwPreparing()) {
		static const s8 at[MARK_COUNT] = {-1, -1, -1, 0, 1, 2, -1, 3, 4, 5, 6, 7};
		static u32 ended[2];
		if (at[step] >= 0) {
			const u32 frame = hgHwVisitFrame();
			ended[at[step] >> 2] |= (frame > 255 ? 255 : frame) << (at[step] & 3) * 8;
			hgHwCounter(7, ended[0]);
			hgHwCounter(11, ended[1]);
		}
	}
#endif
}

// The battery and volume the menu's own ARM7 reports outside Home (FIFO_USER_03,
// arm7status.h) come from the Home service's power-chip sample in a session
// (ABI 2.2 section 3b): the same word, through the menu's own handler. The
// volume button pressed at an end of the scale is counted here, from the service's
// presses and levels. The SD status stays the menu's. The backlight, whose changes
// that ARM7 tells while SELECT is held (FIFO_USER_04), comes from the sample too.
static int s_backlight = -1;               // -1: this visit has not seen it yet (it may have changed inside the game)
static HomeGuestVolume s_volume;
static volatile u32 s_backlightAt;         // set from Home's own line: the samples up to then may still have the old level
static void menuStatus(void)
{
	HomeGuestStatus st;
	if (!hgStatusRead(&st))
		return;
	if (s_volume.begun >= 2 && st.volumePresses != s_volume.seen) navConsoleButton();   // SELECT is held for it
	const u32 ends = hgaVolumeEnds(&s_volume, &st);   // at every vertical blank, new sample or not
	if (st.seq == s_statusSeq || !(st.valid & HGA_STATUS_PM))
		return;
	s_statusSeq = st.seq;
	const u32 word = (((u32)st.battery << BAT_OFF) & BAT_MASK) | (((u32)(st.volume & 31) << VOL_OFF) & VOL_MASK) |
		(((u32)sys().sdStatus() << SD_OFF) & SD_MASK) | ((ends << VOLEND_OFF) & VOLEND_MASK);
	if (s_backlight < 0) navConsoleVolumeStands(st.volume);   // this visit's first: changed inside the game or not, no news
	volBatSdCallback(word, NULL);
	if (s32(s_backlightAt - __hg_vblank_count) > 0) return;
	navConsoleBrightness(st.brightness, s_backlight >= 0 && st.brightness != s_backlight);
	s_backlight = st.brightness;
}

// The level from Home's own line (navInput.cpp): the loader's ARM7 gives it to the power chip. False: it did not, or it knows no such order.
bool homeMenuBrightness(int level, bool &knows)
{
	for (int i = 0; i < 3; ++i) {
		const u32 is = hgSdBrightness(u32(level));
		knows = is != HGA_SD_BAD_REQUEST;
		if (is == HGA_SD_OK) {
			const int irq = enterCriticalSection();
			s_backlight = level; s_backlightAt = __hg_vblank_count + 12;     // a sample comes every eight
			leaveCriticalSection(irq);
			return true;
		}
		if (is != HGA_SD_BUSY_TIMEOUT) break;
		threadWaitForVBlank();
	}
	return false;
}

// Resume inputs are sampled in VBlank even during page preparation/motion.
// A retained capture returns through the paired D1 presenter; sessions without
// that capability keep the existing dim + safe supervisor exit. B only exits
// at Home's opened view; elsewhere it remains the menu's Back action.
static volatile bool s_leaving, s_vblankArmed, s_menuVBlank, s_atOpenedView = true;
static volatile u32 s_menuBlank;           // the last vertical blank that ran the menu's handler
// The screens are the menu's in this refresh as in its blank (asked with interrupts off: leaving begins in one).
bool homeBlankStands() { return s_menuVBlank && !s_leaving && s_menuBlank == __hg_vblank_count; }
// The browser resolves identity outside the interrupt, including Recent paths.
static volatile bool s_pausedSelection;
#if QUICK_SWAP
static const u16 *s_openPicture;        // ... and of another one its last picture, if it tells which game it is
static bool s_heldSelection;            // of all games that are open: the one that runs. Home opens on it, whichever it was left on
#else
#define s_heldSelection s_pausedSelection
#endif
bool homeMenuPausedSelection() { return s_pausedSelection; }
// The held game on a visit without its picture (none could be taken: a film, or every picture block in use): its box
// stands for it, still and silent, never its preview: that would pass for the moment the game waits in.
bool homeMenuHeldBox() {
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
#if QUICK_SWAP
	if (!s_heldSelection) return s_pausedSelection && !s_openPicture;
#endif
	return s_pausedSelection && !hgHwPhotoVisit();      // (the hidden visit has none either: the box is loaded there, ready)
#else
	return false;
#endif
}
const u16 *homeMenuOpenPicture() {
#if QUICK_SWAP
	if (!s_heldSelection) return s_openPicture;
#endif
	return nullptr;
}
void homeMenuSelect(const std::string &path) {
#if QUICK_SWAP
    if (quickSwapOn()) { const int open = quickSwapOf(path); s_openPicture = quickSwapPicture(open); s_pausedSelection = open >= 0; s_heldSelection = !open; return; }   // every game that is open
#endif
    s_pausedSelection = hgaSelectedGameIsPaused(homeMenuPausedGameInfo(), path.c_str(), path.size());
#if QUICK_SWAP
    s_heldSelection = s_pausedSelection;
#endif
}
// Is this path the held game's? (The kept Home's landing looks for its tile in the row that is up.)
bool homeMenuIsPausedPath(const std::string &path) {
    return !path.empty() && hgaSelectedGameIsPaused(homeMenuPausedGameInfo(), path.c_str(), path.size());
}
static volatile bool s_resumeSelected;
static volatile bool s_tapWaits;      // s_resumeSelected is a tap on POWER that waits for the card (cardFirst)
#if QUICK_SWAP
static bool s_keptOnce;               // this Home has been put aside and called back
static volatile bool s_anew;          // it goes, and a new one is to open quick swap (menuHomeAnew)
#endif
// CLOSE, AND HOME STAYS THE MENU. The game stands still behind Home as at every visit; after the Close nothing lets it go
// on any more, and Home knows no held game. The console starts anew with the next program only (a Switch, from here).
void navFileOpsGameClosed();
static volatile bool s_closed;
bool homeMenuStayed() { return s_closed; }
void *homeMenuClosedRoom(u32 *bytes)
{
	const volatile HomeGuestBoot *b = hgLoaderBoot();
	if (!s_closed || s_leaving || !b || !bytes ||
	    (b->flags & (HGA_BOOT_STAYS | HGA_BOOT_OPENED)) != (HGA_BOOT_STAYS | HGA_BOOT_OPENED)) return nullptr;
	// The loader's list is the only place that says where it is: the piece that has joined it since this visit began.
	const u32 n = b->lentCount;
	if (n < 2 || n > HGA_LENT_MAX) return nullptr;
	const u32 start = b->lent[n - 1].start, end = b->lent[n - 1].end;
	if (start != HGA_CLOSED_BASE || end > HGA_CLOSED_END || (end & 4095u) ||
	    end < HGA_CLOSED_BASE + HGA_CLOSED_LEAST) return nullptr;
	*bytes = end - start;
	return reinterpret_cast<void *>(start);
}
bool homeMenuCardGone() { return s_closed && !s_leaving && hgSdGone(true); }
static volatile bool s_powerAfter;   // POWER, after the Close
bool homeMenuPowerTaken() { const bool t = s_powerAfter; s_powerAfter = false; return t; }
static u16 s_vblankHeld;
static HomeGuestInput s_homeInput;

extern void whatIsInstalled(int &emulatorsInstalled, bool &multimediaInstalled);
extern std::vector<std::string_view> listedExtensions(int emulatorsInstalled, bool multimediaInstalled);

// The program that is held, as the loader started it.
static const HomeGuestGameInfo *pausedProgram()
{
	const HomeGuestBoot *boot = hgBoot();
	if (!boot || boot->abiMinor < 4 || !boot->gameInfo) return nullptr;
	const auto *info = reinterpret_cast<const HomeGuestGameInfo *>(boot->gameInfo);
	return hgaGameInfoPathsValid(info) ? info : nullptr;
}

// What the player started: that program, or the game of another console that runs in it. The loader knows of an emulator only
// (homebrew has its own path in the place of a save file's); the game is the last one this menu has written down. The
// emulator stays in the save file's place: neither file may be moved now.
const HomeGuestGameInfo *homeMenuPausedGameInfo()
{
	if (s_closed) return nullptr;
	const HomeGuestGameInfo *const info = pausedProgram();
	if (!info || strncmp(info->ndsPath, "sd:/_nds/", 9) != 0 || strcmp(info->ndsPath, info->savPath) != 0) return info;
	const std::string &last = ms().romPath[0];
	if (ms().previousUsedDevice || last.compare(0, 4, "sd:/") != 0 || last.size() >= sizeof(info->ndsPath) || !HomeSwitch::otherConsole(last)) return info;
	static HomeGuestGameInfo game;
	if (last != game.ndsPath) {
		game = *info;
		strcpy(game.ndsPath, last.c_str());
	}
	return &game;
}

bool homeMenuResumeSelection(const std::string &path)
{
#if QUICK_SWAP
	if (quickSwapChoose(path)) return true;
#endif
	if (!s_vblankArmed || s_leaving ||
	    !hgaSelectedGameIsPaused(homeMenuPausedGameInfo(), path.c_str(), path.size()))
		return false;
	// The VBlank hook owns visual feedback and the exit request for all resume
	// inputs. Do not end the session in the browser's file/selection scope.
	s_resumeSelected = true;
	return true;
}

// The universal loader validates the sealed exit against its own session
// counter. Its reserved boot words remain available for audio diagnostics.
static bool switchSessionValid(const HomeGuestBoot *boot)
{
    return boot && boot->abiMinor >= 4 && (boot->flags & HGA_BOOT_ENDS) &&   // 2.4 on: 2.5 keeps the sealed exit as it is
           (boot->flags & HGA_BOOT_BOUND_EXIT) && boot->session != 0;
}

bool homeMenuSwitchAvailable()
{
	const HomeGuestBoot *boot = hgBoot();
	return s_vblankArmed && !s_leaving && switchSessionValid(boot) && (boot->flags & HGA_BOOT_SWITCH) &&
	       !(boot->flags & HGA_BOOT_SAVE_OPEN) &&
	       boot->exitRecord && pausedProgram();
}


static bool gameCodeAt(const char *path, char code[4])
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	const bool ok = fseek(f, 0x0C, SEEK_SET) == 0 && fread(code, 1, 4, f) == 4;
	fclose(f);
	return ok;
}

static void pathIdentity(const char *path, u32 &lo, u32 &hi)
{
	lo = 2166136261u;
	hi = 0x811C9DC5u ^ 0x9E3779B9u;
	for (const unsigned char *p = reinterpret_cast<const unsigned char *>(path); *p; ++p) {
		lo = (lo ^ *p) * 16777619u;
		hi = (hi ^ *p) * 2166136261u;
	}
}

static bool homeMenuEnd(const HomeSwitchRequest *request, bool stay = false);

// The colour the screens keep until the scene of the selected row's game begins: by its icon, which the row has.
static bool paperOf(u16 two[2]) { return !ms().esrbRatingScreen && !colorTable && CURPOS >= 0 && CURPOS < 40 && gameWaitPaper(CURPOS, two); }
#ifdef HOME_GUEST_HW
bool homeMenuStartPaper(const std::string &path, u16 two[2])
{
	return (hgBoot()->flags & HGA_BOOT_PAPER) && HomeSwitch::recordPath(path).size() < HOME_SWITCH_PAPER_AT && paperOf(two);
}
#endif

bool homeMenuSwitchSelection(const std::string &path, unsigned targetIndex)
{
	if (!homeMenuSwitchAvailable()) return false;
	const HomeGuestGameInfo *info = homeMenuPausedGameInfo();
	const std::string target = HomeSwitch::recordPath(path);
	if ((!info && !s_closed) || hgaSelectedGameIsPaused(info, path.c_str(), path.size()) ||
	    target.size() >= HOME_SWITCH_PATH_BYTES || target.size() < 9u) return false;
	info = pausedProgram();   // the loader compares with what runs
	HomeSwitchRequest request = {};
	request.magic = HOME_SWITCH_MAGIC;
	request.version = HOME_SWITCH_VERSION;
	request.bytes = HOME_SWITCH_BYTES;
	request.targetIndex = targetIndex;
	request.pathBytes = static_cast<uint16_t>(target.size());
	std::memcpy(request.path, target.c_str(), target.size() + 1u);
	pathIdentity(info->ndsPath, request.activeIdentityLo, request.activeIdentityHi);
	pathIdentity(request.path, request.targetIdentityLo, request.targetIdentityHi);
	if (s_closed) request.activeIdentityHi = ~request.targetIdentityHi;   // the game that was closed may be started again
	if (!gameCodeAt(info->ndsPath, request.activeGameCode) ||
	    !gameCodeAt(path.c_str(), request.targetGameCode)) return false;
	HomeNotes::playedAgain(path);   // removed from Recent since: it is there again
	u16 paper[2];
	if (paperOf(paper) && (bnrRomType[CURPOS] || !std::memcmp(gameTid[CURPOS], request.targetGameCode, 4))) homeSwitchPaperSet(&request, paper);
#ifdef HOME_GUEST_HW
	if (homeStartReady(path)) request.targetIndex = homeStartPlace();   // without the console's restart, if all it needs is here
	else homeNextReady(path, request);                                  // or that opens the loader, not the menu
#endif
	if (homeAheadRang()) HomeSwitch::rangSet(&request);
	request.check = homeSwitchCheck(&request);
	if (!homeSwitchValid(&request, request.activeGameCode)) return false;
	return homeMenuEnd(&request);
}

// The Settings or the manual as it lies on the card: whole, and built to be opened by the console's restart itself. The loader takes our
// word for it (HGA_BOOT_PAGES); one from before opens as ever, out of the menu.
static bool pageOpensItself(unsigned what)
{
	FILE *const f = fopen(what == HOME_THEN_SETTINGS ? "sd:/_nds/TWiLightMenu/settings.srldr" : "sd:/_nds/TWiLightMenu/manual.srldr", "rb");
	if (!f) return false;
	u8 header[HOME_CLOSE_HEADER_BYTES];
	long bytes = 0;
	const bool ok = fread(header, 1, sizeof(header), f) == sizeof(header) && !fseek(f, 0, SEEK_END) && (bytes = ftell(f)) > 0;
	fclose(f);
	return ok && homeCloseMenuAllows(header, bytes);
}

bool homeMenuPlan(HomeSwitchRequest &request, const std::string &tile, uint32_t mark, bool recent, unsigned what)
{
	if (!homeMenuSwitchAvailable()) return false;
	const HomeGuestGameInfo *info = pausedProgram();
	const std::string target = tile + HOME_THEN_FOLDER;   // the loader takes a path that ends in .nds, whatever the tile is
	request = {};
	request.magic = HOME_SWITCH_MAGIC;
	request.version = HOME_SWITCH_VERSION;
	request.bytes = HOME_SWITCH_BYTES;
	if (!info || target.size() >= HOME_THEN_AT || !gameCodeAt(info->ndsPath, request.activeGameCode)) return false;
	request.pathBytes = static_cast<uint16_t>(target.size());
	std::memcpy(request.path, target.c_str(), target.size() + 1u);
	pathIdentity(info->ndsPath, request.activeIdentityLo, request.activeIdentityHi);
	pathIdentity(request.path, request.targetIdentityLo, request.targetIdentityHi);
	homeThenSet(&request, what, recent, mark);
	u16 ground[2];
	if (!ms().macroMode && tex().ground(ground)) {
		// The restart opens a page itself: its paper, as when the menu opens it, and the ground for its way back.
		if ((hgBoot()->flags & HGA_BOOT_PAGES) && (what == HOME_THEN_SETTINGS || what == HOME_THEN_MANUAL) && target.size() < PAGE_KEEPS_AT &&
		    pageOpensItself(what)) {
			homeThenGroundSet(&request, ground);
			const u16 word = themePackWord() | 0x8000u;   // as homePaperMark(): a theme that is the same afterwards need not be decoded
			request.path[PAGE_KEEPS_AT] = char(word);
			request.path[PAGE_KEEPS_AT + 1] = char(word >> 8);
			u16 page = what == HOME_THEN_SETTINGS && ms().theme == TWLSettings::EThemeSaturn ? PAGE_PAPER_SATURN : PAGE_PAPER;
			if (colorTable) page = colorTable[page];
			ground[0] = ground[1] = page;
		}
		homeSwitchPaperSet(&request, ground);   // out of its own ground the menu opens
	}
	request.check = homeSwitchCheck(&request);
	return homeSwitchValid(&request, request.activeGameCode);
}

bool homeMenuSend(const HomeSwitchRequest &request)
{
	return s_closed && homeSwitchValid(&request, request.activeGameCode) && homeMenuEnd(&request);
}

bool homeMenuAsk(const std::string &tile, uint32_t mark, bool recent, unsigned what)
{
	HomeSwitchRequest request;
	return s_closed && homeMenuPlan(request, tile, mark, recent, what) && homeMenuSend(request);
}

bool homeMenuClose() { return homeMenuEnd(nullptr); }
bool homeMenuLeaving() { return s_leaving; }

static bool homeMenuEnd(const HomeSwitchRequest *request, bool stay)
{
	if (!homeMenuSwitchAvailable()) return false;
	const HomeGuestBoot *boot = hgBoot();
#ifdef HOME_GUEST_HW
	const bool circle = request && homeCircleStands();       // both screens are the colours already
#endif
	HomeGuestExit exit = {};
	exit.magic = HGA_EXIT_MAGIC;
	exit.code = request ? HGA_EXIT_SWITCH : HGA_EXIT_CLOSE;
	exit.holdTop = exit.holdBottom = 0x7FFFu;
	exit.fsClean = 1u;
	exit.reserved[0] = boot->session;
	if (const char *const opens = homeNextOpens(request)) strcpy(reinterpret_cast<char *>(&exit.reserved[1]), opens);   // 26 of 32 bytes (home_next.h)
	if (request) std::memcpy(exit.launch, request, sizeof(*request));
	else {
		// the menu's own ground, for the time until it is there (home_close.h)
		u16 ground[2];
		uint32_t mark[3] = {HOME_CLOSE_MARK, ~HOME_CLOSE_MARK, 0};
		if (!ms().macroMode && tex().ground(ground)) {
			homeClosePaperSet(mark, ground);
			std::memcpy(exit.launch, mark, sizeof(mark));
		}
	}
#ifdef HOME_GUEST_HW
	// What follows is plain colours on both screens: a loader that takes them over from Home gets them straight away.
	// Any other, or no colour known: white, and the loader goes on from that.
	u16 plain[2];
	const bool paper = !stay && (boot->flags & HGA_BOOT_PAPER) &&
		(request ? homeSwitchPaper(request, plain) : homeClosePaper(exit.launch, plain)) && d2MeltReady(plain[0], plain[1]);
#endif
	const unsigned char *bytes = reinterpret_cast<const unsigned char *>(&exit);
	exit.check = 2166136261u;
	for (unsigned i = 0; i < offsetof(HomeGuestExit, check); ++i)
		exit.check = (exit.check ^ bytes[i]) * 16777619u;
	const auto ime = REG_IME;
    REG_IME = 0;
    if (!homeMenuSwitchAvailable() || hgBoot() != boot || boot->session != exit.reserved[0]) {
        REG_IME = ime;
        return false;
    }
    std::memcpy(reinterpret_cast<void *>(boot->exitRecord), &exit, sizeof(exit));
	if (stay) {
		s_closed = true;
		hgSdGameClosed();
		s_pausedSelection = s_resumeSelected = s_tapWaits = false;
		REG_IME = ime;
		navFileOpsGameClosed();
		return true;
	}
	s_leaving = true;
#ifdef HOME_GUEST_HW
	if (paper) hgHwVisitPaper(circle);
	hgHwVisitClose(exit.code, s_detail);   // to full black first (stage 1b design, section 7)
#else
	hgRequestLeave(exit.code, s_detail);
#endif
    REG_IME = ime;
	hgLeaveIfSafe();
	return true;
}

extern volatile u32 vblankCount;   // the menu's own count (graphics.cpp), the clock of the preview and its sound
// The supervisor owns the DSi DSP. The menu can supply only PCM frames.
// No card reads, allocation or game-channel operations on the VBlank path.
namespace {
HomeGuestAudio volatile audioPort;
FILE *musicFile;
long musicBase;
bool audioOpened;
constexpr unsigned queueLen = 16384;
constexpr u32 MusicBite = 512;   // pairs: two sectors, about two refreshes of music
alignas(32) s16 musicQ[queueLen], mixed[1536];   // mixed: one fill, at most the mixer's whole lead (the callback takes 2,048)
volatile u32 produced, consumed;
// The music file as the card's own sectors (cardRun.h), so that the queue can be filled from inside
// any card read Home makes (homeSoundCardHook) and not only when the main loop comes round: the
// queue holds one second, and a console's main loop was away from it for longer while steps came
// fast (first console try: the mixer found the queue empty, the music stood still).
CardRun musicRun;
u32 musicAt, musicEnd;          // the next byte of the file to queue; the end of its samples
bool musicFeeding, musicBySectors, queueWasFull;
bool musicHalf;                 // the file has 32,000 samples a second, the queue takes the mean of every two (musicHeld)
// The next bit of it, asked for and not waited for: the card works while the next picture is drawn, as it does in the menu.
constexpr u32 MusicAhead = 4;   // sectors: 64 ms of it, more than a pass of the main loop takes. (What Home may use beside every game is full)
alignas(32) u8 musicNext[MusicAhead*512];   // and the one sector that starts or ends the file
u32 musicNextBytes, musicNextRead;   // asked for and not in the queue yet; and that read's number
u32 feederSeen, feederGap, queueLow = queueLen;   // for the visit's record: the feeder's longest absence, the queue's lowest level
u32 nextPair, fraction;
s16 tailSample;
bool primed;
struct Cue { const u8 *pcm; u32 length, step; u8 format; };   // 0: 8 bits, 1: 16, 2: 4 (navAdpcm.h)
struct Voice { Cue cue; u32 phase; NavAdpcm four; int volume; };   // volume: 256 as it is
#if QUICK_SWAP
constexpr unsigned SwapCues = 21+NavThings::HomeCount, SwapCount = 8;      // quick swap's own (tools/quick-swap/build_sounds.py)
constexpr unsigned ReplyCues = SwapCues+SwapCount;
#else
constexpr unsigned ReplyCues = 21+NavThings::HomeCount;
#endif
#if MENU_POWER_TAP_REPLY
Cue cues[ReplyCues+PowerReply::BankSamples];
#else
Cue cues[ReplyCues];
#endif
// As many sounds at once as steps, a row's end and a folder's close can pile up: with three, the
// fourth press cut the oldest sound short (the regular menu's sounds each have their own channel).
Voice voices[8];
unsigned voiceSlot;
// The music is written 1,536 pairs (47 ms) ahead of the speaker, which is its safety against a late
// frame. A sound that joined at the end of that started 30 to 47 ms after its press, where the regular
// menu's starts within a frame. So the sounds are mixed in a second, shorter step: the music alone as
// it was written is kept by position (lead), and the sounds are added to it and written again only up
// to VoiceLead pairs ahead of the speaker. VoiceLead is one frame's pairs twice over plus the margin:
// a vertical blank that comes a whole frame late (the menu's handler overran during a folder change)
// still finds the sounds written, so a long sound has no gap. A press is heard 19 to 35 ms after the
// next vertical blank (it was 30 to 47). With 800 (8 to 24 ms) the back sound got a 10 ms gap.
s16 lead[2048];
u32 voiceAt;                                 // the port position the sounds are mixed up to
constexpr u32 VoiceLead = 1160, VoiceMargin = 64;
u32 voiceLow = 2040;                         // for the record: the least the sounds were ahead while one played
u32 cursorBefore = UINT32_MAX;
// The lid, as the regular menu's music has it (SoundControl::pauseStreamForLid): the music eases out
// over 12 ms and holds its place, and eases in from the next sample. Sounds play on to their end.
// While the loader has the console shut (lidAsleep) the port is not touched at all.
enum : u8 { LidRunning, LidEaseOut, LidHeld, LidEaseIn };
constexpr int LidRamp = 393;                 // 12 ms of pairs (STREAM_LID_RAMP_MS)
volatile u8 lidState;
volatile bool lidAsleep;
int lidGain;
// The endings: the music goes over the scene's last third of a second, the sounds on its beats stay.
constexpr int EndRamp = 12288;               // pairs, 375 ms
volatile int endGain = -1;                   // below 0: no ending
u32 lidHeldVb;
// The selected game's own sound (gameSfx.cpp). It fills its ring and asks for the ramps exactly as in the
// regular menu; the step streamingaudio.c makes for every sample it hands out is made here once per sample of
// the clip. The regular menu's channel plays a sample for N ticks of the sound clock (N = 0x1000000 / rate) and
// this port one pair for 512, so a clip sample is due every N/512 pairs, exactly: a clip cut to its video's
// length stays with it here too.
u32 clipPhase;
int clipSample;                              // the clip sample standing now
bool clipSounds;                             // the ring had one
volatile u32 audioUnderruns, audioBursts;
// One bank of cues, a piece a call: the first call opens the file and reads its table, each later one
// reads at most CuePiece of it. Returns true when the bank is done (or cannot be read). A whole bank in
// one go is some 200 card sectors during which the main loop sees no button (the first press after Home
// came up was lost to it, emulator run v20); a hidden visit has no buttons, and takes a bank as it comes.
// Cues that lie side by side in the file and are all wanted come as one block of it, straight from the
// card: read one by one, through the library's 1 KB buffer, the banks were 130 requests to the card.
constexpr u32 CuePiece = 32768;
struct CueLoad { FILE *file; u32 head[3+NavThings::Count], size; unsigned i, end; u8 *block; u32 from, bytes, got; } cueLoad;
// held: how many the bank has; count: how many of them, from the first, Home has a use for.
bool loadCuesStep(const char *path, unsigned start, unsigned held=7, unsigned count=7) {
    CueLoad &L = cueLoad;
    const auto done = [&L] { fclose(L.file); L.file = nullptr; return true; };
    // No startup replay or full launch fanfare on a paused menu.
    const auto wanted = [&](unsigned i) { return i<count && (start || (i!=0 && i!=2)) && start+i!=20 && !cues[start+i].pcm; };   // 20: the picture's burst, which nothing plays any more
    // A cue's place in the file: from its header to the next one's, or to the file's end.
    const auto from = [&L](unsigned i) { return L.head[3+i]; };
    const auto to = [&](unsigned i) { return i+1<held ? from(i+1) : L.size; };
    if (!L.file) {
        L = {};
        L.file = fopen(path,"rb");
        if (!L.file) return true;
        setvbuf(L.file,nullptr,_IONBF,0);
        struct stat there;
        if (fread(L.head,4,3+held,L.file) != 3+held || L.head[0] != held || fstat(fileno(L.file),&there)) return done();
        L.size = there.st_size;
        return false;
    }
    if (!L.block) {
        while (L.i < count && !wanted(L.i)) ++L.i;
        if (L.i >= count) return done();
        const unsigned i = L.i;
        L.from = from(i); L.end = i+1;
        if (L.from < 12+4*held || L.from > 0x100000 || (L.from&3) || to(i) <= L.from || to(i)-L.from > 0x20000+64) { ++L.i; return false; }
        while (wanted(L.end) && !(from(L.end)&3) && to(L.end) > to(L.end-1) && to(L.end)-to(L.end-1) <= 0x20000+64) ++L.end;
        L.bytes = to(L.end-1)-L.from; L.got = 0;
        // Laid so that the card's own sectors fall on cache lines: they are read where they stay.
        L.block = (u8*)aligned_alloc(32,((L.from&31)+L.bytes+31)&~31u);
        if (!L.block) return done();
        fseek(L.file,L.from,SEEK_SET);
    }
    u8 *const data = L.block+(L.from&31);
    const u32 left = L.bytes-L.got, piece = audioPort ? std::min(left,CuePiece-((L.from+L.got)&511)) : left;
    if (fread(data+L.got,1,piece,L.file) != piece) { free(L.block); L.block = nullptr; L.i = L.end; return false; }
    if ((L.got += piece) < L.bytes) return false;
    for (; L.i < L.end; ++L.i) {
        const u32 at = from(L.i)-L.from, room = to(L.i)-from(L.i);
        u32 h[6];
        if (room < 24) continue;
        memcpy(h,data+at,24);
        if (h[0]<16 || h[0]>0x20000 || h[2] || !h[3] || h[3]>(h[0]-16)/4 || h[3]*4>room-24 || (h[4]&255)>2) continue;
        // The bank stores a sound's rate as Hz * 1024 / 32768 (a 16,000 Hz sound is 500). Times 16
        // played every sound at half its speed, an octave low and twice as long (first console try).
        const u32 rate = (h[4]>>16)*32, bytes = h[3]*4;
        if (!rate || rate>48000) continue;
        const u8 format = h[4]&3;
        const Cue cue = {data+at+24, format==2 ? NavAdpcm::samples(bytes) : format ? bytes/2 : bytes, rate*4096u/32728u, format};
        const auto ime = REG_IME;
        REG_IME = 0;                    // homeSoundCue copies a whole entry
        cues[start+L.i] = cue;
        REG_IME = ime;
        if (start+L.i == 5) folderClickLoud = NavStepLoud::click(NavStepLoud::loudest(cue.pcm,bytes,format,rate));   // the theme's step
    }
    L.block = nullptr;                  // its cues play from it
    return false;
}
u8 openStep;   // 0 not opening; 1.. the piece homeSoundService does next (homeSoundOpenStep)
}
void homeSoundCue(unsigned i, int rate, int volume) {   // rate: 1024 as recorded; volume: 255 the same
    if (i>=sizeof(cues)/sizeof(cues[0]) || !cues[i].pcm || !audioPort) return;
    const auto ime = REG_IME;
    REG_IME = 0;
    ++hgVisit[HV_cues];
#if QUICK_SWAP
    // A six-picture hold can wrap the voice pool. Keep its loop running.
    if (voices[voiceSlot].cue.format == 3 && voices[voiceSlot].cue.length)
        voiceSlot = (voiceSlot+1)%(sizeof(voices)/sizeof(voices[0]));
#endif
    voices[voiceSlot] = {cues[i],0,{},volume+1};
    if (cues[i].format==2) voices[voiceSlot].four.start(cues[i].pcm);
    if (rate!=1024) voices[voiceSlot].cue.step = cues[i].step*u32(rate)/1024;
    voiceSlot = (voiceSlot+1)%(sizeof(voices)/sizeof(voices[0]));
    REG_IME = ime;
}
void homeSoundCue(unsigned i) { homeSoundCue(i,1024,255); }
#if MENU_POWER_TAP_REPLY
void homeSoundReply(unsigned which, int rate) { homeSoundCue(ReplyCues+which,rate,255); }
#endif
// A sound of someone else's memory (homeAhead.cpp), in the voices as any other. False: there is no sound here.
static const u8 *guestVoice;
bool homeSoundVoice(const u8 *pcm, u32 samples, u32 rate, u8 format) {
    if (!audioPort) return false;
    const auto ime = REG_IME;
    REG_IME = 0;
    voices[voiceSlot] = {{pcm,samples,rate*4096u/32728u,format},0,{},256};
    if (format==2) voices[voiceSlot].four.start(pcm);
    voiceSlot = (voiceSlot+1)%(sizeof(voices)/sizeof(voices[0]));
    guestVoice = pcm;
    REG_IME = ime;
    return true;
}
void homeSoundVoiceStop() {   // its memory goes
    const auto ime = REG_IME;
    REG_IME = 0;
    for (auto &v: voices) if (guestVoice && v.cue.pcm==guestVoice) v.cue.length = 0;
    guestVoice = nullptr;
    REG_IME = ime;
}
#ifdef HOME_GUEST_HW
// The click and the voice on the sound hardware itself, and none of Home's own from then on (hgVoice7.h). False: there is no sound here.
static void order(u32 what) {
    auto &o = hgVoice7Order;
    o.what = what; o.sum = hgVoice7Sum(&o);
    DC_FlushRange(&o, sizeof(o));
}
bool homeSoundGoes(const HgChannel7 &voice, unsigned i) {
    if (!audioPort) return false;
    const Cue c = i<sizeof(cues)/sizeof(cues[0]) ? cues[i] : Cue{};
    const u32 bytes = c.format==2 ? c.length/2+4 : c.format ? c.length*2 : c.length;
    hgVoice7Order.voice = voice;
    hgVoice7Order.click = {};
    if (c.pcm && c.step) {
        hgVoice7Order.click = {HG_VOICE7_RING & ~(3u<<29) | u32(c.format)<<29 | 127, u32(c.pcm), 0x10000 - 0x1000000/(c.step*32728/4096), bytes/4};
        DC_FlushRange(c.pcm, bytes);
    }
    order(HG_VOICE7_GOES);
    return true;
}
void homeSoundStays() { order(HG_VOICE7_ENDS); }
#endif
#if QUICK_SWAP
// Adjust only the newest pull, even when the user taps X rapidly.
void homeSoundPullLevel(unsigned i, int gain) {
    if (!audioPort || !cues[i].pcm) return;
    const auto ime = REG_IME;
    REG_IME = 0;
    constexpr unsigned n = sizeof(voices) / sizeof(voices[0]);
    for (unsigned k = 1; k <= n; ++k) {
        Voice &v = voices[(voiceSlot+n-k)%n];
        if (v.cue.pcm == cues[i].pcm) { v.volume = gain+1; break; }
    }
    REG_IME = ime;
}
// Keep one cursor for the entire hold. A zero gain releases the voice.
void homeSoundPipe(int rate, int gain) {
    const Cue &c = cues[SwapCues + 7];
    if (!audioPort || !c.pcm || c.format || c.length != 8192) return;
    const auto ime = REG_IME;
    REG_IME = 0;
    static unsigned slot;
    if (voices[slot].cue.pcm != c.pcm || !voices[slot].cue.length) {
        if (!gain) { REG_IME = ime; return; }
        slot = voiceSlot;
        voiceSlot = (voiceSlot + 1) % (sizeof(voices)/sizeof(voices[0]));
        voices[slot] = {c,0,{},gain};
        voices[slot].cue.format = 3; // looping PCM8
    }
    Voice &v = voices[slot];
    if (!gain) v.cue.length = 0;
    v.cue.step = c.step * u32(rate) / 1024;
    v.volume = gain;
    REG_IME = ime;
}
void homeSoundSwap(unsigned i, int rate) { homeSoundCue(SwapCues+i,rate,255); }      // 0-4 a print lands, 5 the push, 6 one is lifted
#endif
static void homeSoundOpenStep();
void homeSoundService();
void homeSoundFadeOut() { const auto ime = REG_IME; REG_IME = 0; if (endGain<0) endGain = EndRamp; REG_IME = ime; }
void homeSoundFadeBack() { endGain = -1; }   // the ending did not come: the sound is whole again
static volatile bool s_endRises;             // the way back into the game was turned round (wayBack): the sound swells again from where it is
void homeSoundEndings() {   // while the question is up; the bank is small and is read in one go
    if (openStep || !audioPort || cues[14].pcm || cueLoad.file) return;
    while (!loadCuesStep(TFN_SYSTEM_SOUND_DIRECTORY "/endings.bin",14,6,6)) homeSoundService();   // six sounds: another number, and the whole bank stays silent (nav_ending_test.py)
}
// Where the music goes on: the card's sector, and how many whole ones lie there in a row, at most `most` (0: the next one starts or
// ends the file).
static bool musicPlace(u32 most, u32 &lba, u32 &whole) {
    const u32 want = musicAt>>9;
    u32 left = 0, first = 0;
    for (int i=0; i<musicRun.runCount && !left; first+=musicRun.run[i++].sectors)
        if (want < first+musicRun.run[i].sectors) { lba = musicRun.run[i].lba+(want-first); left = first+musicRun.run[i].sectors-want; }
    whole = musicAt&511 ? 0 : std::min<u32>(std::min<u32>(left,(musicEnd-musicAt)>>9),most);
    return left;
}
// So many bytes of the file lie at `at`: how many samples of the queue they are, made there.
static u32 musicHeld(s16 *at, u32 bytes) {
    u32 n = bytes>>1;
    if (musicHalf) { n >>= 1; for (u32 i=0; i<n; i++) at[i] = (at[2*i]+at[2*i+1])>>1; }
    return n;
}
static bool musicAsk(u32 room) {
    u32 lba = 0, whole = 0;
    if (!musicPlace(std::min<u32>(room>>8,MusicAhead),lba,whole) || !whole || !(musicNextRead = hgSdPost(lba,whole,musicNext))) return false;
    musicNextBytes = whole<<9;
    return true;
}
// What was asked for goes into the queue. False: it is still on its way.
static bool musicTake(bool wait) {
    if (!musicNextBytes) return true;
    const int how = hgSdPosted(musicNextRead,wait);
    if (!how) return false;
    const u32 bytes = musicNextBytes;
    musicNextBytes = 0;
    if (how<0) { cardRunDisarm(&musicRun); return true; }
    const u32 n = musicHeld(reinterpret_cast<s16*>(musicNext),bytes), pos = produced&(queueLen-1), first = std::min<u32>(n,queueLen-pos);
    memcpy(musicQ+pos,musicNext,first*2);
    memcpy(musicQ,musicNext+first*2,(n-first)*2);
    musicAt += bytes;
    if (musicAt >= musicEnd) musicAt = musicBase;
    asm volatile("" ::: "memory");
    produced += n;
    return true;
}
// The queue filled from the card's sectors, eight at a time, to its top or by `pairs`. Main thread only, and never
// from inside a card request (the callers see to both). No file system call: it may run in the
// middle of one.
static void musicFeedSectors(u32 pairs = queueLen) {
    musicTake(true);
    const u32 goal = produced+pairs;
    while (musicRun.armed) {
        const u32 room = std::min<u32>(queueLen-(produced-consumed),goal-produced);
        if (room < 256) return;
        const u32 skip = musicAt&511, pos = produced&(queueLen-1);
        u32 lba = 0, whole = 0;
        if (!musicPlace(std::min<u32>(std::min<u32>((queueLen-pos)>>8,room>>8),8),lba,whole)) break;
        // Whole sectors go straight into the queue; a sector that starts or ends the file, or
        // that crosses the queue's end, goes through one sector of its own.
        if (whole) {
            if (!hgSdReadSectors(lba,whole,musicQ+pos)) break;
            musicAt += whole<<9;
            const u32 n = musicHeld(musicQ+pos,whole<<9);
            asm volatile("" ::: "memory");
            produced += n;
        } else {
            if (!hgSdReadSectors(lba,1,musicNext)) break;
            const u32 bytes = std::min<u32>(512-skip,musicEnd-musicAt);
            s16 *from = reinterpret_cast<s16*>(musicNext+skip);
            const u32 n = musicHeld(from,bytes);
            for (u32 i=0; i<n; i++) musicQ[(pos+i)&(queueLen-1)] = from[i];
            musicAt += bytes;
            asm volatile("" ::: "memory");
            produced += n;
        }
        if (musicAt >= musicEnd) musicAt = musicBase;
        continue;
    }
    if (musicRun.armed) cardRunDisarm(&musicRun);   // a sector that could not be had: the file's own reads from here on
}
// Every card read of Home passes here first (my_sd.c). With less than a quarter of a second in the
// queue the music's next sectors are read before whatever asked, a quarter at a time: so no run of
// card work, however long, keeps the music from its samples, and a Home that comes back with an
// empty queue does not read a whole second of it before its first picture.
extern "C" void homeSoundCardHook(void) {
    if (HomePage::pageMusic || musicFeeding || !musicRun.armed || !audioPort || !musicFile || produced-consumed>=queueLen/4) return;
    musicFeeding = true;
    musicFeedSectors(queueLen/4+256);       // (it stops up to 255 short)
    musicFeeding = false;
}
void homeSoundService() {
    if (auto *page = HomePage::pageMusic) { page->fill(); return; }
    if (openStep) { homeSoundOpenStep(); return; }
#if MENU_POWER_TAP_REPLY
    // Only after Close, when no game needs the space. Finish the shared bank reader before another bank starts.
    static bool replyRead, readingReply;
    if (s_closed && !s_leaving && !hgHwVisitClosing() && audioPort && !replyRead && (readingReply || !cueLoad.file)) {
        constexpr unsigned count = PowerReply::BankSamples;
        replyRead = loadCuesStep(TFN_SYSTEM_SOUND_DIRECTORY "/replyfx.bin", ReplyCues, count, count);
        readingReply = !replyRead;
    }
#endif
    {   // For the record: how long the main loop stayed away, in frames. And of a long one when it ended, and what of it was the card (counter 10).
        static u32 requests, lines; const u32 now = __hg_vblank_count, most = 255;
        if (feederSeen && now-feederSeen > feederGap) {
            feederGap = now-feederSeen;
#ifdef HOME_GUEST_HW
            if (feederGap >= 20) hgHwCounter(10, 0xF0000000u | std::min(hgHwVisitFrame(), u32(4095)) | std::min(__hg_sd_requests-requests, most) << 12 | std::min((__hg_sd_lines-lines) / 263, most) << 20);
#endif
        }
        feederSeen = now; requests = __hg_sd_requests; lines = __hg_sd_lines;
    }
    if (!audioPort || !musicFile) return;
    if (musicBySectors) {
        musicFeeding = true;
        // The next bit is asked for in one pass and taken in a later one: waited for, it took the time the next picture of a
        // moving thing needed. A queue that is half empty gets a quarter at once.
        if (produced-consumed < queueLen/2) musicFeedSectors(queueLen/4+256);
        else if (musicTake(false) && musicRun.armed && !hgSdPostOpen())   // (a cover of the row is on its way: there is half a queue, and the next pass is soon enough)
            if (const u32 have = produced-consumed; have<=queueLen-MusicBite && !musicAsk(queueLen-have)) musicFeedSectors(MusicBite);
        musicFeeding = false;
        if (musicRun.armed) return;
        // Given up on the sectors (here or in a card read's turn): on through the file system, from
        // the place the sectors got to.
        musicBySectors = false;
        if (fseek(musicFile,musicAt,SEEK_SET)) { fclose(musicFile); musicFile=nullptr; return; }
    }
    // Through the file system (a file that could not be had as sectors): to the queue's top, not one
    // piece a pass, so a slow pass is made up for by the next.
    // By way of musicNext, always an even number of samples: read straight into the queue, the last
    // place before its end was one sample, and half of that is none.
    while (produced-consumed<=queueLen-2048) {
        constexpr unsigned some = sizeof musicNext/2;
        s16 *const from = reinterpret_cast<s16*>(musicNext);
        unsigned got = fread(from,2,some,musicFile);
        if (got<some && !fseek(musicFile,musicBase,SEEK_SET))
            got += fread(from+got,2,some-got,musicFile);
        got = musicHeld(from,got*2);
        if (!got) { fclose(musicFile); musicFile=nullptr; return; }
        for (unsigned i=0; i<got; i++) musicQ[(produced+i)&(queueLen-1)] = from[i];
        asm volatile("" ::: "memory");
        produced += got;
    }
}
// Home's sound opens in pieces, one a pass of the main loop (homeSoundService from bgOperations), so
// the buttons are read between them: the theme's cues, the built-in ones for what it lacks, the
// spoken set, then the music. A cue sounds from the pass it arrived in; the music starts last.
static void homeSoundOpen() {
    const auto *b=hgBoot();
    if (audioOpened || !b || !(b->flags&HGA_BOOT_MUSIC) || !b->reserved[4]) return;
    audioOpened=true; hgVisit[HV_audio_open]=1;
    audioPort = reinterpret_cast<HomeGuestAudio>(b->reserved[4]);
    openStep = 1;
}
#if QUICK_SWAP
// A double tap can enter the choice before the row opens the sound port.
// Let bgOperations keep loading the ordinary cues in small pieces first.
bool homeSwapSoundOpen() {
    homeSoundOpen();
    return !openStep && !cueLoad.file;
}
#endif
static void homeSoundOpenStep() {
    switch (openStep) {
    case 1:
        if ((ms().dsiMusic!=3 && ms().dsiMusic!=0) || loadCuesStep(std::string(TFN_SOUND_EFFECTBANK).c_str(),0)) openStep = 2;
        return;
    case 2:
        // Asked once, before the built-in bank is opened: its own steps fill cue 5 on the way.
        if ((!cueLoad.file && cues[5].pcm) || loadCuesStep(TFN_DEFAULT_SOUND_EFFECTBANK,0)) openStep = 3;
        return;
    case 3:
        if (loadCuesStep(TFN_SYSTEM_SOUND_DIRECTORY "/fxvocab-P.bin",7)) openStep = 4;
        return;
    case 4:
        if (loadCuesStep(TFN_SYSTEM_SOUND_DIRECTORY "/things.bin",21,NavThings::Count,NavThings::HomeCount)) openStep = 5;
        return;
#if QUICK_SWAP
    case 5:
        if (loadCuesStep(QUICK_SWAP==2 ? "sd:/_nds/quickswap/swap.bin" : TFN_SYSTEM_SOUND_DIRECTORY "/swap.bin",SwapCues,SwapCount,SwapCount)) openStep = 6;
        return;
#endif
    default:
        break;
    }
    FILE *music = nullptr;
    std::string musicPath;
    musicHalf = false;
    if (ms().dsiMusic && ms().theme != TWLSettings::EThemeSaturn) {
        if (ms().dsiMusic==3) music=fopen((musicPath=std::string(TFN_SOUND_BG_CACHE)).c_str(),"rb");
        if (!music && (music=fopen((musicPath=TFN_BETTER_DEFAULT_SOUND_BG).c_str(),"rb"))) {     // the player's better copy of it, as in the menu (sound.cpp): 32,000 samples a second, one channel
            u32 wave[10];
            musicHalf = fread(wave,4,10,music)==10 && wave[5]==0x00010001 && wave[6]==32000 && wave[8]==0x00100002 && wave[9]==0x61746164;
            if (musicHalf) { musicBase=44; fseek(music,musicBase,SEEK_SET); } else { fclose(music); music=nullptr; }
        }
        if (!music) {
            music=fopen((musicPath=TFN_DEFAULT_SOUND_BG).c_str(),"rb");
            if (music) { musicBase=44; fseek(music,musicBase,SEEK_SET); }
        }
    }
    hgVisit[HV_music_open]=music!=nullptr;
    openStep = 0;
    if (music) {
        // The mixer stops for a music file that has given no samples yet (homeSoundTick), and it is
        // already running for the cues: so the first samples are read before it hears of the file.
        const unsigned got = fread(musicQ,2,2048,music);
        if (!got) { fclose(music); hgVisit[HV_music_open]=0; return; }
        // The file as sectors (checked against the file system's own reading of it, cardRun.cpp);
        // refused, the music is read through the file system as before.
        if (cardRunOpenAsSectors(&musicRun,musicPath.c_str(),music)) {
            musicEnd = musicRun.size&(musicHalf ? ~3u : ~1u);
            musicAt = musicBase+got*2;
            if (got<2048 || musicAt>=musicEnd || (musicBase&1)) cardRunDisarm(&musicRun);
            musicBySectors = musicRun.armed;
        }
        const u32 held = musicHeld(musicQ,got*2);
        const auto ime = REG_IME;
        REG_IME = 0;
        musicFile = music;
        produced += held;
        REG_IME = ime;
        // And at once to more than half of the queue, not on from its first piece: the passes
        // right after Home's start are its longest.
        for (int quarter=0; quarter<2; quarter++) homeSoundService();
    }
}
extern "C" __attribute__((noinline,noclone)) u32 hgWriteMusic(u32 pos, const s16 *samples, u32 count) {
    const u32 result = audioPort(pos,samples,count);
    asm volatile("" ::: "memory");
    return result;
}
// The sounds added to the music already written, from voiceAt for count pairs, and written again.
// fade: the sounds go to nothing over the stretch (leaving). Nothing is written while no sound plays.
__attribute__((target("arm"))) static bool homeSoundVoices(u32 count, bool fade) {
    bool any = false;
    for (const auto &v: voices) if ((v.phase>>12) < v.cue.length) any = true;
    if (!any) { voiceAt=(voiceAt+count)&8191; return true; }        // nearly always: half a millisecond of every refresh went here
    // A sound at a time, thirty-two samples of it: with all eight asked for every sample a click took a twentieth of each refresh.
    for (unsigned at=0;at<count;) {
        constexpr unsigned Some = 32; int sums[Some] = {}; const unsigned n = std::min<unsigned>(Some,count-at);
        for (auto &v: voices) {
            const Cue c=v.cue; const int volume=v.volume; u32 phase=v.phase;
            if (phase>>12>=c.length) continue;
            if (c.format==1 && volume==256 && c.length<1u<<20) {        // a click as it is, nearly always. The same as below, in a third of the time
                const s16 *const from=(const s16*)c.pcm; const u32 end=c.length<<12, step=c.step;
                for (int *to=sums, *const stop=sums+n; to!=stop && phase<end; phase+=step) *to++ += from[phase>>12]/2;
                v.phase=phase; continue;
            }
            for (unsigned i=0;i<n && phase>>12<c.length;i++) {
                const unsigned idx=phase>>12;
                const int own=c.format==2 ? v.four.at(idx)/2 : c.format==1 ? ((const s16*)c.pcm)[idx]/2 : ((const s8*)c.pcm)[idx]*128;
                sums[i]+=volume==256 ? own : own*volume>>8;
                phase+=c.step;
#if QUICK_SWAP
                if (c.format==3) phase &= (8192u<<12)-1;
#endif
            }
            v.phase=phase;
        }
        if (const s16 *from=lead+((voiceAt+at)&2047); !fade && lead+2048-from>=int(n)) {
            s16 *to=mixed+at; at+=n;
            for (const int *sum=sums, *const stop=sums+n; sum!=stop;) { const int sample=*sum++ + *from++; *to++ = sample==s16(sample) ? sample : sample<0 ? -32768 : 32767; }
            continue;
        }
        for (unsigned i=0;i<n;i++,at++) {
            int sample = sums[i];
            if (fade) sample = sample*(int)(count-1-at)/(int)count;
            sample += lead[(voiceAt+at)&2047];
            mixed[at]=std::max(-32768,std::min(32767,sample));
        }
    }
    const bool ok = hgWriteMusic(voiceAt&8191,mixed,count)!=UINT32_MAX;
    voiceAt=(voiceAt+count)&8191;
    return ok;
}
// The mixer runs in two parts of the vertical blank. The sounds first (they are 8 to 24 ms ahead of the
// speaker and cannot wait), then the menu's own handler, then the music (47 ms ahead: it can). All of
// it before the handler took a transition's snapshot past the line it is admitted at whenever a sound
// was playing, and a folder change stood still until the sound had ended.
__attribute__((target("arm"))) static void homeSoundTickVoices() {
    if (!audioPort || lidAsleep || !primed) return;
    const u32 now = hgWriteMusic(0,nullptr,0);
    if (now >= 8192) return;                          // counted by the music's part
    const u32 music = (nextPair-now)&8191;
    if (music>2048 || music<48) return;               // the music's part starts again first
    // From where the sounds were mixed up to, to VoiceLead ahead of the speaker, never past the music.
    // Mixed up to a place the speaker has reached or nearly (a late frame): on from just ahead.
    u32 voiceAhead = (voiceAt-now)&8191;
    for (const auto &v: voices) if ((v.phase>>12) < v.cue.length) {
        const u32 left = voiceAhead>2048 ? 0 : voiceAhead;      // 0: the speaker got there first, a gap
        if (left<voiceLow) voiceLow=left;
        break;
    }
    if (voiceAhead>2048 || voiceAhead<VoiceMargin) { voiceAt=(now+VoiceMargin)&8191; voiceAhead=VoiceMargin; }
    const u32 upTo = std::min<u32>(VoiceLead,music);
    if (upTo>voiceAhead && !homeSoundVoices(upTo-voiceAhead,false)) { ++hgVisit[HV_write_errors]; audioPort=nullptr; }
}
__attribute__((target("arm"), noinline)) static void homeSoundTickMusic() {      // (inlined it became Thumb again, with the hook)
    auto *page = HomePage::pageMusic;
    if (!audioPort || lidAsleep || (!page && musicFile && !produced)) return;
    u32 now = hgWriteMusic(0,nullptr,0);
    if (cursorBefore==now) ++hgVisit[HV_cursor_stalls];
    cursorBefore=now;
    if (now >= 8192) { ++hgVisit[HV_write_errors]; audioPort=nullptr; return; }
    u32 ahead = (nextPair-now)&8191;
    if (!primed || ahead>2048 || ahead<48) {
        if (primed) hgVisit[HV_underruns]=++audioUnderruns;
        nextPair=(now+96)&8191; ahead=96; primed=true;
        voiceAt=nextPair;
    }
    // 1,536 pairs ahead (47 ms, the distance the sound route was proven at): one fill a frame is 547,
    // so a fill that comes a whole frame late still finds sound waiting. 860 left 313 before the next
    // fill: one late frame was an underrun (stage 1b design, S1).
    constexpr u32 Ahead = sizeof(mixed) / sizeof(mixed[0]);
    u32 n=ahead<Ahead ? Ahead-ahead : 0, read=consumed;
    const u32 end=produced;
    u8 lid=lidState;
    int gain=lidGain, fade=endGain;
    const volatile s16 *const clipRing=gamesfx_buf;
    const s32 clipStep=gamesfx_gain_step, clipTo=gamesfx_gain_target, clipFill=gamesfx_fill_ptr;
    s32 clipAt=gamesfx_play_ptr, clipGain=gamesfx_gain_fp;
    const bool clipOn=!page && clipRing && (clipGain>0 || clipStep>0);
    const u32 clipN=clipOn ? gameSfxSoundTimer() : 0;
    u32 clipUsed=0, clipDry=0, clipLoud=0;
    if (!clipOn) { clipPhase=0; clipSounds=false; }
    unsigned i=0;
    const bool away=theme_away;                       // a start took the clip away: the music does not come back in between
    if (lid==LidRunning && !clipOn && !away && !page && fade<0) {       // nearly always: the music, as it is. The same as below, in a fraction of the time
        const s16 *const from=musicQ;
        s16 *to=mixed, *const stop=mixed+n;
        u32 part=fraction;
        // 16,000 of the queue's a second, 32,728 of the speaker's: each is written two or three times (once, where the last refresh began it).
        while (stop-to>=3 && read!=end) {
            const s16 v=from[read&(queueLen-1)]/2;
            *to++=v;
            if ((part+=16000)<32728) { *to++=v; if ((part+=16000)<32728) { *to++=v; part+=16000; } }
            part-=32728; read++;
        }
        fraction=part; i=to-mixed;
        const u32 at=nextPair&2047, straight=std::min<u32>(i,2048-at);
        memcpy(lead+at,mixed,straight*2); memcpy(lead,mixed+straight,(i-straight)*2);
    }
    for (;i<n;i++) {
        int sample = 0;
        if (lid!=LidHeld) {
            if (page) sample=page->next();
            else if (read!=end) {
                sample=musicQ[read&(queueLen-1)]/2;
                fraction+=16000;
                if (fraction>=32728) { fraction-=32728; read++; }
            }
            if (clipOn) {
                for (clipPhase+=512; clipPhase>=clipN; clipPhase-=clipN) {
                    if (clipGain<clipTo) clipGain=std::min(clipGain+clipStep,clipTo);
                    else if (clipGain>clipTo) clipGain=std::max(clipGain-clipStep,clipTo);
                    // An empty ring passes the music untouched, as in the regular menu.
                    clipSounds=clipAt!=clipFill;
                    if (!clipSounds) { ++clipDry; continue; }
                    clipSample=clipRing[clipAt]/2;
                    if (++clipAt>=GAMESFX_BUF_LENGTH) clipAt=0;
                    ++clipUsed;
                    if ((clipGain>>GAMESFX_GAIN_FP)>GAMESFX_GAIN_ONE/4) ++clipLoud;
                }
                if (clipSounds) {
                    const int g=clipGain>>GAMESFX_GAIN_FP;
                    sample=(theme_part(sample,GAMESFX_GAIN_ONE-g)+clipSample*g)>>8;
                } else if (away) sample=theme_part(sample,GAMESFX_GAIN_ONE)>>8;
            }
            else if (away) sample=theme_part(sample,GAMESFX_GAIN_ONE)>>8;
            if (lid==LidEaseOut) {
                sample=sample*gain/LidRamp;
                if (--gain<=0) { gain=0; lid=LidHeld; lidHeldVb=__hg_vblank_count; }
            } else if (lid==LidEaseIn) {
                sample=sample*gain/LidRamp;
                if (++gain>=LidRamp) lid=LidRunning;
            }
        }
        if (fade>=0) { sample=sample*(fade>>4)/(EndRamp>>4); if (s_endRises) { if ((fade+=4)>=EndRamp) { fade=-1; s_endRises=false; } } else if (fade) --fade; }
        lead[(nextPair+i)&2047]=mixed[i]=sample;
    }
    lidState=lid; lidGain=gain; endGain=fade;
    if (clipOn && n) {
        gamesfx_play_ptr=clipAt; gamesfx_gain_fp=clipGain;
        if (clipUsed && !gamesfx_stat_consumed) gamesfx_first_mix_vblank=vblankCount;
        gamesfx_stat_consumed+=clipUsed; gamesfx_stat_dry+=clipDry; gamesfx_stat_loud+=clipLoud;
        if (clipDry) gamesfx_drained=true;
    }
    if (n) {
    if (!page && musicFile && read==end && lid!=LidHeld) ++hgVisit[HV_starved];
    consumed=read;
    // The lowest level counts from the queue's first time at its top (it starts with one piece).
    if (end-read>=queueLen-4096) queueWasFull=true;
    if (musicFile && queueWasFull && end-read<queueLow) queueLow=end-read;
    tailSample=mixed[n-1];
    if (hgWriteMusic(nextPair,mixed,n)==UINT32_MAX) { ++hgVisit[HV_write_errors]; audioPort=nullptr; return; }
    nextPair=(nextPair+n)&8191;
    hgVisit[HV_bursts]=++audioBursts; hgVisit[HV_samples]+=n;
    }
#ifdef HOME_GUEST_HW
    // The mixer's counters in one word of the visit's record (homeGuestRuntime.h, counter 11).
    const auto most = [](u32 v, u32 top) { return v > top ? top : v; };
    hgHwCounter(11, most(hgVisit[HV_underruns], 255) | most(hgVisit[HV_cursor_stalls], 255) << 8 |
                    most(hgVisit[HV_write_errors], 15) << 16 | most(hgVisit[HV_starved], 15) << 20 |
                    (hgVisit[HV_audio_open] ? 1u << 24 : 0) | (hgVisit[HV_music_open] ? 1u << 25 : 0) |
                    most(hgVisit[HV_cues], 63) << 26);
    // Above the layer reading's frames (the low byte, the runtime's): the main loop's longest absence
    // from the music in frames, the queue's lowest level in 64 samples (255 = never under 16,320), and
    // the least the sounds were ahead of the speaker while one played, in 8 pairs (a quarter of a
    // millisecond; 255 = no sound played, 76 = an even frame, under 8 = a late frame cut into a sound).
    extern HomeGuestHwReport hgHwReport;
    hgHwCounter(7, (hgHwReport.counters[7] & 255) | most(feederGap, 255) << 8 | most(queueLow >> 6, 255) << 16 | most(voiceLow >> 3, 255) << 24);
#endif
}
static void homeSoundTick() { homeSoundTickVoices(); homeSoundTickMusic(); }
// The mixer runs, so a title's own sound can be heard: with the music, or without it when it is off.
bool homeSoundMusicPlays() { return audioPort && (musicFile || (ms().dsiMusic==0 && !openStep)); }
// The vertical blank at which the clip's first sample would have been at the speaker, from the sample that is
// there now: what was taken from the ring, less what is written and not yet heard.
u32 homeSoundClipStartVb() {
    const auto ime = REG_IME;
    REG_IME = 0;
    const u32 n = gameSfxSoundTimer(), now = audioPort ? hgWriteMusic(0,nullptr,0) : 8192;
    const u32 ahead = now<8192 ? ((nextPair-now)&8191)*512/n : 0, taken = gamesfx_stat_consumed;
    const u32 start = vblankCount - (u32)(((u64)(taken>ahead ? taken-ahead : 0)*n + 280095/2)/280095);
    REG_IME = ime;
    return start;
}
bool homeSoundLidHeard() { return !audioPort || (primed && lidState==LidRunning); }

#ifdef HOME_GUEST_HW
// The page is lit. Where the top picture was held (the photo stood in its place, or Home was put aside) it is
// written into its blocks first, in a vertical blank: the photo's place is Home's from that frame.
static u16 s_topPlainWas;
static bool s_topPlainKept;
static void topPlain() {
	if (!s_topPlainKept) { s_topPlainWas = *hgScreenWords.plainSub; s_topPlainKept = true; }
	*hgScreenWords.plainSub = d2StrokePlain;
}
void homeTopBackdropKept(u16 colour) { s_topPlainWas = colour; s_topPlainKept = true; }   // what comes back when the photo goes
void homeTopBackdrop(u16 colour) {   // fontHandler.cpp: the top screen's entry 0
	if (hgHwStroke()) { s_topPlainWas = colour; s_topPlainKept = true; *hgScreenWords.plainSub = d2StrokePlain; }
	else *hgScreenWords.plainSub = colour;
}
// The next visit begins inside hgAside: interrupts are off, no layer of either engine is on yet. What the last
// visit left standing must not show under this one's photo.
extern "C" void hgHwAsideBack(void) {
	const int photo = topPhotoCase();
	// This screen is lit: the photo may be smaller than it already (interface 2.7), or comes up from below. The
	// plain colour the loader has there stays; Home's own comes back with Home's picture.
	if (photo) {
		if (!s_topPlainKept) { s_topPlainWas = hgAsideTopColour; s_topPlainKept = true; }
		*hgScreenWords.plainSub = d2StrokePlain;
	} else BG_PALETTE[0] = hgAsideLowColour;
	d2AsideBack(photo);
	if (photo == 2) for (int i = 0; i < 128; ++i) OAM_SUB[i * 4] = 0x0200;   // plain until the photo comes up from below
}
#if HG_SAYS_ABI_MINOR >= 6
static volatile bool s_waitOver;             // the page is ready: the waiting card goes back to its place (visitTick)
static volatile int s_waitLift, s_waitTicks;
#endif
#if HG_SAYS_ABI_MINOR >= 9
// THE PAGE AT ONCE (interface 2.9, section 6f). At the later visits of a session a picture of this page stands on its screen, by
// the loader's hand, long before Home is read. The page is built behind it as ever and takes its place in one vertical blank
// (hgVBlankHook). The picture is made here, of the page at rest: at the first visit, and again when the page is another than the one
// that was kept. Until that is known nothing on the page moves by itself, so that the two are the same.
volatile bool homePageStill;                 // (menuHome.h)
static volatile bool s_pageOver;             // the page is complete: its picture gives way at the next vertical blank
static struct { int pass, tries, row; u32 sum, was; } s_keep;
static void pageKeepEnd() { homePageStill = false; d2PageEnd(); }
static bool pageKeep(u32 first, u32 rows, u32 dots) {
	hgHwLeaveHold(true);                     // interrupts go on in the loader's waits: no exit out of the middle of it
	const bool done = !reinterpret_cast<HomeGuestPageKeep>(hgBoot()->pageKeep)(first, rows, dots);
	hgHwLeaveHold(false);
	return done;
}
// A piece of the work, some lines long. The first pass says whether it is the page that was kept; if not, the second one writes it,
// and it counts only if both saw the same.
static void pageKeepStep() {
	if (!homePageStill) return;
	if (hgHwVisitClosing()) { pageKeepEnd(); return; }
	if (!s_keep.pass) {
		const int begun = d2PageBegin();
		if (!begun && ++s_keep.tries < 30) return;
		if (begun <= 0) {
			if (hgBoot()->pageSum) pageKeep(0, 0, 0);     // nobody knows whether it is the page any more
			pageKeepEnd();
			return;
		}
		s_keep.pass = 1;
	}
	const u16 *dots = d2PageDots(s_keep.row, s_keep.sum);
	if (s_keep.pass == 2 && !pageKeep(s_keep.row, D2PageRows, (u32)dots)) { pageKeepEnd(); return; }
	if ((s_keep.row += D2PageRows) < (int)HGA_PAGE_ROWS) return;
	const u32 sum = hgaPageNumber(s_keep.sum, navLibraryRecent() || !navLibraryEnabled() ? HGA_PAGE_BACK : 0);   // (where B is the game's: the hook below)
	if (s_keep.pass == 1 && sum != hgBoot()->pageSum) { s_keep = {2, 0, 0, 0, sum}; return; }
	if (s_keep.pass == 2) pageKeep(sum == s_keep.was ? HGA_PAGE_ROWS : 0, 0, sum == s_keep.was ? sum : 0);
	pageKeepEnd();
}
static void pageTakesOver() {
	s_pageOver = true;
	while (hgHwPageStands() && !hgHwVisitClosing()) swiWaitForVBlank();
}
#endif
// Before something is written ahead of the beam: a blank that still has some lines when the menu's own work in it is done. That can take all of one (its
// first whole picture for the upper screen: 60 lines): the step that began after it showed the game's picture at full size in rows 6 to 11.
static void waitForRoomInBlank() {
	int tries = 4;
	do swiWaitForVBlank(); while ((REG_VCOUNT < 192 || REG_VCOUNT > 255) && --tries);
}
#if QUICK_SWAP
void menuHomePlain(bool on) { if (on) topPlain(); else if (s_topPlainKept) { *hgScreenWords.plainSub = s_topPlainWas; s_topPlainKept = false; } }
#endif
static volatile bool s_asideDue;
#if QUICK_SWAP
// ONE TAP: the game's lower picture (or the plain colour, where there is none) goes over into Home's page in its place, while the upper one goes on to the card and Home's
// own comes up around it. The same first part as with two taps: a second one counts at any moment of it, and what stands then goes over into the choice's page.
// 1 done, 0 nothing was begun (the page slides, as before), -1 it ended otherwise and is seen to.
void homeMenuChoiceEnds();
// false: it could not open, and Home's page comes as after one tap.
static bool choiceOpens() {
	quickSwapRun();
	if (quickSwapRefused() && !s_leaving && !s_asideDue) { hgHwVisitOpen(); return false; }
	homeMenuChoiceEnds(); return true;
}
static int crossesOver() {
	if (topPhotoCase() != 1) return 0;
	int is = 0;
	for (int i = 0; i < 3 && !(is = d2PageBegin()); ++i) swiWaitForVBlank();
	if (is <= 0) { d2PageEnd(); if (d2LeafStands()) { d2LeafEnd(); d2BaseAgain(); } return 0; }
	if (!d2LeafStands()) d2LeafPlain();
	hgHwStrokeUpperTo(4096);
	// Home's page is made once, while the photo is on its way: made anew in every step it took a refresh each time, and two as soon as the upper picture had work as well.
	std::unique_ptr<u16[]> page(new (std::nothrow) u16[256 * 192]);
	for (int y = 0; page && y < 192 && !quickSwapWanted() && !hgHwVisitClosing(); y += D2PageRows) d2PageLay(page.get() + y * 256, y);
	constexpr int Steps = 4;
	int low = 0, above = 0;
	bool home = false;
	while (!home || above < Steps) {
		if (hgHwVisitClosing()) {
			d2PageEnd();
			if (!home) { for (int i = 0; i < D2CrossSteps; ++i) { swiWaitForVBlank(); d2CrossStep(nullptr, i); } d2LeafEnd(); }
			return -1;
		}
		if (quickSwapWanted()) {
			d2PageEnd(); page.reset();
			if (above) { waitForRoomInBlank(); topSpritesDevelop(Steps - 1, Steps); return 1; }      // Home's upper picture has begun to come: it is finished at once, and the choice opens from there (menuHomeOpenIt)
			return choiceOpens() ? -1 : 0;
		}
		const bool comes = above < Steps && (above || (hgHwStrokeUpper() >= 4096 && !s_waitLift));
		const bool ready = page && low < D2CrossSteps - 2;           // (the last two lay it down as it is by now)
		if (comes || ready || low == D2CrossSteps) waitForRoomInBlank();      // (without it the page's own steps go on behind the beam, a refresh each)
		if (low == D2CrossSteps && !home) {
			const auto ime = REG_IME; REG_IME = 0;
			home = !hgHwVisitClosing() && d2CrossHome();
			if (home) hgHwStrokeLowerIs();
			REG_IME = ime;
		}
		if (comes) {
			if (!above) {
				const auto ime = REG_IME; REG_IME = 0;
				const bool ours = !hgHwVisitClosing(); if (ours) hgHwPhotoReleased();
				REG_IME = ime;
				if (!ours) continue;
			}
			topSpritesDevelop(above++, Steps);
		}
		if (low < D2CrossSteps) d2CrossStep(ready ? page.get() : nullptr, low++);
	}
	d2PageEnd();
	return 1;
}
#endif
static bool s_openDue;
static volatile bool s_landDue;
#if QUICK_SWAP
// B in the choice, or the loader's no: the row. For the game that was refused it is put on that one's tile first, unseen (the browse loop: homeMenuLandTake).
void homeMenuChoiceEnds() { if (quickSwapHomes() && !quickSwapLandOn().empty()) s_landDue = s_openDue = true; else quickSwapToRow(); }
#endif
static void menuHomeOpenIt() {
#if HG_SAYS_ABI_MINOR >= 6
	s_waitOver = true;
#if QUICK_SWAP
	if (quickSwapHomes()) { quickSwapToRow(); return; }
	// (each of these may end with B to the row, after the held game was closed: the row is landed and dressed here, so it comes at once)
	if (quickSwapWanted() && !hgHwVisitClosing() && choiceOpens()) return;
#endif
	if (topSpritesHeld() && hgHwStroke()) {
		// THE STROKE: the game's picture shrinks to the card as its twelve sprites over the plain colour while
		// Home's page rises on the other screen; the vertical blank moves both (visitTick). At its end
		// Home's top picture, with the same card in it, takes the photo's place.
#if QUICK_SWAP
		// POWER is down again: the second tap of two, not counted yet. Home's page does not begin, only to go down again. (Nobody waits for a single tap.)
		while (!quickSwapWanted() && !hgHwVisitClosing() && hgServicePowerDown()) swiWaitForVBlank();
		if (quickSwapWanted() && !hgHwVisitClosing() && choiceOpens()) return;
#endif
		topPlain();
#if QUICK_SWAP
		const int crossed = crossesOver();
		if (crossed < 0) return;
		if (!crossed) {
#endif
		hgHwVisitOpen();
		while (hgHwStrokeUpper() < 4096 || s_waitLift) {
			if (hgHwVisitClosing()) return;    // turned round: the put-aside goes on from here (menuHomeAside)
#if QUICK_SWAP
			if (quickSwapWanted() && choiceOpens()) return;
#endif
			swiWaitForVBlank();
#if HG_SAYS_ABI_MINOR >= 9
			pageKeepStep();
#endif
		}
		// The sprites fade in the paper on each refresh. Only the centre
		// of the photo needs four passes through the pixel mixer.
		constexpr int Steps = 4;
		for (int step = 0; step < Steps && !hgHwVisitClosing(); ++step) {
			waitForRoomInBlank();
			if (!step) {
				const auto ime = REG_IME;
				REG_IME = 0;
				const bool ours = !hgHwVisitClosing();
				if (ours) hgHwPhotoReleased();     // no pose is written from here on
				REG_IME = ime;
				if (!ours) return;
			}
#if QUICK_SWAP
			if (step && quickSwapWanted()) step = Steps - 1;      // the second tap is known only now (below): the picture is finished at once (the first step puts all of it up)
#endif
			topSpritesDevelop(step, Steps);
		}
#if QUICK_SWAP
		}
#endif
	} else
#endif
	hgHwVisitOpen();
	if (topSpritesHeld()) {
		waitForRoomInBlank();
		const auto ime = REG_IME;
		REG_IME = 0;
		if (!(hgHwStroke() && hgHwVisitClosing() && hgHwStrokeUpperOn())) {
			hgHwPhotoReleased();
			topSpritesRelease();
			if (s_topPlainKept) { *hgScreenWords.plainSub = s_topPlainWas; s_topPlainKept = false; }
		}
		REG_IME = ime;
	}
#if QUICK_SWAP
	// A second tap whose press came before this visit and whose end came after its start: nobody could say that it was on its way, and it is counted some
	// refreshes late. The choice does not wait for the page to be kept and the music to be read as well: ten refreshes with nothing below.
	if (quickSwapWanted() && !hgHwVisitClosing()) choiceOpens();
#endif
}
static void menuHomeOpen() {
#if HG_SAYS_ABI_MINOR >= 9
	pageTakesOver();
#if QUICK_SWAP
	if (quickSwapWanted()) hgServicePageOver();      // the choice opens at once, and what was pressed meanwhile is for it
#endif
	menuHomeOpenIt();
	while (homePageStill) pageKeepStep();
	hgServicePageOver();                   // what was pressed while the picture stood has its turn
#else
	menuHomeOpenIt();
#endif
}
#endif
#ifdef HOME_GUEST_HW
static void homeSoundPrepare();
// From here on the strokes are over a colour of the theme's own: the leading one of Home's page, which comes up over it
// (the average of the top picture, as it was, is a grey that is nowhere in a picture of black, red and white). Until the
// theme is read they are over the one the loader has there: the light blue it finds in this image, or what was said here
// at an earlier visit.
static void strokePlainOfTheme() {
	static bool done;
	if (done || ms().macroMode) return;
	done = true;
	const u16 colour = d2BaseLeading();
	if (colour == d2StrokePlain && !hgReopened()) return;
	d2StrokePlainIs(colour);
#if HG_SAYS_ABI_MINOR >= 9
	if (hgBoot()->pageKeep) pageKeep(HGA_PAGE_PLAIN, 0, 0x8000u | colour);
#endif
}
// The page stands complete, out of sight: a visit lights it, a hidden one (interface 2.7) puts Home aside as it is,
// with its sounds read, and the first tap finds it like every later one.
static void menuHomeShow() {
	if (!hgHwPreparing()) { menuHomeOpen(); strokePlainOfTheme(); return; }
	strokePlainOfTheme();
	homeSoundPrepare();
	navInputLidClose();
	s_asideDue = true;                     // the browse loop's next pass (menuHomeAside)
	hgHwVisitCloseAside(s_detail);
}
#endif
static bool s_pageReady;
bool homeMenuPreparing() { return !s_pageReady; }
bool homeMenuSaveLost() { const auto *b = hgBoot(); return b && !s_closed && (b->flags & HGA_BOOT_SAVE_LOST); }
static bool s_lostSaid;
bool homeMenuSaveLostDue() { return !s_lostSaid && s_pageReady && !s_openDue && !s_asideDue && !s_leaving && homeMenuSaveLost(); }
bool homeMenuSaveLostTake() { return homeMenuSaveLostDue() && (s_lostSaid = true); }
void homeMenuPageReady()
{
	if (s_pageReady) return;
	mark(MARK_ROW);
	// currentBg/title ownership alone does not compose the page. Pump the
	// real main-thread producers, then wait for their VBlank commits and
	// the footer's own selection/ink settling state before freezing bases.
	// At least one complete menu VBlank also draws the installed icon row.
#if defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 6
	{ extern void homeCardStand(); homeCardStand(); }   // the held game's tile: its card is in the top picture before the page is lit
#endif
	do {
		navBottomBgService();
		navFooterService(true); // prime final words/ink while this new page is hidden
		swiWaitForVBlank();
	} while (tex().bgMainCommitQueued() || tex().bgSubCommitQueued() || !navFooterCommitted());
	mark(MARK_READY);
	hgSpareMemory();
	s_pageReady = true;
#ifdef HOME_GUEST_HW
	// The page stood complete behind full black. The menu's own start-up fade is over as far as this
	// visit goes (nobody saw it); one VBlank for its handler to say so, then the visit's fade brings
	// the picture up. B or POWER during it turns it round (hgHwVisitClose).
	ClearBrightness();
	hgHwMenuBright[0] = hgHwMenuBright[1] = 0;
#if HG_SAYS_ABI_MINOR >= 6
	// On the held game's tile first, as a kept Home comes back (the browse loop: fileBrowse.cpp at
	// homeMenuLandTake), then lit.
	if (!s_heldSelection && !hgReopened()) { s_landDue = true; s_openDue = true; }
	else
#endif
	menuHomeShow();
	// No wait for the fade here: the browser reads the buttons while the picture comes up. A press that
	// began during a wait was never seen as a press (emulator run v20: the first RIGHT after the tap was
	// lost, the picture being 6 frames later under the hardware session's loader than in the bring-up).
#else
	hgVideoBeginEntry();
	hgVideoStartPresenter();
	// No browse mutation or navigation during the stroke. The VBlank key
	// sampler continues to accept B/POWER reversal throughout these waits.
	while (hgVideoMotionBusy()) swiWaitForVBlank();
#endif
#ifdef HOME_GUEST_HW
	if (hgHwPreparing()) return;
#endif
	if (!s_leaving) homeSoundOpen();
}
#ifdef HOME_GUEST_HW
// The hidden visit has no port to the speaker: the cues and the music's file are made ready all the same, piece by
// piece, as long as there is time; the rest follows after the first tap.
static void homeSoundPrepare() {
	audioOpened = true;
	audioPort = nullptr;
	openStep = 1;
	while (openStep && hgHwVisitFrame() < HGA_HW_PREPARE_FRAMES * 2 / 3) homeSoundOpenStep();
#if QUICK_SWAP
	while (hgHwVisitFrame() < HGA_HW_PREPARE_FRAMES * 2 / 3 && quickSwapReady()) {}      // the choice between the open games, too
#endif
}
#endif

#ifdef HOME_GUEST_HW
// ---- The lid in a hardware visit whose loader leaves it to Home (HGA_BOOT_LID_SLEEP) ----------------
// customSleep() (main.cpp) runs as in the regular menu: the page fades to black, the music holds its
// place, nothing pressed while shut acts, the page comes back as it was. Its waiting loop is the one
// request below; the loader switches the amplifier and the backlights.
static volatile bool s_lidOurs, s_lidHeld;   // s_lidHeld: the vertical blank's own key sample shows the lid shut
static u32 s_lidSleeps, s_lidFrames, s_lidNotSwitched;
// The loader knows a Home that stays. homeMenuGiveUp: from its yes on the game is over, whatever happens to Home.
bool homeMenuCanStay()
{
	return homeMenuSwitchAvailable() && (hgBoot()->flags & HGA_BOOT_STAYS) && s_lidOurs;
}
bool homeMenuGiveUp()
{
	if (!homeMenuCanStay() || !homeMenuEnd(nullptr, true)) return false;
	navTransitionLabel(tex().selectionActionImage(0), tex().selectionActionImage(static_cast<int>(NavSelectionAction::Play)));   // Resume, in the row kept for UP and DOWN
	for (int i = 0; i < 3; ++i) swiWaitForVBlank();   // the loader reads the record at a vertical blank, and it stands for two of them
	return true;
}

// Asked on every pass of the main loop, so it reads the hook's flag and no key sample of its own:
// a sample is a call into the loader, and one a pass made every folder load most of a second longer.
bool menuHomeLidShut() { return s_lidOurs && s_lidHeld && s_vblankArmed && s_menuVBlank && !s_leaving; }

void homeSoundLidPause() {
	const auto ime = REG_IME;
	REG_IME = 0;
	if (lidState == LidRunning) { lidGain = LidRamp; lidState = LidEaseOut; }
	else if (lidState == LidEaseIn) lidState = LidEaseOut;      // an ease-in turns round where it is
	REG_IME = ime;
}

// The music has held for as long as its written lead takes to play, and no sound is still playing.
bool homeSoundLidSilent() {
	if (!audioPort || !primed) return true;
	for (const auto &v: voices) if ((v.phase>>12) < v.cue.length) return false;
	if (musicFile && !produced) return true;
	return lidState == LidHeld && __hg_vblank_count - lidHeldVb >= 4;
}

void homeSoundLidResume() {
	if (!ms().dsiMusic && musicFile) return;   // turned off on "Your DSi" while it played: it holds its place
	const auto ime = REG_IME;
	REG_IME = 0;
	if (lidState == LidHeld) { lidGain = 0; lidState = LidEaseIn; }
	else if (lidState == LidEaseOut) lidState = LidEaseIn;      // opened before the ease had finished
	feederSeen = 0;   // the record's "longest absence" is the main loop's while it ran, not the sleep (console, second kit: 255)
	REG_IME = ime;
}

#ifdef WIDE_TILES
// "Your DSi": the music goes and comes as at the lid; one that was off since Home opened is opened now, its first samples with it.
void themeLiveMusic() {
	if (!ms().dsiMusic) { homeSoundLidPause(); return; }
	if (audioPort && !musicFile && !openStep) openStep = 5;
	homeSoundLidResume();
}
#endif

static void lidIdle(void) { swiWaitForVBlank(); }

// The console shut with Home up. Comes back when the lid is open again; the game stays held.
void menuHomeLidSleep() {
	{   // The port is the loader's from here: not one call, also no question for its position.
		const auto ime = REG_IME;
		REG_IME = 0;
		lidAsleep = true;
		for (auto &v: voices) v.cue.length = 0;   // a sound cut by the 60 frames' limit does not go on at opening
		REG_IME = ime;
	}
	for (unsigned asked = 0; asked < 64; asked++) {
		uint32_t frames = 0;
		const uint32_t status = hgSdLidSleep(&frames, lidIdle);
		if (status != HGA_SD_OK && status != HGA_SD_BUSY_TIMEOUT) {
			// No such service (never with the boot flag): shut and black by Home alone until it opens.
			u16 held = 0;
			do { swiWaitForVBlank(); ++frames; hgServiceKeys(&held, nullptr); } while (held & HGA_KEY_LID);
		}
		if (frames) {
			++s_lidSleeps;
			s_lidFrames += frames;
			if (status != HGA_SD_OK) ++s_lidNotSwitched;
			hgHwLidCount(s_lidSleeps, s_lidFrames, s_lidNotSwitched);
		}
		// The answer comes with a fresh key sample. Shut again by now: again (a request with the lid
		// open comes back at once and switches nothing).
		u16 held = 0;
		swiWaitForVBlank();
		hgServiceKeys(&held, nullptr);
		if (!(held & HGA_KEY_LID)) break;
	}
	const auto ime = REG_IME;
	REG_IME = 0;
	lidAsleep = false;
	primed = false;                 // the mixer starts again just ahead of the speaker, no underrun counted
	cursorBefore = UINT32_MAX;
	REG_IME = ime;
}
#endif

// Leaving. The processor clears each played sample, so the music only gets a short fade from its last
// written value; a sound still playing fades out from the place it was mixed up to.
static void homeSoundClose() {
	if (!audioPort || !primed) return;
	const u32 now = hgWriteMusic(0,nullptr,0);
	const u32 voiceAhead = (voiceAt-now)&8191;
	if (now<8192 && voiceAhead>=VoiceMargin/2 && voiceAhead+128<=((nextPair-now)&8191)) homeSoundVoices(128,true);
	for (int i=0;i<128;i++) mixed[i]=(tailSample*(127-i))>>7;
	hgWriteMusic(nextPair,mixed,128);
	audioPort=nullptr;
}

#ifdef HOME_GUEST_HW
#endif
bool homeQuestionTap();                  // fileBrowse.cpp: "Switch games?" or "Close game?" stands over the row; true: the tap is its answer
// The rows Home can be put aside from as it stands: with the library every one, since it comes back on the held game in
// "Recently played" where the row has not got it (homeMenuLandInRecent). Without it only the one it opened on.
static bool keptHere(void) { return s_atOpenedView || navLibraryEnabled(); }
static bool atTopLevel(void)
{
	if (s_closed) return false;            // no game to go back to: B is the menu's
	const unsigned ctx = navArbiterContext();
	return keptHere() && !showdialogbox && movingApp == -1 &&
	       (ctx == NavArb::CtxHome || ctx == NavArb::CtxBrowse || ctx == NavArb::CtxRecent);
}
// B is the menu's own, out of a folder and up, until nothing is left to go back to but the game: in "Recently played".
// A theme without the two rows has only the row Home opened on.
static bool backIsGame(void) { return (navLibraryRecent() || !navLibraryEnabled()) && atTopLevel(); }

#ifdef HOME_GUEST_HW
static volatile bool s_earlyWatch;   // from the visit's first moment until the hook below is armed
#if HG_SAYS_ABI_MINOR >= 6
// THE CARD WAITS. A Home that has to start anew (nothing was kept: a game whose start had no moment for the hidden
// visit, POWER in the middle of a question) reads for most of a second while the photo stands as the card. It floats
// meanwhile, and is back on its place before Home's own picture comes up around it (menuHomeOpen).
static int waitLift(int t) {             // dots above its place: a slow swing, 96 frames, six dots up and down
	const int half = (t % 96) % 48, wave = half * (48 - half) * 64 / 9;          // 0..4096
	const int most = std::min(t, 12) * 6, q = (wave * most / 12 + 2048) >> 12;
	return (t % 96) < 48 ? q : -q;
}
static int waitStep() {
	if (hgHwStrokeUpperRests() && !s_waitOver && !hgHwVisitClosing()) return s_waitLift = waitLift(std::max(0, ++s_waitTicks - 30));      // (a kept Home is there before: the card only lies there)
	s_waitTicks = 0;
	if (s_waitLift) s_waitLift = s_waitLift + (s_waitLift > 0 ? -1 : 1);
	return s_waitLift;
}
#endif
// First in the blank, before the menu's own work: the held game's picture on its way. That work can take a blank and more (Home's first ones bring its icons
// and its upper picture back), and the twelve sprites changed places while the beam was among them: white dots along their seams, in a row of the picture.
static bool s_visitMoved;
static void visitMoves() {
#if QUICK_SWAP
	// The game's picture on its way out does not wait for Home to be ready, only for a second tap that is under way.
	if (hgHwStrokeUpperAsks() && !quickSwapMayCome() && !hgServicePowerDown() && !hgServicePowerTaps()) hgHwStrokeUpperTo(4096);
#endif
	hgHwVisitTick();
#if HG_SAYS_ABI_MINOR >= 6
	if (hgHwStroke() && hgHwStrokeUpperOn()) topSpritesPose(hgHwStrokeUpper(), waitStep() - quickSwapDrop());
#endif
	s_visitMoved = true;
}
static void visitTick() {
	if (!s_visitMoved) visitMoves();
	s_visitMoved = false;
	if (const int gone = hgHwVisitPaperGone()) d2Melt(gone);     // Close or Switch: into the colour that follows
#if HG_SAYS_ABI_MINOR >= 6
	// The lower page over the plain colour (d2Slide), the photo between the whole screen and the card.
	const bool stroke = hgHwStroke();
	const int dy = stroke ? hgHwStrokeDown() : 0;
#if QUICK_SWAP
	const int choice = quickSwapBlank(dy);      // the choice has both screens, or (on the way back) the lower one
	if (choice == 2) return;
#else
	constexpr int choice = 0;
#endif
	const bool photo = stroke && hgHwStrokeUpperOn(), bottom = stroke && topPhotoCase() == 2;
	if (bottom && !choice) d2Photo(photo ? hgHwStrokeUpper() : -1, dy);
#if HG_SAYS_ABI_MINOR >= 9
	if (hgHwPageStands()) hgHwPageDown(); else
#endif
	if (!choice && d2Slide(dy)) hgHwStrokeLowerSlid(dy == 192);
	if (!photo) topSpritesDevelopTick();   // choice == 1 still leaves the upper screen to Home
	if (bottom && !choice) d2PhotoCopy();
#endif
}
#endif

#if HOME_WRITES
// A change on the card is seen through before the game goes on; the way back is taken in the refresh after it.
bool navFileOpsUnderway();
static bool cardFirst(bool tap) { if (!navFileOpsUnderway() && !hgSdUnfinished()) return false; if (tap && !s_resumeSelected) s_tapWaits = true; s_resumeSelected = true; return true; }
#else
static constexpr bool cardFirst(bool) { return false; }
#endif
#ifdef HOME_GUEST_HW
// With a loader that keeps Home (interface 2.6) and Home at its top level, the exit is "aside": the first thread takes it at its
// next pass (menuHomeAside), and the next tap finds Home as it is. s_leaving is taken back: the vertical blank goes on running
// the menu under the fade (the first thread waits on the menu's own frame count and would never come round otherwise); the pad
// is nobody's from this frame on, and no key is read here again.
#if QUICK_SWAP
// THE WAY BACK BY THE CAMERA (homeWayBack.cpp). From Home at rest on its top level nothing is given up before the game's picture is whole: until then a second tap turns it round
// into quick swap. 1: a tap set it off, 2: A or B did.
static volatile u8 s_way;
static volatile bool s_wayTurns;
static bool wayFree() {
	return s_pageReady && atTopLevel() && hgAsideAllowed() && topPhotoCase() == 1 && !topSpritesHeld() && !quickSwapUp() && !quickSwapWanted() && !gamePreviewOwnsTopScreen()
		&& hgHwStroke() && !hgHwStrokeUpperOn() && !hgHwVisitClosing() && !hgHwVisitMoving() && hgHwStrokeLower() == 4096;
}
#endif
static bool asideBack()
{
	if (!s_pageReady || !atTopLevel() || !hgAsideAllowed()) return false;
	s_asideDue = true;
	s_leaving = false;
	navInputLidClose();
	hgHwVisitCloseAside(s_detail);
	return true;
}
// Back to the game before Home reads the pad itself: with the picture of its page as long as that stands, with the page once it
// has taken over, and black where neither is there.
#if QUICK_SWAP
void menuHomeLeftFrom(u32 bits);
static void tapAnswered();
#endif
static void earlyBack(u32 why, bool byTap = true)
{
	s_leaving = true;
	s_detail |= why;
#if QUICK_SWAP
	if (!byTap) tapAnswered();                                            // a key after them: the taps before it are done with
	else if (why == MENU_HOME_KEY) menuHomeLeftFrom(HGA_HW_REPORT_HOME);      // another tap right after it is not lost
#endif
#if HG_SAYS_ABI_MINOR >= 9
	if (why == MENU_HOME_KEY && (hgHwPageStands() ? hgHwVisitCloseEarly(s_detail) : asideBack())) return;
#endif
	hgHwVisitClose(HGA_EXIT_RESUME, s_detail);
}
#endif

#if QUICK_SWAP
// From where a tap ends the visit (homeGuestAbi.h HGA_HW_REPORT_HOME): another one within 36 opens the choice, or is the second half of the one that closed it. 0: left by something else. With the number of that tap: one more, and it was a double one.
void menuHomeLeftFrom(u32 bits) { volatile u32 &said = const_cast<HomeGuestBoot *>(hgBoot())->report.reserved[1]; said = (said & (HGA_HW_REPORT_SCROLL_MEASURED | HGA_HW_REPORT_SCROLL_UNKNOWN)) | bits | (bits ? HGA_HW_REPORT_TAPS(s_homeInput.powerTaps) : said & 0xFFFF0000); }
static void tapAnswered() { volatile u32 &said = const_cast<HomeGuestBoot *>(hgBoot())->report.reserved[1]; said = (said & 0xFFFF) | s_homeInput.powerTaps << 16; }
#endif

extern "C" void hgVBlankHook(void)
{
	HomeGuestKeys keys;
#ifdef HOME_GUEST_HW
#if HG_SAYS_ABI_MINOR >= 9
	// Ahead of the beam, so before all else; the menu's own work of this blank waits for the next one.
	const bool over = s_pageOver && hgHwPageStands() && !hgHwVisitClosing();
	if (over) {
		d2PageOver();
		hgHwPageOver();
	}
	if (s_earlyWatch && !s_leaving && hgServicePageBack(!QUICK_SWAP)) {
#if QUICK_SWAP
		if (hgServiceKeySample(&keys)) hgaHomeResume(&s_homeInput, &keys);      // how many taps there have been until now: tap, tap, B went into the game and came back with quick swap
#endif
		earlyBack(MENU_HOME_KEY, !QUICK_SWAP);
	}
#else
	constexpr bool over = false;
#endif
	// The lid and POWER from Home's first vertical blank, long before its page exists: the supervisor
	// counts 60 blanks from the tap itself and then ends the visit as a fault does (interface 2.5,
	// section 6c). Nothing is shown yet, so the close is the exit at the next point with no card request open.
	const bool hidden = hgHwPreparing();       // nothing held or tapped now is meant for Home (interface 2.7)
	if (hidden) handScene();
	if (s_earlyWatch && !hidden && !s_vblankArmed && !s_leaving && hgServiceKeySample(&keys)) {
		// (The lid only when it is not Home's: then Home sleeps once its page stands, menuHomeLidSleep.)
		const bool lid = (keys.held & HGA_KEY_LID) != 0 && !s_lidOurs;
#if QUICK_SWAP
		quickSwapAsked(keys.reserved0);
		const u32 taps = s_homeInput.powerTaps;
		const bool back = hgaHomeResume(&s_homeInput, &keys);
		// (Home is read from the card and the picture of its page stands: a tap that came while the loader was still at it was the second of two, one from much later leads back)
		const bool late = hgHwPageStands() && __hg_vblank_count > 39;      // (as quickSwapPress: 48 between two taps, less what lies before the visit. It was 12: the second of two went back to the game)
		if (!lid && back && !late && s_homeInput.powerTaps != taps) { quickSwapEarly(); tapAnswered(); }      // the second one: the choice opens as soon as Home can show it
		else if (lid || back) earlyBack(lid ? MENU_HOME_LID : MENU_HOME_KEY);
#else
		if (lid || hgaHomeResume(&s_homeInput, &keys)) earlyBack(lid ? MENU_HOME_LID : MENU_HOME_KEY);
#endif
	}
#endif
#ifndef HOME_GUEST_HW
	constexpr bool hidden = false;
#endif
	if (s_vblankArmed && !hidden && !s_leaving && !s_asideDue && hgServiceKeySample(&keys)) {
#if QUICK_SWAP && defined(HOME_GUEST_HW)
		quickSwapAsked(keys.reserved0);
#endif
		const u16 held = keys.held;
		const u16 down = held & ~s_vblankHeld;
		s_vblankHeld = held;
#if QUICK_SWAP && defined(HOME_GUEST_HW)
		// The pen on a card: Home's own reader has it (hgService.c), in every game. Only its coming down counts, from Home's first page on.
		static bool penWas;
		const bool penIs = hgServicePenDown();
		u32 penCame = 0;
		if (touchPosition at; penIs && !penWas && touchRead(&at)) penCame = 0x10000u | u32(at.py) << 8 | at.px;
		penWas = penIs;
#endif
		// A sheet gives the pad back in the refresh of its own B, and this reading of the pad can be a refresh or two
		// behind the menu's: B is Home's only where the row had the pad well before it went down.
		static u8 topFor;
		const bool topStood = topFor > 3;
		topFor = !backIsGame() ? 0 : topStood ? topFor : topFor + 1;
        const u32 vb=__hg_vblank_count;
        if (held & (KEY_LEFT|KEY_RIGHT|KEY_UP|KEY_DOWN)) {
            if (held & (KEY_LEFT|KEY_RIGHT)) ++hgVisit[HV_horizontal];
            if (held & (KEY_UP|KEY_DOWN)) ++hgVisit[HV_vertical];
            if (vb>hgVisit[HV_move_until]) ++hgVisit[HV_moves];
            hgVisit[HV_move_until]=vb+12;
        }
        if (vb<=hgVisit[HV_move_until]) ++hgVisit[HV_motion_ticks];
		// POWER/Home tap is a resume signal across menu contexts. B retains
		// the pre-existing arbiter behavior; this checkpoint does not redesign it.
#ifdef HOME_GUEST_HW
		// The lid closes with Home up. A loader that leaves the lid to Home (HGA_BOOT_LID_SLEEP): Home
		// sleeps and comes back where it was (menuHomeLidSleep, from the main loop), and nothing held
		// while shut acts. Any other loader: back to the game, which sleeps by itself as always.
		const bool lidHold = s_lidOurs && (held & HGA_KEY_LID) != 0;
		s_lidHeld = lidHold;
		const bool lidShut = !s_lidOurs && (held & HGA_KEY_LID) != 0;
		if (lidShut) s_detail |= MENU_HOME_LID;
#else
		const bool lidHold = false, lidShut = false;
#endif
#ifdef HOME_GUEST_HW
		if (s_closed) {      // nothing is held: POWER is answered as in the menu, and the keys that open Home do nothing
			const u32 taps = s_homeInput.powerTaps;
			if (!lidHold) hgaHomeResume(&s_homeInput, &keys);
#if QUICK_SWAP
			if (s_homeInput.powerTaps != taps && (quickSwapUp() || (!showdialogbox && movingApp == -1)) && quickSwapPower()) {} else      // others wait: two taps open the choice
#endif
			if (s_homeInput.powerTaps != taps) {
				s_powerAfter = true;
#if MENU_POWER_TAP_REPLY
				powerReplyTapped();
#endif
			}
		}
		const u32 tapsWere = s_homeInput.powerTaps;
		const bool tap = !s_closed && !lidHold && hgaHomeResume(&s_homeInput, &keys);
#else
		const u32 tapsWere = s_homeInput.powerTaps;
		const bool tap = !lidHold && hgaHomeResume(&s_homeInput, &keys);
#endif
		if (lidHold) {
#if QUICK_SWAP
#ifdef HOME_GUEST_HW
		} else if (s_way && !s_wayTurns) {
			if (tap && s_way == 1 && quickSwapFromRow()) s_wayTurns = true;
#endif
		// (With the choice up or on its way a tap is always the choice's: Home behind it may still be settling, and the tap was swallowed there)
		} else if (!lidShut && quickSwapPress(down, tap && (quickSwapUp() || quickSwapWanted() || !s_pageReady || atTopLevel()), penCame, (held & ~HGA_KEY_TOUCH) == HGA_KEY_X)) {      // (in a DSi game that bit says nothing: its touch chip leaves it down for good)
			// Answered: the loader need not count to 60 and end Home (homeGuestAbi.h section 6c, the forced return).
			if (tap) tapAnswered();
		// Two taps, and Home is still here: the first one waits for the end of a change on the card, or both came between two looks. The choice opens.
		// (The second one was nobody's: it counted neither here nor, since Home did not say that a tap had ended it, in the loader.)
		} else if (tap && !lidShut && (s_tapWaits || s_homeInput.powerTaps - tapsWere == 2) && s_pageReady && atTopLevel() && quickSwapFromRow()) {
			s_tapWaits = s_resumeSelected = s_anew = false;
			tapAnswered();
#endif
#ifdef HOME_GUEST_HW
		} else if (tap && !lidShut && s_pageReady && keptHere() && hgAsideAllowed() && homeQuestionTap()) {
#endif
		} else if ((lidShut || s_resumeSelected || tap || ((down & KEY_B) && topStood && backIsGame() && !navKeyCatcherBusyBut(KEY_B))) && !cardFirst(tap)) {
#if QUICK_SWAP && defined(HOME_GUEST_HW)
			if (!lidShut && wayFree()) { s_way = s_tapWaits || (tap && !s_resumeSelected) ? 1 : 2; s_tapWaits = s_resumeSelected = false; }
			else {
#endif
			s_leaving = true;
			homeSoundClose();
			if (!lidShut) s_detail |= MENU_HOME_KEY;
#if QUICK_SWAP
			if (!lidShut && (s_tapWaits || (tap && !s_resumeSelected))) { menuHomeLeftFrom(HGA_HW_REPORT_HOME); if (s_anew) const_cast<HomeGuestBoot *>(hgBoot())->report.reserved[1] -= HGA_HW_REPORT_TAPS(1); }
#endif
			s_tapWaits = false;
#ifdef HOME_GUEST_HW
			// Where Home cannot be put aside: to full black from wherever the fade stands (nothing shown yet:
			// at once), then the exit.
			if (lidShut || !asideBack()) hgHwVisitClose(HGA_EXIT_RESUME, s_detail);
			visitTick();
#else
			if (!hgVideoRequestResume(s_detail)) {
				// A press before the first complete Home page has no
                // composition to reverse yet.
				hgTopSetBrightness(-6);
				if (hgVideoFramesShownOther()) hgOtherSetBrightness(-6);
				hgRequestLeave(HGA_EXIT_RESUME, s_detail);
			}
#endif
			return;
#if QUICK_SWAP && defined(HOME_GUEST_HW)
			}
#endif
		}
	}
#ifdef HOME_GUEST_HW
	if (s_leaving) {
		homeCircleHolds();
#if QUICK_SWAP
		if (quickSwapStands()) return;
#endif
		visitTick();    // the closing fade; the picture under it stands still
		return;
	}
	// A page has its own two sprite surfaces. Keep the same keys, lid, POWER and audio.
	if (HomePage::visible) { menuStatus(); HomePage::blank(); homeSoundTick(); return; }
	if (hgHwStroke() && hgHwStrokeUpperOn()) visitMoves();
	homeSoundTickVoices();
	if (s_menuVBlank && !over) {
		d2SlideHush();
		menuStatus();       // the battery and volume word, as the menu's ARM7 would send it
		vBlankHandler();
		s_menuBlank = __hg_vblank_count;
	}
	homeCircleVBlank();
	visitTick();            // after the menu's handler: its brightness words and sprites of this frame are in
	homeSoundTickMusic();   // the longest part last: the picture's words belong to the blank
	if (!(s_detail & MENU_HOME_SHOWN) && hgHwVisitFirstShown()) {
		s_detail |= MENU_HOME_SHOWN;
		mark(MARK_SHOWN);
	}
	if (s_menuVBlank) {
#else
	if (s_leaving)
		return;
	// Entry and return need the first eight lines after blanking for
	// both screens. The audio ring must never delay either motion.
	if (!hgVideoMotionBusy()) homeSoundTick();
	if (!(s_detail & MENU_HOME_SHOWN) && hgVideoFirstShownVblank()) {
		s_detail |= MENU_HOME_SHOWN;
		mark(MARK_SHOWN);
	}
	if (s_menuVBlank && !hgVideoMotionBusy()) {
		const unsigned ctx = navArbiterContext();
		hgVideoSetCardVisible(s_pausedSelection && movingApp == -1 &&
		                      (homeClosePromptVisible() || (!showdialogbox &&
		                      (ctx == NavArb::CtxBrowse || ctx == NavArb::CtxRecent))));
		menuStatus();       // the battery and volume word, as the menu's ARM7 would send it
		vBlankHandler();
#endif
#if defined(HOME_AUDIO_PROBE) && HOME_AUDIO_PROBE
		// Immutable boot copy: this reports the PREVIOUS completed Home interval.
		// First entry has no previous result. No guest cache action or card log.
		const u32* probe = hgBoot()->reserved;
		navAudioProbeHud(probe[1], probe[2], probe[3], probe[0] == 0x41503931u);
#endif
	}
}

static int leave(void)
{
	hgSetExitDetail(s_detail);
	return HGA_EXIT_RESUME;
}

#ifdef HOME_GUEST_HW
// ---- The kept Home (interface 2.6, section 6d) ---------------------------------------------------------
// B or POWER at Home's top level under a loader that keeps Home: the picture goes to black as always, and
// then Home is not ended but put aside as it stands. The next POWER tap comes back HERE, inside this call,
// with everything loaded: no start, the page is up after the layer reading and the fade.
void d2VideoAgain();
#if QUICK_SWAP
bool menuHomeAsideDue() { return s_asideDue || s_way; }
#else
bool menuHomeAsideDue() { return s_asideDue; }
#endif
bool menuHomeBackIsGame() { const auto ime = REG_IME; REG_IME = 0; const bool is = backIsGame(); REG_IME = ime; return is; }
#if QUICK_SWAP
// Home has done its part of a hop: it ends, and the loader gives the game that was chosen.
static bool s_hopDue;
bool menuHomeHopDue() { return s_hopDue; }
void menuHomeHop() {
	const auto ime = REG_IME;
	REG_IME = 0;
	const bool goes = !s_leaving;
	s_leaving = true;                       // the page stands still, no key is read
	if (goes) homeSoundClose();
	REG_IME = ime;
	if (goes) s_hopDue = s_asideDue = true;      // the main loop's next pass (menuHomeAside)
}
extern "C" { void hgAsideNote(void); extern bool hgAsideStands; }
// Its part of a hop is over: the last two pictures stand, and Home is put aside in the other game. It comes back out of this at the next POWER.
std::string homeRowPath();
void homeRowHop(const char *comes);
static void hopAside() {
	navInputLidClose();
	homeRowHop(quickSwapComes());
	gameSfxUnload();
	hgAsideNote();
	if (!quickSwapStand()) {                // down to dark and up again: the loader sees that nothing stands
		hgHwVisitClose(HGA_EXIT_RESUME, s_detail);
		for (;;) swiWaitForVBlank();
	}
	s_waitOver = false; s_waitLift = s_waitTicks = 0;
	hgAsidePhoto(0, d2StrokePlain);
	hgAsideStands = true;
	const bool stays = hgAside(s_detail, d2StrokePlain);
	hgAsideStands = false;
	if (stays) return;
	hgHwVisitStand(s_detail);               // not kept: it ends, and the pictures stand all the same
	for (;;) swiWaitForVBlank();
}
#endif
#if QUICK_SWAP
// Out of the choice, back into the held game: as from Home's row, its page goes down in Home's place.
bool menuHomeReturn() {
	const auto ime = REG_IME; REG_IME = 0;
	if (!s_leaving) { s_leaving = true; homeSoundClose(); s_detail |= MENU_HOME_KEY; if (!asideBack()) hgHwVisitClose(HGA_EXIT_RESUME, s_detail); }
	const bool aside = s_asideDue; REG_IME = ime; return aside;
}
#endif
void menuHomeBack() { const auto ime = REG_IME; REG_IME = 0; if (s_vblankArmed && !s_leaving && !s_asideDue) s_resumeSelected = true; REG_IME = ime; }
#if QUICK_SWAP
// Quick swap was asked for with two taps and has no room in this Home, whose memory is in pieces after many visits (quickSwapNoPage; hgAsideWorn). It leaves as after one
// tap and says that it answered one fewer: the loader takes that one for the second of two, starts a new Home, and quick swap opens there. A new Home that has no room either stays.
void menuHomeAnew() { const auto ime = REG_IME; REG_IME = 0; if (s_keptOnce && !s_anew && !s_leaving && !s_asideDue && !s_closed) s_anew = s_tapWaits = s_resumeSelected = true; REG_IME = ime; }
#endif
bool homeMenuLandTake() { const bool due = s_landDue; s_landDue = false; return due; }
bool homeMenuLandWaits() { return s_openDue; }   // the page is dark until menuHomeLanded()
// The row that is up has not got the held game: the landing waits for the other one, once a visit. The page stays dark until then.
static bool s_landTurned;
bool homeMenuLandInRecent() { if (s_landTurned || !s_openDue) return false; s_landTurned = s_landDue = true; return true; }
static bool s_backDue;
bool homeMenuBackWaits() { return s_backDue; }
bool homeMenuBackTake() { const bool due = s_backDue; s_backDue = false; return due; }
// A come-back that has to land on the held game's tile first keeps both screens black until the browse
// loop has moved the row there (fileBrowse.cpp, at homeMenuLandTake); then the page is lit here.
// The bottom bar's words for the tile the page comes up on, whole, before the page moves (they used to settle
// in after it: blank, or the word of the tile that was left).
static void barSettle() {
	for (int i = 0; i < 4; ++i) {
		navFooterService(true);
		if (navFooterCommitted()) break;
		swiWaitForVBlank();
	}
}
void menuHomeLanded() {
	if (!s_openDue) return;
	s_openDue = s_landTurned = false;
	barSettle();
#if QUICK_SWAP
	quickSwapWay[6] = __hg_vblank_count;
#endif
	menuHomeShow();
	if (hgHwPreparing()) return;
	if (!s_leaving) homeSoundOpen();       // a visit that opened with the landing (nothing where the sound is open)
	homeSoundService();                    // the music's first second, at once
}
void lidStatusBarNow();

#if QUICK_SWAP
bool navObjectQuietFor(int ticks);
// false: turned round, and quick swap opens.
static bool wayBack() {
	homeSoundFadeOut();
	const WayBack way = homeWayBack(s_heldSelection && navObjectQuietFor(1), s_way == 1, s_wayTurns);
	const auto ime = REG_IME; REG_IME = 0;
	const bool tap = s_way == 1, late = s_wayTurns; s_way = 0;
	if (way == WayBack::Turned) { s_endRises = true; s_wayTurns = s_anew = false; tapAnswered(); REG_IME = ime; return false; }
	s_wayTurns = false;
	s_leaving = true;
	homeSoundClose();
	s_detail |= MENU_HOME_KEY;
	if (tap) menuHomeLeftFrom(HGA_HW_REPORT_HOME);
	if (tap && (late || s_anew)) const_cast<HomeGuestBoot *>(hgBoot())->report.reserved[1] -= HGA_HW_REPORT_TAPS(1);      // a second one on the last step: it is not answered, and the loader comes back with quick swap
	if (!asideBack()) hgHwVisitClose(HGA_EXIT_RESUME, s_detail);
	else if (way == WayBack::Whole) { hgHwStrokeUpperBack(); hgHwStrokeUpperFrom(0); hgHwStrokeLowerGone(); topPlain(); }
	REG_IME = ime; return true;
}
// Two taps that came while the first thread was elsewhere: the way of the first has not begun, and quick swap is to open. It goes first, and quick swap opens out of it, as always. (It ran
// over the page that stood already: the held game's card came up twice, and lay behind itself.) true: it led into the game after all.
bool menuHomeWayFirst() { return s_way && !s_asideDue && wayBack(); }
#endif

void menuHomeAside() {
#if QUICK_SWAP
	if (s_way && !s_asideDue && !wayBack()) return;
#endif
	if (!s_asideDue) return;
#if QUICK_SWAP
	homeWayOver();                         // (quick swap was to open, and did not)
	const bool hop = s_hopDue;
	s_hopDue = false;
	if (hop) hopAside(); else {
#endif
	// The fade arrives in the vertical blank. Should this pass have come too late, the old exit was
	// asked for (hgHwVisit.c) and the exit thread takes it: nothing more is done here.
	// A photo visit has no fade: its stroke is made below.
#if HG_SAYS_ABI_MINOR >= 6
	const bool stroke = hgHwStroke();
#else
	const bool stroke = false;
#endif
	while (!stroke && !hgHwVisitAtBlack()) {
		if (hgLeaveRequested()) for (;;) swiWaitForVBlank();
		swiWaitForVBlank();
	}
	if (hgLeaveRequested()) for (;;) swiWaitForVBlank();
	navInputLidClose();                    // the pad is nobody's while the game plays
	gameSfxUnload();                       // the selected game's own sound: its file is closed, its ring empty
	// A preview has the top screen: its last page change lands. At black it then ends as always; with the photo
	// it stays up until the photo takes its places (below).
	while (gamePreviewChangeDue()) swiWaitForVBlank();
	const bool preview = gamePreviewOwnsTopScreen();
	if (preview && !stroke) {
		gamePreviewRelease(false);
		while (gamePreviewRestorePending() || tex().bgSubCommitQueued()) swiWaitForVBlank();
	}
	// From here until the next visit stands, the vertical blank does not run the menu: when this call
	// returns, the block words are not Home's yet and the menu's drawing reads its tables out of video
	// memory (emulator, stand-in: it looked for a cell there forever).
	s_leaving = true;
	// Home's top picture goes into its held copy (the game's own picture comes into the blocks next, and a
	// photo will stand there at the next visit). A visit that was called with the photo gives it back on
	// its screen for the way to the game: the same dots, as Home's twelve sprites.
#if HG_SAYS_ABI_MINOR >= 6
	if (stroke) {
		// The stroke backwards, both screens in one: the photo comes in at the card's place over the plain
		// colour and grows to the whole screen, which is the game's own picture. (An opening that was turned
		// round has the photo on its sprites already, and Home's picture still in the held copy.)
		if (!topSpritesHeld()) {
			topSpritesHold();              // only read: Home's picture stands meanwhile
#if QUICK_SWAP
			{ const auto ime = REG_IME; REG_IME = 0;      // (no blank between the two: one frame of the picture on the card, in the middle of the way)
			hgHwStrokeUpperBack(); if (quickSwapUp()) hgHwStrokeUpperFrom(quickSwapFrom());
			REG_IME = ime; }
#else
			hgHwStrokeUpperBack();
#endif
			swiWaitForVBlank();            // its interrupt posed the sprites; the photo goes in ahead of the beam
			topPlain();
			topSpritesPhoto(hgKeepRows);
			if (preview) gamePreviewAside();   // Home's picture, in the held copy, behind the photo on its way
		}
		while (!hgHwVisitAtBlack()) {
			if (hgLeaveRequested()) for (;;) swiWaitForVBlank();
			swiWaitForVBlank();
		}
		hgAsidePhoto((u32)hgKeepRows, d2StrokePlain);
	} else {
		swiWaitForVBlank();
		topSpritesHold();
		hgAsidePhoto(0, d2StrokePlain);
	}
#else
	swiWaitForVBlank();
	topSpritesHold();
#endif
#if QUICK_SWAP
	quickSwapGone();
#endif
	d2AsideKeep();
#if HG_SAYS_ABI_MINOR >= 6
	s_waitOver = false; s_waitLift = s_waitTicks = 0;      // the next visit's own
#endif
	if (!hgAside(s_detail, d2StrokePlain)) {      // cannot be kept after all: the exit of before
		if (hgHwPhotoVisit() && !hgHwPreparing()) { *(vu16 *)0x0400006C = 0x8010; *(vu16 *)0x0400106C = 0x8010; }
		hgRequestLeave(HGA_EXIT_RESUME, s_detail);
		for (;;) swiWaitForVBlank();
	}
#if QUICK_SWAP
	}
#endif

	// ---- the next visit. The game ran in between; both screens are full black, or a photo stands. hgAside has begun its
	// state (hgHwVisitAgain) before the first vertical blank. ----
#if QUICK_SWAP
	s_keptOnce = true;
	quickSwapVisit();
#endif
	d2VideoAgain();                        // block-mapping words, the game's scroll words read anew, Home's own
#if QUICK_SWAP
	quickSwapWay[0] = __hg_vblank_count;
	if (hop) { quickSwapBack(); quickSwapWay[1] = __hg_vblank_count; extern void homeEndingKnow(const std::string &); homeEndingKnow(""); }
#endif
	d2BaseAgain();                         // the page's picture whole again, unless a photo stands in its block
#if HG_SAYS_ABI_MINOR >= 6
	if (topPhotoCase() == 2) topSpritesPhoto(hgKeepRows);   // it will come up from the bottom screen: ready below the edge
#endif
	{
		const auto ime = REG_IME;
		REG_IME = 0;
		const auto *b = hgBoot();
		// The sound, as at a first opening: the music from its start, no sound of the last visit left over.
		for (auto &v: voices) v.cue.length = 0;
		audioPort = (audioOpened && b && (b->flags & HGA_BOOT_MUSIC) && b->reserved[4]) ? reinterpret_cast<HomeGuestAudio>(b->reserved[4]) : nullptr;
		produced = consumed = 0; musicNextBytes = 0;
		// The last exit can have faded the whole music/preview bus to zero.
		// This Home survived the game, so its static initializers did not run.
		endGain = -1; s_endRises = false;
		clipPhase = 0; clipSounds = false;
		musicAt = musicBase;
		primed = false;
		cursorBefore = UINT32_MAX;
		lidState = LidRunning; lidAsleep = false; lidGain = 0;
		feederSeen = 0; feederGap = 0; queueLow = queueLen; voiceLow = 2040;
		s_lidOurs = b && (b->flags & HGA_BOOT_LID_SLEEP);
		s_lidHeld = false;
		s_lidSleeps = s_lidFrames = s_lidNotSwitched = 0;
		s_resumeSelected = s_tapWaits = false;
		s_detail &= ~(u32)(MENU_HOME_KEY | MENU_HOME_LID | MENU_HOME_SHOWN);
		s_backlight = -1;
		s_volume.begun = 0;
		REG_IME = ime;
	}
	if (musicFile && !musicBySectors) fseek(musicFile, musicBase, SEEK_SET);
	if (s_lidOurs) hgHwLidCount(0, 0, 0);
	{
		// A tap is a change of the tap counter against its value now; keys down now are not presses.
		// Nor are the keys that open Home in a game: held a little, they closed it again (the last visit had seen them up).
		s_homeInput.homeArmed = 0;
		HomeGuestKeys now;
		if (hgServiceKeySample(&now)) { s_homeInput.powerTaps = now.powerTaps; s_vblankHeld = now.held; }
#if QUICK_SWAP
		s_homeInput.powerTaps = 0;     // the loader counts from this visit's start: a second tap so quick that nobody was listening yet is still one
#endif
	}
	navInputLidWake();                     // the D-pad queue empty, the pad back with its owner
	{
		// A pill that was up when Home went aside is over: it does not come back to slide away. The level now is the
		// one the next press starts from (the lid's own rule).
		const int level = sys().i2cBricked() ? -1 : int(sys().volumeStatus());
		hudLayerLidBlack(false);
		hudLayerLidWake(level, false);
	}
	lidStatusBarNow();                     // the clock and battery of now, before the page is lit
#if QUICK_SWAP
	if (hop) homeMenuSelect(homeRowPath());      // (it was said of the game before; the row stands on the one that came already: homeRowHop)
#endif
	if (!s_heldSelection) s_landDue = true;   // back on the opening tile (the browse loop takes it)
	s_landTurned = false;
	s_lostSaid = false;
	s_backDue = true;                      // the browse loop drops the keys it read before the game played
	{ extern void navEarlyPenAside(); navEarlyPenAside(); int x, y; navPenTake(x, y, true); }   // nor is anything left of the pen
	mark(MARK_READY);
	hgSpareMemory();
	s_asideDue = false;
	s_leaving = false;                     // the vertical blank runs the menu again
#if QUICK_SWAP
	if (quickSwapWanted()) { s_vblankArmed = true; quickSwapRun(); if (s_asideDue || s_leaving) return; if (quickSwapHomes()) s_landDue = !quickSwapLandOn().empty(); }      // POWER twice: before Home's own page has any work
#endif
	if (s_landDue) { s_openDue = true; return; }   // the landing first, out of sight (menuHomeLanded)
#if HG_SAYS_ABI_MINOR >= 6
	{ extern void homeCardStand(); homeCardStand(); }   // the card with this visit's photo, or none
#endif
	barSettle();
	menuHomeOpen();
	homeSoundService();                    // the music's first second, at once
}
#endif

#ifdef HOME_GUEST_HW
// Which row and tile Settings was opened from. No pointer into the old heap
// survives. The same mark as a Close handoff also fits a very long name.
static struct {
	char folder[1024];
	u32 tile, taps, sleeps, shut, missed;
	int letter;
	bool recent, take, told, finish;
} s_place __attribute__((section(".hg_keep"), aligned(4)));

void homeMenuReopen(uint32_t tile, bool finish)
{
	if (s_closed || s_leaving || hgSdBusy() || hgHwVisitClosing()) return;
	const auto &folder = ms().romfolder[ms().secondaryDevice];
	s_place.folder[0] = 0;
	if (folder.size() < sizeof s_place.folder)
		memcpy(s_place.folder, folder.c_str(), folder.size() + 1);
	s_place.tile = tile;
	s_place.take = true;
	s_place.finish = finish;
	s_place.letter = NavGames::letterMark();
	s_place.recent = navLibraryRecent();
	s_place.told = s_lostSaid;
	s_place.sleeps = s_lidSleeps;
	s_place.shut = s_lidFrames;
	s_place.missed = s_lidNotSwitched;
#if HG_SAYS_ABI_MINOR >= 9
	if (hgBoot()->pageKeep) pageKeep(0, 0, 0);    // the old page is no longer the one to show
#endif
	// No read, write or second thread across this boundary. The new sound
	// mixer asks the same callback for its cursor before writing any pairs.
	const auto ime = REG_IME;
	REG_IME = 0;
	if (!s_leaving && !s_closed && !hgHwVisitClosing()) {
		s_place.taps = s_homeInput.powerTaps;
		homeSoundClose();
		hgReopen();
	}
	REG_IME = ime;    // a simultaneous exit won
}
bool homeMenuReopenTile(uint32_t &tile)
{
	if (!hgReopened() || !s_place.take) return false;
	s_place.take = false;
	tile = s_place.tile;
	return true;
}
bool homeMenuReopenFinishes()
{
	if (!hgReopened() || !s_place.finish) return false;
	s_place.finish = false;
	return true;
}
#endif

int hgMenuHome(int argc, char **argv)
{
#ifdef HOME_GUEST_HW
#if HG_SAYS_ABI_MINOR >= 6
	d2PhotoBegin(topPhotoCase() == 2);   // before the first tick can ask whose the blocks are
#endif
	hgHwVisitBegin();   // both screens full black until the first page is complete
#if HG_SAYS_ABI_MINOR >= 9
	if (hgBoot() && (hgBoot()->flags & HGA_BOOT_PHOTO)) d2StrokePlain = *(vu16 *)0x05000400u & 0x7FFF;   // what stands around the photo now
#endif
#if HG_SAYS_ABI_MINOR >= 6
	if (hgHwStroke() && !hgHwPageStands()) d2SlideBegin();   // or, with the game's photo standing: the plain colour under it until the page rises
#endif
#if HG_SAYS_ABI_MINOR >= 9
	homePageStill = hgBoot() && hgBoot()->abiMinor >= 9u && hgBoot()->pageKeep;
#endif
	if (hgBoot() && (hgBoot()->flags & HGA_BOOT_LID_SLEEP)) { s_lidOurs = true; hgHwLidCount(0, 0, 0); }
	{
		// A tap is a change of the tap counter against its value now, whatever that is at entry.
		HomeGuestKeys now;
		if (hgReopened()) {
			// A tap during the BSS clear is still a change, even if it is
			// already in the very first sample the new page can read.
			s_homeInput.powerTaps = s_place.taps;
			s_lostSaid = s_place.told;
			s_lidSleeps = s_place.sleeps;
			s_lidFrames = s_place.shut;
			s_lidNotSwitched = s_place.missed;
			hgHwLidCount(s_lidSleeps, s_lidFrames, s_lidNotSwitched);
		} else if (hgServiceKeySample(&now)) s_homeInput.powerTaps = now.powerTaps;
#if QUICK_SWAP
		if (!hgHwPreparing()) { if (!hgReopened()) s_homeInput.powerTaps = 0; quickSwapVisit(); }      // the loader counts from the visit's start
#endif
		s_earlyWatch = true;
	}
#endif
#ifdef NAV_TEST_SLOW
	{ extern void navTestSlowStart(void); navTestSlowStart(); }   // test images only: the console's speed
#endif
	mark(MARK_ENTRY);
	HG_NOTE("initFilesystem");
	sys().initFilesystem(argc > 0 ? argv[0] : "sd:/_nds/TWiLightMenu/dsimenu.srldr");
	if (!sys().fatInitOk() || !sdFound())
		return leave();
	s_detail |= MENU_HOME_FS;
	if (sys().isRunFromSD())
		s_detail |= MENU_HOME_NITRO;
	mark(MARK_FS);

	useTwlCfg = (__hg_fixed.valid & HGA_FIXED_DSI_SETTINGS) && (*(u8 *)HG_RELOC(0x02000400) != 0) &&
		(*(u8 *)HG_RELOC(0x02000401) == 0) && (*(u8 *)HG_RELOC(0x02000402) == 0) &&
		(*(u8 *)HG_RELOC(0x02000404) == 0) && (*(u8 *)HG_RELOC(0x02000448) != 0);

	HG_NOTE("loadSettings");
	if (sys().isRunFromSD()) HomePageSettings::begin();
	ms().loadSettings();
	HG_NOTE("bs().loadSettings");
	bs().loadSettings();
	// Box-art colour debanding shows two fields of the top screen on alternate
	// VBlanks: the menu's VBlank handler copies 96 KiB into the top screen at
	// every one, so Home would compose that screen every frame for nothing
	// the eye can see in a composed frame. Home takes the menu's own path with
	// it off (its default): one image, straight into the top screen, and
	// 350 KiB less heap. Never written back (Home writes no settings).
	ms().boxArtColorDeband = false;
	// Preview video uses the guest filesystem and virtual BG3. Direct
	// hardware transfers and the paused game's mixer remain off limits.
	// (Home's save leaves these two alone: TWLSettings::saveSettings.)
	ms().cardDirect = 0;
	ms().cardAsync = 0;
#ifndef HOME_GUEST_HW
	ms().gameSfx = 0;   // a hardware visit mixes the selected game's own sound itself (homeSoundTickMusic)
#endif
	// Fonts: fontInit() in Home takes the menu's own path for a console without
	// its extra RAM (fontHandler.cpp, useTileCache): glyphs are read from the
	// card as they are first drawn, 128 kept. The top screen is pixel-identical
	// to the whole fonts loaded (EMULATOR, s2f Peach: the same picture hash) and
	// comes 18 frames sooner; Home's heap high-water drops from 3.35 to 1.27 MiB,
	// so its write window is 5 MiB instead of 7 and 124 fewer of the paused
	// game's card-cache slots are emptied: the game's next scene change after
	// Home (Peach's stage exit) took 12 frames longer with the whole fonts, and
	// takes the uninterrupted game's time with this (EMULATOR).
	s_detail |= MENU_HOME_SETTINGS;
	mark(MARK_SETTINGS);
	HG_NOTE("menuOwnFilesFound");
	if (!menuOwnFilesFound())
		return leave();
	s_detail |= MENU_HOME_FILES;
	mark(MARK_FILES);

	HG_NOTE("tfn");
	tfn();
	HG_NOTE("tc().loadConfig");
	tc().loadConfig();
	HG_NOTE("videoSetup");
	tex().videoSetup();
	mark(MARK_VIDEO);
	// The fonts and the theme come from the prepared theme (the warm set the
	// normal menu wrote, in the arena since game boot; graphics/themePack.h),
	// each one missing from it read and decoded from its files as before.
	themePackBegin();
	HG_NOTE("fontInit");
	fontInit();
	HG_NOTE("langInit");
	langInit();
	HG_NOTE("langInit done");
	mark(MARK_FONTS);
	HG_NOTE("theme");
	themeTexturesLoad();
	themePackEnd();
	s_detail |= MENU_HOME_THEME;
	mark(MARK_THEME);

	// Prepare the menu's status/background privately. No provisional page is
	// published: the browser adds the complete row before starting the stroke.
	HG_NOTE("top");
	menuStatus();
	// graphicsInit draws both backgrounds and the complete status strip.
	// No hidden first copy before the pad is armed.
	// The pad is live while page preparation continues behind the retained
	// game picture. The presenter starts only at homeMenuPageReady().
	// The pad belongs to Home (NavArb::CtxHome) until the browse loop names its
	// own view; keys already down (the Home combo) are not presses.
	navArbiterOwn(NavArb::CtxHome);
#ifdef HOME_GUEST_HW
	if (hgHwPreparing()) navInputLidClose();   // the pad is the game's
#endif
	{
		u16 held = 0;
		hgServiceKeys(&held, NULL);
		s_vblankHeld = held;
        const u32 vb=__hg_vblank_count;
        if (held & (KEY_LEFT|KEY_RIGHT|KEY_UP|KEY_DOWN)) {
            if (held & (KEY_LEFT|KEY_RIGHT)) ++hgVisit[HV_horizontal];
            if (held & (KEY_UP|KEY_DOWN)) ++hgVisit[HV_vertical];
            if (vb>hgVisit[HV_move_until]) ++hgVisit[HV_moves];
            hgVisit[HV_move_until]=vb+12;
        }
        if (vb<=hgVisit[HV_move_until]) ++hgVisit[HV_motion_ticks];
	}
	s_vblankArmed = true;
	// Publication begins only at homeMenuPageReady(), after the complete row.

	// What main.cpp runs before its loop, for what applies in Home (dsiMenuTheme):
	// graphicsInit()'s state and drawing - its VBlank handler runs from
	// hgVBlankHook from the moment it would have been installed - and the icons.
	// Sound starts after entry, on the independent DSP. Skip the GBA BIOS and
	// emulator scans, the launcher path and the DSiWare copy-back (writes).
	// The menu's own start from white (whiteScreen, its fade in) is its boot
	// transition, not Home's: Home's entry is its own and the display backend
	// applies no master brightness, so the white page would be white frames.
	// The file operations' state (mainAll.cpp runs it first, before any
	// writer): the browse loop asks it on every pass. Its recovery reads the
	// journals and finds nothing to finish - the menu settled them at its own
	// start-up, before it launched the game - and could write nothing anyway.
	HG_NOTE("navFileOpsRecover");
	navFileOpsRecover();
	HG_NOTE("graphicsInit");
	whiteScreen = false;
	srand(time(NULL));
	// Its top-screen draws as one commit, as above: the presenter shows every
	// commit, and one per draw would flash the page without its name or clock.
	tex().deferBgSub(true);
	graphicsInit();
	s_detail |= MENU_HOME_TOP;
	mark(MARK_TOP);
	// Quick suspend has no boot dropdown. Install the settled row positions
	// before any menu frame can be composed or published.
	extern float dropDownY[5];
	extern int titleboxYposDropDown[5];
	for (int i = 0; i < 5; ++i) { dropDownY[i] = 0; titleboxYposDropDown[i] = 0; }
	tex().deferBgSub(false);
	tex().flushBgSubCommit();
	s_menuVBlank = true;
	iconManagerInit();
	// Home starts the menu VBlank hook before its icon textures are complete.
	// Publish GL readiness only after the same final initializer as normal boot.
	graphicsTexturesReady();
	keysSetRepeat(10, 2);
	mark(MARK_BROWSE);
	s_detail |= MENU_HOME_BROWSE;

	// The folder the paused game was launched from: the menu saved it (with
	// its view and cursor) when it launched the game. ABI 2.4 also carries the
	// exact paused paths for selection identity. The library (Browse or Recent, its folder) is
	// read first, as browseForFile() reads it on entry (once), so the view
	// recorded is the one Home opens on.
	navLibraryInit();
	if (const auto *held = homeMenuPausedGameInfo()) navLibraryHeld(held->ndsPath);
#ifdef HOME_GUEST_HW
	if (hgReopened()) {
		if (s_place.folder[0] && !chdir(s_place.folder))
			ms().romfolder[ms().secondaryDevice] = s_place.folder;
		if (navLibraryEnabled()) {
			NavGames::goLetter(s_place.letter);
			navLibraryViewOnly(s_place.recent);
		}
	}
#endif
	const std::string openedFolder = ms().romfolder[ms().secondaryDevice];
	const bool openedRecent = navLibraryRecent(), openedDevice = ms().secondaryDevice;
	// main.cpp's loop: browseForFile() returns for
	// every new page (a folder, Browse/Recent) and is entered again; a launch
	// never returns in a guest (refused where it starts, fileBrowse.cpp).
	int emulators;
	bool multimedia;
	whatIsInstalled(emulators, multimedia);
	const std::vector<std::string_view> extensionList = listedExtensions(emulators, multimedia);
	for (;;) {
		s_atOpenedView = ms().secondaryDevice == openedDevice && navLibraryRecent() == openedRecent &&
			ms().romfolder[ms().secondaryDevice] == openedFolder;
		chdir(ms().romfolder[ms().secondaryDevice].c_str());
		HG_NOTE("browseForFile");
		browseForFile(extensionList);
	}
}
#endif
