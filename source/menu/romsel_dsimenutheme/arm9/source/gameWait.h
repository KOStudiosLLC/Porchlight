#pragma once
// The scene that the loader shows while a game loads (waitscene.h, the same file as the loader's retail/waitscene): what it
// needs of the game lies in main RAM when the loader starts. Without it the loader shows its plain white screens.
// It begins as the menu ends if the loader brings its player as a file and that can do it; else with the loader.
#include <nds/ndstypes.h>
#ifndef HOME_GUEST
enum { WAIT_CARD = -1, WAIT_SYSTEM = -2 };          // instead of a row: the real card in the slot, once gameWaitCard() has read its icon; the console's own menu
bool gameWaitCard(void);                            // a card is in, has power and has just given out its header
bool gameWaitCardAgain(void);                       // the icon of the card that was started last, from its file
void gameWaitFetch(const char *loader, bool home);          // the same loader's scene is read already, while the menu still fades out; home: its sound too, for Home gets ready before this game
void gameWaitAhead(void);                           // once a picture from gameWaitChosen() on, for as long as the menu only waits: a piece of that
void gameWaitLeave(int slot, const char *loader);   // the row's program is started now, through this nds-bootstrap
void gameWaitPower(bool game);                      // whose a press of POWER is from now on: the game's that is being started, or the menu's again
bool gameWaitQuestion(bool stands);                 // a sheet opens on the way into a start: the menu's until it is shut. Says whether it counts, and only then is the end of it told
void gameWaitChosen(int slot, bool held = false);   // this row is started now, nothing can hold it up any more: its game's, if the loader starts it (held: homebrew, an emulator)
void gameWaitMelt(int slot);                        // ... soon: as soon as the menu has faded out its white (or black) turns into that scene's paper
#else
inline void gameWaitPower(bool) {}
inline bool gameWaitQuestion(bool) { return false; }
inline void gameWaitChosen(int, bool = false) {}
inline void gameWaitMelt(int) {}
void gameWaitFetch(const char *loader, bool home);   // as in the menu: for a start that Home makes itself, after a Close (homeGuest/homeStart.cpp)
void gameWaitAhead(void);
bool gameWaitPiece(const char *loader);              // a piece of the same, before that start asks for it. False: there is nothing more to read
inline void gameWaitLeave(int, const char *) {}
#endif
// The upper and the lower screen's colour in that scene with nothing on it (waitpaper.h); false: this row's has none.
bool gameWaitPaper(int slot, u16 two[2]);
