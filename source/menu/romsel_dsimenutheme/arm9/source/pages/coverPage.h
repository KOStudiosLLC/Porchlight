// The large cover's page on the lower screen: the whole cover, small, and round the part of it that is seen above a ring in the frame's colour, which the pen
// moves. A page that draws itself (TileSelf, tilePage.h). Cover and ring are one picture in full colour in sprite memory, so they come and go with the page.
// What is above, the keys and the reading of the scan are coverAbove.cpp's: it says here what it shows. Built in with WIDE_TILES=1. In Home both files
// are a loaded piece, "large" (coldPages.h): it is there from the moment the line that opens this page is chosen until another one is.
#pragma once
#include "tilePages.h"
#include "../navInput.h"
#include "../penWindow.h"
#ifdef HOME_GUEST
using CoverWhole = const struct CoverPieces &;                // coverPieces.h
#else
using CoverWhole = const u16 *;
#endif

struct CoverPage final : TileSelfMenu {
	static constexpr int Ring = 4;                           // its dots; and as many are free on each side of the picture for it
	static constexpr PenWindow::Rect Room{24, 46, 208, 114}, Free{0, 44, 256, 124};      // where the small cover may lie; where a pen takes the picture above itself
	PenWindow::Rect map{64, 46, 128, 114};                   // where it lies: a scan of 768 x 680, until another one has said otherwise
	const std::string game; const bool flips, first;         // navGameKey(); both sides are there; the side it is seen from at first: the front, if there is one
	CoverPage(std::string key, unsigned sides) : TileSelfMenu(Cover), game(std::move(key)), flips(sides == 3), first(!(sides & 1)) { reader.reset(first, flips ? 0 : -1, 0); there = true; }
	~CoverPage() override { closes(); there = false; }
	static bool there;                                       // one is open or on its way: Home keeps its piece
	// ---- main loop, from coverAbove.cpp
	void refresh(const char *error);                         // once a refresh: the pages go on, and the small cover is put in once it is there whole
	void shape(int w, int h);                                // the scan's
	bool can(bool back);                                     // a piece of reading; true: that side is there small, or the case has none
	void turn(bool back);                                    // that side, from the next shown() on
	void made(CoverWhole, int w, int h);                          // the scan of the side that is seen is whole: where the case has none small, it is made of this
	void part(const GameCover::View &);                      // what the next picture above shows
	void shown();                                            // that picture is on its way: the ring, and another side, are seen in the same refresh
	bool left() const { return leaving; }                    // B
	bool asked() const { return reader.target; }             // the side Y has asked for
	NavReaderMoves moves();                                  // the other keys, since it was asked last
	volatile unsigned held = 0; volatile int penX = 0, penY = 0;      // the pad as the last refresh had it. The page alone gets it: for everybody else no key is down while it is up
	void aboveIsBack();                                      // above comes again what stood there: the page goes, too
	// ---- TileSelf
	bool opens(const TileLook &, int) override;
	bool work() override { return false; }
	bool ready() const override { return true; }
	void box(TileBox &) override;
	void closes() override;
	TileEvent keys(unsigned pad, unsigned fresh, int x, int y) override;
	bool scene(TileScene &) override;
	int down() const override { return 0; }
	const u16 *row(int) const override { return nullptr; }
private:
	NavReaderButtons reader;
	u16 *store = nullptr; int wide = 0, high = 0;            // the picture without the ring, its free dots included
	u16 ink[Ring] = {};
	const char *error = nullptr;
	bool side = false, has = false;                          // the one in the store; it is the cover, not blank paper
	PenWindow::Rect laid, next, is;                          // the ring: for the next picture above; for the next blank; as it stands. No width: none
	volatile bool due = false, leaving = false, done = false, anew = false;
	bool take();
	void drop();
	void draw(u16 *to);                                      // the side as the case has it, or blank paper until it is there, as a page of the manual that is still being read
	template <class Row> void fill(u16 *to, const Row &from, int w, int h);      // from(y): where the picture's row y lies
	void ring(const PenWindow::Rect &, bool on);
};
// The page is there and nobody shows its cover above yet: whoever has the main loop does (pageGameMenu.cpp).
extern CoverPage *coverWaits;
#ifdef HOME_GUEST
extern volatile bool coverFrames; void coverFrame();         // instead of tilePageAlso (graphics/tilePageMenu.h)
#endif
std::unique_ptr<TileSheet> coverSheet(std::u16string title, std::u16string from, std::string key, unsigned sides);      // from: whose picture it is, under the title
// The game's case has both sides small, as they are wanted here. One of them, read ahead: a piece a call. true: it is there, or there is none.
bool coverAhead(const std::string &key, bool back);
void coverForget();                                           // the game wants the memory
