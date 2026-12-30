// What goes on above the row while a page lies on it (pageLoop.h). A file of its own: the row says what its look is before a page is there, and in Home the pages are loaded only later.
#ifdef WIDE_TILES
#include "pageLoop.h"
#include "tilePage.h"
#include "common/homeGuestFixed.h"
#include "common/twlmenusettings.h"
#include "../fileBrowse.h"
#include "../gameCase.h"
#include "../gamePreview.h"
#include "../gameSfx.h"
#include "../navCatalogue.h"
#include "../ndsheaderbanner.h"
#include <functional>
#include <utility>
extern void navArtworkFollow();                                    // fileBrowse.cpp
extern void updateBoxArt();
extern bool boxArtLoaded;
static std::function<void(bool)> rests;
static bool again;
RowRests::RowRests(std::function<void(bool)> look) { rests = std::move(look); }
RowRests::~RowRests() { rests = nullptr; }
void rowAbove() {
	navArtworkFollow();
	gameSfxService(); gamePreviewTick();                           // its sound first (fileBrowse.cpp)
	if (rests && (TilePage::stands() || HG_GUEST_VALUE(TilePages::leaves(), false)) && !isDirectory[CURPOS]) {
		rests(std::exchange(again, false));
		if (!boxArtLoaded && !gameCaseUsedCard()) { navRingNewIteration(1); navRingService(); }
	}
	updateBoxArt();
}
void rowAboveAgain() { again = true; }
void rowAboveInHand() { if (gameCaseHasStage()) { gameSfxService(); updateBoxArt(); } else rowAbove(); }
#endif
