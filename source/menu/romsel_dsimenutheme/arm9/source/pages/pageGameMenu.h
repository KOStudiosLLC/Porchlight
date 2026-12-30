#pragma once
// Y on a game: its page of wide tiles over the row (pageGame.h). Built in with WIDE_TILES=1 only.
#ifdef WIDE_TILES
#include <string>
#ifdef HOME_GUEST
#define GAME_TILES_START(...)
#else
#include "../gameLaunch.h"
#define GAME_TILES_START(...) , __VA_ARGS__
#endif
bool gameTilesBoxComes(const std::string &path);      // its box comes above with its page: the clip gives way to it
bool gameTilesFor(int slot);           // Y opens a page for this tile
void gameTilesAhead(const std::string &path, const std::string &name);     // the game rests in the row: what its page will say is read before anybody presses, a small step a call
bool gameTiles(const std::string &path, const std::string &file, bool *dsiBinariesFound, bool *dsiBinariesChecked
               GAME_TILES_START(const GameLaunchCheck &checks, const GameLaunchColours &colours, bool *hand));     // true: the player wants to play it. The row starts it, as A there does; hand: the card has gone down out of the hand already, and all has been checked
#endif
