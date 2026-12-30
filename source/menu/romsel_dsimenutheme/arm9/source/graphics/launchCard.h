#pragma once
#include <nds.h>
#include <gl2d.h>
// THE START AS THE PLAYER SEES IT: the clip becomes the label of the game's own cartridge, that stands for a moment, dives
// into the slot between the screens, clicks, and the game's colour opens from there over both of them (launchCardMotion.h).
// All of it is moved by the refresh interrupt with what the second engine can do by itself: the card is its free layer
// (BG2, the 32 KB behind the theme's picture, as topBox.cpp's box and clipFade.cpp's clip), the clip is its own layer made
// smaller, the theme's picture comes back under it, the colour is a window that changes from line to line. So the menu is
// free to check the game and to write what a start writes, and no picture is late because of it.
// NAV_LAUNCH_CARD=0 is the start as it was until Dec 2026.
#ifndef NAV_LAUNCH_CARD
#define NAV_LAUNCH_CARD 1
#endif
#if NAV_LAUNCH_CARD && !defined(HOME_GUEST)
#define LAUNCH_CARD 1
bool launchCardCan();                                   // the console has what it needs
void launchCardPress(bool leaves);                      // A: the tile gives, before anything is read; `leaves`: it stays let in until it jumps out
int launchCardTile();                                   // how many dots it has given
// Without a clip the tile itself is the card: it jumps out of the row, turns over on the way across the gap, and its other
// side has the label on it. What it is made of (0 the box, 1 the icon, 2 the left half of the frame), as the row draws it:
void launchCardPiece(int which, int x, int y, int flip, const glImage *image);
bool launchCardGone();                                  // the row shows its empty place (navRowTile.h, ThemeTextures::emptyPlace)
void launchCardFlight();                                // instead of launchCardClip, with the theme's picture up
bool launchCardHome();                                  // after launchCardBack: it lies in the row again
// The clip that is up is taken as it stands: `front`, its page, `page`, that picture in main memory, `colours`, its palette. From here on
// nothing is put on the stage's place until the theme's picture is there again.
void launchCardClip(const u16 *front, const u8 *page, const u16 *colours);
bool launchCardHoldsStage();
// From the hand, in Details: the card turns its label up where it is held and goes on as every card does, while the theme's
// picture takes the case's place. Its middle on the upper screen (1/16 dot), its size (of 1024), its turn (of 32768); `other`:
// what it shows behind (128 x 128), if it is held that way. Called back, it turns to the hand again; launchCardHome says when.
struct LaunchCardHand { int x, y, zoom, yaw; };
void launchCardHand(const LaunchCardHand &hand, const u16 *other);
// The open case without the card, rows 20 to 171 of the stage, and which groups of 8 dots (from, to) of each row the held card and its shadow
// have in the picture that is up, or is made for the way back. Null: not known, and the picture goes over into the other as it is.
void launchCardCase(const u16 *without, const u8 (*piece)[2]);
bool launchCardHoming();                                // it goes back: now the picture with the case is wanted
void launchCardStageMade();                             // the menu's copy of the stage is the one to be seen
bool launchCardGo(u16 *store, const u16 *label);        // `store`: 96 KB; the label (128 x 128) may be its last third
// Checked: it may dive when it has stood long enough. `two`: the game's colours, upper and lower, or null: it ends in white.
void launchCardReady(const u16 *two);
bool launchCardPaper();                                 // it is final and ends in the game's colours
bool launchCardBack();                                  // back to the clip; false: too late, it dives
bool launchCardCommitted();                             // it dives: nothing calls it back
int launchCardBackLeft();                               // after launchCardBack: refreshes until it has landed there, at the least
bool launchCardLanded(const u8 *page);                  // after launchCardBack: `page` is up again as the clip's page A
bool launchCardOn();
void launchCardOver();                                  // the start was refused after all: nothing of it stays
bool launchCardMoves();                                 // a start that is final has not come to its colour yet
int launchCardWaited();                                 // refreshes the card had to stand longer than it should
// The colour by itself, for a game that waits: no card goes in. Out of the slot over one screen or both, as at the end of every start; the menu goes on under it.
enum : unsigned { LaunchUpper = 1, LaunchLower = 2 };
int launchColourRoom();                                 // bytes it needs as long as it is on
bool launchColourOpen(unsigned screens, const u16 two[2], void *room);   // `two`: upper, lower. A second call adds the other screen. False: this console has it not
void launchColourClose();                               // back into the slot, twice as quick
bool launchColourOn();
bool launchColourWhole(unsigned screens);
void launchColourOver();                                // off at once, all as it was
bool launchColourHasFirst(u16 theirs);                  // the upper screen's first colour is the open one: `theirs` comes when that goes
void launchCardVBlank();                                // at the top of the blank: where things are
void launchCardVBlankLast();                            // at the handler's end: the dots that change, and the next colour lines
#else
#ifdef HOME_GUEST_HW                                    // Home has of it the tile (homeGuest/homeTile.h); the card is in its own scene (navEnding.h)
int launchCardTile();
bool launchCardGone();
void launchCardPiece(int which, int x, int y, int flip, const glImage *image);
void launchCardVBlank();
#else
static inline int launchCardTile() { return 0; }
static inline bool launchCardGone() { return false; }
static inline void launchCardPiece(int, int, int, int, const glImage *) {}
static inline void launchCardVBlank() {}
#endif
static inline bool launchCardHoldsStage() { return false; }
static inline bool launchCardOn() { return false; }
static inline void launchCardOver() {}
static inline bool launchCardMoves() { return false; }
static inline bool launchCardPaper() { return false; }
enum : unsigned { LaunchUpper = 1, LaunchLower = 2 };
static inline int launchColourRoom() { return 32; }
static inline bool launchColourOpen(unsigned, const u16 *, void *) { return false; }
static inline void launchColourClose() {}
static inline bool launchColourOn() { return false; }
static inline bool launchColourWhole(unsigned) { return false; }
static inline void launchColourOver() {}
static inline bool launchColourHasFirst(u16) { return false; }
static inline void launchCardVBlankLast() {}
#endif
