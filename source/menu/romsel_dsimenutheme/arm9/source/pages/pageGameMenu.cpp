// What one game's page asks of the menu, and the loop it lives in (pageGameMenu.h).
#ifdef WIDE_TILES
#include "pageGameMenu.h"
#include "pageGame.h"
#include "pageLoop.h"
#include "pageCheats.h"
#include "coverAbove.h"
#include "coverPage.h"
#include "boxAbove.h"
#include "pageBox.h"
#include "pageOptions.h"
#include "pageWords.h"
#include "tileAsk.h"
#include "tileTextPage.h"
#include "../coldPages.h"
#include "../graphics/clipFade.h"
#include "../graphics/fontHandler.h"
#include "../graphics/navFooter.h"
#include "../graphics/tilePageMenu.h"
#include "../fileBrowse.h"
#include "../iconTitle.h"
#include "../gameCase.h"
#include "../gameCaseDrawn.h"
#include "../gameCover.h"
#include "../gameOverview.h"
#include "../gamePreview.h"
#include "../gameSfx.h"
#include "../language.h"
#include "myDSiMode.h"
#include "../navArbiterWiring.h"
#include "../navArtwork.h"
#include "../navCatalogue.h"
#include "navGameIdentity.h"
#include "../navGameKey.h"
#include "../navInput.h"
#include "../navLibrary.h"
#include "../ndsheaderbanner.h"
#include "../perGameSettings.h"
#include "../quickSwapPage.h"
#include "../sound.h"
#include "common/bootstrapsettings.h"
#include "common/homeGuestFixed.h"
#include "common/homeSettingsStore.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#ifdef HOME_GUEST
#include "../homeGuest/menuHome.h"
#endif
#include <climits>
#include <cstring>
#include <memory>
#include <new>
#include <utility>
#include <unistd.h>
extern volatile u32 vblankCount;
extern void bgOperations(bool);
extern bool showdialogbox;
extern void updateBoxArt();
extern bool boxArtLoaded;
extern uint32_t navArbiterBrowseConditions();
extern int perGameSettings_saveNo;
extern std::string navCoverKey(), navManualKey();                  // fileBrowse.cpp: whose cover and manual it is, a program's own too
extern std::string gameSavePath(const std::string &folder, const std::string &name);   // main.cpp: the slot is perGameSettings_saveNo
namespace {
const std::string *file = nullptr;                                 // whose page it is
bool ordinary() { return bnrRomType[CURPOS] == 0 && !isHomebrew[CURPOS] && !isDSiWare[CURPOS]; }
int slotOf() {                                                      // -1: the game has none to choose
	if (ms().saveLocation == TWLSettings::EGamesFolder || isHomebrew[CURPOS]) return -1;
	if (ordinary()) return getSaveNo(*file);
	if (!isDSiWare[CURPOS]) return -1;
	loadPerGameSettings(*file);                                    // DSiWare: only one that keeps something; its file says so
	PerGameLines has;
	return perGameLines(*file, has) && (has.shown & 1u << 1) ? perGameSettings_saveNo : -1;
}
struct Known {                                                      // read ahead of the press (gameTilesAhead)
	std::string path; u8 step = 0; s8 slot = -1; bool saved = false; u8 manual = 0, sides = 0, box = 0; int folder = 0; bool original = false;     // folder: where saves belonged then; original: of which artwork (navArtwork.h)
	enum : u8 { Slot, Save, Pages,
		Sides, Box,
#ifndef HOME_GUEST
		Small,                                                            // Home reads it when it is asked for: 32 KB less beside a manual (coverLooksOn)
#endif
#if !defined(HOME_GUEST) || HOME_WRITES
		Cheats,
#endif
		All };
} known;
const std::string *whole = nullptr;                                // the open page's game, with its folder
bool knows(int step) { return whole && !whole->empty() && known.path == *whole && known.step > step && known.folder == int(ms().saveLocation) && known.original == NavArtwork::original(CURPOS); }
#if !defined(HOME_GUEST) || HOME_WRITES
const std::string &byPath() { return whole && !whole->empty() ? *whole : *file; }     // the same words for the cheats as gameTilesAhead() gave them
#endif
unsigned manualPages() { return gameManualPages(navManualKey()); }
struct { char key[NavGameIdentity::KeySize + 1]; unsigned sides; } coverOf;      // asked of the card once for an opened page: after the manual, and when Y came early, nothing is known ahead
unsigned coverSides() {
	if (knows(Known::Sides)) return known.sides;
	const std::string key = navCoverKey();
	if (strncmp(coverOf.key, key.c_str(), sizeof coverOf.key)) { coverOf.sides = gameCoverSides(key); snprintf(coverOf.key, sizeof coverOf.key, "%s", key.c_str()); }
	return coverOf.sides;
}
void coverLook(CoverPage &page) {                                   // the page comes, and above the cover
	navArbiterOwn(NavArb::CtxDetails);
	const bool again = coverAbove(page, [] {                                        // as below in tilesOverRow()
		const bool brightness = dsiFeatures() && ms().consoleModel < 2;
		navArbiterConditions(brightness ? NavArb::FDsiBrightness : 0u); navArbiterBrightnessService(brightness);
		scanKeys(); navArbiterJudge(); while (navArbiterTake()) {}
	});
	if (again) rowAboveAgain();
	navModalButtonsBegin(KEY_A | KEY_B | KEY_X | KEY_Y | KEY_LEFT | KEY_RIGHT);
}
std::unique_ptr<TileSheet> coverPage() {
	std::u16string title, maker; gameOverviewWords(*file, title, maker); std::string key = navCoverKey();
	if (!GameCaseDrawn::is(key.c_str())) maker = u"GameTDB.com";      // where the scans come from; a program's own cover is its maker's
	return coverSheet(std::move(title), std::move(maker), std::move(key), coverSides());
}
std::unique_ptr<TileSheet> boxPage(bool opens) {
	std::u16string title, maker; gameOverviewWords(*file, title, maker);
	return BoxPage::page(std::move(title), std::move(maker), knows(Known::Pages) ? known.manual : manualPages(), opens);
}
} // namespace

void GamePage::says(GameSays &to) {
	gameOverviewWords(*file, to.title, to.maker);
#ifdef HOME_GUEST
	to.paused = homeMenuPausedSelection();
#endif
	if (!to.paused) to.slot = knows(Known::Slot) ? known.slot : slotOf();     // the waiting game writes into the one it began with
	to.cheats = cheats();
	to.manual = knows(Known::Pages) ? known.manual : manualPages();
	to.box = gameTilesBoxComes(*whole);
	to.about = gameOverviewAbout(*file);
	to.options = true;
}
int GamePage::cheats() {
#if !defined(HOME_GUEST) || HOME_WRITES                             // else the card can only be read: nothing could be switched
	if (ordinary()) return CheatPages::on(byPath());
#endif
	return -1;
}
bool GamePage::saved(int slot) {                                    // where a start looks for it (main.cpp)
	if (knows(Known::Save) && slot == known.slot) return known.saved;
	char here[PATH_MAX];
	if (!getcwd(here, sizeof here)) return true;                   // not known: nothing is said
	std::string folder = here;
	while (!folder.empty() && folder.back() == '/') folder.pop_back();
	const int was = perGameSettings_saveNo;
	perGameSettings_saveNo = slot;
	std::string path = gameSavePath(folder, *file);
	bool there;
	if (isDSiWare[CURPOS] && !(ms().secondaryDevice && (!isDSiMode() || !sys().scfgSdmmcEnabled() || bs().b4dsMode))) {      // two files, and a program may have one of them only
		path.resize(path.size() - getSavExtension().size());
		there = access((path + getPubExtension()).c_str(), F_OK) == 0 || access((path + getPrvExtension()).c_str(), F_OK) == 0;
	} else there = access(path.c_str(), F_OK) == 0;
	perGameSettings_saveNo = was;
	return there;
}
COLD_GATE bool GamePage::keep(int slot) {
	loadPerGameSettings(*file);
	if (homeSettingsError()[0]) return false;                      // not read: what would be written now are the defaults
	perGameSettings_saveNo = slot;
	return coldPageEnsure(ColdPagePerGameSettings) && savePerGameSettings(*file);
}
std::unique_ptr<TileSheet> GamePage::deeper(Left what) {
#if !defined(HOME_GUEST) || HOME_WRITES
	if (what == Cheats) {
		std::u16string title, maker; gameOverviewWords(*file, title, maker);
		return CheatPages::page(byPath(), std::move(title));
	}
#endif
	if (what == Box) return boxPage(true);
	if (what == Options) { std::u16string title, maker; gameOverviewWords(*file, title, maker); return optionsPage(*file, std::move(title)); }
	if (what == About) {
		std::u16string title, maker, line; std::string text;
		if (!gameOverviewAbout(*file, &line, &text)) return nullptr;
		gameOverviewWords(*file, title, maker);
		std::unique_ptr<TileTextSheet> page(new (std::nothrow) TileTextSheet);
		if (!page || !page->read.take(text.data(), text.size(), nullptr, true)) return nullptr;
		page->title = std::move(title); page->name = std::move(line); page->back = pageWords(STR_BACK);
		return page;
	}
	return nullptr;                                                // the manual: gameTiles() below
}
std::unique_ptr<TileSheet> GamePage::refused() { return tileSay(pageWords(STR_TO_NOT_SAVED), {}); }

#ifdef HOME_GUEST
__attribute__((section(".text.hot.box")))                               // the row asks at every press: it is no part of the page that comes and goes
#endif
bool gameTilesBoxComes(const std::string &path) { return known.path != path || known.step <= Known::Box || known.folder != int(ms().saveLocation) || known.original != NavArtwork::original(CURPOS) ? boxAboveThere() : known.box; }
unsigned gameTilesSides() { return coverSides(); }
std::unique_ptr<TileSheet> BoxPage::cover() { return coverPage(); }
COLD_GATE bool gameTilesFor(int slot) {                          // in Home it stays, for the row asks it in every pass
	return ms().theme == TWLSettings::EThemeDSi && !ms().macroMode && !ms().kioskMode && slot >= 0 && slot < 40 && isValid[slot] && !isTwlm[slot] && !isDirectory[slot];
}
void gameTilesAhead(const std::string &path, const std::string &name) {
	if (known.path != path || known.folder != int(ms().saveLocation) || known.original != NavArtwork::original(CURPOS)) { known = Known(); known.path = path; known.folder = int(ms().saveLocation); known.original = NavArtwork::original(CURPOS); return; }
	if (tilePageAhead() || path.empty() || known.step >= Known::All) return;
#ifndef HOME_GUEST
	if (known.step == Known::Small && GameCaseDrawn::is(navCoverKey().c_str()) && (!GameCaseDrawn::ready(CURPOS) || GameCaseDrawn::frontAlone(navCoverKey().c_str()))) return;      // a program's own box is still being drawn: the small cover comes out of that
	if (known.step == Known::Small) { if (!known.sides || coverAhead(navCoverKey(), !(known.sides & 1))) ++known.step; return; }
#endif
#ifdef HOME_GUEST
	if ((known.step == Known::Cheats || known.step == Known::Box) && !coldGameNear()) return;
#endif
#if !defined(HOME_GUEST) || HOME_WRITES
	if (known.step == Known::Cheats) { if (!ordinary() || CheatPages::ahead(path)) ++known.step; return; }      // many passes, at most one read in each
#endif
	const NavGameLocation at(path);
	if (!at.valid()) { known.step = Known::All; return; }          // nothing is known: the page asks by itself, or does not open
	file = &name;
	switch (known.step) {
	case Known::Slot: known.slot = slotOf(); break;
	case Known::Save: known.saved = known.slot >= 0 && GamePage::saved(known.slot); break;
	case Known::Pages: known.manual = manualPages(); break;
	case Known::Sides: known.sides = gameCoverSides(navCoverKey()); break;
	case Known::Box: known.box = boxAboveThere(); break;
	}
	++known.step; file = nullptr;
}
static std::unique_ptr<TileSheet> overFirst; static int overLine;      // the page that stands over the first one when it opens again
int tilesOverRow(const std::function<std::unique_ptr<TileSheet>()> &first, const std::function<bool(int)> &after, bool (*over)()) {
	const NavFooterListHold bar;                               // its words stand until the page's come, and are there again at once
	const unsigned behind = navKeyCatcherResync();
	navArbiterOwn(NavArb::CtxDetails);
	NavDpadPause pause;
	navModalButtonsBegin(KEY_A | KEY_B | KEY_X | KEY_Y | KEY_LEFT | KEY_RIGHT, behind);
	const bool brightness = dsiFeatures() && ms().consoleModel < 2;
	int line = 0, wants = 0;
#ifndef HOME_GUEST_HW
	tilePagePressed(true);
#endif
	for (;;) {
		if (!TilePages::open(first(), line, std::move(overFirst), overLine)) { tilePagePressed(false); snd().playWrong(); wants = 0; break; }
		for ([[maybe_unused]] unsigned began = vblankCount; TilePages::pass(); began = vblankCount) {
			if (over && over() && TilePage::stands() && !TilePages::home()) break;
			navArbiterConditions(brightness ? NavArb::FDsiBrightness : 0u);
			navArbiterBrightnessService(brightness);
			scanKeys(); navArbiterJudge(); while (const unsigned is = navArbiterTake()) if (is == NavArb::ActCoverInspect) TilePages::tap();      // SELECT with the volume is brightness; the page reads its own keys
#ifdef COLD_TILES
			if (TilePage::stands()) coldPlaceTwoStep(16 * 1024);
#endif
			if (boxAboveOn()) boxAbove(); else rowAbove();
			coverLooksOn(began);
			bgOperations(true);
		}
		wants = TilePages::out();
		if (!after(wants)) break;
		line = TilePages::outLine();
		navModalButtonsBegin(KEY_A | KEY_B | KEY_X | KEY_Y | KEY_LEFT | KEY_RIGHT);
	}
	navModalButtonsEnd();
	navPadBackToRow(); navArbiterConditions(navArbiterBrowseConditions()); pause.end();
	return wants;
}
// The name stands in its plate until the booklet covers it, and again from the moment it goes.
static void rowNamed() { titleOfPage = file; titlePageRow(); }
static void readBooklet(unsigned pages) {
	navFooterRowWaits(true);                                  // (again: the page has given the bar back as it closed)
	gameManualInspect(navManualKey(), pages, {nullptr, nullptr, titlePageRow});      // (never one of this file's: the booklet has their room)
	if (showdialogbox) {
		// The single-screen reader and the tiles share the panel layer.
		// Publish a clear page so the sheet leaves with its own text first.
		showdialogbox = false;
		clearText(false); updateText(false);
	}
	navFooterRowWaits(false);
	// The reader used the row text buffer for its page counter. The return
	// animation copies that buffer when Details opens again.
	rowNamed();
}
bool gameTiles(const std::string &path, const std::string &name, bool *found, bool *checked GAME_TILES_START(const GameLaunchCheck &checks, const GameLaunchColours &colours, bool *hand)) {
	file = &name; whole = &path;
#ifndef HOME_GUEST
	*hand = false;
#endif
	if (gameTilesBoxComes(path)) boxAboveBegins();
	coverOf.key[0] = 0;
	bool (*const ahead)() = [] {
		if (coverWaits) coverLook(*std::exchange(coverWaits, nullptr));
		if (!TilePage::stands() || clipFadeWaits()) return false;               // the clip above waits for its box: that has the card first. (To find that a game has no cover takes Home half a second)
#if !defined(HOME_GUEST) || HOME_WRITES
		if (ordinary() && !CheatPages::ahead(byPath())) return false;      // opened before all of it was read: the rest while the page stands
#endif
		coverLooks(navCoverKey(), coverSides());
		return false; };
	const int wants = tilesOverRow([] { auto page = gamePage(); if (page) page->icon = CURPOS; return page; }, [&](int wants) {
		known.path.clear();                                    // the slot may be another now, and what lies behind a line may change more
		if (wants == GamePage::Manual) {
			rowNamed();
			const bool box = boxAboveOn();
			if (!box) { gamePreviewRelease(true, true); gamePreviewExitHold(0); gameCaseSetDetails(true); }      // the preview gives the upper screen away
			readBooklet(manualPages());
			if (!box) gameCaseSetDetails(false);
			gameCasePausePaint(false);
		} else if (wants == BoxPage::Read) {
			rowNamed(); readBooklet(gameCaseManualPages()); gameCasePausePaint(false);
			overFirst = boxPage(false); overLine = 0;
		} else if (wants == BoxPage::Start) {                      // out of the hand: the row stands below again, and the card goes down into it
#ifdef HOME_GUEST
#if HOME_WRITES
			CheatPages::forget();
#endif
			titleUpdate(false, name, CURPOS); updateText(false, false);
			homePlayFromHand(name, CURPOS + PAGENUM * 40);           // (comes back only when nothing starts: the card lies in the hand still)
#if QUICK_SWAP
			if (quickSwapWanted()) return false;                     // it is open: the choice takes it from here, over the row. (The page came back over it, and the press was lost)
#endif
#else
			coverForget(); CheatPages::forget();
			titleUpdate(false, name, CURPOS); updateText(false, false);
			if (const NavFooterListFree bar; gameLaunchFromHandOverRow(checks, colours)) { *hand = true; return false; }
#endif
			overFirst = boxPage(false); overLine = 1;
		} else if (wants == GamePage::Options || wants == GamePage::Cheats) perGameSettings(name, found, checked);     // until each has its own page
		else if (wants == GamePage::About || wants == GamePage::Box) snd().playWrong();      // no memory for its page
#ifdef TILE_COUNTS
		else if (wants == GamePage::Tests) tilePageTest([] { gameSfxService(); gamePreviewTick(); updateBoxArt(); });
#endif
		else return false;
		rowAboveAgain();
		return true;
	}, ahead);
	file = whole = nullptr;
	coverLooksAway();
#ifndef HOME_GUEST
	if (wants == GamePage::Play) coverForget();
#endif
#if !defined(HOME_GUEST) || HOME_WRITES
	if (wants == GamePage::Play) CheatPages::forget();             // the game wants the memory. Back in the row it is kept for the next look
#endif
#ifndef HOME_GUEST
	if (*hand) return true;
#endif
	boxAboveEnds(wants == GamePage::Play);
	return wants == GamePage::Play;
}
#endif
