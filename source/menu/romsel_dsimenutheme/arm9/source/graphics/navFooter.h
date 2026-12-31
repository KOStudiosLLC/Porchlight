#pragma once
// navFooter.h - the dynamic footer, direction B (lane/footer-b).
//
// Browse, Recent and the carry: the footer on the bottom bar, in the bar's own
// ink, drawn as main-engine sprites (bank G, navSpriteBudget.h) so a word can
// change - "Choose" while the selection settles, the carry's drop word - without
// republishing the page. Each of its three places is fixed; a changed place's
// ink settles from faint to full over six frames.
//
// A sheet (Details, a prompt, Menu, Preferences, a warning) brings its own
// strip: the control row it prints is taken out of its body and set in a white
// strip at the sheet's foot, which covers the bar exactly where Browse's footer
// was. It is part of the sheet's text page, so it arrives and leaves with the
// sheet. The Browse footer steps aside while a sheet is up.
//
// Every hint comes from a live row of the input registry for the pad's owner
// (navFooterStrip.h): the footer never promises a button that does nothing.
#include <list>
#include <string_view>
#include "TextEntry.h"

bool navBrowseWorks();                // fileBrowse.cpp: a change on the card is being made, Browse takes no key
bool navFooterEnabled();              // the DSi theme on both screens (navLibraryEnabled)
void navFooterInit();                 // after navFxInit() has set up the main OBJ bank
// initialComplete primes a hidden new page with final words/full ink; later changes still animate.
void navFooterService(bool initialComplete = false);              // main loop, once a pass (bgOperations)
void navFooterThemeCame();            // the letters are others: every bar anew
#ifdef HOME_GUEST
void navFooterBehindSheet();          // the row's words have changed for good while a sheet covers them (the held game is closed)
#endif
void navFooterWithRow();              // the row that was read is about to slide in: its hints change in the refresh its title does
void navFooterKeep();                 // the hints of the view that is set up but not shown, for navFooterRide
void navFooterBelow(bool onlyGames);  // the row under Recent was read: does a folder wait in it (Folders) or not (Games)
void navFooterRide(int view);         // VBlank handler: an up/down slide to Browse (0) or Recent (1) begins: its hints as they last stood
bool navFooterCommitted();            // staged live words committed and ink settled
#ifndef HOME_GUEST
void navFooterAway();                 // nothing of a bar that was made for a picture only (homePageAhead) stays, on screen or in a view's copy
#endif
void navFooterVBlank();               // VBlank handler
void navFooterRows(unsigned char *rows);   // its words as they stand, into the bar's 20 rows of 256 dots, for a page of the text layer
void navFooterRowWaits(bool waits);   // the page of tiles goes to the booklet: until that lies on the lower screen, the row stays away from it, tiles, bar and names
void navFooterAside(bool aside);      // a page of a manual lies where the bar is: it is neither shown nor worked out
// While the list of games is being read again its count is 0 for a moment, and a
// strip worked out then would drop the middle hint for a frame. The reader holds
// the strip as it is for that time (fileBrowse.cpp, getDirectoryContents).
struct NavFooterListHold { NavFooterListHold(); ~NavFooterListHold(); };
struct NavFooterListFree { NavFooterListFree(); ~NavFooterListFree(); };   // a start out of a page that holds it: that writes its own words there
void navFooterCarry(const char *drop, const char *back, int down = 1);   // the carry's two words, null when none; Down goes with the first (1), the second (-1), neither (0)
unsigned navFooterTouch(int x);       // the bar's key under a tap at x (19..237), 0 for none

// The sheet's strip (fontHandler.cpp updateText, navSheetText.cpp, graphics.cpp).
void navFooterSheetCapture(std::list<TextEntry> &text);   // before the sheet's layout
void navFooterSheetPlace(std::list<TextEntry> &text);     // after it
unsigned navFooterSheetTouch(int x, int y);               // pad sampler: the key of the word there in the strip of the sheet that stands, 0 for none
void navFooterSheetWiped();                               // the page was cleared: its strip is gone
bool navFooterSheetActive();          // a sheet is up with its strip: its page reaches row 191
void navFooterAheadContext(int context);   // whose rows a page drawn ahead is held to; -1: the pad's owner
void navFooterSheetBare(bool bare = true);            // the sheet that opens now has a button down there, not a strip: no keyline over it
void navFooterDrawPanel(int panelY);  // the strip's paper, drawn with the sheet
#if QUICK_SWAP && defined(HOME_GUEST)
void navFooterPanelInto(unsigned short *dots);      // the same into a picture of 256 x 192 dots
#endif

// A choice list prints no control row of its own; it names its hints instead,
// for as long as it is open (navFileOpsQuestion).
class NavFooterSheetRow {
public:
    explicit NavFooterSheetRow(std::u16string_view row);
    ~NavFooterSheetRow();
    NavFooterSheetRow(const NavFooterSheetRow &) = delete;
    NavFooterSheetRow &operator=(const NavFooterSheetRow &) = delete;
};
