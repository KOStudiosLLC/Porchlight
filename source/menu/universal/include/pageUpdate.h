// The pages of an update on the lower screen: it looks, there is one, nothing new, and whatever went wrong. Tables only (tilePages.h). While it comes in and at the
// restart there is no page: the program shows its own picture then, and does not ask for one.
// The program has the work and says how far it is; the page that belongs to that comes by itself. Built in with WIDE_TILES=1.
#pragma once
#include "tilePages.h"

enum class UpdateStep : u8 { Looking, There, Asks, Loading, Restarting, Newest, Sorry };
struct UpdateWork {                                    // the program's side. All of it is asked in the main loop, often: quick, and no card
	virtual UpdateStep step() = 0;
	virtual std::u16string version() = 0;              // "Porchlight 0.3": the new one while there is one, else the one that runs
	virtual bool joining() = 0;                        // Looking: no connection yet
	virtual bool copied() { return false; }            // it comes out of a file on the card, not over Wi-Fi
	virtual int minutes() = 0;                         // There: so long it will take, 0: not known
	virtual int choice() = 0;                          // Automatic updates: 0 off, 1 ask first, 2 on; -1: cannot be changed here, no line
	virtual bool hasNews() = 0;                        // is there a text? No text, no line
	virtual std::unique_ptr<TileSheet> news() = 0;     // the page "What's new"
	struct Said { std::u16string what, why; bool again = false; };
	virtual Said sorry() = 0;                          // Sorry: what happened, why, and whether trying again can help
	// what the keys do; the next step() may be another one at once
	virtual bool choose(int) = 0;                      // may write the card. false: it could not, and nothing has changed
	virtual void take() = 0;                           // Update now
	virtual int games() { return 0; }                  // Asks: so many games wait and would not come back after it
	virtual void sure(bool) {}                         // Asks: Update, or Cancel: step() is There again
	virtual void look() = 0;                           // Try again
	virtual ~UpdateWork() {}
};
enum class UpdatePage : u8 { Stands, Back, NoMemory };  // Back: the person has gone back. After both of the last nothing of it is open any more
UpdatePage updatePages(UpdateWork &);                 // once a refresh
void updatePagesDrop();                                // before the program goes elsewhere by itself
