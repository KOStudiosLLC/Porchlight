#include "homeStart.h"
#include "homeStartGo.h"
#if defined(HOME_GUEST) && defined(HOME_GUEST_HW)
#include <nds.h>
#include <cstdio>
#include <cstring>
#include <malloc.h>
#include <sys/stat.h>
#include <unistd.h>
#include "common/twlmenusettings.h"
#include "fileBrowse.h"
#include "gameWait.h"
#include "homeSwitch.h"
#include "homeSwitchRules.h"
#include "home_next.h"
#include "homeGuestRuntime.h"
#include "menuHome.h"
#include "homeAhead.h"
#include "homeCircle.h"
#include "common/logging.h"
#include "graphics/graphics.h"
#include "ndsheaderbanner.h"
#include "homeGuest/assetsOnStorage.h"

extern bool gameWaitTake(int slot, WaitBlock &b, const void *&player, u32 &bytes, const void *&sound);
extern bool gameWaitBlock(int slot, WaitBlock &b);
static_assert(sizeof(WaitBlock) == HOME_NEXT_SCENE, "home_next.h");

HomeStart homeStartIts;
int homeStartStep;   // how far the last one came (for a saved moment; tools read it)
const char *homeStartWhy;   // why the last one goes through the restart, or null
const char *homeStartNo;    // why nothing can start it, or null

namespace {
auto &its = homeStartIts;
// The helper's own words (universal/bootloader_menu/source/load_crt0.s)
enum { Cluster = 1, InitDisc, PatchDldi, ArgStart, ArgSize, DsiSd = 7, DsiMode, ClearBright, DsMode, FromRam, Language, TscTgds, KeepFrom, KeepTo, Sound };

// A game that talks through a cartridge's infrared (the same ones as in the loader, conf_sd.cpp), and a cartridge in the slot: the loader gives
// the slot its power, and may do that only after a restart.
bool infrared(const char *tid) {
	return (tid[0] == 'I' || !memcmp(tid, "UZP", 3) || !memcmp(tid, "HND", 3) || !memcmp(tid, "UEI", 3)) && !(REG_SCFG_MC & BIT(0));
}
// A game with nothing of its own to be prepared: Home can say all that the loader has to know. All others start through the menu.
bool fits() {
	const int at = CURPOS;
	return at >= 0 && at < 40 && !bnrRomType[at] && !isHomebrew[at] && !isDSiWare[at] && !ms().secondaryDevice && ms().consoleModel < 2 && !ms().esrbRatingScreen;
}
// Straight from the held game into the next one, without the console's restart: the launch voice rings at the press and no plain colour stands for two seconds.
// (Off for a day: pink stood still on the plain colour, 26 Dec 2026. That was the loader's, on both ways: it waited in a bare loop in the memory the other
// processor needed, cured in 81da2d2.) 0: through the restart.
#ifndef HOME_START_DIRECT
#define HOME_START_DIRECT 1
#endif
// Of these, the DS games start from here. A DSi game needs the DSi's boot memory, which only the console's restart brings back: that opens the loader then (homeNextReady).
bool plain() { return !unitCode[CURPOS] && !infrared(gameTid[CURPOS]); }
// What the menu would write into the loader's file for this game, as text (homeSwitch.cpp): asked for once a start.
std::string planned, text; bool plannedNoCard, looks, straight;   // looks: still at it, piece by piece
const char *program, *through;   // the loader, for a start from here; for one through the restart
bool settings() {
	its.fileBytes = (sizeof(HomeStartFile) + text.size() + 31) & ~31;
	its.file = (HomeStartFile *)memalign(32, its.fileBytes);
	if (!its.file) return false;
	*its.file = {HOME_START_MAGIC, (u32)text.size(), homeStartSum(text.data(), text.size()), 0};
	memcpy(its.file->text, text.data(), text.size());
	return true;
}

bool helper(const char *program) {
	struct stat st;
	if (stat(program, &st) != 0) return false;
	constexpr u32 Most = 0x8000;
	u32 *h = its.helper = (u32 *)memalign(32, Most);
	if (!h) return false;
	memset(h, 0, Most);
	FILE *const f = fopen(HOME_GUEST_STORAGE "load.bin", "rb");   // (13 KB that only a start needs: not in the image)
	if (!f) return false;
	const u32 fileBytes = fread(h, 1, Most, f);
	fclose(f);
	const u32 args = strlen(program) + 1, argsAt = (h[ArgStart] + 3) & ~3;   // behind its own memory, which is more than the file
	its.helperBytes = (argsAt + args + 31) & ~31;
	if (fileBytes < 4096 || argsAt < fileBytes || its.helperBytes > Most) return false;
	h[Cluster] = st.st_ino; h[InitDisc] = 1; h[PatchDldi] = 0;
	h[DsiSd] = h[DsiMode] = h[ClearBright] = 1; h[DsMode] = h[FromRam] = h[TscTgds] = h[KeepFrom] = h[KeepTo] = 0;
	h[Language] = -1; h[Sound] = its.sound != nullptr;
	memcpy((char *)h + argsAt, program, args);
	h[ArgStart] = argsAt; h[ArgSize] = args;
	return true;
}

// The theme's launch voice: into the memory the helper leaves alone, there where nothing lies that the hand-over copies after it.
void voice() {
	if (homeAheadRang()) {         // Home rang it; from the click on it goes on by itself
		u32 from;
		if (const u32 to = homeAheadKeeps(from)) { its.helper[KeepFrom] = its.voiceAt = from; its.helper[KeepTo] = to; its.ring[0] = 1; }
		return;
	}
	LaunchVoice::Sample s; u32 bytes;
	const u8 *const from = homeAheadVoice(s, bytes);
	if (!from) { logPrint("Home start: no launch voice\n"); return; }
	const u32 end = homeStartRoom(bytes, ~0u);
	if (!end) { logPrint("Home start: no place for the launch voice\n"); return; }
	its.voice = from; its.voiceBytes = bytes; its.voiceAt = end - ((bytes + 31) & ~31);
	its.ring[0] = 1u << 31 | (u32)s.format << 29 | 2u << 27 | 64u << 16 | 127;
	its.ring[1] = its.voiceAt;
	its.ring[2] = 0x10000 - 0x1000000 / LaunchVoice::hz(s);
	its.ring[3] = s.words;
	its.helper[KeepFrom] = its.voiceAt; its.helper[KeepTo] = end;
}

} // namespace

uint32_t homeStartPlace() { return (uint32_t)&homeStartGo; }

bool homeStartPlanPiece(const std::string &path) {
	const bool noCard = REG_SCFG_MC & BIT(0);   // one pushed in or pulled out since: asked anew, a save may belong on it (cartridgeAsked)
	if (planned != path || noCard != plannedNoCard) {
		plannedNoCard = noCard; planned = path; program = through = nullptr; text.clear();
		homeStartTextBegin(path);
		looks = fits();
		straight = HOME_START_DIRECT && looks && plain();
		homeStartWhy = looks ? nullptr : "not plain";
	} else if (!looks) return false;
	if (looks && homeStartTextPiece(text, program, homeStartWhy)) return true;
	looks = false;
	if (!homeStartWhy && text.size() > HOME_START_ROOM) homeStartWhy = "room";
	if (!homeStartWhy && !straight) { through = program; homeStartWhy = "restart"; }
	homeStartNo = homeStartWhy && !through ? homeStartRefuses(path) : nullptr;
	if (homeStartWhy) {
		logPrint("Home start: not from here (%s)\n", homeStartWhy);
		program = nullptr;
	}
	return false;
}
bool homeStartPlan(const std::string &path) {
	while (homeStartPlanPiece(path)) { }
	return program;
}
void homeStartForget() { planned.clear(); looks = false; homeStartTextEnd(); homeAheadDrop(); homeCircleOff(); }
// Through the restart too: Home rings the voice, if the request has room to say that it did.
void homeStartReadAhead(const std::string &path) { homeStartPlan(path); homeAheadBegin(program, HomeSwitch::recordPath(path).size() < HOME_THEN_AT); }

bool homeStartReady(const std::string &path) {
	free(its.helper); free(its.file); its = {};
	homeStartStep = 0;
	if (!homeStartPlan(path)) return false;
	homeStartStep = 1;
	if (!settings()) return false;
	homeStartStep = 2;
	gameWaitFetch(program, true);
	if (!gameWaitTake(CURPOS, its.block, its.player, its.playerBytes, its.sound)) return false;
	its.papers = gameWaitPaper(CURPOS, its.paper);
	its.consoleKnown = HG_TWL_SETTINGS_CAPTURED;
	if (its.consoleKnown) memcpy(its.console, (const void *)HG_RELOC(0x02000400), sizeof(its.console));
	homeStartStep = 3;
	if (!helper(program)) return false;
	voice();
	homeStartStep = 4;
	return true;
}

// The way through the console's restart, without the menu (home_next.h): what the loader needs lies on the card before the request goes out. False: through the menu.
bool homeNextReady(const std::string &path, HomeSwitchRequest &request) {
	homeStartStep = 10;
	u16 two[2];
	if (!through || planned != path || !(homeMenuStayed() || homeAheadHopping()) || !hgSdMayWrite() || (~hgBoot()->flags & (HGA_BOOT_PAGES | HGA_BOOT_NAMES)) || !homeSwitchPaper(&request, two)) return false;
	homeStartStep = 11;
	u8 header[0x20] = {0};
	if (FILE *const f = fopen(through, "rb")) { fread(header, 1, sizeof(header), f); fclose(f); }
	if (memcmp(header, "NDSBOOTSTRAP", 12) || header[0x12] != 3 || !header[0x1E]) return false;   // one that does not know this way
	homeStartStep = 12;
	const u32 bytes = sizeof(HomeNext) + text.size();
	HomeNext *const next = (HomeNext *)memalign(32, bytes);
	if (!next) return false;
	memset((void *)next, 0, sizeof(HomeNext));
	next->magic = HOME_NEXT_MAGIC; next->bytes = bytes;
	next->lights = HOME_NEXT_LIGHTS | (ms().wifiLed ? 0x1300 : 0x1200) | (ms().powerLedColor ? 0xFF : 0);   // as the menu at every start (main.cpp)
	WaitBlock block;
	bool ok = gameWaitBlock(CURPOS, block);
	memcpy(next->scene, &block, sizeof(next->scene));
	next->start.magic = HOME_START_MAGIC; next->start.bytes = text.size(); next->start.sum = homeStartSum(text.data(), text.size());
	memcpy(next->start.text, text.data(), text.size());
	const u32 sum = homeStartSum((const char *)next, bytes);
	if (ok) {
		FILE *f = fopen(HOME_NEXT_FILE, "r+b");   // over the last one: a full card has room for it, too
		if (!f) f = fopen(HOME_NEXT_FILE, "wb");
		ok = f && fwrite(next, 1, bytes, f) == bytes && fflush(f) == 0 && ftruncate(fileno(f), bytes) == 0;
		if (f && fclose(f) != 0) ok = false;
	}
	free(next);
	if (!ok || hgSdWriteLost()) return false;
	homeNextSet(&request, strstr(through, "nightly") ? HOME_NEXT_NIGHTLY : HOME_NEXT_RELEASE, sum);
	homeStartStep = 13;
	return true;
}
// Its name as the supervisor wants it, behind /_nds/; null: the menu.
const char *homeNextOpens(const HomeSwitchRequest *request) {
	const int which = request ? homeNext(request, nullptr) : 0;
	return which == HOME_NEXT_NIGHTLY ? "nds-bootstrap-nightly.nds" : which == HOME_NEXT_RELEASE ? "nds-bootstrap-release.nds" : nullptr;
}
#else
bool homeStartReady(const std::string &) { return false; }
bool homeNextReady(const std::string &, HomeSwitchRequest &) { return false; }
const char *homeNextOpens(const HomeSwitchRequest *) { return nullptr; }
bool homeStartPlan(const std::string &) { return false; }
bool homeStartPlanPiece(const std::string &) { return false; }
void homeStartForget() {}
void homeStartReadAhead(const std::string &) {}
uint32_t homeStartPlace() { return 0; }
#endif
