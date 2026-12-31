// One game's page: which lines are there, what they say, and that a save's number is written once and never half. A menu and a card that only keep count.
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include <string>
#define STRING(what, def) std::string STR_##what = def;
#include "../../../romsel_dsimenutheme/arm9/source/language.inl"
#undef STRING
#include "../../../romsel_dsimenutheme/arm9/source/pages/pageGame.cpp"
#include <cstdlib>
static bool rowWaits; void navFooterRowWaits(bool waits) { rowWaits = waits; }      // (graphics/navFooter.cpp: Home's row stays away until the booklet lies there)
#include <deque>
#include <set>
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s | %s\n", test, __LINE__, #c, page().c_str()); exit(1); } } while (0)
static const char *test = ""; static std::string page();
static GameSays game; static std::set<int> saves; static int onCard = 0, writes = 0, asks = 0, reads = 0, cheatReads = 0; static bool full = false, message = true; static int has = 0;
std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
static std::string plain(const std::u16string &t) { return std::string(t.begin(), t.end()); }
struct Other final : TileSheet { Other(const char16_t *t) { title = t; } int lines() override { return 0; } void line(int, TileLine &) override { abort(); } };
int GamePage::cheats() { ++cheatReads; return game.cheats; }
void GamePage::says(GameSays &to) { ++reads; to = game; if (to.slot >= 0) to.slot = onCard; }
bool GamePage::saved(int n) { ++asks; return saves.count(n); }
bool GamePage::keep(int n) { ++writes; if (full) return false; onCard = n; return true; }
std::unique_ptr<TileSheet> GamePage::deeper(Left l) { if (has >> l & 1) return std::make_unique<Other>(u"deeper"); return nullptr; }
std::unique_ptr<TileSheet> GamePage::refused() { if (message) return std::make_unique<Other>(u"refused"); return nullptr; }
static TileTable *up = nullptr; static int at = 0; static std::deque<TileEvent> told;
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
bool TilePage::turning() { return false; }
void TilePage::again(int) {}
bool TileHost::pageOpen(TileTable &t, int, int line, int dir) { CHECK(up || dir); up = &t; at = line; return true; }
TileEvent TileHost::pagePass() { if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { up = nullptr; }
void TileHost::sound(TileDid) {}
static std::string page() {                                        // as it would be read: title/second line | word=value(say)[A] ...
	if (!up) return "-";
	std::string o = plain(up->title) + "/" + plain(up->name) + (up->counted ? "#" : "");
	for (int i = 0; i < up->lines(); ++i) { TileLine l; up->line(i, l); o += " | " + plain(l.word); if (!l.value.empty()) o += "=" + plain(l.value) + (l.on ? "*" : "") + (l.turns ? "~" : ""); if (!l.say.empty()) o += "(" + plain(l.say) + ")"; o += "[" + plain(l.does) + "]"; }
	return o;
}
static bool key(TileDid d, int line = 0) { TileEvent e; e.did = d; e.line = line; at = line; told.push_back(e); return TilePages::pass(); }
static void begin(const char *n) { test = n; if (TilePages::isOpen()) TilePages::drop(); game = GameSays(); game.title = u"Mario Kart DS"; game.maker = u"Nintendo"; saves = {0}; onCard = writes = asks = has = reads = cheatReads = 0; full = false; message = true; CHECK(true); }
static void open() { if (!TilePages::open(gamePage())) { printf("FAILED %s: it does not open\n", test); exit(1); } }
int main() {
	begin("everything"); game.slot = 0; game.cheats = 2; game.manual = game.box = game.about = game.options = true; open();
	CHECK(page() == "Mario Kart DS/Nintendo | Play[Play] | Save slot=1~[Change] | Cheats=2 on*[Open] | Box[Open] | About[Open] | Options[Open]");
	begin("Play alone"); open(); CHECK(page() == "Mario Kart DS/Nintendo | Play[Play]"); CHECK(!key(TileDid::Press) && TilePages::out() == GamePage::Play && !writes);
	begin("no manual, no cheat on, paused"); game.slot = 0; game.cheats = 0; game.options = game.paused = true; open(); CHECK(page() == "Mario Kart DS/Nintendo | Resume[Resume] | Save slot=1~[Change] | Cheats[Open] | Options[Open]");

	begin("the save's number"); game.slot = 0; game.options = true; saves = {0, 3}; onCard = 3; open(); CHECK(page().find("Save slot=4~[") != std::string::npos && asks == 1);
	key(TileDid::More, 1); CHECK(page().find("Save slot=5~(Empty)") != std::string::npos && !writes); key(TileDid::Press, 1); CHECK(page().find("=6~(Empty)") != std::string::npos);
	for (int i = 0; i < 5; ++i) key(TileDid::More, 1);
	CHECK(page().find("=1~[") != std::string::npos); key(TileDid::Less, 1); CHECK(page().find("=10~(Empty)") != std::string::npos);
	CHECK(!key(TileDid::Press, 0) && TilePages::out() == GamePage::Play && writes == 1 && onCard == 9 && asks == 8);      // each number asked once, written once, before the start
	begin("there and back"); game.slot = 0; open(); key(TileDid::More, 1); key(TileDid::Less, 1); CHECK(!key(TileDid::Back) && !writes && TilePages::out() == 0);
	begin("B keeps it"); game.slot = 0; open(); key(TileDid::More, 1); CHECK(!key(TileDid::Back) && writes == 1 && onCard == 1);

	begin("the card takes nothing"); game.slot = 0; full = true; open(); key(TileDid::More, 1); CHECK(key(TileDid::Press, 0) && page() == "refused/#" && onCard == 0);      // no start with another save than the page says
	CHECK(key(TileDid::Back) && page().find("Save slot=1~[") != std::string::npos); CHECK(!key(TileDid::Press, 0) && TilePages::out() == GamePage::Play);
	begin("nor on the way out"); game.slot = 0; full = true; open(); key(TileDid::More, 1); CHECK(key(TileDid::Back) && page() == "refused/#"); key(TileDid::Back); CHECK(!key(TileDid::Back) && onCard == 0);
	begin("no memory for the message"); game.slot = 0; full = true; message = false; open(); key(TileDid::More, 1); CHECK(key(TileDid::Press, 0) && page().find("Save slot=1~[") != std::string::npos);

	begin("a manual where no box can come"); game.manual = true; open(); CHECK(page() == "Mario Kart DS/Nintendo | Play[Play] | Manual[Open]");
	begin("deeper"); game.cheats = 1; game.manual = game.options = true; has = 1 << GamePage::Cheats; open(); CHECK(key(TileDid::Press, 1) && page() == "deeper/#"); game.cheats = 0; CHECK(key(TileDid::Back) && at == 1 && page().find("Cheats[Open]") != std::string::npos);
	CHECK(!rowWaits && !key(TileDid::Press, 2) && TilePages::out() == GamePage::Manual && TilePages::outLine() == 2 && rowWaits); open(); CHECK(!key(TileDid::Press, 3) && TilePages::out() == GamePage::Options);
	begin("the box, and back"); game.box = true; has = 1 << GamePage::Box; open(); CHECK(page() == "Mario Kart DS/Nintendo | Play[Play] | Box[Open]" && key(TileDid::Press, 1) && page() == "deeper/#" && key(TileDid::Back) && at == 1 && reads == 1);
	has = 0; CHECK(!key(TileDid::Press, 1) && TilePages::out() == GamePage::Box);
	begin("back asks the card for nothing it knows"); game.slot = 0; game.cheats = 1; game.options = true; has = 1 << GamePage::Cheats | 1 << GamePage::Options; open(); CHECK(reads == 1 && asks == 1);
	CHECK(key(TileDid::Press, 3) && page() == "deeper/#" && key(TileDid::Back) && reads == 1 && !cheatReads && asks == 1);      // from the options: nothing
	game.cheats = 3; CHECK(key(TileDid::Press, 2) && key(TileDid::Back) && reads == 1 && cheatReads == 1 && asks == 1 && page().find("Cheats=3 on*[Open]") != std::string::npos);      // from the cheats: how many are on
	key(TileDid::More, 1); CHECK(key(TileDid::Press, 3) && writes == 1 && key(TileDid::Back) && page().find("Save slot=2~(Empty)") != std::string::npos && reads == 1);      // the new number stays
	begin("a number nobody has"); game.slot = 0; onCard = 44; open(); CHECK(page().find("Save slot=1~") != std::string::npos);
	TilePages::drop(); printf("ok\n");
}
