// THE PAGE OF THE PAUSED GAMES IN THE MAIN MENU (inside quickSwapPage.cpp). It is Home's page as it stands when no game is held: the pictures come from the places on the
// card, A starts the game from its tile in the row, X gives a place back here and now, B goes back to the tile. What Home asks the loader for has no answer here, the upper
// screen is a plain bitmap, and all the page's memory is the menu's again when it has gone.
#pragma once
#include "../../../universal/home_guest/include/homeGuestAbi.h"
#include "common/home_hop.h"
#include "common/homePlaces.h"
#include "navFileOpsMenu.h"
#include "graphics/launchStill.h"
#include "gameCase.h"
#include <vector>
extern volatile u32 vblankCount;
#define __hg_vblank_count vblankCount
extern unsigned navKeysNow();                           // navInput.cpp: the pad as this refresh read it
extern unsigned homeRowWaits();                          // fileBrowse.cpp: the place of the paused game the row stands on, 0: none
extern bool homeWaitsAny();                             // homeWaits.cpp
extern bool homeWaitsFull();
extern void homeWaitsPaintEnd();
extern bool homeWaitsCheckAhead(unsigned number, const std::string &game, const std::string &save, const char *loader);
namespace {
constexpr u32 SwapTap = 48;                             // two taps on POWER within so many refreshes: Home's own (Line)
constexpr const u16 *hgKeepRows = nullptr; constexpr u32 hgLowerRows = 0;
// nobody is held
constexpr bool homeMenuStayed() { return true; }
constexpr bool homeMenuCanStay() { return true; }
constexpr bool homeMenuGiveUp() { return false; }
constexpr bool homeMenuLeaving() { return false; }
constexpr bool hgHwStroke() { return false; }
constexpr bool hgHwStrokeUpperOn() { return false; }
constexpr bool hgHwPhotoVisit() { return false; }
constexpr int hgHwStrokeDown() { return 0; }
constexpr int hgHwStrokeUpper() { return 4096; }
inline void hgHwStrokeUpperGo() {}
inline void hgHwStrokeUpperTo(int) {}
constexpr bool hgHwStrokeUpperRests() { return true; }
inline void hgHwStrokeLowerBack() {}
inline void hgHwStrokeLowerGone() {}
inline void hgHwStrokeLowerSlid(bool) {}
inline void hgHwVisitRest() {}
inline void hgHwPhotoReleased() {}
inline bool homeMenuIsPausedPath(const std::string &) { return false; }
inline const HomeGuestGameInfo *homeMenuPausedGameInfo() { static const HomeGuestGameInfo none = {}; return &none; }
inline bool menuHomeReturn() { return false; }
inline void menuHomeHop() {}
inline void menuHomeLeftFrom(u32) {}
inline void menuHomePlain(bool) {}
// no loader
inline bool hgSdHop(u32, u32, void *, u32, u32 *no) { *no = 0; return false; }
inline void hgSdHopLive(u32 *live) { live[0] = live[1] = live[2] = 0; }
inline bool hgSdReadSectors(u32, u32, void *) { return false; }
std::string homeEndingTitleOf(const std::string &path) { return NavFileMenu::openTitle({path, "", 0}); }

// The upper screen: the bitmap that shows, and the menu's own copy of it in main memory. While the page has the screen, the menu's picture lies in `kept`; from topSpritesBehind
// on it is in its place again and is drawn on, but nothing of it goes out before topSpritesRelease.
u16 *kept; bool keepsRow; volatile bool holds;
u16 *topAt(int x, int y) { return BG_GFX_SUB + y * 256 + x; }
void topPut(const u16 *src, int y0, int rows, int = 0, int = 256) { armCopyMem32(topAt(0, y0), src, rows * 512); }
void topSpritesKeep(const u16 *rows) { armCopyMem32(kept + 20 * 256, rows + 20 * 256, 172 * 512); keepsRow = true; }
void topSpritesKept(u16 *rows) { if (!keepsRow) return; keepsRow = false; armCopyMem32(rows + 20 * 256, kept + 20 * 256, 172 * 512); holds = true; }
void topSpritesBehind(u16 *rows) { topSpritesKept(rows); holds = true; }
void topSpritesRelease(int = 16);
constexpr bool topSpritesHeld() { return false; }
inline void topSpritesFade(int) {}
inline void topSpritesAssert() {}
inline void topMarksGone() {}
inline void topSpritesStay() {}
inline bool homeWayStands;              // (homeGuest/homeWayBack.h: Home's alone)
inline void homeWayOver() {}
inline void topWhole(const u16 *) {}
}
bool quickSwapHolds() { return holds; }
