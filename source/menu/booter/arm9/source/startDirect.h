#pragma once
// Opens the menu without the title program if nothing speaks against it (start_direct.h) and does not come back then.
// Comes back when the title program is to be opened: always when in doubt, and with nothing changed but the mark on the card.
void startDirect(void);
// After startDirect() came back: the menu's file is not on the card and nothing else would be opened. The title program would
// say so, or an older one turn both screens white and stay there.
enum { MENU_THERE, MENU_MISSING, MENU_CUT };
int startMenuMissing(void);
// In this start the version of before was brought back (porchStart.cpp)
bool porchWentBack(void);
