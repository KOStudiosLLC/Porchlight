// The pages of a game's cheats, all of pageCheats.cpp, on the real way from page to page (tilePages.cpp), with a page of tiles that only keeps what it was told
// last: what is not asked for again stays the old words, as on the screen. Orders from stdin, one a line; after each one what is to be seen.
#include "pages/pageCheats.h"
#include "pages/pageWords.h"
#include "tileAsk.h"
#include "cheat.h"
#include "cheatsThatFit.h"
#include "common/cheatRecord.h"
#include <cstdlib>
#include <deque>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#undef fopen
#undef fread
#undef fputc
#undef malloc
#undef free
#define CHECK(c) do { if (!(c)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
static std::string dir; static u32 room = 0x3F00; static long writes = -1; static size_t mostBlock = 0, live = 0, peak = 0, refuse = ~size_t(0); static unsigned long reads = 0, readBytes = 0; static std::map<void *, size_t> blocks; static unsigned opens = 0, cost[3] = {};      // cost: how often the card was opened or read for on(), for opening a page, for going back
u32 cheatRoomHere() { return room; }
std::string LANG = "en";
FILE *cardOpen(const char *path, const char *how) { ++opens; std::string p = path; p = dir + p.substr(p.rfind('/')); return fopen(p.c_str(), how); }
size_t cardRead(void *to, size_t a, size_t b, FILE *f) { const size_t n = fread(to, a, b, f); if (a == 1) { ++reads; readBytes += n; CHECK(ftell(f) >= 0); } return n; }
int cardPut(int c, FILE *f) { if (!writes) return EOF; if (writes > 0) --writes; return fputc(c, f); }
void *pageMalloc(size_t n) { if (n > refuse) return nullptr; void *p = malloc(n); memset(p, 0xA5, n); blocks[p] = n; live += n; peak = std::max(peak, live); if (n != 4096) mostBlock = std::max(mostBlock, n); return p; }
void pageFree(void *p) { if (!p) return; CHECK(blocks.count(p)); live -= blocks[p]; blocks.erase(p); free(p); }
std::u16string pageWords(std::string_view t) { std::u16string o; for (char c : t) o += char16_t(u8(c)); return o; }
static std::string eight(const std::u16string &t) { std::string o; for (char16_t c : t) o += char(c); return o; }
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }
int TileHost::wide(std::u16string_view t, bool) { return 5 * int(t.size()); }

static TileTable *up = nullptr; static int at = 0; static std::vector<TileLine> seen; static std::u16string title; static std::deque<TileEvent> told;
static void ask() { seen.assign(up->lines(), {}); for (int i = 0; i < int(seen.size()); ++i) up->line(i, seen[i]); title = up->title; }
int TilePage::line() { return at; }
bool TilePage::stands() { return true; }
bool TilePage::turning() { return false; }
void TilePage::again(int) { CHECK(up); const auto t = title; ask(); CHECK(t == title); }
bool TileHost::pageOpen(TileTable &t, int, int line, int dir) { CHECK(up || dir); up = &t; at = line; ask(); return true; }
TileEvent TileHost::pagePass() { CHECK(up); if (told.empty()) return {}; const TileEvent e = told.front(); told.pop_front(); return e; }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() { CHECK(up); up = nullptr; }
void TileHost::sound(TileDid) {}
static void go(int line) { if (TilePages::isOpen()) { at = line; TilePages::pass(); TilePages::pass(); } }
static void tell(TileDid d, int line) { go(line); TileEvent e; e.did = d; e.line = line; told.push_back(e); TilePages::pass(); TilePages::pass(); TilePages::pass(); }
static std::string view(size_t from = 0, size_t n = ~size_t(0)) {
	if (!TilePages::isOpen()) return "closed\n";
	CHECK(eight(up->back) == "Back");
	std::string o = "[" + eight(title) + "] " + eight(up->name) + ", " + std::to_string(seen.size()) + "\n";
	for (size_t i = from; i < seen.size() && i - from < n; ++i) {
		const TileLine &l = seen[i]; CHECK(!l.turns && !l.pale && !l.arrow && l.part == 255 && l.on == (l.value == u"On" || (l.value.size() > 3 && eight(l.value).find(" on") != std::string::npos)));
		o += "  " + eight(l.word) + "|" + eight(l.value) + "|" + eight(l.say) + "|" + eight(l.does) + "\n";
	}
	return o;
}
static void show(size_t from = 0, size_t n = ~size_t(0)) { fputs(view(from, n).c_str(), stdout); }
static unsigned long card() { return opens + reads; }
static unsigned mostSteps = 0; static unsigned long mostReads = 0;
static void ahead(const std::string &path) {
	unsigned steps = 0;
	for (bool all = false; !all;) { const auto r = reads, b = readBytes; all = CheatPages::ahead(path); mostReads = std::max(mostReads, reads - r); CHECK(readBytes - b <= 4096 * (reads - r)); CHECK(++steps < 5000); }
	mostSteps = std::max(mostSteps, steps);
}
// Every page of a game, each group opened and left again
static std::string every(const std::string &path) {
	std::string o = std::to_string(CheatPages::on(path)) + "\n"; auto p = CheatPages::page(path, u"G"); if (!p) return o + "no page\n";
	CHECK(TilePages::open(std::move(p))); o += view(); const std::vector<TileLine> first = seen;
	for (size_t i = 0; i < first.size(); ++i) if (first[i].does == u"Open") {
		tell(TileDid::Press, i); o += view(); const std::vector<TileLine> second = seen;
		for (size_t k = 0; k < second.size(); ++k) if (second[k].does == u"Open") { tell(TileDid::Press, k); o += view(); tell(TileDid::Back, 0); }
		tell(TileDid::Back, 0); CHECK(seen.size() == first.size() && at == int(i));
	}
	tell(TileDid::Back, 0); CHECK(!TilePages::isOpen()); return o;
}
#include "start.inc"        // what a start takes: searchCheatData, parseFound and keepCheatsThatFit of the menu
int main(int, char **argv) {
	dir = argv[1]; std::string line, w, game;
	while (std::getline(std::cin, line)) {
		std::istringstream in(line); in >> w; long a = -1;
		if (w == "game") { in >> game; TilePages::drop(); const auto c = card(); const int n = CheatPages::on(dir + "/" + game); cost[0] = card() - c; printf("%d on\n", n); }
		else if (w == "page") { const auto c = card(); auto p = CheatPages::page(dir + "/" + game, u"The Game"); if (!p) printf("no page\n"); else { CHECK(TilePages::open(std::move(p))); cost[1] = card() - c; go(0); show(); } }
		else if (w == "ahead") {           // in steps, as the row calls it; the most that one of them reads
			in >> game; mostSteps = mostReads = 0; ahead(dir + "/" + game); printf("ahead: %u steps, at most %lu reads\n", mostSteps, mostReads);
		}
		else if (w == "ahead1") { in >> game; in >> a; while (a-- > 0) CheatPages::ahead(dir + "/" + game); }
		else if (w == "forget") CheatPages::forget();
		else if (w == "cost") printf("cost: on %u, page %u, back %u\n", cost[0], cost[1], cost[2]);
		else if (w == "play") {            // presses anything anywhere, with a card that fails at times; what is kept is the same as what a fresh look finds
			in >> a; long n; in >> n; std::mt19937 r(a); const std::string path = dir + "/" + game; unsigned done = 0, failed = 0;
			for (; n--;) {
				if (!TilePages::isOpen()) { auto p = CheatPages::page(path, u"G"); CHECK(p && TilePages::open(std::move(p))); }
				if (seen.empty() || r() % 6 == 0) tell(TileDid::Back, at);
				else { writes = r() % 9 == 0 ? long(r() % 3) : -1; room = r() % 7 == 0 ? 300 : 0x3F00; const size_t i = r() % seen.size(); const auto was = seen[i].value; tell(r() % 4 ? TileDid::Press : r() % 2 ? TileDid::Less : TileDid::More, i); writes = -1;
					for (const TileLine &l : seen) if (l.say == u"Couldn't save this change") { ++failed; break; } if (i < seen.size() && seen[i].value != was) ++done; }
				if (r() % 5 == 0) { TilePages::drop(); const std::string had = every(path); CheatPages::forget(); const std::string is = every(path); if (had != is) { printf("KEPT\n%sIS\n%s", had.c_str(), is.c_str()); exit(1); } }
			}
			TilePages::drop(); CheatPages::forget(); printf("played: %s switched, %s failed\n", done > 20 ? "many" : "few", failed ? "some" : "none");
		}
		else if (w == "show") show();
		else if (w == "at") { in >> a; go(a); show(a, 1); }
		else if (w == "press") { in >> a; tell(TileDid::Press, a); show(); }
		else if (w == "left" || w == "right") { in >> a; tell(w == "left" ? TileDid::Less : TileDid::More, a); show(); }
		else if (w == "back") { const auto c = card(); tell(TileDid::Back, at); cost[2] = card() - c; show(); }
		else if (w == "room") in >> room;
		else if (w == "writes") in >> writes;
		else if (w == "refuse") in >> refuse;
		else if (w == "start") start(dir + "/" + game);
		else if (w == "memory") { in >> a; printf("largest %zu, at once %zu, reads %lu, bytes %lu, steps %u, in one %lu\n", mostBlock, peak, reads, readBytes, mostSteps, mostReads); mostBlock = peak = 0; reads = readBytes = 0; }
		else if (w == "every") {           // every page of a game, each group opened and left again
			in >> game; ahead(dir + "/" + game); const auto c = card(); const int n = CheatPages::on(dir + "/" + game); CHECK(card() == c); printf("== %s %d\n", game.c_str(), n); if (n < 0) { CheatPages::forget(); continue; }
			auto p = CheatPages::page(dir + "/" + game, u"G"); CHECK(p && TilePages::open(std::move(p))); show();
			for (size_t i = 0; i < seen.size(); ++i) if (seen[i].does == u"Open") { const size_t before = seen.size(); tell(TileDid::Press, i); show(); tell(TileDid::Back, 0); CHECK(seen.size() == before && at == int(i)); }
			tell(TileDid::Back, 0); CheatPages::forget(); CHECK(!TilePages::isOpen() && !live && blocks.empty());
		}
		fflush(stdout);
	}
	TilePages::drop(); CheatPages::forget(); CHECK(!live && blocks.empty());
}
