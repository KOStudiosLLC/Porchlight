#pragma once
#ifdef HOME_GUEST
#include <string>
#include "homeGuestAbi.h"
#include "home_switch.h"
// Validated, bounded ROM/save identity captured by the loader, or nullptr.
const HomeGuestGameInfo *homeMenuPausedGameInfo();
// Called only by the shared browser's judged launch action. No card writes or
// loader calls: a matching paused game takes the same resume path as POWER/B.
bool homeMenuResumeSelection(const std::string &path);
// Build the one-shot switch record only after the browser's confirmation.
bool homeMenuSwitchSelection(const std::string &path, unsigned targetIndex);
// After a Close that stays: the whole menu comes, opens at this tile (a file, a folder or "..") and does `what` (home_then.h).
// True: the exit is under way. A name too long for the record: the menu alone.
bool homeMenuAsk(const std::string &folder, uint32_t mark, bool recent, unsigned what);
bool homeMenuSwitchAvailable();
#ifdef HOME_GUEST_HW
bool homeMenuCanStay();
bool homeMenuPlan(HomeSwitchRequest &request, const std::string &folder, uint32_t mark, bool recent, unsigned what);
bool homeMenuSend(const HomeSwitchRequest &request);
#endif
bool homeMenuClose();
#ifdef HOME_GUEST_HW
bool homeMenuStartPaper(const std::string &path, unsigned short two[2]);   // the colours in which a start of the selected row ends, upper and lower screen; false: it fades
#endif
bool homeMenuCanStay();   // this loader lets Home stay without a held game, and it can be asked now
bool homeMenuGiveUp();    // Close, and Home stays the menu: true: the game is given up from here on. false: this loader cannot, or not now
bool homeThenAsk(unsigned what);   // fileBrowse.cpp: the whole menu comes and does it (home_then.h). Returns only if it can not: false
void homeAskClose();      // fileBrowse.cpp: "Close game?", its ending on a yes. homeMenuStayed() says how it went
void homeSoundReply(unsigned which, int rate);
bool homeMenuStayed();    // no game is held any more
bool homeBlankStands();   // interrupts off: may what the last blank would have sent still go out in this refresh?
void *homeMenuClosedRoom(u32 *bytes);   // ...and its first memory is Home's, once the loader has said so (HGA_BOOT_OPENED); null: not (yet)
bool homeMenuCardGone();  // ...and the memory card is out (asks the card once a second; main thread)
bool homeMenuPowerTaken(); // ...and POWER was tapped since the last call
bool homeMenuLeaving();   // an exit has been asked for, by whatever: nothing more is drawn
void homePlayFromMenu(const std::string &name, unsigned index);
void homePlayFromHand(const std::string &name, unsigned index);     // out of the open box, the row stands below again: its bar says what the keys do
bool homeClosePromptVisible();
bool homeMenuPausedSelection();
const u16 *homeMenuOpenPicture();      // ... and this is another open game than the held one: its last picture, 128 x 96
bool homeMenuHeldBox();   // ... and this visit has no picture of it: its box stands for it
inline bool homeMenuPictured() { return homeMenuPausedSelection() && !homeMenuHeldBox(); }   // its picture stands for it. Without one it is a game of the row like any other
void homeMenuSelect(const std::string &path);
bool homeMenuSaveLost();     // the memory card refused a piece of the held game's last save
bool homeMenuSaveLostDue();  // ... this visit has not said so yet, and its page stands lit
bool homeMenuSaveLostTake(); // the same, once a visit
bool homeMenuPreparing();
#ifdef HOME_GUEST_HW
void homeMenuReopen(uint32_t tile, bool finish = false);   // finish: a change to the files stopped half way; as it comes up it puts that right
bool homeMenuReopenTile(uint32_t &tile);
bool homeMenuReopenFinishes();   // true once: it was built anew for that
#endif
void homeMenuPageReady();
#endif
// While this page is compared with the picture of it that the loader shows at the next visit, nothing on it moves by itself.
// In the menu: while it makes that picture for the program it is about to start (fileBrowse.cpp, homePageAhead); the words are Home's then.
#if (defined(HOME_GUEST_HW) && HG_SAYS_ABI_MINOR >= 9) || !defined(HOME_GUEST)
extern volatile bool homePageStill;
#else
constexpr bool homePageStill = false;
#endif
#ifndef HOME_GUEST
bool navTileWaits(int slot = -1);           // the game on this tile of the page is one that waits (fileBrowse.cpp); -1: the selected one. Only that one is known
#endif
