// "Your DSi" over the row (yourDsi.h): the loop it lives in, as one game's page has its own (pageGameMenu.cpp).
#ifdef WIDE_TILES
#include "yourDsi.h"
#include <utility>
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "myDSiMode.h"
#include "../navArbiterWiring.h"
#include "../navInput.h"
#include "../graphics/navFooter.h"
#include "../gamePreview.h"
#include "../gameSfx.h"
#include "../coldPages.h"
extern void bgOperations(bool);
extern void updateBoxArt();
#ifndef HOME_GUEST
extern void navPrepareGroup();
#endif
extern void navArtworkFollow();
extern uint32_t navArbiterBrowseConditions();

#ifndef HOME_GUEST
bool YourDsi::moreAsked = false;
#endif
int YourDsi::show() {
	const unsigned behind = navKeyCatcherResync();
	const NavFooterListHold bar;                       // its words stand until the page's come, and are there again at once
	navArbiterOwn(NavArb::CtxDetails);                 // a tap on SELECT is an action of its own there, apart from B
	NavDpadPause pause;
	constexpr unsigned Keys = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_LEFT | KEY_RIGHT;
	navModalButtonsBegin(Keys, behind);
	const bool brightness = dsiFeatures() && ms().consoleModel < 2;
	auto first = page();
	if (first) first->icon = -1;                       // no game's picture in the title box
#ifdef HOME_GUEST
	constexpr int line = 0;
#else
	bool toMore = first && std::exchange(moreAsked, false); const int line = toMore ? moreLine(*first) : 0;
#endif
	const bool there = TilePages::open(std::move(first), line);
	if (there) {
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
			gameSfxService(); gamePreviewTick();                   // the clip goes on, its sound first (fileBrowse.cpp)
			navArtworkFollow();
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
	navModalButtonsEnd();
	navPadBackToRow(); navArbiterConditions(navArbiterBrowseConditions()); pause.end();
	return there ? TilePages::out() : NotThere;
}
#endif
