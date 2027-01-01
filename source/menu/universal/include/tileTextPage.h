// The text of tileText.h on the lower screen: a page that draws itself (TileSelf, tilePage.h). It goes over the layer in rows of small tiles, as a list does; a row is
// written before it is seen, and what is not written yet, the movement waits for. Built in with WIDE_TILES=1.
#pragma once
#include "tileText.h"
#include <functional>

struct TileTextPage final : TileSelf {
	explicit TileTextPage(TileText &t) : TileSelf(Text), text(t) {}
	~TileTextPage() override { closes(); }
	bool opens(const TileLook &, int first) override;
	bool work() override;
	bool ready() const override { return kept && whole(shown); }
	void leaves() override;
	void closes() override;
#ifndef HOME_GUEST                                                           // (Home has no room, and no such page)
	void box(TileBox &b) override { b.does = does; }
	std::u16string does;                                                     // what A does, for the bar; set before the page comes. Empty: nothing
#endif
	// ---- vertical blank
	TileEvent keys(unsigned pad, unsigned fresh, int x, int y);
	bool scene();
	int down() const { return shown; }
	void firstTile(int &top, int &high) const { top = look.mid + (text.tiles() ? text.tile(0).y : 0) - shown; high = text.tiles() ? text.tile(0).high : 0; }      // the first tile on the screen
	const u16 *row(int r) const;                                             // the map's entries for this row of the layer, counted from its first line
private:
	static constexpr int Strips = 32, Lines = 4, Ahead = 6, Behind = 2, Edges = 8, Columns = 28, None = -0x7FFFFFFF;
	struct Strip { volatile int row = None; volatile u32 used = 0; u32 own = 0; bool poor = false; u16 map[Columns]; };      // own: the columns whose small tile was taken for them; poor: there were none left for its letters
	struct Drawn { int line = -1, from = 0, to = 0; u32 asked = 0, dots[24][Columns]; };     // a line's letters, in the tile's colours; the rows that have any
	struct Kept { Strip strips[Strips], past[3], plain; Drawn lines[Lines]; };        // past: what rows were before they were written again, one a refresh; plain: the tile's middle without letters
	TileText &text; TileTextWay way; TileLook look = {}; Kept *kept = nullptr;
	int first = 0; volatile int shown = 0, toward = 1;                       // the layer's line of the text's first dot; what the last scene showed
	volatile u32 now = 0, changes = 0; u32 seen = 0, asks = 0;
	int trim = 0, penX = 0, penY = 0; bool met = false, leaving = false, told = false, penOn = false, penBeside = false;
	void window(int d, int &lo, int &hi) const;
	bool whole(int d) const;
	const Drawn *drawn(int line);                                            // null: it has been drawn just now, and that was enough work for once
	u16 plain(int c, const u32 *dots);                                       // 0: there is no small tile left
	bool write(int r, int keep);
	void back(Strip &);
};

// The page of it: a TileSheet without lines, so B goes back, and A does nothing, or the one thing that follows from what was read: page.does in the bar, then() (no sound from here).
struct TileTextSheet : TileSheet {
	TileText read; TileTextPage page{read};
	int lines() override { return 0; }
	void line(int, TileLine &) override {}
	TileSelf *own() override { return &page; }
#ifndef HOME_GUEST
	std::function<TileGo()> then;
	static constexpr unsigned A = 1;                                         // KEY_A: not everybody who reads this has the keypad's names
	TileGo key(unsigned keys, int) override { return keys & A && then ? then() : TileGo(); }
#endif
};
