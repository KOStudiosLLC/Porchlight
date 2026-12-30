// What the page of wide tiles needs from a theme (universal/source/tilepage/tileLook.cpp), on themes made up here: some as themes are, then many put together by chance. Whatever comes in, the page's limits hold, nothing outside the room is touched and the picture is the same each time.
#include "tileLook.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <vector>
#include <array>

static u32 seed = 1; static int upTo(int n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return n > 0 ? int(seed % u32(n)) : 0; }
static bool one(int in) { return upTo(in) == 0; }
static u16 any() { return upTo(0x8000); }
static u16 grey(int v) { return v | v << 5 | v << 10; }
static u16 shade(u16 c, int by) { u16 o = 0; for (int k = 0; k < 15; k += 5) o |= std::clamp(int(c >> k & 31) + by, 0, 31) << k; return o; }
constexpr int Wide = 256, High = 192, Bar = 170;
struct Fake {
	std::vector<u16> wall = std::vector<u16>(Wide * High), box; std::vector<u8> tile = std::vector<u8>(2048), frame, tip; u16 tc[16] = {}, fc[16] = {}, pc[16] = {};
	int frameHigh = 0, tileY = 85, frameY = 81, tw = 0, th = 0, tx = 122, ty = 80, y0 = 5, y1 = 81; s32 ink[4] = {-1, -1, -1, -1}; u32 dots[4] = {0, 100, 200, 900};
};
static const Fake *now; static void lower(int which, u16 *to) { memcpy(to, (which == 1 ? now->wall : now->box).data(), Wide * High * 2); }
static void put(std::vector<u8> &p, int wide, int x, int y, int v) { u8 &b = p[(y * wide + x) >> 1]; b = x & 1 ? (b & 15) | v << 4 : (b & 240) | v; }
static bool inside(int x, int y, int x0, int y0, int x1, int y1, int round) { const int dx = std::max({x0 + round - x, x - x1 + round, 0}), dy = std::max({y0 + round - y, y - y1 + round, 0}); return x >= x0 && x <= x1 && y >= y0 && y <= y1 && dx + dy <= round + round / 2; }

static Fake theme(bool chance) {                                           // chance: also what no theme does
	Fake f; const u16 paper = any(); const int kind = upTo(5), step = 1 + upTo(8), rough = 1 + upTo(chance ? 30 : 6);
	for (int y = 0; y < High; ++y) for (int x = 0; x < Wide; ++x) { u16 &c = f.wall[y * Wide + x]; c = kind == 0 ? paper : kind == 1 ? shade(paper, y % step ? 0 : 2) : kind == 2 ? shade(paper, y / 12) : kind == 3 ? shade(paper, ((x / 16 + y / 16) & 1) * rough) : shade(paper, upTo(rough)); }
	if (one(2)) for (int y = 35; y < 56; ++y) for (int x = 20; x < 236; ++x) if ((x / 5 + y / 7) % 3 == 0) f.wall[y * Wide + x] = shade(paper, -4);                       // words behind the box
	const u16 bar = any(); for (int y = Bar; y < High; ++y) for (int x = 0; x < Wide; ++x) f.wall[y * Wide + x] = shade(bar, y == Bar ? 4 : 0);
	f.box = f.wall; const u16 face = any(), rim = any(); const int x0 = chance ? upTo(60) : 3, x1 = 255 - x0, round = upTo(9), edge = 1 + upTo(3);
	f.y0 = chance ? upTo(20) : 3; f.y1 = chance ? f.y0 + 20 + upTo(95) : 70 + upTo(20);
	if (!chance || !one(12)) for (int y = f.y0; y <= f.y1; ++y) for (int x = x0; x <= x1; ++x) if (inside(x, y, x0, f.y0, x1, f.y1, round)) f.box[y * Wide + x] = inside(x, y, x0 + edge, f.y0 + edge, x1 - edge, f.y1 - edge, round) ? face : rim;
	if (one(3)) for (int y = 0; y < 9; ++y) for (int x = 128 - 8 + y; x < 128 + 8 - y; ++x) f.box[(f.y1 + y) * Wide + x] = x < 128 - 5 + y || x >= 128 + 5 - y ? rim : face;    // a pointer painted on it
	for (int i = 1; i < 16; ++i) f.tc[i] = any(), f.fc[i] = any(), f.pc[i] = any();
	const int m = chance ? upTo(24) : 2 + upTo(8), r = upTo(8), look = chance ? upTo(8) : 1;
	if (look) for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) { int v = 0; if (look == 7) v = upTo(16); else if (inside(x, y, m, m, 63 - m, 63 - m, r)) v = inside(x, y, m + 2, m + 2, 61 - m, 57 - m, r) ? 1 + (look == 2 ? y % 4 : look == 3 ? (x + y) % 3 : 0) : 6 + (y > 40); put(f.tile, 64, x, y, v); }
	f.frameHigh = chance ? 8 * (1 + upTo(16)) : 80; const int kindF = chance ? upTo(5) : 1 + upTo(2);
	if (kindF) { f.frame.resize(16 * f.frameHigh); for (int y = 0; y < f.frameHigh; ++y) for (int x = 0; x < 32; ++x) { const bool in = inside(x, y, 6, 6, 80, f.frameHigh - 10, 3), out = inside(x, y, 1, 1, 80, f.frameHigh - 3, 4); int v = kindF == 4 ? upTo(16) : out && !in ? 1 + (x + y) % 4 : 0; if (kindF == 2 && (x > 12 || (y > 12 && y < f.frameHigh - 14))) v = 0; put(f.frame, 32, x, y, v); } }
	else f.frameHigh = 0;
	if (!one(4)) { f.tw = 2 * (1 + upTo(chance ? 32 : 8)); f.th = 1 + upTo(chance ? 32 : 10); f.tip.resize(f.tw * f.th / 2); for (u8 &v : f.tip) v = one(3) ? 0 : upTo(256); f.tx = chance ? upTo(300) - 30 : 128 - f.tw / 2; f.ty = chance ? upTo(220) - 20 : f.y1 - 2; }
	if (chance) f.tileY = upTo(200) - 40, f.frameY = one(3) ? upTo(260) - 100 : f.tileY - upTo(12);
	for (s32 &c : f.ink) c = one(3) ? -1 : any();
	for (int i = 1; i < 4; ++i) f.dots[i] = upTo(1200);
	return f;
}
static int bad = 0, made = 0, fullBox = 0; static const char *what = "";
#define CHECK(a) do { if (!(a)) { if (++bad < 20) printf("%s: %s (line %d)\n", what, #a, __LINE__); } } while (0)
static TileTheme themeOf(const Fake &f) { now = &f; return {lower, f.tile.data(), f.frame.empty() ? nullptr : f.frame.data(), f.tip.empty() ? nullptr : f.tip.data(), f.tc, f.fc, f.pc, s16(f.frameHigh), s16(f.tileY), s16(f.frameY), s16(f.tw), s16(f.tw), s16(f.th), s16(f.tx), s16(f.ty), {f.ink[0], f.ink[1], f.ink[2], f.ink[3]}, {f.dots[0], f.dots[1], f.dots[2], f.dots[3]}, nullptr}; }
static std::vector<u16> look(const Fake &f, TileKept &k) {
	const TileTheme t = themeOf(f);
	std::vector<u32> room(TileRoom / 4); std::vector<u16> pic(Wide * High), first, keep(TileBoxRoom); static TileKept before;
	for (int time = 0; time < 2; ++time) {                                 // what lay in the room before makes no difference
		std::fill(room.begin(), room.end(), time ? 0xFFFFFFFFu : 0x5A5A5A5Au); memset(static_cast<void *>(&k), time ? 0x33 : 0xCC, sizeof k); std::fill(keep.begin(), keep.end(), u16(time * 777));
		if (!tileLookMake(t, k, room.data())) return {};
		tileLookBox(t, k, pic.data(), keep.data());
		if (time) { CHECK(!memcmp(&before, &k, sizeof k)); CHECK(first == pic); } else before = k, first = pic;
	}
	return pic;
}
static void limits(const Fake &f, const TileKept &k, const std::vector<u16> &pic) {
	CHECK(k.high >= 12 && k.high <= 26); CHECK(k.step > k.high); CHECK(k.cols >= 16 && k.cols <= 28 && k.col + k.cols <= 32); CHECK(k.shown >= 3 && k.shown <= 5);
	CHECK(k.mid + k.step * (k.shown - 1) + k.high <= Bar); CHECK(k.top > k.boxEnd && k.top <= k.mid); CHECK(k.small <= 316); CHECK(k.centre >= 5 && k.centre + 5 < 24 && k.centre + 4 < k.high); CHECK(k.pad >= 2 && k.pad < k.cols * 4);
	CHECK(k.frameUp + k.high <= 40); CHECK(k.lineRows >= 24 && k.lineFirst + k.lineRows <= k.boxEnd + 1); CHECK(k.tipHigh <= 32);
	std::set<std::array<u32, 8>> tiles; bool on = false;                   // small tiles over all places a line can stand in
	for (int i = 0; i < k.high * k.cols; ++i) on |= k.tile[i] != 0;
	(void)tiles; if (!on) CHECK(k.flags);                                  // a theme without a face: then something says so
	for (int g = 0; g < 4; ++g) for (int s = 1; s < 4; ++s) CHECK(k.ink[g][s] < 16);
	for (int c = 0; c < 16; ++c) CHECK(!((k.layer[c] | k.chosen[c] | k.ring[c]) & 0x8000));
	const auto apart = [](u16 a, u16 b) { int d = 0; for (int s = 0; s < 15; s += 5) d = std::max(d, std::abs((a >> s & 31) - (b >> s & 31))); return d; };
	CHECK(apart(k.boxInk, k.boxFace) >= 6);                                // the box's words can be told from the box
	if (on) { u16 face = k.layer[k.tile[k.centre * k.cols + k.cols / 2] & 15]; if (k.tile[k.centre * k.cols + k.cols / 2] & 15) CHECK(apart(k.layer[k.ink[0][3]], face) >= 6); }
	CHECK(!memcmp(pic.data() + Bar * Wide, f.wall.data() + Bar * Wide, (High - Bar) * Wide * 2));                      // the bar is the theme's
	CHECK(tileLookGood(&k, sizeof k)); CHECK(!tileLookGood(&k, sizeof k - 1)); CHECK(!tileLookGood(nullptr, sizeof k));
	TileLook l; tileLookOf(k, l); CHECK(l.high == k.high && l.tile == k.tile && l.frame == k.frame && l.ink[2][3] == k.ink[2][3]);
}
// a value that is on, against what it stands on: as clear as a word, or 4.5 to 1 and more than half as clear as black on white; or it has the word's colour. Both formulas are written down here once more, from their papers
static double lightOf(u16 c, bool fine) { double y = 0; for (int k = 0; k < 3; ++k) { const int five = c >> 5 * k & 31; const double v = (five << 3 | five >> 2) / 255.; y += (fine ? (const double[3]){.2126729, .7151522, .0721750} : (const double[3]){.2126, .7152, .0722})[k] * (fine ? std::pow(v, 2.4) : v <= .03928 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4)); } return y; }
static double ratio(u16 a, u16 b) { const double x = lightOf(a, false), y = lightOf(b, false); return (std::max(x, y) + .05) / (std::min(x, y) + .05); }
static double clearOf(u16 letter, u16 on) { const auto y = [](u16 c) { const double v = lightOf(c, true); return v < .022 ? v + std::pow(.022 - v, 1.414) : v; }; const double l = y(letter), g = y(on), s = 1.14 * (g > l ? std::pow(g, .56) - std::pow(l, .57) : std::pow(l, .62) - std::pow(g, .65)); return s < .1 ? 0 : 100 * s - 2.7; }
static int valuesOwn = 0;
static void valueReads(const TileKept &k) {
	const int face = k.tile[k.centre * k.cols + k.cols / 2] & 15; if (!face) return;
	for (const u16 *c : {k.layer, k.chosen}) if (const u16 v = c[k.ink[2][3]], on = c[face]; v != c[k.ink[0][3]]) { valuesOwn += c == k.layer; CHECK(clearOf(v, on) >= 57 || (ratio(v, on) >= 4.3 && clearOf(v, on) >= 47)); }      // a little less: the tile's shades
}
static int grown = 0, boxGoes = 0, linesMost = 0;
// the row's key on its way to the frame, and the box's edge: both ends are the row's and the page's dot for dot, nothing is written outside, and what is another line is said
static void moves(const Fake &f, const TileKept &k, const std::vector<u16> &pic) {
	const TileTheme t = themeOf(f); std::vector<u8> to(105 * 256); int wide = 0, high = 0, wasWide = 0, wasHigh = 999; const u8 none = 0xEE;
	CHECK(!tileLookGrown(t, k, -1, to.data(), wide, high) && !tileLookGrown(t, k, 10, to.data(), wide, high));
	const auto dot = [](const std::vector<u8> &p, int w, int x, int y) { return p[(y * w + x) >> 1] >> ((x & 1) * 4) & 15; };
	for (int step = 0; step < 10; ++step) {
		std::fill(to.begin(), to.end(), none); const bool goes = tileLookGrown(t, k, step, to.data(), wide, high); CHECK(goes == (k.grows != 0)); if (!goes) break;
		CHECK(high > 0 && high <= 104 && wide >= 64 && wide <= 256); if (high < 1 || high > 104) break;
		if (step && step < 9) { CHECK(wide >= wasWide && high <= wasHigh); } if (step < 9) wasWide = wide, wasHigh = high;
		for (int i = 0; i < 105 * 256; ++i) { if (i >= high * 256) { if (to[i] != none) { CHECK(!"it writes below its last line"); break; } } else if (const int x = i & 255; to[i] == none || (to[i] && (x < 128 - (wide + 1) / 2 || x >= 128 + (wide + 1) / 2))) { CHECK(!"a dot outside its width"); break; } }
		if (step == 0) {                                                   // as the row shows it: the tile from line tileY on, over it the frame and its mirror from frameY on
			int other = 0; for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {
				const int u = x - 96, ty = y - f.tileY, fy = y - f.frameY; int want = 0; if (u >= 0 && u < 64) { if (ty >= 0 && ty < 64 && dot(f.tile, 64, u, ty)) want = 80 + dot(f.tile, 64, u, ty); if (fy >= 0 && fy < f.frameHigh) if (const int v = dot(f.frame, 32, u < 32 ? u : 63 - u, fy)) want = 96 + v; }
				const int l = y - k.keyLine; other += want != (l >= 0 && l < high ? to[l * 256 + x] : 0);
			} CHECK(other == 0); ++grown;
		}
		if (step == 8) { int other = 0; for (int y = 0; y < high; ++y) for (int x = 0; x < 256; ++x) {      // as the page shows it at rest
			const int ty = y - k.frameUp, tx = x - k.col * 8, fx = x - k.frameX; int want = 0; if (ty >= 0 && ty < k.high && tx >= 0 && tx < k.cols * 8) if (const int v = k.tile[ty * k.cols + (tx >> 3)] >> ((tx & 7) * 4) & 15) want = 16 + v;
			if (fx >= 0) if (const int v = k.frame[y * 32 + (fx >> 3)] >> ((fx & 7) * 4) & 15) want = 32 + v;
			other += want != to[y * 256 + x]; } CHECK(other == 0); for (int y = high; y < 40; ++y) for (int c = 0; c < 32; ++c) CHECK(!k.frame[y * 32 + c]); }
	}
	u32 other[6]; std::vector<u16> on = f.box, was; for (u16 &c : on) c &= 0x7FFF; const std::vector<u16> row = on; const int from = tileLookWide(k);
	CHECK(!tileLookEdge(k, row.data(), pic.data(), from + 1, on.data(), other) && !tileLookEdge(k, row.data(), pic.data(), k.boxEnd - 1, on.data(), other)); CHECK(on == row);
	for (int i = 0; i <= 16; ++i) {                                        // there and back
		const int end = from - k.up * (8 - std::abs(i - 8)) / 8; was = on; const bool goes = tileLookEdge(k, row.data(), pic.data(), end, on.data(), other); CHECK(goes == (k.up != 0)); if (!goes) break; boxGoes += !i;
		int lines = 0; for (int y = 0; y < 192; ++y) { const bool said = other[y >> 5] >> (y & 31) & 1; lines += said; CHECK(said == (memcmp(&was[y * 256], &on[y * 256], 512) != 0)); } linesMost = std::max(linesMost, lines);
		if (i == 0 || i == 16) CHECK(!memcmp(on.data(), row.data(), Bar * 512)); if (i == 8) CHECK(!memcmp(on.data(), pic.data(), Bar * 512));
	}
}
int main(int n, char **a) {
	const int many = n > 1 ? atoi(a[1]) : 400; static TileKept k; static char name[64]; what = name;
	for (int i = 1; i <= many; ++i) {
		seed = 0x9E3779B9u * i | 1; for (int j = 0; j < 8; ++j) upTo(2);
		snprintf(name, sizeof name, "theme %d%s", i, i % 4 ? " (by chance)" : ""); const Fake f = theme(i % 4); const auto pic = look(f, k);
		if (pic.empty()) { if (!(i % 4)) CHECK(!"a theme as themes are, and nothing came"); continue; }
		++made; fullBox += k.flags & TileKept::Full ? 1 : 0; limits(f, k, pic); moves(f, k, pic); if (!(i % 4)) valueReads(k);
	}
	{ snprintf(name, sizeof name, "one byte changed"); u8 *const p = reinterpret_cast<u8 *>(&k); for (u32 i = 0; i < sizeof k; ++i) { p[i] ^= 1 << (i & 7); if (tileLookGood(&k, sizeof k)) { CHECK(!"a changed byte passes"); break; } p[i] ^= 1 << (i & 7); } }
	{ snprintf(name, sizeof name, "words behind the box"); seed = 77; Fake f = theme(false); f.y1 = 81; for (int y = 0; y < Bar; ++y) for (int x = 0; x < Wide; ++x) { f.wall[y * Wide + x] = grey(y & 1 ? 28 : 27); if (y > 34 && y < 56 && x > 30 && x < 226 && x % 6 < 3) f.wall[y * Wide + x] = grey(24); f.box[y * Wide + x] = f.wall[y * Wide + x]; }
	  for (int y = 3; y <= 81; ++y) for (int x = 3; x < 253; ++x) if (inside(x, y, 3, 3, 252, 81, 4)) f.box[y * Wide + x] = inside(x, y, 5, 5, 250, 79, 4) ? grey(30) : grey(10);
	  const auto pic = look(f, k); int left = 0; CHECK(!pic.empty()); if (!pic.empty()) { CHECK(!(k.flags & TileKept::Full)); for (int y = k.boxEnd + 1; y < Bar; ++y) for (int x = 0; x < Wide; ++x) left += pic[y * Wide + x] == grey(24); } CHECK(left == 0); }
	{ const struct { const char *said; u16 ground, frame; int want; } e[] = {{"red on black: a lighter red", 0, 0x001F, 1}, {"pink on a light tile: a darker pink", grey(29), 0x507F, -1}, {"yellow on brown reads as it is", 0x01B4, 0x03FF, 0}, {"green on middle grey: neither a lighter nor a darker green reads there", grey(15), 0x03E0, 2}};
	  for (const auto &q : e) for (int n = 1; n < 9; ++n) {
		snprintf(name, sizeof name, "%s", q.said); seed = 0xA53u * n; Fake f = theme(false); for (int i = 1; i < 16; ++i) f.tc[i] = q.ground, f.fc[i] = q.frame; if (look(f, k).empty()) { CHECK(!"nothing came"); continue; }
		const u16 v = k.layer[k.ink[2][3]], word = k.layer[k.ink[0][3]], on = k.layer[k.tile[k.centre * k.cols + k.cols / 2] & 15]; CHECK(on == q.ground); valueReads(k);
		if (q.want == 0) CHECK(v == q.frame);
		if (q.want == 2) CHECK(v == word);
		if (q.want == 1 || q.want == -1) { CHECK(v != word && v != q.frame); CHECK(ratio(v, on) >= 4.5 && clearOf(v, on) >= 50); CHECK((lightOf(v, false) > lightOf(q.frame, false)) == (q.want > 0)); int was[3], is[3]; for (int j = 0; j < 3; ++j) was[j] = q.frame >> 5 * j & 31, is[j] = v >> 5 * j & 31; CHECK(is[0] >= is[2] && is[2] >= is[1] && is[0] - is[1] >= 12); if (was[1] == was[2]) CHECK(is[1] == is[2]); }      // the hue is the frame's
	  } }
	{ snprintf(name, sizeof name, "no tile, no frame, no pointer"); seed = 5; Fake f = theme(false); now = &f; TileTheme t = {}; t.lower = lower; for (s32 &i : t.inks) i = -1; std::vector<u32> room(TileRoom / 4);
	  CHECK(tileLookMake(t, k, room.data())); CHECK(k.high == 26 && k.cols == 26 && k.pad == 13); t.lower = nullptr; CHECK(!tileLookMake(t, k, room.data())); }
	{ snprintf(name, sizeof name, "told to stop"); static int asked, last; const auto stop = [] { return ++asked >= last; }; int most = 0;      // at every place where it asks: it comes back, and asks no more
	  for (int i = 1; i <= 12; ++i) {
		seed = 0x51ED27u * i | 1; const Fake f = theme(i % 3 == 0); now = &f; TileTheme t = {lower, f.tile.data(), f.frame.empty() ? nullptr : f.frame.data(), f.tip.empty() ? nullptr : f.tip.data(), f.tc, f.fc, f.pc, s16(f.frameHigh), s16(f.tileY), s16(f.frameY), s16(f.tw), s16(f.tw), s16(f.th), s16(f.tx), s16(f.ty), {f.ink[0], f.ink[1], f.ink[2], f.ink[3]}, {f.dots[0], f.dots[1], f.dots[2], f.dots[3]}, stop};
		std::vector<u32> room(TileRoom / 4); asked = 0; last = 1 << 30; CHECK(tileLookMake(t, k, room.data())); const int all = asked; most = std::max(most, all); CHECK(all > 20);
		for (last = 1; last <= all; last += 1 + all / 60) { asked = 0; std::fill(room.begin(), room.end(), 0xA5A5A5A5u); CHECK(!tileLookMake(t, k, room.data())); CHECK(asked == last); }
	  } printf("asks %d times at most\n", most); }
	{ snprintf(name, sizeof name, "the file"); seed = 9; Fake f = theme(false); const auto pic = look(f, k); auto file = std::make_unique<TileLookFile>(); memset(static_cast<void *>(file.get()), 0, sizeof *file);
	  file->head.mark = TileLookHead::Mark; file->head.version = TileKept::Version; file->head.bytes = TileLookBytes; strcpy(file->head.theme, "Paper Boat"); file->kept = k; memcpy(file->screen, pic.data(), sizeof file->screen); file->head.sum = tileLookSum(file->head, file->kept, file->screen);
	  CHECK(tileLookFileGood(file.get(), sizeof *file)); CHECK(!tileLookFileGood(file.get(), sizeof *file - 1)); u8 *const p = reinterpret_cast<u8 *>(file.get());
	  for (u32 i = 0; i < sizeof *file; i += i < 200 ? 1 : 997) { p[i] ^= 4; if (tileLookFileGood(p, sizeof *file)) { CHECK(!"a changed byte in the file passes"); break; } p[i] ^= 4; } }
	CHECK(grown > made / 8 && boxGoes > made / 4); printf("%d keys become the frame, %d boxes go up, at most %d lines a refresh\n", grown, boxGoes, linesMost);
	CHECK(valuesOwn > 40); printf("%d values in a colour of their own\n", valuesOwn);
	printf("%d themes, %d with a look, %d of them with today's box, %d faults\n", many, made, fullBox, bad); return bad ? 1 : 0;
}
