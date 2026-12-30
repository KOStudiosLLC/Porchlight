// The pages of an update with the real TilePages and the real tileSay; the page of wide tiles only keeps count (tile_page_test has the real one).
#define WIDE_TILES
#include "../../../universal/source/tilepage/tilePages.cpp"
#include "../../../universal/source/tilepage/tileAsk.cpp"
#include "../../../universal/source/tilepage/pageUpdate.cpp"
#include <cstdio>
#include <cstdlib>
#include <deque>
static const char *test = "";
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s\n", test, __LINE__, #c); exit(1); } } while (0)
static std::deque<TileEvent> told; static TileTable *up = nullptr; static int at = 0, opened = 0, asked = 0, refuse = 0; static std::string heard;
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
bool TilePage::turning() { return false; }
void TilePage::again(int) { CHECK(up); ++asked; }
bool TileHost::pageOpen(TileTable &t, int icon, int line, int dir) { CHECK((up || dir) && icon == -1); if (refuse) { --refuse; return false; } up = &t; at = line; ++opened; return true; }
TileEvent TileHost::pagePass() { CHECK(up); if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { CHECK(up); up = nullptr; }
void TileHost::sound(TileDid d) { heard += "-sb.<>B?p"[int(d)]; }
int TileHost::wide(std::u16string_view t, bool) { return int(t.size()) * 6; }
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }

static int newsAlive = 0;
struct News : TileSheet { News() { ++newsAlive; title = u"What's new"; } ~News() { --newsAlive; } int lines() override { return 0; } void line(int, TileLine &) override {} };
struct Work : UpdateWork {
	UpdateStep s = UpdateStep::Looking; bool join = true, text = true, writes = true, noPage = false; int mins = 2, chosen = 1, takes = 0, looks = 0; Said why{u"Couldn't check for updates", u"The server isn't responding", true};
	UpdateStep step() override { return s; }
	std::u16string version() override { return s == UpdateStep::Looking || s == UpdateStep::Newest ? u"Porchlight 0.2" : u"Porchlight 0.3"; }
	bool joining() override { return join; }
	int minutes() override { return mins; }
	int choice() override { return chosen; }
	bool hasNews() override { return text; }
	std::unique_ptr<TileSheet> news() override { return noPage ? nullptr : std::unique_ptr<TileSheet>(new News); }
	Said sorry() override { return why; }
	bool choose(int c) override { if (writes) chosen = c; return writes; }
	void take() override { ++takes; s = UpdateStep::Loading; }
	void look() override { ++looks; s = UpdateStep::Looking; }
};
static void tell(TileDid d, int line = 0) { TileEvent e; e.did = d; e.line = line; at = line; told.push_back(e); }
static UpdatePage run(Work &w, int n = 1) { UpdatePage r = UpdatePage::Stands; while (n-- && r == UpdatePage::Stands) r = updatePages(w); return r; }
static TileLine line(int i) { TileLine l; CHECK(up && i < up->lines()); up->line(i, l); return l; }
static void begin(const char *name) { test = name; updatePagesDrop(); CHECK(!up && !newsAlive); told.clear(); heard.clear(); opened = asked = refuse = 0; }

int main() {
	using S = UpdateStep; using P = UpdatePage;
	{ begin("it looks"); Work w; CHECK(run(w) == P::Stands && up->title == u"Updates" && up->name == u"Connecting to Wi-Fi..." && up->back == u"Cancel" && !up->lines());
	run(w, 5); CHECK(!asked); w.join = false; run(w, 5); CHECK(asked == 1 && opened == 1 && up->name == u"Checking for updates..."); tell(TileDid::Press); CHECK(run(w) == P::Stands && heard == "b"); tell(TileDid::Back); CHECK(run(w) == P::Back && !up); }

	{ begin("there is one"); Work w; w.s = S::There; run(w); CHECK(up->title == u"Update available" && up->name == u"Porchlight 0.3" && up->back == u"Later" && up->lines() == 3);
	CHECK(line(0).word == u"Update now" && line(0).value == u"About 2 minutes" && line(0).does == u"Update" && line(1).word == u"What's new" && line(1).does == u"Open");
	CHECK(line(2).word == u"Automatic updates" && line(2).value == u"Ask first" && line(2).turns && !line(2).on && line(2).does == u"Change");
	w.mins = 1; CHECK(line(0).value == u"About 1 minute"); w.mins = 12; CHECK(line(0).value == u"About 12 minutes"); w.mins = 0; CHECK(line(0).value.empty());
	tell(TileDid::More, 2); run(w); CHECK(w.chosen == 2 && line(2).value == u"On" && line(2).on); tell(TileDid::Press, 2); run(w); CHECK(w.chosen == 0 && line(2).value == u"Off"); tell(TileDid::Less, 2); run(w); CHECK(w.chosen == 2);
	w.writes = false; tell(TileDid::More, 2); run(w); CHECK(w.chosen == 2 && line(2).value == u"On"); CHECK(heard == ">>>" && opened == 1);
	tell(TileDid::Press, 1); run(w); CHECK(up->title == u"What's new" && newsAlive == 1); tell(TileDid::Back); CHECK(run(w) == P::Stands && !newsAlive && up->title == u"Update available" && at == 1);
	w.noPage = true; tell(TileDid::Press, 1); CHECK(run(w) == P::Stands && up->title == u"Update available");
	tell(TileDid::Back); CHECK(run(w) == P::Back); }

	{ begin("no text, no choice"); Work w; w.s = S::There; w.text = false; run(w); CHECK(up->lines() == 2 && line(1).turns); tell(TileDid::Press, 1); run(w); CHECK(w.chosen == 2); w.chosen = -1; begin("no text, no choice"); run(w); CHECK(up->lines() == 1 && line(0).word == u"Update now"); }

	{ begin("it downloads: no page"); Work w; w.s = S::There; run(w); tell(TileDid::Press, 0); updatePages(w); CHECK(w.takes == 1); updatePagesDrop(); CHECK(!up); w.s = S::There; CHECK(run(w) == P::Stands && up->title == u"Update available"); }      // stopped: the page before

	{ begin("Wi-Fi goes in the middle"); Work w; w.s = S::There; run(w); updatePagesDrop(); w.why = {u"Couldn't finish the download", u"The server isn't responding", true}; w.s = S::Sorry; run(w);
	CHECK(up->title == u"Couldn't finish the download" && up->name == u"The server isn't responding" && up->lines() == 1 && line(0).word == u"Try again" && up->back == u"Back"); tell(TileDid::Press); run(w, 2); CHECK(w.looks == 1 && up->title == u"Updates"); }

	{ begin("trying again cannot help"); Work w; w.s = S::Sorry; w.why = {u"SD card full", u"Free up 45 MB", false}; run(w); CHECK(up->title == u"SD card full" && !up->lines()); tell(TileDid::Press); CHECK(run(w) == P::Stands); tell(TileDid::Back); CHECK(run(w) == P::Back && !w.looks); }

	{ begin("nothing new"); Work w; w.s = S::Newest; run(w); CHECK(up->title == u"You're up to date" && up->name == u"Porchlight 0.2" && !up->lines()); tell(TileDid::Back); CHECK(run(w) == P::Back); }

	{ begin("a page over it goes with it"); Work w; w.s = S::There; run(w); tell(TileDid::Press, 1); run(w); CHECK(newsAlive == 1); w.s = S::Sorry; run(w); CHECK(!newsAlive && up->title == u"Couldn't check for updates"); }

	{ begin("no memory"); Work w; refuse = 1; CHECK(run(w) == P::NoMemory && !up); CHECK(run(w) == P::Stands && up); w.s = S::There; refuse = 1; CHECK(run(w) == P::NoMemory && !up);
	CHECK(run(w) == P::Stands); refuse = 1; tell(TileDid::Press, 1); CHECK(run(w) == P::Stands && up->title == u"Update available"); tell(TileDid::Press, 1); refuse = 1; CHECK(run(w) == P::Stands && up && !newsAlive && !refuse); }      // the page that stood stays
	updatePagesDrop(); printf("ok\n");
}
