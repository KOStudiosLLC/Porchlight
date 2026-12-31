// The game's box (pageBox.h).
#ifdef WIDE_TILES
#include "pageBox.h"
#include "pageWords.h"
#include "../language.h"
#include "../graphics/navFooter.h"
#include <nds.h>
#include <new>
#include <utility>
namespace {
using namespace BoxPage;
struct Sheet final : TileSheet {
	Is now; const bool has; bool opens, takes = false, reads = false, covers = false; int named = -1;      // takes, reads, covers: asked for before the box could
	Sheet(bool manual, bool lid) : has(manual), opens(lid) { quiet = true; jumps = false; counted = false; }
	int lines() override { return 1 + (now.loading ? has : now.manual); }
	int thing(int line) { return line || lines() == 1; }
	void line(int i, TileLine &to) override {
		const int t = thing(i);
		to.word = pageWords(t ? STR_YD_CARD : STR_OPEN_MANUAL);
		if (now.view == Shut) to.does = pageWords(STR_TP_OPEN);
		else if (now.view == Hand && now.chosen == t) { if (t) to.does = pageWords(now.resume ? STR_TP_RESUME : STR_TP_PLAY); else if (now.reads) to.does = pageWords(STR_BX_READ); }
		else if (now.taken >> t & 1) to.does = pageWords(STR_BX_TAKE_OUT);
	}
	void comes() override { now = is(); named = -1; back = pageWords(now.view == Hand ? STR_BX_PUT_BACK : STR_BACK); }
	bool pass() override {
		const Is was = now; const int had = lines(); now = is();
		if (opens && now.stands) { opens = false; take(); now = is(); }
		if (TilePage::turning()) return !(now == was);
		if (const int is = opens ? None : now.view == Open ? None : now.cover && now.view == Shut ? HandsCover : Hands; is != named) strip(Strip(named = is));
		if (TilePage::stands() && had == lines()) { if (const int t = thing(TilePage::line()); t != now.chosen) {      // the list says what is chosen: what was in the hand goes back first
			if (now.view == Hand) back_();
			else if (now.view == Open && !now.busy && (now.taken >> t & 1)) choose(t);
		} else if (takes && now.view == Open) { takes = false; take(); } }
		hands();
		if (now == was) return false;
		back = pageWords(now.view == Hand ? STR_BX_PUT_BACK : STR_BACK);
		return true;
	}
	TileGo press(int i) override {
		opens = false; now = is();
		if (now.view == Shut) { take(); return {}; }
		if (now.chosen != thing(i)) { takes = true; if (now.view == Open) choose(thing(i)); return {}; }
		if (now.view == Hand && now.chosen) { strip(None); return TileGo::leave(Start); }
		reads = now.view == Hand && !take();      // still on its way into the hand
		if (now.view == Open) take(); else if (!reads) return read();
		return {};
	}
	TileGo goes() override {
		if (reads) { now = is(); if (now.view != Hand || now.chosen) reads = false; else if (take()) return read(); }
		if (covers && now.view == Shut && !now.busy) { covers = false; if (now.cover) if (auto page = cover()) { strip(None); return TileGo::open(std::move(page)); } }
		return {};
	}
	TileGo read() { strip(None); navFooterRowWaits(true); return TileGo::leave(Read); }
	bool turn(int i, int by) override {              // they lie side by side in the box
		if (now.view != Open || lines() != 2 || i == (by > 0)) return false;
		TilePage::go(by > 0); return true;
	}
	TileGo key(unsigned keys, int) override {
		if (keys & KEY_X && now.view != Open) spin();
		return {};
	}
	void tapped() override { covers = now.view == Shut; }
	void back_() { takes = reads = false; BoxPage::back(); }
	TileGo closes() override {
		opens = covers = false; now = is();
		const bool shut = now.view == Shut; back_();
		if (!shut) return {};                         // what goes back into the box, and its lid, are heard as themselves
		TileHost::sound(TileDid::Back); strip(None);
		return TileGo::back();
	}
};
} // namespace
std::unique_ptr<TileSheet> BoxPage::page(std::u16string title, std::u16string maker, bool manual, bool opens) {
	std::unique_ptr<TileSheet> p(new (std::nothrow) Sheet(manual, opens));
	if (p) { p->title = std::move(title); p->name = std::move(maker); }
	return p;
}
#endif
