// "Your DSi" over the row (yourDsi.h): the loop it lives in, as one game's page has its own (pageGameMenu.cpp).
#ifdef WIDE_TILES
#include "yourDsi.h"
#include <utility>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "myDSiMode.h"
#include "../navArbiterWiring.h"
#include "../navCatalogue.h"
#include "../navInput.h"
#include "../graphics/navFooter.h"
#include "../graphics/tilePageMenu.h"
#include "../gameCase.h"
#include "../gamePreview.h"
#include "../gameSfx.h"
#include "../coldPages.h"
extern void bgOperations(bool);
extern void updateBoxArt();
extern bool boxArtLoaded;
#ifndef HOME_GUEST
extern void navPrepareGroup();
#endif
extern void navArtworkFollow();
extern uint32_t navArbiterBrowseConditions();

#ifndef HOME_GUEST
bool YourDsi::moreAsked = false, YourDsi::newsAsked = false, YourDsi::offerAsked = false;
#endif
int YourDsi::show() {
	const unsigned behind = navKeyCatcherResync();
	const NavFooterListHold bar;                       // its words stand until the page's come, and are there again at once
	navArbiterOwn(NavArb::CtxDetails);                 // a tap on SELECT is an action of its own there, apart from B
	NavDpadPause pause;
	constexpr unsigned Keys = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_LEFT | KEY_RIGHT;
	navModalButtonsBegin(Keys, behind);
	const bool brightness = dsiFeatures() && ms().consoleModel < 2;
#ifdef HOME_GUEST
	auto first = page();
#else
	const bool news = std::exchange(newsAsked, false), update = std::exchange(offerAsked, false);
	auto first = news ? newsOpens().page : update ? offer() : nullptr;
	const bool notice = bool(first);
	if (notice) tilePageOutOfNotice(); else first = page();
#endif
	if (first) first->icon = -1;                       // no game's picture in the title box
#ifdef HOME_GUEST
	constexpr int line = 0;
#else
	bool toMore = first && !notice && std::exchange(moreAsked, false); const int line = toMore ? moreLine(*first) : 0;
#endif
	const bool there = TilePages::open(std::move(first), line);
	if (there) {
#ifndef HOME_GUEST
		if (!notice)                                   // (it was heard when the notice was pressed)
#endif
		TileHost::sound(TileDid::Press);
		bool tapped = false;
#ifndef HOME_GUEST
        int quiet = 0;
#endif
		while (front = false, TilePages::pass()) {
#ifndef HOME_GUEST
			if (toMore && TilePage::stands()) { toMore = false; TilePages::over(more().page); }
#endif
			if (tapped && !front) tapped = false;              // only this page: a list or a question out of it has B
			if (tapped && TilePage::stands()) { tapped = false; TileHost::sound(TileDid::Back); if (!TilePages::home()) break; }     // back to the row as by B. A choice that is not written yet is before the next clip (writeLater())
			navArbiterConditions(brightness ? NavArb::FDsiBrightness : 0u);
			navArbiterBrightnessService(brightness);
			scanKeys(); navArbiterJudge(); while (const unsigned is = navArbiterTake()) tapped |= is == NavArb::ActCoverInspect;      // that tap; SELECT with the volume is brightness. The page reads its own keys
			gameSfxService(); gamePreviewTick();                   // what is left of the clip fades, its sound first (fileBrowse.cpp)
			navArtworkFollow();
			// The clip has gone: the game's box comes in its place, once the page stands, and is there until the clip is back.
			if (!gamePreviewNotNow && TilePage::stands() && !gamePreviewOwnsTopScreen()) {
				if (ms().gamePreview && !gamePreviewCaseFallback()) {
					boxArtLoaded = false;
#ifndef HOME_GUEST
					gameCaseFirstBegins();
#endif
				}
				gamePreviewNotNow = true;
			}
			if (gamePreviewNotNow && !boxArtLoaded && !gameCaseUsedCard()) { navRingNewIteration(1); navRingService(); }      // its cover, which the browse loop reads otherwise
			updateBoxArt();
#ifndef HOME_GUEST
            if (front && TilePage::stands() && !keysHeld() && !gamePreviewBusy() && !gamePreviewOwnsTopScreen()) {
                if (++quiet > 8) navPrepareGroup();
            } else quiet = 0;
#endif
			bgOperations(true);
#if defined(HOME_GUEST_HW) && defined(COLD_TILES)
			if (TilePage::stands()) coldPlaceTwoRests();
#endif
			if (TilePages::goes() == NewFolder) YourDsi::behind();
		}
	}
	if (std::exchange(gamePreviewNotNow, false)) gameCaseKeep();
	navModalButtonsEnd();
	navPadBackToRow(); navArbiterConditions(navArbiterBrowseConditions()); pause.end();
	return there ? TilePages::out() : NotThere;
}
#endif
