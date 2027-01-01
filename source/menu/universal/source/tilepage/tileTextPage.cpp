// A text to read, drawn (tileTextPage.h).
#ifdef WIDE_TILES
#include "tileTextPage.h"
#include <cstring>
#include <new>
#ifdef __arm__
#include <nds/interrupts.h>
#include <nds/input.h>
#else
#include "tilePageHost.h"
#endif

// ------------------------------------------------------------------ main loop
bool TileTextPage::opens(const TileLook &l, int at) {
	closes();
	look = l; first = at;
	if (!text.lay(look, TileHost::wide) || !(kept = new (std::nothrow) Kept)) return false;
	memset(kept->plain.map, 0, sizeof kept->plain.map);
	way.open(text); shown = 0; toward = 1; now = 0; changes = 0; seen = 0; trim = 0; met = leaving = told = penOn = penBeside = false;
	return true;
}
void TileTextPage::back(Strip &s) {
	s.row = None;
	for (int c = 0; c < look.cols; ++c) if (s.own >> c & 1) TilePage::give(s.map[c] & 1023);
	s.own = 0;
}
void TileTextPage::closes() {
	if (!kept) return;
	for (Strip &s : kept->strips) back(s);
	for (Strip &s : kept->past) back(s);
	back(kept->plain);
	delete kept; kept = nullptr;
}
void TileTextPage::leaves() {                              // what is not seen is given back at once, for the page that comes
	if (!kept) return;
	int lo, hi; window(shown, lo, hi);
	for (Strip &s : kept->strips) if (s.row != None && (s.row < lo || s.row > hi) && now - s.used > 2) back(s);
}
const TileTextPage::Drawn *TileTextPage::drawn(int line) {
	Drawn *d = kept->lines;
	for (Drawn &e : kept->lines) { if (e.line == line) { e.asked = ++asks; return &e; } if (e.asked < d->asked) d = &e; }
	const TileText::Row &r = text.row(line); const bool heading = r.kind == TileText::Version, narrow = !heading || text.thin();
	const int feet = TileHost::feet(narrow), left = look.col * 8;
	u8 *const rows = TilePage::scratch(); memset(rows, 0, 24 * 256);
	TileHost::letters(rows, left + look.pad + (heading ? 0 : text.indent()), look.centre, text.words(line), narrow, 0);
	if (r.kind == TileText::First) for (int y = 0; y < TileText::Dot; ++y) memset(rows + (feet - TileText::Base + TileText::Centre + y) * 256 + left + look.pad, 3, TileText::Dot);
	d->line = line; d->asked = ++asks; d->from = 24; d->to = 0;
	for (int y = 0; y < 24; ++y) for (int c = 0; c < look.cols; ++c) {
		const u32 *const w = reinterpret_cast<const u32 *>(rows + y * 256 + left + c * 8); u32 o = 0;
		if (w[0] | w[1]) {
			for (int i = 0; i < 8; ++i) if (const u32 v = w[i >> 2] >> ((i & 3) * 8) & 15) o |= u32(look.ink[v >> 2][v & 3]) << (i * 4);
			if (d->from > y) d->from = y;
			d->to = y + 1;
		}
		d->dots[y][c] = o;
	}
	return nullptr;
}
u16 TileTextPage::plain(int c, const u32 *dots) {           // a small tile of the rows that are nothing but the tile's middle: once for the whole page, however many such rows there are
	Strip &p = kept->plain; if (p.map[c]) return p.map[c];
	u32 *const tiles = TileHost::tiles();
	for (int k = 0; k < look.cols; ++k) if (p.own >> k & 1 && !memcmp(tiles + (p.map[k] & 1023) * 8, dots, 32)) return p.map[c] = p.map[k];
	const int id = TilePage::take(); if (id < 0) return 0;
	for (int l = 0; l < 8; ++l) tiles[id * 8 + l] = dots[l];
	p.own |= 1u << c; return p.map[c] = u16(id | TileHost::colours());
}
bool TileTextPage::write(int r, int keep) {                // one row of the layer; so many small tiles are left for the edges of others. true: something has been done, though not always all of it
	const int y0 = r * 8 - first;
	struct { const Drawn *d; int y; } over[Lines]; int n = 0;     // the lines whose letters reach into it
	for (int i = text.rowAt(y0 - 12); i < text.rows() && n < Lines; ++i) {
		const int top = text.row(i).y + TileText::Base - TileHost::feet(text.row(i).kind != TileText::Version || text.thin());
		if (top > y0 + 7) break;
		const Drawn *const d = drawn(i);
		if (!d) return true;
		if (top + d->from <= y0 + 7 && top + d->to > y0) over[n++] = {d, top};
	}
	Strip &s = kept->strips[r & (Strips - 1)], &past = kept->past[now % 3]; const bool anew = s.row == r;
	if (anew && past.own) { if (now - past.used <= 2) return false; back(past); }
	int t = 0, high = text.tiles();                        // the first tile that ends below its first line
	while (t < high) { const int m = (t + high) / 2; if (text.tile(m).y + text.tile(m).high > y0) high = m; else t = m + 1; }
	const u32 *const middle = look.tile + look.centre * look.cols; bool even = true;      // even: all of it is that row
	const u32 *from[8];                                    // each line of the row in the theme's tile: a longer one has the row its words are centred on again and again
	for (int l = 0; l < 8; ++l) {
		const int y = y0 + l; from[l] = nullptr;
		while (t < text.tiles() && y >= text.tile(t).y + text.tile(t).high) ++t;
		if (t == text.tiles() || y < text.tile(t).y) { even = false; continue; }
		const int above = y - text.tile(t).y, below = text.tile(t).high - 1 - above, foot = look.high - 1 - look.centre;
		from[l] = look.tile + (above <= look.centre ? above : below < foot ? look.high - 1 - below : look.centre) * look.cols;
		even = even && from[l] == middle;
	}
	Strip made; made.row = r; u32 *const tiles = TileHost::tiles(); const u16 colours = TileHost::colours();
	u16 same[2] = {0, 0};                                  // the last two without letters: a theme's pattern repeats after 16 dots at the most
	for (int c = 0; c < look.cols; ++c) {
		u32 bare[8], full[8]; bool any = false; u32 some = 0;
		for (int l = 0; l < 8; ++l) {
			u32 m = from[l] ? from[l][c] : 0; bare[l] = m; some |= m;
			for (int i = 0; i < n; ++i) if (const int q = y0 + l - over[i].y; q >= over[i].d->from && q < over[i].d->to) if (const u32 k = over[i].d->dots[q][c]) {
				u32 holes = k | k >> 1; holes |= holes >> 2; holes &= 0x11111111u; m = (m & ~(holes * 15)) | k; any = true;
			}
			full[l] = m;
		}
		int id = any && TilePage::left() > keep ? TilePage::take() : -1; const u32 *what = full;
		if (id < 0) {
			made.poor |= any; what = bare;
			if (!some) { made.map[c] = 0; continue; }
			if (even && (made.map[c] = plain(c, bare))) continue;
			for (int k = 0; k < 2 && id < 0; ++k) if (same[k]) { int l = 0; while (l < 8 && tiles[same[k] * 8 + l] == bare[l]) ++l; if (l == 8) id = same[k]; }
			if (id >= 0) { made.map[c] = u16(id | colours); continue; }
			if ((id = TilePage::take()) < 0) { made.poor = true; made.map[c] = c ? made.map[c - 1] : 0; continue; }
			same[1] = same[0]; same[0] = u16(id);
		}
		for (int l = 0; l < 8; ++l) tiles[id * 8 + l] = what[l];
		made.map[c] = u16(id | colours); made.own |= 1u << c;
	}
	const auto lies = [](Strip &to, const Strip &from) { memcpy(to.map, from.map, sizeof to.map); to.own = from.own; to.poor = from.poor; to.used = from.used; asm volatile("" ::: "memory"); to.row = from.row; };
	const int irq = enterCriticalSection();
	if (anew) { lies(past, s); past.used = now; past.row = None; }
	made.used = anew ? u32(s.used) : now - 3; lies(s, made); changes = changes + 1;
	leaveCriticalSection(irq);
	return true;
}
bool TileTextPage::work() {
	if (!kept) return false;
	int irq = enterCriticalSection(); const int d = shown, dir = toward; leaveCriticalSection(irq);
	int lo, hi; window(d, lo, hi);
	const auto lacks = [this](int r) { return kept->strips[r & (Strips - 1)].row != r; };
	const auto let = [&](Strip &s) {                       // given back, if it is not seen
		irq = enterCriticalSection(); int a, b; window(shown, a, b); const bool free = (s.row < a || s.row > b) && now - s.used > 2; if (free) s.row = None; leaveCriticalSection(irq);
		if (free) back(s);
		return free;
	};
	const auto room = [&](int r) {                         // the row that lies where this one has to go, and those far from what is seen
		const int from = lo - (dir > 0 ? Behind : Ahead), to = hi + (dir > 0 ? Ahead : Behind);
		for (Strip &s : kept->strips) if (s.row != None && s.row != r && (s.row < from || s.row > to)) {
			const int was = s.row; if (!let(s) && ((was ^ r) & (Strips - 1)) == 0) return false;
		}
		return true;
	};
	int lack = 0; for (int r = lo; r <= hi; ++r) lack += lacks(r);
	for (int r = lo; r <= hi; ++r) if (lacks(r)) return room(r) && write(r, lack * Edges);
	if (TilePage::left() < 2 * look.cols) {
		int n = 1; while (n <= Ahead && !lacks(dir > 0 ? hi + n : lo - n)) ++n;
		if (n <= Ahead) for (int k = Behind + Ahead; k; --k) if (const int r = dir > 0 ? lo - k : hi + k; !lacks(r) && let(kept->strips[r & (Strips - 1)])) return true;      // it turned round: what lies behind now has the small tiles, the farthest gives them first
		lack = -1;                                         // none ahead without letters: another page has them still
	}
	for (int n = 1; n <= Ahead && !lack; ++n) if (const int r = dir > 0 ? hi + n : lo - n; lacks(r)) return room(r) && write(r, Edges);
	for (int n = 1; n <= Behind && !lack; ++n) if (const int r = dir > 0 ? lo - n : hi + n; lacks(r)) return room(r) && write(r, Edges);
	if (now > 2 && TilePage::left() > 2 * look.cols) for (int r = lo; r <= hi; ++r) if (kept->strips[r & (Strips - 1)].poor) return write(r, Edges);      // the page that was here has gone: now there is room for the letters
	return false;
}

// ------------------------------------------------------------------ vertical blank
void TileTextPage::window(int d, int &lo, int &hi) const { const int down = first + d - look.mid; lo = (look.top + down) >> 3; hi = (TilePage::Bar - 1 + down) >> 3; }
bool TileTextPage::whole(int d) const {
	int lo, hi; window(d, lo, hi);
	for (int r = lo; r <= hi; ++r) if (kept->strips[r & (Strips - 1)].row != r) return false;
	return true;
}
const u16 *TileTextPage::row(int r) const { const Strip &s = kept->strips[r & (Strips - 1)]; return s.row == r ? s.map : nullptr; }
#ifndef HOME_GUEST
static_assert(TileTextSheet::A == KEY_A);
#endif
TileEvent TileTextPage::keys(unsigned pad, unsigned fresh, int x, int y) {
	TileEvent e;
	if (told) { if (!fresh) return e; told = leaving = false; trim = 0; }      // nobody has taken it away: it goes on
	if (!met) { met = true; way.keys(pad & ~fresh); }      // a key that came while the page was coming counts now
	if ((fresh & KEY_B) && !leaving) {                     // it stands still where the page before it can come beside it: that one's tiles lie on multiples of the step
		const int every = look.step & -look.step, past = way.down() & (every - 1);
		leaving = true; trim = past * 2 > every ? every - past : -past;
	}
	if (leaving) { if (shown == way.down() + trim) { told = true; e.did = TileDid::Back; } return e; }
	unsigned mine = KEY_X | KEY_Y | KEY_START | KEY_SELECT;
#ifndef HOME_GUEST
	if (!does.empty()) mine |= KEY_A;
#endif
	if (const unsigned other = fresh & mine) { e.did = TileDid::Key; e.keys = other; }
	const bool touches = pad & KEY_TOUCH;
	if (touches && !penOn) { penX = x; penY = y; penBeside = !(y >= look.top && y < TilePage::Bar && x >= look.col * 8 && x < (look.col + look.cols) * 8); }
	if (!touches && penOn && penBeside && e.did == TileDid::Nothing) { e.did = TileDid::Pen; e.x = penX; e.y = penY; }
	way.pen(touches, y, !penBeside); penOn = touches;
	const TileDid did = way.keys(pad);
	if (e.did == TileDid::Nothing) e.did = did;
	return e;
}
bool TileTextPage::scene() {
	now = now + 1;
	const TileTextWay before = way; bool moved = false;
	if (!leaving) way.tick();
	if (const int d = way.down() + trim; d != shown) {
		toward = d > shown ? 1 : -1;
		if (whole(d)) { shown = d; moved = true; } else {
			if (!leaving) way = before;                    // it stands until the rows are there
#ifdef TILE_COUNTS
			++tileCount.waits[tileCount.mode];
#endif
		}
	}
	int lo, hi; window(shown, lo, hi);
	for (int r = lo; r <= hi; ++r) kept->strips[r & (Strips - 1)].used = now;
	if (seen != changes) { seen = changes; moved = true; }
	return moved;
}
#endif
