// One game's page (pageGame.h).
#ifdef WIDE_TILES
#include "pageGame.h"
#include "pageWords.h"
#include "../language.h"
#include "../graphics/navFooter.h"
#include "common/homeGuestFixed.h"
#include <cstdio>
#include <new>
#ifdef HOME_GUEST_HW
#include "../coldPages.h"
#endif
#ifdef TILE_COUNTS
#include <nds.h>
#endif
namespace {
struct Page final : TileSheet {
	static constexpr int Slots = 10;
	enum What : u8 { Start, Slot, Cheats, Manual, Box, About, Options };
	What what[7]; int count = 0, kept = -1;
	GameSays says; bool asked = false; GamePage::Left went = GamePage::Play;      // the page that lay over this one
	s8 stands[Slots];                                      // is there a save of this number; -1: not asked yet

	void look() { if (says.slot >= 0 && stands[says.slot] < 0) stands[says.slot] = GamePage::saved(says.slot); }
	void comes() override {
		if (asked) { if (went == GamePage::Cheats) says.cheats = GamePage::cheats(); return; }      // back from a page: only what it can have changed, or B stands still for the card
		asked = true; says = GameSays(); GamePage::says(says);
		if (says.slot >= Slots) says.slot = 0;
		title = says.title; name = says.maker; back = pageWords(STR_BACK); counted = false;
		kept = says.slot; for (s8 &s : stands) s = -1;
		look();
		count = 0; what[count++] = Start;
		if (says.slot >= 0) what[count++] = Slot;
		if (says.cheats >= 0) what[count++] = Cheats;
		if (says.manual && !says.box) what[count++] = Manual;      // it lies in the box; a line of its own only where no box can come
		if (says.box) what[count++] = Box;
		if (says.about) what[count++] = About;
		if (says.options) what[count++] = Options;
	}
	int lines() override { return count; }
	void line(int i, TileLine &to) override {
		const std::string *const words[] = {says.paused ? &STR_TP_RESUME : &STR_TP_PLAY, &STR_TP_SAVE_SLOT, &STR_CHEATS, &STR_OPEN_MANUAL, &STR_YD_CASE, &STR_TP_ABOUT, &STR_TP_OPTIONS};
		to.word = pageWords(*words[what[i]]);
		to.does = what[i] == Start ? to.word : pageWords(what[i] == Slot ? STR_TP_CHANGE : STR_TP_OPEN);
		if (what[i] == Slot) { to.value = pageWords(std::to_string(says.slot + 1)); to.turns = true; if (!stands[says.slot]) to.say = pageWords(STR_TP_EMPTY); }
		if (what[i] == Cheats && says.cheats > 0) { char t[48]; snprintf(t, sizeof t, STR_TP_NUMBER_ON.c_str(), says.cheats); to.value = pageWords(t); to.on = true; }
	}
	bool turn(int i, int by) override {
		if (what[i] != Slot) return false;
		says.slot = (says.slot + by + Slots) % Slots; look();
		return true;
	}
	// The number is written once, when the player goes on, and not at every step.
	bool keep() {
		if (says.slot == kept) return true;
		if (GamePage::keep(says.slot)) { kept = says.slot; return true; }
		says.slot = kept; look();
		return false;
	}
#ifdef COLD_TILES
	void rests(int i) override { coldNear(what[i] == Manual ? ColdNear::Manual : ColdNear::Nothing); }      // Home reads the program behind it now
#endif
	TileGo press(int i) override {
		if (!keep()) return TileGo::open(GamePage::refused());
		static constexpr GamePage::Left to[] = {GamePage::Play, GamePage::Play, GamePage::Cheats, GamePage::Manual, GamePage::Box, GamePage::About, GamePage::Options};
		const GamePage::Left where = to[what[i]];
		went = where;
		if (where != GamePage::Play) if (auto page = GamePage::deeper(where)) return TileGo::open(std::move(page));
		if (where == GamePage::Manual) navFooterRowWaits(true);
		return TileGo::leave(where, where == GamePage::Play);
	}
#ifdef TILE_COUNTS
#ifdef TILE_TESTS
	TileGo key(unsigned keys, int) override { return keys & KEY_SELECT ? TileGo::leave(GamePage::Tests) : TileGo(); }      // test builds: the pages of tilePageTest()
#endif
#endif
	TileGo closes() override { return keep() ? TileGo::back() : TileGo::open(GamePage::refused()); }
};
} // namespace
std::unique_ptr<TileSheet> gamePage() { return std::unique_ptr<TileSheet>(new (std::nothrow) Page); }
#endif
