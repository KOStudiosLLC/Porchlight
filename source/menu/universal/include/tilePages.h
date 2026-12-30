// Pages of wide tiles that open one out of another (tilePage.h shows one). Whoever writes a page writes its table and what its keys do, and nothing else:
// no loop, no way back, no sound, no drawing. One page stands at a time; the ones under it keep their line. Main loop only. Built in with WIDE_TILES=1.
#pragma once
#include "tilePage.h"
#include <memory>

struct TileSheet;
struct TileGo {                                       // what comes after a key
	enum Way : u8 { Stay, Open, Instead, Back, Out } way = Stay;
	std::unique_ptr<TileSheet> page;
	int line = 0, out = 0; bool home = false, stands = false;
	static TileGo open(std::unique_ptr<TileSheet> page, int line = 0);      // over this one: B there comes back here, to the same line
	static TileGo instead(std::unique_ptr<TileSheet> page, int line = 0);   // in this one's place: B there goes to where B here goes
	static TileGo back();                                                   // this one closes
	static TileGo leave(int out, bool home = false);                        // all of them close; TilePages::out() says this number (not 0) to whoever opened the first.
	                                                                        // home: what is wanted happens in the row, so the page goes back there first, as by B. Without it: at once, for what takes the screen itself
	static TileGo under(int out);                                           // the same, but the page stands as it is until TilePages::drop(): for whoever covers the screens first
};
struct TileSheet : TileTable {
	static constexpr int AsBefore = -2;
	int icon = AsBefore;                                          // whose little picture stands in the title box: the row's tile, -1 none, AsBefore the page's this one was opened from
	bool quiet = false;                                           // what A and B do here is heard by itself: no sound from the page
	virtual void comes() {}                                       // it is about to be seen, for the first time or again: ask here what may have changed meanwhile
	virtual TileGo press(int) { return {}; }                      // A on this line. Not called when the line's `does` is empty or it is pale, nor where it `turns`: there A is turn(line, 1)
	virtual bool turn(int, int) { return false; }                 // LEFT -1, RIGHT 1, also on a line with On and Off. false: nothing to turn here
	virtual TileGo closes() { return TileGo::back(); }            // B
	virtual TileGo key(unsigned, int) { return {}; }              // X, Y, START, SELECT
	virtual void rests(int) {}                                    // the list has come to rest on this line: for what is to be seen above
	virtual TileGo goes() { return {}; }                          // once a refresh while the page stands and no key has come: something that was asked for earlier can happen now
	virtual void tapped() {}                                      // SELECT was tapped, without the volume (TilePages::tap)
	virtual bool pass() { return false; }                         // once a refresh, a little work at a time. true: words of this page have changed
};
inline TileGo TileGo::open(std::unique_ptr<TileSheet> p, int l) { TileGo g; g.way = Open; g.page = std::move(p); g.line = l; return g; }
inline TileGo TileGo::instead(std::unique_ptr<TileSheet> p, int l) { TileGo g; g.way = Instead; g.page = std::move(p); g.line = l; return g; }
inline TileGo TileGo::back() { TileGo g; g.way = Back; return g; }
inline TileGo TileGo::leave(int o, bool h) { TileGo g; g.way = Out; g.out = o; g.home = h; return g; }
inline TileGo TileGo::under(int o) { TileGo g = leave(o); g.stands = true; return g; }

// After press(), turn() and key() the page's words are asked again, and its number of lines: nobody has to say what has changed.
namespace TilePages {
constexpr int Deep = 6;                                       // pages over one another
bool open(std::unique_ptr<TileSheet>, int line = 0);          // the first one. false: no memory, and nothing has changed
bool open(std::unique_ptr<TileSheet>, int line, std::unique_ptr<TileSheet> over, int overLine);      // two at once: `over` stands, and B there goes to the first one. No `over`: the first one alone
void tap();                                                   // from the program: SELECT was tapped
bool change(std::unique_ptr<TileSheet>, int line, int dir);   // the program has something else to show: this page takes the place of all that are open. 1 deeper, -1 back. false: no memory, or a page is just moving; nothing has changed
bool over(std::unique_ptr<TileSheet>, int line = 0);          // as if the line that stands had opened it: B there comes back. false: it is just moving, or no memory
bool pass();                                                  // once a refresh; false: the last one has closed
int  out();                                                   // the number of TileGo::leave(); 0: by B; -1: there was no memory to go on
int  outLine();                                               // ... and the line of the first page then, for whoever opens it again
void drop();                                                  // all of them, at once
bool leaves();                                                // the last one is on its way back to the row, by B
int goes();                                                     // the number the page leaves with that is on its way back to the row, 0: none is
bool home();                                                  // the page that stands goes back to the row, as by B, though nobody has pressed it. false: there is no way back now, and all of them have closed
bool isOpen();
}
namespace TileHost {                                          // from the program, beside those in tilePage.h
bool pageOpen(TileTable &, int icon, int line, int dir);      // the first page, or another in this one's place: 1 deeper, -1 back, 0 at once. The table that stood is not asked any more. false: no memory, nothing has changed
TileEvent pagePass();
bool pageLeaves();                                            // the last one goes back to where it came from, a refresh at a time: true, and pagePass() goes on until it is false; then pageClose(). false at once: no way back
void pageClose();                                             // the last one
void sound(TileDid);                                          // Step, Bump, Press, Back; More: a value has changed
}
