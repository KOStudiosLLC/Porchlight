// The menu's questions and messages (romsel_dsimenutheme/arm9/source/pages/pageAsk.cpp) with its real words, on the real way from page to page.
#define WIDE_TILES
#include "tilePages.cpp"
#include "tileAsk.cpp"
#include "pages/pageAsk.cpp"
#include <cstdlib>
#include <deque>
#define STRING(what, def) std::string STR_##what = def;
#include "language.inl"
#undef STRING
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s\n", test, __LINE__, #c); exit(1); } } while (0)
static const char *test = ""; static std::deque<TileEvent> told; static TileTable *up = nullptr; static int iconNow = 0, refreshes = 0; static bool memory = true, full = false;
void *operator new(size_t n, const std::nothrow_t &) noexcept { return full ? nullptr : malloc(n); }
void *operator new(size_t n) { return malloc(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
bool fadeType, controlTopBright; int fade; bool screenFadedIn() { return fade > 2; }
void bgOperations(bool) { ++refreshes; if (held != 1) abort(); if (fadeType) ++fade; }
bool showdialogbox = false, bannerTextShown = true;
int TilePage::line() { return 0; }
bool TilePage::stands() { return true; }
bool TilePage::turning() { return false; }
void TilePage::again(int) {}
bool TileHost::pageOpen(TileTable &t, int icon, int, int) { if (!memory) return false; up = &t; iconNow = icon; return true; }
TileEvent TileHost::pagePass() { if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { up = nullptr; }
void TileHost::sound(TileDid) {}
#include "widths.h"                                    // the thin letters' widths, out of the font's own file
int TileHost::wide(std::u16string_view t, bool) { int w = 0; for (const char16_t c : t) w += c < 128 ? thin[c] : 6; return w; }
static std::string back(const std::u16string &s) { std::string o; for (const char16_t c : s) o += c < 128 ? char(c) : '~'; return o; }
static TileLine tile(TileSheet &p, int i) { TileLine t; p.line(i, t); return t; }
static std::string show(TileSheet *p) {                // "title / second line > tile > tile", and "!" without a way back
	if (!p) return "none";
	std::string s = back(p->title) + " / " + back(p->name);
	for (int i = 0; i < p->lines(); ++i) s += " > " + back(tile(*p, i).word);
	return s + (p->back.empty() ? " !" : "");
}
static void is(const std::string &got, const std::string &want, int line) { if (got != want) { printf("FAILED %s line %d:\n  %s\n  not %s\n", test, line, got.c_str(), want.c_str()); exit(1); } }
#define IS(page, want) is(show((page).get()), want, __LINE__)
static TileEvent did(TileDid d, int line = 0) { TileEvent e; e.did = d; e.line = line; return e; }
static NavFileOps::Refusal why(NavFileOps::Why w, const char *name = "", const char *place = "", const char *other = "") { return NavFileOps::refuse(w, name, place, other); }
int main(int argc, char **) {
	using NavFileOps::Why; using NavFileOps::Recovery; using NavFileOps::State; using NavFileOps::NameProblem;
	const char *const Long = "The Legend of Zelda: Phantom Hourglass and the Very Last Train to the Sea of Trees";
	test = "every row";
	for (int i = 0; i < int(Say::Count); ++i) {
		int of = 0, at = 0; for (int k = 0; k < int(Say::Count); ++k) if (rows[k].say == Say(i)) { ++of; at = k; } CHECK(of == 1); const Row &row = rows[at];
		for (const char *const name : {"Zelda", Long, ""}) {
			auto p = pageSay(Say(i), name, Long); CHECK(p && !p->title.empty());
			if (argc > 1 && name[0] == 'Z') printf("%s\n", show(p.get()).c_str());
			const std::string all = show(p.get()); CHECK(all.find('%') == all.npos);
			for (const std::u16string &s : {p->title, p->name}) if (TileHost::wide(s, true) > Room) { printf("too wide: %s\n", back(s).c_str()); return 1; }
			for (int n = 0; n < p->lines(); ++n) { const TileLine t = tile(*p, n); CHECK(!t.word.empty() && t.say.empty() && t.does == u"OK" && TileHost::wide(t.word, true) <= Tile); }
			const bool ask = row.form == Ask, must = row.form == Must;
			CHECK(!ask || (p->lines() == 2 && tile(*p, 0).word == u"Cancel")); CHECK(ask || p->lines() <= 1); CHECK(p->back.empty() == must);
			for (const std::u16string &s : {p->title, p->name}) CHECK(s.empty() || (s.back() != u'.' || s.substr(s.size() - 3) == u"..."));
		}
	}
	test = "questions";
	IS(pageSay(Say::Delete, "Mario Kart DS"), "Delete Mario Kart DS forever? / Your save will be kept > Cancel > Delete");
	NavFileOps::Refusal f = why(Why::NotEmpty, "Racing"); f.contents.games = 3; IS(pageWhy(f), "Delete Racing? / 3 games will be moved out > Cancel > Delete");
	f.contents.games = 1; f.contents.saves = 1; IS(pageWhy(f), "Delete Racing? / 1 game will be moved out > Cancel > Delete");      // its save is the game's
	f.contents.games = 0; f.contents.saves = 2; IS(pageWhy(f), "Delete Racing? / 2 saves will be moved out > Cancel > Delete");
	f.contents.games = 12; f.contents.saves = 0; f.contents.folders = 3; IS(pageWhy(f), "Delete Racing? / Everything in it will be moved out > Cancel > Delete");      // too wide by a few dots
	f.contents.games = 312; f.contents.hiddenGames = 20; f.contents.folders = 4; f.contents.saves = 220; IS(pageWhy(f), "Delete Racing? / Everything in it will be moved out > Cancel > Delete");
	IS(pageLeave("Zelda", "Rayman DS", {}), "Close Zelda? / Unsaved progress will be lost > Cancel > Start Rayman DS");
	IS(pageLeave("Zelda", "", {LastSave::Never}), "Close game? / You haven't saved yet > Cancel > Close");
	{ auto p = pageLeave(Long, Long, {}); const std::string s = show(p.get()); CHECK(s.find("> Start The Legend of Zelda") != s.npos && s.substr(s.size() - 3) == "..."); }
	IS(pageChoice("a", "b", {"c", "d", "e"}), "a / b > c > d > e");
	test = "the last save"; constexpr time_t D = 86400, now = 20812 * D + 15 * 3600;      // 15:00
	const auto at = [&](time_t gone) { return pageSaved({LastSave::At, now - gone, now}); };
	is(at(0), "Last saved just now", __LINE__); is(at(59), "Last saved just now", __LINE__); is(at(60), "Last saved 1 minute ago", __LINE__); is(at(120), "Last saved 2 minutes ago", __LINE__); is(at(3599), "Last saved 59 minutes ago", __LINE__);
	is(at(3600), "Last saved 1 hour ago", __LINE__); is(at(7200), "Last saved 2 hours ago", __LINE__); is(at(15 * 3600), "Last saved 15 hours ago", __LINE__); is(at(15 * 3600 + 1), "Last saved yesterday", __LINE__); is(at(39 * 3600), "Last saved yesterday", __LINE__);
	{ const time_t t = 1797033600 /* 2026-12-12 */; is(pageSaved({LastSave::At, t, t + 9 * D}), "Last saved Dec 12", __LINE__); is(pageSaved({LastSave::At, t, t - 5 * D}), "Last saved Dec 12", __LINE__); is(pageSaved({LastSave::At, t + 20 * D, t + 40 * D}), "Last saved Jan 1", __LINE__); }
	{ const std::string d = STR_SAVED_DAY, m = STR_SAVED_MONTHS; STR_SAVED_DAY = "%d. %m"; STR_SAVED_MONTHS = "Jan. Feb."; const time_t t = 1797033600; is(pageSaved({LastSave::At, t, t + 9 * D}), "Last saved 12. 12", __LINE__); STR_SAVED_DAY = d; STR_SAVED_MONTHS = m; }
	is(at(-7200), "Last saved " + std::string("Dec 25"), __LINE__); is(pageSaved({LastSave::At, 0, now}), "Unsaved progress will be lost", __LINE__); is(pageSaved({LastSave::Failed}), "Your last save failed", __LINE__);
	test = "why not";
	IS(pageWhy(why(Why::None)), "none"); IS(pageWhy(why(Why::Nothing)), "none");
	IS(pageWhy(why(Why::NameTaken, "Zelda", "Racing")), "That name is taken / There's a Zelda in Racing");
	IS(pageWhy(why(Why::SharedSave, "Zelda", "", "Zelda 2")), "These games share a save / Zelda and Zelda 2 must stay together");
	IS(pageWhy(why(Why::SaveTaken, "Zelda", "Racing", "Zelda")), "Can't move it there / Zelda already has a save");
	IS(pageWhy(why(Why::Busy, "Zelda")), "Close Zelda first / It's paused"); IS(pageWhy(why(Why::Unfinished)), "Restart to finish your last change /  > Restart !");
	{ auto p = pageWhy(why(Why::SharedSave, "Zelda", "", Long)); const std::string s = show(p.get()); CHECK(s.find("Zelda and The L") != s.npos && s.find("... must stay together") != s.npos); }      // the short name stays whole
	{ auto p = pageWhy(why(Why::SharedSave, Long, "", "Zelda")); const std::string s = show(p.get()); CHECK(s.find("... and Zelda must stay together") != s.npos); }
	for (int i = 0; i <= int(Why::BadName); ++i) for (int n = 0; n <= int(NameProblem::NotText); ++n) {
		auto r = why(Why(i), "a", "b", "c"); r.problem = NameProblem(n);
		CHECK((show(pageWhy(r).get()) == "none") == NavFileOps::say(r).empty());                                   // a page wherever today's dialog has a sentence
	}
	test = "after the power went out"; Recovery r; IS(pageNews(r), "none"); r.kind = Recovery::Finished; IS(pageNews(r), "none");
	r.plan.name = "zelda.nds"; r.plan.title = "Zelda"; r.kind = Recovery::Undone; r.plan.op = NavFileOps::Op::Move; IS(pageNews(r), "Your DSi turned off during a move / Zelda is back where it was");
	r.plan.op = NavFileOps::Op::MoveAllOut; r.plan.title.clear(); r.plan.name = "Racing"; IS(pageNews(r), "Your DSi turned off during a move / The games are back in Racing");
	r.kind = Recovery::Stopped; IS(pageNews(r), "Some files couldn't be moved out / They're still in Racing");
	r.kind = Recovery::Unfinished; IS(pageNews(r), "Couldn't finish your last change / Porchlight will try again next time"); r.settleError = NavFileOps::Err::Damaged; IS(pageNews(r), "SD card problem / Check it on a computer");
	r.kind = Recovery::Anomaly; r.where = "sd:/Racing/zelda.nds"; r.anomaly = State::Lost; IS(pageNews(r), "zelda.nds is missing / A computer may get it back"); r.anomaly = State::CrossLinked; IS(pageNews(r, "Zelda"), "Don't delete Zelda / It shows up twice, but it's one file");
	test = "a program that did not open"; IS(pageNoStart(Say::NoManual, 12, false), "Couldn't open the manual / Error 12: a file may be missing > Restart !"); IS(pageNoStart(Say::NoSettings, 3, true), "Couldn't open Settings / Try turning your DSi off and on > Restart !");
	test = "hide or delete"; const auto forever = [] { return pageSay(Say::Delete, "Zelda"); };
	IS(pageRemove("Zelda", "zelda (1).nds\nmore", "Hide", true, forever), "Zelda / zelda (1) > Hide > Delete"); IS(pageRemove("Zelda", "Zelda.nds", "Hide", false), "Zelda /  > Hide"); IS(pageRemove("Zelda", "Zelda v1. Beta", "Hide", false), "Zelda / Zelda v1. Beta > Hide"); IS(pageRemove("Zelda", "", "Show", false), "Zelda /  > Show");
	const auto ends = [&](bool asks, std::deque<TileEvent> keys) { told = std::move(keys); return pageShow(asks ? pageRemove("Zelda", "", "Hide", true, forever) : pageRemove("Zelda", "", "Hide", true)); };
	const auto P = [](int i) { return did(TileDid::Press, i); };
	CHECK(ends(true, {P(0)}) == 2 && ends(false, {P(0)}) == 2 && ends(false, {P(1)}) == 1 && ends(true, {P(1), P(1)}) == 1 && ends(true, {did(TileDid::Back)}) == 0);
	CHECK(ends(true, {P(1), P(0), did(TileDid::Back)}) == 0 && ends(true, {P(1), did(TileDid::Back), P(0)}) == 2);      // "Cancel" and B come back to the two
	test = "waiting for the answer"; const auto ask = [] { return pageSay(Say::Delete, "Zelda"); };
	told = {did(TileDid::Nothing), did(TileDid::Step, 1), did(TileDid::Press, 1)}; refreshes = 0; CHECK(pageShow(ask(), 4) == 1 && refreshes == 2 && iconNow == 4 && !up);
	cardGone = true; told = {did(TileDid::Press, 1)}; CHECK(pageShow(ask(), 4) == 1 && iconNow == -1); cardGone = false;      // a start holds its picture already
	homeHidden = homeChecks = true; refreshes = 0; iconNow = 9; CHECK(pageShow(ask(), 4) == 0 && !up && iconNow == 9 && homeHidden && !reveals && !refreshes); homeChecks = false;      // the launch checks of Home's Switch: asked again over the row
	homeHidden = true; told = {did(TileDid::Press, 1)}; refreshes = 0; CHECK(pageShow(ask(), 4) == 1 && reveals == 1 && !homeHidden && fadeType && controlTopBright && refreshes == 3);   // Home's Switch, unseen: the menu comes first, then the question
	told = {did(TileDid::Press, 0)}; CHECK(pageShow(ask()) == 0 && iconNow == -1 && reveals == 1); told = {did(TileDid::Back)}; CHECK(pageShow(ask()) == 0);
	told = {did(TileDid::Press, 2)}; CHECK(pageShow(pageChoice("a", "", {"b", "c", "d"})) == 3); told = {did(TileDid::Back)}; CHECK(pageShow(pageChoice("a", "", {"b"})) == 0);
	told = {did(TileDid::Back), did(TileDid::Back), did(TileDid::Press, 0)}; refreshes = 0; CHECK(pageShow(pageSay(Say::Restart)) == 1 && refreshes == 2);      // B does nothing where there is no way back
	int deeds = 0; told = {did(TileDid::Press, 1), did(TileDid::Back)}; CHECK(pageShow(pageSay(Say::Delete, "a", {}, [&] { ++deeds; return TileGo::instead(pageSay(Say::Locked)); })) == 0 && deeds == 1);
	memory = false; CHECK(pageShow(ask()) == -1); memory = true; full = true; CHECK(!ask() && pageShow(ask()) == -1 && !pageChoice("a", "", {"b"})); full = false;
	CHECK(TilePages::open(ask()) && pageShow(ask()) == -1 && up); TilePages::drop(); CHECK(pageShow(nullptr) == -1);
	showdialogbox = true; CHECK(pageShow(ask()) == -1); showdialogbox = false; settings.theme = 1; CHECK(pageShow(ask()) == -1); settings.theme = TWLSettings::EThemeDSi;      // today's dialogs ask there
	wrongs = 0; bannerTextShown = true; told = {did(TileDid::Back)}; CHECK(pageShow(ask(), 3, true) == 0 && wrongs == 1 && !held && !bannerTextShown); memory = false; CHECK(pageShow(ask(), 3, true) == -1 && wrongs == 1 && !held);
	printf("ok\n");
}
