// What each button does in one game (pageOptions.h): on the left the one that is pressed, on the right what it does.
#ifdef WIDE_TILES
#include "pageOptions.h"
#include "pageWords.h"
#include "tileAsk.h"
#include "../language.h"
#include "../perGameSettings.h"
#include <new>
namespace {
struct Buttons final : TileSheet {
	static constexpr int Keys = 12;
	static constexpr u8 order[Keys] = {0, 1, 10, 11, 9, 8, 6, 7, 5, 4, 3, 2};     // A B X Y L R Up Down Left Right START SELECT, as numbers of perGameSettings_remappedKeys
	bool paused;
	static int does(int key) { const int k = perGameSettings_remappedKeys[key]; return k >= 0 && k < Keys ? k : key; }     // a number nobody has: the button itself
	static std::u16string word(int key) {
		switch (key) {
			case 0: return u"\uE000"; case 1: return u"\uE001"; case 10: return u"\uE002"; case 11: return u"\uE003"; case 9: return u"\uE004"; case 8: return u"\uE005";
			case 2: return u"SELECT"; case 3: return u"START";
			default: return pageWords(key == 6 ? STR_TO_UP : key == 7 ? STR_TO_DOWN : key == 5 ? STR_TO_LEFT : STR_TO_RIGHT);
		}
	}
	static bool changed() { for (int k = 0; k < Keys; ++k) if (does(k) != k) return true; return false; }
	static int missing() {                                         // the first button that none is set to; -1: there is one for each
		unsigned there = 0; for (int k = 0; k < Keys; ++k) there |= 1u << does(k);
		for (const u8 k : order) if (!(there >> k & 1)) return k;
		return -1;
	}
	Buttons(std::u16string n, bool p) : paused(p) { title = pageWords(STR_TO_BUTTONS); back = pageWords(STR_BACK); name = std::move(n); }
	int lines() override { return Keys + 1; }
	void line(int i, TileLine &to) override {
		if (const int k = missing(); k >= 0) to.say = tileNamed(pageWords(STR_TO_NO_BUTTON), word(k)); else if (paused) to.say = pageWords(STR_TO_RESTART);
		if (i == Keys) { to.word = pageWords(STR_TO_RESET_BUTTONS); if (changed()) to.does = pageWords(STR_TP_RESET); else to.pale = true; return; }
		to.word = word(order[i]); to.value = word(does(order[i])); to.on = does(order[i]) != order[i];
		to.arrow = to.turns = true; to.does = pageWords(STR_TP_CHANGE);
	}
	bool turn(int i, int by) override {
		if (i == Keys) return false;
		int at = 0; while (order[at] != does(order[i])) ++at;
		perGameSettings_remappedKeys[order[i]] = order[(at + by + Keys) % Keys];
		return true;
	}
	TileGo press(int i) override { if (i == Keys) for (int k = 0; k < Keys; ++k) perGameSettings_remappedKeys[k] = k; return {}; }
};
} // namespace
std::unique_ptr<TileSheet> buttonsPage(std::u16string name, bool paused) { return std::unique_ptr<TileSheet>(new (std::nothrow) Buttons(std::move(name), paused)); }
#endif
