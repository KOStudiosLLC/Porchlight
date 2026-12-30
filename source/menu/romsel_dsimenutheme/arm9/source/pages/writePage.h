// The keyboard of writeName.h on the lower screen: a page that draws itself (TileSelf, tilePage.h). The keys are the theme's own tile cut small, on the layer; the
// chosen one is a picture that lies over its key, filled with the frame's colour, so it is there in the next refresh whatever else has to be drawn. The name grows
// in the title box. In the menu only: in Home the card can only be read. Built in with WIDE_TILES=1.
#pragma once
#include "tilePages.h"
#include "writeName.h"
#include <functional>
#include <string>
#include <utility>
#include <memory>

struct WritePage final : TileSelfMenu {
	using Kind = WriteName::Kind;                            // a key's, not the page's
	std::u16string said;                                     // why the card said no
	explicit WritePage(WriteName::Writer &w) : writer(w) { side = 2; }
	~WritePage() override { closes(); }
	bool opens(const TileLook &, int first) override;
	bool work() override;
	bool ready() const override { return kept && !kept->fresh; }
	bool comes() override;
	void box(TileBox &) override;
	void closes() override;
	// ---- vertical blank
	TileEvent keys(unsigned pad, unsigned fresh, int x, int y) override;     // Key with KEY_START: the name is new, writer.name(). Back: nothing has changed
	bool scene(TileScene &) override;
	int down() const override { return 0; }
	const u16 *row(int r) const override;
private:
	static constexpr int NameRoom = 188, Lists = WriteName::Rows + 1, High = 24, Columns = 30, Left = 8, Bands = 16, Most = 384, Enough = 280;     // the first column's dot; rows of small tiles; enough of them free for every letter
	struct Small { u32 sum; s16 next; u16 tile, users; };                    // one small tile that several places use, upright or mirrored; next: of the same head, or the next spare one
	struct Kept {
		u32 rows[Lists][High][Columns];                      // each row of keys in the tile's colours, 4 bits a dot
		u16 map[2][Bands][Columns]; s16 head[64], of[TilePage::Tiles]; Small small[Most]; s16 spare = 0;     // of: whose a small tile is
		char16_t laid[WriteName::Rows][WriteName::Cols], says[2][WriteName::Rows][WriteName::Cols]; u32 signs[2][Lists];      // what stands on the keys: in rows, on each map; and those rows' signs
		bool fresh = true;                                   // nothing has been shown yet
	};
	struct Spot { s16 x = 0, y = 192, wide = 0, high = 0; };
	WriteName::Writer &writer; TileLook look = {}; Kept *kept = nullptr;
	int first = 0, base = 0;                                 // the layer's line of the page's first dot; the first row of small tiles
	u32 change = 0, sign[Lists] = {}; u16 bandsDue = 0; u8 rowsDue = 0; bool bare = false, hotDue = false, copied = false;     // bare: the page before has the small tiles still, so the keys are without letters
	int edge0 = 0, edge1 = 0;                                // the tile's first and last dot
	Spot spot[2];
	volatile u32 now = 0, shownAt = 0; volatile u8 shown = 0, room = 0; volatile bool mapDue = false, roomDue = false, roomWith = false; u32 roomAt = 0; s8 hotRow = -1, hotCol = -1; bool old = false;     // old: the other map's small tiles have not been given back
	bool told = false;                                       // (above) roomWith: the chosen key's picture is shown together with the map, for its letter is another too
	WriteName::Key chosen() const;                           // with what stands on it now
	char16_t says(const WriteName::Key &) const;
	bool roomFree() const { return !roomDue && !roomWith && now != roomAt; }
	u32 signOf(int row) const;
	int from(int y, int high) const;                         // which row of the theme's tile is row y of a key
	void label(const WriteName::Key &, u8 *dots, int group) const;
	void keyRow(int list);
	void band(int b);
	void use(u16 &cell, const u32 *dots);
	void drop(u16 &cell);
	void hot(const WriteName::Key &);
};

namespace TileHost { bool has(char16_t); const u8 *filled(); }     // has: both sizes of letters have this one. filled:                  // the picture's colours of a tile that is filled with the frame's: for each of the tile's sixteen, and from 16 on for a letter's strengths 0 .. 3
// keep(name): the name is new. Nothing: the card has it, and the page closes. Else the reason, which stands under the name until something else is written.
struct WriteSheet final : TileSheet {
	std::unique_ptr<WriteName::Source> names; WriteName::Writer writer; WritePage page{writer};
	std::function<std::u16string(const std::string &)> keep;
	WriteSheet(std::unique_ptr<WriteName::Source> n, const WriteName::Start &s, std::function<std::u16string(const std::string &)> k) : names(std::move(n)), writer(*names, s), keep(std::move(k)) { back = u"Back"; }
	int lines() override { return 0; }
	void line(int, TileLine &) override {}
	TileSelf *own() override { return &page; }
	TileGo key(unsigned, int) override { page.said = keep(writer.name()); if (page.said.empty()) return TileGo::back(); writer.refused(); return {}; }
};
