// A page of wide tiles in the menu and in Home (tilePageMenu.h).
#ifdef WIDE_TILES
#include "tilePageMenu.h"
#include "tilePages.h"
#include "../pages/writePage.h"
#include "../pages/pageWords.h"
#include "../language.h"
#include "pageNews.h"
#include "porchNews.h"
#include "themeLook.h"
#include "common/homeGuestFixed.h"
#include "draw2d.h"
#include "navSheetText.h"
#include "navFooter.h"
#include "fontHandler.h"
#include "ThemeTextures.h"
#include "../iconTitle.h"
#include "../navHudNotice.h"
#include "../navTrace.h"
#include "../sound.h"
#include "common/systemdetails.h"
#include "common/tonccpy.h"
#include "common/twlmenusettings.h"
#include "../fileBrowse.h"
#include "../homeEnding.h"
#include <algorithm>
#ifdef TILE_COUNTS
#include <malloc.h>
#include <unistd.h>
extern "C" char *fake_heap_end;
#endif
#include <cstring>
#include <memory>
#include <new>
extern volatile u32 vblankCount;
extern int bubbleXpos, bubbleYpos;
extern FontGraphic *smallFont, *largeFont;
extern void bgOperations(bool);
namespace {
enum : u8 { Off, Bare, On };                           // Bare: the lower screen is ours and empty
volatile u8 stage = Off;
constexpr int RoomUnits = TilePage::RoomBytes / 128, TipUnits = 64 * 32 / 128, Over = 16, HeadMost = 64;   // the frame's pictures (the word's on its way too), the pointer's; empty rows above the box's words for tall letters; the most rows they take
constexpr int BarBack = 150;                           // the column of the bar's word for B
constexpr u16 Row = 14 << 12;                          // the tiles' colours: the panel's
const TileKept *kept = nullptr;                        // the look of the theme on screen (themeLook.h): settled when a page opens
TileLook look;
int dimWas = 0;                                        // how dark the wallpaper is without the page: over the row not at all, over Details half
int room[3] = {-1, -1, -1}, icon = -1, iconNext = -1;   // the frame's two pictures and the word on its way; whose little picture stands in the box, and on the page that is coming
#if defined(TILE_COUNTS) && !defined(HOME_GUEST)
} extern "C" { u32 tileWay[8][8] = {}; u32 tileWays = 0; } namespace {      // of each way into a page since the key: the page is asked for, the look is there, the row written down, the page open, the pictures copied, the key's first ones made, the first step
void wayMark(int n) { static u32 from; static bool keyed = false; if (n < 0 || (!n && !keyed)) { from = TileHost::ticks(); ++tileWays; } keyed = n < 0; if (n < 0) {} else if (tileWays) { u32 &t = tileWay[(tileWays - 1) & 7][n]; if (!t || n < 6) t = TileHost::ticks() - from; } }
#else
inline void wayMark(int) {}
#endif
volatile unsigned sooner = 0;                          // keys that came before the page did
volatile int wordsDue = -1, wordsHeld = -1;            // a page of words to be shown with the next scene; one that waits for TileHost::boxGo()

// ------------------------------------------------------------------ letters
struct Rows {                                          // the letters are drawn into these rows, and nobody is shown them
	u8 *const was = FontGraphic::textBuf[0]; const bool touched = FontGraphic::textTouched[0];
	Rows(u8 *to) { FontGraphic::textBuf[0] = to; }
	~Rows() { FontGraphic::textBuf[0] = was; FontGraphic::textTouched[0] = touched; }
};
int topOf(FontGraphic &f, int centre) { return std::max(0, centre - f.capCentreRow()); }
FontGraphic &face(bool thin) { return !thin && !(kept->flags & TileKept::Thin) && topOf(*smallFont, look.centre) + smallFont->height() <= 24 ? *smallFont : *compactFont; }     // 24 rows are all a tile has for them
int footOf(FontGraphic &f) {                           // the last row of its capitals
	FontGraphic::Letter scratch; FontGraphic::Glyph g;
	if (f.glyph(u'H', scratch, g)) for (int y = g.h - 1; y > 0; --y) for (int x = 0; x < g.w; ++x) if (g.level(x, y)) return y;
	return f.capCentreRow() + 4;
}
int tallBy(FontGraphic &f) {                           // letters taller than usual (11 lines) reach up further: so much lower the words stand, for the same air above and below them
	FontGraphic::Letter scratch; FontGraphic::Glyph g; int first = -1; const int last = footOf(f);
	if (f.glyph(u'H', scratch, g)) for (int y = 0; y < g.h && first < 0; ++y) for (int x = 0; x < g.w; ++x) if (g.level(x, y) > 1) { first = y; break; }
	const int more = first < 0 ? 0 : last - first + 1 - 11; return more > 1 ? (more + 1) / 2 : 0;
}
std::u16string fitting(FontGraphic &f, const std::u16string &t, int most) {     // whole letters, then three points
	if (f.calcWidth(t) <= most) return t;
	size_t n = t.size(); const int points = f.calcWidth(u"...") + 2;
	while (n && f.calcWidth(std::u16string_view(t).substr(0, n)) + points > most) --n;
	while (n && t[n - 1] == u' ') --n;
	if (n && t[n - 1] >= 0xD800 && t[n - 1] < 0xDC00) --n;
	return t.substr(0, n) + u"...";
}
std::u16string fittingEnd(FontGraphic &f, const std::u16string &t, int most) {  // the same for a name that is being written: its end is what counts. It may come with three points before it already
	if (f.calcWidth(t) <= most) return t;
	size_t n = t.compare(0, 3, u"...") ? 0 : 3; const int points = f.calcWidth(u"...") + 2;
	while (n < t.size() && f.calcWidth(std::u16string_view(t).substr(n)) + points > most) ++n;
	while (n < t.size() && (t[n] == u' ' || (t[n] >= 0xDC00 && t[n] < 0xE000))) ++n;
	return u"..." + t.substr(n);
}

// ------------------------------------------------------------------ the title box and the bar
struct Heading { FontGraphic *word = nullptr, *count = nullptr; int x = 0, at = 0, feet = 0, mid = 0, most = 0; std::u16string of, text; };     // settled when the page opens. text: the title as it stands there, which ends in three points where even the thin letters are too wide; of: all of it
struct More {                                          // a second line that is too long goes past in its place: its letters lie on leaves of 256 columns, three at a time
	static constexpr int Rows = 16, Middle = 30, First = Middle - 8, Leaves = 3;      // the screen's lines it takes, in a box whose middle is at 22 (Worn::down)
	alignas(4) u8 under[Rows * 256], leaf[Leaves][Rows * 256];   // what the first line has in those lines
	volatile int is[Leaves] = {-1, -1, -1};
	std::u16string text; int from = 0, wide = 0, left = 0, most = 0;      // its first letter's column while it rests; its place on the screen
	int last() const { return (from - left + wide - 1) >> 8; }
	int over() const { return from + wide - left - most; }
	bool has(int k) const { return k < 0 || k > last() || is[k % Leaves] == k; }
};
// ------------------------------------------------------------------ from the row into the page, and back
// The row goes to the left, the page comes behind it; the game's picture flies into the title box, which draws itself together, and its title goes along.
// Everything the page needs is written while the row still stands. What is drawn meanwhile is the row's last scene (d2RowTake).
struct RowWay {
	static constexpr int Top = 4, Low = 96, Bar = 171;      // the title box's lines, where it reaches furthest down; the bar's
	D2Row row; NavRowTitle title;
	alignas(4) u8 words[(Low - Top) * 256], bar[(192 - Bar) * 256];      // the row's words
	alignas(4) u8 page[HeadMost * 256], pageBar[(192 - Bar) * 256];                  // the page's: its title box as it stands now, its bar
	volatile bool on = false; bool back = false, own = false;      // on: the lower screen is on its way; own: the page's title is the row's
	bool keep = false, same = false, more = false, home = false;     // home: on the way back the key's word is the one the row has; own: in the same letters, on one line; the maker's line is the page's second one; the page has one
	int feet = 0, all = 0, wide[2] = {}, small[2] = {}, second = 0, split = 0, keyX = 0, edge = 2;      // measured beforehand, for the interrupt may not: the row's title, the page's; the column the key's word begins at
	u32 full[2][6]; bool bars[2] = {false, false};     // the lines of the two pages of words that are not empty; the line above the bar is
	volatile int at = 0;                               // the refresh of the way whose scene was built last
	struct Moves {                                     // only while it moves
		struct Shot { volatile int at = -1; int wide = 0, high = 0; alignas(4) u8 dots[TilePage::RoomBytes]; } shot[2];      // the key as it is in a refresh to come, in the order of the sprites' memory
		alignas(4) u8 field[104 * 256], word[24 * 256], value[24 * 256]; int low = -1;      // low: the word's last row
		const u16 *row = nullptr, *page = nullptr; u16 *to = nullptr;     // the lower screen before, after, and as it stands
		volatile bool lines = false; u32 which[6] = {}; volatile int edge = 0; int end = 0;       // lines of it wait for the blank; which ones; the refresh they belong to; the box's last line then
		int room = -1, is = 0, wide = 0, high = 0, seen = 0;     // the second picture memory beside room[2]; the size the key has, 0: the row's own; which one of the two is on the screen
		Thread worker; bool works = false; volatile bool stop = false; alignas(8) u8 stack[6144];      // what is drawn for the next refresh comes before anything the menu does meanwhile
	};
	bool pictured = false, tabbed = false; int sunk = 0, tile = 0, label = -1, opens = 0;                            // the row's tile and the picture on it had given so many dots when they were written down; its texture
#ifndef HOME_GUEST
	bool whole = false;                                // the key goes with the row: this page has nothing that could come out of it
#else
	static constexpr bool whole = false;
#endif
	std::unique_ptr<Moves> moves; bool grows = false;  // grows: the key becomes the frame little by little, else it does so at the end
};
struct BoxWay {                                        // from page to page: the words of the title box and of the bar, before and after
	alignas(4) u8 was[HeadMost * 256], will[HeadMost * 256], word[HeadMost * 256], barWas[20 * 256], barWill[20 * 256];      // word: the first line of the page that comes, when it arrives by itself
	int dir = 0, splitWas = 0, splitWill = 0, left = 0, right = 0; bool stays = false, bar[2] = {false, false};      // the first line of the second one; the columns words are seen in; the second one is the same; the bar's two words are others
};
struct Worn {                                          // what a page needs while it is open: Home has no room for what lies there all the time
	u16 colours[256] = {}, title[4] = {}, given[4] = {}; Heading head; std::unique_ptr<More> more;                   // title: the theme's colours for the box's words; given: what stands there while the page does
	int tip[2] = {-1, -1}, tipFrom[2] = {}, tipShown = 0;            // the pointer: its two pictures, from which line of it each one is, which one is on the screen
	const int middle = kept->lineFirst + kept->lineRows / 2 - 22, down = middle + tallBy(*largeFont), rows = std::clamp(40 + down, 40, HeadMost);      // the calm lines of the box have their middle so much lower than at 22, and so much lower do its words stand; the lines they may take
	const int iconX = std::max(14, kept->lineLeft + 3), iconY = std::max(0, 6 + middle);      // the little picture beside them
	bool barFresh = true, barTurns = false, pageOld[2] = {true, true}, barOld[2] = {true, true};
	std::u16string barDoes, barBack;
	std::unique_ptr<RowWay> way; std::u16string one, two;                            // the title box's words as they stand
	std::unique_ptr<BoxWay> turn;
#ifndef HOME_GUEST
	struct Pill *pill = nullptr;                       // the notice this page opens out of
#endif
} *w = nullptr;
constexpr bool Ways = true;                            // from the row into a page and back it moves
RowWay *wayNow() { return Ways && w ? w->way.get() : nullptr; }
bool plain(std::u16string_view t) { for (const char16_t c : t) if ((c >= 0x590 && c < 0x900) || c >= 0xD800) return false; return true; }      // letter by letter from the left
Heading headOf(const TileBox &b, int icon) {
	Heading h; const int from = icon >= 0 ? w->iconX + 38 : std::max(11, kept->lineLeft + 3), to = std::min(icon >= 0 ? 244 : 243, kept->lineRight - 3); h.mid = (from + to) / 2; h.most = to - from - (b.caret ? 3 : 0); h.feet = w->down + (b.upper ? 19 : 27);      // two lines around 14 and 30, one around 22, where the box has its middle there
	FontGraphic *const faces[3][2] = {{largeFont, compactFont}, {smallFont, smallFont}, {compactFont, compactFont}};
	for (const auto &f : faces) {                      // the theme's large letters and a thin number; too wide together: all of it small; then all of it thin
		const int more = b.widest.empty() ? 0 : 8 + f[1]->calcWidth(b.widest), w = f[0]->calcWidth(b.one);
		h.word = f[0]; h.count = f[1]; h.x = std::max(4, h.mid - (w + more) / 2); h.at = h.x + w + 8;
		if (w + more <= h.most) { h.of = h.text = b.one; return h; }
	}
	const int more = b.widest.empty() ? 0 : 8 + h.count->calcWidth(b.widest);
	h.of = b.one; h.text = b.caret ? fittingEnd(*h.word, b.one, h.most) : fitting(*h.word, b.one, h.most - more); const int w = h.word->calcWidth(h.text);
	h.x = std::max(4, h.mid - (w + more) / 2); h.at = h.x + w + 8;
	return h;
}
void caret(u8 *rows, const TileBox &b, const Heading &h) {      // a name that is being written; pale while it is the old one
	if (!b.caret) return;
	const int foot = Over + h.feet, x = h.x + h.word->calcWidth(h.text) + 1; constexpr u8 ink = int(FontPalette::titlebox) * 4;
	if (b.pale) for (int y = foot - 14; y < foot + 6; ++y) for (int i = h.x; i < x; ++i) if (u8 &d = rows[y * 256 + i]; d & 3) d = ink + std::max(1, (d & 3) - 1);      // the lightest one alone is hardly seen in a theme with a dark box
	for (int y = foot - 11; y < foot + 2; ++y) rows[y * 256 + x] = rows[y * 256 + x + 1] = ink + 3;
}
void barDraw(u8 *rows, const std::u16string &does, const std::u16string &back, bool turns) {      // into the last 20 of 192 rows
	memset(rows + 172 * 256, 0, 20 * 256); Rows page(rows);
	const auto say = [](int x, const char16_t *mark, const std::u16string &word) { smallFont->print(x, smallFontBarY(), false, mark + word, Alignment::left, FontPalette::navFooter, false, true); };
	if (!does.empty()) say(29, does[0] >> 8 == 0xE0 ? u"" : turns ? u"\uE07E " : u"\uE000 ", does);      // (or it begins with a sign of its own)
	if (!back.empty()) say(BarBack, u"\uE001 ", back);
}
void barMake() {
	u8 *const rows = FontGraphic::pageBuf[0]; barDraw(rows, w->barDoes, w->barBack, w->barTurns);
	w->barOld[0] = w->barOld[1] = true;
	if (RowWay *const y = wayNow()) memcpy(y->pageBar, rows + RowWay::Bar * 256, sizeof y->pageBar);
}
// The bar's words roll over, in the interrupt: the old ones go up behind its upper edge, the new ones come from below. left, right: which of its two words are others now, for the one that is the same stays. at: the refresh of it, 1 ..
void barRoll(int page, const u8 *was, const u8 *will, bool left, bool right, int at) {
	constexpr int Rolls = 7, High = 20; const int n = std::clamp(at, 0, Rolls), up = High * (3 * Rolls - 2 * n) * n * n / (Rolls * Rolls * Rolls); alignas(4) u8 row[256];
	const auto lay = [&](int l, int from, int to, bool other) {
		const int a = l + up, b = l + up - High; const u8 *const src = !other || b >= 0 ? will + (other ? b : l) * 256 : a < High ? was + a * 256 : nullptr;
		if (src && (!other || l)) memcpy(row + from, src + from, to - from); else memset(row + from, 0, to - from);
	};
	for (int l = 0; l < High; ++l) { lay(l, 0, BarBack, left); lay(l, BarBack, 256, right); d2TextRows(page, row, 1, 172 + l); }
}
} // namespace

u32 *TileHost::tiles() { return d2LayerTiles(); }
vu16 *TileHost::map() { return d2LayerMap(); }
u16 TileHost::colours() { return Row; }
u32 *TileHost::room(int which) { return ::room[which] < 0 ? nullptr : d2RoomAt(::room[which]); }
void TileHost::scroll(int right, int down) { d2LayerScroll(right, down); }
int TileHost::wide(std::u16string_view t, bool thin) { return face(thin).calcWidth(t); }
void TileHost::letters(u8 *rows, int x, int centre, std::u16string_view t, bool thin, int group) {
	Rows page(rows); FontGraphic &f = face(thin);
	f.print(x, topOf(f, centre), false, t, Alignment::left, FontPalette(group));
}
#ifdef HOME_GUEST
u32 TileHost::ticks() {                                // the timers are the waiting game's: the screen's lines, 2130 ticks each
	u32 f, v; do { f = vblankCount; v = REG_VCOUNT; } while (f != vblankCount);
	return (f * 263 + (v >= 192 ? v - 192 : v + 71)) * 2130;
}
#else
u32 TileHost::ticks() { return navTicks(); }
#endif
bool TileHost::has(char16_t c) { return face(false).covers({&c, 1}) && face(true).covers({&c, 1}); }
const u8 *TileHost::filled() { static constexpr u8 to[20] = {0, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 0, 129, 130, 131}; return to; }
int TileHost::feet(bool thin) { FontGraphic &f = face(thin); return topOf(f, look.centre) + footOf(f); }
void TileHost::title(const TileBox &b, bool goes, u8 *rows, int &x, int &feet) {
	const Heading h = headOf(b, goes ? icon : iconNext); x = h.x; feet = h.feet;
	if (rows) { Rows page(rows); h.word->print(h.x, std::max(0, 39 - footOf(*h.word)), false, h.text, Alignment::left, FontPalette::titlebox); }
}
static u16 between(u16 a, u16 b, int n, int of) { u16 o = 0; for (int s = 0; s < 15; s += 5) o |= (((a >> s & 31) * (of - n) + (b >> s & 31) * n + of / 2) / of) << s; return o; }
void TileHost::wordInk(int mix) {
	for (int i = 1; i < 4; ++i) w->colours[64 + i] = between(w->colours[16 + look.ink[0][i]], BG_PALETTE[int(FontPalette::titlebox) * 4 + i], mix, 8);
	d2OwnColours(w->colours);
}
void TileHost::boxGo() { if (wordsHeld >= 0) { wordsDue = wordsHeld; wordsHeld = -1; } }
bool TileHost::boxRoom(bool take) {
	if (!take) { w->turn.reset(); return true; }
	w->turn.reset(new (std::nothrow) BoxWay); return bool(w->turn);
}
void TileHost::boxTurn(const TileBox &from, const TileBox &to, int dir, bool named) {
	BoxWay &t = *w->turn; const Heading next = headOf(to, iconNext); u8 *const rows = FontGraphic::pageBuf[0]; t.dir = dir;
	const auto draw = [&](const TileBox &b, const Heading &h, bool word, bool rest, u8 *out) {
		memset(rows, 0, (Over + HeadMost) * 256);
		Rows page(rows);
		if (word && !h.text.empty()) h.word->print(h.x, Over + h.feet - footOf(*h.word), false, h.text, Alignment::left, FontPalette::titlebox);
		if (word) caret(rows, b, h);
		if (rest && !b.count.empty()) h.count->print(h.at, Over + h.feet - footOf(*h.count), false, b.count, Alignment::left, FontPalette::titlebox);
		if (rest && !b.two.empty()) { const std::u16string s = fitting(*compactFont, b.two, h.most); compactFont->print(h.mid - compactFont->calcWidth(s) / 2, Over + w->down + More::Middle - compactFont->capCentreRow(), false, s, Alignment::left, FontPalette::titlebox); }
		memcpy(out, rows + Over * 256, HeadMost * 256);
		return b.two.empty() ? HeadMost : (h.feet + w->down + More::Middle) / 2;
	};
	const Heading &last = w->head;
	t.splitWas = draw(from, last, !named || dir > 0, true, t.was); t.splitWill = draw(to, next, !named || dir < 0, true, t.will);
	if (named && dir > 0) draw(to, next, true, false, t.word); else memset(t.word, 0, sizeof t.word);
	t.stays = !from.two.empty() && from.two == to.two && last.mid == next.mid && last.most == next.most;
	t.left = std::max(last.mid - last.most / 2, next.mid - next.most / 2); t.right = std::min(last.mid + last.most / 2, next.mid + next.most / 2);
	barDraw(rows, from.does, from.back, from.turns); memcpy(t.barWas, rows + 172 * 256, sizeof t.barWas);
	barDraw(rows, to.does, to.back, to.turns); memcpy(t.barWill, rows + 172 * 256, sizeof t.barWill);
	t.bar[0] = from.does != to.does || from.turns != to.turns; t.bar[1] = from.back != to.back;
	w->head = next; w->barFresh = true;                // box() writes all of it anew when the page stands: the same dots
}
void TileHost::boxMove(int at, int gone, bool landed, const TileOver &over) {
	const BoxWay *const t = w->turn.get(); if (!t) return;
	const int page = d2TextShown() ^ 1, was = -t->dir * gone, will = t->dir * (304 - gone), end = will ? std::min<int>(w->rows, kept->boxEnd - 1) : w->rows; alignas(4) u8 row[256];
	const auto lay = [&](const u8 *from, int by) { for (int x = std::max(t->left, t->left + by), to = std::min(t->right, t->right + by); x < to; ++x) row[x] |= from[x - by]; };
	for (int l = 0; l < w->rows; ++l) {
		memset(row, 0, sizeof row);
		if (l < end) {
			const bool stays = t->stays && l >= t->splitWill;
			if (!stays && gone < 304) lay(t->was + l * 256, was);
			lay(t->will + l * 256, stays ? 0 : will);
			if (landed) lay(t->word + l * 256, 0);
			if (l >= over.top && l < over.bottom) for (int x = std::max(0, over.left), to = std::min(256, over.right); x < to; ++x) row[x] = 0;
		}
		d2TextRows(page, row, 1, l);
	}
	if (w->pageOld[page]) { memset(row, 0, sizeof row); for (int l = w->rows; l < 172; ++l) d2TextRows(page, row, 1, l); w->pageOld[page] = false; }
	barRoll(page, t->barWas, t->barWill, t->bar[0], t->bar[1], at);
	wordsDue = page;
}
bool TileHost::box(const TileBox &b, bool waits) {
	if (wordsDue >= 0 || wordsHeld >= 0 || (wayNow() && wayNow()->on)) return false;                   // the last ones have not been shown yet: their page stays as it is
	u8 *const rows = FontGraphic::pageBuf[0];
	memset(rows, 0, (w->barFresh ? 192 : Over + HeadMost) * 256);
	if (b.fresh || w->head.of != b.one) w->head = headOf(b, iconNext);
	const Heading &head = w->head;
	{ const int irq = enterCriticalSection(); std::unique_ptr<More> old = std::move(w->more); leaveCriticalSection(irq); }
	{
		Rows page(rows);
		if (!head.text.empty()) head.word->print(head.x, Over + head.feet - footOf(*head.word), false, head.text, Alignment::left, FontPalette::titlebox);
		caret(rows, b, head);
		if (!b.count.empty()) head.count->print(head.at, Over + head.feet - footOf(*head.count), false, b.count, Alignment::left, FontPalette::titlebox);
		if (!b.two.empty()) {
			const std::u16string t = fitting(*compactFont, b.two, head.most);
			const int x = head.mid - compactFont->calcWidth(t) / 2;
			if (t != b.two && plain(b.two)) if (std::unique_ptr<More> m(new (std::nothrow) More); m) {
				memcpy(m->under, rows + (Over + w->down + More::First) * 256, sizeof m->under);
				m->text = b.two; m->from = x; m->wide = compactFont->calcWidth(b.two); m->most = head.most; m->left = head.mid - head.most / 2;
				w->more = std::move(m);
			}
			compactFont->print(x, Over + w->down + More::Middle - compactFont->capCentreRow(), false, t, Alignment::left, FontPalette::titlebox);
		}
		if (w->barFresh || w->barDoes != b.does || w->barBack != b.back || w->barTurns != b.turns) { w->barDoes = b.does; w->barBack = b.back; w->barTurns = b.turns; barMake(); }
	}
	w->barFresh = false;
	if (RowWay *const y = wayNow()) { memcpy(y->page, rows + Over * 256, sizeof y->page); w->one = b.one; w->two = b.two; }
	const int page = d2TextShown() ^ 1;
	d2TextRows(page, rows + Over * 256, w->rows);
	if (w->pageOld[page]) for (int y = w->rows; y < 172; y += 66) d2TextRows(page, rows + (Over + HeadMost) * 256, std::min(66, 172 - y), y);   // empty ones
	if (w->pageOld[page] || w->barOld[page]) d2TextRows(page, rows + 172 * 256, 20, 172);
	w->pageOld[page] = w->barOld[page] = false; (waits ? wordsHeld : wordsDue) = page;
	return true;
}
int TileHost::more() { return w->more ? std::max(0, w->more->over()) : 0; }
bool TileHost::moreWork(int x, int way) {
	More *const m = w->more.get(); if (!m) return false;
	const int a = x >> 8, b = (x + m->most - 1) >> 8, leaves[] = {a, b, way > 0 ? b + 1 : a - 1};
	for (const int k : leaves) if (!m->has(k)) {
		m->is[k % More::Leaves] = -1; asm volatile("" ::: "memory");
		constexpr int Centre = 16; u8 *const rows = FontGraphic::pageBuf[0]; memset(rows, 0, 2 * Centre * 256);
		{
			Rows page(rows); const std::u16string_view t = m->text; size_t i = 0; int at = m->from - m->left - k * 256;
			for (; i < t.size(); ++i) { const int by = compactFont->calcWidth(t.substr(i, 1)); if (at + by > 0) break; at += by; }
			size_t n = i; for (int to = at; n < t.size() && to < 256; ++n) to += compactFont->calcWidth(t.substr(n, 1));
			compactFont->print(at, Centre - compactFont->capCentreRow(), false, t.substr(i, n - i), Alignment::left, FontPalette::titlebox);
		}
		memcpy(m->leaf[k % More::Leaves], rows + (Centre - More::Middle + More::First) * 256, sizeof m->leaf[0]);
		asm volatile("" ::: "memory"); m->is[k % More::Leaves] = k;
		return true;
	}
	return false;
}
bool TileHost::moreReady(int x) { const More *const m = w->more.get(); return m && m->has(x >> 8) && m->has((x + m->most - 1) >> 8); }
void TileHost::moreShow(int x) {
	const More *const m = w->more.get(); if (!m) return;
	const int page = d2TextShown(), last = m->last(), end = m->left + m->most, over = m->over();
	alignas(4) u8 row[256];
	for (int y = 0; y < More::Rows; ++y) {
		memset(row, 0, sizeof row);
		for (int at = m->left, c = x; at < end;) {         // from one leaf, then from the next
			const int k = c >> 8, n = std::min(end - at, 256 - (c & 255));
			if (k <= last) memcpy(row + at, m->leaf[k % More::Leaves] + y * 256 + (c & 255), n);
			at += n; c += n;
		}
		const auto soft = [&](int at, int most) { if ((row[at] & 3) > most) row[at] = (row[at] & ~3) | most; };      // it does not end in a sharp cut
		if (x > 0) { soft(m->left, 1); soft(m->left + 1, 2); }
		if (x < over) { soft(end - 1, 1); soft(end - 2, 2); }
		const u32 *const under = reinterpret_cast<const u32 *>(m->under + y * 256); u32 *const to = reinterpret_cast<u32 *>(row);
		for (int i = 0; i < 64; ++i) to[i] |= under[i];
		d2TextRows(page, row, 1, w->down + More::First + y);
	}
}

// ------------------------------------------------------------------ coming and going
namespace {
struct Pictures { u16 row[256 * 192], page[256 * 192]; u32 sum = 0, stamp = 0; bool whole = false, same = false; };      // same: the screen was compared with `row` when its stamp was that one     // the lower screen of the row, and of such a page. In the menu they stay for the next page; Home has no room for that
std::unique_ptr<Pictures> pictures;
bool shortBox(u16 *to) {                               // the lower screen as such a page has it: the theme's title box with its lower edge higher, without the pointer
	std::unique_ptr<u16[]> rows(new (std::nothrow) u16[TileBoxRoom]); if (!rows) return false;
	themeLookBox(*kept, to, rows.get()); return true;
}
#ifdef HOME_GUEST
// Beside a game there is no room to keep them. What stays is what lies between them, in the lines in which they differ, those of the title box: some 45 KB, and each is made of the other.
struct Between {
	static constexpr int Most = 128; u32 sum = 0, tried = 0, which[6] = {}; std::unique_ptr<u32[]> dots;
	bool there() const { return dots && sum == kept->sum; }
	__attribute__((section(".text.stays"), noinline)) void keeps(const Pictures &p) {
		if (there()) return;
		const auto line = [](const u16 *of, int y) { return reinterpret_cast<const u32 *>(of + y * 256); }; int n = 0; memset(which, 0, sizeof which); dots.reset();
		for (int y = 0; y < 192; ++y) if (memcmp(line(p.row, y), line(p.page, y), 512)) { which[y >> 5] |= 1u << (y & 31); ++n; }
		if (n <= Most) dots.reset(new (std::nothrow) u32[std::max(1, n) * 128]);
		if (!dots) return;
		u32 *to = dots.get(); sum = kept->sum;
		for (int y = 0; y < 192; ++y) if (which[y >> 5] >> (y & 31) & 1) for (int i = 0; i < 128; ++i) *to++ = line(p.row, y)[i] ^ line(p.page, y)[i];
	}
	__attribute__((section(".text.stays"), noinline)) void makes(u16 *other, const u16 *one) const {
		tonccpy(other, one, 256 * 192 * 2); const u32 *from = dots.get();
		for (int y = 0; y < 192; ++y) if (which[y >> 5] >> (y & 31) & 1) for (u32 *o = reinterpret_cast<u32 *>(other + y * 256), *const e = o + 128; o < e; ++o) *o ^= *from++;
	}
} apart;
#endif
bool picturesThere(const u16 *stands, const u16 *here = nullptr) {      // stands: the row's lower screen as it is now, null: as the theme has it. here: the page's, where it is on the screen: a refresh less than to make it
	if (!pictures) pictures.reset(new (std::nothrow) Pictures);
	if (!pictures) return false;
	Pictures &p = *pictures;
	if (p.whole && p.sum == kept->sum && (!stands || !memcmp(stands, p.row, TilePage::Bar * 512))) return true;
#ifdef HOME_GUEST
	if (const u16 *const one = stands ? stands : here; one && apart.there()) { tonccpy(stands ? p.row : p.page, one, sizeof p.row); apart.makes(stands ? p.page : p.row, one); p.sum = kept->sum; return p.whole = true; }
#endif
	p.whole = p.same = false; if (stands) tonccpy(p.row, stands, sizeof p.row); else tex().copyBottomBg(2, p.row);
	if (here) tonccpy(p.page, here, sizeof p.page); else if (!shortBox(p.page)) return false;
	p.sum = kept->sum; return p.whole = true;
}
bool rowStill() { return pictures && pictures->whole && pictures->sum == kept->sum && pictures->same && pictures->stamp == d2BaseStamp() && !ThemeTextures::bgMainCommitQueued(); }      // nobody has written to the lower screen since it was compared
void tipDraw(int which, int from) {                    // the pointer's picture from its line `from` on
	u32 *to = d2RoomAt(w->tip[which]); w->tipFrom[which] = from;
	for (int y = 0; y < 32; y += 8) for (int c = 0; c < 8; ++c) for (int l = 0; l < 8; ++l) {
		const u32 v = y + l + from < kept->tipHigh ? kept->tip[(y + l + from) * 8 + c] : 0;
		for (int half = 0; half < 32; half += 16) { u32 o = 0; for (int i = 0; i < 4; ++i) if (const u32 k = v >> (half + 4 * i) & 15) o |= (48 + k) << (8 * i); *to++ = o; }
	}
}
void inks() {                                          // the page's colours, and the pointer's pictures
	u16 *const colours = w->colours; vu16 *const title = BG_PALETTE + 4 * int(FontPalette::titlebox);
	for (int i = 1; i < 16; ++i) { BG_PALETTE[D2LayerInks + i] = kept->layer[i]; colours[16 + i] = kept->chosen[i]; colours[32 + i] = kept->ring[i]; colours[48 + i] = kept->tipColours[i]; colours[80 + i] = themeLookTheme().tileColours[i]; colours[96 + i] = themeLookTheme().frameColours[i]; }
	int often[16] = {}, face = 1, much[16] = {}, frame = 1;     // a key that is chosen (pages/writePage.cpp): the frame's colour, as light and dark as the tile is
	for (int i = 0; i < look.high * look.cols; ++i) for (u32 v = look.tile[i]; v; v >>= 4) ++often[v & 15];
	for (int i = 0; i < 40 * 32; ++i) for (u32 v = look.frame[i]; v; v >>= 4) ++much[v & 15];
	for (int i = 1; i < 16; ++i) { if (often[i] > often[face]) face = i; if (much[i] > much[frame]) frame = i; }
	const auto light = [](u16 c) { return (c & 31) * 5 + (c >> 5 & 31) * 9 + (c >> 10 & 31) * 2; };       // 0 .. 496
	const u16 full = colours[32 + frame], letter = light(full) < 330 ? RGB15(31, 31, 31) : RGB15(3, 3, 3);
	for (int i = 1; i < 16; ++i) { const int d = light(kept->layer[i]) - light(kept->layer[face]); colours[112 + i] = between(full, d > 0 ? RGB15(31, 31, 31) : 0, std::min(std::abs(d), 248), 496); }
	for (int i = 1; i < 4; ++i) colours[128 + i] = between(full, letter, i, 3);
	d2OwnColours(colours);
	for (int i = 0; i < 4; ++i) w->title[i] = title[i];
	if ((w->title[3] & 0x7FFF) != kept->boxInk) for (int i = 1; i < 4; ++i) title[i] = between(kept->boxFace, kept->boxInk, i, 3);     // the theme's own one could not be read there
	for (int i = 0; i < 4; ++i) w->given[i] = title[i];
	for (int i = 0; i < 2 && kept->tipHigh; ++i) if ((w->tip[i] = d2RoomTake(TipUnits, nullptr)) >= 0) tipDraw(i, 0);
}
void inksBack() {
	vu16 *const title = BG_PALETTE + 4 * int(FontPalette::titlebox);
	if (title[1] == w->given[1] && title[2] == w->given[2] && title[3] == w->given[3])       // else another theme has come under the page and has set its own
		for (int i = 1; i < 4; ++i) title[i] = w->title[i];
	d2OwnColours(nullptr); for (const int r : w->tip) d2RoomBack(r, TipUnits);
}
void roomsBack() { for (int i = 0; i < 3; ++i) { d2RoomBack(room[i], RoomUnits); room[i] = -1; } }
void tipAt(int y, int pull = 0) {
	if (w->tip[0] < 0 || w->tip[1] < 0) return;
	const int from = std::max(pull, std::min<int>(kept->tipY, kept->boxEnd + 1) - y);
	if (from >= kept->tipHigh) return;
	if (int &on = w->tipShown; w->tipFrom[on] != from) { on ^= 1; if (w->tipFrom[on] != from) tipDraw(on, from); }     // not into the one on the screen
	d2OwnSprite(kept->tipX, y + from, 64, 32, w->tip[w->tipShown]);
}
void frameAt(const TileScene &s) {
	for (int k = 0; k < 4; ++k) d2OwnSprite(look.frameX + s.frameX + k * 64, s.frameY, 64, 32, room[s.frameRoom] + k * 16);
	for (int k = 0; k < 8; ++k) d2OwnSprite(look.frameX + s.frameX + k * 32, s.frameY + 32, 32, 8, room[s.frameRoom] + 64 + k * 2);
}
// ---- between the row and a page
volatile bool asks = false;                            // the row's next scene is written down
volatile int sunk = 0;                                 // tilePageSinks()
int part(int from, int to, int a) { const int d = (to - from) * a * 2; return from + (d + (d < 0 ? -TileScene::Gone : TileScene::Gone)) / (2 * TileScene::Gone); }
int eased(int from, int to, int f, int n) {            // of n refreshes f are over: slower and slower towards the end
	const int k = n - std::clamp(f, 0, n), all = n * n * n, d = (to - from) * k * k * k * 2; return to - (d + (d < 0 ? -all : all)) / (2 * all);
}
// The key's sizes (tileLookGrown): 0 as it stands in the row, 8 the frame at rest. One a refresh, and how much of the way each one is.
int sizeOf(int t) { static const u8 in[] = {0, 1, 2, 3, 4, 5, 6, 7, 7, 8}, back[] = {8, 6, 4, 3, 2, 1, 1, 9, 9, 0}; return (w->way->back ? back : in)[std::clamp(t, 0, 9)]; }
int sized(int from, int to, int size) { static const u8 much[] = {0, 32, 60, 82, 100, 116, 128, 146, 158, 14}; return from + ((to - from) * much[size] * 2 + (to < from ? -158 : 158)) / 316; }
int boxEnd(int t) { return sized(tileLookWide(*kept), kept->boxEnd, sizeOf(t)); }      // the box's last line in this refresh
#ifndef HOME_GUEST
// ---- out of a notice
// The notice has fallen off the top screen (navHudNotice.cpp) and comes in here at the same speed. The row makes way, as for any page. It passes the title box and leaves
// the page's title there, comes to rest where the page's first tile lies, and becomes that tile: as wide and as high, in its shape and its colours. Then it clears, the words
// stand in it, and the tiles below come out from under it. (The wallpaper is sprites, and no sprite is mixed with another one: whatever clears has the page's layer behind it, dot for dot.) The page's layer lies in its place from the first refresh on, seen through a window only. Back is the usual way.
// Most of its pictures are there once and are turned over for the other sides; they lie where the page's frame has its own, which a page of text does not show, and in what the
// way from the row takes for its key.
struct Pill {
	static constexpr int Lands = 9, Opens = 5, Grown = 8, Clears = 11, Clear = 8, Last = Clears + Clear, Round = 5, Body = 136, Edge = 137, Word = 138, Side = 139, Tile = 140, Room = 48;      // Tile: 16 colours, the tile's own in the end
	static constexpr u8 radius[Round] = {16, 12, 9, 6, 4};
	int w, h, left, right, top, high;                  // the notice; the page's first tile
	u16 from[2], to[2];                                // body and edge, the notice's and the tile's
	int room = -1, side = 0;                           // side: the tile's colour at its left edge
	int at = 0; volatile bool over = false;            // its refreshes; nothing of it is left on the screen
	struct Shows { u8 left = 0, right = 0, top = 0, bottom = 0, clear = 0; bool on = false; } next;      // for the blank
	int y(int t) const { return eased(-h, top, t, Lands); }
};
enum : int { PillEdge = 5, PillWords, PillSide = PillWords + 3, PillTop = 10, PillLow, PillTopEdge, PillLowEdge };
int pillUnit(int k) { return k < 5 ? room[0] + k * 16 : k < 10 ? room[1] + (k - 5) * 16 : k == PillTop ? room[2] + 64 : w->pill->room + (k - PillLow) * 16; }      // the corners; the edge between them, the words, the narrow sides; the tile's own corners and edges
void pillDraws(const Pill &p, const NoticePill &n, u32 *room64) {
	u8 *const dots = reinterpret_cast<u8 *>(room64);
	const auto give = [&](int unit, int wide, int high, auto &&dot) {
		u8 *at = dots; for (int y = 0; y < high; y += 8) for (int x = 0; x < wide; x += 8) for (int i = 0; i < 64; ++i) *at++ = dot(x + (i & 7), y + (i >> 3));
		tonccpy(d2RoomAt(unit), dots, wide * high);
	};
	for (int k = 0; k < Pill::Round; ++k) give(pillUnit(k), 64, 32, [&](int x, int y) -> u8 {
		const int r = Pill::radius[k]; if (y >= 16) return 0;
		const auto in = [&](int inset) { const int c = r - inset, dx = 2 * (r - x) - 1, dy = 2 * (r - y) - 1; return x >= inset && y >= inset && (x >= r || y >= r || dx * dx + dy * dy <= 4 * c * c); };
		return !in(0) ? 0 : in(1) ? Pill::Body : Pill::Edge;
	});
	give(pillUnit(PillEdge), 64, 32, [](int, int y) -> u8 { return y >= 16 ? 0 : y ? Pill::Body : Pill::Edge; });
	for (int k = 0; k < 3; ++k) give(pillUnit(PillWords + k), 64, 32, [&](int x, int y) -> u8 {
		const int X = k * 64 + x; if (X < 3 || X >= p.w - 3 || y < 2 || y >= p.h - 2) return 0;
		const auto edge = [&](int x, int y) { const int r = p.h / 2, c = x < r ? r : x >= p.w - r ? p.w - r - 1 : x, dx = x - c, dy = y - r; return dx * dx + dy * dy > (r - 2) * (r - 2); };      // the notice's own edge is in the same colour
		return !edge(X, y) && (n.tiles[k * 1024 + ((y / 8) * 8 + x / 8) * 32 + (y % 8) * 4 + (x % 8) / 2] >> ((x & 1) * 4) & 15) == 2 ? Pill::Word : 0;
	});
	// The tile's: a dot is there where the tile has one on both sides, for the right one is the left one turned over.
	const auto dot = [](int x, int row) -> u8 {
		const auto at = [row](int x) { return look.tile[row * look.cols + (x >> 3)] >> ((x & 7) * 4) & 15; };
		const int v = at(x); return v && at(look.cols * 8 - 1 - x) ? Pill::Tile + v : 0;
	};
	const auto side = [&](int x, int) -> u8 { const u8 v = dot(x, look.centre); return v && !x ? Pill::Side : v; };
	give(room[2], 64, 64, [&](int x, int) -> u8 { return dot(64 + x, look.centre); }); give(room[2] + 32, 64, 64, side); give(pillUnit(PillSide), 16, 32, side);
	const bool cut = p.top + p.high >= TilePage::Bar;      // it goes on behind the bar: no lower edge
	const auto top = [](int y) { return std::min<int>(y, look.centre); }; const auto low = [cut](int y) { const int below = 31 - y; return !cut && below < look.high - 1 - look.centre ? look.high - 1 - below : look.centre; };
	give(pillUnit(PillTop), 64, 32, [&](int x, int y) -> u8 { return y < 16 ? dot(x, top(y)) : 0; });
	give(pillUnit(PillTopEdge), 64, 32, [&](int x, int y) -> u8 { return y < 16 ? dot(64 + x, top(y)) : 0; });
	give(pillUnit(PillLow), 64, 32, [&](int x, int y) -> u8 { return y >= 16 ? dot(x, low(y)) : 0; });
	give(pillUnit(PillLowEdge), 64, 32, [&](int x, int y) -> u8 { return y >= 16 ? dot(64 + x, low(y)) : 0; });
}
bool pillTake() {                                      // the page is written, the row has not moved yet
	NoticePill n; if (!hudNoticePill(n)) return false;
	int top, high;
	std::unique_ptr<u32[]> dots(new (std::nothrow) u32[64 * 64 / 4]); Pill *const p = dots ? new (std::nothrow) Pill : nullptr; if (!p) return false;
	if ((p->room = d2RoomTake(Pill::Room, nullptr)) < 0 || !TilePage::unfolds(top, high)) { d2RoomBack(p->room, Pill::Room); delete p; return false; }
	p->w = std::max(84, n.w); p->h = 32; p->left = look.col * 8; p->right = (look.col + look.cols) * 8; p->top = top; p->high = std::clamp(std::min(high, TilePage::Bar - top), 32, TilePage::Bar);
	int often[16] = {}, face = 1; for (int i = 0; i < look.cols; ++i) for (u32 v = look.tile[look.centre * look.cols + i]; v; v >>= 4) ++often[v & 15];
	for (int i = 1; i < 16; ++i) if (often[i] > often[face]) face = i;
	u32 first = 0; for (int i = 0; i < look.cols && !first; ++i) first = look.tile[look.centre * look.cols + i];
	while (first && !(first & 15)) first >>= 4;
	p->side = look.tile[look.centre * look.cols] & 15; p->from[0] = n.body; p->from[1] = n.ink; p->to[0] = kept->layer[face]; p->to[1] = kept->layer[first & 15];
	w->pill = p; pillDraws(*p, n, dots.get()); return true;
}
void pillInks(const Pill &p, int t, bool tile) {      // tile: it has the tile's shape already
	const int n = std::clamp(t - Pill::Opens, 0, 8), away = std::clamp(t - Pill::Opens + 1, 0, 5); u16 *const c = w->colours;
	c[Pill::Body] = between(p.from[0], p.to[0], n, 8); c[Pill::Edge] = between(p.from[1], p.to[1], n, 8); c[Pill::Word] = between(p.from[1], c[Pill::Body], away, 5);
	// Flat first, like the notice. What the tile's colours have more or less than its face comes last: two that are one step apart never change places on the way.
	const int much = std::clamp(t - Pill::Opens - 3, 0, 6);
	for (int i = 1; i < 16; ++i) {
		u16 to = 0; for (int s = 0; s < 15; s += 5) to |= std::clamp((c[Pill::Body] >> s & 31) + ((kept->layer[i] >> s & 31) - (p.to[0] >> s & 31)) * much / 6, 0, 31) << s;
		c[Pill::Tile + i] = to;
	}
	c[Pill::Side] = tile ? c[Pill::Tile + p.side] : c[Pill::Edge];
	d2OwnColours(c);
}
void pillGoes() {                                      // one refresh of it, over everything the scene has
	Pill &p = *w->pill; const int t = ++p.at;
	if (t > Pill::Last) { p.next.on = false; p.over = true; return; }
	const int much = eased(0, 256, t - Pill::Opens, Pill::Grown), w0 = 128 - p.w / 2, y = p.y(t);
	const auto way = [much](int from, int to) { return from + ((to - from) * much + (to < from ? -128 : 128)) / 256; };
	const int l = way(w0, p.left), r = way(w0 + p.w, p.right); int high = way(p.h, p.high); const bool fades = t > Pill::Clears;
	const int k = fades ? int(Pill::Round) : std::clamp(much * (Pill::Round + 1) / 256, 0, int(Pill::Round)); if (k < 2 && high < 40) high = 32;      // so little is filled out of the eight rows above it: they have to be straight
	const int b = y + high, gap = high - 32, clear = std::clamp(t - Pill::Clears, 0, Pill::Clear);
	const auto across = [&](int y, int h, int end, int mid, int flip) {      // from its left edge to its right one, in pieces of 64
		d2OwnPart(l, y, 64, h, end, flip, fades); int x = l + 64;
		for (; x + 64 < r; x += 64) d2OwnPart(std::min(x, r - 80), y, 64, h, mid, flip, fades);
		d2OwnPart(r - 64, y, 64, h, end, flip | 1, fades);
	};
	pillInks(p, t, k == Pill::Round);
	if (gap >= 32) {                                   // between the corners; what comes later lies on top
		int at = y + 16; const int end = b - 16;
		while (at < end) { const int left = end - at, h = left >= 64 ? 64 : 32; if (h > left) at = end - h; across(at, h, room[2] + 32, room[2], 0); at += h; }
	} else if (gap > 0) {
		for (int x = l + 16; ; x += 64) { const bool last = x + 64 >= r - 16; d2OwnPart(last ? r - 80 : x, y + high / 2 - 16, 64, 32, room[2], 0, fades); if (last) break; }
		for (int at = y + 16, end = b - 16; at < end;) { const int left = end - at, h = left >= 32 ? 32 : left >= 16 ? 16 : 8; if (h > left) at = end - h; d2OwnPart(l, at, 16, h, pillUnit(PillSide), 0, fades); d2OwnPart(r - 16, at, 16, h, pillUnit(PillSide), 1, fades); at += h; }
	}
	if (k < Pill::Round) { across(y, 32, pillUnit(k), pillUnit(PillEdge), 0); across(b - 32, 32, pillUnit(k), pillUnit(PillEdge), 2); }
	else { across(y, 32, pillUnit(PillTop), pillUnit(PillTopEdge), 0); across(b - 32, 32, pillUnit(PillLow), pillUnit(PillLowEdge), 0); }
	if (t < Pill::Opens + 4) for (int k = 0; k * 64 < p.w; ++k) d2OwnPart(128 - p.w / 2 + k * 64, y, 64, 32, pillUnit(PillWords + k), 0, false);
	Pill::Shows s; s.on = true; s.clear = clear * 16 / Pill::Clear;
	if (fades) {                                       // before that nothing of the page is seen
		s.left = std::max(0, l); s.right = std::min(255, r); s.top = std::clamp(y, 0, 191); s.bottom = std::clamp(eased(b, TilePage::Bar + 1, clear, Pill::Clear), 0, 191);
	}
	p.next = s;
}
void pillShows() {                                     // the blank that shows that scene
	const Pill::Shows &s = w->pill->next;
	if (!s.on) { REG_DISPCNT &= ~DISPLAY_WIN0_ON; REG_BLDCNT = BLEND_DST_BACKDROP; REG_BLDALPHA = 0; return; }
	WIN0_X0 = s.left; WIN0_X1 = s.right; WIN0_Y0 = s.top; WIN0_Y1 = s.bottom;
	WIN_IN = (WIN_IN & 0xFF00) | 0x3F; WIN_OUT = (WIN_OUT & 0xFF00) | (0x3F & ~2);      // outside of it the page's layer is not there
	REG_BLDCNT = BLEND_DST_BG0 | BLEND_DST_BG1 | BLEND_DST_BG2 | BLEND_DST_BG3 | BLEND_DST_BACKDROP; REG_BLDALPHA = (16 - s.clear) | s.clear << 8;      // (no layer is a first one: the pill's pieces alone are mixed)
	REG_DISPCNT |= DISPLAY_WIN0_ON;
}
void pillEnds() {                                      // the main loop
	Pill *const p = w->pill; if (!p) return;
	const int irq = enterCriticalSection(); w->pill = nullptr; leaveCriticalSection(irq);
	REG_DISPCNT &= ~DISPLAY_WIN0_ON; REG_BLDCNT = BLEND_DST_BACKDROP; REG_BLDALPHA = 0; d2RoomBack(p->room, Pill::Room); delete p;
}
#endif
bool rowKeeps() {                                      // the row stands, with nothing over it, and is written down
	if (d2BaseDimNow() || ms().theme != TWLSettings::EThemeDSi || ms().macroMode) return false;
#ifdef HOME_GUEST_HW
	if (!d2BaseRowsAt()) return false;                 // a part of the picture is lent
#endif
	w->way.reset(new (std::nothrow) RowWay); RowWay *const y = w->way.get(); if (!y) return false;
	d2OwnTake(); asks = true;
	for (int i = 0; i < 5 && !y->row.there; ++i) swiWaitForVBlank();
	asks = false; d2RowTake(nullptr); y->sunk = sunk; y->tile = navTileTexture(CURPOS); y->pictured = icon >= 0; y->tabbed = navTileTabbed(CURPOS); y->label = navTileWordTexture(); y->opens = std::max(6, navTileOpens());
	if (!y->row.there || !y->row.whole) { w->way.reset(); return false; }
	const u8 *const rows = FontGraphic::textBuf[0]; y->title = navRowTitle;
	memcpy(y->words, rows + RowWay::Top * 256, sizeof y->words); memset(y->bar, 0, sizeof y->bar); navFooterRows(y->bar + 256);
	return true;
}
void rowMeasure() {
	RowWay &y = *w->way; const NavRowTitle &r = y.title; const Heading &h = w->head; FontGraphic &large = r.large ? *largeFont : *smallFont;
	const std::u16string rows = r.lines > 1 ? r.text[0] + u" " + r.text[1] : r.text[0]; const size_t second = r.lines > 1 ? r.text[0].size() + 1 : 0;      // the row's title, which may end in points as well; where its second line begins
	y.own = r.lines && (w->one == rows || (rows.size() > 1 && rows.back() == u'…' && !w->one.compare(0, rows.size() - 1, rows, 0, rows.size() - 1))) && (!second || h.text.size() > second + (h.text == h.of ? 0 : 3)); y.keep = r.lines == 1 && h.word == &large && h.text == rows; y.same = !r.maker.empty() && r.maker == w->two; y.more = !w->two.empty();
	y.feet = r.top + footOf(large); y.all = h.word->calcWidth(h.text); y.second = w->down + More::Middle - compactFont->capCentreRow(); y.split = y.more ? (h.feet + w->down + More::Middle) / 2 : w->rows;
	y.edge = std::max(2, kept->boxEnd - std::max(kept->lineFirst + kept->lineRows, y.second + 12));      // so many of the box's last lines are its edge: words go behind it
	for (int i = 0; y.own && i < r.lines; ++i) { y.wide[i] = large.calcWidth(r.text[i]); y.small[i] = h.word->calcWidth(i ? std::u16string_view(h.text).substr(second) : second ? std::u16string_view(r.text[0]) : std::u16string_view(h.text)); }
	memset(y.full, 0xFF, sizeof y.full); y.bars[0] = y.bars[1] = false;
}
int keyRow(int row, int size) {                        // which line of the key at that size is this one of the frame at rest (tileLookGrown leaves out the others little by little)
	static const u8 up[10] = {0, 9, 17, 23, 29, 33, 37, 41, 43, 4}; int y = -1, f = kept->keyFirst;
	for (int i = 0; i <= row; ++i) { const int all = kept->rowOf[i] - f; y += 1 + all - (all * up[size] + 21) / 43; f = kept->rowOf[i] + 1; }
	return y;
}
bool inBand(int size) { return !size || size == 1 || size == 9; }      // the key is still nearly the row's: its word is the row's, below the tile
// The key of a folder's tile keeps its tab while it is nearly the row's: beside the tab its upper edge stands lower (nav_folder_source_y, which the tile and the frame in the row are made with), and comes up as the key grows.
void tabTo(u8 *field, int left, int wide, int size) {
	static const u8 drops[10] = {6, 4, 2, 1, 0, 0, 0, 0, 0, 5}; constexpr int Band = 24; const int drop = drops[size]; if (!drop) return;
	for (int y = Band - 1; y >= 0; --y) {              // from below: what a line is made from lies above it, or is itself
		u8 *const to = field + y * 256 + left;
		for (int x = 25; x < 31; ++x) { const int d = ((x - 24) * drop + 5) / 6; to[x] = y < d ? 0 : field[(y - d) * Band / (Band - d) * 256 + left + x]; }
		if (y < drop) memset(to + 31, 0, wide - 31); else if (const int from = (y - drop) * Band / (Band - drop); from != y) memcpy(to + 31, field + from * 256 + left + 31, wide - 31);
	}
}
// The next picture of the key, in the main loop: tile and frame as wide as they are then, and on the way in the line's words in the tile's letters, which grow into their places with it.
void keyMake(RowWay::Moves::Shot &k, int t) {
	RowWay &y = *w->way; RowWay::Moves &m = *y.moves; const int size = sizeOf(t); int wide = 0, high = 0; k.at = -1;
	if (!tileLookGrown(themeLookTheme(), *kept, size, m.field, wide, high)) return;
	if (y.tabbed) tabTo(m.field, 96 - sized(0, 96 - kept->frameLeft, size), wide, size);
	const int across = (wide + 15) & ~15, down = (high + 7) & ~7, x0 = 128 - across / 2;
	if (across * down > int(sizeof k.dots) || across > 256 || down > 104) return;
	memset(m.field + high * 256, 0, (down - high) * 256);
	if (!inBand(size) && m.low >= 0) {
		const int left = 96 - sized(0, 96 - kept->tileLeft, size), right = left + 64 + sized(0, kept->tileMore, size);      // the tile's edges; then its line 0 at rest: the word stands on the tile, never on what is below it
		const bool own = kept->flags & TileKept::Own; const int inner = own ? 4 - sized(0, 4, size) : 0;      // Persona 5: its field's lower edge comes up by 17 lines (tileLook.cpp, ownGrown), and its slanted sides are nearer to the tile's edges until it is as wide as the line
		const int line = own ? look.frameUp + 17 - sized(0, 17, size) : keyRow(std::min(look.frameUp + m.low, kept->frameRows - 1), size) - m.low;
		const int by = left - look.col * 8 + inner, end = right - (look.col + look.cols) * 8 - inner; int last = 0;
		const auto lay = [&](const u8 *from, int go, int first) {
			for (int l = 0; l < 24; ++l) if (line + l >= 0 && line + l < high) for (int x = std::max(left + 2, first); x < right - 2; ++x) if (x - go >= 0 && x - go < 256) if (const int v = from[l * 256 + x - go]) { m.field[(line + l) * 256 + x] = 16 + look.ink[v >> 2][v & 3]; last = std::max(last, x); }
		};
		lay(m.word, by, 0);
		int first = 256; for (int l = 0; l < 24; ++l) for (int x = 0; x < first; ++x) if (m.value[l * 256 + x]) first = x;
		if (first < 256 && first + end > last + 6) lay(m.value, end, 0);      // the value once there is room for it
	}
	u32 *to = reinterpret_cast<u32 *>(k.dots);
	for (int l = 0; l < down;) {                       // keyAt() shows it in the same pieces
		const int h = down - l >= 32 ? 32 : down - l >= 16 ? 16 : 8;
		for (int x = 0; x < across;) {
			const int n = h == 32 && across - x >= 64 ? 64 : across - x >= 32 ? 32 : 16;
			for (int r = 0; r < h; r += 8) for (int c = 0; c < n; c += 8) for (int i = 0; i < 8; ++i) { const u32 *const from = reinterpret_cast<const u32 *>(m.field + (l + r + i) * 256 + x0 + x + c); *to++ = from[0]; *to++ = from[1]; }
			x += n;
		}
		l += h;
	}
	k.wide = across; k.high = high; asm volatile("" ::: "memory"); k.at = t;
}
void keyAt(int top) {
	const RowWay::Moves &m = *w->way->moves; const int across = m.wide, down = (m.high + 7) & ~7, x0 = 128 - across / 2; int unit = m.seen ? m.room : room[2];
	for (int l = 0; l < down;) {
		const int h = down - l >= 32 ? 32 : down - l >= 16 ? 16 : 8;
		for (int x = 0; x < across;) { const int n = h == 32 && across - x >= 64 ? 64 : across - x >= 32 ? 32 : 16; d2OwnSprite(x0 + x, top + l, n, h, unit); unit += n * h / 128; x += n; }
		l += h;
	}
}
void lowerGoes(int t) {                                // the lower screen as it is in this refresh, in the main loop: the lines that change wait for the blank
	RowWay::Moves &m = *w->way->moves; const int end = boxEnd(t);
	const int was = m.end; m.end = end;
	if (!tileLookEdge(*kept, m.row, m.page, end, m.to, m.which, was)) {      // no movement in this theme: at once, half way
		memset(m.which, 0, sizeof m.which); const u16 *const from = (t >= 4) != w->way->back ? m.page : m.row;
		for (int l = 0; l < TilePage::Bar; ++l) if (memcmp(m.to + l * 256, from + l * 256, 512)) { tonccpy(m.to + l * 256, from + l * 256, 512); m.which[l >> 5] |= 1u << (l & 31); }
	} else if (kept->shutTo > kept->shutFrom && end != was && end > kept->boxEnd && end < tileLookWide(*kept)) {
		// Some themes also paint the pointer into the row. Follow the moving edge with the page's already repaired strip under the sprite.
		const int x = kept->shutFrom, bytes = 2 * (kept->shutTo - x), shift = end - kept->boxEnd;
		for (int l = std::max(0, std::min(kept->shutLeft, kept->shutRight) - 8); l <= kept->boxEnd; ++l) {
			const int y = l + shift;
			memcpy(m.to + y * 256 + x, m.page + l * 256 + x, bytes);
			m.which[y >> 5] |= 1u << (y & 31);
		}
	}
	u32 any = 0; for (const u32 v : m.which) any |= v;
	asm volatile("" ::: "memory"); m.lines = any; asm volatile("" ::: "memory"); m.edge = t;
}
void wayDraws() {                                      // what the refresh that comes next has to have: the box's edge of the scene that waits, and the key of the two after it
	RowWay &y = *w->way; RowWay::Moves &m = *y.moves; const int t = y.at, end = TileScene::Refreshes;
	if (!m.lines && m.edge != t) lowerGoes(t);
	if (y.grows) for (int n = t + 1; n <= t + 2 && n < end; ++n) if (const int size = sizeOf(n); size && size != 8 && m.shot[n & 1].at != n && size != m.is) keyMake(m.shot[n & 1], n);
}
} // namespace
bool tilePageGivesWay() { if (!pictures || !pictures->whole || (wayNow() && wayNow()->moves)) return false; pictures.reset(); return true; }
namespace {
void wayStarts() {
	RowWay::Moves &m = *w->way->moves;
	threadPrepare(&m.worker, [](void *) { RowWay::Moves &m = *w->way->moves; while (!m.stop) { wayDraws(); if (m.edge == w->way->at || m.lines) threadWaitForVBlank(); } return 0; }, nullptr, m.stack + sizeof m.stack, MAIN_THREAD_PRIO - 4);
	threadAttachLocalStorage(&m.worker, nullptr); m.works = true; threadStart(&m.worker);
}
void wayEnds() {                                       // what it needed is given back
	RowWay &y = *w->way; if (!y.moves) return;
	if (y.moves->works) { y.moves->stop = true; threadJoin(&y.moves->worker); y.moves->works = false; }
#ifdef HOME_GUEST
	pictures.reset();
#endif
	const int room = y.moves->room; const int irq = enterCriticalSection(); std::unique_ptr<RowWay::Moves> old = std::move(y.moves); leaveCriticalSection(irq);
	d2RoomBack(room, RoomUnits);
}
bool wayReady(int next) {                              // the interrupt: the key of that refresh is written
	const RowWay &y = *w->way; if (!y.grows || !y.moves || next >= TileScene::Refreshes) return true;
	const int size = sizeOf(next); return !size || size == 8 || size == y.moves->is || y.moves->shot[next & 1].at == next;
}
// What the way needs while it goes, and gives back afterwards. to: the lower screen as it stands.
bool wayTake(bool back) {
	RowWay &y = *w->way; y.back = back; y.at = 0; y.moves.reset(new (std::nothrow) RowWay::Moves); if (!y.moves) return false;
	RowWay::Moves &m = *y.moves; const bool still = !back && rowStill();      // read and compared while the row rested
	u16 *const to = m.to = still ? ThemeTextures::bgMainAsRead() : ThemeTextures::beginBgMainModify();
	m.end = back ? kept->boxEnd : tileLookWide(*kept);
	if (!picturesThere(back || still ? nullptr : to, HG_GUEST_VALUE(nullptr, back ? to : nullptr))) { if (pictures && !pictures->whole) pictures.reset(); y.moves.reset(); return false; }
	m.row = pictures->row; m.page = pictures->page;
	y.grows = !y.whole && kept->grows && room[2] >= 0 && (m.room = d2RoomTake(RoomUnits, nullptr)) >= 0;
	rowMeasure(); y.home = (y.own || y.pictured) && !TilePage::line();
	if (!back) wayMark(4);
	if (y.grows) {
		TilePage::chosen(m.word, m.value); int first = 256, last = 0; for (int i = 0; i < int(sizeof m.word); ++i) if (m.word[i]) { m.low = i >> 8; first = std::min(first, i & 255); last = std::max(last, i & 255); }
		y.keyX = 128 - std::max(0, last - first + 1) / 2;
		keyMake(m.shot[1], 1);
	}
	wayStarts();                                       // the second one is written while the first is shown
	return true;
}
bool wayWork() {                                       // the main loop's part, once a pass. false: nothing left to do
	RowWay *const y = wayNow(); if (!y || !y->moves) return false;
	RowWay::Moves &m = *y->moves;
	if (y->at < TileScene::Refreshes || m.edge != y->at || m.lines) return true;
	if (y->back) return false;                         // the row stands, and the page goes altogether
	if (!y->on) wayEnds();
	return bool(y->moves);
}
// ---- the same, in the interrupt
void keyTakes(const TileScene &s) {                    // the size the key has in this refresh. Not written in time: it keeps the one it has
	RowWay &y = *w->way; if (!y.grows || !y.moves) return;
	RowWay::Moves &m = *y.moves; const int size = sizeOf(s.at); RowWay::Moves::Shot &k = m.shot[s.at & 1];
	if (!size || size == 8) { m.is = size; return; }
	if (size == m.is || k.at != s.at) return;
	m.seen ^= 1; armCopyMem32(d2RoomAt(m.seen ? m.room : room[2]), k.dots, k.wide * ((k.high + 7) & ~7)); m.is = size; m.wide = k.wide; m.high = k.high;
}
struct Band { const u8 *from; int rows, top, left, right, by; };     // rows of 256 dots; the screen's line of the first one; the columns of them that count, and how far to the right they go
void wordsGo(const TileScene &s) {                     // the words of the title box and the bar in this refresh, into the page of words that is not shown
	RowWay &y = *w->way; const int page = d2TextShown() ^ 1, t = s.at, a = s.row, end = boxEnd(t); const bool on = !y.back, still = a <= 0 || a >= TileScene::Gone;
	Band b[9]; int n = 0, inBox = 0;
	const auto ofRow = [&](int top, int rows, int right, int down) { if (rows > 0) b[n++] = {y.words + (top - RowWay::Top) * 256, std::min(rows, RowWay::Low - top), top + down, 0, 256, right}; };
	const auto ofPage = [&](int top, int rows, int right, int down, int c0 = 0, int c1 = 256) { if (rows > 0) b[n++] = {y.page + top * 256, std::min(rows, w->rows - top), top + down, c0, c1, right}; };
	if (a >= TileScene::Gone) ofPage(0, w->rows, 0, 0);
	else if (a <= 0) ofRow(RowWay::Top, RowWay::Low - RowWay::Top, 0, 0);
#ifndef HOME_GUEST
	else if (w->pill) { ofRow(RowWay::Top, RowWay::Low - RowWay::Top, -a, part(0, -27, a)); ofPage(0, std::clamp(w->pill->y(t), 0, w->rows), 0, 0); }      // it is left behind by the notice on its way down
#endif
	else if (!y.own) { ofRow(RowWay::Top, RowWay::Low - RowWay::Top, -a, part(0, -27, a)); ofPage(0, w->rows, TileScene::Gone - a, 0); }
	else {                                             // the title goes up into the short box, the maker's line with it, and the line above leaves behind the upper edge
		const NavRowTitle &r = y.title; const Heading &h = w->head; const bool two = r.lines > 1;
		const auto second = [&](int from, int to) { return !two ? part(from, to, a) : on ? eased(from, to, t - 1, 10) : eased(to, from, t, 5); };      // of two lines the first makes room before the other comes up beside it, and goes down after it
		const auto across = [&](int from, int to) { return !two ? part(from, to, a) : on ? eased(from, to, t, 6) : eased(to, from, t - 1, 9); };
		ofRow(RowWay::Top, r.top - RowWay::Top, 0, part(0, -27, a));
		int least = 0;                                 // the maker's line keeps its distance from the title's second one, and stands behind the lower edge for a moment rather than among its letters
		for (int i = 0; i < r.lines; ++i) {
			const int middle = 128, was = y.feet + i * r.high;
			if (y.keep) { ofRow(r.top, r.high, part(0, h.x - (middle - y.wide[i] / 2), a), part(was, h.feet, a) - was); continue; }
			const int small = y.small[i], left = i ? h.x + y.all - small : h.x, to = left + small / 2, half = y.wide[i] / 2 + 10, goes = across(middle, to), x = on || half > middle ? goes : std::clamp(goes, half, 256 - half), stands = i ? second(was, h.feet) : part(was, h.feet, a);      // (the row's letters are larger: they never go out at the side)
			if (i) least = stands + r.makerTop - was;
			if (on) ofPage(0, y.split, x - to, stands - h.feet, left, left + small); else ofRow(r.top + i * r.high, r.high, x - middle, stands - was);      // the letters change when they leave, never where they land
		}
		if (y.same) ofRow(r.makerTop, r.makerHigh, across(128, h.mid) - 128, std::max(least, std::min(second(r.makerTop, y.second), y.second + end - kept->boxEnd)) - r.makerTop);      // never nearer to the lower edge than it is at rest
		else {                                         // the lower edge goes up over the row's line; the page's comes out from behind it, and goes back there
			const int hidden = std::max(0, end - y.second);
			if (r.makerHigh) ofRow(r.makerTop, r.makerHigh, 0, kept->up ? 0 : on ? 31 * t / 2 : eased(22, 0, t - 3, 8));
			if (y.more) ofPage(y.split, w->rows - y.split, 0, on ? eased(hidden, 0, t - 3, 8) : eased(0, hidden, t, 4));
		}
	}
	inBox = n;
	alignas(4) u8 row[256]; u32 *const full = y.full[page & 1];
	for (int l = 0; l < RowWay::Bar; ++l) {
		bool any = false;
		for (int i = 0; i < n; ++i) if (const int k = l - b[i].top; k >= 0 && k < b[i].rows) {
			const bool box = i < inBox; if (box && !still && (l <= RowWay::Top || l >= end - y.edge)) continue;
			if (!any) memset(row, 0, sizeof row);
			any = true; const u8 *const from = b[i].from + k * 256;
			if (still && box) { memcpy(row, from, 256); continue; }
			for (int x = std::max(8, b[i].left + b[i].by), to = std::min(248, b[i].right + b[i].by); x < to; ++x) row[x] |= from[x - b[i].by];
		}
		const u32 bit = 1u << (l & 31); u32 &is = full[l >> 5];
		if (!any) { if (!(is & bit)) continue; memset(row, 0, sizeof row); is &= ~bit; } else is |= bit;
		d2TextRows(page, row, 1, l);
	}
	if (!y.bars[page & 1]) { memset(row, 0, sizeof row); d2TextRows(page, row, 1, RowWay::Bar); y.bars[page & 1] = true; }
	if (t <= 8) barRoll(page, (on ? y.bar : y.pageBar) + 256, (on ? y.pageBar : y.bar) + 256, true, true, t);      // (once more when it has arrived: there are two pages)
	wordsDue = page;
}
void rowGoes(const TileScene &s) {                     // the row's last scene, so many dots to the left; its key becomes the page's frame, and the game's picture flies into the box
	const RowWay &y = *w->way; const int a = s.row, size = y.grows && y.moves ? y.moves->is : 0, end = boxEnd(s.at); const bool tip = kept->tipHigh && w->tip[0] >= 0 && w->tip[1] >= 0, moves = a > 0;
	const int up = !y.back && s.at < 3 ? 0 : -y.sunk;  // the tile comes up again
	d2RowBack(y.row, -a);
	const D2Row::Piece *game = nullptr;               // on a folder's tile there are cards behind it, of its size: it is the last of them
	const D2Row::Piece *word = nullptr; for (int i = 0; i < y.row.n; ++i) if (y.row.is[i].owner == y.label) word = &y.row.is[i];
	const auto onTile = [](const D2Row::Piece &p) { return p.w == 32 && p.h == 32 && p.y >= 88 && p.x >= 104 && p.x <= 120; };
	for (int i = 0; i < y.row.n; ++i) if (onTile(y.row.is[i])) game = &y.row.is[i];
#ifndef HOME_GUEST
	if (y.whole) {
		for (int i = 0; i < y.row.n; ++i) { const D2Row::Piece &p = y.row.is[i]; if (p.x < 88 || p.x + p.w > 168 || p.y + p.h > 88 || !moves || (!tip && end == tileLookWide(*kept))) d2RowPiece(p, -a, p.owner == y.tile || onTile(p) ? up : 0); }
		if (moves && tip) { const int pull = sized(0, kept->tipHigh, sizeOf(s.at)); tipAt(kept->tipY + end - kept->boxEnd - pull, pull); }
		return;
	}
#endif
	const auto with = [&](const D2Row::Piece &p) { return &p == game || (onTile(p) && (!y.pictured || (!size && (!y.tabbed || (p.owner == game->owner && p.u == game->u && p.v == game->v))))); };      // the picture's shadow goes with it, and so does the picture where the row draws it a second time; a folder's cards stay on the tile when only the picture flies
	const int toX = w->iconX, toY = w->iconY;
	const auto flies = [&](D2Row::Piece p) {
		if (y.pictured) { d2RowPiece(p, part(0, toX - game->x, a), part(up, toY - game->y, a)); return; }
		if (size && !inBand(size)) return;              // a page that is not this tile's: the picture stays with the row and goes with it, out through the key's opening
		const int cut = std::max(0, 96 + y.opens - sized(0, 96 - kept->frameLeft, size) - (p.x - a));
		if (cut >= p.w) return;
		p.x += cut; p.w -= cut; if (!(p.flip & GL_FLIP_H)) p.u += cut;
		d2RowPiece(p, -a, up);
	};
	for (int before = 0; before < 2; ++before) {
		if (before) d2Over();                          // before the page's tiles
		for (int i = 0; i < y.row.n; ++i) {
			const D2Row::Piece &p = y.row.is[i];
			if ((p.x >= 88 && p.x + p.w <= 168) != before) continue;
			if (!before) d2RowPiece(p, -a, 0);
			else if (with(p)) { if (!size) flies(p); }
			else if (p.y + p.h > 88 ? !size : !moves || (!tip && end == tileLookWide(*kept))) d2RowPiece(p, 0, p.owner == y.tile || onTile(p) ? up : 0);      // the key and what lies on it; the pointer, which goes with the box
		}
	}
	if (size == 8) frameAt(s); else if (size) keyAt(sized(kept->keyLine, s.frameY, size));
	if (word && size && inBand(size)) {                // the key's word stays with it while the key is nearly the row's: it goes towards its place on the tile, or comes from there. Another line's does not become it: it comes up behind the key's lower edge
		const int t = s.at, x = 96 - sized(0, 96 - kept->tileLeft, size) + look.pad, bottom = sized(kept->keyLine, s.frameY, size) + y.moves->high; const bool same = y.home || (!y.back && (y.own || y.pictured));
		D2Row::Piece p = *word; const int down = bottom - (kept->keyLine + kept->keyLast - kept->keyFirst + 1) + (same ? 0 : y.back ? eased(14, 0, t - 4, 4) : 7 * t);
		if (!same) p.h = std::min<int>(p.h, bottom - 3 - p.y - down);
		if (p.h > 0) d2RowPiece(p, !same ? 0 : !y.back ? (x - y.keyX) / 2 : (x - y.keyX) * (3 - std::clamp(t - 4, 0, 3)) / 3, down);
	}
	if (size) for (int i = 0; i < y.row.n; ++i) if (with(y.row.is[i])) flies(y.row.is[i]);
	if (moves && tip) {
		// The pointer belongs to the game tile. Slide it under the moving edge with the same easing, in either direction.
		const int pull = sized(0, kept->tipHigh, sizeOf(s.at));
		tipAt(kept->tipY + end - kept->boxEnd - pull, pull);
	}
}
} // namespace
int TileHost::rowTop(int at) { return look.top + boxEnd(at) - kept->boxEnd; }
bool TileHost::pageLeaves() {
	RowWay *const y = wayNow();
	if (stage != On || !y) return false;
	if (y->on) return y->back && !TilePage::hasLeft();
	if (icon != iconNext || !TilePage::stands()) return false;
#ifdef HOME_GUEST_HW
	homeEndingCancel();                                // a no to "Close game?": what was made ready for the yes lies where the way back wants to be
#endif
	for (int i = 0; i < 20 && wayWork(); ++i) swiWaitForVBlank();      // what the way in has left
	if (y->moves || !wayTake(true)) return false;
	y->on = true;
	if (TilePage::leave()) return true;
	y->on = y->back = false; wayEnds(); return false;
}
static void wordsClear() { clearText(false); FontGraphic::textTouched[0] = true; updateText(false); }      // seen at the next refresh, with the box in its other size
#ifndef HOME_GUEST
static bool outOfNotice = false;
void tilePageOutOfNotice() { outOfNotice = true; }
bool tilePageUp() { return stage != Off; }
#endif
bool tilePageOpen(TileTable &table, int withIcon, int first) {
#ifndef HOME_GUEST
	const bool notice = std::exchange(outOfNotice, false);
#endif
	wayMark(0); if (stage != Off || !(kept = themeLookNow()) || !(w = new (std::nothrow) Worn)) return false;
	wayMark(1);
	tileLookOf(*kept, look);
	icon = iconNext = navTilePicture(withIcon) ? withIcon : -1; wordsDue = wordsHeld = -1;
	const bool row = Ways && rowKeeps();      // then everything is made ready behind it
	wayMark(2); dimWas = d2BaseDim(0);
	d2LayerTake();
	for (int i = 0; i < 3; ++i) room[i] = d2RoomTake(RoomUnits, nullptr);     // without the last one pages change at once
	bool good = room[0] >= 0 && room[1] >= 0 && TilePage::open(table, look, first);
	wayMark(3);
	if (good && row) {
		inks();
#ifndef HOME_GUEST
		if (notice && pillTake()) w->way->whole = true;
#endif
		if (wayTake(false)) { wayMark(5); wordsDue = -1;
#ifndef HOME_GUEST
			for (int i = 0; w->pill && i < 24 && !hudNoticeFell(); ++i) swiWaitForVBlank();      // it is still on the top screen
#endif
 w->way->on = true; TilePage::show(true, sooner); stage = On; sunk = 0; return true; }
#ifndef HOME_GUEST
		pillEnds();
#endif
		inksBack(); w->way.reset();
	}
	if (good && !shortBox(ThemeTextures::beginBgMainModify())) { TilePage::close(); good = false; }
	if (!good) { roomsBack(); d2LayerBack(); d2BaseDim(dimWas); navSheetUnderAside(false); navFooterAside(false); stage = Off; delete w; w = nullptr; return false; }
	// No space for the moving row. The new words are already on the hidden
	// text page. Keep the old row intact until the page can take its place.
	navFooterAside(true); navSheetUnderAside(true); sunk = 0;
	ThemeTextures::commitBgMainModify();
	inks(); TilePage::show(false, sooner); stage = On;
	return true;
}
void tilePageRowNamed(const std::string &folder) {
	static const std::string *says; says = &folder; RowWay *const y = wayNow(); if (!y || y->on || y->moves) return;
	if (const u8 *const rows = navTextAhead([] { titleUpdate(true, *says, CURPOS, true); updateText(false, false); })) { memcpy(y->words, rows + RowWay::Top * 256, sizeof y->words); y->title = navRowTitleAhead; }
}
void tilePagePressed(bool down) { if (down) wayMark(-1); sooner = 0; sunk = down && stage == Off ? 2 : 0; }
bool tilePageAhead() {
#ifdef HOME_GUEST
	if (stage != Off || themeLookYields()) return false;      // (a key or a tap first: with one waiting this work was given up, and begun again at once)
	if (themeLookStep()) return true;
	const TileKept *const is = themeLook(); if (!is) return false;
	kept = is; if (apart.there() || apart.tried == is->sum) return false;
	apart.tried = is->sum; if (picturesThere(nullptr)) apart.keeps(*pictures);
	pictures.reset(); return true;
#else
	const TileKept *const is = stage == Off ? themeLook() : nullptr;
	if (!is) return false;
	kept = is; if (!pictures || !pictures->whole || pictures->sum != is->sum) return picturesThere(nullptr);
	static u32 wrote = 0; const u32 now = d2BaseStamp();
	if (rowStill() || ThemeTextures::bgMainCommitQueued()) return false;
	if (now != wrote) { wrote = now; return false; }   // just written: once it rests
	const bool there = picturesThere(ThemeTextures::beginBgMainModify()); if (there) { pictures->stamp = now; pictures->same = true; }
	return there;
#endif
}
int tilePageSinks() { return sunk; }
TileEvent tilePagePass() {
#ifndef HOME_GUEST
	if (stage == On && w->pill && w->pill->over && !w->pill->next.on) { swiWaitForVBlank(); pillEnds(); }
#endif
	wayWork(); return TilePage::pass();
}
void tilePageClose() {
	if (stage != On) return;
#ifndef HOME_GUEST
	pillEnds();
#endif
	if (RowWay *const y = wayNow(); y && y->on && y->back && TilePage::hasLeft()) {      // the row stands there already, as its last scene
		for (int i = 0; i < 10 && wayWork(); ++i) swiWaitForVBlank();
		swiWaitForVBlank(); stage = Off;
		for (int i = 0; i < 2; ++i) swiWaitForVBlank();
		wayEnds(); TilePage::close(); inksBack(); roomsBack(); navFooterAside(false); d2LayerBack();
		clearText(false); FontGraphic::textTouched[0] = true;
		delete w; w = nullptr; return;
	}
	stage = Bare;
	for (int i = 0; i < 3; ++i) swiWaitForVBlank();
	TilePage::close();
	tex().copyBottomBg(2, ThemeTextures::beginBgMainModify());      // made ready behind the page: its words, its box and the row's change together
	wordsClear();                                      // the caller may load a list first, and that fades
	if (wayNow()) wayEnds();
	inksBack(); roomsBack();
	ThemeTextures::commitBgMainModify();
	d2BaseDim(dimWas); navSheetUnderAside(false); navFooterAside(false);
	d2LayerBack();
	stage = Off;
	delete w; w = nullptr;
}

// for pages that open one out of another (tilePages.h)
bool TileHost::pageOpen(TileTable &table, int icon, int line, int dir) {
	if (stage != On) return tilePageOpen(table, icon, line);
	iconNext = navTilePicture(icon) ? icon : -1;
	return TilePage::turn(table, line, dir);
}
TileEvent TileHost::pagePass() { return tilePagePass(); }
void TileHost::pageClose() { tilePageClose(); }
void TileHost::sound(TileDid did) {
	if (did == TileDid::Bump) snd().playRowEnd(); else if (did == TileDid::Back) snd().playBack(); else snd().playSelect();
}

// ------------------------------------------------------------------ the vertical blank
unsigned tilePagePad(unsigned pad) {
	if (stage == Off) {                                // B, while the page is made ready: it counts once the page is there
		static unsigned was = 0; if (sunk) sooner |= pad & ~was & KEY_B; was = pad;
		return pad;
	}
#ifndef HOME_GUEST
	if (stage == On && w->pill) return pad & KEY_SELECT;      // the page is being uncovered: what is held then counts as soon as it is
#endif
	const unsigned select = pad & KEY_SELECT;          // not the page's alone: who tells a tap from SELECT held for the brightness has to see it for as long as it is down
	if (stage != On) return select;
	static touchPosition pen;
	if (pad & KEY_TOUCH) touchRead(&pen);
	return TilePage::keys(pad, pen.px, pen.py) | select;
}
static bool drawn = false, held = false;               // the scene that waits has the page; it goes on waiting, for the box's edge of its refresh is not written yet
bool tilePageHolds() {
	static int stood = 0; const RowWay *const y = stage == On ? wayNow() : nullptr;
	held = drawn && y && y->moves && y->moves->edge != y->at && stood < 30; stood = held ? stood + 1 : 0;
	return held;
}
#ifdef HOME_GUEST                                      // by name: no pointer may be called in the interrupt of a waiting game
#include "../pages/coverPage.h"
#else
void (*volatile tilePageAlso)() = nullptr;
#endif
bool tilePageFrame(bool &again) {
	static bool was = false;
	if (stage == Off) {
		if (Ways && asks) { asks = false; d2RowTake(&w->way->row); again = true; }
		if (was) { was = drawn = false; again = true; }
		return false;
	}
	TileScene s;
	if (const RowWay *const y = wayNow(); stage == On && drawn && y && (held || (y->on && !wayReady(y->at + 1)))) { held = false; again = false; return true; }      // the whole picture stands a refresh longer rather than one part of it alone
	held = false;
	if (stage != On || !TilePage::scene(s)) { d2Begin(); d2End(); drawn = false; was = true; return true; }
	RowWay *y = wayNow(); if (y && !y->on) y = nullptr;
	if (y) {
		if (s.at == 1 && !y->back) { navFooterAside(true); wayMark(6); }      // (its sprites are away with the next blank, which shows this scene)
		keyTakes(s);
		if (s.at) wordsGo(s);
		if (s.row < TileScene::Gone) { d2Begin(); rowGoes(s);
#ifndef HOME_GUEST
			if (w->pill) pillGoes();
#endif
			d2End(); drawn = was = true; again = false; y->at = s.at; return true; }
		if (!y->back) { y->on = false; w->pageOld[0] = w->pageOld[1] = true; }      // it stands: a refresh early where the last step is no whole dot
		y->at = y->back ? s.at : TileScene::Refreshes;
	}
#ifndef HOME_GUEST
	if (w->pill && !w->pill->over) again = true;
#endif
	if (s.changed || !drawn || again || wordsDue >= 0) {
		d2Begin();
		if (!TilePage::turning()) icon = iconNext;
		if (const int mine = icon >= 0 ? icon : iconNext; mine >= 0) drawIcon(w->iconX, w->iconY, mine);
		d2Over();
		frameAt(s);
#ifdef HOME_GUEST
		if (coverFrames) coverFrame();
#else
		if (tilePageAlso) tilePageAlso();
#endif
		if (s.wordY < 192) for (int k = 0; k < 4; ++k) d2OwnSprite(s.wordX + k * 64, s.wordY, 64, 32, room[2] + k * 16);
#ifndef HOME_GUEST
		if (w->pill && !w->pill->over) pillGoes();
#endif
		d2End();
		drawn = true;
	}
	was = true; again = false;
	return true;
}
bool tilePageBlank() {
	if (!drawn) return false;
	TilePage::blank();
#ifndef HOME_GUEST
	if (w->pill) pillShows();
#endif
	if (RowWay *const y = wayNow(); y && y->moves && y->moves->lines) { d2BaseLines(y->moves->to, y->moves->which); y->moves->lines = false; }
#ifdef TILE_COUNTS
	{ const u32 at = REG_VCOUNT < 192 ? REG_VCOUNT + 263 : REG_VCOUNT; u32 &most = tileCount.showLine[tileCount.mode]; most = std::max(most, at); }
#endif
	if (wordsDue >= 0) { d2TextShow(wordsDue); wordsDue = -1; }
	return true;
}

void tilePageIsr() {                                   // from the first line of the blank to here
#ifdef TILE_COUNTS
	static u32 lateWas = 0; const u32 v = REG_VCOUNT, t = (v >= 192 ? v - 192 : v + 71) * 2130, m = tileCount.mode;
	if (stage == On) { tileCount.isrTicks[m] += t; tileCount.isrMost[m] = std::max(tileCount.isrMost[m], t); tileCount.late[m] += d2Stats.late - lateWas; }
	lateWas = d2Stats.late;
#endif
}

// ------------------------------------------------------------------ the test's pages
#ifndef TILE_TESTS
void tilePageTest(void (*)()) {}
#else
namespace {
#ifdef TILE_COUNTS
void heapNote(bool opened = false) {
	const auto i = mallinfo(); const auto top = reinterpret_cast<uintptr_t>(sbrk(0)), end = reinterpret_cast<uintptr_t>(fake_heap_end); const u32 h = u32(i.fordblks) + (end > top ? u32(end - top) : 0);
	if (opened) tileCount.heapOpen = h;
	if (!tileCount.heapLeast || h < tileCount.heapLeast) tileCount.heapLeast = h;
}
#else
inline void heapNote(bool = false) {}
#endif
const int sizes[] = {1, 2, 4, 12, 80, 1800};
#ifndef HOME_GUEST
struct TestNames : WriteName::Source {                      // a folder with a few games in it, for the keyboard
	static constexpr const char *in[] = {"Mario Kart DS (USA).nds", "Mario Party DS (USA).nds", "New Super Mario Bros. (USA).nds"}, *by[] = {"Best", "Nintendo DS", "Pokemon"};
	int inside() override { return 3; }
	std::string_view insideName(int i) override { return in[i]; }
	int beside() override { return 3; }
	std::string_view besideName(int i) override { return by[i]; }
	int wide(std::u16string_view t) override { return TileHost::wide(t, true); }
};
std::unique_ptr<TileSheet> testWrite() {
	WriteName::Start s; s.name = "Nintendo"; s.usual = STR_RN_FAVOURITES + " Family Kids Later";
	auto p = std::make_unique<WriteSheet>(std::make_unique<TestNames>(), s, [](const std::string &n) { return n == "No" ? pageWords(STR_RN_CANT) : std::u16string(); });
	return p;
}
#endif
struct Test : TileSheet {
	const int n; int state[80] = {};
	static std::u16string text(const char *t) { return FontGraphic::utf8to16(t); }
	explicit Test(int lines) : n(lines) {
		static const char *const titles[] = {"Updates", "Start it now?", "Paper Boat", "Options", "Cheats", "Games"};
		int i = 0; while (sizes[i] != n) ++i;
		title = text(titles[i]); back = text("Back"); if (n == 4 || n == 12) name = text(n == 4 ? "Small Lamp Studio" : "Paper Boat");
		for (int k = 0; k < 80; ++k) state[k] = k % 7 == 3;
	}
	int lines() override { return n; }
	int states(int i) const { return n == 12 ? i == 0 ? 3 : i == 3 || i == 4 ? 2 : i == 1 || i == 11 ? 0 : -2 : n == 80 ? -2 : 0; }   // -2: On and Off
	void line(int i, TileLine &to) override {
		static const char *const things[12] = {"Small Lamp", "Paper Boat", "Red Kite", "Glass Marble", "Tin Drum", "Blue Umbrella", "Clockwork Bird", "Wooden Top", "Snow Globe", "Silver Bell", "Old Lighthouse", "Green Bicycle"};
		static const char *const options[12] = {"Language", "Change buttons", "Original colors", "Run in", "CPU speed", "Faster loading", "Wide screen", "Sound in the background", "Clock", "Extra memory", "Direct boot", "Reset settings"};
		static const char *const choices[3][3] = {{"English", "Fran\u00E7ais", "Deutsch"}, {"DS mode", "DSi mode"}, {"67 MHz", "133 MHz"}};
		if (n == 1) { to.word = text("Check again"); to.say = text("You have the newest version"); to.does = text("Check"); }
		else if (n == 2) { to.word = text(i ? "Start Paper Boat" : "Cancel"); to.say = text("Last saved 12 minutes ago"); to.does = text(i ? "Start" : "OK"); }
		else if (n == 4) { static const char *const w[4][3] = {{"Play", "", ""}, {"Save", "1", ""}, {"Cheats", "2 on", ""}, {"Manual", "", "44 pages"}}; to.word = text(w[i][0]); to.value = text(w[i][1]); to.say = text(w[i][2]); to.on = i == 2; to.does = text(i ? "Open" : "Play"); }
		else if (n == 12) {
			to.word = text(options[i]);
			if (const int s = states(i); s > 0) { to.value = text(choices[i ? i - 2 : 0][state[i] % s]); to.turns = true; to.does = text("Change"); }
			else if (!s) to.does = text(i == 1 ? "Open" : "Reset");
			if (i == 4 && !state[3]) { to.pale = true; to.turns = false; to.does.clear(); to.say = text("Only in DSi mode"); }
		} else if (n == 80) { to.word = text("Swap Item "); to.word += text(std::to_string(i + 1).c_str()); if (i == 40) to.word = text("Always Have The Clockwork Bird From The Start"); if (i == 1 || i == 40) to.say = text("Hold L and press Up to have it, L and Down to give it back"); }
		else {
			const int a = i % 12, b = i / 12 % 12; to.word = text(things[a]) + text(" & ") + text(things[b]); if (i >= 144) to.word += text((" " + std::to_string(i / 144 + 1)).c_str());
			to.does = text("Open");
		}
		if (states(i) == -2) { to.on = state[i]; to.value = text(state[i] ? "On" : "Off"); to.does = text(state[i] ? "Turn off" : "Turn on"); }
	}
	bool turn(int i, int by) override { const int s = std::abs(states(i)); if (!s || (n == 12 && i == 4 && !state[3])) return false; state[i] = ((state[i] + by) % s + s) % s; return true; }
	static TileGo go(Test *p, bool instead) { std::unique_ptr<TileSheet> page(p); return !p ? TileGo() : instead ? TileGo::instead(std::move(page)) : TileGo::open(std::move(page)); }
	TileGo press(int i) override {                     // the pressed line's word is the next page's title, but for the question
		if (states(i) == -2) { turn(i, 1); return {}; }
		if (n == 2) return TileGo::back();
		static const int after[] = {2, 12, 80, 1800}; Test *const p = new (std::nothrow) Test(n == 4 ? after[i] : n == 12 ? i == 1 ? 1 : 2 : 4);
		if (p && p->n != 2) { TileLine l; line(i, l); p->title = l.word; }
		return go(p, false);
	}
	TileGo key(unsigned keys, int) override {
		const std::string drive = sys().isRunFromSD() ? "sd:" : "fat:";
		if (keys & KEY_START) return TileGo::open(sheetNews(drive + PorchPack::WhatsNew::kPath, "0.11", "0.16"));      // a text, if the card has one
		if (keys & KEY_SELECT) return TileGo::open(sheetHistory(drive + PorchPack::History::kPath, "0.15"));
#ifndef HOME_GUEST
		if (keys & KEY_Y) return TileGo::open(testWrite());      // the keyboard
#endif
		int i = 0; while (sizes[i] != n) ++i; return keys & KEY_X ? go(new (std::nothrow) Test(sizes[(i + 1) % 6]), true) : TileGo(); }
};
} // namespace
void tilePageTest(void (*beside)()) {
#if defined(TILE_COUNTS) && !defined(HOME_GUEST)
	themeLookTest();
#endif
	std::unique_ptr<TileSheet> first(new (std::nothrow) Test(12)); if (!first) return;
	first->icon = CURPOS;
	if (!TilePages::open(std::move(first))) return;
	heapNote(true);
	while (TilePages::pass()) {
		beside();
		bgOperations(true);
		if (static u8 rounds = 0; !(++rounds & 15)) heapNote();
	}
}
#endif
#endif
