#pragma once
// Browse opens on the games: the row of the folders that hold them (navGamesFound.h), kept on the card and found again behind
// every start.
// The row is a real folder, the one the finding opened last (row().base, "sd:/roms/nds" on most cards): what is done in it is
// done there, as ever. Folders without a game are left out of its list, and what lies elsewhere stands behind its own: those
// entries carry their whole path. Games in no folder, when they are many, stand in letters: a letter is a place in that folder
// and no folder of the card.
#include "navGamesFound.h"
#include <string_view>

namespace NavGames {

enum class At : uint8_t { Folder, Row, Letter };

int grouping();
inline bool grouped() { return grouping() != 0; }
bool wanted();                       // the setting says Games, and this is a card and a view that can have it
bool on();                           // and the row is known. Until then everything is as with the whole card.
bool none();                         // on, and the card has no games
At at();
int letter();                        // which of row().letters, At::Letter only
std::string key();                   // of the place Browse stands in, for what is remembered of it: the folder's path, or "games:/A - C"

const Row &row();
std::string device();                // "sd:" or "fat:", in front of every path of the row
std::string home();                  // the row's own folder: ms().romfolder in the row and in its letters
std::string pathOf(int letter);      // "games:/A - C", the whole path of a letter's entry
int letterByPath(const std::string &fullPath);         // and back; -1: another path
std::string firstGame(int which);
std::vector<std::string> firstGames(int which, int most);   // whole paths
bool letterGames(int which, std::vector<Loose> &to);   // read from the card
bool gone(const std::string &path);  // taken away since the row was found (`path` without the device)

// Another system's folder is shown by its name ("Game Boy Advance" for gba); any other by its own.
std::string label(const std::string &fullPath);
std::string shownInRow(const std::string &name);       // of an entry of the row, by its name there
// What the folder Browse stands in is called there, and how many games it has: letters and other systems. Any other: no name.
struct Under { std::string name; int games = 0; };
Under under();

// B in a folder of the card: true, it leads to the row; false, to the folder above, which lies in a folder of the row itself.
bool folderEndsInRow(const std::string &folder);
void entered(const std::string &listing);              // a folder is opened from this listing: one that is not of the row is where B leads back to
std::string folderInRow(const std::string &folder);    // the entry of the row this folder is, or lies in; "": none

void init();                         // a start: the kept row is read
int letterMark();                    // the same as it was last set, without asking whether the row is there: for the refresh interrupt
void goLetter(int letter);           // from the row; -1: back to it
bool goKey(const std::string &key);  // to a letter that was remembered; false: none of that name
std::string mark();                  // what Home hands to the menu for the place it stands at: a letter's first, or ".." for no letter
void goMark(const std::string &mark);
void goGame(const std::string &fullPath);              // to the place that lists this game
bool settle();                       // Browse stands above the row, or in a folder that is gone: to the row. True: it moved

#ifdef HOME_GUEST
inline bool service(const std::vector<std::string_view> &) { return false; }
#else
void prepare(const std::vector<std::string_view> &extensions);
void dropPending();
bool service(const std::vector<std::string_view> &extensions);   // a step while the row lies still; true: the card was used
#endif
bool renewed();                      // the row is another one than when this was last asked
#ifdef HOME_GUEST
inline void heard(const char *) {}
#else
void heard(const char *path);        // something was written there (navFsHooks.cpp); null: nobody knows where
#endif
void look();                         // it may have changed all the same: found again

} // namespace NavGames
