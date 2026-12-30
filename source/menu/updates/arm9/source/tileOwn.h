#pragma once
// The lower screen of this program: the pages of wide tiles (universal/include/tilePages.h) in the look of the theme the menu showed last, with the menu's own
// system letters. The look comes from extras/look.bin; without a good one it is worked out here once, plain and dark.
void tilesInit(const char *look);       // nothing of it is seen yet
void tilesShow(bool on);                // false: the lower screen is empty and dark. Pages can go on being opened and closed
void tilesBlank();                      // the interrupt, in the blank
bool tilesThere();                      // tilesInit() has been
void tilesAway(bool);                   // the porch has the lower screen (page.cpp): nothing of it is touched, only the keys are read
void tilesRegisters();                  // the layers as they are for the pages, once their banks are back
void tilesAgain();                      // and the colours
bool tilesStop(unsigned pad);           // away: B, or the pen on "Stop"
unsigned tilesPad();                    // keys pressed since the last call, for whoever has no page to ask
