#pragma once
#include "navAhead.h"
#include <gl2d.h>

// Only explicitly scoped carousel sprites move. Background, title and footer
// remain anchored. DSi/non-macro only.
bool navTransitionBegin(bool vertical, int direction, bool page = false);   // page: the same folder goes on, only its tiles move
bool navTransitionKeep(bool recentRow);     // out of sight: waits until that row, set up as the live one, has its whole picture
bool navTransitionKeeping();                // the row must be drawn at this blank though nothing on it moved
bool navTransitionKept();   // is the row on the screen at hand as a picture?
void navTransitionForget(bool recentRow);   // what that row shows has changed behind its picture
// That row stands in this folder from now on: what `front` draws comes into its picture, and these lines go out of the words over it.
void navTransitionStandsIn(bool recentRow, int folder, void (*front)(), int line, int lines);
void navTransitionThemeCame();              // both rows, and the words of the neighbours: they are in the last theme's letters
void navTransitionLabel(const glImage *was, const glImage *is);   // only the word under its tile has: both pictures stay at hand, with the new word
void navTransitionCorners(int view, bool left, bool right);   // which page arrows that view has
void navTransitionBeside();                 // VBlank handler: what goes with an up/down slide beside the row: button hints, page line, page arrows
void navTransitionBesideLate();             // the same handler, after the commits: what had no time before them
bool navTransitionActive();
bool navTransitionLanding();                // a row from above or below has only just come to rest
bool navTransitionCanRender(); // Hold the captured frame until its texture snapshot is ready.
bool navTransitionHolding();
bool navTransitionRowComing();   // another row is on its way in and its list is not read yet
bool navTransitionEarly(int travelDirection);   // navEarly.h: from the VBlank handler
bool navTransitionEarlyAside(int travelDirection, bool page = false);   // the VBlank handler, for a folder or a page
void navTransitionEarlyBack();
#ifdef NAV_AHEAD
// The words of the title panel for the neighbours of the selected tile, drawn ahead (way 0 left, 1 right). key: tile and page.
bool navSideWordsHave(int way, unsigned key);
bool navSideWordsDraw(int way, unsigned key, void (*draw)());
void navSideWordsEarly(int way, unsigned from, unsigned to);       // the VBlank handler: with the next frame
void navSideWordsEarlyBack(int way, unsigned from, unsigned to);
void navSideWordsDrop();   // the browse loop writes the new title itself, before that frame
#endif
unsigned navTransitionTurns();   // how many times one row has taken another's place
// Up and down again while the other row's list is still being read: both rows are there as pictures, so the slide just turns
// round, as often as it is asked. The browse loop is that many presses behind; it takes them (navTransitionCaughtUp) before it
// lets a row land, and only the last one counts.
bool navTransitionTurnAhead(int travelDirection);   // the interrupt that reads the press
unsigned navTransitionAhead();
void navTransitionCaughtUp(unsigned presses, bool shown);   // shown: the presses are gone without an answer, the slide turns back for them
bool navTransitionPlay(unsigned arrows = 0, unsigned ends = 0, int slot = 0);   // the row lands; false: there are presses to take first.
                                             // The rest is for navEarlyArm: the way back is open from the same moment
void navTransitionFinish();
void navTransitionVBlank();
// Main-thread checkpoint; never format or write a log from the VBlank IRQ.
void navTransitionReport(void *file);
void navTransitionFrameBegin();
void navTransitionFrameEnd();
void navTransitionRowBegin();
void navTransitionRowEnd();
// What a piece of the row does while another row takes its place from above or below: it goes with its row, or it belongs to the
// frame in the middle, which stands: below the pictures, one of those pictures, or above them.
// Behind: the row's own tile in the middle, which the frame's stands for.
// Front: the front of the folder the row stands in (navInFolder.h): before the tiles, behind the frame in the middle.
enum class NavRowPart : unsigned char { Slides, Behind, Under, Rides, Over, Front };
void navTransitionFolder(int which);         // the folder the live row stands in, -1 none: before its first tile
void navTransitionFrontComes();              // the live row's front is drawn next
void navTransitionRowPart(NavRowPart part);
void navTransitionRowTile(int beside);  // what is drawn from now on belongs to this tile, counted from the chosen one
void navTransitionRowTiles();           // the row's tiles are drawn, the frame's own is next: what is on its way out goes over them
// The same row in another order (graphics/navRowDeal.h). to[k + 3]: the new place of the tile that stands k beside the chosen one,
// NavRowDeal::Bare for an empty place. from[k + 3]: the old place of the one that belongs there.
bool navTransitionDeal(const signed char (&to)[7]);
void navTransitionDealt(const signed char (&from)[7]);
int navTransitionDealShift(int beside);   // how far off its place that tile of the row that comes is drawn
bool navTransitionDealing();
void navTransitionRowFace(bool only);   // what is drawn from now on shows only inside the face of the frame's tile
void navTransitionRowPause(bool paused);     // inside the row's scope: what is drawn meanwhile stands still (the tile carried over the row)
void navTransitionSprite(int x, int y, int flip, const glImage *image);
bool navTransitionOwnsText();

// A folder's games go to and from their tiles (navFolderFall.h), from the VBlank handler. How far the row that leaves (going) or the one
// that comes stands from its place; and a picture that is lifted off the row that leaves: its tile goes on without it. x, y: its
// middle as the row stood. False: that row is not a picture yet.
int navTransitionRowAt(bool going);
bool navTransitionLifts(int x, int y);
void navTransitionIconUpload(int startLine, int endLine);
