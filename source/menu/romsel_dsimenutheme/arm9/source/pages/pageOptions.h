#pragma once
// One game's options, and what each button does in it. A tile says the value that counts at the next start, never "Default".
// What is kept is what today's page keeps: loadPerGameSettings() before, savePerGameSettings() after, and between them only their variables change.
#ifdef WIDE_TILES
#include "tilePages.h"
#include <string>
enum OptionLine : u8 { OptLanguage, OptButtons, OptColours, OptRunIn, OptCpu, OptLoading, OptBackground, OptVram, OptLines, OptArtwork = OptLines, OptGenre };   // in this order on the page; the artwork, no wish for a start, behind the language
struct OptionsSays {                  // what is known of the game; `counts` is what a start goes by where the game has no wish of its own
	bool paused = false;              // it waits
	u8 there = 0, fixed = 0;          // a bit for each line; fixed: it is there, pale, because a list keeps this game from it
	bool homebrew = false;
	bool half = false;                // its file has a DSi half
	bool dsi = false;                 // counts: it runs in DSi mode
	bool fast = false, table = false; // fast: other colours come with 133 MHz, from the original ones here or, `table`, from the screen's own that are on for all games
	bool kernel = false;              // in DS mode the flashcard's own program starts it, and that knows no language
	int language = 1, console = 1;    // counts, and the console's own: 0 Japanese, 1 English, 2 French, 3 German, 4 Italian, 5 Spanish, 6 Chinese, 7 Korean
};
namespace OptionsPage {               // ---- from the program
bool load(const std::string &file, OptionsSays &);     // false: the card has not given them or the game, for the reason of why()
bool save(const std::string &file);   // false: the card has not taken them
enum Why : u8 { Card, Full, Damaged, Slots, Unsure, Away };
Why why();                            // ... the card; it is full; the file of this game is damaged; no place left among the games that have options of their own; nobody can say whether they arrived; a paused game keeps the way shut
const char *genre(int by);
bool artTwice();                      // its box, card or manual are there twice, as they were made and in English (navArtwork.h)
bool artOriginal(); void artTurn();   // which is wanted; the other one from now on, kept by itself in the library's list
bool shows(std::u16string_view);      // the letters on the tiles have every one of these signs
}
std::unique_ptr<TileSheet> optionsPage(std::string file, std::u16string name);   // the file as in the row, the game's name; or the message that its options cannot be read
std::unique_ptr<TileSheet> buttonsPage(std::u16string name, bool paused);    // it changes the variables only: whoever opens it keeps them
#endif
