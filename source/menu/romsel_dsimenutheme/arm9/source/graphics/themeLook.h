#pragma once
// What the pages of wide tiles take from the theme on screen (tileLook.h: tile, frame, short title box, pointer, colours), in the menu and in Home.
// It is worked out once: beside the resting row, by a thread below the menu's own, and then kept on the card in extras/look.bin together with the
// lower screen as such a page has it. The next start reads it from there. It cannot be an old one: the file carries a sum over everything it was
// made from (both lower pictures, tile, frame, pointer, the user's colour in them, the letters' colours and strengths, the places out of theme.ini).
#ifdef WIDE_TILES
#include "tileLook.h"
const TileKept *themeLook();                     // null: not there yet
const TileKept *themeLookNow();                  // the same, and waits for it when it is not there. null: no memory, or no theme in the DSi's manner
void themeLookBox(const TileKept &, u16 *to, u16 *room);   // the lower screen with the short box, no words and no pointer in it; room: TileBoxRoom dots
const TileTheme &themeLookTheme();               // while themeLook() is there: what it was made from, for tileLookGrown(). It lies in the theme's own pictures
#ifdef HOME_GUEST
bool themeLookStep();                            // while the row rests: a step towards it, 7 ms at most. false: nothing left to do
bool themeLookYields();                          // a key or a tap waits for this thread
#else
void themeLookStep(bool quiet);                  // the page's loop at rest, nobody at the card: a step, 7 ms at most. quiet: nothing moves, so the file may be written as well; not: beside a clip
bool themeLookRests();                           // nothing left to do
void themeLookDrop(bool themeGoes = true);       // no thread of ours works any more, and its memory is back. Before the theme goes, and on the way out to a game or a page; false: another theme is only being prepared, what is known of this one stays
void themeLookSettleNow();                       // on the way out to a game: what is worked out and was not written yet, because it has not been quiet, is written now
bool themeLookGivesWay(bool mayWait);            // a request was refused (navNoMemory.cpp). true: something was given back
#ifdef TILE_COUNTS
struct LookCount { u32 sum, read, picture[2], thread, alone, put, putMost, box, stackLeft, heapBefore, heapLeast, state, gaveWay, drop, stops[12], puts, reads, letters[4], key[2], grown[10], edge[9], edgeLines[9], longest[10], from, until; };   // ticks and bytes; longest: the longest step of each kind (At); from, until: when the first step began and when it was there
extern LookCount lookCount;
void themeLookTest();                            // worked out once more with the menu standing still, for its time alone
#endif
#endif
#endif
