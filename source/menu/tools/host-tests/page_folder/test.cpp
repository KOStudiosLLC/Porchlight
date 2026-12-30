// A folder's page: which lines are there, what they say and what each one answers; the folder goes only after a question. A menu that only keeps count.
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include "../../../universal/source/tilepage/tileAsk.cpp"
#include <string>
#define STRING(what, def) std::string STR_##what = def;
#include "../../../romsel_dsimenutheme/arm9/source/language.inl"
#undef STRING
#include "../../../romsel_dsimenutheme/arm9/source/pages/pageFolder.cpp"
#include <cstdlib>
#include <deque>
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s | %s\n", test, __LINE__, #c, page().c_str()); exit(1); } } while (0)
static const char *test = ""; static std::string page();
static FolderSays folder; static bool keyboard = false; static int asked = 0;
std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
static std::string plain(const std::u16string &t) { return std::string(t.begin(), t.end()); }
struct Other final : TileSheet { Other() { title = u"keyboard"; } int lines() override { return 0; } void line(int, TileLine &) override { abort(); } };
void FolderPage::says(FolderSays &to) { ++asked; to = folder; }
std::unique_ptr<TileSheet> FolderPage::question() { return tileAsk(u"Question", folder.holds, u"Cancel", u"Delete", [] { return TileGo::leave(FolderPage::Remove); }); }
std::unique_ptr<TileSheet> FolderPage::rename() { if (keyboard) return std::make_unique<Other>(); return nullptr; }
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
int TileHost::wide(std::u16string_view t, bool) { return 6 * int(t.size()); }
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }
static std::string page() {                                        // as it would be read: title/second line | word[A] ...
	if (!up) return "-";
	std::string o = plain(up->title) + "/" + plain(up->name);
	for (int i = 0; i < up->lines(); ++i) { TileLine l; up->line(i, l); o += " | " + plain(l.word) + "[" + plain(l.does) + "]"; }
	return o;
}
static bool key(TileDid d, int line = 0) { TileEvent e; e.did = d; e.line = line; at = line; told.push_back(e); return TilePages::pass(); }
static void begin(const char *n) { test = n; if (TilePages::isOpen()) TilePages::drop(); folder = FolderSays(); folder.name = u"Racing"; folder.holds = u"3 games"; folder.rename = folder.hide = folder.remove = true; keyboard = false; asked = 0; }
static void open() { if (!TilePages::open(folderPage())) { printf("FAILED %s: it does not open\n", test); exit(1); } }
int main() {
	begin("with games"); open(); CHECK(page() == "Racing/3 games | Open[Open] | Rename[Rename] | Hide[Hide] | Delete[Delete]");
	CHECK(!key(TileDid::Press, 0) && TilePages::out() == FolderPage::Open);
	begin("hidden"); folder.hidden = true; open(); CHECK(page().find("| Show[Show] |") != std::string::npos); CHECK(!key(TileDid::Press, 2) && TilePages::out() == FolderPage::Hide);
	begin("empty"); folder.holds.clear(); open(); CHECK(page() == "Racing/ | Open[Open] | Rename[Rename] | Hide[Hide] | Delete[Delete]");
	begin("deleting is off"); folder.hide = folder.remove = false; open(); CHECK(page() == "Racing/3 games | Open[Open] | Rename[Rename]");
	begin("nothing can be changed"); folder.rename = folder.hide = folder.remove = false; open(); CHECK(page() == "Racing/3 games | Open[Open]");

	begin("it goes only after the question"); open(); CHECK(key(TileDid::Press, 3) && page() == "Question/3 games | Cancel[OK] | Delete[OK]" && at == 0);
	CHECK(key(TileDid::Press, 0) && page().compare(0, 15, "Racing/3 games ") == 0 && at == 3);      // Cancel: back on its line
	CHECK(key(TileDid::Press, 3) && key(TileDid::Back) && at == 3);
	CHECK(key(TileDid::Press, 3) && !key(TileDid::Press, 1) && TilePages::out() == FolderPage::Remove);

	begin("no keyboard"); open(); CHECK(!key(TileDid::Press, 1) && TilePages::out() == FolderPage::Rename);
	begin("the keyboard over it"); keyboard = true; open(); CHECK(key(TileDid::Press, 1) && page() == "keyboard/" && asked == 1); folder.name = u"Karts"; CHECK(key(TileDid::Back) && page().compare(0, 6, "Karts/") == 0 && at == 1 && asked == 2);
	begin("B"); open(); CHECK(!key(TileDid::Back) && TilePages::out() == 0);
	printf("ok\n");
}
