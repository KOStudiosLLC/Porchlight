// The large cover's page (coverPage.h).
#ifdef WIDE_TILES
#include "coverPage.h"
#include "common/homeGuestFixed.h"
#include "pageWords.h"
#include "../gameCase.h"
#include "../gameCaseDrawn.h"
#include "../language.h"
#include "../sound.h"
#include "../graphics/draw2d.h"
#include "../graphics/themeLook.h"
#include "../graphics/tilePageMenu.h"
#include "common/tonccpy.h"
#include <algorithm>
#include <new>
#ifdef HOME_GUEST
#include "../coverPieces.h"
#include "homeGuestRuntime.h"
#endif
extern u16 *colorTable;
CoverPage *coverWaits = nullptr; bool CoverPage::there = false;
#ifdef HOME_GUEST
volatile bool coverFrames = false;
#endif
namespace {
using Rect = PenWindow::Rect;
constexpr int Block = 64, Units = Block * Block * 2 / 128, Most = 8;   // sprites of 64 x 64, each a block of sprite memory of its own: what the row leaves is in pieces, and for all of them in one there is often no room
// The picture outlives its page by the way the page goes.
struct Picture { int room[Most] = {-1, -1, -1, -1, -1, -1, -1, -1}, x = 0, y = 0, cols = 0; enum : u8 { Waits, Stands, Goes } is = Waits; const u16 *from = nullptr; int wide = 0, high = 0; volatile bool anew = false; } pic;      // Waits: its page has not begun to come. anew: all of it goes out of `from` with the next scene, so that nobody sees half of one side and half of the other
int at(int k) { return (pic.room[k] + 1) & ~1; }              // a block begins on an even unit
u16 *dot(int x, int y) { return reinterpret_cast<u16 *>(d2RoomAt(at((y >> 6) * pic.cols + (x >> 6)))) + (y & 63) * Block + (x & 63); }
#ifdef HOME_GUEST
void alsoFrame(bool on) { coverFrames = on; }
bool spare(uint32_t bytes) { uint32_t left = 0; return hgHeapSpare(bytes, &left) && left >= 128 * 1024; }
#else
void frame();
void alsoFrame(bool on) { tilePageAlso = on ? frame : nullptr; }
bool spare(u32) { return true; }
#endif
void giveBack() { alsoFrame(false); for (int &r : pic.room) { if (r >= 0) d2RoomBack(r, Units + 1); r = -1; } }
void whole() { pic.anew = false; for (int y = 0; y < pic.high; ++y) for (int x = 0; x < pic.wide; x += Block) memcpy(dot(x, y), pic.from + y * pic.wide + x, std::min(Block, pic.wide - x) * 2); }
// In a scene: the picture, wherever its page is just now.
void frame() {
	const int by = TilePage::beside(pic.is == Picture::Goes);
	if (pic.is == Picture::Waits) { if (!by) return; pic.is = Picture::Stands; }
	if (by == TilePage::Away) { giveBack(); return; }
	for (int k = 0; k < 2 * pic.cols; ++k) d2OwnPicture(pic.x + by + k % pic.cols * Block, pic.y + k / pic.cols * Block, at(k));
}

struct Small { std::unique_ptr<u16[]> dots; FILE *file = nullptr; std::string of; int got = -1; } ahead[2];      // front and back. got: so many of its four pieces; -1: there is none
void ends(Small &a, int got) { if (a.file) fclose(a.file); a.file = nullptr; a.got = got; }
void forget(Small &a) { ends(a, -1); a.dots.reset(); a.of.clear(); }
}
#ifdef HOME_GUEST
void coverFrame() { frame(); }
#endif
bool coverAhead(const std::string &key, bool back) {
	constexpr int Piece = 128 * 32;
	Small &a = ahead[back];
	if (a.of != key) {
		if (!a.dots && spare(8 * Piece)) a.dots.reset(new (std::nothrow) u16[4 * Piece]);
#ifdef HOME_GUEST                                          // the scan above has all there is: the other side's is drawn, and is read again when that one is to come back
		if (Small &o = ahead[!back]; !a.dots && o.dots) { if (o.file) return false; a.dots = std::move(o.dots); forget(o); }
#endif
		ends(a, 0); a.of = key;
		if (!a.dots || !(a.file = gameCaseFaceFile(key.c_str(), back))) ends(a, -1);
	} else if (a.file) {
		if (fread(a.dots.get() + a.got * Piece, 2, Piece, a.file) != Piece) ends(a, -1);
		else if (++a.got == 4) ends(a, 4);
	}
#ifndef HOME_GUEST                                         // (Home draws no boxes: there it is what the menu left on the card)
	if (a.got < 0 && GameCaseDrawn::is(key.c_str())) {          // a program's own box, not on the card yet
		if (const u16 *const box = gameCaseFace(key.c_str(), back)) { a.dots.reset(new (std::nothrow) u16[4 * Piece]); if (a.dots) { tonccpy(a.dots.get(), box, 4 * Piece * 2); a.got = 4; } }
	}
#endif
	return !a.file;
}
void coverForget() { for (Small &a : ahead) forget(a); }

void CoverPage::drop() { u16 *const was = store; pic.anew = false; store = nullptr; asm volatile("" ::: "memory"); delete[] was; }      // (the interrupt asks for it)
// Room for a cover of this size. Without it the page is there all the same, only without the small one.
bool CoverPage::take() {
	const auto was = pic.room[0] >= 0 && store ? pic.is : Picture::Waits;
	drop(); giveBack(); laid = next = is = Rect();
	wide = map.w + 2 * Ring; high = map.h + 2 * Ring; pic.cols = (wide + Block - 1) / Block; static_assert(2 * ((Room.w + 2 * Ring + Block - 1) / Block) <= Most);
	u16 *const to = new (std::nothrow) u16[wide * high]();
	for (int k = 0; k < 2 * pic.cols; ++k) if (!to || (pic.room[k] = d2RoomTake(Units + 1, nullptr)) < 0) { giveBack(); delete[] to; return false; }
	pic.x = map.x - Ring; pic.y = map.y - Ring;
	if (const u16 *const base = d2BaseRowsAt()) for (int y = 2; y < map.h + 2; ++y) for (int x = y < map.h ? map.w : 2; x < map.w + 2; ++x) {      // its shadow on the theme's picture: two dots to the right and down
		const int sx = map.x + x, sy = map.y + y; const u16 c = base[((sy >> 6) * 4 + (sx >> 6)) * Block * Block + (sy & 63) * Block + (sx & 63)];
		to[(Ring + y) * wide + Ring + x] = (c >> 1 & 0x3DEF) + (c >> 3 & 0x0C63) + 0x8000;
	}
	draw(to);
	for (int y = 0; y < 2 * Block; ++y) for (int x = 0; x < pic.cols * Block; ++x) *dot(x, y) = x < wide && y < high ? to[y * wide + x] : 0;
	pic.is = was; asm volatile("" ::: "memory"); store = to; pic.from = to; pic.wide = wide; pic.high = high; anew = true; alsoFrame(true);
	return true;
}
// A dot is the middle of nine or more of those it stands for.
template <class Row> void CoverPage::fill(u16 *to, const Row &from, int w, int h) {
	const u32 across = (w << 16) / map.w, down = (h << 16) / map.h; const int step = w >= 4 * map.w ? 2 : 1;
	to += Ring * wide + Ring;
	for (int row = 0; row < map.h; ++row, to += wide) {
		const int y0 = row * down >> 16, y1 = std::max<int>(y0 + 1, (row + 1) * down >> 16);
		for (int x = 0; x < map.w; ++x) {
			const int x0 = x * across >> 16, x1 = std::max<int>(x0 + 1, (x + 1) * across >> 16); u32 r = 0, g = 0, b = 0, n = 0;
			for (int y = y0; y < y1; y += step) for (const u16 *const dots = from(y), *d = dots + x0; d < dots + x1; d += step) { const u32 c = *d; r += c & 31; g += c >> 5 & 31; b += c >> 10 & 31; ++n; }
			const u32 part = 65536 / n, half = 32768;
			to[x] = std::min<u32>((r * part + half) >> 16, 31) | std::min<u32>((g * part + half) >> 16, 31) << 5 | std::min<u32>((b * part + half) >> 16, 31) << 10 | 0x8000;
		}
	}
}
void CoverPage::draw(u16 *to) {
	const Small &a = ahead[side]; has = a.of == game && a.got == 4;
	if (has) fill(to, [&](int y) { return a.dots.get() + y * 128; }, 128, 128);
	for (int y = 0; y < map.h; ++y) for (u16 *d = to + (Ring + y) * wide + Ring, *const e = d + map.w; d < e; ++d)
		if (!has) *d = colorTable ? u16(colorTable[0x7FFF] | 0x8000) : u16(0xFFFF);
		else if (colorTable) *d = colorTable[*d & 0x7FFF] | 0x8000;      // the colour filter: a scan has gone through it as it was read
}
void CoverPage::refresh(const char *why) {
	TilePages::pass();
	error = why;
	if (!has && store && !TilePage::turning() && can(side) && ahead[side].got == 4) { turn(side); shown(); }
}
void CoverPage::shape(int w, int h) {
	const Rect m = PenWindow::mapIn(Room, w, h);
	if (std::abs(m.w - map.w) > 2 || std::abs(m.h - map.h) > 2) { map = m; take(); }      // (a dot or two of a scan of nearly the same shape do not show)
}
bool CoverPage::can(bool back) { return coverAhead(game, back); }
void CoverPage::turn(bool back) { side = back; if (store) { due = false; draw(store); pic.anew = true; } }
void CoverPage::made(CoverWhole in, int w, int h) {
	if (has || !store || !can(side)) return;
	due = false; HG_GUEST_VALUE(fill(store, [=](int y) { return in + y * w; }, w, h), fill(store, [&](int y) { return in.half(y); }, (w + 1) >> 1, (h + 1) >> 1));
	has = true; pic.anew = true; shown();
}
void CoverPage::part(const GameCover::View &v) {
	laid = PenWindow::windowOn(map, v);
	if (v.scale <= v.fitScale()) laid = Rect();              // all of it is seen
	else { laid.x += Ring - map.x; laid.y += Ring - map.y; }
}
void CoverPage::shown() { due = false; next = laid; asm volatile("" ::: "memory"); due = true; }
NavReaderMoves CoverPage::moves() { const int irq = enterCriticalSection(); const NavReaderMoves m = reader.moves(); leaveCriticalSection(irq); return m; }
void CoverPage::aboveIsBack() { laid = Rect(); shown(); done = true; }

bool CoverPage::opens(const TileLook &, int) {
	closes(); giveBack(); pic.is = Picture::Waits;
	const TileKept &k = *themeLook(); int often[16] = {}, most = 1, darkest = 1;                  // two lines of the frame's colour between a light and a dark one: on any cover one of them is seen
	const auto light = [&](int i) { const u16 c = k.ring[i]; return (c & 31) * 5 + (c >> 5 & 31) * 9 + (c >> 10 & 31) * 2; };      // 0 .. 496
	for (int i = 0; i < 40 * 32; ++i) for (u32 v = k.frame[i]; v; v >>= 4) ++often[v & 15];
	for (int i = 1; i < 16; ++i) if (often[i]) { if (often[i] > often[most]) most = i; if (!often[darkest] || light(i) < light(darkest)) darkest = i; }
	const bool pale = light(most) > 400;
	ink[0] = pale ? 0x8000 : 0xFFFF; ink[1] = ink[2] = k.ring[most] | 0x8000; ink[3] = pale ? 0x8000 : k.ring[darkest] | 0x8000;
	side = first; take(); coverWaits = this;
	return true;
}
void CoverPage::closes() {
	if (coverWaits == this) coverWaits = nullptr;
	forget(ahead[!first]);                                    // the next look begins with the other one
	if (!store) return;
	drop();
	if (TilePage::turning()) pic.is = Picture::Goes; else giveBack();
}
void CoverPage::box(TileBox &b) {
	b.does = flips ? u"\uE003 Flip  \uE004\uE005 Zoom" : u"\uE004\uE005 Zoom";
	if (error) { b.two = pageWords(error); if (!b.two.empty() && b.two.back() == u'.') b.two.pop_back(); }
}

// ------------------------------------------------------------------ the vertical blank
TileEvent CoverPage::keys(unsigned pad, unsigned fresh, int x, int y) {
	TileEvent e;
	reader.previous = pad & ~fresh; reader.sample(pad);          // what is new the page knows, also of the time it was on its way
	held = pad; penX = x; penY = y;
	if (fresh & KEY_B) leaving = true;
	if (done) { done = false; e.did = TileDid::Back; }
	return e;
}
void CoverPage::ring(const Rect &r, bool on) {
	if (!r.w) return;
	const auto put = [&](int x, int y, int k) { *dot(x, y) = on ? ink[k] : store[y * wide + x]; };
	for (int k = 0; k < Ring; ++k) {
		const int l = r.x - 1 - k, t = r.y - 1 - k, e = r.x + r.w + k, b = r.y + r.h + k;
		for (int x = l; x <= e; ++x) put(x, t, k), put(x, b, k);
		for (int y = t + 1; y < b; ++y) put(l, y, k), put(e, y, k);
	}
}
bool CoverPage::scene(TileScene &) {
	if (due && store) { if (pic.anew) whole(); ring(is, false); is = next; ring(is, true); }      // the picture and its ring in one refresh
	due = false;
	if (pic.is == Picture::Waits) { pic.is = Picture::Stands; anew = true; }      // it came without a way
	const bool changed = anew; anew = false;
	return changed;
}

namespace {
struct Sheet final : TileSheet {
	CoverPage page;
	Sheet(std::u16string t, std::u16string from, std::string key, unsigned sides) : page(std::move(key), sides) { title = std::move(t); name = std::move(from); back = pageWords(STR_BACK); counted = false; }
	int lines() override { return 0; }
	void line(int, TileLine &) override {}
	TileSelf *own() override { return &page; }
};
}
std::unique_ptr<TileSheet> coverSheet(std::u16string title, std::u16string from, std::string key, unsigned sides) { return std::unique_ptr<TileSheet>(new (std::nothrow) Sheet(std::move(title), std::move(from), std::move(key), sides)); }
#endif
