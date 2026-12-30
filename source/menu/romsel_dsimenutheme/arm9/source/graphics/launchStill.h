#pragma once
// THE START OF A GAME THAT WAITS (homeWaits.cpp): no cartridge goes in, for the game is in already. Its own picture, as it was when it was left (home_hop.h
// HOP_PICTURES), stands on the upper screen until the game itself is there. Below, the menu's page stays until then, or the game's own lower picture where its place has one.
// The loader's other player (waitscene.h WAIT_STILL, boot:/0still.bin) leaves both as they are, so from launchStillGo() to the game nothing on them changes.
#include <string>
#ifndef HOME_GUEST
// Has the place this game waits in, with this save, a picture? 0: no. Else its number, and from bit 8 on the word beside the picture (home_hop.h, +55).
unsigned homeWaitsPicture(const std::string &game, const std::string &save);
// The menu goes and the picture comes. After every check: what is asked, is asked before. `of`: homeWaitsPicture's; `two`: the game's colours, upper and lower.
// False: it could not be read; the colour is on both screens then, and the start goes on as any other from there.
// Ready before A: the picture of the place with that number, for the tile that rests under the frame; a small step a call, true while there was one to do. 0, or another: the
// one that is ready goes. Not there yet at A, or no memory for it: it is read then.
bool launchStillAhead(unsigned number);
void launchStillAheadDrop();
bool launchStillGo(unsigned of, const unsigned short *two, void *room);      // two: the game's colours, upper and lower, or null; room: launchColourRoom() bytes, or null
void launchStillWhole();                                         // waits until it has come up out of the colour
// The same out of a colour that is on both screens already: Home's Switch and a restart that go straight on, where no menu is ever set up (homeSwitchStraightOn).
bool launchStillStraight(unsigned of);
bool launchStillOn();
unsigned short launchStillLeading();   // the menu's page's leading colour (draw2d.h d2BaseLeading), as it was before the picture came; 0: no page was seen
void launchStillOver();                // the start was refused after all: the menu's own picture memory as it was, both screens out
#else
static inline bool launchStillOn() { return false; }
#endif
