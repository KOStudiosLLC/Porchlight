// The refresh that reads a press starts its movement. The browse loop reads its keys after the refresh and its answer is drawn
// by the next one: a frame lost on every press. So while it waits with nothing else to do, the loop says what each arrow would
// do (navEarlyArm); the VBlank handler starts exactly that when the arrow comes in, and the loop, which finds the same press in
// its queue, does the rest of it and finds the movement under way. A press that turns out to belong to something else is taken
// back (navEarlyCancel). One arrow alone, never with another key down. A, B, L and R the same where they turn the whole row.
#pragma once
#include <nds/input.h>
enum NavEarlyEdge { NavEarlyLeftEnd = 1, NavEarlyRightEnd = 2, NavEarlyABack = 4, NavEarlyFolderSheet = 8, NavEarlySameTop = 16, NavEarlyLGlides = 32, NavEarlyRGlides = 64 };   // ABack: A on this tile leads out of the folder; SameTop: up/down keeps what stands on the top screen
// LGlides, RGlides: no page that way, the button takes the row to its first or last tile. It sets off for the next tile at once and
// goes on from there when the tiles at the far end have been read.
constexpr unsigned NavEarlyAside = KEY_A | KEY_B | KEY_L | KEY_R;                     // a folder or a page
constexpr unsigned NavEarlySheets = KEY_SELECT | KEY_Y;                               // the SELECT menu (or the folder's sheet) once SELECT is let go; Details
void navEarlyArm(unsigned arrows, unsigned ends, int slot, unsigned page = 0);   // page: of navEarlyWordKey, 0 no words ahead;
constexpr unsigned navEarlyWordKey(unsigned page, int slot) { return page * 64 + slot + 1; }
                                                              // arrows: KEY_ bits it may start; ends: at these ends the row only gives
void navEarlyDisarm();
void navEarlyStart(unsigned arrow);                           // the VBlank handler
bool navEarlyTake(unsigned arrow);                            // was this press started already? (asked once)
unsigned navEarlyStarted();
void navEarlyCancel();
// THE PEN has the same head start. The tile it is put on gives under it in the refresh that reads the touch, by the dots that the tile
// of a game that starts gives (launchCardMotion.h), and a tap beside the middle sets the row off in the refresh that reads the lift. A
// pen that goes on (it pulls the row) or stays (it lifts the tile) lets go of it. The row sets off only while the loop itself waits for
// that lift, between navEarlyPenLoop(true) and (false); the second says what has started: -2 to 2 tiles, 0 nothing.
constexpr unsigned NavEarlyPen = 1u << 14;                    // for navEarlyArm: KEY_TOUCH, whose macro needs more of the library than this
void navEarlyPen(bool fresh, bool down, int x, int y);        // the VBlank handler, once a refresh
int navEarlyPenLoop(bool waits);
// A pen that goes on has the row in its hand: from navEarlyPull(where it is) on the row stands where it takes it, refresh by refresh,
// however long a round of the loop is, and gives by half past its ends. The refresh of the lift sends it to its tile, the nearest one to
// where the hand's own speed would have carried it, with that speed. navEarlyPulls(): the hand still has it.
void navEarlyPull(int x);
void navEarlyPenAside();                                      // Home was closed under the pen: it has nothing in its hand and is on nothing
bool navEarlyPulls();
// A sheet whose B only closes it says so before it waits: the panel then goes in the refresh that takes B, alone. The sheet's
// own loop finds the same press and does the rest. Off: false.
extern volatile bool navEarlyLeave;
