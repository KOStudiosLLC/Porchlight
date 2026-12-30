// A text to read on the lower screen ("What's new", one version of the history): one tile for each version, as long as its text, a dot before each piece of news
// and its further lines indented. Nothing in it is chosen: no frame, no pointer; it slides under the title box and behind the bar.
// Its drawing and its page are in tileTextPage.h; here is what needs no screen: where the lines break, how high the tiles are, where the text comes to rest, and how it moves. All lines are counted in dots
// from the upper edge of the first tile, which stands at look.mid while down() is 0. Built in with WIDE_TILES=1.
//   The text     UTF-8 as porchNews.h has it: "# 0.3 2026-12-12" begins a version, every other line is one piece of news. Or prose ("About" a game): one tile,
//                every line a paragraph, without a dot and without its room.
#pragma once
#include "tilePages.h"

struct TileText {
	static constexpr int Line = 13, Head = 9, Foot = 15, Indent = 7;         // from line to line; from a tile's upper edge to its first line, from the last one to the lower edge; the dot's room
	static constexpr int HeadLower = 4;                                      // a heading rests so much further below the title box: its letters are taller and would be cut
	static constexpr int Base = 9, Centre = 5, Dot = 2;                      // in a line: the last row of capitals, the row those of the narrow letters are centred on; there begins the dot, 2 x 2, where a heading begins
	enum Kind : u8 { Version, First, More };                                 // a heading; a piece of news begins, with its dot; it goes on
	struct Row { int y; u16 at, bytes : 14, kind : 2; };
	struct Tile { int y, high; };
	typedef int (*Wide)(std::u16string_view, bool thin);                     // TileHost::wide

	// The text is copied. before: what stands before the number in a heading; nullptr: no headings, the title box says which version it is. false: no memory
	bool take(const char *text, u32 bytes, const char16_t *before, bool prose = false);
	// Main loop, before it is seen: every word is measured twice. false: nothing to read, or no memory
	bool lay(const TileLook &, Wide);
	int tiles() const { return nTiles; }
	const Tile &tile(int i) const { return tile_[i]; }
	int rows() const { return nRows; }
	const Row &row(int i) const { return row_[i]; }
	std::u16string words(int row) const;
	bool thin() const { return thinHeads; }                                  // the headings in the narrow letters: one of them is too wide for the theme's own
	int rowAt(int y) const;                                                  // the first line that ends below y; rows(): none
	int rests() const { return nRests; }                                     // the places it comes to rest at, ascending from 0. One: all of it is seen, and it does not move
	int rest(int i) const { return rest_[i]; }
	int indent() const { return prose ? 0 : Indent; }
	int page() const { return onePage; }                                     // L and R: so far, a line of what was seen stays
private:
	std::unique_ptr<char[]> text; std::unique_ptr<Tile[]> tile_; std::unique_ptr<Row[]> row_; std::unique_ptr<int[]> rest_;
	const char16_t *before = nullptr; u32 bytes = 0; int nTiles = 0, nRows = 0, nRests = 0, onePage = 0; bool thinHeads = false, prose = false;
	template <class T, class R> void walk(const TileLook &, Wide, T tile, R row) const;
};

// How it moves. Up and down: a line a press; held it goes on without a stop, a dot a refresh, after a second two; let go it comes to rest at the next line.
// L and R: a page. The pen has it directly. At both ends the list's small bump. What fits does not move at all, and nothing is heard. (Session D's film.)
// Vertical blank: no memory, no letters. Everything lies in here, so a refresh that cannot be shown yet is taken back by copying it.
struct TileTextWay {
	void open(const TileText &t) { *this = TileTextWay(); text = &t; }
	TileDid keys(unsigned pad);                                              // the sample of the pad. Step or Bump: what is to be heard
	void pen(bool touches, int y, bool on);                                  // on: it came down where the text is
	bool tick();                                                             // one refresh further; false: it stands as it was
	int down() const { return ((x + One / 2) >> 8) + (nudgeAt ? nudges[nudgeAt - 1] * nudgeWay : 0); }      // so many dots it stands higher
	bool stands() const { return !v && !nudgeAt && !asked && !drags && x == text->rest(goal) * One; }
private:
	static constexpr int One = 256, Speed = 2 * One, Held = One, Far = 12 * One, Pen = 48 * One, More = 179, Give = 4;      // More: 0.7 dots faster or slower a refresh
	static constexpr u8 nudges[] = {2, 4, 4, 4, 3, 2, 1, 1};                 // the list's
	const TileText *text = nullptr;
	int x = 0, v = 0, goal = 0, most = Speed, held = 0; unsigned was = ~0u;
	bool runs = false, bumped = false, touched = false, drags = false; u8 nudgeAt = 0, n = 0; s8 nudgeWay = 0, asked = 0;
	int from = 0, at = 0, last = 0, lately[4] = {};
	TileDid bump(int d);
	int near(int x) const;
};
