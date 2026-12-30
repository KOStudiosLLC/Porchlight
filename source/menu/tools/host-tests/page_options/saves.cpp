// The page "Options" beside today's page (page_options_saves_test.py puts the pieces in).
#define WIDE_TILES
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <random>
#include <string>
#include <unistd.h>
#include "../../../universal/source/tilepage/tilePages.cpp"
#include "../../../universal/source/tilepage/tileAsk.cpp"
#include "common/inifile.h"
#include "common/homeSettingsStore.h"
#include "common/homeSettingsStoreFormat.h"
#include "common/homeSettingsRecord.h"
#include "colorLutBlacklist.h"
#include "twlClockExcludeMap.h"
#include "dmaExcludeMap.h"
#include "asyncReadExcludeMap.h"
#include "defaultSettings.h"
#include "language.h"
#include "perGameSettings.h"
#include "pages/pageOptions.h"
#include "pages/pageWords.h"
#define STRING(what, def) std::string STR_##what = def;
#include "language.inl"
#undef STRING
// ---- the console and the game
struct TWLSettings { enum { EKernel = 0, ENdsBootstrap = 1, EPicoLoader = 2, EDSiRetail = 0, EDSMode = 0, EThemeSaturn = 4, EGamesFolder = 2 };
	int theme = 0, secondaryDevice = 0, ignoreBlacklists = 0, fcGameLoader = 1, saveLocation = 0, consoleModel = 0, dsiWareBooter = 0, dsiWareToSD = 1, kernelUseable = 1, gameLanguage = -1; bool boostCpuForClut = true; };
static TWLSettings &ms() { static TWLSettings t; return t; }
struct Sys { bool locked = false, sdmmc = false; bool isRunFromSD() { return true; } bool dsiWramAccess() { return true; } bool dsiWramMirrored() { return false; } bool arm7SCFGLocked() { return locked; } bool scfgSdmmcEnabled() { return sdmmc; } };
static Sys &sys() { static Sys s; return s; }
struct Bs { int b4dsMode = 0; }; static Bs &bs() { static Bs b; return b; }
static bool dsi = true; static bool dsiFeatures() { return dsi; } static bool isDSiMode() { return dsi; } static bool sdFound() { return true; }
// The three console queries come from the live per-game settings source.
#define CURPOS 0
#define COLD_GATE
#define HG_RELOC(a) (&consoleLanguage)
static u8 consoleLanguage = 1; static struct { int language = 1; } data, *const PersonalData = &data; bool useTwlCfg = true;
enum { ColdPagePerGameSettings }; static bool coldPageEnsure(int) { return true; }
struct Font { bool covers(std::u16string_view) { return true; } } font, *const compactFont = &font;
static char pergamefilepath[256], gameTid[1][5]; static bool isHomebrew[1], isModernHomebrew[1], isDSiWare[1]; static int bnrRomType[1]; static u8 unitCode[1], romVersion[1]; static u32 a7mbk6[1]; static bool widescreenFound = false; 
bool blacklisted_colorLut, blacklisted_boostCpu, blacklisted_cardReadDma, blacklisted_asyncCardRead, perGameSettingsChanged;
u16 *colorTable = nullptr;
//VARIABLES
//LOAD
//SAVE
// ---- today's page
struct Snd { void playLaunch() {} void playSelect() {} }; static Snd &snd() { static Snd s; return s; }
namespace NavArb { enum { ActSetLeft = 1 }; }
namespace NavArtwork { static bool both(int) { return false; } static bool original(int) { return false; } static void choose(int, bool) {} } void navDeferPreferencesSave() {}      // it saves nothing in here (page_options/test.cpp)
static int perGameOp[19], perGameOps, firstPerGameOpShown; static bool internetBrowserTextShown, donorRomTextShown, inRam, runInWas;
static bool showSetDonorRom(...) { return false; } static bool showSetDonorRomDSiWare(...) { return false; } bool dsiWareCompatibleB4DS() { return true; }
//LINES
static GameLines todayLines() {
	GameFile file; file.romLoadableInRam = inRam; file.pubSize = 1; GameLines has; linesOf(file, has);
	for (int i = 0; i < 19; ++i) perGameOp[i] = i < has.count ? has.op[i] : -1;
	perGameOps = has.count - 1; runInWas = has.runIn; return has;
}
static void todayLeft(int op) {
	perGameSettings_cursorPosition = std::find(perGameOp, perGameOp + 19, op) - perGameOp; if (perGameSettings_cursorPosition == 19) { printf("FAILED: today has no line %d\n", op); exit(1); }
	const bool useBootstrap = (perGameSettings_fcGameLoader == -1 ? ms().fcGameLoader : perGameSettings_fcGameLoader) == TWLSettings::ENdsBootstrap, runInShown = runInWas; const int action = NavArb::ActSetLeft;
//KERNEL
//LEFT
}
static void todayKeyLeft(int remapButtons_cursorPosition) { const int action = NavArb::ActSetLeft;
//TURNED
}
static bool gone = false;                                          // the game itself cannot be opened
bool perGameLines(const std::string &, PerGameLines &to) { if (gone) return false; const GameLines has = todayLines(); for (int i = 0; i < has.count; ++i) to.shown |= 1u << has.op[i]; to.forbidden = has.forbidden; return true; }
// ---- the new one
//PAGE
//BUTTONS
std::string navSlotPath(int) { return {}; }
int navLibraryGenre(const std::string &, int) { return -1; }
namespace NavGenres { const char *name(int) { return ""; } }
//GLUE
std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }
int TileHost::wide(std::u16string_view t, bool) { return 6 * t.size(); }
static TileTable *up = nullptr; static int at = 0; static std::deque<TileEvent> told;
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
void TilePage::again(int) {}
bool TilePage::turning() { return false; }
bool TileHost::pageOpen(TileTable &t, int, int line, int dir) { (void)dir; up = &t; at = line; return true; }
TileEvent TileHost::pagePass() { if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { up = nullptr; }
void TileHost::sound(TileDid) {}
static bool key(TileDid d, int line) { TileEvent e; e.did = d; e.line = at = line; told.push_back(e); return TilePages::pass(); }
// ---- the two beside each other
static const char *const names[] = {"LANGUAGE", "PHAT_COLORS", "DSI_MODE", "BOOST_CPU", "CARD_READ_DMA", "ASYNC_CARD_READ", "BOOST_VRAM"};
static int *const shown[] = {&perGameSettings_language, &perGameSettings_dsPhatColors, &perGameSettings_dsiMode, &perGameSettings_boostCpu, &perGameSettings_cardReadDMA, &perGameSettings_asyncCardRead, &perGameSettings_boostVram};
constexpr int ops[] = {0, 16, 2, 3, 5, 12, 4};
static std::string put(const std::string &p, const std::string &s) { FILE *f = fopen(p.c_str(), "wb"); if (!f) { perror(p.c_str()); exit(2); } fwrite(s.data(), 1, s.size(), f); fclose(f); return s; }
static std::string read(const std::string &p) { std::string s; FILE *f = fopen(p.c_str(), "rb"); if (!f) return "(none)"; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); return s; }
static std::string what; [[noreturn]] static void fail(const std::string &why) { printf("FAILED %s: %s\n", what.c_str(), why.c_str()); exit(1); }
int main() {
	std::mt19937 dice(20261225); const auto roll = [&](int n) { return int(dice() % n); };
	const std::string store(HGS_STORE_BYTES, char(0)); int cases = 0, saved = 0, stored = 0, presses = 0, forbidden = 0, refusals = 0; unsigned seen = 0, kinds = 0;
	for (int round = 0; round < 1500; ++round) {
		// a console, a game, what its file says
		TWLSettings m; m.secondaryDevice = roll(4) == 0; m.fcGameLoader = roll(3); m.consoleModel = roll(4) == 0 ? 2 : 0; m.dsiWareBooter = roll(2); m.dsiWareToSD = roll(2); m.gameLanguage = roll(3) ? -1 : roll(8); m.boostCpuForClut = roll(2); m.ignoreBlacklists = roll(6) == 0; ms() = m;
		dsi = !m.secondaryDevice || roll(2); bs().b4dsMode = m.secondaryDevice && roll(4) == 0; sys().locked = roll(4) == 0; consoleLanguage = roll(6); static u16 table; colorTable = roll(4) ? nullptr : &table;
		const int kind = roll(6); isHomebrew[0] = kind == 0 || kind == 1; isModernHomebrew[0] = kind == 1; isDSiWare[0] = kind == 2; unitCode[0] = kind == 1 ? 2 * roll(2) : kind == 2 ? 3 : kind == 3 ? 0 : kind == 4 ? 2 : 3 * (kind == 5); inRam = roll(2); kinds |= 1u << kind;
		const int list = roll(7); strcpy(gameTid[0], list == 0 ? twlClockExcludeList[0] : list == 1 ? cardReadDMAExcludeList[0] : list == 2 ? asyncReadExcludeList[0] : list == 3 ? colorLutBlacklist[0] : "QQQ"); gameTid[0][3] = 'E'; gameTid[0][4] = 0;
		std::string ini; const int file = roll(4);
		if (file) {
			ini = "[GAMESETTINGS]\r\nSAVE_NUMBER = " + std::to_string(roll(10)) + "\r\n";
			for (const char *n : names) if (roll(2)) ini += std::string(n) + " = " + std::to_string(file == 3 && roll(3) == 0 ? 9 + roll(90) : !strcmp(n, "LANGUAGE") ? roll(10) - 2 : !strcmp(n, "DSI_MODE") && kind == 3 ? 2 * roll(2) : roll(3) - 1) + "\r\n";
			for (const char *n : {"REGION", "SAVE_RELOCATION", "BOOTSTRAP_FILE", "WIDESCREEN", "FC_GAME_LOADER", "USE_BOOTSTRAP", "DSIWARE_BOOTER", "RAM_DISK"}) if (roll(2)) ini += std::string(n) + " = " + std::to_string(roll(3) - 1) + "\r\n";
			for (const char *n : {"A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"}) if (roll(4) == 0) ini += std::string("REMAPPED_KEY_") + n + " = " + std::to_string(roll(12)) + "\r\n";
			if (roll(3) == 0) ini += "NO_SHOW_AP = 1\r\n";
		}
		const std::string dir = std::string(m.secondaryDevice ? "fat:" : "sd:") + "/_nds/TWiLightMenu/gamesettings/", own = dir + "g.nds.ini", common = HGS_STORE_FILE; const bool withStore = roll(3) == 0 && !m.secondaryDevice;
		const auto fresh = [&] { if (ini.empty()) unlink(own.c_str()); else put(own, ini); if (withStore) put(common, store); else unlink(common.c_str()); homeSettingsAnew(); };
		what = "round " + std::to_string(round) + " (game " + std::to_string(kind) + ", list " + std::to_string(list) + ", flashcard " + std::to_string(m.secondaryDevice) + ", file " + std::to_string(file) + ", store " + std::to_string(withStore) + ")";
		// the new page, and keys at random
		fresh(); if (!TilePages::open(optionsPage("g.nds", u"Paper Boat"))) fail("does not open");
		int first[7], firstKeys[12]; for (int i = 0; i < 7; ++i) first[i] = *shown[i];
		memcpy(firstKeys, perGameSettings_remappedKeys, sizeof firstKeys); PerGameLines is; perGameLines("", is); forbidden += is.forbidden != 0; seen |= is.shown;
		for (int k = roll(12); k > 0 && up->lines(); --k, ++presses) key(roll(2) ? TileDid::Press : roll(2) ? TileDid::Less : TileDid::More, roll(up->lines()));
		if (up->title == pageWords(STR_TO_BUTTONS)) key(TileDid::Back, at);
		int now[7], keys[12]; for (int i = 0; i < 7; ++i) now[i] = *shown[i];
		memcpy(keys, perGameSettings_remappedKeys, sizeof keys);
		const std::string ownWas = read(own), commonWas = read(common); bool refused = false;
		if (key(TileDid::Back, at)) {                                  // a number nobody has, and the store takes no such thing: the message, and B, B leaves
			refused = up->title == pageWords(STR_TO_NOT_SAVED); if (!refused || key(TileDid::Back, 0) == false || key(TileDid::Back, 0)) fail("B does not close it");
		}
		const std::string ownNew = read(own), commonNew = read(common); const bool changed = memcmp(now, first, sizeof now) || memcmp(keys, firstKeys, sizeof keys); ++cases;
		if (!changed) { if (ownNew != ownWas || commonNew != commonWas) fail("nothing changed, and the card was written"); continue; }
		// today's page, from the same card, LEFT until it has the same values
		fresh(); loadPerGameSettings("g.nds"); todayLines();
		for (int i = 0; i < 7; ++i) if (now[i] != first[i]) {
			if (!(is.shown >> ops[i] & 1)) fail(std::string("changed what today's page does not show: ") + names[i]);
			const int runIn = perGameSettings_dsiMode; if (i == 3 || i == 6) perGameSettings_dsiMode = 0;     // today the line stands still in DSi mode, as on the new page; there it was turned while it ran in DS mode
			const int kernel = ms().fcGameLoader; if (i == 0) ms().fcGameLoader = TWLSettings::ENdsBootstrap;                          // the same for the language
			int n = 0; while (*shown[i] != now[i] && ++n < 200) todayLeft(ops[i]);
			if (i != 2) perGameSettings_dsiMode = runIn;
			ms().fcGameLoader = kernel; if (n >= 200) fail(std::string("today's page never keeps ") + std::to_string(now[i]) + " for " + names[i]);
		}
		for (int k = 0; k < 12; ++k) { if (keys[k] != firstKeys[k] && !(is.shown >> 18 & 1)) fail("changed a button where today has no such line"); for (int n = 0; perGameSettings_remappedKeys[k] != keys[k]; ++n) { if (n > 12) fail("a button today's page never keeps"); todayKeyLeft(k); } }
		if (savePerGameSettings("g.nds") == refused) fail(refused ? "only the new page is refused" : "only today's page is refused");
		refusals += refused;
		if (read(own) != ownNew) fail("another file than today's\n--- new\n" + ownNew + "--- today\n" + read(own));
		if (read(common) != commonNew) fail("another store than today's");
		++saved; stored += withStore;
	}
	what = "how much was seen"; for (const int op : ops) if (!(seen >> op & 1)) fail("line " + std::to_string(op) + " never came"); if (!(seen >> 18 & 1) || kinds != 63 || forbidden < 50 || saved < 500 || stored < 80) fail("too little: " + std::to_string(saved) + " " + std::to_string(stored) + " " + std::to_string(forbidden));
	// ---- the kinds of failure, with the real store
	ms() = TWLSettings(); dsi = true; bs().b4dsMode = 0; isHomebrew[0] = isModernHomebrew[0] = isDSiWare[0] = false; unitCode[0] = 0; strcpy(gameTid[0], "QQQE"); const std::string dir = "sd:/_nds/TWiLightMenu/gamesettings/"; unlink((dir + "g.nds.ini").c_str());
	OptionsSays facts; what = "the game cannot be opened"; unlink(HGS_STORE_FILE); gone = true; if (OptionsPage::load("g.nds", facts) || OptionsPage::why() != OptionsPage::Card) fail("not said"); gone = false;
	what = "256 games have options"; put(HGS_STORE_FILE, store); for (unsigned i = 0; i < HGS_STORE_SLOTS; ++i) { const std::string f = "other" + std::to_string(i) + ".nds"; loadPerGameSettings(f); if (!savePerGameSettings(f)) fail("not even the others"); }
	if (!OptionsPage::load("g.nds", facts)) fail("not loaded"); if (OptionsPage::save("g.nds") || OptionsPage::why() != OptionsPage::Slots) fail("not said"); if (!OptionsPage::load("other7.nds", facts) || !OptionsPage::save("other7.nds")) fail("one of the 256 can still change its own");
	what = "the store has another size"; if (truncate(HGS_STORE_FILE, 512)) fail("test"); if (OptionsPage::load("g.nds", facts) || OptionsPage::why() != OptionsPage::Card) fail("not said"); if (OptionsPage::save("g.nds") || OptionsPage::why() != OptionsPage::Card) fail("not said when saving");
	what = "its two copies disagree"; put(HGS_STORE_FILE, store); if (!OptionsPage::load("g.nds", facts) || !OptionsPage::save("g.nds")) fail("test");
	{ std::string s = read(HGS_STORE_FILE); size_t at = 0; while (at < s.size() && !s[at] && s.substr(at, 512) == std::string(512, char(0))) at += 512; s.replace(at ^ 512, 512, s.substr(at, 512)); uint8_t *r = reinterpret_cast<uint8_t *>(&s[at ^ 512]); int32_t v[29] = {}; if (!hgsRecordBuild(r, "g.nds", hgsRecordGeneration(reinterpret_cast<uint8_t *>(&s[at])), 1, v)) fail("test record"); put(HGS_STORE_FILE, s); }
	if (OptionsPage::load("g.nds", facts) || OptionsPage::why() != OptionsPage::Damaged) fail("not said"); if (!TilePages::open(optionsPage("g.nds", u"Paper Boat")) || up->title != pageWords(STR_TO_UNREAD) || up->name != pageWords(STR_TO_DAMAGED)) fail("no page says so"); TilePages::drop();
	printf("ok: %d rounds, %d keys, %d saved the same (%d of them in the common store), a list forbids something in %d, refused alike %d\n", cases, presses, saved, stored, forbidden, refusals);
}
