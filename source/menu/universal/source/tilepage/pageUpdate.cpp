// The pages of an update (pageUpdate.h). Words: "new interface L", UPDATES.md and TILES.md part 5.
#ifdef WIDE_TILES
#include "pageUpdate.h"
#include "tileAsk.h"
#include <new>
namespace {
struct Page : TileSheet {
	UpdateWork &work;
	Page(UpdateWork &w, const char16_t *head, const char16_t *b) : work(w) { title = head; back = b; icon = -1; name = w.version(); }
};
struct Looking final : Page {                          // a message: title box and bar
	explicit Looking(UpdateWork &w) : Page(w, u"Updates", u"Cancel") { words(); }
	void words() { name = work.joining() ? u"Connecting to Wi-Fi..." : u"Checking for updates..."; }
	int lines() override { return 0; }
	void line(int, TileLine &) override {}
	bool pass() override { const std::u16string was = name; words(); return name != was; }
};
struct There final : Page {
	enum Line : u8 { Now, News, ByItself }; Line all[3]; int count = 0;
	explicit There(UpdateWork &w) : Page(w, u"Update available", u"Later") {}
	void comes() override { count = 0; all[count++] = Now; if (work.hasNews()) all[count++] = News; if (work.choice() >= 0) all[count++] = ByItself; }
	int lines() override { return count; }
	void line(int i, TileLine &to) override {
		switch (all[i]) {
		case Now: to.word = u"Update now"; to.does = u"Update";
			if (const int m = work.minutes(); m > 0) { to.value = m == 1 ? u"About 1 minute" : u"About "; if (m > 1) { for (const char c : std::to_string(m)) to.value += char16_t(c); to.value += u" minutes"; } }
			break;
		case News: to.word = u"What's new"; to.does = u"Open"; break;
		case ByItself: { static constexpr const char16_t *said[] = {u"Off", u"Ask first", u"On"}; const int c = work.choice();
			to.word = u"Automatic updates"; to.does = u"Change"; to.turns = true; if (c >= 0 && c < 3) to.value = said[c]; to.on = c == 2; break; }
		}
	}
	TileGo press(int i) override {
		if (all[i] == Now) { work.take(); return {}; }
		return all[i] == News ? TileGo::open(work.news()) : TileGo();
	}
	bool turn(int i, int by) override { return all[i] == ByItself && work.choose(((work.choice() + by) % 3 + 3) % 3); }
};
struct Asks final : TileSheet {                       // the games that wait end with it. Cancel first, as on every page that asks (tileAsk.h)
	UpdateWork &work;
	explicit Asks(UpdateWork &w) : work(w) {
		const int n = w.games(); title = u"Close game?"; if (n > 1) { title = u"Close "; for (const char c : std::to_string(n)) title += char16_t(c); title += u" games?"; }
		name = u"Unsaved progress will be lost"; back = TileHost::wordBack();
	}
	int lines() override { return 2; }
	void line(int i, TileLine &to) override { to.word = i ? u"Update" : u"Cancel"; to.does = TileHost::wordOk(); }
	TileGo press(int i) override { work.sure(i); return {}; }
	TileGo closes() override { work.sure(false); return {}; }
};
std::unique_ptr<TileSheet> pageOf(UpdateWork &w, UpdateStep s) {
	switch (s) {
	case UpdateStep::Looking: return std::unique_ptr<TileSheet>(new (std::nothrow) Looking(w));
	case UpdateStep::There: return std::unique_ptr<TileSheet>(new (std::nothrow) There(w));
	case UpdateStep::Asks: return std::unique_ptr<TileSheet>(new (std::nothrow) Asks(w));
	case UpdateStep::Newest: return tileSay(u"You're up to date", w.version());
	default: break;
	}
	UpdateWork::Said said = w.sorry();
	if (!said.again) return tileSay(std::move(said.what), std::move(said.why));
	return tileSay(std::move(said.what), std::move(said.why), u"Try again", [&w] { w.look(); return TileGo(); });
}
UpdateStep shown;
} // namespace

UpdatePage updatePages(UpdateWork &w) {
	const UpdateStep s = w.step();
	if (!TilePages::isOpen()) { shown = s; return TilePages::open(pageOf(w, s)) ? UpdatePage::Stands : UpdatePage::NoMemory; }
	if (s != shown && !TilePage::turning()) {              // what lies over the page goes with it.
		if (!TilePages::change(pageOf(w, s), 0, s > shown || s == UpdateStep::Asks ? 1 : -1)) { TilePages::drop(); return UpdatePage::NoMemory; }
		shown = s; return UpdatePage::Stands;
	}
	return TilePages::pass() ? UpdatePage::Stands : TilePages::out() < 0 ? UpdatePage::NoMemory : UpdatePage::Back;
}
void updatePagesDrop() { TilePages::drop(); }
#endif
