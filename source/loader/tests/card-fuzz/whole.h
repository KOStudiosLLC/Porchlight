#pragma once
// The loader's whole way to a game on this machine: the true main.cpp, conf_sd.cpp and what they call, up to the point where the
// second program takes over (runNds). The console's memory is there at its own addresses; the loader's own program is a place
// nobody may write to. The headers are the console's own (run.py: $LIBNDS).
#include "cardio.h"
#include <nds.h>
#include "configuration.h"
#include <map>

struct Clusters {   // what runNds is handed: the place of each file, as its number on this card
	u32 game, save, donor, quit, wide, apPatch, apPatchPost, savePatch, cheats, patchCache, ramDump, srParams, screenshots, overlays, musics, page, manual, font;
};
enum End { STARTED, STOPPED, MENU, HOMEBREW };   // STOPPED: a dead end, the player has to switch the console off
struct Whole {
	End end;
	Clusters to;
	configuration conf;
	int shot;            // where the next screenshot goes
	std::string words;   // MENU: the program that is started instead
};
extern Whole whole;
extern std::string wholeTable;                    // the card's first sector, with the list of its partitions; empty: there is none. Sector n * 0x100 holds a file system if bit n of its first byte is set
extern std::map<u32, u32> wholeList;               // the card's list of places: what comes after this one; where it says nothing the file ends
extern u32 wholeCluster;                           // so long is each place
extern u32 wholeKeys;                              // what the player presses
extern bool wholeAnswer;                          // what the player says when he is asked
extern bool wholeLocked;                          // the console was started by a program that locked the new hardware's switches: DSi games need a second game's sound program (donor)
void wholeCard();                                  // a good card with one game, its save and other things of the player's
End wholeStart(const char *ini = nullptr);         // starts the loader on the card as it is; CardIo's faults stay as they were set
bool sameCard();                                   // (after it) every file of the player's is as wholeCard() or remember() found it
void memoryThere();                                // (wholeStart does it)
void remember();                                   // what lies there now is what has to be there afterwards
#define TheMenu "sd:/_nds/TWiLightMenu/dsimenu.srldr"
extern std::string theGame;                        // the good game file
std::string goodGame(unsigned unitCode = 0);
