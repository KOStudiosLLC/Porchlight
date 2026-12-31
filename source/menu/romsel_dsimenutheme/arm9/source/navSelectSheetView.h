#pragma once
#include "navSelectSheet.h"
#include <string>
namespace NavArb { struct Intent; }
constexpr int NavChoiceFill = 41, NavChoiceLine = 42;   // their places in the lower screen's palette, on the pages that draw a chosen field themselves (Details, the folder's sheet)
#if NAV_SELECT_SHEET
bool navSelectViewEnabled();
bool navSelectViewActive();
bool navSelectViewRetainsBrowseBar();
bool navSelectViewKeyPressed();
void navSelectViewSample(unsigned context, unsigned held);
bool navSelectViewBegin();
void navSelectViewPage(NavSelectSheet::Page page, int count, int row);
// Before the page: the menu's line with a value (-1: none). The bar begins on it, A, left and right change it. lifts: what it changes lies under the
// sheet, which is then drawn up to that one line until another is chosen (NavSelectSheet::Sheet::value).
// turns: another line with a value, which only left and right turn; its A is the page's (NavSelectSheet::Sheet::turnRow).
void navSelectViewValue(int row, bool lifts, int turns = -1);
std::string navSelectViewName(const std::string &label, const std::string &name);   // a name from the card as a value between two arrows, beside `label`: a letter these faces lack is "?", and one too long ends in "…"
bool navSelectViewLifted();
bool navSelectViewQuiet();          // drawn up, and not on its way out: the row under it says nothing but its tiles
bool navSelectViewQuietShown();     // the same of the picture on the screen (VBlank handler)
bool navSelectViewText(const std::string &title, const std::string &hint,
                       const std::string *labels, const std::string *values,
                       const int *icons, const std::string &footer);
// The menu's page drawn while the row rests, so that SELECT only has to put it up (not in Home: no room to keep it). True: nothing is left to do.
bool navSelectViewAhead(const std::string &title, const std::string &hint, const std::string *labels, const std::string *values,
                        const int *icons, const std::string &footer, int count, int value = -1, bool lifts = false, int turns = -1);
bool navSelectViewEarlyReady();
void navSelectViewThemeCame();   // the page that is kept is in the last theme's letters and colours
void navSelectViewEarly();   // the refresh that takes SELECT opens the sheet itself (navEarly.h)
unsigned navSelectViewTouch(int x, int y);   // pad sampler: the key a pen there stands for; on a row that row is the chosen one
int navSelectViewRow();
int navSelectViewChosen();
int navSelectViewTurned();         // the row whose value left or right turned last, -1: that one had none
void navSelectViewTurn(int dir);    // the value of the bar's line is changed by no key: as left (-1), right (1) or A (0) would have
void navSelectViewClose();
void navSelectViewBehind(void (*words)());          // the row's words have changed under it: `words` writes them, and it uncovers them as it leaves
void navSelectViewEnd(void (*other)() = nullptr, bool unseen = false);   // `other` writes what stands there when it has gone; null: what stood there before. unseen: gone at once
void navSelectViewSuspend(bool suspended);
void navSelectViewObserve(unsigned context, const NavArb::Intent &intent);
void navSelectViewVBlank();
void navSelectViewFrameCost(unsigned us, unsigned vb);
void navSelectViewIsrCost(unsigned us);
void navSelectViewReport(void *file);
int navSelectViewPanelY();
int navSelectViewDim();
bool navSelectViewPanelStopped();
unsigned short navSelectViewPaper();
void navSheetPaperRead();          // once, when the theme's sheet is loaded
unsigned short navSheetPaper();    // the colour most of the theme's sheet has
unsigned short navSheetChoice(unsigned short &fill);   // the line round a chosen field on a page, and its fill: the SELECT sheet's own colours
void navSheetChoiceShow();         // both into the lower screen's palette, for a page that is a picture of its own
unsigned short navThemeMark(unsigned short on);   // THE ONE RULE (NavSelectSheet::markOf): the theme's colour for what is chosen, as it is in the theme; `on`: the paper it has to stand out from
unsigned short navThemeMark(unsigned short on, unsigned short ink);   // `ink`: the words' own there, for a theme that has no colour to give
extern unsigned navThemeReads;     // +1 whenever another theme's colours are there
bool navSheetGoesOn();             // the picture of the theme's sheet reaches the foot of the screen itself: no plain paper there
bool navSheetWoven();              // its paper is a pattern: a thin line on it needs more ink
int navSheetArtEnd();              // the last row of what the theme draws at the top of it, 0: nothing a page's title would meet
#else
inline bool navSelectViewEnabled() { return false; }
inline bool navSelectViewActive() { return false; }
inline bool navSelectViewLifted() { return false; }
inline bool navSelectViewQuiet() { return false; }
inline bool navSelectViewQuietShown() { return false; }
inline int navSelectViewDim() { return 0; }
inline bool navSelectViewRetainsBrowseBar() { return false; }
inline bool navSelectViewKeyPressed() { return false; }
inline void navSelectViewVBlank() {}
inline void navSelectViewFrameCost(unsigned, unsigned) {}
inline void navSelectViewIsrCost(unsigned) {}
inline void navSelectViewReport(void *) {}
inline void navSheetPaperRead() {}
inline unsigned short navSheetPaper() { return 0x7fff; }
inline bool navSheetGoesOn() { return false; }
inline bool navSheetWoven() { return false; }
inline unsigned short navSheetChoice(unsigned short &fill) { fill = 0x7bdf; return 0x511a; }
inline void navSheetChoiceShow() {}
inline unsigned short navThemeMark(unsigned short) { return 0x511a; }
inline unsigned short navThemeMark(unsigned short, unsigned short ink) { return ink; }
constexpr unsigned navThemeReads = 0;
inline int navSheetArtEnd() { return 0; }
#endif
