// The pages' host in this program (tileOwn.h). The rules of the title box, the bar and the way from page to page are the menu's (graphics/tilePageMenu.cpp).
#include <nds.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include <memory>
#include <new>
#include "tileOwn.h"
#include "tileLook.h"
#include "tilePages.h"
#include "tileAsk.h"
#include "graphics/navSystemFont.h"

// Video memory of the lower screen, banks A and B in one row: the small tiles' map and the tiles, two pages of words of 8 bits a dot, and the picture behind it
// all, 16 bits a dot; 192 lines of each. Bank E: the frame's pictures.
#ifndef TILES_BG                        /* the desk test has memory of its own there */
#define TILES_BG 0x06000000
#define TILES_OBJ 0x06400000
#endif
namespace {
constexpr u32 LayerMap = 0, LayerTiles = 0x4000, WordsAt = 0xC000, WordsStep = 0xC000, Picture = 0x24000;
constexpr int RoomUnits = TilePage::RoomBytes / 128, TipUnits = 64 * 32 / 128, Rooms = 3, HeadMost = 64, BarBack = 150, BarTop = 172, BarHigh = 20, Most = 40;
constexpr u16 Row = 14 << 12;
enum : u8 { TitleInk = 1, BarInk = 2, Ground = 0 };
constexpr u16 kNight = RGB15(3, 4, 9);
TileKept *kept; TileLook look;
u16 colours[256]; volatile bool coloursDue;            // the sprites'
struct Shown { u16 a, b, c, d; } ready[Most]; int count;
volatile bool on, open, drawn, away = true, penAt; volatile int wordsDue = -1, wordsHeld = -1, words; volatile unsigned fresh; bool wasDrawn;
struct Heading { int x = 0, at = 0, feet = 0, mid = 0, most = 0; } head;
struct BoxWay {                                        // from page to page: the words of the title box and of the bar, before and after
	alignas(4) u8 was[HeadMost * 256], will[HeadMost * 256], word[HeadMost * 256], barWas[BarHigh * 256], barWill[BarHigh * 256];
	int dir = 0, splitWill = 0, left = 0, right = 0; bool stays = false, bar[2] = {false, false};
} *way;
alignas(4) u8 page[192 * 256];                         // where words are drawn, main loop only
std::u16string barDoes, barBack; bool barTurns; int down, tipFrom[2], tipShown;

u32 *roomAt(int unit) { return reinterpret_cast<u32 *>(TILES_OBJ + unit * 128); }
u8 *pageAt(int which) { return reinterpret_cast<u8 *>(TILES_BG + WordsAt + which * WordsStep); }
void rowsTo(int which, const u8 *from, int rows, int first) {      // word aligned
	const u32 *s = reinterpret_cast<const u32 *>(from); vu32 *d = reinterpret_cast<vu32 *>(pageAt(which) + first * 256);
	for (int i = rows * 64; i > 0; --i) *d++ = *s++;
}
int wide(std::u16string_view t, int weight) { return navSysTextWidth(t.data(), t.size(), weight); }
void put(u8 *rows, int high, int x, int feet, std::u16string_view t, u8 ink, int weight = NAV_SYSFONT_REGULAR) { navSysTextDraw(rows, 256, high, x, feet, t.data(), t.size(), ink, 0, weight); }
std::u16string fitting(const std::u16string &t, int most) {
	if (wide(t, 0) <= most) return t;
	size_t n = t.size(); while (n && wide(t.substr(0, n) + u"...", 0) > most) --n;
	while (n && t[n - 1] == u' ') --n;
	return t.substr(0, n) + u"...";
}
Heading headOf(const TileBox &b) {
	Heading h; const int from = std::max(11, kept->lineLeft + 3), to = std::min(243, kept->lineRight - 3); h.mid = (from + to) / 2; h.most = to - from; h.feet = down + (b.upper ? 19 : 27);
	const int more = b.widest.empty() ? 0 : 8 + wide(b.widest, 0), w = wide(b.one, NAV_SYSFONT_BOLD);
	h.x = std::max(4, h.mid - (w + more) / 2); h.at = h.x + w + 8; return h;
}
int underAt() { return down + 30 + NAV_SYSFONT_CAP_CENTRE; }       // the second line's feet
void headDraw(u8 *rows, const TileBox &b, const Heading &h, bool word, bool rest) {
	if (word) put(rows, HeadMost, h.x, h.feet, b.one, TitleInk, NAV_SYSFONT_BOLD);
	if (rest) put(rows, HeadMost, h.at, h.feet, b.count, TitleInk);
	if (rest && !b.two.empty()) { const std::u16string s = fitting(b.two, h.most); put(rows, HeadMost, h.mid - wide(s, 0) / 2, underAt(), s, TitleInk); }
}
void barDraw(u8 *rows, const std::u16string &does, const std::u16string &back, bool turns) {      // the last 20 rows of the screen
	memset(rows, 0, BarHigh * 256); constexpr int feet = 184 - BarTop;
	if (!does.empty()) put(rows, BarHigh, 29, feet, (turns ? u"\uE07E " : u"\uE000 ") + does, BarInk);
	if (!back.empty()) put(rows, BarHigh, BarBack, feet, u"\uE001 " + back, BarInk);
}
void barRoll(int which, const u8 *was, const u8 *will, bool left, bool right, int at) {          // the old words go up behind the bar's upper edge, the new ones come from below
	constexpr int Rolls = 7; const int n = std::clamp(at, 0, Rolls), up = BarHigh * (3 * Rolls - 2 * n) * n * n / (Rolls * Rolls * Rolls); alignas(4) u8 row[256];
	const auto lay = [&](int l, int from, int to, bool other) {
		const int a = l + up, b = l + up - BarHigh; const u8 *const src = !other || b >= 0 ? will + (other ? b : l) * 256 : a < BarHigh ? was + a * 256 : nullptr;
		if (src && (!other || l)) memcpy(row + from, src + from, to - from); else memset(row + from, 0, to - from);
	};
	for (int l = 0; l < BarHigh; ++l) { lay(l, 0, BarBack, left); lay(l, BarBack, 256, right); rowsTo(which, row, 1, BarTop + l); }
}
u16 between(u16 a, u16 b, int n, int of) { u16 o = 0; for (int s = 0; s < 15; s += 5) o |= (((a >> s & 31) * (of - n) + (b >> s & 31) * n + of / 2) / of) << s; return o; }
int light(u16 c) { return (c & 31) * 5 + (c >> 5 & 31) * 9 + (c >> 10 & 31) * 2; }               // 0 .. 496
void tipDraw(int which, int from) {                    // the pointer's picture from its line `from` on
	u32 *to = roomAt(Rooms * RoomUnits + which * TipUnits); tipFrom[which] = from;
	for (int y = 0; y < 32; y += 8) for (int c = 0; c < 8; ++c) for (int l = 0; l < 8; ++l) {
		const u32 v = y + l + from < kept->tipHigh ? kept->tip[(y + l + from) * 8 + c] : 0;
		for (int half = 0; half < 32; half += 16) { u32 o = 0; for (int i = 0; i < 4; ++i) if (const u32 k = v >> (half + 4 * i) & 15) o |= (48 + k) << (8 * i); *to++ = o; }
	}
}
void sprite(int x, int y, int w, int h, int unit) {    // 64 x 32 or 32 x 8, 256 colours, behind the words and before the tiles
	if (y >= 192 || y + h <= 0 || x >= 256 || x + w <= 0 || count == Most) return;
	ready[count++] = {u16(1 << 14 | 1 << 13 | (y & 255)), u16((h == 32 ? 3 : 1) << 14 | (x & 511)), u16(unit | 1 << 10), 0};
}
void build(const TileScene &s) {
	count = 0;
	for (int k = 0; k < 4; ++k) sprite(look.frameX + s.frameX + k * 64, s.frameY, 64, 32, s.frameRoom * RoomUnits + k * 16);
	for (int k = 0; k < 8; ++k) sprite(look.frameX + s.frameX + k * 32, s.frameY + 32, 32, 8, s.frameRoom * RoomUnits + 64 + k * 2);
	if (kept->tipHigh && s.pointer >= 0) {             // it slides up under the box while the frame goes down
		const int y = kept->tipY - s.pointer, from = std::max(0, std::min<int>(kept->tipY, kept->boxEnd + 1) - y);
		if (from < kept->tipHigh) { if (tipFrom[tipShown] != from) { tipShown ^= 1; if (tipFrom[tipShown] != from) tipDraw(tipShown, from); } sprite(kept->tipX, y + from, 64, 32, Rooms * RoomUnits + tipShown * TipUnits); }
	}
	if (s.wordY < 192) for (int k = 0; k < 4; ++k) sprite(s.wordX + k * 64, s.wordY, 64, 32, 2 * RoomUnits + k * 16);
}
// ---- without a look of the menu's: the night of the porch, plain tiles on it
void plainLower(int, u16 *to) { for (int i = 0; i < 256 * 192; i++) to[i] = i / 256 == TilePage::Bar ? RGB15(9, 12, 21) : kNight; }
void plainLook(void) {
	static const u16 none[16] = {}; const TileTheme t = {plainLower, nullptr, nullptr, nullptr, none, none, none, 0, 0, 0, 0, 0, 0, 0, 0, {-1, -1, -1, -1}, {0, 0, 0, 1}, nullptr};
	void *const room = malloc(TileRoom); u16 *const to = reinterpret_cast<u16 *>(TILES_BG + Picture);
	if (room && tileLookMake(t, *kept, room)) { const u16 *const p = tileLookPicture(room, 1); for (int i = 0; i < 256 * 192; i++) to[i] = p[i] | BIT(15); }
	free(room);
}
bool menusLook(const char *name) {
	FILE *const f = fopen(name, "rb"); if (!f) return false;
	void *const all = malloc(TileLookBytes); bool good = false; setvbuf(f, nullptr, _IONBF, 0);
	if (all && fread(all, 1, TileLookBytes, f) == TileLookBytes && tileLookFileGood(all, TileLookBytes)) {
		const TileLookFile &is = *static_cast<TileLookFile *>(all); *kept = is.kept; u32 *const to = reinterpret_cast<u32 *>(TILES_BG + Picture); const u32 *const p = reinterpret_cast<const u32 *>(is.screen);
		for (int i = 0; i < 256 * 96; i++) to[i] = p[i] | 0x80008000;
		good = true;
	}
	free(all); fclose(f); return good;
}
void inks(void) {
	for (int i = 1; i < 16; ++i) { BG_PALETTE[14 * 16 + i] = kept->layer[i]; colours[16 + i] = kept->chosen[i]; colours[32 + i] = kept->ring[i]; colours[48 + i] = kept->tipColours[i]; }
	int often[16] = {}, face = 1, much[16] = {}, frame = 1;      // a tile that is filled: the frame's colour, as light and dark as the tile is
	for (int i = 0; i < look.high * look.cols; ++i) for (u32 v = look.tile[i]; v; v >>= 4) ++often[v & 15];
	for (int i = 0; i < 40 * 32; ++i) for (u32 v = look.frame[i]; v; v >>= 4) ++much[v & 15];
	for (int i = 1; i < 16; ++i) { if (often[i] > often[face]) face = i; if (much[i] > much[frame]) frame = i; }
	const u16 full = colours[32 + frame], letter = light(full) < 330 ? RGB15(31, 31, 31) : RGB15(3, 3, 3);
	for (int i = 1; i < 16; ++i) { const int d = light(kept->layer[i]) - light(kept->layer[face]); colours[112 + i] = between(full, d > 0 ? RGB15(31, 31, 31) : 0, std::min(std::abs(d), 248), 496); }
	for (int i = 1; i < 4; ++i) colours[128 + i] = between(full, letter, i, 3);
	const u16 *const s = reinterpret_cast<u16 *>(TILES_BG + Picture); int l = 0; for (int x = 29; x < 221; x += 4) l += light(s[180 * 256 + x]);      // the bar is the theme's, its letters are not named in the look
	BG_PALETTE[Ground] = kNight; BG_PALETTE[TitleInk] = kept->boxInk; BG_PALETTE[BarInk] = l / 48 < 250 ? RGB15(31, 31, 31) : RGB15(4, 4, 4); coloursDue = true;
}
} // namespace

bool tilesThere() { return kept; }
void tilesAway(bool is) { away = is; }
void tilesRegisters() {
	REG_DISPCNT = MODE_5_2D | DISPLAY_SPR_1D | DISPLAY_SPR_1D_SIZE_128; REG_BLDCNT = 0;
	REG_BG1CNT = BG_PRIORITY(1) | BG_TILE_BASE(LayerTiles >> 14) | BG_MAP_BASE(LayerMap >> 11) | BG_COLOR_16 | BG_64x32;
	REG_BG2CNT = BG_PRIORITY(0) | BG_BMP_BASE((WordsAt + words * WordsStep) >> 14) | BG_BMP8_256x256;
	REG_BG3CNT = BG_PRIORITY(3) | BG_BMP_BASE(Picture >> 14) | BG_BMP16_256x256;
	REG_BG2PA = REG_BG2PD = REG_BG3PA = REG_BG3PD = 256; REG_BG2PB = REG_BG2PC = REG_BG3PB = REG_BG3PC = 0; REG_BG2X = REG_BG2Y = REG_BG3X = REG_BG3Y = 0;
}
void tilesAgain() { inks(); wasDrawn = false; }
bool tilesStop(unsigned pad) { return pad & KEY_B || (pad & KEY_TOUCH && penAt); }
void tilesInit(const char *name) {
	vramSetBankA(VRAM_A_MAIN_BG_0x06000000); vramSetBankB(VRAM_B_MAIN_BG_0x06020000); vramSetBankE(VRAM_E_MAIN_SPRITE);
	memset(reinterpret_cast<void *>(TILES_BG), 0, 0x40000); memset(reinterpret_cast<void *>(TILES_OBJ), 0, 0x10000); oamInit(&oamMain, SpriteMapping_1D_128, false);
	kept = new TileKept(); if (!menusLook(name)) plainLook();
	tileLookOf(*kept, look); down = kept->lineFirst + kept->lineRows / 2 - 22; inks();
	tilesRegisters();
	if (kept->tipHigh) for (int i = 0; i < 2; i++) tipDraw(i, 0);
	away = false;
}
void tilesShow(bool is) { on = is; }
unsigned tilesPad() { const int irq = enterCriticalSection(); const unsigned k = fresh; fresh = 0; leaveCriticalSection(irq); return k; }
void tilesBlank() {
	static unsigned was = ~0u;
	if (away) {
		const unsigned pad = keysCurrent(); touchPosition pen; if (pad & ~was & KEY_TOUCH) { touchRead(&pen); penAt = pen.px >= 150 && pen.py >= 172; }
		fresh = fresh | (pad & ~was); was = pad; return;
	}
	constexpr u32 All = DISPLAY_BG1_ACTIVE | DISPLAY_BG2_ACTIVE | DISPLAY_BG3_ACTIVE | DISPLAY_SPR_ACTIVE;
	REG_DISPCNT = (REG_DISPCNT & ~All) | (on ? DISPLAY_BG3_ACTIVE | DISPLAY_BG2_ACTIVE | (drawn ? DISPLAY_BG1_ACTIVE | DISPLAY_SPR_ACTIVE : 0) : 0);
	if (drawn) {
		vu16 *o = OAM; for (int i = 0; i < Most; i++, o += 4) { if (i < count) { o[0] = ready[i].a; o[1] = ready[i].b; o[2] = ready[i].c; } else if (o[0] != 1 << 9) o[0] = 1 << 9; }
		TilePage::blank();
	}
	if (wordsDue >= 0) { words = wordsDue; wordsDue = -1; REG_BG2CNT = BG_PRIORITY(0) | BG_BMP_BASE((WordsAt + words * WordsStep) >> 14) | BG_BMP8_256x256; }
	if (coloursDue) { coloursDue = false; for (int i = 0; i < 132; i++) SPRITE_PALETTE[i] = colours[i]; }
	unsigned pad = keysCurrent(); fresh = fresh | (pad & ~was); was = pad;
	if (!open) { drawn = false; return; }
	static touchPosition pen; if (pad & KEY_LID) pad = 0;
	if (pad & KEY_TOUCH) touchRead(&pen);
	TilePage::keys(pad, pen.px, pen.py);
	TileScene s; if (!TilePage::scene(s)) { drawn = false; return; }
	if (s.changed || !wasDrawn) build(s);
	drawn = wasDrawn = true;
}

// ---- what the pages ask for (tilePage.h, tilePages.h, tileAsk.h)
u32 *TileHost::tiles() { return reinterpret_cast<u32 *>(TILES_BG + LayerTiles); }
vu16 *TileHost::map() { return reinterpret_cast<vu16 *>(TILES_BG + LayerMap); }
u16 TileHost::colours() { return Row; }
u32 *TileHost::room(int which) { return roomAt(which * RoomUnits); }
void TileHost::scroll(int right, int lines) { REG_BG1HOFS = right & 511; REG_BG1VOFS = lines & 511; }
int TileHost::wide(std::u16string_view t, bool) { return ::wide(t, 0); }
void TileHost::letters(u8 *rows, int x, int centre, std::u16string_view t, bool, int group) { put(rows, 24, x, centre + NAV_SYSFONT_CAP_CENTRE, t, u8(4 * group + 3)); }
int TileHost::feet(bool) { return look.centre + NAV_SYSFONT_CAP_CENTRE; }
void TileHost::title(const TileBox &b, bool, u8 *rows, int &x, int &feet) { const Heading h = headOf(b); x = h.x; feet = h.feet; if (rows) put(rows, 64, h.x, 39, b.one, u8(3), NAV_SYSFONT_BOLD); }
void TileHost::wordInk(int mix) { for (int i = 1; i < 4; ++i) ::colours[64 + i] = between(::colours[16 + look.ink[0][i]], kept->boxInk, mix, 8); coloursDue = true; }
void TileHost::boxGo() { if (wordsHeld >= 0) { wordsDue = wordsHeld; wordsHeld = -1; } }
bool TileHost::boxRoom(bool take) { const int irq = enterCriticalSection(); BoxWay *const old = way; way = nullptr; leaveCriticalSection(irq); delete old; if (take) way = new (std::nothrow) BoxWay; return !take || way; }
void TileHost::boxTurn(const TileBox &from, const TileBox &to, int dir, bool named) {
	BoxWay &t = *way; const Heading last = head, next = headOf(to); t.dir = dir; memset(t.was, 0, sizeof t.was); memset(t.will, 0, sizeof t.will); memset(t.word, 0, sizeof t.word);
	headDraw(t.was, from, last, !named || dir > 0, true); headDraw(t.will, to, next, !named || dir < 0, true); if (named && dir > 0) headDraw(t.word, to, next, true, false);
	t.splitWill = to.two.empty() ? HeadMost : (next.feet + down + 30) / 2; t.stays = !from.two.empty() && from.two == to.two;
	t.left = last.mid - last.most / 2; t.right = last.mid + last.most / 2;
	barDraw(t.barWas, from.does, from.back, from.turns); barDraw(t.barWill, to.does, to.back, to.turns); t.bar[0] = from.does != to.does || from.turns != to.turns; t.bar[1] = from.back != to.back;
	head = next;
}
void TileHost::boxMove(int at, int gone, bool landed, const TileOver &over) {
	const BoxWay *const t = way; if (!t) return;
	const int to = words ^ 1, was = -t->dir * gone, will = t->dir * (304 - gone), end = will ? std::min<int>(HeadMost, kept->boxEnd - 1) : HeadMost; alignas(4) u8 row[256];
	const auto lay = [&](const u8 *from, int by) { for (int x = std::max(t->left, t->left + by), z = std::min(t->right, t->right + by); x < z; ++x) row[x] |= from[x - by]; };
	for (int l = 0; l < HeadMost; ++l) {
		memset(row, 0, sizeof row);
		if (l < end) {
			const bool stays = t->stays && l >= t->splitWill;
			if (!stays && gone < 304) lay(t->was + l * 256, was);
			lay(t->will + l * 256, stays ? 0 : will); if (landed) lay(t->word + l * 256, 0);
			if (l >= over.top && l < over.bottom) for (int x = std::max(0, over.left), z = std::min(256, over.right); x < z; ++x) row[x] = 0;
		}
		rowsTo(to, row, 1, l);
	}
	barRoll(to, t->barWas, t->barWill, t->bar[0], t->bar[1], at); wordsDue = to;
}
bool TileHost::box(const TileBox &b, bool waits) {
	if (wordsDue >= 0 || wordsHeld >= 0) return false;
	if (b.fresh) head = headOf(b);
	memset(page, 0, HeadMost * 256); headDraw(page, b, head, true, true); barDoes = b.does; barBack = b.back; barTurns = b.turns; barDraw(page + BarTop * 256, barDoes, barBack, barTurns);
	const int to = words ^ 1; rowsTo(to, page, HeadMost, 0); rowsTo(to, page + BarTop * 256, BarHigh, BarTop); (waits ? wordsHeld : wordsDue) = to; return true;
}
int TileHost::rowTop(int) { return look.top; }
int TileHost::more() { return 0; }                     // the words here are made to fit
bool TileHost::moreWork(int, int) { return false; }
bool TileHost::moreReady(int) { return false; }
void TileHost::moreShow(int) {}
u32 TileHost::ticks() { return u32(tickGetCount() * 64); }
bool TileHost::pageOpen(TileTable &table, int, int line, int dir) {
	if (open) return TilePage::turn(table, line, dir);
	wordsDue = wordsHeld = -1; wasDrawn = false; if (!TilePage::open(table, look, line)) return false;
	TilePage::show(); open = true; return true;
}
TileEvent TileHost::pagePass() { return TilePage::pass(); }
bool TileHost::pageLeaves() { return false; }
void TileHost::pageClose() {
	open = false; for (int i = 0; i < 2; ++i) swiWaitForVBlank();                                // the interrupt asks it no more, and it is off the screen
	for (int i = 0; i < 64 * 32; i++) map()[i] = 0;                                              // the next one may have no tiles at all
	TilePage::close(); wordsHeld = -1; const int to = words ^ 1; memset(page, 0, sizeof page); rowsTo(to, page, 192, 0); wordsDue = to;
}
void TileHost::sound(TileDid) {}                       // this program has no sounds
std::u16string TileHost::wordOk() { return u"OK"; }
std::u16string TileHost::wordBack() { return u"Back"; }
