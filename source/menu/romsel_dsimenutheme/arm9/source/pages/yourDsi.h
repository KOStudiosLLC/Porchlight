// "Your DSi", the console's and the menu's settings on the lower screen, with its lists of themes and of languages: pages of wide tiles (tilePages.h).
// Whoever opens it: TilePages::open(YourDsi::page()), TilePages::pass() once a refresh, and when that says false, YourDsi::goes(TilePages::out()).
// Everything is asked and written where Settings and Preferences do it: the same keys, in the same files. Not in Home. Built in with WIDE_TILES=1.
#pragma once
#include "tilePages.h"
#include "../navOrder.h"
#include <functional>
#include <string>

namespace YourDsi {
std::unique_ptr<TileSheet> page();                   // null: no memory
TileGo themes();                                     // the two lists, open on what is set
TileGo languages();
TileGo more();                                       // "More settings" (pageMore.cpp), not in Home
int moreLine(TileSheet &);                           // where "More settings" stands in the first page
bool newsUnread();                                   // an update has gone in, and "What's new" has not been opened since
TileGo newsOpens();
std::string newsOf();                                // the version that runs, in the screens' words
#ifndef HOME_GUEST
extern bool newsAsked;                               // for the next show(): "What's new" comes alone, out of the notice that told of it
extern bool offerAsked;                              // ... and this one
std::unique_ptr<TileSheet> offer();                  // what is new in the version that waits, and A puts it in; or why one did not go in, and A tries again where that helps. null: there is nothing to say any more
#endif
extern bool moreAsked;                               // for the next show(): "More settings" opens by itself (asked for in Home, which has closed its game)
bool closed(bool themeComes);                        // "Your DSi" has left the screens: what was changed is seen on the row now. True: the menu has to start again for it
bool rowAnew();                                      // other games are to be seen in the row
#ifdef HOME_GUEST
inline bool rowDue() { return false; }               // (pageMore.cpp is not in Home)
#else
bool rowDue();                                       // the same, only asked
#endif
void rowIsAnew();
std::u16string languageName(int language);           // in its own letters; -1: the console's

enum Out { Theme = 71, Again, Fresh, System, Menu, Card, Gba, Manual, More, Update, NewFolder, PausedGames, Another, Take, Twilight };       // TilePages::out(): another theme is there or comes, the row goes on as after SELECT; the menu starts again;
constexpr int NotThere = -2;                          // Another: the menu in another look, or on one screen
void behind();                                       // a pass while the page goes back to the row for "New folder": the card gets it meanwhile
int show();                                          // SELECT on the row: the page until it is closed; TilePages::out(), or NotThere: no memory, and nothing has changed
bool goes(int out);                                  // the same after a reset, and nothing is written over it; DSi System Settings; the lines of today's list. false: none of these
extern bool front;                                   // its first page is the one that stands, and none out of it

struct Parts {                                       // what other parts bring. Empty: that line is not there
	int (*paused)() = nullptr;                       // how many games wait, and their page. Without one of these pages the choice of quickSwapPage.h comes, in the place of this
	std::unique_ptr<TileSheet> (*pausedPage)() = nullptr;
	int (*updates)() = nullptr;                      // UPDATES: 2 by itself, 1 asks first, 0 never; the page saves the settings after a choice
	void (*updatesChoose)(int) = nullptr;
	struct News {                                    // a version waits (version; file: as its files write it), or one did not go in: what and why, and whether to try again helps
		std::u16string version, what, why; bool again = false;
#ifndef HOME_GUEST
		std::string file;
#endif
	};
	bool (*news)(News &) = nullptr;                  // asked when the page comes: false, there is nothing to say
#ifndef HOME_GUEST
	int (*twilight)(int) = nullptr;                  // the other menu of this card (porchlight/porchUpdates.h, porchUpdatesOther)
#endif
	bool server = false;                             // one is built in, so there is something to look for
};
extern Parts parts;

// ---- between the three pages
enum class Kept : u8 { Yes, Full, No };
Kept keep(bool settingsAlone = false);               // now
std::u16string why(Kept);
std::unique_ptr<TileSheet> notSaved(Kept, std::u16string back, std::function<TileGo()> again);
struct Start {                                       // what the menu has to start again for
	std::string theme; int gui, game, title;
	static Start now(); void set() const;
	TileGo go(bool said = false) const;              // written, and the menu starts again; not written: all as it was, and a message, in this page's place if it is one already (said)
};
std::string themeStands();                           // the folder of the theme that shows: the one that is set, or "Default", the built-in look, where the card has none of that name
std::u16string themeName(const std::string &folder, int place);       // the letters of it that we have; none: "Theme 7", its place in the list; "" without one (0)

// ---- from the row (fileBrowse.cpp)
bool write(bool settingsAlone);                      // false: the card refuses, and errno may say why
void writeLater();                                   // when all lies still, as after Preferences
bool cardFree();
void filmStops();
NavOrder::By sort(int by);                           // this folder's order, so many answers on; 0: the one in force
bool systemSettingsThere();
bool newFolderHere();                                // not in Recent, and not among the games of one letter
bool offers(Out);                                    // Menu .. More: today's list has that line on this console
enum class Slot : u8 { None, In, Other };            // the game card: none, or it does not answer; one is in; two cards are in use, and the line leads to the other one
Slot slot();
std::string slotOther();                             // its name then
bool slotAnswers();                                  // read before anything is left
}
