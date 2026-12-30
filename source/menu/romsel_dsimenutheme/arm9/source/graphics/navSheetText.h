#pragma once
#include "navAhead.h"
// Main-thread publication of the completed bottom bitmap. Dialogs enter only
// once their first nonempty page is ready; their last page rides the exit.
void navPresentText();
// The words of a sheet that scroll by themselves with UP and DOWN, from the vertical blank that reads them (navSheetText.cpp).
struct NavSheetBody { int top, bottom, line, height, lines, most; unsigned ink, muted; };   // screen rows; a line's step and its letters; dots to scroll; first colours
bool navSheetBodyBegin(const NavSheetBody &);   // false: nothing to scroll, or no room for the strip
int  navSheetBodyNext();                        // the next line to be written, or -1
void navSheetBodyLine(const unsigned char *page);   // it stands at column 20 of the first rows of this page
bool navSheetBodyRun(bool on);                  // the page shown is the one with the words; false: there is no strip
int  navSheetBodyAt();
void navSheetBodyEnd();
// navPresentText(), only when the page could differ from the one last
// published: the bitmap was written since (FontGraphic::textTouched), the
// sheet's modality changed, or BG2 no longer shows the page last flipped in.
// For updateText(), which runs on every pass of Browse's loop.
void navPresentTextIfChanged();
void navPresentTextRows(int top, int bottom, bool later = false);   // the same page with something on it that moves within these rows; quick from the second time on
void navPresentTextNow();   // `later`: the rows are laid, and seen only from this call on: one store, for what is to be seen with something else in the same refresh
// true: a page published from here on is laid out but not shown; false: it is shown at the next VBlank. A sheet's page never waits.
void navTextHold(bool on);
bool navTextHeldNow();                // interrupts off, the beam above the first row: a page that waits is shown at once
// Called at the very start of VBlank and once per submitted GL frame.
void navSheetTextVBlank();
void navSheetTextSubmitted(int panelY, bool panelVisible);
void navSheetTextOvertaken();         // VBlank handler, after that: newer words are written onto the page on the screen now
bool navSheetTextReady();
bool navSheetTextAgain();             // a sheet that went comes back with the words it had: true if they are still there
void navSheetUnderAside(bool aside);  // something else lies where they are, and then no more
void navSheetUnderDrop();   // the page's words are on the screen by another way: the copy behind the sheet goes
void navSheetUnderNext(const unsigned char *page);   // main loop: the words behind the sheet are these from now on (256 x 192 dots)
void navSheetUnderSeen(bool seen);   // VBlank handler: does the sheet let them be seen? Drawn up to a line it does not (navSelectSheet.h)
bool navSheetTextCanAdvance();
// A SHEET THAT BEGINS IN THE REFRESH THAT TAKES ITS PRESS (navEarly.h). While the row rests its first page is drawn and held
// here in the text layer's own order, and the words it will cover are copied behind it; the press then only copies the page
// into the hidden one. The main loop finds it on its way and draws the same page over it. Not in Home: no room to hold them.
enum { NavSheetSelect, NavSheetFolder, NavSheetDetails, NavSheetEarlyKinds };
#ifdef NAV_AHEAD
bool navSheetEarlyHold(int kind, const unsigned char *page);   // main loop; no page: forget it
bool navSheetEarlyReady(int kind);                             // held, and the words behind it are those on the screen: a step of it if not
bool navSheetEarlyStart(int kind);                             // interrupts masked; the caller sets the panel going
void navSheetEarlyCopy();                                      // the end of the VBlank handler
bool navSheetEarlyTake(int kind);                              // main loop: is this sheet up already? (asked once; its page is on the screen then)
bool navSheetEarlyStale();                                     // begun long ago and nobody took it
void navSheetEarlyBack();                                      // it was not for a sheet: it goes again
void navSheetEarlyAwait();                                     // until the panel stands
#else
static inline bool navSheetEarlyTake(int) { return false; }
static inline void navSheetEarlyAwait() {}
#endif
// Offset actually paired with the front BG2 page in this blank.
int navSheetTextPresentedY();
#ifdef HOME_GUEST_HW
void navSheetWordsAsk(bool on);      // the next sheet is a question whose answer counts as soon as all of it was seen
bool navSheetWordsSeen();            // it was, for a whole refresh; the panel may still be coming to rest
#else
static inline void navSheetWordsAsk(bool) {}
static inline bool navSheetWordsSeen() { return false; }
#endif
