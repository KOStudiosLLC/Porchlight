#pragma once
// A game's cheats on the lower screen: the plain ones, "All cheats" with its groups, one group. A change is written at once: nothing to save, nothing to throw
// away. What the game's list holds is gone over once, in small steps while the game rests in its row, and kept: no page and no way back waits for the card.
// In the menu only. In Home the card can only be read (navFsHooks.cpp), so there is no line "Cheats" there.
// Only for a game cheats are offered for today (perGameSettings.cpp, showCheats): no homebrew, no DSiWare.
#ifdef WIDE_TILES
#include "tilePages.h"
#include <string>
namespace CheatPages {
// path: the game's file, the same words for all of them. With its folder; if it is the name alone, the folder one stands in counts as well.
bool ahead(const std::string &path);  // a step further, at most about one read of 4 KB; true: all of it is known. Another path begins anew. Until then 9 KB are held, afterwards what the first page shows (3 KB)
void forget();                        // gives it back. A page that is open keeps what it shows
int on(const std::string &path);      // so many are on, for the line "Cheats" on the game's page; -1: there are none for this game. What is not known yet it reads now
std::unique_ptr<TileSheet> page(const std::string &path, std::u16string game);     // the page behind that line; game: its name, for the second line. None: no memory
}
#endif
