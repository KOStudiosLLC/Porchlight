// The box above a game's page (boxAbove.h), and what the page of the box (pageBox.h) asks of the menu.
#ifdef WIDE_TILES
#include "boxAbove.h"
#include "pageBox.h"
#include "pageLoop.h"
#include "tilePage.h"
#include "../fileBrowse.h"
#include "../gameCase.h"
#include "../gameCaseDrawn.h"
#include "../gameCover.h"
#include "../gamePreview.h"
#include "../gameSfx.h"
#include "../graphics/ThemeTextures.h"
#include "../graphics/fontHandler.h"
#include "../graphics/navControlBar.h"
#include "../language.h"
#include "../navCatalogue.h"
#include "../navInput.h"
#include "../navLibrary.h"
#include "../sound.h"
#include "common/homeGuestFixed.h"
#include "common/twlmenusettings.h"
#ifdef HOME_GUEST
#include "../homeGuest/menuHome.h"
#include "../navObjectScene.h"
#endif
#include <cstdlib>
extern void bgOperations(bool);
extern void updateBoxArt();
extern void navArtworkFollow();
extern bool boxArtLoaded;
extern bool navCoverOnCard(bool &drawn);
extern std::string navCoverKey(), navManualKey();
extern unsigned gameTilesSides();                       // pageGameMenu.cpp: of which sides of the cover there is a scan
namespace {
bool begun = false, standing = false;                      // standing: the page has come, and what lies in the box may be read
bool waits() { return HG_GUEST_VALUE(false, homeMenuPausedSelection()); }      // Home: the game waits, and what stands above without a page is its own picture
}
bool boxAboveThere() {
	if (!ms().showBoxArt || !navLibraryEnabled()) return false;
	gameCaseAsks(true); bool drawn; const bool there = navCoverOnCard(drawn) || *GameCaseDrawn::keyFor(CURPOS); gameCaseAsks(false);      // without a cover: the one that is drawn from its icon and title
	return there;
}
void boxAboveBegins() { boxAboveIs = true; begun = standing = false; }
static void begins() {                                  // the page has its first picture: the key is answered before the box is thought of
	begun = true;
	if (gamePreviewOwnsTopScreen() && !gamePreviewLeaving()) { gamePreviewReleaseHeld(); gamePreviewRelease(true, true); gameSfxRelease(); }
#ifdef HOME_GUEST
	// The picture of a game that waits stands until its box is whole (gameCaseTick). Without any box to come it goes its own way first.
	const bool pictured = navHeldOnStage(), behind = pictured && gameCaseBehindHeld(), follows = pictured && !behind && gameCaseAnyBehindHeld();
	if (pictured && !behind && !follows) navObjectRelease();
#else
	constexpr bool behind = false, follows = false;
#endif
	bool comes = behind || gameCaseStandsHere();        // one that stands on the row comes along as it is
	gameCaseSetDetails(true);
	comes |= !comes && !follows && gameCaseBehindClip(false);
	gamePreviewExitHold(0);
	if (!comes) boxArtLoaded = false;
}
void boxAbove() {
	if (!begun) begins();
	if (TilePages::leaves() && !gameCaseShutting()) { boxAboveEnds(false); rowAboveAgain(); return; }      // the clip is looked for while the page goes
	navArtworkFollow(); gameSfxService();
	if (!standing && TilePage::stands()) { standing = true; gameCasePausePaint(false); }
	if (!boxArtLoaded && !gameCaseUsedCard()) { navRingNewIteration(1); navRingService(); }
	updateBoxArt();
	if (gameCaseBookletRests()) gameManualAhead(navManualKey()); else gameManualAhead({});
}
void boxAboveEnds(bool starts) {
	if (!boxAboveIs) return;
	boxAboveIs = false; if (!begun) begins();
	gameManualAhead({});
	for (int i = 0; i < 48 && gameCaseShutting() && !navInputPending(); ++i) bgOperations(true);      // left while the lid was coming down
	const bool held = HG_GUEST_VALUE(false, homeMenuPictured()), stays = !held && gameCaseStandsHere();      // (the picture takes its own place back; without one the box is what stands for the game, and stays)
#ifdef HOME_GUEST_HW
	if (held && !starts) { gameCaseToHeld(); return; }
#endif
	if (!stays && (!starts || held) && ms().gamePreview && !gamePreviewCaseFallback()) { gameCaseLeave(); boxArtLoaded = false; }
	gameCaseSetDetails(false);
	if (stays) gameCaseKeep();
}

BoxPage::Is BoxPage::is() {
	Is s;
	s.view = gameCaseInteriorView(); s.chosen = gameCaseSelectedItem();
	s.stands = gameCaseEntered() && gameCaseStandsHere();
	s.busy = gameCaseShutting() || gameCaseChoicesWait();
	s.loading = gameCaseContentsLoading(); s.manual = !s.loading && !gameCaseNoManual();
	s.taken = gameCaseItemSelectable(0) | gameCaseItemSelectable(1) << 1;
	s.reads = gameCaseManualPages();
	s.cover = gameTilesSides(); s.resume = waits();
	return s;
}
bool BoxPage::take() { return gameCaseTake(); }
void BoxPage::back() { gameCaseBack(); }
void BoxPage::choose(int thing) { gameCaseChoose(thing); }
void BoxPage::spin() { gameCaseAuto(); snd().playSelect(); }
void BoxPage::hands() {
	static int was = 0, penX = -1, penAt = 0;            // penX: where the pen was put down, -1: it is not down; penAt: where it was last, while it turns the box
	static bool turns = false;
	const unsigned held = keysHeld();
	const int way = (held & KEY_RIGHT ? 1 : 0) - (held & KEY_LEFT ? 1 : 0);
	if (gameCaseInteriorView() == Open) { was = way; if (turns) gameCasePen(false, 0); penX = -1; turns = false; return; }
	if (way || gameCaseManual()) gameCaseTurn(way, way && way == was);
	was = way;
	gameCaseZoom((held & KEY_R ? 1 : 0) - (held & KEY_L ? 1 : 0));
	touchPosition at{};
	if (!(held & KEY_TOUCH) || !touchRead(&at)) { if (turns) gameCasePen(false, 0); turns = false; penX = -1; return; }
	if (penX < 0) penX = at.px;
	else if (!turns && std::abs(at.px - penX) > 6) { turns = true; penAt = at.px; gameCasePen(true, 0); }      // to the side: a tap on a tile, and a pull up or down, are the list's
	else if (turns) { gameCasePen(true, way ? 0 : at.px - penAt); penAt = at.px; }
}
// Laid out as the bar below (navControlBar.h): every mark and every word on one axis, the groups with equal gaps between them.
void BoxPage::strip(Strip which) {
	clearText(true);
	if (which == None) { updateText(true, false); tex().drawGameCaseControls(false); return; }
	const char *const marks[] = {"\uE07E", "\uE004\uE005", "\uE002", ""};
	const std::string *const words[] = {&STR_BX_TURN, &STR_BX_ZOOM, &STR_BX_SPIN, &STR_YD_COVER};
	const int count = which == HandsCover ? 4 : 3, gapTo = compactFontMarkGap();
	int mark[4], wide[4], word[4], sum = 0, widest = 0;
	for (int i = 0; i < 4; ++i) {
		int left = 0; const int w = calcCompactFontInk(*words[i], &left);
		mark[i] = i == 3 ? NAV_SELECT_W : calcSmallFontInk(marks[i]);
		word[i] = mark[i] + gapTo - left; wide[i] = mark[i] + gapTo + w; widest += wide[i]; if (i < count) sum += wide[i];
	}
	const int margin = navGroupMargin(NAV_HINT_W, NAV_HINT_MARGIN, widest, 4), gap = navGroupGap(NAV_HINT_W, margin, sum, count);
	int x = NAV_HINT_X + margin;
	for (int i = 0; i < count; ++i) {
		if (i == 3) printSelectButton(true, x, NAV_BAR_SELECT_Y, FontPalette::titlebox); else printSmall(true, x, smallFontBarY(), marks[i], Alignment::left, FontPalette::titlebox, true);
		printCompact(true, x + word[i], compactFontBarY(), *words[i], Alignment::left, FontPalette::titlebox, true);
		x += wide[i] + gap;
	}
	updateText(true, false); tex().drawGameCaseControls(true);
}
#endif
