#pragma once
#include <string>
// Another theme in the running menu, without a restart. Main thread only, from a place where nothing moves and nobody reads the
// card. The row, its pictures, the library and the words stay; what the page shows is drawn anew by its owner afterwards.
#ifndef HOME_GUEST
constexpr bool ThemeLives = true;                // a theme may come while the menu runs
// themeAhead(name) prepares one: with its copy in memory (themePackAheadOf(name), graphics/themePackIo.h) the change needs the card
// for its letters and sounds only. Going back is the same call with the old name.
// Tests (THEME_TRIAL): sd:/_nds/theme-trial.txt, a line "<refresh> <theme>" each; its copy is wanted 120 refreshes before, or as many as a line "ahead <refreshes>" says.
void themeUse(const std::string &name);          // a DSi theme by its folder's name: it comes at the page's next calm moment, and is saved
void themeAhead(const std::string &name);        // prepares one, step by step in themeLiveService(); the newest call counts; "": none, what is held for it is let go
int themeFits(const std::string &name);          // of the one that is prepared: 1 it comes without the restart, 0 it needs it, -1 not known yet (some refreshes)
bool themeFitsNow(const std::string &name);      // the same of any, at once: its files are looked at if they have not been
bool themeUseNow(const std::string &name);       // from the press, also from under a sheet: both screens close (graphics/themeCircle.h) and the theme comes behind them; true: it is there,
                                                 // and the page goes on as after themeUse(). false: here it cannot come this way, themeUse() is the other one
// The theme that is set, for another photo setting or font: it comes at the page's next calm moment, and what is on the screens stands until then.
void themeLookAhead(bool other);                 // the setting was changed: prepares it, as themeAhead(); false: changed back, nothing is held
bool themeLookFits();                            // it comes without the restart
void themeLookAnew();
bool themeLiveUnder();                           // nothing of the page is seen: what goes from the screen now goes at once
void themeLiveUnseen();                          // ThemeTextures, before the first dot of the new theme goes to the screens' memory
void themeLiveMusic();                           // ms().dsiMusic was turned on or off: what plays is exchanged, step by step in themeLiveService()
bool themeLiveDue();                             // the page's loop, calm: true if the theme was changed just now. Both screens still show the last picture:
void themeLiveLower();                           // the lower screen is whole: the circle opens over it while the upper one is drawn
void themeLiveShow();                            // the page puts its own things up again beneath it, and then says this: all of it is there in one refresh
bool themeLiveBusy();                            // from then on until the theme's sounds are there too, some passes later
void themeLiveService(bool cardFree, bool keysUp, bool quiet, bool beside = false); // beside: a clip plays at the resting row, else it is quiet; each pass of the page's loop: a step of the next copy (cardFree), of the sounds (and no key down); what a change left to write (quiet)
#ifdef THEME_TRIAL
void themeDid(const char *what, unsigned long n);  // for the notes of a test build
void themeDidAt(const char *what);
#else
inline void themeDid(const char *, unsigned long) {}
inline void themeDidAt(const char *) {}
#endif
#else
// Home has one theme for a visit: its pictures are the ones the loader laid into the image. Another one comes as Home comes anew (fileBrowse.cpp, menuAgain).
constexpr bool ThemeLives = false;
inline void themeUse(const std::string &) {}
inline void themeAhead(const std::string &) {}
inline int themeFits(const std::string &) { return 0; }
inline bool themeFitsNow(const std::string &) { return false; }
inline bool themeUseNow(const std::string &) { return false; }
inline void themeLookAhead(bool) {}
inline bool themeLookFits() { return false; }
inline void themeLookAnew() {}
inline bool themeLiveUnder() { return false; }
void themeLiveMusic();
inline void themeLiveService(bool, bool, bool, bool = false) {}
#endif
