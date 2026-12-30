// The keyboard, drawn (writePage.h).
#ifdef WIDE_TILES
#include "writePage.h"
#include "pageWords.h"
#include "../language.h"
#include <algorithm>
#include <cstring>
#include <new>
#ifdef __arm__
#include <nds/interrupts.h>
#include <nds/input.h>
#else
#include "tilePageHost.h"
#endif
using namespace WriteName;
namespace {
// The four keys without letters, in whole dots: a row's bits, the first dot highest of `wide`.
struct Mark { u8 wide, high; u16 rows[8]; };
constexpr Mark erase = {15, 7, {0x0400, 0x0C00, 0x1FFF, 0x3FFF, 0x1FFF, 0x0C00, 0x0400}}, done = {11, 8, {0x001, 0x003, 0x006, 0x40C, 0x618, 0x330, 0x1E0, 0x0C0}},
	capital = {7, 7, {0x08, 0x1C, 0x3E, 0x7F, 0x1C, 0x1C, 0x1C}}, space = {15, 3, {0x4001, 0x4001, 0x7FFF}};
void mark(u8 *dots, const Mark &m, int x, int centre, u8 ink) {
	const int top = std::max(0, centre - m.high / 2);
	for (int r = 0; r < m.high; ++r) for (int c = 0; c < m.wide; ++c) if (m.rows[r] >> (m.wide - 1 - c) & 1) dots[(top + r) * 256 + x + c] = ink;
}
inline int dotOf(const u32 *row, int x) { return row[x >> 3] >> ((x & 7) * 4) & 15; }
u32 turned(u32 v) { v = v >> 16 | v << 16; v = (v >> 8 & 0x00FF00FFu) | (v & 0x00FF00FFu) << 8; return (v >> 4 & 0x0F0F0F0Fu) | (v & 0x0F0F0F0Fu) << 4; }      // the last dot first
std::u16string whyNot(Why w) { return w == Why::Taken ? pageWords(STR_WHY_NAME_TAKEN) : w == Why::Kept ? pageWords(STR_WHY_NAME_NOT) : std::u16string(); }
std::u16string does(Kind k) {
	return pageWords(k == Kind::Erase ? STR_TP_ERASE : k == Kind::Done ? STR_RN_RENAME : k == Kind::Capital || k == Kind::Signs ? STR_TP_CHANGE : STR_TP_TYPE);
}
u32 sumOf(const u32 *t) { u32 s = 0; for (int l = 0; l < 8; ++l) s = (s << 5 | s >> 27) * 0x9E3779B1u ^ t[l]; return s ^ s >> 15; }
}

// ------------------------------------------------------------------ main loop
bool WritePage::opens(const TileLook &l, int at) {
	closes();
	if (!(kept = new (std::nothrow) Kept)) return false;
	look = l; first = at; writer.place(Place::under(look.top, TilePage::Bar));
	memset(kept->map, 0, sizeof kept->map); memset(kept->head, -1, sizeof kept->head);
	for (int i = 0; i < Most; ++i) kept->small[i] = {0, s16(i + 1 < Most ? i + 1 : -1), 0, 0};
	base = (writer.at(0, 0).y() + first - look.mid) >> 3;
	edge0 = look.cols * 8; edge1 = 0;                      // Persona 5's strips are cut crooked: their widest row counts
	for (int y = 0; y < look.high; ++y) for (int x = 0; x < look.cols * 8; ++x) if (dotOf(look.tile + y * look.cols, x)) { edge0 = std::min(edge0, x); edge1 = std::max(edge1, x); }
	bare = TilePage::left() < Enough; change = 0; rowsDue = 0; bandsDue = 0; for (u32 &s : sign) s = 0;
	memset(kept->laid, 0, sizeof kept->laid); memset(kept->says, 0, sizeof kept->says); memset(kept->signs, 0, sizeof kept->signs); hotRow = hotCol = -1;
	now = 0; shownAt = 0; shown = 0; room = 0; mapDue = false; roomDue = false; roomWith = false; roomAt = 0; hotDue = copied = old = told = false; spot[0] = spot[1] = Spot();
	return true;
}
void WritePage::closes() {
	if (!kept) return;
	for (const Small &s : kept->small) if (s.users) TilePage::give(s.tile);
	delete kept; kept = nullptr;
}
int WritePage::from(int y, int high) const {
	const int less = look.high - high, up = less > 0 ? look.centre - less / 2 : look.centre;
	if (less >= 0) return y < up ? y : y + less;
	return y <= up ? y : y <= up - less ? up : y + less;
}
char16_t WritePage::says(const Key &k) const { return k.kind == Kind::Signs ? (writer.signs() ? u'A' : u'1') : k.letter; }
Key WritePage::chosen() const {
	Key k = writer.at(writer.row(), writer.col());
	for (Key p = writer.at(0, 0); p.wide; p = writer.next(p)) if (writer.penOn(p)) { k = p; break; }
	k.letter = says(k); return k;
}
u32 WritePage::signOf(int row) const {                     // everything of a row that can look different
	u32 s = 0x811C9DC5u ^ u32(bare);
	const auto in = [&s](u32 v) { s = (s ^ v) * 0x01000193u; };
	for (Key k = writer.at(row, 0); k.wide && k.row == row; k = writer.next(k)) {
		in(u32(k.kind) | k.col << 8 | k.wide << 16 | u32(writer.usable(k)) << 24); in(k.letter);
		if (k.kind == Kind::Word) for (const char16_t c : writer.word(k.col / k.wide)) in(c);
		if (k.kind == Kind::Signs) in(writer.signs());
	}
	return s | 1;
}
void WritePage::label(const Key &k, u8 *dots, int group) const {     // what stands on a key, at its own columns of the screen
	const int less = look.high - k.height(), centre = less > 0 ? look.centre - less / 2 : look.centre, middle = k.x() + k.width() / 2; const u8 ink = 4 * group + 3;
	const auto say = [&](std::u16string_view t, bool thin) { TileHost::letters(dots, k.x() + (k.width() + 1 - TileHost::wide(t, thin)) / 2, centre, t, thin, group); };
	switch (k.kind) {
	case Kind::Letter: say({&k.letter, 1}, false); break;
	case Kind::Form: if (k.letter) say({&k.letter, 1}, false); else say(u"\u00E9", true); break;
	case Kind::Signs: say(k.letter == u'A' ? u"ABC" : u"123", true); break;
	case Kind::Erase: mark(dots, erase, middle - 7, centre, ink); break;
	case Kind::Done: mark(dots, done, middle - 5, centre, ink); break;
	case Kind::Capital: mark(dots, capital, middle - 3, centre, ink); break;
	case Kind::Space: { const int w = TileHost::wide(u"\uE005", true), x = middle - (w + 5 + space.wide) / 2; TileHost::letters(dots, x, centre, u"\uE005", true, group); mark(dots, space, x + w + 5, centre + 2, ink); break; }
	case Kind::Word: {
		const std::u16string &t = writer.word(k.col / k.wide); const int most = k.width() - 2 * WordPad;
		if (TileHost::wide(t, true) <= most) { say(t, true); break; }
		size_t n = t.size(); while (n && TileHost::wide(t.substr(0, n) + u"...", true) > most) --n;
		while (n && t[n - 1] == u' ') --n;
		say(t.substr(0, n) + u"...", true); break; }
	}
}
void WritePage::keyRow(int list) {
	u8 *const dots = TilePage::scratch(); auto &to = kept->rows[list];
	memset(to, 0, sizeof to); if (!bare) memset(dots, 0, High * 256);
	for (Key k = writer.at(list, 0); k.wide && k.row == list; k = writer.next(k)) {
		k.letter = says(k); if (list < Rows) kept->laid[list][k.col] = k.letter;
		const int w = k.width(), high = std::min(k.height(), High), x0 = k.x() - Left;
		if (!bare) label(k, dots, writer.usable(k) ? 0 : 3);
		for (int y = 0; y < high; ++y) {
			const u32 *const tile = look.tile + from(y, high) * look.cols; const u8 *const word = dots + y * 256 + k.x();
			for (int x = 0; x < w; ++x) {
				int v = dotOf(tile, x * 2 < w ? edge0 + x : edge1 - (w - 1 - x));
				if (!bare) if (const u8 d = word[x]) v = look.ink[d >> 2 & 3][d & 3];
				to[y][(x0 + x) >> 3] |= u32(v) << (((x0 + x) & 7) * 4);
			}
		}
	}
}
void WritePage::drop(u16 &cell) {
	if (!cell) return;
	const int id = cell & 1023, i = kept->of[id]; Small &s = kept->small[i]; cell = 0;
	if (--s.users) return;
	s16 *p = &kept->head[s.sum & 63]; while (*p != i) p = &kept->small[*p].next;
	*p = s.next; s.next = kept->spare; kept->spare = i; TilePage::give(id);
}
void WritePage::use(u16 &cell, const u32 *t) {             // a small tile that looks like this, upright or mirrored, or a new one
	u32 some = 0; for (int l = 0; l < 8; ++l) some |= t[l];
	if (!some) { cell = 0; return; }
	const u32 *const tiles = TileHost::tiles(); u32 as[4][8]; u32 sum[4];
	for (int l = 0; l < 8; ++l) { as[0][l] = t[l]; as[1][l] = turned(t[l]); as[2][7 - l] = t[l]; as[3][7 - l] = as[1][l]; }
	for (int f = 0; f < 4; ++f) {
		sum[f] = sumOf(as[f]);
		for (int i = kept->head[sum[f] & 63]; i >= 0; i = kept->small[i].next) if (Small &s = kept->small[i]; s.sum == sum[f] && !memcmp(tiles + s.tile * 8, as[f], 32)) { ++s.users; cell = u16(s.tile | f << 10 | TileHost::colours()); return; }
	}
	const int id = kept->spare >= 0 ? TilePage::take() : -1;
	if (id < 0) { cell = 0; return; }                      // none left at all: a hole in a key. It is written again when there are
	u32 *const to = TileHost::tiles() + id * 8; for (int l = 0; l < 8; ++l) to[l] = t[l];
	const int i = kept->spare; Small &s = kept->small[i]; kept->spare = s.next; s = {sum[0], kept->head[sum[0] & 63], u16(id), 1}; kept->head[sum[0] & 63] = i; kept->of[id] = i;
	cell = u16(id | TileHost::colours());
}
void WritePage::band(int b) {                              // one row of small tiles, out of the one or two rows of keys that reach into it
	u16 *const to = kept->map[kept->fresh ? shown : shown ^ 1][b]; const int y0 = (base + b) * 8 - first + look.mid; const u32 *line[8];
	for (int l = 0; l < 8; ++l) {
		line[l] = nullptr;
		for (int n = 0; n < Lists; ++n) { const Key k = writer.at(n, 0); if (const int y = y0 + l - k.y(); k.wide && y >= 0 && y < std::min(k.height(), High)) line[l] = kept->rows[n][y]; }
	}
	for (int c = 0; c < Columns; ++c) {
		u32 t[8]; for (int l = 0; l < 8; ++l) t[l] = line[l] ? line[l][c] : 0;
		const u16 was = to[c]; use(to[c], t); u16 gone = was; drop(gone);      // the new one first: often it is the same
	}
}
void WritePage::hot(const Key &k) {                        // the chosen key, into the picture that is not to be seen
	const int r = room ^ 1; u32 *const picture = TileHost::room(r); const u8 *const fill = TileHost::filled();
	if (!picture) return;
	hotRow = k.row; hotCol = k.col;
	u8 *const dots = TilePage::scratch(); memset(dots, 0, High * 256); label(k, dots, 0);
	const auto lay = [picture](int x0, int x1, int y, const u8 *line) {      // video memory takes no single bytes
		for (int x = x0 & ~1; x < x1; x += 2) reinterpret_cast<vu16 *>(picture)[((x >> 6) * 2048 + ((y >> 3) * 8 + (x >> 3 & 7)) * 64 + (y & 7) * 8 + (x & 7)) >> 1] = line[x] | line[x + 1] << 8;
	};
	u8 line[256] = {}; Spot &s = spot[r];
	if (s.wide) for (int y = 0; y < s.high; ++y) lay(s.x, s.x + s.wide, y, line);
	else for (unsigned i = 0; i < TilePage::RoomBytes / 4; ++i) picture[i] = 0;      // the lists' frame is still in it
	const int w = k.width(), high = std::min(k.height(), High);
	for (int y = 0; y < high; ++y) {
		const u32 *const tile = look.tile + from(y, high) * look.cols;
		for (int x = 0; x < w; ++x) { const u8 d = dots[y * 256 + k.x() + x]; line[k.x() + x] = d ? fill[16 + (d & 3)] : fill[dotOf(tile, x * 2 < w ? edge0 + x : edge1 - (w - 1 - x))]; }
		lay(k.x(), k.x() + w, y, line);
	}
	s = {s16(k.x()), s16(k.y()), s16(w), s16(high)}; asm volatile("" ::: "memory");
}
bool WritePage::comes() {                                  // while the board still comes in: its chosen key, so that it is there when the board stands. The frame that goes needs one picture only
	if (!kept || kept->fresh || hotRow >= 0) return false;
	room = TilePage::frameRoom(); hot(chosen()); hotDue = false; roomDue = true; return true;
}
bool WritePage::work() {
	if (!kept) return false;
	const Did did = writer.pass();
	switch (did) {
	case Did::Nothing: case Did::Back: break;              // the page that goes makes that sound itself
	case Did::Bump: TileHost::sound(TileDid::Bump); break;
	case Did::Step: TileHost::sound(TileDid::Step); break;
	default: TileHost::sound(TileDid::Press); break;
	}
	if (bare && !kept->fresh && !TilePage::turning() && TilePage::left() >= Enough - 40) { bare = false; change = 0; }      // the page before has gone
	if (change != writer.change()) {
		change = writer.change(); hotDue = true;
		for (int n = 0; n < Lists; ++n) if (const u32 s = signOf(n); s != sign[n]) { sign[n] = s; rowsDue |= 1 << n; }
	}
	if (hotDue && !mapDue && roomFree() && !TilePage::turning() && !kept->fresh) {
		Key k = chosen();
		if (kept->signs[shown][k.row] == sign[k.row]) { hotDue = false; hot(k); roomDue = true; return true; }
		if (k.row < Rows && (k.row != hotRow || k.col != hotCol)) { k.letter = kept->says[shown][k.row][k.col]; hot(k); roomDue = true; return true; }      // it lights at once, with the letter that stands there; the new one comes with all the others
	}
	if (mapDue || (old && now <= shownAt)) return did != Did::Nothing;       // the last one has not been seen yet
	if (old) { for (auto &b : kept->map[shown ^ 1]) for (u16 &c : b) drop(c); old = copied = false; return true; }
	if (rowsDue) {
		const int n = __builtin_ctz(rowsDue); rowsDue &= rowsDue - 1; keyRow(n);
		const Key k = writer.at(n, 0); const int y = n < Rows ? k.y() : writer.at(Rows - 1, 0).y() + writer.at(Rows - 1, 0).height(), end = n < Rows ? k.y() + k.height() : TilePage::Bar;     // where words were
		for (int b = 0; b < Bands; ++b) if (const int t = (base + b) * 8 - first + look.mid; t < end && t + 8 > y) bandsDue |= 1 << b;
		return true;
	}
	if (!bandsDue && !copied) return did != Did::Nothing;
	if (!kept->fresh && !copied) {                         // the map that is not seen begins as the one that is
		for (int b = 0; b < Bands; ++b) for (int c = 0; c < Columns; ++c) if (const u16 e = kept->map[shown][b][c]; (kept->map[shown ^ 1][b][c] = e)) ++kept->small[kept->of[e & 1023]].users;
		copied = true;
	}
	for (int n = 0; n < Bands / 2 && bandsDue; ++n) { band(__builtin_ctz(bandsDue)); bandsDue &= bandsDue - 1; }
	if (bandsDue) return true;
	const int next = kept->fresh ? shown : shown ^ 1;      // all of it is written
	if (!kept->fresh && hotDue && !roomFree()) return did != Did::Nothing;      // the picture that the chosen key's new letter goes into is still seen
	memcpy(kept->says[next], kept->laid, sizeof kept->laid); memcpy(kept->signs[next], sign, sizeof sign);
	if (kept->fresh) { kept->fresh = false; return true; }
	if (hotDue) { hotDue = false; hot(chosen()); roomWith = true; }
	old = true; asm volatile("" ::: "memory"); mapDue = true;
	return true;
}
void WritePage::box(TileBox &b) {
	const auto wide = [](std::u16string_view t) { return TileHost::wide(t, true); };
	const Lines l = writer.lines(NameRoom, 1, wide);
	b.one = l.line[0]; b.count.clear(); b.widest.clear(); b.pale = l.old; b.caret = true; b.fresh = true;       // the word stands in the middle however long it is
	b.two = writer.why() == Why::Refused ? said : whyNot(writer.why());
	const Key k = writer.at(writer.row(), writer.col());
	b.does = !writer.usable(k) ? std::u16string() : does(k.kind); b.back = pageWords(writer.backLeaves() ? STR_BACK : STR_TP_ERASE); b.turns = false;
}

// ------------------------------------------------------------------ vertical blank
const u16 *WritePage::row(int r) const { return kept && r >= base && r < base + Bands ? kept->map[shown][r - base] : nullptr; }
TileEvent WritePage::keys(unsigned pad, unsigned, int x, int y) {
	TileEvent e;
	if (writer.state() == Writer::Open) { told = false; writer.keys(pad, x, y); return e; }
	if (told) return e;
	told = true;
	if (writer.state() == Writer::Left) e.did = TileDid::Back; else { e.did = TileDid::Key; e.keys = KEY_START; }
	return e;
}
bool WritePage::scene(TileScene &out) {
	now = now + 1; bool moved = false;
	if (mapDue) { shown = shown ^ 1; mapDue = false; shownAt = now; moved = true; if (roomWith) { room = room ^ 1; roomWith = false; roomAt = now; } }
	if (roomDue) { room = room ^ 1; roomDue = false; roomAt = now; moved = true; }
	const Spot &s = spot[room];
	out.frameRoom = room; out.frameY = s.wide ? s.y : 192; out.frameX = -look.frameX;
	return moved;
}
#endif
