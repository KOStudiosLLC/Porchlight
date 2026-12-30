// The large cover (pages/coverAbove.cpp with pages/coverPage.cpp) on a desk: card, screens, clip, keys and memory are made up here, the two files are the menu's.
// At every blank: above stands what stood there, or it goes over into the cover, or exactly the part of the right side's scan that is asked for; below the same side.
#define WIDE_TILES
#include <nds.h>
#include <string>
#include <map>
#include <functional>
#include <algorithm>
#define private public
#include "source/pages/coverPage.cpp"
#undef private
static void *room_(size_t n);
#define malloc(n) room_(n)
#include "source/pages/coverAbove.cpp"
#undef malloc
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <memory>
#include <random>
#include <vector>
static char test[200] = ""; static int seed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s | %d %s, blank %u\n", __LINE__, #c, seed, test, unsigned(vblankCount)); exit(1); } } while (0)
std::string STR_BACK = "Back"; std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
volatile u32 vblankCount = 100; u16 *colorTable = nullptr;  Settings &ms() { static Settings s; return s; }
char *fake_heap_end = nullptr; static int freeBytes = 0; struct mallinfo mallinfo() { struct mallinfo m{}; m.fordblks = freeBytes; return m; }
static void *room_(size_t n) { CHECK(int(n) + 256 * 1024 <= freeBytes); void *const p = malloc(n); memset(p, 0xA5, n); return p; }
// ---- below
alignas(4) static u8 memory[1024 * 128]; static int takenAt = -1; static std::map<int, int> rooms; static u16 base[256 * 192];
u32 *d2RoomAt(int unit) { return reinterpret_cast<u32 *>(memory + unit * 128); }
int d2RoomTake(int units, int *) { int at = 129; while (rooms.count(at)) at += 97; CHECK(units <= 97 && at + units <= 1024); rooms[at] = units; takenAt = rooms.begin()->first; return at; }
void d2RoomBack(int at, int units) { CHECK(rooms.count(at) && rooms[at] == units); rooms.erase(at); takenAt = rooms.empty() ? -1 : rooms.begin()->first; }
struct Drawn { int x, y, unit; }; static std::vector<Drawn> drawn; void d2OwnPicture(int x, int y, int unit) { drawn.push_back({x, y, unit}); }
u16 *d2BaseRowsAt() { return base; } void (*volatile tilePageAlso)() = nullptr; static TileKept kept; const TileKept *themeLook() { return &kept; }
static u16 small_(int x, int y) { for (const Drawn &d : drawn) if (x >= d.x && x < d.x + 64 && y >= d.y && y < d.y + 64) return reinterpret_cast<u16 *>(memory + d.unit * 128)[(y - d.y) * 64 + x - d.x]; return 0; }
static int way = 0; static CoverPage *page = nullptr; static bool pageGone = false;                // refreshes the page is still on its way
int TilePage::beside(bool goes) { return !way ? goes ? Away : 0 : goes ? 300 : way * 20; } bool TilePage::turning() { return way; } bool TilePage::stands() { return !way; }
static int passes = 0; bool TilePages::pass() { ++passes; return true; }
static bool hasSmall[2]; static bool hasSmall_(bool b) { return hasSmall[b]; } static bool inBox_(bool); static int searches = 0;
FILE *gameCaseFaceFile(const char *, bool b) { ++searches; CHECK(!way || !page); if (!hasSmall[b]) return nullptr; FILE *f = tmpfile(); std::vector<u16> v(128 * 128, b ? 0x7C00 : 0x001F); fwrite(v.data(), 2, v.size(), f); rewind(f); return f; }
const u16 *gameCaseFace(const char *key, bool b) { static u16 face[2][128 * 128]; CHECK(*key == 126 && !hasSmall_(b)); if (!inBox_(b)) return nullptr; std::fill_n(face[b], 128 * 128, b ? 0x7C00 : 0x001F); return face[b]; }
// ---- above
static u16 shadow[Dots], screen_[Dots], before[Dots]; static bool pending = false, taken_ = false, paused = false, sounds = true;
u16 *ThemeTextures::bgSubShadow() { return shadow; } void ThemeTextures::queueBgSubCommit() { pending = true; } u32 ThemeTextures::beginCompose() { pending = false; return 0; } void ThemeTextures::endCompose(u32, int, int, bool) { pending = true; }
void ThemeTextures::drawTopImage(const u16 *p) { memcpy(shadow, p, sizeof shadow); pending = true; }
void gameCoverTakes(bool on) { CHECK(taken_ != on); taken_ = on; } void gameCasePausePaint(bool on) { CHECK(paused != on); paused = on; } void gameSfxRelease() { sounds = false; } void gameSfxService() {}
enum Clip { None, Layer, Still, Sought, Coming }; static Clip clip; static bool owns = false, letGo = false; static int leaves = 0, ticked = 0, still_ = 0, stands = 0, longest = 0;
bool gamePreviewClipUp() { return owns && clip == Layer; } bool gamePreviewOwnsTopScreen() { return owns; } void gamePreviewTick() { CHECK(owns && !letGo); ++ticked; stands = 0; } static bool holds = false; void gamePreviewReleaseHeld() { holds = true; } void gamePreviewExitHold(unsigned) { if (leaves < 0) leaves = 9; }
static void lines(int n);
void gamePreviewRelease(bool animate, bool) {
	if (clip == Sought) { clip = None; return; }
	if (!owns) return;
	CHECK(animate && !letGo); letGo = true; if (clip == Coming) { CHECK(!holds); owns = false; leaves = 5; }      // half-way in: it goes at once, and the stage is seen through it
	else if (clip == Layer) { owns = false; leaves = holds ? -1 : 9; pending = true; for (int i = 0; i < 16 * 256; ++i) shadow[i] = before[i] = 0x8421; lines(150); }      // its bar is written anew
	 else { still_ = 9; memcpy(shadow, before, sizeof shadow); }      // (a still lies in the menu's own copy: the stage is drawn anew)
}
// ---- memory and card
static u32 lendable = 0; static std::unique_ptr<u8[]> lentOut; static int loans = 0;
static u32 lentSize = 0; u8 *navRingBorrowArt(u32 bytes, u32 *all) { CHECK(!lentOut); *all = 0; if (bytes > lendable) return nullptr; const u32 n = (bytes + 58879) / 58880 * 58880; lentOut.reset(new u8[n]); memset(lentOut.get(), 0xA5, n); *all = lentSize = n; ++loans; return lentOut.get(); }
void navRingReturnArt() { CHECK(lentOut); lentOut.reset(); }
bool navTrace() { return true; } static std::string note; void navLogNote(const char *n) { note = n; }
struct Side { std::vector<u16> dots; int w = 0, h = 0; } cover[2]; static bool sound_[2];
static std::string game; static Side raw[2]; static Side older[2]; static int fault_[2], halves = 0, readers = 0; static bool inBox[2];
void gameCoverPath(char *path, size_t n, const std::string &id, bool b) {      // as gameCover.cpp: in English if it is there, else as it was made (cover_sides_test.py has the real one)
	const char *const bare = NavGameIdentity::keptId(id.c_str());
	for (const char *key = id.c_str();; key = bare) { NavGameIdentity::keptPath(path, n, "sd", "coverart", key, b ? "-back.bin" : "-front.bin"); if (key == bare || access(path, F_OK) == 0) return; }
}
// A program's own: a picture of its own size, given a few lines at a time
OwnBox::From GameCaseDrawn::from(int slot) { CHECK(slot == 7); return {slot}; }
OwnBox::Reader::Reader() { ++readers; } OwnBox::Reader::~Reader() { --readers; }
bool OwnBox::Reader::look(const From &) { CHECK(!way || !page); return true; }
bool OwnBox::Reader::size(Side s, int &w, int &h, bool &room) { side = s == Side::Back; if (fault_[side] == 3) room = false; if (fault_[side] & 1) return false; w = raw[side].w; h = raw[side].h; return true; }
size_t OwnBox::Reader::share(size_t of) const { return of * row / NavOwnBox::Whole::side(raw[side].h, half); }
void OwnBox::Reader::whole(u16 *p, bool small) {
	to = p; half = small; row = 0; halves += half; ::Side &c = cover[side]; const ::Side &s = raw[side]; const int step = half ? 2 : 1;
	const int W = NavOwnBox::Whole::side(s.w, half), H = NavOwnBox::Whole::side(s.h, half); if (c.w != W) older[side] = c;      // what is seen of it stays until this one is there as far
	c.w = W; c.h = H; c.dots.resize(W * H); for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { const u16 d = s.dots[y * step * s.w + x * step]; c.dots[y * W + x] = colorTable ? colorTable[d & 0x7FFF] | 0x8000 : d; }
}
OwnBox::Now OwnBox::Reader::lines(int n) {
	const ::Side &s = raw[side]; const int W = NavOwnBox::Whole::side(s.w, half), H = NavOwnBox::Whole::side(s.h, half); const int step = half ? 2 : 1;
	for (; n-- > 0 && row < H; ++row) for (int x = 0; x < W; ++x) to[row * W + x] = s.dots[row * step * s.w + x * step];
	if (fault_[side] == 2 && row > H / 3) return Now::Broken;
	return row < H ? Now::Busy : Now::Done;
}
static bool inBox_(bool b) { return inBox[b]; }
// ---- keys
static unsigned pad = 0, was = 0; static int px = 0, py = 0; static unsigned soon = 0; static int eaches = 0;
static std::mt19937 rnd; static int r(int n) { return int(rnd() % n); }
static int since = 0, leaveAt = 0, hold = 0, upAt = -1, turned = 0, sideWas = -1; static int waits = 0, waitsUp = 0, turnedTo = -1; static bool wasUp[2]; static int larger = 0, instead_ = 0; static bool hasty = false, turner = false; static unsigned allowed = 0;
static void keysGo() {
	++since;
	if (since >= leaveAt) { pad = KEY_B; return; }
	if (hold-- > 0) return;
	if (turner) { pad = pad ? 0 : KEY_Y; hold = pad ? 2 : 30 + r(90); return; }      // nothing but the other side, again and again
	hold = r(4) ? r(20) : r(hasty ? 30 : 120); const unsigned all[] = {0, 0, KEY_Y, KEY_Y, KEY_X, KEY_L, KEY_R, KEY_UP, KEY_DOWN, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_TOUCH, KEY_DOWN | KEY_R}; pad = all[r(14)] & allowed; if (pad == KEY_Y) hold = 1 + r(4); px = r(256); py = 40 + r(130);
}
static int line_ = 0; int vcount() { return (192 + line_) % 263; }
static u16 expected(const Side &s, const CoverPaint::Place &p, int x, int y) { const int sx = int(int64_t(p.left + x) * 65536 / p.scale >> 8), sy = int(int64_t(p.top + y) * 65536 / p.scale >> 8); return sx < 0 || sy < 0 || sx >= s.w || sy >= s.h ? CoverPaint::Beside : s.dots[sy * s.w + sx]; }
static bool roomFor(bool b) { const int all = raw[b].dots.size() * 2; return !GameCaseDrawn::is(game.c_str()) || int(lendable) >= all || freeBytes >= all / 4 + 256 * 1024; }      // (a PNG has no first look: without room for a small one there is only the message)
static int sideBefore = -1; static bool room2() { return lendable >= 2 * (raw[0].dots.size() + raw[1].dots.size()) || freeBytes > 1000000; }
static void isSeen() {
	waitsUp = upAt < 0 && turnedTo >= 0 && fault_[!turnedTo] && !fault_[turnedTo] && page->flips && roomFor(turnedTo) ? waitsUp + 1 : 0; CHECK(waitsUp < (GameCaseDrawn::is(game.c_str()) ? 160 : 70));      // the first side is damaged, Y asks for the other
	const bool clipSeen = owns || leaves; if (clipSeen && !letGo) { if (sounds && !paused) ++stands; longest = std::max(longest, stands); CHECK(!memcmp(shadow, before, sizeof shadow)); return; }
	if (!taken_) { CHECK(!memcmp(screen_, before, sizeof before)); return; }
	if ((clip == Still && still_) || leaves < 0) return;
	if (upAt < 0) upAt = vblankCount;
	const bool side = page->first;
	static CoverPaint::Place seen; const auto same = [&](const Side &s, const CoverPaint::Place &p) { for (int y = 0; y < 192; y += 1) for (int x = y % 3; x < 256; x += 3) if (screen_[y * 256 + x] != expected(s, p, x, y)) return false; return true; };
	const auto is = [&](bool b) { const CoverPaint::Place p = laid.scale ? laid : CoverPaint::Place::of(firstView(cover[b].w, cover[b].h)); if (same(cover[b], p)) { seen = p; older[b] = Side(); return true; } return (older[b].w && same(older[b], seen)) || (!laid.scale && sideWas == int(b) && same(cover[b], seen)); };
	const bool goes = clip != Layer && vblankCount - upAt < PreviewMotion::ExitFrames;
	if (goes) { const auto towards = [&](bool s) { if (!cover[s].w || (s != side && !fault_[side])) return false; const auto p = CoverPaint::Place::of(firstView(cover[s].w, cover[s].h)); for (int i = 0; i < int(Dots); i += 7) for (int k = 0; k < 15; k += 5) { const int a = before[i] >> k & 31, b = expected(cover[s], p, i % 256, i / 256) >> k & 31, c = screen_[i] >> k & 31; if (c < std::min(a, b) - 1 || c > std::max(a, b)) return false; } return true; }; CHECK(towards(side) || towards(!side)); return; }
	const bool f = cover[0].w && is(false), b = cover[1].w && is(true); CHECK(f || b);
	if (sideWas >= 0 && sideWas != int(b)) ++turned;
	sideWas = b; const bool to = page->asked();
	const u32 all = raw[b].dots.size() * 2; const bool room = GameCaseDrawn::is(game.c_str()) || lendable >= all || freeBytes >= int(all) + 256 * 1024;
	if (sideWas != sideBefore && !GameCaseDrawn::is(game.c_str()) && !room2() && wasUp[b] && raw[b].dots.size() > raw[!b].dots.size()) ++larger;
	sideBefore = b; wasUp[b] = true; waits = to != b && !fault_[to] && ((room && raw[to].dots.size() <= raw[b].dots.size()) || (lentOut && lentSize >= raw[to].dots.size() * 2)) ? waits + 1 : 0; CHECK(waits < 260 && !(waits > 3 && page->error));      // the other one's room is enough for it
	if (way) return;
	const bool small = hasSmall[b] || (GameCaseDrawn::is(game.c_str()) && inBox[b]);
	const u16 c = small_(page->map.x + page->map.w / 2, page->map.y + page->map.h / 2); int near = 0;      // a dot of the ring may be there
	for (const auto [x, y] : {std::pair(3, 3), std::pair(page->map.w / 2, page->map.h / 2), std::pair(page->map.w - 4, page->map.h - 4), std::pair(3, page->map.h - 4), std::pair(page->map.w - 4, 3)}) {
		const u16 d = small_(page->map.x + x, page->map.y + y), want = colorTable ? colorTable[b ? 0x7C00 : 0x001F] | 0x8000 : b ? 0xFC00 : 0x801F; const bool other = d == (colorTable ? colorTable[b ? 0x001F : 0x7C00] | 0x8000 : b ? 0x801F : 0xFC00);
		near += d == want; if (small) CHECK(!other);
	}
	if (small && vblankCount - upAt > 40 && near < 1) { printf("small: near %d, middle %04X, side %d, map %d %d %d %d, ring %d %d %d %d, drawn %zu\n", near, c, b, page->map.x, page->map.y, page->map.w, page->map.h, page->is.x, page->is.y, page->is.w, page->is.h, drawn.size()); CHECK(near >= 1); }
}
static void blank() {
	++vblankCount; line_ = 0; if (way) --way;
	if (pending) { memcpy(screen_, shadow, sizeof screen_); pending = false; }
	if (leaves > 0) --leaves;
	if (still_ && !--still_) { owns = false; memcpy(screen_, shadow, sizeof screen_); }
	if (page && !pageGone) {
		keysGo(); const bool y = pad & ~was & KEY_Y; const int asked = page->asked();
		if (way) { if (const unsigned now = pad & ~was & ~KEY_TOUCH) soon = now; was = pad; }      // as TilePage::keys(): the page gets it afterwards
		else { const unsigned all = pad | soon, down = all & ~(was & ~soon); soon = 0; was = pad; if (page->keys(all, down, px, py).did == TileDid::Back) pageGone = true; if (page->flips && !(down & KEY_B) && !page->left()) CHECK((page->asked() != asked) == bool(down & KEY_Y)); }      // one press, one turn
		(void)y; if (page->asked() != asked) turnedTo = page->asked();
		TileScene s{}; drawn.clear(); page->scene(s); if (tilePageAlso) tilePageAlso();
		if (!pageGone) isSeen();
	}
}
static void lines(int n) { line_ += n; if (line_ >= 263) { const int more = line_ - 263; blank(); line_ = more; } }
Snd &snd() { static Snd s; return s; } void Snd::updateStream() { lines(45 + r(12)); }
void bgOperations(bool) { lines(20 + r(30)); blank(); }
static int freeFile() { const int n = open("/dev/null", O_RDONLY); close(n); return n; }
static void write(bool b, int w, int h, int fault) {      // 1: none, 2: cut off, 3: another head
	const std::string bare = NavGameIdentity::keptId(game.c_str()), end = b ? "-back.bin" : "-front.bin", made = "sd:/_nds/TWiLightMenu/coverart/" + bare + end, english = "sd:/_nds/TWiLightMenu/en/coverart/" + bare + end;
	const bool two = bare != game && r(2); const std::string name = two ? english : made; remove(made.c_str()); remove(english.c_str()); fault_[b] = fault;
	if (two && r(2)) { FILE *f = fopen(made.c_str(), "wb"); fputs("not this one", f); fclose(f); } Side &s = cover[b]; s = {std::vector<u16>(w * h), w, h}; sound_[b] = !fault;
	for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) s.dots[y * w + x] = u16((x * 37 + y * 101 + (x * y >> 5)) & 0x3FFF) | b << 14 | 0x8000;
	raw[b] = s; if (fault == 1 || GameCaseDrawn::is(game.c_str())) { if (colorTable) for (u16 &d : s.dots) d = colorTable[d & 0x7FFF] | 0x8000; return; }
	u8 head[32] = {'T', 'W', 'C', 'I', 1, u8(b), 0, 0, 'G', 'A', 'M', 'E'}; const u32 bytes = w * h * 2; head[12] = w; head[13] = w >> 8; head[14] = h; head[15] = h >> 8; for (int i = 0; i < 4; ++i) head[16 + i] = bytes >> 8 * i; if (fault == 3) head[9] = 'X';
	FILE *f = fopen(name.c_str(), "wb"); fwrite(head, 1, 32, f); fwrite(s.dots.data(), 2, fault == 2 ? w * h / 3 : w * h, f); fclose(f);
	if (colorTable) for (u16 &d : s.dots) d = colorTable[d & 0x7FFF] | 0x8000;
}
int main() {
	static u16 filter[32768]; for (int i = 0; i < 32768; ++i) filter[i] = i ^ 0x2108; for (auto &f : kept.frame) f = 0x33333333; kept.ring[3] = 0x03E0;
	const int files = freeFile(); int came = 0, both = 0, poor = 0, never = 0;
	for (seed = 1; seed <= RUNS; ++seed) {
		rnd.seed(seed); const int sizes[][2] = {{768, 680}, {768, 680}, {768, 680}, {760, 690}, {400, 600}, {200, 150}, {1024, 1000}}; const int *z = sizes[r(7)], *y = r(2) ? z : sizes[r(7)];
		const unsigned sides = 1 + r(3) + (r(2) ? 2 : 0) > 3 ? 3 : 1 + r(3); colorTable = r(5) ? nullptr : filter; const int f0 = r(6) ? 0 : 1 + r(3), f1 = r(8) ? 0 : 1 + r(3);
		const char *const games[] = {"GAME", "GAME-2542", "en/GAME", "~12AB34CD"}; game = games[r(4)]; const bool brings = GameCaseDrawn::is(game.c_str()); if (brings) z = sizes[3 + r(3)], y = r(2) ? z : sizes[3 + r(3)];
		cover[0] = cover[1] = Side(); if (sides & 1) write(false, z[0], z[1], f0); if (sides & 2) write(true, y[0], y[1], f1);
		hasSmall[0] = r(6); hasSmall[1] = r(6); inBox[0] = r(4); inBox[1] = r(4); older[0] = older[1] = Side(); lendable = r(2) ? 4u << 20 : r(4) ? 1100000 : 0; freeBytes = r(2) ? 5 << 20 : r(3) ? 100000 : 1400000; if (brings && !r(3)) lendable = 0, freeBytes = 800000; else if (!r(3)) { lendable = r(2) ? 1100000 : 2 * std::max(z[0] * z[1], y[0] * y[1]), freeBytes = 100000; if (r(2)) z = sizes[4 + r(2)], cover[0] = Side(), sides & 1 ? write(false, z[0], z[1], f0) : void(); }      // room for one side only
		clip = Clip(r(5)); owns = clip == Layer || clip == Still || clip == Coming; letGo = false; leaves = still_ = 0; ticked = stands = longest = 0; sounds = true;
		for (u32 i = 0; i < Dots; ++i) before[i] = shadow[i] = screen_[i] = u16(i / 256 * 3 + 5) | 0x8000; pending = false; pad = was = r(4) ? 0 : KEY_Y | KEY_DOWN; soon = 0; eaches = 0; holds = false; since = 0; hasty = r(2); turner = !r(4); hold = hasty ? 0 : r(60); leaveAt = r(5) ? 100 + r(500) : r(60); upAt = sideWas = -1; waits = waitsUp = 0; turnedTo = sideBefore = -1; wasUp[0] = wasUp[1] = false; turned = 0; pageGone = false;
		allowed = r(3) ? ~0u : KEY_Y | KEY_DOWN; const int first = r(3); snprintf(test, sizeof test, "%s, sides %u, clip %d, lend %u, free %d, faults %d %d, looked %d, %d x %d", game.c_str(), sides, clip, lendable, freeBytes, f0, f1, first, z[0], z[1]);
		way = 0; if (first) { coverLooks(game, sides); for (int i = 0; i < (first == 1 ? 8 : 200); ++i) { coverLooksOn(vblankCount); lines(60); } CHECK(first == 1 || brings || look.ready() || look.error); while (!coverAhead(game, !(sides & 1))) {} }
		auto p = std::make_unique<CoverPage>(game, sides); TileLook l{}; CHECK(p->opens(l, 0)); page = p.get(); const bool sought = clip == Sought; const u32 began = vblankCount; way = 14;
		const bool again = coverAbove(*p, [] { ++eaches; }); CHECK(!lentOut && !taken_ && !paused && eaches && leaves >= 0 && freeFile() <= files + 2);
		const int *const s = sides & 1 ? z : y; const int all = s[0] * s[1] * 2;
		const bool good = (sides & 1 ? !f0 : !f1) && (!brings || int(lendable) >= all || freeBytes >= all / 4 + 256 * 1024);      // (a PNG has no first look: without room for a small one there is only the message)
		 const int fault = sides & 1 ? f0 : f1;
		if (upAt >= 0) { instead_ += sides == 3 && f0 && !f1 && wasUp[1]; const int instead = f0 ? f1 : f0; CHECK(good || fault == 2 || (sides == 3 && (!instead || instead == 2))); ++came; CHECK(!memcmp(shadow, before, sizeof before) && again && (!owns)); if (first == 2 && !brings && !fault /* a damaged first side: the other one is read only when Y asks for it */) CHECK(upAt - began <= 3 || clip == Still); if (turned) { ++both; if (lendable < 2000000 && freeBytes < 2000000) ++poor; } }
		else { ++never; CHECK(letGo == false && (clip == None || owns)); CHECK(!good || since < (brings ? 140 : 60)); }
		if (upAt < 0 && good && leaveAt > (brings ? 180 : 100)) CHECK(!"it never came");
		CHECK(!sought || clip == None);                            // no clip comes while the cover is looked at
		page = nullptr; way = 1; p.reset(); way = 0; drawn.clear(); if (tilePageAlso) tilePageAlso(); coverLooksAway(); coverForget(); CHECK(!ahead[0].dots && !ahead[1].dots && takenAt < 0 && freeFile() == files && !readers);
		CHECK(longest <= 3);                                       // the clip above goes on until it goes
	}
	CHECK(halves > 0); CHECK(came > RUNS / 2 && both > RUNS / 6 && poor > RUNS / 40 && never > 0); CHECK(larger > 0 && instead_ > 0); printf("ok: %d runs, %d seen, %d turned over (%d with room for one side only), %d left before or damaged; %d times back to the larger side in one room, %d times the other side for a damaged first one\n", RUNS, came, both, poor, never, larger, instead_);
}
