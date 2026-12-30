#pragma once
#include <string>
// THE FOLDER ONE STANDS IN, of 25 December 2026. Inside a folder its tiles stand in it: its coloured back with the tab behind them, its
// front before their feet, with its picture, its name and which of its tiles is in the frame. It is the folder that opened on the upper
// screen, in the same colours, and it comes and goes with its row. Recent, and the row of the folders itself, stand on the wallpaper.
// Home: all of it is the cold page "shelf" (coldTiles.cpp has the ways in), and its dots are asked for when a folder is opened: without either
// the row stands on the wallpaper.
#ifndef HG_PAINTED
#define NAV_IN_FOLDER 1
#endif
#ifdef NAV_IN_FOLDER
void navInFolderRow();          // the browse loop: a list has been read, before its first picture
void navInFolderBehind(int total, int place, int line, int lines);   // Recent is on the screen, and Browse behind it gets its folder now (Home, after a Close): the number that stands on it, and the lines that named the place without one
void navInFolderAhead(const std::string &path, int total);   // the browse loop: the row rests on this folder, whose list lies ready with so many games: its front is made now, not after A
void navInFolderAheadStays();   // while it rests on: what has been cut for that front is let go after 40 refreshes unless it is asked for again
void navInFolderThemeCame();    // its front and its back are painted from the theme's folder tile
int navInFolderStands();        // whose colours the live row stands in (0, 1); -1: in no folder
bool navInFolderNamed();        // the folder says itself where one is: no line over the title
void navInFolderCount();        // the main loop, with a title: the list one stands in may have become longer or shorter in its place
void navInFolderLifted(bool on);    // a carried tile has been taken up into the row above the folder: no folder stands there; or it is back
void navInFolderFront(int slot);    // the refresh interrupt, in the row's drawing: the front, with this slot's place in the list
#else
static inline void navInFolderRow() {}
static inline void navInFolderBehind(int, int, int, int) {}
static inline void navInFolderAhead(const std::string &, int) {}
static inline void navInFolderAheadStays() {}
static inline void navInFolderThemeCame() {}
static inline int navInFolderStands() { return -1; }
static inline bool navInFolderNamed() { return false; }
static inline void navInFolderCount() {}
static inline void navInFolderLifted(bool) {}
static inline void navInFolderFront(int) {}
#endif
