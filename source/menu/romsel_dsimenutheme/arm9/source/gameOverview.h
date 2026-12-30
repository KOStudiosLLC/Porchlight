#pragma once
#include "navAhead.h"
#include <string>
#include "gameLaunch.h"

// True asks the existing browse launch path to play the selected game.
#ifdef WIDE_TILES
void gameOverviewWords(const std::string &filename, std::u16string &title, std::u16string &maker);   // for its page of wide tiles (pages/pageGameMenu.cpp)
// What is known about it: maker, year and kind in one line, and a text, UTF-8, a paragraph a line, whose it is in the last one. false: nothing. Read while the row rests; else now
bool gameOverviewAbout(const std::string &filename, std::u16string *line = nullptr, std::string *text = nullptr);
#endif
bool gameOverview(const std::string &filename, bool *dsiBinariesFound, bool *dsiBinariesChecked, const GameLaunchCheck &prepareLaunch, const GameLaunchColours &colours, const GameLaunchStays &stays = {});
#ifndef HOME_GUEST
void gameOverviewLeft();   // the start its page was left standing for came to nothing: it goes, unseen (the screens are out)
#else
inline void gameOverviewLeft() {}   // Home leaves with its start
#endif
bool gameOverviewReads(const std::string &filename);   // ... has something left to read or to paint
bool gameOverviewAhead(const std::string &filename);   // a step of the selected game's page while the row rests; true: it used the card
#ifdef NAV_AHEAD
void gameOverviewThemeCame();   // what is kept of a page is broken into lines by the last theme's letters
// Details begun by the refresh that takes Y (navEarly.h).
bool gameOverviewEarlyReady(const std::string &filename);
void gameOverviewEarly();       // interrupts masked: its inks
void gameOverviewEarlyBack();
#endif
