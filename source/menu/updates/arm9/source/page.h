#pragma once
// The two screens. Above lives the porch of the start (../porch, BOOT.NDS's own scene). Below stand the pages (tileOwn.h) until somebody says "Update now": then the
// page drops away, and the rest of the porch was behind it. Its word lights up with the work, its railing says how it goes.
#include <nds.h>
void pageInit(void);                            // both screens black; the upper picture lives from here on, by an interrupt and a thread of its own
void pageShow(bool on);                         // out of the black and into it, a step a picture
bool pageStands(void);                          // it neither fades nor moves
void pageDark(bool on);                         // the lid: black at once
void pageLeave(void);                           // black by colour, for the menu to open out of

enum class PageLower : u8 { Tiles, Waits, Moves, Porch };
PageLower pageLower(void);                      // Waits: a picture of the porch stands while the page behind it is made ready
void pageFalls(void (*drop)(void));             // Tiles: the page as it stands drops away. drop: closes it, once nobody sees it
void pageReturns(void);                         // Porch: from here on a page can be opened again, unseen
void pageRises(void);                           // Waits, and that page stands: it comes up, the same way back
void pagePorch(void);                           // out of the black: all of the porch, there was never a page
void pageTiles(void);                           // in the black: none of it below any more

void pageLight(unsigned thousandths);           // how much is done: 1000 lights all of the word but its last letter, that one is BOOT.NDS's
bool pageLit(void);                             // the light is there
void pageWaits(bool unknown);                   // nobody knows how long: the dark word breathes
void pageSays(const char *left, const char *right, bool stop);        // the railing; stop: "B Stop" on the board beneath
