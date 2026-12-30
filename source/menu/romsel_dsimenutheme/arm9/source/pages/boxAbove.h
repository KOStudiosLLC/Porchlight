#pragma once
// While a game's page lies over the row its box stands on the upper screen: the clip turns into it as the page comes, and it into the clip when the page has gone.
#ifdef WIDE_TILES
bool boxAboveThere();       // the selected game has a box to show. It asks the card
void boxAboveBegins();      // the page has been opened
inline bool boxAboveIs = false;             // (here: in Home the rest of it lies in a page of code that is not always there)
static inline bool boxAboveOn() { return boxAboveIs; }
void boxAbove();            // once a refresh, in place of rowAbove()
void boxAboveEnds(bool starts);        // the page has gone; starts: the game is started from the row now, out of the box that stands
#else
static inline bool boxAboveOn() { return false; }
static inline void boxAbove() {}
#endif
