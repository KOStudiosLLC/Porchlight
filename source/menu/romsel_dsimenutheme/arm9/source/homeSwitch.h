#pragma once
// Home's Switch, the menu's side: start the game the player chose in Home.
//
// Home closes the paused game and reboots to the launcher with a request in the
// reboot area (homeSwitchRules.h, CONTRACT.md in the Home switch lane). The menu
// takes it first thing, once, and then launches the target through its own
// launch path: Browse opens the target's folder with the cursor on it and the
// browse loop commits the launch on its first pass, the way a launch confirmed
// from the Details card does (prepareGameLaunch, then main.cpp's nds-bootstrap
// branch). The page is never shown: the screens stay at the white the menu
// starts in, and the launch fades to that same white. Any doubt about the
// request opens the ordinary menu instead.
#include <string>

// First statement of dsiMenuTheme(): take the request out of the reboot area
// and clear it. Does nothing in the Home guest build (that memory is the paused
// game's there).
void homeSwitchCapture();
// After the settings and the log are up: decide. On a launch it points the SD
// Browse location at the target's folder.
void homeSwitchResolve();

// This start follows Home's Close or Switch: the console has run without a break since this menu last checked the
// prepared theme against its files, so nothing on the card can have changed them since (themePackIo.cpp).
bool homeSwitchFollowsHome();
bool homeSwitchFromPage();      // ... with the Settings or the manual in between, where a theme may have been changed
// A game asked for its own restart and this menu was opened for it (HomeSwitch::takeRestart).
bool homeSwitchRestartWaits();
// The console has just been switched on, and this is its first menu (HomeSwitch::atPowerOn). False on every way back.
bool homeSwitchAtPowerOn();

// The next game with no menu at all: its slot (CURPOS) is filled, the same checks as at every launch are made and the
// launch is recorded; the caller hands over. False when there is anything to ask, say or show, or anything but an
// ordinary game for an ordinary DSi: nothing is changed then and the hidden menu makes the launch as before.
bool homeSwitchStraightOn(std::string &filename);
bool homeSwitchStraight();   // that is how this launch is made: no fonts, theme or sounds are there

// A launch is still to be made; the target's folder and file name.
bool homeSwitchLaunchPending();
const std::string &homeSwitchFolder();
const std::string &homeSwitchName();
// No launch, but something a Home that closed its game cannot do itself (home_then.h; 0: nothing): the menu opens at that
// tile, in that view, and does it at once. A row of SELECT that leaves the menu is done before a page is shown.
unsigned homeSwitchThen();
bool homeSwitchThenRecent();
bool homeSwitchThenIs(uint32_t mark);   // is it this tile (homeThenMark)?
void homeSwitchThenDone();
// The launch was committed (true) or abandoned (false: the target is not in
// the listing, or a launch check declined). Either way the request is over.
void homeSwitchFinish(bool launched, const char *why);

// While the page is kept hidden for the launch. A dialog raised by a launch
// check (a warning, "Game unavailable") reveals the menu first; bgOperations()
// asks each pass.
bool homeSwitchMenuHidden();
void homeSwitchRevealMenu();
// The launch checks begin. If one of them has something to ask that stands over the row (pages/pageAsk.h), homeSwitchAsks() is
// true: this launch is declined, the menu opens at the game as it always opens, and there A is pressed once more by itself.
// False for every other page: it is said here and now, or it is never said.
void homeSwitchChecks();
bool homeSwitchAsks();

#ifdef HOME_GUEST
const char *homeStartRefuses(const std::string &path);
// Home starts a game itself (not from this file's request): what the loader reads for it. In pieces, `why` at the end: null, or why the menu has to do it.
void homeStartTextBegin(const std::string &path);
bool homeStartTextPiece(std::string &text, const char *&loader, const char *&why);   // one file or two of the card. True: there is more
void homeStartTextEnd();                                                            // not wanted after all
#endif
