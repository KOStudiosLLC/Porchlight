// The upper screen of the large cover's page (coverAbove.h).
#ifdef WIDE_TILES
#define COVER_SLIDES                                          // coverPaint.h: its piece has the room
#include "coverAbove.h"
#include "common/homeGuestFixed.h"
#include "coverPage.h"
#include "pageLoop.h"
#include "../fileBrowse.h"
#include "../gameCase.h"
#include "../gameCaseDrawn.h"
#include "../gameCover.h"
#include "../gameCoverView.h"
#include "../gamePreview.h"
#include "../gameSfx.h"
#include "../coverPaint.h"
#include "../manualTiles.h"
#include "../navCatalogue.h"
#include "navGameIdentity.h"
#include "navOwnBox.h"
#include "../navRing.h"
#include "../navTrace.h"
#include "../penWindow.h"
#include "../previewMotion.h"
#include "../sound.h"
#include "../graphics/ThemeTextures.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include <nds.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <memory>
#include <new>
#include <unistd.h>
#include <utility>
#ifdef HOME_GUEST
#include "../coverPieces.h"
#include "../homeRoom.h"
#include "homeGuestRuntime.h"
namespace NavFolderPop { void *lend(size_t bytes); void giveBack(); }      // navFolderPop.h, whose drawing has names of its own
#endif
extern void bgOperations(bool);
extern "C" char *fake_heap_end;
extern volatile u32 vblankCount;
extern u16 *colorTable;
namespace {
using View = GameCover::View;
constexpr u32 Dots = 256 * 192, Piece = 8192, Keep = 256 * 1024;      // Keep: of the memory, for all else; Home has its own measure
constexpr int Late = 160, Rest = 20;                          // lines after the blank: a piece takes about 50, and as many are the menu's own; refreshes without a key before the other side is read
constexpr const char *Damaged = "This picture is damaged.";
u32 line() { return (REG_VCOUNT + 263 - 192) % 263; }
bool early(u32 began) { return vblankCount == began && line() < Late; }
#ifdef HOME_GUEST
// While the picture goes, what comes into it has to be read in the same refresh, and the drawing leaves little of that: as long as the last reads took still has to fit.
struct { u32 lines = 70, from = 0; bool fits(u32 began) const { return vblankCount == began && line() + lines < 256; } void begins() { from = vblankCount * 263 + line(); } void ends() { lines = std::clamp<u32>(vblankCount * 263 + line() - from, lines - 1, 160); } } reading;
#endif

FILE *scanFile(const std::string &key, bool back, int &width, int &height, const char *&error) {
	char path[128]; u8 h[32]; gameCoverPath(path, sizeof path, key, back);
	FILE *const f = fopen(path, "rb");
	if (!f) { error = "There's no picture of this side."; return nullptr; }
	setvbuf(f, nullptr, _IONBF, 0);                               // whole pieces, straight to their place
	if (fread(h, 1, 32, f) == 32 && !memcmp(h, "TWCI", 4) && h[4] == 1 && h[5] == int(back) && !memcmp(h + 8, NavGameIdentity::keptId(key.c_str()), 4)) {
		width = h[12] | h[13] << 8; height = h[14] | h[15] << 8;
		if (width && height && width <= 1024 && height <= 1024 && (h[16] | u32(h[17]) << 8 | u32(h[18]) << 16 | u32(h[19]) << 24) == u32(width) * height * 2) return f;
	}
	fclose(f); error = Damaged; return nullptr;
}
View firstView(int w, int h) { View v; v.reset(w, h); return v; }

#ifdef HOME_GUEST
#include "coverAboveHome.h"
#else
// The front as it is seen first: only the rows that are in it, and of them only what the screen holds.
struct Look {
	std::string of; bool back = false; FILE *file = nullptr; const char *error = nullptr;
	std::unique_ptr<u16[]> picture;                               // and behind it a piece as it comes from the card
	int width = 0, height = 0, row = 0, rows = 0;                 // so many of the scan's have been read, and so many are wanted
	void begins(const std::string &key, bool b) { if (of == key && back == b && (picture || error)) return; ends(); of = key; back = b; width = height = row = rows = 0; }
	void ends() { if (file) fclose(file); file = nullptr; error = nullptr; picture.reset(); of.clear(); }
	void takes(const u16 *dots, int w, int h) {                   // of a picture that is there already
		if (!picture) picture.reset(new (std::nothrow) u16[Dots]);
		if (!picture) { error = SCAN_NO_MEMORY_TEXT; return; }
		CoverPaint::Place none; CoverPaint::paint(dots, w, h, CoverPaint::Place::of(firstView(w, h)), picture.get(), none); width = w; height = h; row = rows = 1;
	}
	bool opened() const { return file; }
	bool ready() const { return picture && rows && row == rows; }
	bool wants() const { return !of.empty() && !error && !ready(); }
	void step() {
		if (!picture) { picture.reset(new (std::nothrow) u16[Dots + Piece / 2]); if (!picture) error = SCAN_NO_MEMORY_TEXT; return; }
		if (!file) {
			file = scanFile(of, back, width, height, error); if (!file) return;
			rows = std::min(height, 192); if (height < 192) std::fill_n(picture.get(), Dots, CoverPaint::Beside);
			return;
		}
		const int many = std::min<int>(rows - row, Piece / 2 / width); u16 *const dots = picture.get() + Dots;
		if (int(fread(dots, width * 2, many, file)) != many) { error = Damaged; fclose(file); file = nullptr; return; }
		ManualTiles::seen(dots, width * many, colorTable);
		const auto at = CoverPaint::Place::of(firstView(width, height));
		CoverPaint::part(dots - row * width, width, height, at, picture.get(), 0, 256, row - at.top, row - at.top + many); row += many;
	}
} look;
bool wanted = false;

// Where the scans lie: both in the room of the row's covers, or as much of them as there is memory for.
struct Room {
	u8 *lent = nullptr; u32 all = 0, used = 0, lacks = 0; bool asked = false;
	~Room() { if (lent) navRingReturnArt(); }
	static u32 left() { const struct mallinfo i = mallinfo(); const auto top = uintptr_t(sbrk(0)), end = uintptr_t(fake_heap_end); return u32(i.fordblks) + (end > top ? u32(end - top) : 0); }
	u16 *take(u32 bytes, bool &own, u32 &space) {                // space: what there is at that place. Of the row's room it is all that is left, for a larger side may come after this one
		constexpr u32 Usual = 768 * 690 * 2;                      // a scan as they are; the side that comes first may be the smaller one
		if (!asked) for (const u32 want : {2 * std::max(bytes, Usual), std::max(bytes, Usual), 2 * bytes, bytes}) if ((lent = navRingBorrowArt(want, &all))) break;
		asked = true; own = !lent || all - used < bytes;
		if (!own) { u8 *const at = lent + used; space = all - used; used += bytes; return reinterpret_cast<u16 *>(at); }
		if (left() < bytes + Keep) { lacks = bytes + Keep - left(); return nullptr; }
		space = bytes; return static_cast<u16 *>(malloc(bytes));
	}
};
CoverPaint::Place laid;                                      // what of the scan the upper screen holds; scale 0: something else
struct Scan {
	FILE *file = nullptr; u16 *dots = nullptr; bool own = false, none = false; const char *error = nullptr;      // none: no memory for it beside the other one
	std::unique_ptr<OwnBox::Reader> box;                          // of a program that brings its cover itself: a PNG (ownBox.h)
	int width = 0, height = 0; u32 has = 0, bytes = 0, space = 0; View view;
	~Scan() { ends(); }
	void ends() { box.reset(); if (file) fclose(file); file = nullptr; if (own) free(dots); dots = nullptr; has = bytes = space = 0; }
	bool whole() const { return bytes && has == bytes; }
	bool wants() const { return !error && !whole(); }
	bool holds(const View &v) const { const int rows = width ? has / 2 / width : 0; return rows && (rows == height || (v.y + v.halfHeight() + 255) >> 8 <= rows); }      // everything that view shows
	bool instead(Scan &other, u32 need) {                         // in the other side's room
		if (!other.dots || other.space < need) return false;
		dots = std::exchange(other.dots, nullptr); own = std::exchange(other.own, false); space = other.space; other.ends(); other.none = true; return true;
	}
	void begins(int w, int h) { width = w; height = h; bytes = w * h * 2; has = 0; }
	void ownStep(bool back, Room &room, Scan &other) {
		if (box) {
			const auto now = box->lines(4); const u32 line = width * 2, to = now == OwnBox::Now::Busy ? box->share(bytes) / line * line : bytes;
			if (now != OwnBox::Now::Busy) box.reset();
			if (now != OwnBox::Now::Busy && now != OwnBox::Now::Done) { error = Damaged; return; }
			ManualTiles::seen(dots + has / 2, (to - has) / 2, colorTable); has = to; return;
		}
		bool memory = true; int w = 0, h = 0; box.reset(new (std::nothrow) OwnBox::Reader);
		if (!box || !box->look(GameCaseDrawn::from(CURPOS)) || !box->size(back ? OwnBox::Side::Back : OwnBox::Side::Front, w, h, memory)) { error = !box || !memory ? SCAN_NO_MEMORY_TEXT : Damaged; box.reset(); return; }
		for (const bool half : {false, true}) {                       // half as wide and high where all of it has no room
			const int W = NavOwnBox::Whole::side(w, half), H = NavOwnBox::Whole::side(h, half);
			if (!none) dots = room.take(W * H * 2, own, space);
			if (!dots && !(none && instead(other, W * H * 2))) continue;
			if (W != width || H != height) { if (width) laid.scale = 0; view = firstView(W, H); }      // (read again after the other side had its room, it may be another size)
			begins(W, H); box->whole(dots, half); return;
		}
		box.reset(); if (none) error = SCAN_NO_MEMORY_TEXT; none = true;
	}
	void step(const std::string &key, bool back, Room &room, Scan &other) {
		if (GameCaseDrawn::is(key.c_str())) { ownStep(back, room, other); return; }
		if (!file && !width) { file = scanFile(key, back, width, height, error); if (file) view = firstView(width, height); return; }
		if (!dots) {
			if (!file && !(file = scanFile(key, back, width, height, error))) return;      // it gave its room to the other side
			if (!none) { dots = room.take(width * height * 2, own, space); if (!dots) { none = true; return; } }
			else if (!instead(other, width * height * 2)) { error = SCAN_NO_MEMORY_TEXT; return; }
			begins(width, height); return;
		}
		const u32 n = std::min(Piece, bytes - has);
		if (fread(reinterpret_cast<u8 *>(dots) + has, 1, n, file) != n) { error = Damaged; return; }
		ManualTiles::seen(dots + has / 2, n / 2, colorTable); has += n;
		if (has == bytes) { fclose(file); file = nullptr; }
	}
};
#endif
// One picture above, and in the same refresh what belongs to it below. `page`: null, that page is on its way already.
template <class Draw> void put(CoverPage *page, const Draw &draw) {
	const u32 pending = ThemeTextures::beginCompose();
	draw(tex().bgSubShadow());
	tex().queueBgSubCommit(); if (page) page->shown();
	ThemeTextures::endCompose(pending, 0, 192, false);
}
void goesOver(CoverPage *page, const u16 *from, const u16 *to) {
	const u32 began = vblankCount;
	for (bool on = true; on;) {
		const u32 age = vblankCount - began + 1; on = age < PreviewMotion::ExitFrames;
		put(page, [&](u16 *out) { if (on) PreviewMotion::fade(out, from, to, PreviewMotion::amount(age, PreviewMotion::ExitFrames)); else tonccpy(out, to, Dots * 2); });
		if (page) page->refresh(nullptr); else if (!TilePages::pass()) page = nullptr;
		bgOperations(true);
	}
	laid.scale = 0;
}
}
void coverLooks(const std::string &key, unsigned sides) { if (sides && !key.empty() && !GameCaseDrawn::is(key.c_str())) { look.begins(key, !(sides & 1)); wanted = true; } }
#ifdef HOME_GUEST                                              // the small cover as well: beside a manual there is no room for it, so it is read only while this line is the chosen one
void coverLooksOn(unsigned began) { if (wanted && TilePage::stands() && early(began) && coverAhead(look.of, look.back) && look.wants()) look.step(); }
void coverLooksAway() { wanted = false; look.ends(); coverForget(); }
#else
void coverLooksOn(unsigned began) { if (wanted && TilePage::stands() && look.wants() && early(began)) look.step(); }
void coverLooksAway() { wanted = false; look.ends(); }
#endif

bool coverAbove(CoverPage &page, void (*each)()) {
	const std::string game = page.game; const bool brings = HG_GUEST_VALUE(GameCaseDrawn::is(game.c_str()), false); bool side = page.first, up = false, whole = false; const char *error = nullptr;
	const u32 pressed = vblankCount; u32 came = 0, read[2] = {};
#ifdef HOME_GUEST                                              // no folder is on the stage now: its room, where there is one
	struct Stood { u16 *const lent = static_cast<u16 *>(NavFolderPop::lend(Dots * 2)); const std::unique_ptr<u16[]> own{lent ? nullptr : spare(Dots)}; ~Stood() { if (lent) NavFolderPop::giveBack(); } u16 *get() const { return lent ? lent : own.get(); } explicit operator bool() const { return get(); } } stood;
#else
	std::unique_ptr<u16[]> stood(new (std::nothrow) u16[Dots]);       // the upper screen without the cover
#endif
	Room room; Scan scan[2]; PenWindow::Pen pen; int panAge = 0, still = 0;
	if (brings) look.ends(); else look.begins(game, side);
	wanted = false;
	if (!stood) error = SCAN_NO_MEMORY_TEXT;
	if (brings) gameCasePausePaint(true);                         // the box stands still: unpacking takes nearly all of a refresh, and the case would have every second one
	const bool goesOn = gamePreviewOwnsTopScreen();
	if (!goesOn) { gamePreviewRelease(false, true); gameSfxRelease(); }     // a clip that is still being looked for does not come now
	for (u32 last = vblankCount;;) {
		const u32 began = vblankCount;
		page.refresh(error);
		if (each) each();
		if (page.left()) break;                                       // (its page is heard going)
		const int elapsed = std::clamp<int>(began - last, 1, 3); last = began;
		if (!up) {
			gameSfxService(); if (gamePreviewOwnsTopScreen()) gamePreviewTick();      // it goes on above
			if (error && stood && page.flips && page.asked() != side) {      // this side is damaged and Y was pressed: the other one
				side = !side; error = scan[side].error = nullptr; if (!brings) look.begins(game, side);
				page.turn(side); page.shown();
			}
			Scan &all = scan[side]; if (!error) error = brings && all.error ? all.error : look.error;
			for (bool one = true; !error && (brings ? all.wants() : look.wants()) && (one || early(began)); one = false) {
				if (!(brings ? all.width : look.opened()) && TilePage::turning()) break;      // to look for a file takes many refreshes: not while the page is on its way
#ifndef HOME_GUEST
				if (brings) all.step(game, side, room, scan[!side]); else
#endif
				look.step();
				snd().updateStream();
			}
#ifndef HOME_GUEST
			if (brings && all.width && all.holds(all.view) && !look.ready()) look.takes(all.dots, all.width, all.height);
#endif
			if (!error && look.ready()) {
				const bool clip = gamePreviewOwnsTopScreen(); const View v = firstView(look.width, look.height);
				gameCoverTakes(true); if (!brings) gameCasePausePaint(true);
				gameSfxRelease();
				page.shape(look.width, look.height); page.part(v);
				bool under = false;
				if (clip) {                                           // it stands until it is told to go. Under it lies the stage, whole again with its bar; the cover takes its place
					const bool stands = gamePreviewClipUp(); if (stands) gamePreviewReleaseHeld();      // (on its way in it is not held: what is under it is seen)
					gamePreviewRelease(true, true); under = stands && !gamePreviewOwnsTopScreen();
					if (under) { tonccpy(stood.get(), tex().bgSubShadow(), Dots * 2); put(&page, [&](u16 *out) { tonccpy(out, look.picture.get(), Dots * 2); }); }
					gamePreviewExitHold(0);
				}
				if (!under) {                                         // the box; or a still, which goes its own way first
					while (gamePreviewOwnsTopScreen()) { page.refresh(nullptr); bgOperations(true); }
					tonccpy(stood.get(), tex().bgSubShadow(), Dots * 2); goesOver(&page, stood.get(), look.picture.get());
				}
#ifdef HOME_GUEST
				all.takes(look);
#else
				if (!brings) { all.file = std::exchange(look.file, nullptr); all.width = look.width; all.height = look.height; fseek(all.file, 32, SEEK_SET); }
				all.view = v;
#endif
				up = true; laid.scale = 0; last = vblankCount; came = last - pressed;
				continue;
			}
			bgOperations(true); continue;
		}
		const bool asked = page.asked(); Scan &next = scan[asked]; [[maybe_unused]] Scan &other = scan[!asked];
		still = page.held || pen.moves ? 0 : still + 1;
#ifdef HOME_GUEST                                              // one side is there in pieces, the other one as a picture. They are read when this refresh's picture is drawn, for the reading goes on as long as anybody moves
		bool drew = false;
		if (asked != side) look.begins(game, asked);
		error = asked != side ? look.error : next.error;
		if (asked != side && !error && look.ready() && page.can(asked)) {
			Scan &goes = scan[side]; side = asked; pen.drop(); panAge = 0; page.turn(side); page.shape(look.width, look.height);
			put(&page, [&](u16 *out) { turns(look, goes, next, out); page.part(next.view); }); drew = true;
		}
#else
		if (next.wants()) for (bool one = next.file || !TilePage::turning();      // (no file is looked for while the page is on its way)
			 next.wants() && (one || early(began)); one = false) { next.step(game, asked, room, other); snd().updateStream(); }
		else if (page.flips && still > Rest && early(began) && page.can(!asked)) while (other.wants() && !other.none && early(began)) { other.step(game, !asked, room, next); snd().updateStream(); }
		for (const bool b : {false, true}) if (!read[b] && scan[b].whole()) read[b] = vblankCount - pressed;
		error = next.error;
		if (asked != side && !error && next.holds(next.view) && page.can(asked)) {      // both screens at once. Until then both stay with the other side
			side = asked; pen.drop(); panAge = 0; page.shape(next.width, next.height); page.turn(side); page.part(next.view); laid.scale = 0;
			put(&page, [&](u16 *out) { CoverPaint::paint(next.dots, next.width, next.height, CoverPaint::Place::of(next.view), out, laid); });
		}
#endif
		if (asked == side && next.holds(next.view)) {      // until then the keys wait
			if (next.whole()) page.made(HG_GUEST_VALUE(next.dots, *room.in), next.width, next.height);
			View &view = next.view; const View old = view; const NavReaderMoves moves = page.moves();
			whole |= moves.whole; if (whole && next.whole()) { view.fit(); whole = false; }
			panAge = moves.x || moves.y ? std::min(24, panAge + elapsed) : 0;
			const int speed = (3 + panAge / 6) * elapsed * 65536 / view.scale;
			view.x += moves.x * speed; view.y += moves.y * speed; view.scale += moves.z * elapsed * 8;
			if (moves.x || moves.y || moves.whole) pen.drop();        // the cross has it now
			view.clamp();
			pen.step(view, page.map, CoverPage::Free, page.held & KEY_TOUCH, page.penX, page.penY, elapsed);
			if (!next.holds(view)) view = old;                        // it has not been read as far as that yet
			if (old.x != view.x || old.y != view.y || old.scale != view.scale || (!laid.scale && next.holds(view)) || HG_GUEST_VALUE(false, next.better())) {
#ifdef HOME_GUEST
				page.part(view); put(&page, [&](u16 *out) { next.paint(out); }); drew = true;
#else
				page.part(view); put(&page, [&](u16 *out) { CoverPaint::paint(next.dots, next.width, next.height, CoverPaint::Place::of(view), out, laid); });
#endif
			}
		}
#ifdef HOME_GUEST
		const bool rests = page.flips && still > Rest && !next.wants() && page.can(!side); if (rests) look.begins(game, !side);
		for (bool one = !drew && (!TilePage::turning() || (asked == side && next.from)); one || reading.fits(began); one = false) {
			if (!((asked != side || rests) && look.wants()) && !(asked == side && next.wants())) break;
			reading.begins(); if ((asked != side || rests) && look.wants()) look.step(); else next.step(game, side, room);
			reading.ends(); snd().updateStream();
		}
		if (!read[side] && scan[side].whole()) read[side] = vblankCount - pressed;
#endif
		bgOperations(true);
	}
	page.aboveIsBack();                                          // from here on it may be gone
	if (navTrace()) {
		char note[128]; snprintf(note, sizeof note, "cover: above after %lu, front whole %lu, back %lu refreshes; %lu KB free, %lu short", (unsigned long)came, (unsigned long)read[0], (unsigned long)read[1], (unsigned long)(HG_GUEST_VALUE(Room::left(), mostLeft()) >> 10), HG_GUEST_VALUE((unsigned long)(room.lacks >> 10), (unsigned long)((room.in ? room.in->blocks : 0) * 1000 + room.lent)));
		navLogNote(note);
	}
	if (up) {
		tonccpy(look.picture.get(), tex().bgSubShadow(), Dots * 2); goesOver(nullptr, look.picture.get(), stood.get()); tex().drawTopImage(stood.get());
		gameCoverTakes(false);
	}
	if (up || brings) gameCasePausePaint(false);
	look.ends(); return up || !goesOn;
}
#endif
