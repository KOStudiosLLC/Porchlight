// A page of wide tiles on the lower screen: a table of lines, each with its word on the left and its value on the right. The tiles pass through a frame that
// stands at the first place and has a tile of its own; at the end of the list they stop and the frame goes on down.
// The page knows no game, no setting and no program. Whoever shows one hands over a table, and gives it picture memory, letters and the theme (TileHost, at
// the end). It never waits: pass() once a refresh from the main loop writes ahead what is to be seen next and says what the user did; the vertical blank
// moves everything. So the caller can go on with whatever moves above. Built in with WIDE_TILES=1.
#pragma once
#include <nds/ndstypes.h>
#include <string>
#include <string_view>

struct TileLine {
	std::u16string word, value;     // on the tile, left and right
	std::u16string say;             // second line of the title box, once the list stands on this line: only what the tile does not say
	std::u16string does;            // what A does, for the bar; empty: A does nothing here
	bool on = false;                // the value stands in the frame's colour
	bool pale = false;              // cannot be used: half as strong
	bool arrow = false;             // an arrow in the middle, from the word to the value, as strong and as coloured as the value (Change buttons)
	u8 part = 255;                  // 0 .. 100: so much of the tile is filled with the frame's colour (something that takes time); 255: an ordinary tile. Seen on the line in the frame, in programs built with TILE_FILLS=1
	signed char valueShift = 0;     // a short movement of a value between its two arrows
	bool turns = false;             // more than two values: a point on each side of it while it is in the frame, and the bar names LEFT and RIGHT, not A. (On and Off: A alone is named; LEFT and RIGHT are told all the same)
};
struct TileSelf;
struct TileTable {
	std::u16string title, back;     // first line of the title box; the bar's word for B
	std::u16string name;            // the second line where a line has nothing to say, a game's name; it stays while a key is held
	bool second = true;             // a second line can come here: the first one keeps its upper place from the beginning
	bool counted = true;            // the place ("3 / 8") behind the title, with more than four lines; false: never, the title is a name
	bool jumps = true;              // L and R go through the list; false: they are somebody else's here
	virtual int lines() = 0;        // 0: only the title box and the bar, a message
	virtual void line(int i, TileLine &to) = 0;      // main loop, a few lines before they are seen; `to` comes empty
	virtual TileSelf *own() { return nullptr; }       // it draws itself: a text to read, the keyboard. There are no lines then
	virtual ~TileTable() {}
};
// The theme's material. The tile is `cols` columns of 8 dots, 4 bits a dot, its colours 1 .. 15 with the letters' among them.
struct TileLook {
	u8 high, step, mid, top, shown;  // a tile's rows; from tile to tile; the screen line of the first place; the first line tiles are seen in; so many lines at rest
	u8 col, cols;                    // the tile's first column of 8 dots, and how many
	u8 pad, centre;                  // from the tile's edge to its words; the row of the tile their capitals are centred on
	u8 frameX, frameUp;              // where the frame's picture of 256 x 40 begins; its rows above the tile
	const u32 *tile;                 // high x cols
	const u32 *frame;                // 40 x 32, 4 bits a dot, its colours from 32 on in the frame's own palette
	u8 ink[4][4];                    // the tile's colours for letters: word, value, a value that is on, pale; each by how strong the dot is (0: none)
};
enum class TileDid : u8 { Nothing, Step, Bump, Press, Less, More, Back, Key, Pen };
struct TileEvent { TileDid did = TileDid::Nothing; int line = 0; unsigned keys = 0; int x = 0, y = 0; };   // Key: a button that is not the page's; Pen: a tap beside the tiles
// The frame's picture, its first line on the screen, and how far it stands to the side of its place; how far the frame stands below the first place. A page
// without lines: 192, both are out of sight. word: the picture of the word that is on its way (room 2), its first column and line; 192: none.
// row: so many dots the program's own row has gone to the left while the page takes its place; Gone: altogether, the page stands alone. at: the refresh of that way.
struct TileScene { bool changed; int frameY, frameRoom, pointer, frameX = 0, wordX = 0, wordY = 192; static constexpr int Gone = 304, Refreshes = 14; int row = Gone, at = 0; };
struct TileOver { int left = 0, right = 0, top = 0, bottom = 0; };         // on the screen; right and bottom: the first ones that are none of it
// A page that draws itself has the layer between title box and bar, and no tiles, frame or pointer. It writes its rows of the layer ahead, into small tiles from
// TilePage::take(). Here is the main loop's half. The vertical blank's half is called by name (tilePage.cpp, "a page that draws itself"), for the interrupt of a
// page inside a waiting game may not call through a pointer: keys(), scene(), down() and row(), as in tileTextPage.h.
struct TileBox;
struct TileSelf {
	enum Kind : u8 { Text, Menu, Cover } const kind;                       // from Menu on: one of the program's own, with sprite memory of its own. Cover: Home has to tell it from the keyboard
	u8 side = 0;                                                          // so many columns more on each side than a tile has; no row may then reach the title box or the bar
	explicit TileSelf(Kind k) : kind(k) {}
	virtual bool opens(const TileLook &, int first) = 0;                  // first: the layer's line of its first dot, any of the eight places in a small tile. false: no memory
	virtual bool work() = 0;                                              // one piece, the most pressing one; false: there is none
	virtual bool ready() const = 0;                                       // what it shows now is written
	virtual bool comes() { return false; }                                // it is ready and still coming in: a piece of what it shows only when it stands. false: there is none
	virtual void box(TileBox &) {}                                        // words of its own for the title box and the bar
	virtual void leaves() {}                                              // another page comes in beside it: small tiles nobody sees are given back
	virtual void closes() = 0;                                            // all of it is given back
	virtual ~TileSelf() {}
};
// The program's own ones: the menu calls them as they are, Home by name (tilePage.cpp).
struct TileSelfMenu : TileSelf {
	explicit TileSelfMenu(Kind k = Menu) : TileSelf(k) {}
	virtual TileEvent keys(unsigned pad, unsigned fresh, int x, int y) = 0;     // interrupt, as the next three. Everything that is pressed; fresh: since the last refresh
	virtual bool scene(TileScene &) = 0;                                  // one refresh further; true: something looks different. It may show a picture of its own in the frame's place
	virtual int down() const = 0;                                         // the layer's lines it has gone
	virtual const u16 *row(int r) const = 0;                              // the map's entries for this row of the layer, counted from its first line; null: nothing there
};
// The words of the title box and the bar. count: the place, "12 / 80", with more than four lines; widest: the widest there will be on this page, so that
// neither the title nor the number's beginning ever moves. turns: the bar names LEFT and RIGHT for `does`. upper: the first line stands at its upper place.
// fresh: the first box of a page, by which its title's place is settled. caret: the title is being written; pale: nothing is written yet.
struct TileBox { std::u16string one, count, widest, two, does, back; bool turns = false, upper = false, fresh = false, pale = false, caret = false; };

namespace TilePage {
constexpr int Bar = 170, Tiles = 768, RoomBytes = 256 * 40;              // the bar's first line; small tiles of the layer; one picture of the frame
// ---- main loop
bool open(TileTable &, const TileLook &, int first = 0);                 // everything the first picture needs is written; false: no memory
void show(bool fromRow = false, unsigned keys = 0);                                         // from the next refresh on the page moves and answers. fromRow: it comes in from the right first, while the row goes. keys: pressed before it was there
#ifndef HOME_GUEST
bool unfolds(int &top, int &high);                                       // before show(): the page does not come in from the side, it stands in its place and is uncovered there. Where its first tile lies on the screen; false: it is no page of text
#endif
bool leave();                                                            // the same way back; pass() goes on until hasLeft(). false: something moves, it has to go at once
bool hasLeft();
void chosen(u8 *words, u8 *values);                                     // the words of the line in the frame, as they stand on its tile, into 24 rows of 256 dots each: 4 * group + 1 .. 3, the screen's columns
TileEvent pass(u32 most = 268000);                                       // once a pass; at most so many ticks of work, and one more piece
int  line();
int  frameRoom();                                                        // while a page that draws itself comes in: the picture of the frame that goes. The other one is free
void again(int line = -1);                                               // its words have changed; -1: all
void go(int line);
bool stands();                                                           // nothing moves, no arrow is held
// Another page in this one's place: 1 deeper, it comes from the right; -1 back; 0 at once, when it is written. The table that stood is not asked any more. The pressed
// line goes with its page; its word goes up into the title box if it is the next page's title, else behind its edge, and comes back the same way.
bool turn(TileTable &, int first, int dir);                              // false: no page stands
bool turning();
void close();                                                            // after the last scene with the page has gone
int  take();                                                             // for a page that draws itself: one of the layer's small tiles, -1: there is none;
void give(int tile);                                                     // back, once nobody sees it (what is given while another page comes waits until that one has come);
int  left();                                                             // how many there are;
u8  *scratch();                                                          // and 24 rows of 256 dots for TileHost::letters(), to be used at once
bool isOpen();
// ---- vertical blank
unsigned keys(unsigned pad, int penX, int penY);                         // the sample of the pad; back: what is left of it for others
bool scene(TileScene &);                                                 // one refresh further; false: no page
constexpr int Away = 512;
int  beside(bool goes);                                                  // after it: so many dots to the right of its place stands a picture of the page that is there or comes, or (goes) of the one that goes; Away: none goes
void blank();                                                            // the layer, in the blank that shows the scene
}
// ---- what the program gives. Direct calls: the interrupt of a page inside a waiting game may not call through a pointer.
namespace TileHost {
u32 *tiles();                                                            // 768 small tiles of 32 bytes, the first one empty
vu16 *map();                                                             // 32 x 32 (and as many again to the right)
u16 colours();                                                           // the map entries' palette bits
u32 *room(int which);                                                    // 0, 1: two pictures of the frame in sprite memory: four of 64 x 32, eight of 32 x 8 below them, 256 colours. 2: the word on its way, four of 64 x 32; null: no memory for it
void scroll(int right, int down);                                        // interrupt: the layer's column and line in the screen's first corner
int  wide(std::u16string_view, bool thin);                               // in dots; thin: the narrow letters, else the theme's own
void letters(u8 *rows, int x, int centre, std::u16string_view, bool thin, int group);   // into 24 rows of 256 dots: 4 * group + 1 .. 3
int  feet(bool thin);                                                    // the row of those 24 their capitals stand on (centre: the look's)
bool box(const TileBox &, bool waits = false);                           // the words of the title box and of the bar, for the next blank, or for boxGo(); false: the last ones have not been shown yet
int  rowTop(int at);                                                     // interrupt: from the row into the page and back: the first line tiles are seen in at this refresh of it
bool boxRoom(bool take);                                                 // what boxTurn() needs, taken and given back; false: no memory
void boxTurn(const TileBox &from, const TileBox &to, int dir, bool named);  // one page goes and another comes, 1: to the left: the words of both title boxes and both bars, for boxMove(). named: the first line of the deeper page is the word on its way and not among them
void boxMove(int at, int gone, bool landed, const TileOver &over);                             // interrupt, once a refresh of it (1, 2 ..): the words of the page that goes are `gone` dots on their way, the other page's come behind them, 304 dots further; what is the same on both stays. landed: the word on its way is in its place
void boxGo();                                                            // interrupt: the words that wait are shown with this scene
void title(const TileBox &, bool goes, u8 *rows, int &x, int &feet);     // the first line alone, of the page that goes or of the one that comes: where its word begins, the screen's line its capitals stand on; rows: drawn at that column into 64 rows of 256 dots, standing on row 39
int  more();                                                             // so many dots of the second line box() has just written do not fit; 0: all of it is seen
bool moreWork(int x, int way);                                           // it goes past, x dots further left by now, to its end (1) or back (-1): one piece of what is seen next; false: it is all written
bool moreReady(int x);                                                   // interrupt: it can stand there
void moreShow(int x);                                                    // interrupt, in the blank: there it stands
void wordInk(int mix);                                                   // interrupt: the word on its way, its colours 65 .. 67: 0 as on the tile .. 8 as in the title box
u32  ticks();                                                            // of 33.5 MHz
}
#ifdef TILE_COUNTS
enum { TileRest, TileTen, TileTwenty, TileModes };                       // times in ticks; one of each for rest and single steps, ten a second, twenty a second
struct TileCount {
	u32 refreshes[TileModes], missed[TileModes], moved[TileModes], waits[TileModes], waitsBegun[TileModes];   // missed: refreshes scene() was not called in; waits: refreshes that stood because a line was not written
	u32 steps[TileModes], lines[TileModes], lineTicks[TileModes], lineMost[TileModes], boxes[TileModes], boxTicks[TileModes], boxMost[TileModes];
	u32 sceneTicks[TileModes], sceneMost[TileModes], blankTicks[TileModes], blankMost[TileModes], aheadLeast[TileModes];
	u32 isrTicks[TileModes], isrMost[TileModes], late[TileModes], showLine[TileModes];     // the program's: its whole handler from the blank's first line on; blanks it came too late to show a picture in; the line the layer was done at, at the latest
	u32 turns, turnWaits, turnMost, mixMost, heapOpen, heapLeast, mode, pictures, picTicks, picMost, material, pool, poolLeast, poolOut, openTicks, fitTicks, thin, jumps, drags, events, eventsLost;
};
extern TileCount tileCount;
#endif
