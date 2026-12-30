#pragma once
// Host stub (tools/host-tests/case_power_tap): what gameCase.cpp asks of the rest of the menu about a game. Every game here is
// an original kept under its ID, and none has a drawn box (nav_beads_test has those).
#include "navGameKey.h"
#include "gameCaseDrawn.h"
#include "ndsheaderbanner.h"
extern char gameTid[40][5];
bool boxArtLoaded = false;
static bool hostPending = false; bool navInputPending() { return hostPending; }   // a further press waits
#ifndef HOME_GUEST
static bool hostRuns = false; bool navInputRuns() { return hostRuns; }              // left or right is held (Home's tests say it themselves)
#endif
inline int hostSlots = 40;
void navStepHalf() {} void navStepDrawn() {}   // the row's step (graphics/navStepTogether.h) has a test of its own
inline bool navSlotIsReady(int slot) { return slot >= 0 && slot < hostSlots; }
static bool hostRowMoves = false; static int hostAskedInside = 0;   // the row was only just moved; how often it was asked whose label a game has
inline bool navRowMoves() { return hostRowMoves; }
inline bool navCoverBeside() { return false; }   // no program here has a picture beside it
static int hostCopy = -1; static char hostCopyIs[16]; static bool hostGuessed = false;   // a changed copy with artwork of its own: while the row moves it is taken for the original
inline bool navGameGuessed() { return hostGuessed; }
const char *navGameKey(int slot, Kept what) {
    hostAskedInside += what == Kept::Inside; hostGuessed = slot == hostCopy && what == Kept::Case && hostRowMoves;
    if (slot == hostCopy && !hostGuessed) return hostCopyIs;
    for (int i = 0; i < 4; ++i) { const char c = gameTid[slot][i]; if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return ""; }
    return gameTid[slot];
}
bool navBrowseWorks() { return false; }
bool navGameWithoutArt(int, const char *) { return false; }   // every game here has its artwork
namespace GameCaseDrawn {
const char *keyFor(int) { return ""; }
void path(char *out, size_t size, const char *key) { snprintf(out, size, "%s:/_nds/TWiLightMenu/caseart/%s.bin", ms().secondaryDevice ? "fat" : "sd", key); }
bool ready(int) { return false; }
const u16 *inHand(const char *) { return nullptr; }
void taken() {}
void spoiled(const char *) {}
bool frontAlone(const char *) { return false; }   // a box is there whole or not at all (nav_beads_test has the rest)
void goesOn(int) {}
bool begun(const char *) { return false; }
void forget(const char *) {}
bool unwritten() { return false; }
Draw draw(int, int) { return Draw::No; }
bool letters(int, uint16_t *) { return false; }
// As the menu says it (nav_beads_test holds the box itself): two colours and beads of three and a half dots.
bool ground(int slot, uint16_t *icon, CasePlain::Ground &to) {
    for (int i = 0; i < 1024; ++i) { const int x = i & 31, y = i >> 5, c = bnriconTile[slot].icon[((y >> 3) * 4 + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)] >> (x & 1 ? 4 : 0) & 15; icon[i] = c ? 0x8000 | bnriconTile[slot].palette[c] : 0; }
    to = {CasePlain::rgb(30, 17, 20), CasePlain::rgb(20, 2, 12), 8, 4, 7, 2, 4, 1, 104}; return !std::getenv("NO_GROUND");
}
bool openCase(int) { return false; }
bool openCase(const std::string &, const u8 *, const u16 *, Whose) { return false; }
bool inside(u16 *, u16 *, int, Whose) { return true; }
void shutCase(Whose) {}
}
// A start by card: its own picture is not played here, only what the case does for it. hostCard: the card can, and takes over.
static bool hostCard = false;
#include "graphics/launchCard.h"
#ifdef LAUNCH_CARD   // not in Home
bool launchCardCan() { return hostCard; }
void launchCardHand(const LaunchCardHand &, const u16 *) {}
void launchCardStageMade() {}
void launchCardCase(const u16 *, const u8 (*)[2]) {}
bool launchCardGo(u16 *, const u16 *) { return hostCard; }
#endif
std::string navSlotFile(int slot) { return gameTid[slot]; }
