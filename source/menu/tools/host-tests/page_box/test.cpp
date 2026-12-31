// The game's box behind its page's line (pageBox.cpp), with a box that is only a few numbers: what the keys say is what they do, in every state, and a key that came before the box could is kept.
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include <string>
#define STRING(what, def) std::string STR_##what = def;
#include "../../../romsel_dsimenutheme/arm9/source/language.inl"
#undef STRING
#include "../../../romsel_dsimenutheme/arm9/source/pages/pageBox.cpp"
#include <cstdlib>
static bool rowWaits; void navFooterRowWaits(bool waits) { rowWaits = waits; }      // (graphics/navFooter.cpp: Home's row stays away until the booklet lies there)
#include <deque>
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s | %s | strip %d\n", test, __LINE__, #c, page().c_str(), named); exit(1); } } while (0)
static const char *test = ""; static int named = 0; static std::string page();
std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
static std::string plain(const std::u16string &t) { return std::string(t.begin(), t.end()); }
struct Other final : TileSheet { int lines() override { return 0; } void line(int, TileLine &) override { abort(); } };
static BoxPage::Is box; static int spins = 0, backs = 0, held = 0; static bool room = true;
BoxPage::Is BoxPage::is() { return box; }
bool BoxPage::take() {                                             // as gameCaseTake(): opens, takes out, reads; not while something moves
	if (box.busy || !box.stands) return false;
	if (box.view == Shut) { box.view = Open; return false; }
	if (box.view == Open) { if (box.chosen >= 0 && (box.taken >> box.chosen & 1)) box.view = Hand; return false; }
	return box.chosen == 0 && box.reads;
}
void BoxPage::back() { ++backs; if (box.view == Hand) box.view = Open; else if (box.view == Open) box.view = Shut; }
void BoxPage::choose(int t) { if (box.taken >> t & 1) box.chosen = t; }
void BoxPage::hands() { ++held; }
void BoxPage::spin() { ++spins; }
void BoxPage::strip(Strip s) { named = s; }
std::unique_ptr<TileSheet> BoxPage::cover() { if (room) return std::make_unique<Other>(); return nullptr; }
static TileTable *up = nullptr; static int at = 0; static std::deque<TileEvent> told; static bool turns = false; static std::string heard;
int TilePage::line() { return at; }
bool TilePage::stands() { return !turns; }
bool TilePage::turning() { return turns; }
void TilePage::again(int) {}
void TilePage::go(int line) { at = line; }
bool TileHost::pageOpen(TileTable &t, int, int line, int) { up = &t; at = line; return true; }
TileEvent TileHost::pagePass() { if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { up = nullptr; }
void TileHost::sound(TileDid d) { heard += "-sb.<>B?p"[int(d)]; }
static std::string page() {
	if (!up) return "-";
	std::string o; for (int i = 0; i < up->lines(); ++i) { TileLine l; up->line(i, l); o += (i ? " | " : "") + std::string(i == at ? ">" : "") + plain(l.word) + "[" + plain(l.does) + "]"; }
	return o + " B:" + plain(up->back);
}
static bool key(TileDid d, unsigned keys = 0) { TileEvent e; e.did = d; e.line = at; e.keys = keys; told.push_back(e); return TilePages::pass(); }
static bool rests(int n = 3) { bool r = true; while (n-- && r) r = TilePages::pass(); return r; }
struct Under final : TileSheet { int lines() override { return 4; } void line(int, TileLine &t) override { t.word = u"game's page"; } };
static void begin(const char *n, bool manual = true, bool opens = false) {
	test = n; if (TilePages::isOpen()) TilePages::drop(); told.clear(); heard.clear(); turns = false; room = true; spins = backs = held = 0; named = 0;
	box = {}; box.stands = true; box.loading = false; box.manual = manual; box.reads = manual; box.taken = manual ? 3 : 2; box.chosen = 1;
	if (!TilePages::open(std::make_unique<Under>(), 3, BoxPage::page(u"Mario Kart DS", u"Nintendo", manual, opens), manual)) { printf("FAILED %s: it does not open\n", n); exit(1); }
}
using namespace BoxPage;
int main() {
	begin("the way there and back", false, true); CHECK(rests() && box.view == Open && page() == ">Game card[Take out] B:Back" && named == None);
	key(TileDid::Press); CHECK(box.view == Hand && rests() && page() == ">Game card[Play] B:Put back" && named == Hands);
	key(TileDid::Back); CHECK(box.view == Open && rests() && page() == ">Game card[Take out] B:Back" && named == None);
	key(TileDid::Back); CHECK(box.view == Shut && rests() && page() == ">Game card[Open] B:Back" && named == Hands && heard.empty());      // the box is heard as itself
	key(TileDid::Back); CHECK(page().find("game's page") != std::string::npos && at == 3 && heard == "B" && named == None);

	begin("the lid waits for the box", false, true); box.stands = false; rests(); CHECK(box.view == Shut && named == None); turns = true; box.stands = true; rests(); CHECK(box.view == Open);      // the page still comes
	begin("called off before it stood", false, true); box.stands = false; rests(); key(TileDid::Back); box.stands = true; rests(); CHECK(box.view == Shut && at == 3);

	begin("the start"); box.view = Hand; box.resume = true; rests(); CHECK(page() == "Manual[Take out] | >Game card[Resume] B:Put back"); CHECK(!key(TileDid::Press) && TilePages::out() == Start && named == None);
	begin("the manual"); box.view = Hand; box.chosen = 0; at = 0; rests(); CHECK(page() == ">Manual[Read] | Game card[Take out] B:Put back"); CHECK(!rowWaits && !key(TileDid::Press) && TilePages::out() == Read && rowWaits);
	begin("a manual that is still on its way into the hand"); box.view = Hand; box.chosen = 0; at = 0; box.busy = true; CHECK(key(TileDid::Press) && rests()); box.busy = false; CHECK(!rests() && TilePages::out() == Read);
	begin("a manual without pages"); box.view = Hand; box.chosen = 0; at = 0; box.reads = false; rests(); CHECK(page() == ">Manual[] | Game card[Take out] B:Put back");

	begin("the list says what is chosen"); box.view = Open; rests(); CHECK(box.chosen == 1); at = 0; rests(); CHECK(box.chosen == 0 && box.view == Open);
	key(TileDid::Press); CHECK(box.view == Hand); at = 1; rests(4); CHECK(box.view == Open && box.chosen == 1);      // the booklet goes back first
	at = 0; key(TileDid::Press); rests(); CHECK(box.view == Hand && box.chosen == 0);                                // A at once after the step
	begin("side by side"); box.view = Open; rests(); key(TileDid::Less); CHECK(at == 0); key(TileDid::Less); CHECK(at == 0); key(TileDid::More); CHECK(at == 1);
	begin("what lies in it is not read yet"); box.view = Open; box.loading = true; box.taken = 0; box.chosen = -1; rests(); CHECK(page() == "Manual[] | >Game card[] B:Back"); box.loading = false; box.manual = false; box.taken = 2; box.chosen = 1; CHECK(rests() && up->lines() == 1);

	begin("the large cover", false); box.cover = true; rests(); CHECK(named == HandsCover); TilePages::tap(); CHECK(rests(1) && up->lines() == 0 && named == None); key(TileDid::Back); CHECK(up->lines() == 1); rests(); CHECK(named == HandsCover);
	begin("it waits for the lid", false); box.cover = true; rests(); box.busy = true; TilePages::tap(); rests(); CHECK(up->lines() == 1); box.busy = false; rests(1); CHECK(up->lines() == 0);
	begin("not out of the open box", false); box.cover = true; box.view = Open; rests(); TilePages::tap(); rests(); key(TileDid::Back); rests(); CHECK(box.view == Shut && up->lines() == 1);
	begin("no room for it", false); box.cover = true; room = false; TilePages::tap(); rests(); CHECK(up->lines() == 1); room = true; rests(); CHECK(up->lines() == 1);

	begin("the hands", false); rests(); CHECK(held == 3); key(TileDid::Key, KEY_X); CHECK(spins == 1); box.view = Open; key(TileDid::Key, KEY_X); CHECK(spins == 1);
	TilePages::drop(); printf("ok\n");
}
