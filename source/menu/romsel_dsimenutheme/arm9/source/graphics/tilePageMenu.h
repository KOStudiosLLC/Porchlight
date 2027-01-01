#pragma once
// A page of wide tiles (tilePage.h) in the menu and in Home: its letters, its place in video memory, the title box, the bar and the pointer.
// Built in with WIDE_TILES=1 only. A page is opened by whoever has the main loop; he goes on calling tilePagePass() until he closes it, and what moves
// above goes on beside it. In Details a tap on SELECT opens the test pages instead of the cover.
#ifdef WIDE_TILES
#include "tilePage.h"
#include <string>
bool tilePageOpen(TileTable &, int icon, int first = 0);   // icon: the row's tile whose little picture stands in the box, -1: none. false: no memory, and nothing has changed
#ifndef HOME_GUEST
void tilePageOutOfNotice();              // the next page opens out of the notice that was taken (navHudNotice.h, hudNoticeTake()), if it is a page of text and the row stands behind it; else as always
bool tilePageUp();                       // one is open, or on its way: the row's keys are not the row's
#endif
TileEvent tilePagePass();                // once a pass
void tilePageClose();
void tilePageRowNamed(const std::string &folder);   // the folder in the row's title box has another name now: on the way back the box says that one
bool tilePageAhead();                    // while the row rests: the lower screen such a page has, once for each theme (30 ms). true: it was done now
bool tilePageGivesWay();                 // no memory: it is made again when it is wanted
void tilePagePressed(bool down);         // the row's key has been pressed for a page: it gives at once, while the page is made ready behind it. false: no page comes after all
void tilePageTest(void (*beside)());     // in builds with TILE_TESTS=1, in others nothing: pages of 1, 2, 4, 12, 80 and 1,800 lines, X: the next one, A: one out of the line, B: back, START and SELECT: "What's new" and "Version history" from the card. beside: what else the caller does every pass
// ---- the vertical blank
unsigned tilePagePad(unsigned pad);      // the handler's sample of the pad: the page's own while it is up
int  tilePageSinks();                    // so many dots the row's key has given
bool navTilePicture(int slot);            // (graphics.cpp) this tile has a little picture of its own to show; a folder may have none
int  navTileTexture(int slot);            // and what its tile is drawn from
bool navTileTabbed(int slot);             // its tile and its key have a folder's tab (navFolderShell.h)
int  navTileOpens();                      // so far from the key's left edge a picture on its tile can be seen
int  navTileWordTexture();                // the word on the row's key; -1: none
bool tilePageFrame(bool &again);         // the handler's drawing: true, the lower screen is the page's
extern void (*volatile tilePageAlso)();   // in the menu: more sprites of a page that draws itself, over the frame's in every scene that is drawn (TilePage::beside()); null: none
bool tilePageHolds();                    // before it: the scene that waits is not whole yet, it stays for the next blank
bool tilePageBlank();                    // the layer, in the blank that shows the scene (d2VBlank); false: it is not to be seen
void tilePageIsr();                      // at the handler's end: how long it took (TILE_COUNTS)
#else
static inline unsigned tilePagePad(unsigned pad) { return pad; }
static inline int tilePageSinks() { return 0; }
static inline bool tilePageFrame(bool &) { return false; }
static inline void tilePageIsr() {}
static inline bool tilePageUp() { return false; }
#endif
