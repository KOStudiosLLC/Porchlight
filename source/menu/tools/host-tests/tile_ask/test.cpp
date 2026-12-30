// A question and a message (tileAsk.h) on the real way from page to page (tilePages.cpp), with a screen that only keeps count.
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include "../../../universal/source/tilepage/tileAsk.cpp"
#include <cstdio>
#include <cstdlib>
#include <deque>
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s | %s\n", test, __LINE__, #c, says.c_str()); exit(1); } } while (0)
static const char *test = ""; static std::string says; static std::deque<TileEvent> told; static TileTable *up = nullptr; static int at = 0, iconNow = 0, memory = 99, deeds = 0; static bool full = false;
void *operator new(size_t n, const std::nothrow_t &) noexcept { return full ? nullptr : malloc(n); }       // the page itself is the only thing asked for in this way
void *operator new(size_t n) { return malloc(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
bool TilePage::turning() { return false; }
void TilePage::again(int) { CHECK(up); }
bool TileHost::pageOpen(TileTable &t, int icon, int line, int dir) { CHECK(up || dir); if (!memory) return false; --memory; up = &t; at = line; iconNow = icon; return true; }
TileEvent TileHost::pagePass() { CHECK(up); if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); if (e.did == TileDid::Step) at = e.line; return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { CHECK(up); up = nullptr; }
void TileHost::sound(TileDid d) { says += "-sb.<>B?p"[int(d)]; }
int TileHost::wide(std::u16string_view t, bool thin) { CHECK(thin); return int(t.size()) * 6; }
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }
struct List : TileSheet {                              // the page that asks
	std::unique_ptr<TileSheet> (*what)() = nullptr; int came = 0;
	int lines() override { return 9; }
	void line(int, TileLine &t) override { t.word = u"Delete"; t.does = u"Open"; }
	void comes() override { ++came; }
	TileGo press(int) override { return TileGo::open(what()); }
};
static bool tell(TileDid d, int line = 0) { TileEvent e; e.did = d; e.line = line; told.push_back(e); return TilePages::pass(); }
static List *begin(const char *name, std::unique_ptr<TileSheet> (*what)()) {
	test = name; CHECK(!TilePages::isOpen() && !up); says.clear(); told.clear(); memory = 99; deeds = 0; full = false;
	auto l = std::make_unique<List>(); l->what = what; l->icon = 5; List *const p = l.get(); CHECK(TilePages::open(std::move(l), 7)); return p;
}
static TileLine at_(int i) { TileLine t; up->line(i, t); return t; }
static std::unique_ptr<TileSheet> del() { return tileAsk(u"Delete forever?", u"Your save will be kept", u"Cancel", u"Delete", [] { ++deeds; return TileGo::leave(7); }); }
int main() {
	List *l = begin("a question", del); CHECK(tell(TileDid::Press, 7) && up != l);
	CHECK(up->title == u"Delete forever?" && up->name == u"Your save will be kept" && up->back == u"Back" && up->second && up->lines() == 2 && at == 0 && iconNow == 5);      // the harmless one in the frame; the game's little picture stays
	CHECK(at_(0).word == u"Cancel" && at_(1).word == u"Delete" && at_(0).does == u"OK" && at_(1).does == u"OK" && at_(0).say.empty() && at_(1).say.empty() && !at_(1).pale && !at_(1).turns);
	CHECK(tell(TileDid::Press, 0) && up == l && at == 7 && !deeds && l->came == 2);                       // the harmless tile: back to the same line
	tell(TileDid::Press, 7); CHECK(tell(TileDid::Back) && up == l && at == 7 && !deeds);                  // and so does B
	tell(TileDid::Press, 7); tell(TileDid::Step, 1); CHECK(tell(TileDid::More, 1) && tell(TileDid::Less, 1) && tell(TileDid::Key, 1) && !deeds);      // no other key does it
	CHECK(tell(TileDid::Back) && !deeds); tell(TileDid::Press, 7); tell(TileDid::Step, 1); CHECK(!tell(TileDid::Press, 1) && deeds == 1 && TilePages::out() == 7 && !up);

	l = begin("a deed that stays, one that goes on", [] { return tileAsk(u"a", u"", u"Cancel", u"Reset", [] { return ++deeds == 1 ? TileGo() : TileGo::instead(tileSay(u"Settings reset", u"")); }); });
	tell(TileDid::Press, 7); CHECK(tell(TileDid::Press, 1) && deeds == 1 && up->lines() == 2); CHECK(tell(TileDid::Press, 1) && deeds == 2 && up->title == u"Settings reset" && up->lines() == 0 && iconNow == 5);
	tell(TileDid::Press); CHECK(up->lines() == 0); CHECK(tell(TileDid::Back) && up == l && at == 7); TilePages::drop();

	l = begin("a message with a way out", [] { return tileSay(u"SD card full", u"This needs 12 MB", u"Free up memory", [] { ++deeds; return TileGo::instead(tileSay(u"next", u"")); }); });
	tell(TileDid::Press, 7); CHECK(up->lines() == 1 && at_(0).word == u"Free up memory" && at_(0).does == u"OK" && up->back == u"Back"); CHECK(tell(TileDid::Back) && up == l && !deeds);
	tell(TileDid::Press, 7); CHECK(tell(TileDid::Press, 0) && deeds == 1 && up->title == u"next"); TilePages::drop();
	l = begin("a way out that only goes back", [] { return tileSay(u"a", u"b", u"Try again"); }); tell(TileDid::Press, 7); CHECK(tell(TileDid::Press, 0) && up == l); TilePages::drop();

	l = begin("nothing to go back to", [] { auto p = tileSay(u"SD card removed", u"Put it back in"); p->back.clear(); return p; }); tell(TileDid::Press, 7); TileTable *const say = up;
	CHECK(tell(TileDid::Back) && tell(TileDid::Back) && up == say); TilePages::drop();

	l = begin("no memory for the page", del); full = true; CHECK(tell(TileDid::Press, 7) && up == l && at == 7); full = false;
	memory = 1; tell(TileDid::Press, 7); CHECK(up != l); tell(TileDid::Back); CHECK(!TilePages::isOpen() && TilePages::out() == -1);
	test = "no memory, as the first page"; full = true; CHECK(!TilePages::open(del()) && !up); full = false; memory = 0; CHECK(!TilePages::open(del()) && !up); memory = 9; CHECK(TilePages::open(del()) && up); TilePages::drop();

	test = "a name in the question"; const auto n = [](std::u16string_view s, std::u16string_view name, int most) { return tileNamed(s, name, most); };
	CHECK(n(u"Delete %s?", u"Mario Kart DS", 188) == u"Delete Mario Kart DS?" && n(u"Delete it?", u"x", 1) == u"Delete it?" && n(u"%s", u"", 188).empty());
	const std::u16string z = n(u"Delete %s?", u"The Legend of Zelda: Phantom Hourglass", 188); CHECK(z == u"Delete The Legend of Zelda...?" && int(z.size()) * 6 <= 188);
	CHECK(n(u"Delete %s?", u"The Legend of Zelda", 6 * 15) == u"Delete The...?");                         // no space before the points
	CHECK(n(u"%s", u"ab\xD83D\xDE00" u"cdef", 6 * 6) == u"ab...");                                        // no half letter
	CHECK(n(u"Delete %s?", u"abc", 0) == u"Delete ...?");
	printf("ok\n");
}
