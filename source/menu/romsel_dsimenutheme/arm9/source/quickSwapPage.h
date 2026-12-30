// QUICK SWAP in Home: POWER twice opens the choice between the open games and stays there (lanes/SWAP/choice/TABLE.md). Their pictures lie on the lower
// screen, the chosen one stands large above. A goes in, B and POWER go back. The first tap is Home's as ever and never waits for a second one.
#pragma once
#ifndef QUICK_SWAP
#define QUICK_SWAP 0          // 1: with a loader that lets games wait (home_hop.h)
#endif
#if defined(HOME_GUEST) && !defined(HOME_GUEST_HW)      // the painted Home has none
#undef QUICK_SWAP
#define QUICK_SWAP 0
#endif
// The main menu has the same page, with no game in front: what waits lies on the card (quickSwapMenu.cpp), and A starts it from the row.
#if QUICK_SWAP && !defined(HOME_GUEST)
#define QUICK_SWAP_MENU 1
#else
#define QUICK_SWAP_MENU 0
#endif
#if QUICK_SWAP
#include <nds/ndstypes.h>
#include <ctime>
#include <string>
bool quickSwapOn();                                    // another game waits
int quickSwapOf(const std::string &path);              // which open game this is: 0 the held one, -1 none
void quickSwapList(void (*note)(const std::string &path));   // the open games, the one played last at the end: Recent's first tiles
const u16 *quickSwapPicture(int id);                       // the last picture of a game that waits, 128 x 96, for the card above its tile. null: none, or none that tells which game it is
void quickSwapVisit();                                 // the way into Home begins
bool quickSwapPress(u16 down, bool tap, u32 pen, bool xAlone);               // Home's vertical blank: true when the key was quick swap's
void quickSwapEarly();                                 // a second tap before Home reads the pad
void quickSwapAsked(unsigned short flags);              // every blank with a sample of the keys: HomeGuestKeys.reserved0
void homePausedSince(time_t left, char *to, int size, bool brief);      // navObjectScene.cpp: "Paused 5 min ago"; brief: "5 min ago"
int quickSwapDrop();                                    // so many lines lower stands the held game's picture on its way to the large print
bool quickSwapFromRow();                                // SELECT, Paused games: the choice opens, and B leads back to the row
int quickSwapCount();                                  // so many games are open; 0: no other than the held one, or none is held
bool quickSwapMayCome();                               // it is on, or the second tap that opens it is known and only not answered yet
bool quickSwapWanted();                                // the choice is to open: the first thread calls quickSwapRun as soon as it can
void quickSwapRun();                                   // until it is closed again
void quickSwapNoPage();                                // it can not come (no memory for it, or its program cannot be read): Home stays, or comes, as after one tap
bool quickSwapRefused();                               // that is what the last quickSwapRun() ended with
bool quickSwapReady();
void quickSwapAhead(const std::string &on, bool idle); // no key, the card is free. on: the tile the frame is on; idle: nothing moves either. What the choice will need, a piece at a time
bool quickSwapChoose(const std::string &path);         // A on a game that waits: the choice opens and goes in
int quickSwapBlank(int down);                          // the vertical blank, in the stroke's place. 0: nothing here; 1: the lower screen is the choice's; 2: both
int quickSwapFrom();                                   // where the held game's picture starts on its way back: the stroke's pose
#if !QUICK_SWAP_MENU
void quickSwapTrim();                                   // after the choice has given up both screens
#endif
void quickSwapGone();                                  // its page is out of sight, the game comes
bool quickSwapUp();
bool quickSwapHomes();                    // B leads to Home's row: Home's page is to be made ready, unseen, and then quickSwapToRow() shows it
void quickSwapToRow();                                    // the choice has the screens
enum { SwapAskNot, SwapAskLost, SwapAskNotNow, SwapAskNever, SwapAskCard, SwapAskSaving };
std::string quickSwapLandOn();             // while quickSwapHomes(): the loader refused this one, and the row is to come up on its tile. "": where it stands
int quickSwapAsks(const std::string &path);            // the loader refused this one: Home has to ask (once). Lost: it can not come back; NotNow, Never: the running game can not wait (just now, at all); Card: it was not read
bool quickSwapShut(const std::string &path);          // X on its tile: closed for good. false: the card has refused, it still waits
void quickSwapLost(const std::string &path);           // its place is given up at once, before it starts anew: else the menu says it again
enum { SwapKept, SwapNever, SwapNotNow, SwapFull };
bool quickSwapFull(const std::string &path, const std::string &name);      // another game is to be started and there is no place left: true: the choice opens and asks which one is to close
struct HomeEndingGone; bool quickSwapLent(HomeEndingGone &to);      // the one chosen on the page to go for the new one, for the scene of its ending
void quickSwapKept();                                  // that start did not happen: nothing was closed
int quickSwapKeep(bool oldestGoes, const std::string &path);                     // another game is to be started: the held one shall wait. Never: it closes as ever; NotNow: it can not wait just now; Full: no place is free
std::string quickSwapOldest();                         // the one left longest ago
bool quickSwapStand();                                 // Home ends for a hop: both last pictures as the loader wants them. false: they can not stand
void quickSwapBack();                                  // Home stayed over the hop and is wanted again: another game is the held one now
bool quickSwapMoved();                                 // (once) then the row has the open games in the old order still
const char *quickSwapComes();                          // the game a hop leads into
#if QUICK_SWAP_MENU
bool quickSwapMenuTap(u32 taps, u32 at);  // POWER in the menu, this often, at that refresh: true when it was the page's
void quickSwapMenuVBlank();
void quickSwapMenuOver();                 // the row has a key of its own again: a start that was called off before it asked quickSwapMenuFrees is forgotten
int quickSwapMenuFrees(const std::string &path);      // one use only. Positive slot to replace, zero for none, -1 if B cancelled during the transition.
bool quickSwapHolds();                    // the menu's upper picture is being made behind the page and is not to go out
#endif
std::string quickSwapStarts();            // (once, after quickSwapToRow) A in the choice with nobody held: the path of the game that is to be started from the row now
bool quickSwapPower();                    // POWER with nobody held, in the vertical blank: true when it was quick swap's (two of them open the choice)
bool quickSwapStands();                                // the two pictures of a hop stand: nobody else writes to the screens
extern "C" { extern volatile u32 quickSwapWay[8]; }      // for the measurement: at which refresh the last visit was where
#endif
