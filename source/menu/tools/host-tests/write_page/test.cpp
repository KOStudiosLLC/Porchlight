// The keyboard, drawn (romsel_dsimenutheme/arm9/source/pages/writePage.cpp), in the page of wide tiles with the stand-ins of tile_page/test.cpp. Keys, letters and the chosen key
// are drawn here a second time in the plainest way. Every refresh has to show one whole picture the keyboard has had, never an older one than before, and the newest soon;
// a list and the keyboard go past each other; every small tile has an owner. The blank comes at any moment of the main loop's work.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <new>
#include <random>
#include <string>
#include <vector>
static int refuse = 0;                                     // the so-manyth memory that is asked for is not there
static bool none_() { return refuse && !--refuse; }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return none_() ? nullptr : ::operator new(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return none_() ? nullptr : ::operator new[](n); }
#define private public
#define main(...) listsMain(__VA_ARGS__)
#include "../tile_page/test.cpp"
#undef main
#define STRING(what, def) std::string STR_##what = def;
#include "../../../romsel_dsimenutheme/arm9/source/language.inl"
#undef STRING
#include "pages/writeName.cpp"
#include "pages/writePage.cpp"
#undef private
std::u16string pageWords(std::string_view t) { return std::u16string(t.begin(), t.end()); }
static int sounds[8]; void TileHost::sound(TileDid d) { ++sounds[int(d) & 7]; }
static void note();
bool TileHost::has(char16_t) { return true; }
const u8 *TileHost::filled() { note(); static u8 to[20]; for (int i = 0; i < 20; ++i) to[i] = i == 0 || i == 16 ? 0 : 100 + i; return to; }
typedef std::vector<u8> Dots;
struct Names : Source {
	std::vector<std::string> in = {"Animal Crossing - Wild World (USA).nds", "Cooking Mama.nds", "Cooking Mama 2.nds", "Harvest Moon DS Cute.nds"}, by = {"Mario Kart DS.nds", "Professor Layton and the Curious Village.nds", "Mario & Kirby", "Taken"};
	int inside() override { return in.size(); }
	std::string_view insideName(int i) override { return in[i]; }
	int beside() override { return by.size(); }
	std::string_view besideName(int i) override { return by[i]; }
	int wide(std::u16string_view s) override { int w = 0; for (char16_t c : s) w += letterWide(c, true); return w; }
};
static Start folder(const char *name) { Start s; s.name = name; s.usual = "Best Later Family Kids Farm Holiday"; s.whole = {"Nintendo DS"}; return s; }
static WriteSheet *board = nullptr; static std::string renamed; static bool cardNo = false;
static std::unique_ptr<WriteSheet> sheet(const char *old = "Old") {
	auto p = std::make_unique<WriteSheet>(std::make_unique<Names>(), folder(old), [](const std::string &n) { renamed = n; return cardNo ? pageWords(STR_RN_CANT) : std::u16string(); });
	p->title = pageWords(old); p->back = u"Back"; return p;
}
// ---- the plain picture of a key: its rows and columns out of the theme's tile, and what stands on it
static std::vector<u8> keyPlain(const Key &k, const Writer &w, bool letters, bool chosen) {
	std::vector<int> rows; for (int y = 0; y < theme.high; ++y) rows.push_back(y);
	const int less = theme.high - k.height(); int centre = theme.centre;
	if (less > 0) { centre -= less / 2; rows.erase(rows.begin() + centre, rows.begin() + centre + less); }
	for (int i = less; i < 0; ++i) rows.insert(rows.begin() + theme.centre + 1, theme.centre);
	int a = 999, b = -1; for (int x = 0; x < 208; ++x) for (int y = 0; y < theme.high; ++y) if (tileDot(x, y)) { a = std::min(a, x); b = std::max(b, x); }
	const int W = k.width(), H = k.height(); std::vector<u8> o(W * H);
	for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { const int v = tileDot(x < W / 2 ? a + x : b - (W - 1 - x), rows[y]); o[y * W + x] = u8(chosen && v ? 100 + v : v); }
	if (!letters) return o;
	const int g = chosen || w.usable(k) ? 0 : 3; const auto ink = [&](int v) { return u8(chosen ? 116 + v : theme.ink[g][v]); };
	const auto dot = [&](int x, int y, int v) { if (v && x >= 0 && x < W && y >= 0 && y < H) o[y * W + x] = ink(v); };
	const auto wide = [](const std::u16string &s, bool thin) { int n = 0; for (char16_t c : s) n += letterWide(c, thin); return n; };
	const auto say = [&](const std::u16string &s, bool thin, int x) { for (char16_t c : s) { for (int y = 0; y < 11; ++y) for (int i = 0; i < letterWide(c, thin); ++i) dot(x + i, centre - 5 + y, letterDot(c, thin, i, y)); x += letterWide(c, thin); } };
	const auto mid = [&](const std::u16string &s, bool thin) { say(s, thin, (W + 1 - wide(s, thin)) / 2); };
	const auto shape = [&](std::initializer_list<const char *> m, int x, int y) { for (const char *r : m) { for (int i = 0; r[i]; ++i) if (r[i] == '#') dot(x + i, y, 3); ++y; } };
	switch (k.kind) {
	case Kind::Letter: mid({k.letter}, false); break;
	case Kind::Form: if (k.letter) mid({k.letter}, false); else mid(u"é", true); break;
	case Kind::Signs: mid(w.signs() ? u"ABC" : u"123", true); break;
	case Kind::Erase: shape({"....#..........", "...##..........", "..#############", ".##############", "..#############", "...##..........", "....#.........."}, W / 2 - 7, centre - 3); break;
	case Kind::Done: shape({"..........#", ".........##", "........##.", "#......##..", "##....##...", ".##..##....", "..####.....", "...##......"}, W / 2 - 5, centre - 4); break;
	case Kind::Capital: shape({"...#...", "..###..", ".#####.", "#######", "..###..", "..###..", "..###.."}, W / 2 - 3, centre - 3); break;
	case Kind::Space: { const int r = wide(u"\uE005", true), x = W / 2 - (r + 20) / 2; say(u"\uE005", true, x); shape({"#.............#", "#.............#", "###############"}, x + r + 5, centre + 1); break; }
	case Kind::Word: { std::u16string t = w.word(k.col / k.wide); if (wide(t, true) > W - 8) { do t.pop_back(); while (wide(t + u"...", true) > W - 8); while (t.back() == u' ') t.pop_back(); t += u"..."; } mid(t, true); break; }
	}
	return o;
}
static Dots plainNow(const Writer &w, bool letters) {
	Dots o(192 * 256);
	for (Key k = w.at(0, 0); k.wide; k = w.next(k)) { const auto d = keyPlain(k, w, letters, false); for (int y = 0; y < k.height(); ++y) std::copy_n(d.begin() + y * k.width(), k.width(), o.begin() + (k.y() + y) * 256 + k.x()); }
	return o;
}
static Key chosenKey(const Writer &w) { Key k = w.at(w.row(), w.col()); for (Key p = w.at(0, 0); p.wide; p = w.next(p)) if (w.penOn(p)) return p; return k; }
static Dots hotSeen() {
	Dots o(192 * 256); const u8 *const p = reinterpret_cast<const u8 *>(vRoom[last.frameRoom]);
	for (int y = 0; y < 40 && last.frameY < 192; ++y) for (int x = 0; x < 256; ++x) {
		const int at = y < 32 ? (x >> 6) * 2048 + ((y >> 3) * 8 + (x >> 3 & 7)) * 64 + (y & 7) * 8 + (x & 7) : 8192 + (x >> 5) * 256 + (x >> 3 & 3) * 64 + (y & 7) * 8 + (x & 7);
		if (const int sx = theme.frameX + last.frameX + x, sy = last.frameY + y; p[at] && sx >= 0 && sx < 256 && sy < 192) o[sy * 256 + sx] = p[at];
	}
	return o;
}
// ---- what may be seen: the pictures since the one that was seen last
static std::deque<std::pair<u32, Dots>> layers; static std::deque<Writer> boards;      // boards: what each of the layers was drawn from
static std::deque<std::pair<u32, int>> hots;               // the chosen keys since the one that was seen last
static u32 layerLate = 0, hotLate = 0; static bool strict = true;
static struct { Dots before, beforeHot; std::vector<std::pair<int, Dots>> seen; } go_;
static void note() {                                       // called wherever something may be drawn: only what has changed is looked at
	static u32 was = 0; static bool bare = false; static const WriteSheet *of = nullptr; static int pen = 0;
	if (!board) { of = nullptr; return; }
	const Writer &w = board->writer; int p = 0, n = 0; for (Key k = w.at(0, 0); k.wide; k = w.next(k), ++n) if (w.penOn(k)) p = n + 1;
	if (of == board && was == w.change() && bare == board->page.bare && pen == p && !layers.empty() && !hots.empty()) return;
	of = board; was = w.change(); bare = board->page.bare; pen = p;
	if (Dots d = plainNow(w, !bare); layers.empty() || layers.back().second != d) { layers.push_back({refresh, std::move(d)}); boards.push_back(w); }
	if (const Key k = chosenKey(w); hots.empty() || hots.back().second != k.row * 16 + k.col) hots.push_back({refresh, k.row * 16 + k.col});
}
static u32 match(std::deque<std::pair<u32, Dots>> &all, const Dots &got, const char *what) {
	const WritePage &p = board->page; const bool rests = !p.rowsDue && !p.bandsDue && !p.mapDue && p.change == p.writer.change();      // then it is the newest, though one before may have looked the same
	size_t i = 0; if (rests && all.back().second == got) i = all.size() - 1; else while (i < all.size() && all[i].second != got) ++i;
	if (i == all.size()) { const Dots &w = all.back().second; int n = 0, at = 0; for (int k = 0; k < 192 * 256; ++k) if (got[k] != w[k]) { if (!n++) at = k; } CHECK(false, "%s: none of the last %d pictures; %d dots unlike the newest, first at %d, %d: %d, not %d", what, int(all.size()), n, at % 256, at / 256, got[at], w[at]); }
	all.erase(all.begin(), all.begin() + i);
	return all.size() > 1 ? refresh - all[1].first : 0;    // so long the next one has been waiting
}
// The chosen key lies on a key of the board as it is seen in this refresh, and says the same: its letter never changes before the others or after them.
static u32 hotRight() {
	const Dots got = hotSeen(); const Writer &w = boards.front(); int at = 0; while (at < 192 * 256 && !got[at]) ++at;
	Key k = w.at(0, 0); while (k.wide && !(at % 256 >= k.x() && at % 256 < k.x() + k.width() && at / 256 >= k.y() && at / 256 < k.y() + k.height())) k = w.next(k);
	CHECK(k.wide, "the chosen key lies at %d, %d, where the board has none", at % 256, at / 256);
	Dots want(192 * 256); const auto d = keyPlain(k, w, true, true); for (int y = 0; y < k.height(); ++y) std::copy_n(d.begin() + y * k.width(), k.width(), want.begin() + (k.y() + y) * 256 + k.x());
	if (got != want) { int n = 0, first = 0; for (int i = 0; i < 192 * 256; ++i) if (got[i] != want[i] && !n++) first = i; CHECK(false, "the chosen key, row %d, column %d, does not say what the board says there: %d dots, the first at %d, %d", k.row, k.col, n, first % 256, first / 256); }
	const int id = k.row * 16 + k.col; const WritePage &p = board->page; size_t i = 0;
	if (hots.back().second == id && !p.hotDue && !p.roomDue && !p.roomWith) i = hots.size() - 1; else while (i < hots.size() && hots[i].second != id) ++i;
	CHECK(i < hots.size(), "row %d, column %d has not been chosen lately", k.row, k.col);
	hots.erase(hots.begin(), hots.begin() + i); return hots.size() > 1 ? refresh - hots[1].first : 0;
}
static void look_() {
	const Dots got = layerNow();
	if (h->mv.on) { if (h->mv.at < 1) CHECK(got == go_.before, "what goes does not stand until it begins"); else go_.seen.push_back({h->mv.shift, got}); return; }
	if (!board) return;
	note();
	CHECK(last.pointer >= 192 && last.wordY >= 192, "the keyboard has a pointer or a word on its way");
	const size_t had = layers.size(); const u32 a = match(layers, got, "the keys"); boards.erase(boards.begin(), boards.begin() + (had - layers.size())); if (last.frameY < 192) hotLate = std::max(hotLate, hotRight());
	layerLate = std::max(layerLate, a); if (strict) CHECK(a < 12, "the keys are %u refreshes late", a);
}
static void rounds(int n) { for (int i = 0; i < n; ++i) { round_(); note(); } }
static void tap(unsigned k, int n = 2) { pad = k; rounds(n); pad = 0; rounds(2); }
static void begin(const char *name) { test = name; gone = nullptr; made = nullptr; board = nullptr; others = look_; boxHeld = false; vRight = 0; told.clear(); refresh = 0; pad = 0; since = 0; stoodMost = stoodSince = 0; layers.clear(); boards.clear(); hots.clear(); strict = true; watch = note; for (u32 &t : vTiles) t = dice(); for (vu16 &v : vMap) v = 0; for (int l = 0; l < 8; ++l) vTiles[l] = 0; }
static void counted() {
	std::map<int, int> users; int own = 0; const WritePage &p = board->page;
	if (p.kept) { for (int m = 0; m < 2; ++m) if (m == p.shown || p.old || p.copied) for (auto &b : p.kept->map[m]) for (u16 c : b) if (c) ++users[c & 1023];
		for (const auto &s : p.kept->small) if (s.users) { ++own; CHECK(users[s.tile] == int(s.users), "small tile %d has %d places, not %d", s.tile, users[s.tile], s.users); } CHECK(own == int(users.size()), "%d small tiles are used, %d are known", int(users.size()), own); }
	for (Slot &s : h->slots) if (s.own) for (auto &r : s.map) for (u16 m : r) own += (m & 1023) >= poolFirst;
	if (h->cutsTwo) own += 2 * theme.cols;
	if (h->joined) own += std::min(Joins, (Bar - theme.top) / theme.step + 2) * theme.cols;
	CHECK(own == int(tilesTaken()) && own + poolFree == Tiles - poolFirst, "%d small tiles have an owner, %u are taken, %d are free", own, tilesTaken(), poolFree);
}
static void still() { for (int n = 0; board->page.rowsDue || board->page.bandsDue || board->page.mapDue || board->page.old || board->page.hotDue || board->page.roomDue || board->page.roomWith || layers.size() > 1 || hots.size() > 1; ++n) { rounds(1); const WritePage &q = board->page; CHECK(n < 60, "it does not come to rest: rows %d, bands %x, map %d, old %d, chosen %d, its picture %d %d, %d pictures of the keys, %d chosen keys, copied %d, at %d, %d", q.rowsDue, q.bandsDue, int(q.mapDue), int(q.old), int(q.hotDue), int(q.roomDue), int(q.roomWith), int(layers.size()), int(hots.size()), int(q.copied), board->writer.row(), board->writer.col()); } counted(); }
static void opened(WriteSheet &p) { p.comes(); board = &p; CHECK(open(p, theme), "no memory"); note(); live = true; show(); rounds(4); still(); }
static void penOn(const Key &k, int n = 3) { penX = k.x() + k.width() / 2; penY = k.y() + k.height() / 2; pad = KEY_TOUCH; rounds(n); pad = 0; rounds(2); }
static Key keyOf(Kind kind) { const Writer &w = board->writer; Key k = w.at(0, 0); while (k.wide && k.kind != kind) k = w.next(k); CHECK(k.wide, "no such key"); return k; }

static void keysAll() {                                    // every key chosen once, with the pad and the pen; capitals, signs, words, the message
	begin("every key"); auto p = sheet(); opened(*p); layerLate = hotLate = 0; Writer &w = p->writer;
	{ const u32 was = p->page.signOf(WriteName::WordRow); char16_t &c = w.offers_[0].text[0]; CHECK(was, "no words are offered"); ++c; CHECK(p->page.signOf(WriteName::WordRow) != was, "another word on a key, and the row does not see it"); --c; }
	for (int row = 0; row < 3; ++row) for (int c = 0; c < 12; ++c) { tap(KEY_RIGHT); if (c == 11) tap(KEY_DOWN); }
	still(); tap(KEY_X); still(); tap(KEY_L); still(); tap(KEY_L); tap(KEY_X); still();
	CHECK(shownBox.pale && shownBox.caret && shownBox.one == u"Old" && shownBox.back == u"Back", "nothing is written yet, and the box says '%s'", plain(shownBox.one).c_str());
	for (const char c : std::string("TAKEN")) { Key k = w.at(0, 0); while (k.wide && !(k.kind == Kind::Letter && (k.letter & ~32) == c)) k = w.next(k); penOn(k); }
	still(); rounds(4); CHECK((shownBox.one == u"Taken" || shownBox.one == u"taken") && !shownBox.pale && shownBox.back == u"Erase" && shownBox.two == u"That name is taken", "the box says '%s', '%s', B: '%s'", plain(shownBox.one).c_str(), plain(shownBox.two).c_str(), plain(shownBox.back).c_str());
	penOn(keyOf(Kind::Letter)); still(); rounds(4); CHECK(shownBox.two.empty(), "still taken");
	for (int i = 0; i < 40; ++i) penOn(keyOf(Kind::Letter), 1);
	still(); rounds(4); CHECK(TileHost::wide(shownBox.one, true) <= 188 && shownBox.one.find(u"...") != std::u16string::npos, "the long name is not cut");
	pad = KEY_B; rounds(400); pad = 0; rounds(3); still(); CHECK(w.state() == Writer::Open && w.text().empty(), "held, B leaves");
	CHECK(countOf(TileDid::Back) == 0, "it left"); tap(KEY_B); rounds(3); CHECK(countOf(TileDid::Back) == 1 && countOf(TileDid::Key) == 0, "B does not leave");
	printf("  the chosen key at most %u refreshes late, all keys %u\n", hotLate, layerLate); CHECK(hotLate <= 2, "the chosen key is %u refreshes late", hotLate);
	stop(); CHECK(!p->page.kept, "memory is left");
}
static void finishes() {
	begin("done"); auto p = sheet(); opened(*p); penOn(keyOf(Kind::Letter)); tap(KEY_START); rounds(3); CHECK(countOf(TileDid::Key) == 1 && p->writer.name() == "Q", "START: %d, '%s'", countOf(TileDid::Key), p->writer.name().c_str());
	cardNo = true; CHECK(p->key(KEY_START, 0).way == TileGo::Stay && renamed == "Q", "the card said no, and the page goes; it was asked for '%s'", renamed.c_str()); cardNo = false; rounds(6); still(); CHECK(shownBox.two == pageWords(STR_RN_CANT), "the card said no, and the box says '%s'", plain(shownBox.two).c_str()); tap(KEY_START); rounds(3); CHECK(countOf(TileDid::Key) == 1, "the same name is asked for twice");
	penOn(keyOf(Kind::Letter)); tap(KEY_START); rounds(3); CHECK(countOf(TileDid::Key) == 2, "another name is not asked for"); CHECK(p->key(KEY_START, 0).way == TileGo::Back && renamed != "Q", "the card has the name, and the page stays"); stop();
}
// from a list to the keyboard and back: each refresh is what stood, so far to one side, and what comes, the same way behind it
static void turnTo(TileTable &t, WriteSheet *p, int line, int dir) {
	go_.before = layerNow(); go_.seen.clear(); WriteSheet *const was = board; board = nullptr; if (p) p->comes();
	Dots bareOld = go_.before;                             // a list that goes has no letters in the rows two tiles share: those are the new page's (tile_page/test.cpp, turnCheck)
	if (!was) for (int k = strip.first(); k < strip.end(); ++k) for (int y = 0; y < theme.high; ++y) if (const int top = theme.mid + k * theme.step - shownS, l = top + y; l >= theme.top && l < Bar && sharedRow(top + vDown, l + vDown)) for (int x = 0; x < 208; ++x) bareOld[l * 256 + 24 + x] = u8(tileDot(x, y));
	CHECK(turn(t, line, dir), "it does not turn"); if (!p) made = static_cast<Made *>(&t);
	const int real = h->mv.dir; int n = 0; while (turning()) { round_(); CHECK(++n < 80, "the turn does not end: refresh %d, written %d", int(h->mv.at), int(h->mv.have)); }
	if (p && real) CHECK(last.frameY < 192, "the board stands, and no key is lit");
	if (p) { board = p; layers.clear(); boards.clear(); hots.clear(); }
	const Dots after = layerNow(); if (real) CHECK(go_.seen.size() >= 10, "only %d refreshes of it", int(go_.seen.size()));
	for (size_t f = 0; f < go_.seen.size(); ++f) for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) {
		const int by = go_.seen[f].first, a = x + by, b = a - real * 304, got = go_.seen[f].second[y * 256 + x], one = a >= 0 && a < 256 ? go_.before[y * 256 + a] : 0, two = b >= 0 && b < 256 ? after[y * 256 + b] : 0;
		if (real < 0 && a >= (was ? 208 : 232 - 24) && a < (was ? 248 : 232)) continue;       // the edge that has left on one side and is taken away
		if (real > 0 && a >= (was ? 8 : 24) && a < 48) continue;
		CHECK(got == (one ? one : two) || (one && got == bareOld[y * 256 + a]) || (!two && !one && !got) || (f == 0 && real > 0 && !got && !one), "refresh %d of the turn (%d, %d dots): the layer at %d, %d shows %d, not %d or %d", int(f) + 1, real, by, x, y, got, one, two);
	}
	// the keys may arrive without their letters
	if (p) { if (after != plainNow(p->writer, true)) layers.push_back({refresh, plainNow(p->writer, false)}), boards.push_back(p->writer); note(); rounds(6); still(); CHECK(!p->page.bare, "the letters do not come: %d small tiles are free", poolFree); }
	else {                                                 // the list is a list again, with its own frame: tile_page/test.cpp looks at every refresh
		others = nullptr; made->drawn.clear(); made->narrow = thin; for (int i = 0; i < 6; ++i) round_(); if (made->n) { press(KEY_DOWN); settleDown(); press(KEY_UP); settleDown(); press(KEY_UP); settleDown(); } others = look_;
	}
	pad = 0; told.clear();
}
static void turnsAll() {
	for (int n : {1, 4, 6, 12, 80}) for (int s = 0; s < 2; ++s) for (int dir : {1, 0}) {
		begin("a list, the keyboard, the list"); Made list(n); made = &list; others = nullptr; CHECK(open(list, theme), "no memory"); list.narrow = thin; live = true; show(); for (int i = 0; i < 4; ++i) round_(); others = look_;
		for (int i = 0; s && i < n / 2; ++i) { others = nullptr; press(KEY_DOWN); settleDown(); others = look_; }
		auto p = sheet(); const int at = TilePage::line(); turnTo(*p, p.get(), 0, dir); tap(KEY_RIGHT); penOn(keyOf(Kind::Letter)); still();
		turnTo(list, nullptr, at, -dir); auto q = sheet("Mario"); turnTo(*q, q.get(), 0, dir); Made say(0); board = q.get(); stop(); CHECK(!q->page.kept && !p->page.kept, "memory is left");
	}
	begin("no memory for it"); Made list(6); made = &list; others = nullptr; CHECK(open(list, theme), "no memory"); live = true; show(); for (int i = 0; i < 4; ++i) round_();
	for (int k : {2, 1}) { auto p = sheet(); refuse = k; const bool did = turn(*p, 0, 1); refuse = 0; if (did) continue; for (int i = 0; i < 6; ++i) round_(); press(KEY_DOWN); settleDown(); break; }
	stop();
}
static void wildKeys(int seed) {                           // anything, at any moment; now and then nearly no small tiles
	begin("anything"); dice.seed(seed); auto p = sheet(seed & 1 ? "Mario & Kirby" : "Old"); strict = false; opened(*p); chance = true; boxBusy = true;
	std::vector<int> held;
	for (int i = 0; i < 260; ++i) {
		static const unsigned keys[] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_A, KEY_A, KEY_X, KEY_Y, KEY_L, KEY_R, KEY_B, KEY_TOUCH, KEY_TOUCH, 0};
		pad = keys[roll(14)]; if (pad == KEY_B && p->writer.text().empty()) pad = 0;
		if (pad == KEY_TOUCH) { penX = roll(256); penY = 44 + roll(126); }
		gapMost = 1 + roll(60); for (int k = roll(6) ? 1 + roll(3) : 30; k--;) { round_(1); note(); if (p->writer.state() != Writer::Open) p->writer.refused(); if (p->writer.text().empty() && pad == KEY_B) pad = 0; }
		if (roll(3)) { pad = 0; round_(1); note(); }
		if (!roll(12)) { if (held.empty()) while (left() > 330) held.push_back(take()); else { for (int t : held) give(t); held.clear(); } }
	}
	for (int t : held) give(t);
	pad = 0; chance = false; boxBusy = false; gapMost = 0; rounds(8); still(); stop();
}
int main(int argc, char **argv) {
	const int looks[][5] = {{26, 30, 49, 42, 4}, {22, 25, 95, 91, 3}, {23, 27, 62, 57, 4}, {20, 21, 99, 97, 3}, {28, 31, 49, 42, 4}};
	int seed = argc > 1 ? atoi(argv[1]) : 0;
	for (const auto &l : looks) {
		dress(l[0], l[1], l[2], l[3], l[4]); printf("tiles of %d under a box of %d\n", l[0], l[3]); fflush(stdout);
		keysAll(); finishes(); turnsAll(); for (int s = 0; s < 4; ++s) wildKeys(++seed);
	}
	printf("ok\n");
	return 0;
}
