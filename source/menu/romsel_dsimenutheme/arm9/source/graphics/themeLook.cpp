// The theme's look for pages of wide tiles (themeLook.h).
#ifdef WIDE_TILES
#include "themeLook.h"
#include "FontGraphic.h"
#include "ThemeConfig.h"
#include "ThemeTextures.h"
#include "navFooterBar.h"
#include "themePack.h"
#include "themePackIo.h"
#include "themeCopyFile.h"
#include "../coldPages.h"
#include "../navCatalogue.h"
#include "../navTrace.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <memory>

extern FontGraphic *smallFont;
namespace {
struct Front { TileLookHead head; TileKept kept; };       // what the menu itself reads of the file
Front *front = nullptr;
bool ready = false;
u16 tileColours[16], frameColours[16], tipColours[16];
TileTheme theme;
u32 key[2];

std::string path(const char *name) { return std::string(sys().isRunFromSD() ? "sd:" : "fat:") + "/_nds/TWiLightMenu/extras/" + name; }
// copyBottomBg() without the colours of the words that stand on the bar now; in three pieces, 0 .. 2, the last one is the bar
void lowerPart(int which, u16 *to, int piece) {
	const Texture &t = *tex().lowerPicture(which); const bool paletted = t.type() == TextureType::PalettedGrf || t.type() == TextureType::PalettedBmp; static u16 ink;
	if (piece == 2) nav_footer_bar(to, tc().fontPaletteTitlebox4(), which != 1, &ink);
	else if (paletted && t.bytes() && t.palette() && t.texWidth() == 256 && t.texHeight() == 192) {      // two dots at once
		const u16 *const c = t.palette(); u32 two[256]; for (int i = 0; i < 256; ++i) two[i] = c[i & 15] | c[i >> 4] << 16;
		const u8 *from = t.bytes() + piece * 12288; u32 *at = reinterpret_cast<u32 *>(to + piece * 24576);
		for (int i = 0; i < 3072; ++i, from += 4, at += 4) { const u32 a = two[from[0]], b = two[from[1]], d = two[from[2]], e = two[from[3]]; at[0] = a; at[1] = b; at[2] = d; at[3] = e; }
		asm volatile("" ::: "memory");
	} else if ((t.type() == TextureType::Bmp || t.type() == TextureType::Png) && t.texLength() == 49152) tonccpy(to + piece * 24576, t.texture() + piece * 24576, 49152);
	else if (!piece) t.copy(to, false);
}
void lower(int which, u16 *to) { for (int i = 0; i < 3; ++i) lowerPart(which, to, i); }
void strengths(u32 (&dots)[4]) {                          // of the theme's small letters: how many dots of each strength, 1 .. 3
	memset(dots, 0, sizeof dots);
	std::unique_ptr<u8[]> rows(new (std::nothrow) u8[256 * 24]); if (!rows) return;
	for (const char16_t *const part : {u"ABCDEHLMNRST", u"abcdehlmnorstu"}) {
		memset(rows.get(), 0, 256 * 24);
		u8 *const was = FontGraphic::textBuf[0]; const bool touched = FontGraphic::textTouched[0];
		FontGraphic::textBuf[0] = rows.get();             // drawn there, and nobody is shown it
		if (smallFont->height() <= 24) smallFont->print(0, 0, false, part, Alignment::left, FontPalette(0));
		FontGraphic::textBuf[0] = was; FontGraphic::textTouched[0] = touched;
		for (int i = 0; i < 256 * 24; ++i) ++dots[rows[i] & 3];
	}
	dots[0] = 0;
}
bool colours(const Texture *t, u16 (&to)[16]) {
	memset(to, 0, sizeof to); if (!t || !t->palette() || !t->bytes() || t->paletteLength() > 16 || (t->texWidth() & 1)) return false;
	for (int i = 1; i < t->paletteLength(); ++i) to[i] = t->palette()[i] & 0x7FFF;
	return true;
}
ThemePack::Sum sum;
void sumOf(int which) {                                   // of one of the two pictures
	const Texture *const t = tex().lowerPicture(which); const bool paletted = t->palette();
	sum.word(u32(t->type())); sum.word(t->texWidth() | t->texHeight() << 16);
	if (paletted && t->type() != TextureType::CompressedGrf) sum.bytes(t->palette(), t->paletteLength() * 2);
	if (t->texture()) sum.bytes(t->texture(), t->type() == TextureType::CompressedGrf ? t->texCmpLength() & ~1u : t->texLength() * 2);
	const u64 v = sum.value(); key[0] = v; key[1] = v >> 32;
}
// Everything it is made from, and the sum of it: the pictures come after it, sumOf(1), sumOf(2).
bool gather() {
	const Texture *const box = tex().boxTexture(), *const frame = tex().selectBorderTexture(), *const tip = tex().bubbleTexture(), *const plain = tex().lowerPicture(1), *const with = tex().lowerPicture(2);
	if (ms().theme != TWLSettings::EThemeDSi || ms().macroMode || !plain || !with || !smallFont) return false;
	theme = TileTheme(); theme.lower = lower; theme.tileColours = tileColours; theme.frameColours = frameColours; theme.tipColours = tipColours;
	if (colours(box, tileColours) && box->texWidth() == 64 && box->texHeight() >= 64) theme.tile = box->bytes();
	if (colours(frame, frameColours) && frame->texWidth() == 32) theme.frame = frame->bytes(), theme.frameHigh = std::min<int>(80, frame->texHeight());
	if (colours(tip, tipColours)) theme.tip = tip->bytes(), theme.tipStride = tip->texWidth(), theme.tipWide = std::min<int>(tip->texWidth(), tc().bubbleTipSpriteW()), theme.tipHigh = std::min<int>(tip->texHeight(), tc().bubbleTipSpriteH());
	theme.tileY = tc().titleboxRenderY(); theme.frameY = tc().startBorderRenderY(); theme.tipX = tc().bubbleTipRenderX(); theme.tipY = tc().bubbleTipRenderY();
	const u16 inks[4] = {tc().fontPalette4(), tc().fontPaletteTitlebox4(), tc().fontPaletteOverlay4(), tc().fontPaletteDialog4()};
	for (int i = 0; i < 4; ++i) theme.inks[i] = (inks[i] & 0x7FFF) == 0x2108 ? -1 : inks[i] & 0x7FFF;     // that grey is what the menu takes where a theme says nothing (ThemeConfig.cpp)
	strengths(theme.letterDots);
	ThemePack::Sum &s = sum = ThemePack::Sum();
	s.word(TileKept::Version); s.word(sizeof(TileKept)); s.word(sizeof(TileLookHead));
	const s16 places[] = {theme.frameHigh, theme.tileY, theme.frameY, theme.tipStride, theme.tipWide, theme.tipHigh, theme.tipX, theme.tipY};
	s.bytes(places, sizeof places); s.bytes(theme.inks, sizeof theme.inks); s.bytes(theme.letterDots, sizeof theme.letterDots);
	s.bytes(tileColours, 32); s.bytes(frameColours, 32); s.bytes(tipColours, 32);
	if (theme.tile) s.bytes(theme.tile, 2048);
	if (theme.frame) s.bytes(theme.frame, 16 * theme.frameHigh);
	if (theme.tip) s.bytes(theme.tip, theme.tipStride / 2 * theme.tipHigh);
	return true;
}
bool readFront(bool anyKey = false) {                     // anyKey: of this theme by its name, whatever it was worked out from
	FILE *const f = fopen(path("look.bin").c_str(), "rb"); if (!f) return false;
	setvbuf(f, NULL, _IONBF, 0); const bool got = fread(front, 1, sizeof *front, f) == sizeof *front; fclose(f);
	const TileLookHead &h = front->head;
	return got && h.mark == TileLookHead::Mark && h.version == TileKept::Version && h.bytes == TileLookBytes && (anyKey ? !strncmp(h.theme, ms().dsi_theme.c_str(), sizeof h.theme - 1) : h.key[0] == key[0] && h.key[1] == key[1]) && tileLookGood(&front->kept, sizeof front->kept);
}
bool place() { return front || (front = static_cast<Front *>(memalign(32, sizeof *front))); }
} // namespace

const TileKept *themeLook() { return ready ? &front->kept : nullptr; }
const TileTheme &themeLookTheme() { return theme; }
void themeLookBox(const TileKept &k, u16 *to, u16 *room) { TileTheme t = {}; t.lower = [](int which, u16 *p) { tex().copyBottomBg(which, p); }; tileLookBox(t, k, to, room); }

#ifdef HOME_GUEST
bool themeLookHomeMake(const TileTheme &, TileKept &to, void *room);      // themeLookHome.cpp
void homeSoundService();
bool navInputPending(); bool menuHomeAsideDue(); bool quickSwapWanted();
bool themeLookYields() { return navInputPending() || menuHomeAsideDue() || quickSwapWanted(); }
namespace {
// Another theme was chosen over the game (Settings from here), and the menu has not been in it yet: the card has the look of the one before. Worked out as the menu does it,
// for this visit; the card gets it from the menu. Half a second, so a Home that is built anew for a change has it before its screens are lit (fileBrowse.cpp).
volatile bool worked, leaves; bool mayWait;      // leaves: a key or a tap wants this thread, and the work is left for the next quiet moment (it was half a second in which nothing answered)
int makes(void *room) { ready = themeLookHomeMake(theme, front->kept, room); worked = true; return 0; }
void made() {
	constexpr u32 Stack = 16384;
	const std::unique_ptr<u8, decltype(&free)> room(static_cast<u8 *>(memalign(32, TileRoom)), free), stack(static_cast<u8 *>(memalign(32, Stack)), free);
	const ColdPlaceTwoFor place(true, ColdPageLook);      // and afterwards what stood there is read again
	if (!room || !stack || !place.on || !coldPageInstead(ColdPageLook)) return;      // then today's list
	for (int which = 1; which <= 2; ++which) lower(which, tileLookPicture(room.get(), which));
	theme.lower = [](int, u16 *) {};                      // both lie where they are wanted
	theme.stop = [] { return bool(leaves); };
	worked = false;
	Thread worker; threadPrepare(&worker, makes, room.get(), stack.get() + Stack, MAIN_THREAD_PRIO + 8);
	threadAttachLocalStorage(&worker, nullptr); threadStart(&worker);
	while (!worked) { swiWaitForVBlank(); homeSoundService(); if (mayWait && themeLookYields()) leaves = true; }      // the music goes on
	threadJoin(&worker);
	theme.lower = lower; theme.stop = nullptr;
}
}
static u8 at = 0;
static bool lookStep(bool now) {                          // what the menu has left on the card, once. now: a page waits for it
	switch (at) {
	case 0: at = place() && gather() ? 1 : 4; return true;
	case 1: case 2: sumOf(at++); return true;
	case 3: leaves = false; mayWait = !now; ready = readFront(); if (!ready) made(); if (leaves && !ready) return true; ++at; if (!ready) ready = readFront(true); return true;      // (no room to work it out: the last one of this theme, rather than none)
	}
	return false;
}
bool themeLookStep() { return lookStep(false); }
const TileKept *themeLookNow() { if (!ready && at > 3) at = 0; while (lookStep(true)) {} return themeLook(); }      // (there may be room by now)
#else
#ifdef TILE_COUNTS
LookCount lookCount;
extern "C" char *fake_heap_end;
#define COUNT(...) __VA_ARGS__
#else
#define COUNT(...)
#endif
namespace {
enum class At : u8 { Begin, SumPlain, SumWith, Read, Room, Plain, With, Works, Put, Rests } at = At::Begin; int piece = 0;
constexpr u32 Stack = 16384, Piece = 16384, Before = 4 + sizeof(Front);       // in front of the lower screen, so that the file lies in one piece
static_assert(Before % 8 == 0);
u8 *block = nullptr, *room = nullptr, *stack = nullptr; Thread worker; bool running = false, made = false, lent = false; volatile bool done = false, leave = false; ThemeCopyFile file;

COUNT(void heapNote() {
	const auto i = mallinfo(); const auto top = reinterpret_cast<uintptr_t>(sbrk(0)), end = reinterpret_cast<uintptr_t>(fake_heap_end); const u32 h = u32(i.fordblks) + (end > top ? u32(end - top) : 0);
	if (!room) lookCount.heapBefore = h;
	else if (!lookCount.heapLeast || h < lookCount.heapLeast) lookCount.heapLeast = h;
})
int below(void *) {
	COUNT(const u32 from = navTicks();)
	theme.stop = [] { return bool(leave); }; made = tileLookMake(theme, front->kept, room);
	COUNT(lookCount.thread = navTicks() - from;)
	if (made) {
		u16 *const picture = tileLookPicture(room, 1);        // as such a page has it
		for (int i = 0; i < 256 * 192; ++i) picture[i] |= BIT(15);
		TileLookHead &h = front->head; memset(&h, 0, sizeof h); h.mark = TileLookHead::Mark; h.version = TileKept::Version; h.bytes = TileLookBytes; h.key[0] = key[0]; h.key[1] = key[1];
		strncpy(h.theme, ms().dsi_theme.c_str(), sizeof h.theme - 1);
		h.sum = tileLookSum(h, front->kept, picture); memcpy(block + 4, front, sizeof *front);
	}
	done = true; return 0;
}
void roomBack() {
	if (FILE *const f = file.leave()) fclose(f);          // its first sector is not there yet: nobody takes it for whole
	free(block); block = room = nullptr; free(stack); stack = nullptr;
}
void joined() {                                           // the thread is through
	threadJoin(&worker); running = false; ready = made;
	COUNT(u32 n = 0; while (n < Stack && stack[n] == 0xA5) ++n; lookCount.stackLeft = n;)
}
void taken() {
	joined();
	COUNT(if (made) lookCount.until = navTicks();)
	if (made) if (u8 *const less = static_cast<u8 *>(realloc(block, 4 + TileLookBytes))) block = less, room = block + Before;      // only the file is still wanted, and it may have to wait for a quiet moment
	free(stack); stack = nullptr; at = made ? At::Put : At::Rests; if (made) file.begin(path("look.bin"), block + 4, TileLookBytes); else roomBack();
}
void step(bool waits, bool quiet) {
	switch (at) {
	case At::Begin: { COUNT(const u32 t = navTicks();) at = place() && gather() ? At::SumPlain : At::Rests; COUNT(lookCount.from = t; lookCount.sum = navTicks() - t; memcpy(lookCount.letters, theme.letterDots, 16);) return; }
	case At::SumPlain: case At::SumWith: { COUNT(const u32 t = navTicks();) const bool first = at == At::SumPlain; sumOf(first ? 1 : 2); at = first ? At::SumWith : At::Read; COUNT(lookCount.sum += navTicks() - t; memcpy(lookCount.key, key, 8);) return; }
	case At::Read: { COUNT(const u32 t = navTicks();) ready = readFront(); at = ready ? At::Rests : At::Room; COUNT(lookCount.read = navTicks() - t; lookCount.reads += ready; if (ready) lookCount.until = navTicks();) return; }
	case At::Room:
		COUNT(heapNote();)
		if (!block && (block = static_cast<u8 *>(themePackTry(Before + TileRoom)))) room = block + Before;
		if (room && !stack) stack = static_cast<u8 *>(themePackTry(Stack));
		if (room && stack) { COUNT(heapNote(); memset(stack, 0xA5, Stack);) at = At::Plain; piece = 0; return; }
		roomBack(); if (!quiet) return;                       // beside a clip nobody gives way for it: again with the next step
		if (lent || !(lent = true) || !navStoreLends()) at = At::Rests;       // the covers give way, once; or a page asks again
		return;
	case At::Plain: { COUNT(const u32 t = navTicks();) lowerPart(1, tileLookPicture(room, 1), piece); COUNT(lookCount.picture[0] = piece ? std::max(lookCount.picture[0], navTicks() - t) : navTicks() - t;) if (++piece == 3) at = At::With, piece = 0; return; }
	case At::With: {
		COUNT(const u32 t = navTicks();) lowerPart(2, tileLookPicture(room, 2), piece); COUNT(lookCount.picture[1] = piece ? std::max(lookCount.picture[1], navTicks() - t) : navTicks() - t;)
		if (++piece < 3) return;
		theme.lower = [](int, u16 *) {};                  // both lie where they are wanted
		done = made = leave = false; running = true; at = At::Works;
		threadPrepare(&worker, below, nullptr, stack + Stack, MAIN_THREAD_PRIO + 8);    // it runs only while the menu's own thread waits
		threadAttachLocalStorage(&worker, nullptr); threadStart(&worker); return;
	}
	case At::Works: if (done || waits) taken(); return;
	case At::Put: if (!quiet) return; else {                                       // written once, for the next start, for Home and for the programs that know no themes. No room on the card: then not
		COUNT(const u32 t = navTicks();) const auto is = file.step(Piece); if (is != ThemeCopyFile::Is::Works) { roomBack(); at = At::Rests; }
		COUNT(lookCount.puts += is == ThemeCopyFile::Is::There; lookCount.put += navTicks() - t; lookCount.putMost = std::max(lookCount.putMost, navTicks() - t);) return;
	}
	case At::Rests: return;
	}
}
} // namespace
void themeLookStep(bool quiet) { COUNT(const u32 t = navTicks(), was = u32(at);) step(false, quiet); COUNT(lookCount.state = u32(at); if (was < 10) lookCount.longest[was] = std::max(lookCount.longest[was], navTicks() - t);) }
void themeLookSettleNow() { while (at == At::Put) step(true, true); }
bool themeLookRests() { return at == At::Rests; }
const TileKept *themeLookNow() {
	if (!ready && at == At::Rests) at = At::Begin, lent = false;
	while (!ready && at != At::Rests) step(true, true);
	return themeLook();
}
void themeLookDrop(bool themeGoes) {
	COUNT(const u32 t = navTicks(); const bool worked = running;)
	if (running) { leave = true; taken(); }
	roomBack(); if (themeGoes) ready = false;
	lent = false; at = ready ? At::Rests : At::Begin;
	COUNT(if (worked) lookCount.drop = std::max(lookCount.drop, navTicks() - t);)
}
bool themeLookGivesWay(bool mayWait) {
	if (!block) return false;
	if (running && !done) { leave = true; if (!mayWait) return false; }      // the next refusal finds it gone
	if (running) joined();                                 // (nothing is asked for in here: this is called from inside a request for memory)
	COUNT(++lookCount.gaveWay;)
	roomBack(); at = At::Rests; return true;              // what is worked out stays, and is written after another start; else a page asks for it (themeLookNow())
}
#ifdef TILE_COUNTS
void themeLookTest() {
	for (u32 part = 1; part <= 12; ++part) {              // told to stop after a twelfth of its time, after two: how long the one who tells it waits
		themeLookDrop(); step(true, true); at = At::Room;
		while (at != At::Works && at != At::Rests) step(true, true);
		if (at != At::Works) break;
		for (const u32 t = navTicks(); !done && navTicks() - t < lookCount.thread / 12 * part;) threadWaitForVBlank();
		if (done) break;
		themeLookDrop(); lookCount.stops[part - 1] = lookCount.drop; lookCount.drop = 0;
	}
	themeLookDrop(); step(true, true); at = At::Room;
	while (at != At::Works && at != At::Rests) step(true, true);
	if (at == At::Works) { leave = false; const u32 t = navTicks(); step(true, true); lookCount.alone = navTicks() - t; }
	if (u16 *const p = static_cast<u16 *>(themePackTry(98304 + TileBoxRoom * 2)); p && ready) { const u32 t = navTicks(); themeLookBox(front->kept, p, p + 49152); lookCount.box = navTicks() - t; free(p); }
	if (u16 *const p = ready ? static_cast<u16 *>(themePackTry(2 * 98304)) : nullptr) {      // the key and the box's edge on their way. Nothing of it is shown
		while (ThemeTextures::bgMainCommitQueued()) swiWaitForVBlank();
		u16 *const row = p, *const page = p + 49152, *const to = ThemeTextures::beginBgMainModify(); int wide, high; u32 other[6]; tex().copyBottomBg(2, row);
		for (int i = 0; i < 10; ++i) { const u32 t = navTicks(); tileLookGrown(theme, front->kept, i, reinterpret_cast<u8 *>(page), wide, high); lookCount.grown[i] = navTicks() - t; }
		if (u16 *const room = static_cast<u16 *>(themePackTry(TileBoxRoom * 2))) {
			themeLookBox(front->kept, page, room); free(room); memcpy(to, row, 98304);
			for (int i = 0; i < 9; ++i) { const u32 t = navTicks(); tileLookEdge(front->kept, row, page, tileLookWide(front->kept) - front->kept.up * i / 8, to, other); lookCount.edge[i] = navTicks() - t; lookCount.edgeLines[i] = 0; for (u32 v : other) lookCount.edgeLines[i] += __builtin_popcount(v); }
		}
		free(p);
	}
}
#endif
#endif
#endif
