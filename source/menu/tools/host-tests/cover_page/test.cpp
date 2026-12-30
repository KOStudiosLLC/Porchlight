// The large cover's page (pages/coverPage.cpp) on a desk: sprite memory, the turn, the theme and the case are made up here, the page itself is the menu's.
// Its picture must at every blank be the whole cover or blank paper, and the one ring that belongs to the picture above; its room is given back once.
#define WIDE_TILES
#include "source/pages/coverPage.cpp"
#include <cstdio>
#include <map>
#include <cstdlib>
#include <memory>
#include <random>
#include <set>
#include <vector>
static const char *test = "";
#define CHECK(c) do { if (!(c)) { printf("FAILED %s line %d: %s\n", test, __LINE__, #c); exit(1); } } while (0)
std::string STR_BACK = "Back";
std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
// ---- sprite memory
alignas(4) static u8 memory[1024 * 128]; static int takenAt = -1, taken = 0, nextAt = 129; static bool noRoom = false; static size_t few = 99; static std::map<int, int> rooms;      // in holes of 97 units, no two of them beside each other. few: so many, then none
u32 *d2RoomAt(int unit) { return reinterpret_cast<u32 *>(memory + unit * 128); }
int d2RoomTake(int units, int *) {
	if (noRoom || units > 97 || rooms.size() >= few) return -1;
	if (rooms.empty()) { takenAt = nextAt; ++taken; nextAt = nextAt == 129 ? 200 : 129; memset(memory, 0x55, sizeof memory); }
	int at = takenAt; while (rooms.count(at)) at += 97;
	CHECK(at + units <= 1024); rooms[at] = units; return at;
}
void d2RoomBack(int at, int units) { CHECK(rooms.count(at) && units == rooms[at]); rooms.erase(at); if (rooms.empty()) takenAt = -1; }
struct Drawn { int x, y, unit; }; static std::vector<Drawn> drawn;
void d2OwnPicture(int x, int y, int unit) { const auto r = rooms.upper_bound(unit); CHECK(!(unit & 1) && r != rooms.begin() && unit + 64 <= std::prev(r)->first + std::prev(r)->second); drawn.push_back({x, y, unit}); }
alignas(4) static u16 base[256 * 192]; static bool lent = false;
u16 *d2BaseRowsAt() { return lent ? nullptr : base; }
void (*volatile tilePageAlso)() = nullptr;
u16 *colorTable = nullptr;
// ---- the turn
static bool on = false; static int dir = 0, shift = 0;
int TilePage::beside(bool goes) { return !on ? goes ? Away : 0 : goes ? -shift : dir ? dir * 304 - shift : 304; }
bool TilePage::turning() { return on; }
static int passes = 0; bool TilePages::pass() { ++passes; return true; }
static TileKept look; const TileKept *themeLook() { return &look; }
static u16 face[2][128 * 128];
static int hasFile[2], opened = 0;                                  // so many dots of that side are in the case's file
const uint16_t *gameCaseFace(const char *, bool) { CHECK(!"asked of a game whose file is on the card"); return nullptr; }
FILE *gameCaseFaceFile(const char *key, bool b) { ++opened; if (strcmp(key, "GAME") || !hasFile[b]) return nullptr; FILE *f = tmpfile(); CHECK(f); fwrite(face[b], 2, hasFile[b], f); rewind(f); return f; }

static u16 screen(int x, int y) {                                  // what is seen of it there; 0: nothing
	for (const Drawn &d : drawn) if (x >= d.x && x < d.x + 64 && y >= d.y && y < d.y + 64) return reinterpret_cast<u16 *>(memory + d.unit * 128)[(y - d.y) * 64 + x - d.x];
	return 0;
}
static bool blank(CoverPage &p) { TileScene s; const bool c = p.scene(s); drawn.clear(); if (tilePageAlso) tilePageAlso(); return c; }
static std::vector<u16> scan(int w, int h, unsigned seed) { std::vector<u16> v(w * h); for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) v[y * w + x] = (seed / 2 + x * 20 / w) | (y * 31 / h) << 5 | ((x + y) * 20 / (w + h) + seed / 2) << 10 | 0x8000; return v; }
static void near(u16 a, u16 b, int by) { CHECK(a & 0x8000); for (int s = 0; s < 15; s += 5) CHECK(std::abs((a >> s & 31) - (b >> s & 31)) <= by); }
static void look_(u16 frame, u16 dark) { look = TileKept(); for (auto &f : look.frame) f = 0x33333333; look.frame[0] = 0x22222222; look.ring[3] = frame; look.ring[2] = dark; }
static const PenWindow::Rect Map{64, 46, 128, 114};
// The whole picture as it must be: the cover's rows that are there, and round `seen` the ring.
static void isThere(const std::vector<u16> &v, int w, int h, const PenWindow::Rect &m, const PenWindow::Rect *seen, const u16 ink[4]) {
	const auto ring = [&](int x, int y) { if (!seen) return -1; for (int k = 0; k < 4; ++k) { const int l = seen->x - 1 - k, t = seen->y - 1 - k, r = seen->x + seen->w + k, b = seen->y + seen->h + k; if (((x == l || x == r) && y >= t && y <= b) || ((y == t || y == b) && x >= l && x <= r)) return k; } return -1; };
	for (int y = 36; y < 170; ++y) for (int x = 0; x < 256; ++x) {
		const u16 is = screen(x, y); const int k = ring(x, y);
		if (k >= 0) CHECK(is == ink[k]);
		else if (m.has(x, y)) near(is, v[std::min(h - 1, (2 * (y - m.y) + 1) * h / (2 * m.h)) * w + std::min(w - 1, (2 * (x - m.x) + 1) * w / (2 * m.w))], 5);
		else if (m.has(x - 2, y - 2)) CHECK(is & 0x8000);           // its shadow
		else CHECK(!is);
	}
}
static void begins(CoverPage &p, int by = 1) { TileLook l{}; CHECK(p.opens(l, 0)); CHECK(coverWaits == &p); drawn.clear(); if (tilePageAlso) tilePageAlso(); CHECK(drawn.empty()); on = true; dir = by; shift = 0; }
static void comes(CoverPage &p) { drawn.clear(); if (tilePageAlso) tilePageAlso(); if (takenAt >= 0) CHECK(!drawn.empty() && drawn[0].x == 60 + dir * 304); shift = dir * 200; drawn.clear(); if (tilePageAlso) tilePageAlso(); if (takenAt >= 0) CHECK(drawn[0].x == 60 + dir * 104); on = false; blank(p); if (takenAt >= 0) CHECK(drawn[0].x == 60); }
static void slides() { drawn.clear(); if (tilePageAlso) tilePageAlso(); }      // a refresh of the way: the page's own scene is not asked then
static int freeFile() { FILE *f = fopen("/dev/null", "r"); CHECK(f); const int n = fileno(f); fclose(f); return n; }      // higher: one was left open
static void goes(std::unique_ptr<CoverPage> &p, int at = 60) { const bool had = takenAt >= 0; on = true; dir = -1; shift = 0; p->closes(); p.reset(); CHECK(had == (takenAt >= 0)); drawn.clear(); if (tilePageAlso) tilePageAlso(); if (takenAt >= 0) CHECK(!drawn.empty() && drawn[0].x == at); shift = -150; drawn.clear(); if (tilePageAlso) tilePageAlso(); if (takenAt >= 0) CHECK(drawn[0].x == at + 150); on = false; drawn.clear(); if (tilePageAlso) tilePageAlso(); CHECK(drawn.empty() && takenAt < 0 && !tilePageAlso); }
int main() {
	std::mt19937 rnd(7); const auto r = [&](int n) { return int(rnd() % n); };
	for (int i = 0; i < 256 * 192; ++i) base[i] = i % 32767 | 0x8000;
	const u16 plain[4] = {0xFFFF, 0x83E0, 0x83E0, 0x8421}, white[4] = {0x8000, 0xFFFF, 0xFFFF, 0x8000};
	const auto front = scan(768, 680, 3), back = scan(768, 680, 20);
	const auto paper = [&] { return screen(64, 46) == 0xFFFF && screen(191, 159) == 0xFFFF && screen(100, 100) == 0xFFFF; };
	const auto front_ = [&](int dx = 0) { return screen(64 + dx, 46) == 0x801F && screen(191 - (dx ? 40 : 0), 159) == 0x801F; };
	std::fill_n(face[0], 128 * 128, 0x801F); std::fill_n(face[1], 128 * 128, 0xFC00);
	{ test = "the case has none small: made of the scan, looked at, turned, left"; look_(0x03E0, 0x0421); auto p = std::make_unique<CoverPage>("GAME", 3); begins(*p); comes(*p);
		for (int i = 0; i < 4; ++i) { p->refresh(nullptr); blank(*p); CHECK(paper()); }
		p->shape(768, 680); CHECK(p->map.x == Map.x && p->map.w == Map.w && p->map.h == Map.h); p->made(front.data(), 768, 680); near(screen(64, 46), 0xFFFF, 0); blank(*p); isThere(front, 768, 680, Map, nullptr, plain);      // all of it in one blank
		GameCover::View v; v.reset(768, 680); v.clamp(); p->part(v); blank(*p); isThere(front, 768, 680, Map, nullptr, plain);      // not before the picture above is on its way
		p->shown(); blank(*p); auto s = PenWindow::windowOn(Map, v); CHECK(s.w > 20 && s.w < 128); isThere(front, 768, 680, Map, &s, plain);
		p->made(back.data(), 768, 680); blank(*p); isThere(front, 768, 680, Map, &s, plain);      // it is there: not again
		for (int i = 0; i < 300; ++i) { v.scale = v.fitScale() + r(700); v.x = r(768 * 256); v.y = r(680 * 256); if (i % 3) v.clamp(); p->part(v); p->shown(); if (i % 4) blank(*p); if (i % 20 == 19) { blank(*p); s = PenWindow::windowOn(Map, v); isThere(front, 768, 680, Map, v.scale > v.fitScale() && s.w > 0 ? &s : nullptr, plain); } }
		v.fit(); p->part(v); p->shown(); blank(*p); isThere(front, 768, 680, Map, nullptr, plain);
		v.scale = 512; v.clamp(); p->part(v); p->shown(); blank(*p); s = PenWindow::windowOn(Map, v); isThere(front, 768, 680, Map, &s, plain);
		CHECK(p->can(true)); p->shown(); p->turn(true); blank(*p); isThere(front, 768, 680, Map, &s, plain);      // the other side with the picture above, not before
		v.reset(768, 680); p->part(v); p->shown(); blank(*p); s = PenWindow::windowOn(Map, v); CHECK(screen(191, 159) == 0xFFFF && screen(s.x - 2, s.y + 3) == plain[1]);
		p->made(back.data(), 768, 680); blank(*p); isThere(back, 768, 680, Map, &s, plain);
		p->keys(2048, 2048, 0, 0); p->keys(0, 0, 0, 0); CHECK(p->asked()); p->keys(2048 | 16, 2048 | 16, 9, 8); CHECK(!p->asked() && p->held == (2048 | 16) && p->penX == 9 && p->penY == 8); { const NavReaderMoves m = p->moves(); CHECK(m.x == 1 && !m.y && !m.z && !m.whole); } p->keys(0, 0, 0, 0);
		CHECK(!p->left()); CHECK(p->keys(KEY_B, KEY_B, 0, 0).did == TileDid::Nothing && p->left()); p->part(v); p->shown(); blank(*p); p->aboveIsBack(); CHECK(p->keys(0, 0, 0, 0).did == TileDid::Back && p->keys(0, 0, 0, 0).did == TileDid::Nothing);
		blank(*p); isThere(back, 768, 680, Map, nullptr, plain); goes(p); CHECK(!coverWaits); coverForget(); }
	{ test = "both sides out of the case's file, ahead"; look_(0x7FFF, 0x0421); hasFile[0] = hasFile[1] = 128 * 128; opened = 0; const int files = freeFile(); int calls = 1; while (!coverAhead("GAME", false)) ++calls; CHECK(calls == 5 && opened == 1 && coverAhead("GAME", false) && opened == 1);
		auto p = std::make_unique<CoverPage>("GAME", 3); begins(*p); slides(); for (int x = 0; x < 256; ++x) CHECK(screen(x, 100) == 0); shift = 200; slides(); CHECK(screen(64 + 104, 46) == 0x801F && screen(191 + 64, 159) == 0x801F); shift = 0; comes(*p); CHECK(front_() && opened == 1);
		p->refresh(nullptr); p->shape(768, 680); p->made(front.data(), 768, 680); blank(*p); CHECK(front_() && opened == 1);
		GameCover::View v; v.reset(768, 680); v.clamp(); p->part(v); p->shown(); blank(*p); auto s = PenWindow::windowOn(Map, v); CHECK(screen(s.x - 1, s.y + 3) == white[0] && screen(s.x - 2, s.y + 3) == white[1] && screen(s.x + 3, s.y + 3) == 0x801F);
		CHECK(!p->can(true)); while (!p->can(true)) {} CHECK(opened == 2);
		for (int i = 0; i < 3; ++i) { p->turn(true); CHECK(front_()); blank(*p); CHECK(front_()); p->part(v); p->shown(); CHECK(front_()); blank(*p); CHECK(screen(64, 159) == 0xFC00 && screen(191, 159) == 0xFC00 && screen(s.x - 2, s.y + 3) == white[1]);      // whole, only with the blank, its ring with it
			p->turn(false); p->shown(); blank(*p); CHECK(front_()); }
		CHECK(opened == 2); goes(p); CHECK(coverAhead("GAME", false) && opened == 2); coverForget(); CHECK(freeFile() == files); }      // the side it opens on is kept
	{ test = "a colour filter"; look_(0x03E0, 0x0421); std::vector<u16> table(32768); for (int i = 0; i < 32768; ++i) table[i] = i ^ 0x7FFF; colorTable = table.data(); while (!coverAhead("GAME", false)) {} auto p = std::make_unique<CoverPage>("GAME", 1); begins(*p);
		p->refresh(nullptr); comes(*p); CHECK(screen(64, 46) == 0xFFE0 && screen(191, 159) == 0xFFE0); goes(p); coverForget();      // as the scan above, which has gone through it
		hasFile[0] = 0; p = std::make_unique<CoverPage>("GAME", 1); begins(*p); comes(*p); CHECK(screen(64, 46) == 0x8000 && screen(191, 159) == 0x8000); goes(p); coverForget(); hasFile[0] = 128 * 128; colorTable = nullptr; }
	{ test = "pressed before it was read"; opened = 0; auto p = std::make_unique<CoverPage>("GAME", 3); begins(*p); p->refresh(nullptr); CHECK(!opened); shift = 200; slides(); CHECK(screen(64 + 104, 46) == 0xFFFF); shift = 0; comes(*p);      // no file is looked for while it is on its way
		int n = 0; while (!front_()) { CHECK(paper() && ++n < 9); p->refresh(nullptr); blank(*p); } CHECK(n == 5 && opened == 1); goes(p); coverForget(); }
	{ test = "the case's file, spoiled"; const int files = freeFile(); hasFile[0] = 128 * 70; opened = 0; CHECK(!coverAhead("GAME", false)); auto p = std::make_unique<CoverPage>("GAME", 3); begins(*p); comes(*p); for (int i = 0; i < 8; ++i) { p->refresh(nullptr); blank(*p); CHECK(paper()); }
		p->made(front.data(), 768, 680); blank(*p); isThere(front, 768, 680, Map, nullptr, plain); goes(p); hasFile[0] = 128 * 128;
		CHECK(coverAhead("OTHER", false) && opened == 2); CHECK(!coverAhead("GAME", true)); coverForget(); CHECK(freeFile() == files); }
	{ test = "another shape, seen small already"; while (!coverAhead("GAME", false)) {} auto p = std::make_unique<CoverPage>("GAME", 1); begins(*p); comes(*p); p->shape(400, 600); drawn.clear(); tilePageAlso(); const auto m = p->map; CHECK(m.w < 100 && screen(m.x + 5, m.y + 100) == 0x801F); blank(*p); CHECK(screen(m.x + 5, m.y + 100) == 0x801F); goes(p, m.x - 4); coverForget(); hasFile[0] = hasFile[1] = 0; }
	{ test = "another shape"; look_(0x03E0, 0x0421); const auto tall = scan(400, 600, 9), wide = scan(900, 300, 5); auto p = std::make_unique<CoverPage>("GAME", 1); begins(*p); comes(*p);
		for (const auto &[pic, w, h] : {std::tuple(&tall, 400, 600), std::tuple(&wide, 900, 300), std::tuple(&tall, 400, 600)}) {
			p->shape(w, h); p->turn(false); p->can(false); p->made(pic->data(), w, h); const auto m = PenWindow::mapIn(CoverPage::Room, w, h); CHECK(p->map.w == m.w && p->map.h == m.h);
			GameCover::View v; v.reset(w, h); v.clamp(); v.scale = 700; v.clamp(); p->part(v); p->shown(); CHECK(blank(*p)); const auto s = PenWindow::windowOn(m, v); isThere(*pic, w, h, m, &s, plain); }
		on = true; dir = -1; shift = 0; p.reset(); on = false; if (tilePageAlso) tilePageAlso(); CHECK(takenAt < 0); }
	{ test = "no room"; noRoom = true; static u8 others[sizeof memory]; memcpy(others, memory, sizeof memory); auto p = std::make_unique<CoverPage>("GAME", 3); begins(*p); comes(*p); p->refresh(nullptr); p->shape(768, 680); p->made(front.data(), 768, 680); p->turn(true); GameCover::View v; v.reset(768, 680); p->part(v); p->shown(); blank(*p); CHECK(drawn.empty() && !memcmp(others, memory, sizeof memory)); goes(p); noRoom = false; }
	{ test = "room for a part of it"; few = 3; auto p = std::make_unique<CoverPage>("GAME", 3); begins(*p); CHECK(rooms.empty() && takenAt < 0 && !tilePageAlso); comes(*p); goes(p); few = 99; CHECK(rooms.empty()); }
	{ test = "at once, without a way"; auto p = std::make_unique<CoverPage>("GAME", 3); TileLook l{}; p->opens(l, 0); CHECK(blank(*p) && !drawn.empty()); CHECK(!blank(*p)); p.reset(); CHECK(takenAt < 0 && !tilePageAlso); }
	{ test = "opened, and it does not come after all"; { CoverPage p("GAME", 3); TileLook l{}; p.opens(l, 0); } CHECK(!coverWaits && takenAt < 0 && !tilePageAlso); }
	{ test = "words"; CoverPage p("GAME", 3), q("GAME", 1), o("GAME", 2); CHECK(!p.first && !q.first && o.first && p.flips && !o.flips); TileBox b; p.box(b); CHECK(b.does == u"\uE003 Flip  \uE004\uE005 Zoom"); q.box(b); CHECK(b.does == u"\uE004\uE005 Zoom" && b.two.empty()); q.refresh("This picture is damaged."); q.box(b); CHECK(b.two == u"This picture is damaged"); }
	{ test = "the sheet"; auto s = coverSheet(u"A game", u"Its maker", "GAME", 1); CHECK(s->lines() == 0 && s->own() && s->title == u"A game" && s->name == u"Its maker" && s->back == u"Back" && !s->counted); }
	printf("ok\n");
}
