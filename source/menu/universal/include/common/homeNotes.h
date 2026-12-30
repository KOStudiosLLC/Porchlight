#ifndef HOME_NOTES_H
#define HOME_NOTES_H
#include <stdint.h>
#include <string>
#include <vector>
#include "common/startedByHome.h"

// What was chosen in Home and belongs into the menu's own files: Preferences, the default folder, "Remove from Recent".
// Home cannot write those files. It leaves a note in the last places of the store of the games' own settings
// (homeSettingsStoreFormat.h), whose pair of copies survives a power cut and a pulled card; whoever loads settings.ini or
// nav-library.ini lays the notes over it, Home itself too.
// Every note has a number, higher than all before it, and each of the two files says which one it has seen last
// (HOME_NOTE). The number is written with the values, so a note counts once: it can lie there still (the power went, or
// the place could not be emptied), and never comes back over what was chosen after it. The menu empties the places once
// both files are on the card.
namespace HomeNotes {
struct Preferences { int start, caseArt, browseAll, preview, sfx; };

// Newer than `seen`: laid over the values. The number the file has seen now.
uint32_t overSettings(uint32_t seen, std::string (&folder)[2], int &preview, int &sfx);
uint32_t overLibrary(uint32_t seen, int &start, int &caseArt, int &browseAll, std::vector<std::string> &gone);

// A waiting game that was closed over a program whose loader can not empty its place (home_hop.h): this very stay of it, by its turn and its time. The list
// leaves it out from then on, and the menu empties the place before it looks at the places itself.
bool shutPlace(unsigned place, uint32_t turn, uint32_t left);

// The games that were closed after they had been gone into: their places are empty and tell nobody any more when they were played (homePlaces.h). Those of the notes
// after `seen`, with a count above `before`.
void closedOnes(uint32_t seen, uint32_t before, std::vector<HomeStarted::Visit> &played);
#ifdef HOME_GUEST
bool keepPlayed(const std::string &path, uint32_t turn);
bool keepShut(unsigned place, uint32_t turn, uint32_t left);
bool can();                                        // this loader takes notes, and they could be read
// On the card when true. False: no place, no answer, or a path too long for a note; nothing has changed.
bool keep(const Preferences &chosen);
bool keepFolder(int device, const std::string &path);
bool keepGone(const std::string &path);
void playedAgain(const std::string &path);         // a game starts: no longer gone, should it have been
#else
bool waiting();                                    // notes lie there
void empty(uint32_t settingsSeen, uint32_t librarySeen);   // both numbers as they are on the card
#endif
}
#endif
