// THE PAGES OF WIDE TILES IN HOME are no part of the program that stays there: 140 KB that are wanted now and then. What every page needs is one cold page,
// "tiles" (coldPages.h), read while Home rests; of a game's cheats and a folder's page one at a time shares a place behind it.
// These are the only ways in. The linker leads every call from outside here (--wrap, arm9/Makefile), so no caller knows of it, and a new way in is a link error.
// A press that comes before all is read waits for the rest: 85 KB are two or three refreshes. In the menu none of this is there: calls go where they say.
#include "coldPages.h"
#include "graphics/themeLook.h"
#ifdef COLD_TILES
#include "gameCover.h"
#include "graphics/topSprites.h"
#include "homeEnding.h"
#include "graphics/tilePageMenu.h"
#include "navGameTitle.h"
#include "homeGuest/homePage.h"
#include "navInFolder.h"
#include "navLibrary.h"
#include "navSelectSheetView.h"
#include "gameCase.h"
#include "pages/boxAbove.h"
#include "pages/coverAbove.h"
#include "pages/coverPage.h"
#include "pages/pageAsk.h"
#include "pages/pageBox.h"
#include "pages/pageCheats.h"
#include "pages/pageFolderMenu.h"
#include "pages/pageGameMenu.h"
#include "pages/pageOptions.h"
#include "pages/writePage.h"
#include "pages/yourDsi.h"
#include "perGameSettings.h"
#include "quickSwapPage.h"
#include "sound.h"
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

extern bool boxArtLoaded;

namespace {
bool here() { return coldPageEnsure(ColdPageTiles); }
std::string cheatsOf;                                    // whose cheats lie in memory; "": nobody's, and nothing has to be given back
bool with(ColdPage page);
}
// what it gives back, its name here, its name for the linker, what it takes, the same to hand on, when it may go on, what is said if not
#define DOOR(R, NAME, SYMBOL, TAKES, HANDS, WHEN, ELSE) \
	R real_##NAME TAKES __asm__("__real_" SYMBOL); \
	R door_##NAME TAKES __asm__("__wrap_" SYMBOL); \
	COLD_GATE R door_##NAME TAKES { if (WHEN) return real_##NAME HANDS; return ELSE; }

DOOR(std::unique_ptr<TileSheet>, pageSay, "_Z7pageSay3SaySt17basic_string_viewIcSt11char_traitsIcEES3_St8functionIF6TileGovEE",
	(Say what, std::string_view one, std::string_view two, std::function<TileGo()> then),
	(what, one, two, std::move(then)), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageWhy, "_Z7pageWhyRKN10NavFileOps7RefusalE",
	(const NavFileOps::Refusal &r),
	(r), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageNews, "_Z8pageNewsRKN10NavFileOps8RecoveryESt17basic_string_viewIcSt11char_traitsIcEE",
	(const NavFileOps::Recovery &r, std::string_view where),
	(r, where), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageNoStart, "_Z11pageNoStart3Sayib",
	(Say what, int error, bool again),
	(what, error, again), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageLeave, "_Z9pageLeaveSt17basic_string_viewIcSt11char_traitsIcEES2_RK8LastSaveSt8functionIF6TileGovEE",
	(std::string_view held, std::string_view target, const LastSave &save, std::function<TileGo()> then),
	(held, target, save, std::move(then)), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageFirst, "_Z9pageFirstSt17basic_string_viewIcSt11char_traitsIcEEbRK8LastSaveSt8functionIF6TileGovEE",
	(std::string_view held, bool inside, const LastSave &save, std::function<TileGo()> then),
	(held, inside, save, std::move(then)), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageChoice, "_Z10pageChoiceSt17basic_string_viewIcSt11char_traitsIcEES2_St16initializer_listIS2_ESt8functionIF6TileGoiEE",
	(std::string_view title, std::string_view second, std::initializer_list<std::string_view> deeds, std::function<TileGo(int)> pick),
	(title, second, deeds, std::move(pick)), here(), nullptr)
DOOR(std::unique_ptr<TileSheet>, pageRemove, "_Z10pageRemoveSt17basic_string_viewIcSt11char_traitsIcEES2_S2_bSt8functionIFSt10unique_ptrI9TileSheetSt14default_deleteIS5_EEvEE",
	(std::string_view name, std::string_view detail, std::string_view hide, bool offerDelete, std::function<std::unique_ptr<TileSheet>()> asks),
	(name, detail, hide, offerDelete, std::move(asks)), here(), nullptr)
DOOR(int, pageShow, "_Z8pageShowSt10unique_ptrI9TileSheetSt14default_deleteIS0_EEibPFvvE",
	(std::unique_ptr<TileSheet> page, int icon, bool wrong, void (*above)()),
	(std::move(page), icon, wrong, above), here(), -1)
DOOR(bool, TilePages_open, "_ZN9TilePages4openESt10unique_ptrI9TileSheetSt14default_deleteIS1_EEi",
	(std::unique_ptr<TileSheet> page, int line),
	(std::move(page), line), here(), false)
DOOR(bool, gameTiles, "_Z9gameTilesRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_PbS7_",
	(const std::string &path, const std::string &name, bool *found, bool *checked),
	(path, name, found, checked), here(), (perGameSettings(name, found, checked), false))

// ---- not worth a read: without the page nothing is open
DOOR(bool, TilePages_pass, "_ZN9TilePages4passEv", (), (), coldPageReady(ColdPageTiles), false)
DOOR(bool, TilePage_stands, "_ZN8TilePage6standsEv", (), (), coldPageReady(ColdPageTiles), false)
DOOR(bool, TilePages_isOpen, "_ZN9TilePages6isOpenEv", (), (), coldPageReady(ColdPageTiles), false)
DOOR(void, TilePages_drop, "_ZN9TilePages4dropEv", (), (), coldPageReady(ColdPageTiles), void())
DOOR(void, gameTilesAhead, "_Z14gameTilesAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_", (const std::string &path, const std::string &name), (path, name), coldPageReady(ColdPageTiles), void())
// The vertical blank. The page is ready only when all of it is in memory and the caches know it, and it is not taken away while one is open.
DOOR(unsigned, tilePagePad, "_Z11tilePagePadj", (unsigned pad), (pad), coldPageReady(ColdPageTiles), pad)
DOOR(int, tilePageSinks, "_Z13tilePageSinksv", (), (), coldPageReady(ColdPageTiles), 0)
DOOR(bool, tilePageFrame, "_Z13tilePageFrameRb", (bool &again), (again), coldPageReady(ColdPageTiles), false)
DOOR(bool, tilePageHolds, "_Z13tilePageHoldsv", (), (), coldPageReady(ColdPageTiles), false)
DOOR(bool, tilePageBlank, "_Z13tilePageBlankv", (), (), coldPageReady(ColdPageTiles), false)
DOOR(void, tilePageIsr, "_Z11tilePageIsrv", (), (), coldPageReady(ColdPageTiles), void())

// ---- the vertical blank's half of the keyboard, which lies with the folder's page. It is open only while that is there
#define KEYS_DOOR(R, NAME, SYMBOL, TAKES, HANDS, ELSE) DOOR(R, NAME, SYMBOL, TAKES, HANDS, coldPageIs(ColdPageFolder), ELSE)
KEYS_DOOR(TileEvent, writeKeys, "_ZN9WritePage4keysEjjii", (WritePage *p, unsigned pad, unsigned fresh, int x, int y), (p, pad, fresh, x, y), TileEvent())
KEYS_DOOR(bool, writeScene, "_ZN9WritePage5sceneER9TileScene", (WritePage *p, TileScene &out), (p, out), false)
KEYS_DOOR(const u16 *, writeRow, "_ZNK9WritePage3rowEi", (const WritePage *p, int r), (p, r), nullptr)

// ---- those that share one place. None of them is ever open over another one
DOOR(void, folderForget, "_Z17folderTilesForgetv", (), (), coldPageIs(ColdPageFolder), void())
DOOR(int, YourDsi_show, "_ZN7YourDsi4showEv",
	(), (), with(ColdPageDsi), YourDsi::NotThere)
DOOR(int, folderTiles, "_Z11folderTilesRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEERSt10unique_ptrIN10NavFileOps7OutcomeESt14default_deleteIS9_EE",
	(const std::string &path, std::unique_ptr<NavFileOps::Outcome> &renamed), (path, renamed), with(ColdPageFolder), 0)
DOOR(bool, cheatsAhead, "_ZN10CheatPages5aheadERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE",
	(const std::string &path), (path), with(ColdPageCheats) && (cheatsOf = path, true), true)
DOOR(int, cheatsOn, "_ZN10CheatPages2onERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE",
	(const std::string &path), (path), with(ColdPageCheats) && (cheatsOf = path, true), -1)
DOOR(std::unique_ptr<TileSheet>, cheatsPage, "_ZN10CheatPages4pageERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEENS1_IDsS2_IDsESaIDsEEE",
	(const std::string &path, std::u16string game), (path, std::move(game)), with(ColdPageCheats) && (cheatsOf = path, true), nullptr)
DOOR(void, cheatsForget, "_ZN10CheatPages6forgetEv",
	(), (), !cheatsOf.empty() && with(ColdPageCheats) && (cheatsOf.clear(), true), void())
// A game's options and its box lie with its cheats: they belong to its page alone, and none is asked for beside a folder's.
DOOR(std::unique_ptr<TileSheet>, optionsPage, "_Z11optionsPageNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEENS0_IDsS1_IDsESaIDsEEE",
	(std::string file, std::u16string name), (std::move(file), std::move(name)), with(ColdPageCheats), nullptr)
DOOR(bool, boxThere, "_Z13boxAboveTherev", (), (), with(ColdPageCheats), false)
DOOR(void, boxBegins, "_Z14boxAboveBeginsv", (), (), with(ColdPageCheats), void())
DOOR(void, boxStep, "_Z8boxAbovev", (), (), with(ColdPageCheats), void())
DOOR(void, boxEnds, "_Z12boxAboveEndsb", (bool starts), (starts), boxAboveIs && with(ColdPageCheats), (boxAboveIs ? (boxAboveIs = false, gameCaseSetDetails(false)) : void()))
DOOR(std::unique_ptr<TileSheet>, boxPage, "_ZN7BoxPage4pageENSt7__cxx1112basic_stringIDsSt11char_traitsIDsESaIDsEEES5_bb",
	(std::u16string title, std::u16string maker, bool manual, bool opens), (std::move(title), std::move(maker), manual, opens), with(ColdPageCheats), nullptr)
namespace { bool with(ColdPage page) { if (page == ColdPageCheats) door_folderForget(); return here() && coldPageInstead(page); } }      // (what a folder's page has begun to read it gives back itself)
// The row rests on a game: that place is read in small pieces, so that no pass of the menu waits for the whole of it.
bool coldGameNear() { if (!coldPageReady(ColdPageTiles)) return false; if (coldPageIs(ColdPageCheats)) return true; door_folderForget(); coldPageAhead(ColdPageCheats, 8 * 1024); return coldPageIs(ColdPageCheats); }
// The row rests on a folder: its page is read, then what that will say.
void real_folderAhead(const std::string &name) __asm__("__real__Z16folderTilesAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
void door_folderAhead(const std::string &name) __asm__("__wrap__Z16folderTilesAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE");
COLD_GATE void door_folderAhead(const std::string &name) {
	if (!coldPageReady(ColdPageTiles)) return;
	if (coldPageIs(ColdPageFolder)) { real_folderAhead(name); return; }
	door_cheatsForget(); coldPageAhead(ColdPageFolder, 16 * 1024);
}

// ---- SELECT's list, where there are no wide tiles, has their place while the row rests; selectMenu() and selectMenuAhead() are ways in of their own (fileBrowse.cpp).
// These are the ones for who asks in every refresh, or takes back a sheet that was on its way: without the piece there is none.
#define LIST_DOOR(R, NAME, SYMBOL, TAKES, HANDS, ELSE) DOOR(R, NAME, SYMBOL, TAKES, HANDS, coldPageIs(ColdPageList), ELSE)
LIST_DOOR(void, listVBlank, "_Z19navSelectViewVBlankv", (), (), void())
LIST_DOOR(void, listEarly, "_Z18navSelectViewEarlyv", (), (), void())
LIST_DOOR(void, listEnd, "_Z16navSelectViewEndPFvvEb", (void (*other)(), bool unseen), (other, unseen), void())
LIST_DOOR(unsigned, listTouch, "_Z18navSelectViewTouchii", (int x, int y), (x, y), 0)
LIST_DOOR(void, listObserve, "_Z20navSelectViewObservejRKN6NavArb6IntentE", (unsigned context, const NavArb::Intent &intent), (context, intent), void())
LIST_DOOR(void, listReport, "_Z19navSelectViewReportPv", (void *file), (file), void())

// ---- the folder the row stands in. Its own small page: a row that is read has it at once (7 KB, less than a refresh), and the refresh interrupt draws it
#define SHELF_DOOR(R, NAME, SYMBOL, TAKES, HANDS, ELSE) DOOR(R, NAME, SYMBOL, TAKES, HANDS, coldPageReady(ColdPageShelf), ELSE)
DOOR(void, shelfRow, "_Z14navInFolderRowv", (), (), !navLibraryRecent() && coldPageEnsure(ColdPageShelf), void())
SHELF_DOOR(void, shelfThemeCame, "_Z20navInFolderThemeCamev", (), (), void())
SHELF_DOOR(int, shelfStands, "_Z17navInFolderStandsv", (), (), -1)
SHELF_DOOR(bool, shelfNamed, "_Z16navInFolderNamedv", (), (), false)
SHELF_DOOR(void, shelfCount, "_Z16navInFolderCountv", (), (), void())
SHELF_DOOR(void, shelfLifted, "_Z17navInFolderLiftedb", (bool on), (on), void())
SHELF_DOOR(void, shelfFront, "_Z16navInFolderFronti", (int slot), (slot), void())
SHELF_DOOR(void, shelfAhead, "_Z16navInFolderAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEi", (const std::string &path, int total), (path, total), void())
SHELF_DOOR(void, shelfAheadStays, "_Z21navInFolderAheadStaysv", (), (), void())
DOOR(void, shelfBehind, "_Z17navInFolderBehindiiii", (int total, int place, int line, int lines), (total, place, line, lines), coldPageEnsure(ColdPageShelf), void())

// ---- a Home that is built anew for another theme
DOOR(const TileKept *, themeLookNow, "_Z12themeLookNowv", (), (), here(), nullptr)

// ---- THE SECOND PLACE: the large cover and the manual (gameCover.cpp), how a held game ends (homeEnding.cpp), or the choice between the open games (quickSwapPage.cpp). What the row asks of them all the time stays in the program.
DOOR(void, endingAheadDrop, "_Z19homeEndingAheadDropv", (), (), coldPageIs(ColdPageScene), void())
namespace {
bool wantsTwo(ColdPage page) {                                 // from now on the place is this one's. false: a question or a scene is on, and stays
	if (coldPlaceTwoIs(page)) return true;
	if (CoverPage::there) return false;                       // the open page is a part of what lies there
#if QUICK_SWAP
	if (quickSwapUp()) return false;                           // the choice has the screens
#endif
	if (page != ColdPageScene) { if (homeEndingHolds()) return false; door_endingAheadDrop(); }      // what it has read ahead of a start goes with it
	coldPlaceTwo(page); return true;
}
bool cover() { return (wantsTwo(ColdPageCover) && coldPageInstead(ColdPageCover)) || (snd().playWrong(), false); }      // not to be read: the press answers and nothing opens, as with the options
// What lies there while the row rests: the way a held game ends; with others that wait the choice between them, for two taps on POWER want it at once. The scene is read then when
// it is asked for: its question is up in the refresh after the key all the same.
#if QUICK_SWAP
bool choiceRests() { return quickSwapCount() > 0; }
#else
bool choiceRests() { return false; }
#endif
}
// ---- the large cover with a page of its own
DOOR(void, coverLooksAway, "_Z14coverLooksAwayv", (), (), coldPageIs(ColdPageLarge), void())
void coldNear(ColdNear what) {
	if (what != ColdNear::Cover) door_coverLooksAway();         // with the piece goes what it has read
	wantsTwo(what == ColdNear::Manual ? ColdPageCover : what == ColdNear::Cover ? ColdPageLarge : choiceRests() ? ColdPageChoice : ColdPageScene);
}
DOOR(std::unique_ptr<TileSheet>, coverSheet, "_Z10coverSheetNSt7__cxx1112basic_stringIDsSt11char_traitsIDsESaIDsEEES4_NS0_IcS1_IcESaIcEEEj",
	(std::u16string title, std::u16string from, std::string key, unsigned sides), (std::move(title), std::move(from), std::move(key), sides), wantsTwo(ColdPageLarge) && coldPageInstead(ColdPageLarge), nullptr)
DOOR(bool, coverAbove, "_Z10coverAboveR9CoverPagePFvvE", (CoverPage &page, void (*each)()), (page, each), coldPageIs(ColdPageLarge), false)
DOOR(void, coverLooks, "_Z10coverLooksRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEj", (const std::string &key, unsigned sides), (key, sides), coldPageIs(ColdPageLarge), void())
DOOR(void, coverLooksOn, "_Z12coverLooksOnj", (unsigned began), (began), coldPageIs(ColdPageLarge), void())
DOOR(void, coverFrame, "_Z10coverFramev", (), (), coldPageIs(ColdPageLarge), void())
DOOR(TileEvent, coverKeys, "_ZN9CoverPage4keysEjjii", (CoverPage *p, unsigned pad, unsigned fresh, int x, int y), (p, pad, fresh, x, y), coldPageIs(ColdPageLarge), TileEvent())
DOOR(bool, coverScene, "_ZN9CoverPage5sceneER9TileScene", (CoverPage *p, TileScene &out), (p, out), coldPageIs(ColdPageLarge), false)
bool coldPlaceTwoGive(ColdPage page) { return wantsTwo(page); }
DOOR(void, coverInspect, "_Z16gameCoverInspectRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEbj",
	(const std::string &id, bool back, unsigned sides), (id, back, sides), !sides || cover(), void())
DOOR(void, manualInspect, "_Z17gameManualInspectRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEj15GameManualWords",
	(const std::string &id, unsigned pages, GameManualWords words), (id, pages, words), cover(), void())
// While the booklet is in the hand: what reading it needs to know, or first the piece itself.
DOOR(void, manualAhead, "_Z15gameManualAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE",
	(const std::string &id), (id), coldPageIs(ColdPageCover), (id.empty() || !wantsTwo(ColdPageCover) ? void() : (coldPlaceTwoStep(8 * 1024), void())))
DOOR(void, coverMemory, "_Z21gameCoverMemoryReportPv", (void *to), (to), coldPageIs(ColdPageCover), void())
// The vertical blank: the piece is not taken away while it shows anything, and is there only when all of it is in memory and the caches know it.
DOOR(void, manualVBlank, "_Z16gameManualVBlankb", (bool first), (first), coldPageIs(ColdPageCover), void())
DOOR(bool, manualTurns, "_Z15gameManualTurnsv", (), (), coldPageIs(ColdPageCover), false)
DOOR(void, manualBeside, "_Z16gameManualBesidei", (int to), (to), coldPageIs(ColdPageCover), void())

// How a held game ends. The question about it is up in the refresh after the key, whether this is in memory or not: it needs the names alone. The rest of the piece is read
// beside it, and only then is it asked in here.
void real_endingAsk(const std::string &target, const std::string &name) __asm__("__real__Z13homeEndingAskRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_");
namespace {
COLD_GATE bool scene(u32 bytes) {                              // so much more of it at the most. true: it is there, and knows what was asked
	if (!homeEndingLate(nullptr, nullptr)) return coldPageIs(ColdPageScene);
	if (bytes ? (coldPlaceTwoStep(bytes), !coldPageIs(ColdPageScene)) : !coldPageInstead(ColdPageScene)) return false;
	std::string target, name; homeEndingLate(&target, &name); real_endingAsk(target, name);
	return true;
}
bool sceneGaveUp = false;                                      // the card would not give it to a yes: the end is told in words then, and no later try may ask in the middle of it
void sceneCancel() { std::string target, name; if (homeEndingLate(&target, &name)) boxArtLoaded = false; }      // nothing has changed yet but that the row's own reading was stopped
bool sceneCannot() { return !homeEndingLate(nullptr, nullptr) || !coldPlaceTwoStep(0); }
bool sceneWanted() { return coldPageIs(ColdPageScene) || (wantsTwo(ColdPageScene), false); }
bool sceneAhead() { return choiceRests() ? coldPageIs(ColdPageScene) : sceneWanted(); }      // the row rests: the quiet passes read it
constexpr u32 Beside = 16 * 1024;                              // a third of a refresh
}
void door_endingAsk(const std::string &target, const std::string &name) __asm__("__wrap__Z13homeEndingAskRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_");
COLD_GATE void door_endingAsk(const std::string &target, const std::string &name) {
	sceneGaveUp = false;
	if (!sceneWanted() && (homeEndingLater(target, name, false) || !coldPageInstead(ColdPageScene))) { homeEndingLater(target, name, true); return; }
	real_endingAsk(target, name);
}
#if QUICK_SWAP
// Out of the page of the games that wait, with the answer given: read at once. Not to be read: the new game starts without its scene.
DOOR(void, endingHop, "_Z13homeEndingHopRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEES6_PK14HomeEndingGone", (const std::string &target, const std::string &name, const HomeEndingGone *gone),
	(target, name, gone), wantsTwo(ColdPageScene) && coldPageInstead(ColdPageScene), void())
// The choice between the open games. Read while the row rests; two taps before that read it at once (55 KB). It keeps the place as long as it is up. Not to be read: as without the memory for it.
namespace { bool choice() { return wantsTwo(ColdPageChoice) && coldPageInstead(ColdPageChoice); } }
DOOR(void, swapRun, "_Z12quickSwapRunv", (), (), choice(), quickSwapNoPage())
DOOR(void, swapToRow, "_Z14quickSwapToRowv", (), (), coldPageIs(ColdPageChoice), void())
DOOR(bool, swapReady, "_Z14quickSwapReadyv", (), (), choiceRests() && choice(), false)
DOOR(void, swapAhead, "_Z14quickSwapAheadRKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEb", (const std::string &on, bool idle), (on, idle), coldPageIs(ColdPageChoice),
	(choiceRests() ? (void)wantsTwo(ColdPageChoice) : void()))
DOOR(void, swapGone, "_Z13quickSwapGonev", (), (), coldPageIs(ColdPageChoice), void())
DOOR(bool, swapStand, "_Z14quickSwapStandv", (), (), coldPageIs(ColdPageChoice), false)
#endif
DOOR(void, endingStep, "_Z14homeEndingStepv", (), (), scene(Beside), void())
DOOR(void, endingWhole, "_Z15homeEndingWholev", (), (), scene(0) || (sceneGaveUp = true, false), void())
DOOR(void, endingCancel, "_Z16homeEndingCancelv", (), (), !homeEndingLate(nullptr, nullptr) && coldPageIs(ColdPageScene), sceneCancel())
DOOR(bool, endingRests, "_Z15homeEndingRestsv", (), (), !homeEndingLate(nullptr, nullptr) && coldPageIs(ColdPageScene), sceneCannot())
DOOR(bool, endingPlay, "_Z14homeEndingPlayPFvbbEPFbvEPFvPKcE", (void (*beat)(bool, bool), bool (*unseen)(), void (*words)(const char *)), (beat, unseen, words), !sceneGaveUp && scene(0), homeEndingPlain(beat, unseen, words))
DOOR(void, endingStays, "_Z15homeEndingStaysv", (), (), coldPageIs(ColdPageScene), homeEndingPlainAfter(false))
DOOR(void, endingPutBack, "_Z17homeEndingPutBackv", (), (), coldPageIs(ColdPageScene), homeEndingPlainAfter(true))
DOOR(bool, endingAheadOf, "_Z15homeEndingAheadi", (int slot), (slot), sceneAhead(), false)
DOOR(bool, endingAhead, "_Z15homeEndingAheadv", (), (), sceneAhead(), false)
DOOR(bool, endingBack, "_Z14homeEndingBackv", (), (), coldPageIs(ColdPageScene), false)
DOOR(void, endingVBlank, "_Z16homeEndingVBlankv", (), (), coldPageIs(ColdPageScene), topStageLies(0))
// Settings and the manual over a held game lie there too, in one piece. Nothing of the others is open over SELECT (ColdPlaceTwoFor).
DOOR(HomePage::Result, homeSettings, "_ZN8HomePage8settingsEv", (), (), wantsTwo(ColdPageSettings) && coldPageInstead(ColdPageSettings), HomePage::Result::Failed)
DOOR(bool, homeManual, "_ZN8HomePage6manualEv", (), (), wantsTwo(ColdPageSettings) && coldPageInstead(ColdPageSettings), false)
// The look of a theme that was chosen over the game. themeLook.cpp has read it before its thread begins: that one reads nothing.
DOOR(bool, homeLookMake, "_Z17themeLookHomeMakeRK9TileThemeR8TileKeptPv", (const TileTheme &theme, TileKept &to, void *room), (theme, to, room), coldPageIs(ColdPageLook), false)
#endif
