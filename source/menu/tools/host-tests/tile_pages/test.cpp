// Pages that open one out of another, with a page of wide tiles that only keeps count (tile_page_test has the real one).
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s | %s\n", test, __LINE__, #c, says.c_str()); exit(1); } } while (0)
static const char *test = ""; static std::string says; static std::deque<TileEvent> told; static int refuse = 0;
static TileTable *up = nullptr; static int at = 0, iconNow = 0, asked = 0; static bool rest = true, turns = false; static int way = 9;
int TilePage::line() { return at; }
bool TilePage::stands() { return rest; }
bool TilePage::turning() { return turns; }
void TilePage::again(int) { CHECK(up); ++asked; }
bool TileHost::pageOpen(TileTable &t, int icon, int line, int dir) { if (refuse) { --refuse; return false; } if (up) up->lines(); up = &t; at = line; iconNow = icon; way = dir; return true; }      // the page before is still there
TileEvent TileHost::pagePass() { CHECK(up); if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); if (e.did == TileDid::Step) at = e.line; return e; }
static int leaves = 0, left_ = 0;                             // the last page goes back, so many passes long
bool TileHost::pageLeaves() { CHECK(up); if (left_) return --left_ > 0; if (!leaves) return false; left_ = leaves; return true; }
void TileHost::pageClose() { CHECK(up); up = nullptr; }
void TileHost::sound(TileDid d) { says += "-sb.<>B?p"[int(d)] ; }
static int alive = 0;
struct Page : TileSheet {
	int n, state = 0, came = 0, last = -1, changes = 0; TileGo (*does)(Page &, int);
	Page(int lines, TileGo (*d)(Page &, int) = nullptr) : n(lines), does(d) { ++alive; }
	~Page() { --alive; }
	int lines() override { return n; }
	void line(int i, TileLine &t) override { CHECK(i >= 0 && i < n); t.word = u"w"; if (i == 1) { t.turns = true; t.does = u"Change"; } else if (i == 2) { t.pale = true; t.does = u"Open"; } else if (i != 3) t.does = u"Open"; }
	void comes() override { ++came; }
	bool pass() override { return changes && changes--; }
	TileGo press(int i) override { says += "P"; return does ? does(*this, i) : TileGo(); }
	bool turn(int i, int by) override { if (i != 1) return false; state += by; return true; }
	void rests(int i) override { last = i; }
	TileGo key(unsigned k, int i) override { says += "K" + std::to_string(k) + "," + std::to_string(i); return {}; }
};
static void tell(TileDid d, int line = 0, unsigned keys = 0) { TileEvent e; e.did = d; e.line = line; e.keys = keys; told.push_back(e); }
static bool run(int n = 1) { bool r = true; while (n--) r = TilePages::pass(); return r; }
static Page *top() { return static_cast<Page *>(up); }
static void begin(const char *name) { test = name; CHECK(!TilePages::isOpen() && !up && !alive); says.clear(); told.clear(); asked = 0; rest = true; }
static TileGo deeper(Page &, int) { return TileGo::open(std::make_unique<Page>(5, deeper), 4); }
int main() {
	begin("keys"); { auto p = std::make_unique<Page>(5); p->icon = 7; CHECK(TilePages::open(std::move(p), 9)); } CHECK(at == 4 && iconNow == 7 && top()->came == 1);
	run(); CHECK(top()->last == 4); tell(TileDid::Step, 1); rest = false; run(); CHECK(top()->last == 4); rest = true; run(); CHECK(top()->last == 1);
	tell(TileDid::Press, 1); tell(TileDid::Less, 1); tell(TileDid::Less, 1); run(3); CHECK(top()->state == -1 && says == "s>>>" && asked == 3);       // A turns too
	says.clear(); tell(TileDid::Press, 2); tell(TileDid::More, 2); tell(TileDid::Press, 3); tell(TileDid::More, 3); run(4); CHECK(says == "bb");      // pale; nothing to do
	says.clear(); tell(TileDid::Press, 0); tell(TileDid::Key, 0, 1024); tell(TileDid::Bump); run(3); CHECK(says == ".PK1024,0b");
	tell(TileDid::Back); CHECK(!run() && TilePages::out() == 0 && !alive && !up); CHECK(!TilePages::pass());

	begin("two at once"); CHECK(TilePages::open(std::make_unique<Page>(5), 3, std::make_unique<Page>(2), 1)); CHECK(alive == 2 && top()->n == 2 && at == 1); tell(TileDid::Back); CHECK(run() && top()->n == 5 && at == 3 && alive == 1); TilePages::drop();
	refuse = 1; CHECK(!TilePages::open(std::make_unique<Page>(5), 3, std::make_unique<Page>(2), 1) && !alive && !up);
	begin("its own sounds"); TilePages::open(std::make_unique<Page>(5)); top()->quiet = true; tell(TileDid::Press, 0); run(); CHECK(says == "P"); tell(TileDid::Back); CHECK(!run() && says == "P");
	begin("it goes by itself"); struct Goes : Page { int taps = 0; bool go = false; Goes() : Page(5) {} TileGo goes() override { return go ? TileGo::leave(5) : TileGo(); } void tapped() override { ++taps; } };
	{ TilePages::open(std::make_unique<Goes>()); Goes *const g = static_cast<Goes *>(up); run(); TilePages::tap(); CHECK(g->taps == 1); g->go = true; turns = true; CHECK(run()); turns = false; rest = false; CHECK(run()); rest = true; tell(TileDid::Step, 1); CHECK(run()); CHECK(!run() && TilePages::out() == 5); TilePages::tap(); }

	begin("deep"); TilePages::open(std::make_unique<Page>(5, deeper)); top()->icon = 3; Page *const first = top();
	for (int i = 1; i < TilePages::Deep; ++i) { tell(TileDid::Press, i == 1 ? 0 : 4); CHECK(run() && alive == i + 1 && at == 4 && iconNow == 3 && way == 1); }
	Page *const last = top(); tell(TileDid::Press, 4); CHECK(run() && top() == last && alive == TilePages::Deep);                                       // no seventh
	for (int i = 1; i < TilePages::Deep; ++i) { tell(TileDid::Back); CHECK(run() && way == -1); } CHECK(top() == first && at == 0 && first->came == 2 && alive == 1); TilePages::drop(); CHECK(!alive && !up);

	begin("instead"); TilePages::open(std::make_unique<Page>(5, [](Page &, int) { return TileGo::open(std::make_unique<Page>(2, [](Page &, int) { return TileGo::instead(std::make_unique<Page>(1)); })); }));
	tell(TileDid::Step, 4); tell(TileDid::Press, 4); run(2); CHECK(top()->n == 2 && alive == 2); tell(TileDid::Press, 0); run(); CHECK(top()->n == 1 && alive == 2);
	tell(TileDid::Back); run(); CHECK(top()->n == 5 && at == 4 && alive == 1); TilePages::drop();

	begin("leave"); TilePages::open(std::make_unique<Page>(5, [](Page &p, int) { return p.came ? TileGo::leave(12) : TileGo(); })); tell(TileDid::Press, 0); CHECK(!run() && TilePages::out() == 12 && !alive && !up);

	begin("back to the row"); leaves = 2; TilePages::open(std::make_unique<Page>(5)); tell(TileDid::Back); CHECK(run() && up && alive == 1 && TilePages::leaves()); tell(TileDid::Step, 2); CHECK(run() && up && says == "B"); CHECK(!run() && !up && !alive && !TilePages::pass());
	TilePages::open(std::make_unique<Page>(5, [](Page &, int) { return TileGo::leave(12); })); tell(TileDid::Press, 0); CHECK(!run() && !up);          // out of the page to something else: at once
	for (int deep = 0; deep < 2; ++deep) {                     // what is wanted happens in the row: home first, from a page over another one too, and the number only then
		TilePages::open(deep ? std::make_unique<Page>(5, [](Page &, int) { return TileGo::open(std::make_unique<Page>(5, [](Page &, int) { return TileGo::leave(7, true); })); }) : std::make_unique<Page>(5, [](Page &, int) { return TileGo::leave(7, true); }));
		if (deep) { tell(TileDid::Press, 0); CHECK(run() && alive == 2); }
		says.clear(); tell(TileDid::Press, 0); CHECK(run() && up && alive == deep + 1 && TilePages::out() == 0); tell(TileDid::Press, 0); CHECK(run() && up && says == ".P"); CHECK(!run() && !up && !alive && TilePages::out() == 7);
	}
	TilePages::open(std::make_unique<Page>(5)); tell(TileDid::Back); CHECK(run(2) && !run() && TilePages::out() == 0);      // B after that says nothing again
	TilePages::open(std::make_unique<Page>(5)); says.clear(); CHECK(TilePages::home() && TilePages::home() && up && alive == 1); tell(TileDid::Press, 0); CHECK(run() && up && says.empty()); CHECK(!run() && !up && !alive && TilePages::out() == 0 && !TilePages::home());      // nobody has pressed anything: the same way, asked for once or twice
	TilePages::open(std::make_unique<Page>(5, [](Page &, int) { return TileGo::leave(7, true); })); tell(TileDid::Press, 0); run(); TilePages::drop(); left_ = 0; CHECK(!alive && !up && TilePages::out() == 0);
	leaves = 0; TilePages::open(std::make_unique<Page>(5, [](Page &, int) { return TileGo::leave(7, true); })); tell(TileDid::Press, 0); CHECK(!run() && !up && TilePages::out() == 7); leaves = 2;      // no way there: at once
	TilePages::open(std::make_unique<Page>(5)); tell(TileDid::Back); run(); CHECK(up); TilePages::drop(); CHECK(!up && !alive); left_ = leaves = 0; told.clear();
	TilePages::open(std::make_unique<Page>(5)); CHECK(run() && up); TilePages::drop();

	begin("lines come and go"); TilePages::open(std::make_unique<Page>(5, [](Page &p, int) { --p.n; return TileGo(); }), 4); Page *const p = top();
	tell(TileDid::Press, 4); run(); CHECK(top() == p && at == 3 && p->came == 2 && way == 0); p->n = 0; tell(TileDid::Key, 3, 1); run(); CHECK(top() == p && at == 0);
	says.clear(); tell(TileDid::Press, 0); tell(TileDid::More, 0); tell(TileDid::Key, 0, 1); run(4); CHECK(says == "bK1,-1"); tell(TileDid::Back); CHECK(!run());      // a message: nothing to press, B closes it

	begin("no memory"); refuse = 1; CHECK(!TilePages::open(std::make_unique<Page>(5)) && !alive && !up);
	TilePages::open(std::make_unique<Page>(5, deeper), 4); Page *const under = top(); refuse = 1; tell(TileDid::Press, 4); CHECK(run() && top() == under && at == 4 && alive == 1);
	tell(TileDid::Press, 4); CHECK(run() && alive == 2); refuse = 2; tell(TileDid::Back); CHECK(!run() && TilePages::out() == -1 && !alive && !up);
	begin("changed on the way"); TilePages::open(std::make_unique<Page>(5)); run(); asked = 0; turns = true; top()->changes = 1; run(3); CHECK(!asked); turns = false; run(2); CHECK(asked == 1); TilePages::drop();
	begin("no memory, instead"); TilePages::open(std::make_unique<Page>(5, [](Page &, int) { return TileGo::instead(std::make_unique<Page>(1)); }), 4); Page *const old = top(); refuse = 1; tell(TileDid::Press, 4); CHECK(run() && top() == old && at == 4 && alive == 1);
	TilePages::drop(); CHECK(!alive);
	printf("ok\n");
}
