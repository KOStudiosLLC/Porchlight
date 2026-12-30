// THE GAME'S COLOUR OUT OF THE SLOT, IN HOME: as the menu ends every start (graphics/launchCard.cpp), from the click on. It runs by the refresh, whatever
// the first thread does: what a start still has to do lies behind it. It writes words of both engines that nobody can read back, and has two
// channels: only once the held game is closed for good, as for a clip's layer (homeClipLayer.h). The only file in Home that writes them.
#pragma once
#ifdef HOME_GUEST_HW
#include <nds/ndstypes.h>
#include <string>
void homeCircleReady(const std::string &path);  // first thread, once the cartridge dives: the game's colours and the memory. Without either the screens fade, as before
void homeCircleGo(int c);                       // `c` refreshes after the click; only the first call counts
void homeCircleVBlank();                        // after all others that write the screens' words
int homeCircleTakes();                          // refreshes from the click until it is whole; 0: there is none
bool homeCircleStands();                        // waits until it is whole. false: there is none, and nothing was waited for
void homeCircleHolds();                         // Home goes another way: no channel runs any more
void homeCircleOff();                           // that start does not come: what was there before
#endif
