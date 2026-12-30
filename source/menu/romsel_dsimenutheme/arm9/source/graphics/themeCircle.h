#pragma once
#include <nds/ndstypes.h>
// ANOTHER THEME COMES: from the press on both screens close to the chosen tile in the new theme's own colour, and open out of the tile again as the new theme.
// It is the circle a game's start ends in (launchCard.cpp), by the same means: windows that change from line to line, moved by the refresh interrupt alone. So the
// program is free to bring the theme meanwhile, and nobody sees what it does to the screens once they are shut.
#ifndef HOME_GUEST
bool themeCircleCloses(u16 colour, bool its);    // its: the new theme's own; else that is not known yet. false: themeCircleCan() is
void themeCircleColour(u16 colour);              // now it is known: the shut screens go over to it
bool themeCircleCan();                           // this console, at this moment, has one
bool themeCircleOn();
bool themeCircleKnows();                         // it has the new theme's colour
void themeCircleShut();                          // waits until nothing of the old theme is seen
void themeCircleOpens(bool both);                // false: only the lower screen is ready, it opens as far as the gap between the two and stands there until it is said again with true
u16 themeCircleFirst(int engine, u16 colour);    // as homePaperFirst(): what an engine's first colour must be now, for a picture that has this one
void themeCircleOver();                          // at once: a page of its own takes both screens and does not come back
void themeCircleVBlank();                        // in the blank, before anything long
void themeCircleVBlankLast();                    // at the handler's end: the next picture's lines
#else
static inline u16 themeCircleFirst(int, u16 colour) { return colour; }
static inline bool themeCircleCan() { return false; }
#endif
