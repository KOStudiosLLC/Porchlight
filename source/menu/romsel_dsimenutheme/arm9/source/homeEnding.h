#pragma once
// HOW THE GAME THAT WAITS BEHIND HOME ENDS, on the console: loads what the two scenes of navEnding.h are drawn
// with while the question is up, plays the scene on the top screen's stage once the player said yes, with the
// sounds on its beats. Only the staging: the exit itself is menuHome.cpp's (homeMenuEnd), asked for after it.
#ifdef HOME_GUEST
#include <string>
// The question is on its way up. `target` is the other game's file, empty for Close. The top screen's picture goes
// and the held game's card comes (in Details the piece in hand stays until the answer).
// `name`: the other game's, as its tile says it. With both names known nothing is read before the question is up.
void homeEndingAsk(const std::string &target, const std::string &name);
bool homeEndingAhead();                      // the row rests after a Close: a piece of the label of the game there, as the menu has it by then. True: this pass is used
void homeEndingAheadDrop();                  // its memory is wanted
// One of the games that wait goes for the new one (quickSwapPage.h): it and not the held one is pulled into the slot, from where its large picture stands. dots: w x h
// in rows, their edge and shadow are made here; null: nothing stands. It must last until homeEndingPlay is over.
struct HomeEndingGone { std::string path, title; const u16 *dots; int w, h, x, y; int (*soft)(int x, int y); bool row = false; };
void homeEndingHop(const std::string &target, const std::string &name, const HomeEndingGone *gone);      // the held game stays open (quickSwapPage.h): only the other one starts, or `gone` goes for it. Answered already
std::string homeEndingTitleOf(const std::string &path);      // a game's name as its tile says it, from its file
void homeEndingKnow(const std::string &name); // the held game's, from its tile
bool homeEndingAhead(int slot);              // one piece of what its question will need, while the row rests on its tile; true: the card was used
bool homeEndingRests();                      // the question's picture is up, and its own reading is done: the card is free for what else is read ahead
void homeEndingStep();                       // each pass of the question's loop: one bounded piece of the loading
const std::string &homeEndingHeldTitle();    // the two games' names, as their tiles say them
const std::string &homeEndingTargetTitle();
void homeEndingCancel();                     // the answer was no: memory back, the selection's own picture may come
void homeEndingWhole();                      // the answer was yes, perhaps before the held picture stood: that comes first
bool homeEndingTurnsBack();                  // after a no: the slot still goes down
bool homeEndingMoves();                      // the slot is on its way, or the Close is being played: what need not be done in this very refresh waits
bool homeEndingBack();                       // after a no: the slot goes down again (gameCaseTick)
// The answer was yes. Plays the whole scene and returns with its last picture standing. false: the player took it
// back on the way (POWER). `beat` is for the lower screen: called as the held game's ending begins and when it is done
// (the lid has shut, or the other game goes in).
// `unseen`: what is still to be done and not seen, a piece at a time; true: there is more. A Close: what the row needs behind the sheet, before
// the last beat at the latest. A Switch: the plan of the next start. It is called while the picture is on its way in, for that goes on without the menu's thread.
// `words`: a start with no game waiting can be called back with B until its cartridge dives, as in the menu; these are for the bar meanwhile.
bool homeEndingPlay(void (*beat)(bool close, bool done), bool (*unseen)() = nullptr, void (*words)(const char *) = nullptr);
bool homeEndingCalledBack();                 // it was: the clip is up again, and nothing of the start is left here
void homeEndingStays();                      // instead of the exit: Home goes on, and the box the scene ended with is the row's
void homeEndingPutBack();                    // the exit was refused after all
bool homeEndingRuns();   // the scene is being played
bool homeEndingOver();                       // the held game has gone from the slot: no tile says "Resume" any more
// HOME ON THE CONSOLE LOADS ALL THIS when it is wanted (coldPages.h, ColdPageScene): the ways in are the doors in coldTiles.cpp, and these four stay for them.
bool homeEndingHolds();                      // a question or a scene is on: its program stays where it is
bool homeEndingLater(const std::string &target, const std::string &name, bool must);   // asked before it was in memory: the question needs no more than the names. false: they are not known
bool homeEndingLate(std::string *target, std::string *name);   // that is so. With somewhere to put them: it is taken up, or taken back (nullptr, nullptr only asks)
bool homeEndingPlain(void (*beat)(bool close, bool done), bool (*unseen)(), void (*words)(const char *));   // it cannot be read: what the scene tells is said in words alone
void homeEndingPlainAfter(bool refused);     // ... and what comes after it
#endif
