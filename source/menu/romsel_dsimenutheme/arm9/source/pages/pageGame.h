#pragma once
// One game's page: Play or Resume, Save slot, Cheats, Manual, Box, About, Options. A line is there only where there is something behind it.
#ifdef WIDE_TILES
#include "tilePages.h"
#include <string>
struct GameSays {                     // what is known of the game
	std::u16string title, maker;
	bool paused = false;              // it waits: Resume
	int slot = -1;                    // the number of its save, 0 to 9; -1: there is none to choose
	int cheats = -1;                  // so many are on; -1: there are none for it
	bool manual = false, box = false, about = false, options = false;
};
namespace GamePage {
enum Left { Play = 1, Cheats, Manual, Box, About, Options, Tests };   // Tests: test builds only; TilePages::out(): what the player wants now, where no page of its own does it
// ---- from the program
void says(GameSays &);                // each time the page comes; it may read the card
int cheats();                         // GameSays::cheats alone: back from their pages
bool saved(int slot);                 // is there a save of this number
bool keep(int slot);                  // from now on this one; false: the card has not taken it, and the old one counts
std::unique_ptr<TileSheet> deeper(Left);     // the page behind a line; none: the page leaves with its number
std::unique_ptr<TileSheet> refused();        // the message that keep() came to nothing
}
std::unique_ptr<TileSheet> gamePage();
#endif
