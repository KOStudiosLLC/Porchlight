#pragma once
/* A game switched to, or started after a Close: Home starts it itself, from where it stands, and the console does not restart. Once the
 * loader has taken the Switch the held game is over, saves and all, and nothing of it is needed any more. Home does what the menu does at a start (universal/source/nds_loader/nds_loader_arm9.c, runNds), and the bead scene that
 * begins there goes on into the first program (waitscene.h, WaitPlayer.host). home_switch.h in the loader says how it is called. */
#include <cstdint>
#include <string>
#include "home_switch.h"
// Reads all that the start of this game needs. False: something is not there, or not of the kind this can do yet; then as ever.
bool homeStartReady(const std::string &path);
// Not from here, but without the menu: the console's restart opens the loader itself (home_next.h). It writes a small file, and says so in the request.
bool homeNextReady(const std::string &path, HomeSwitchRequest &request);
const char *homeNextOpens(const HomeSwitchRequest *request);   // the file that request wants opened, or null
uint32_t homeStartPlace();   // where the supervisor goes on
// May this game start so, and with which settings: a tenth of a second of the card, so while the question stands. Kept until another
// game is asked for, or forgotten (the answer was no: its options may be changed next).
bool homeStartPlan(const std::string &path);
extern const char *homeStartWhy;   // why it goes through the menu, or null
extern const char *homeStartNo;    // ... and the menu can not start it either: said in Home, and the paused game goes on (homeStartRefuses)
bool homeStartPlanPiece(const std::string &path);   // one file or two of that: a picture that moves above the question stands still for as long. True: there is more
void homeStartForget();
void homeStartReadAhead(const std::string &path);   // the game before it is given up: from here on its program is read (homeAhead.h)
