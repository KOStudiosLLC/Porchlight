// A text to read (tileText.h).
#ifdef WIDE_TILES
#include "tileText.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <new>
#ifdef __arm__
#include <nds/input.h>
#else
#include "tilePageHost.h"
#endif
namespace {
constexpr int Letters = 255;                               // of a word, at once
constexpr u32 MostBytes = 1000;                            // of one line, whatever its letters say about their width
inline bool blank(char c) { return u8(c) <= ' '; }
u32 letter(const char *t, u32 end, u32 &at) {              // one letter; what is no UTF-8 is a question mark, and nothing is read past the end
	const u8 c = t[at++];
	if (c < 0x80) return c <= ' ' ? ' ' : c;
	const u32 more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : 0;
	if (!more || c > 0xF4 || more > end - at) return '?';
	u32 v = c & (0x3F >> more);
	for (u32 i = 0; i < more; ++i) { const u8 d = t[at + i]; if ((d & 0xC0) != 0x80) return '?'; v = v << 6 | (d & 0x3F); }
	at += more;
	if (v == 0xA0) return ' ';                              // a space that keeps its words together, in a heading too
	return v < (more == 1 ? 0x80u : more == 2 ? 0x800u : 0x10000u) || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000) ? '?' : v;      // too long a way of writing it is none either
}
// Letters from `at` on, at most `most` of them (a pair stays together); where the next one begins comes back.
u32 letters(const char *t, u32 at, u32 end, char16_t *to, int most, int &n) {
	for (n = 0; at < end;) {
		u32 next = at; const u32 c = letter(t, end, next);
		if (n + (c > 0xFFFF ? 2 : 1) > most) break;
		if (c > 0xFFFF) { to[n++] = 0xD800 + ((c - 0x10000) >> 10); to[n++] = 0xDC00 + ((c - 0x10000) & 0x3FF); } else to[n++] = c;
		at = next;
	}
	return at;
}
u32 fits(const char *t, u32 at, u32 end, const char16_t *w, int n, int room, TileText::Wide wide, bool thin) {      // where the letters w, read from `at` on, no longer have room; one of them always has
	const auto whole = [&](int m) { return m && w[m - 1] >= 0xD800 && w[m - 1] < 0xDC00 ? m - 1 : m; };      // without the first half of a pair
	int lo = 0, hi = n;
	while (lo < hi) { const int m = (lo + hi + 1) / 2; if (wide(std::u16string_view(w, whole(m)), thin) > room) hi = m - 1; else lo = m; }
	lo = whole(lo);
	for (int i = 0; at < end && (i < lo || !i);) i += letter(t, end, at) > 0xFFFF ? 2 : 1;
	return at;
}
u32 root(u32 n) { u32 r = 0, b = 1u << 30; while (b > n) b >>= 2; for (; b; b >>= 2) { if (n >= r + b) { n -= r + b; r = (r >> 1) + b; } else r >>= 1; } return r; }
} // namespace

// The name of a version's files is "Beta-5", people read "Beta 5". Home has no text with headings, and no room for this.
#ifdef HOME_GUEST
static inline void people(char16_t *, int) {}
#else
static void people(char16_t *w, int n) { std::replace(w, w + n, u'-', u' '); }
#endif
bool TileText::take(const char *t, u32 n, const char16_t *b, bool p) {
	nTiles = nRows = nRests = 0; before = b; bytes = 0; prose = p;
	if (n > 0xFFFF || !(text.reset(new (std::nothrow) char[n + 1]), text)) return false;
	memcpy(text.get(), t, n); bytes = n;
	return true;
}
template <class T, class R> void TileText::walk(const TileLook &look, Wide wide, T tile, R row) const {
	const char *const t = text.get(); const int room = look.cols * 8 - 2 * look.pad - indent(), gap = wide(u" ", true); bool open = false;
	char16_t w[Letters];
	for (u32 next = 0; next < bytes;) {
		u32 a = next, e = a;
		while (e < bytes && t[e] != '\n') ++e;
		next = e + 1;
		while (e > a && blank(t[e - 1])) --e;
		if (!prose && e - a > 2 && t[a] == '#' && t[a + 1] == ' ') {     // a version: its number, then its date
			tile(); open = true;
			for (++a; blank(t[a]);) ++a;
			u32 z = a; while (z < e && !blank(t[z])) ++z;
			if (before) row(Version, a, z);
			continue;
		}
		while (a < e && blank(t[a])) ++a;
		if (a == e) continue;
		if (!open) { tile(); open = true; }
		Kind kind = prose ? More : First; u32 from = a, to = a; int have = 0;   // the line so far
		while (a < e) {
			u32 z = a; while (z < e && !blank(t[z])) ++z;
			for (;;) {
				int n; const u32 end = letters(t, a, z, w, Letters, n); const int dots = wide(std::u16string_view(w, n), true);
				if (end == z && to > from && have + int(a - to) * gap + dots <= room && z - from <= MostBytes) { have += int(a - to) * gap + dots; to = z; break; }
				if (to > from) { row(kind, from, to); kind = More; }
				from = a; to = z; have = dots;
				if (end == z && dots <= room) break;
				a = fits(t, a, end, w, n, room, wide, true);       // a word longer than the tile goes on in the next line
				row(kind, from, a); kind = More; from = to = a;
				if (a == z) break;
			}
			for (a = z; a < e && blank(t[a]);) ++a;
			if (to == from) from = to = a;
		}
		if (to > from) row(kind, from, to);
	}
}
bool TileText::lay(const TileLook &look, Wide wide) {
	nTiles = nRows = nRests = 0; thinHeads = false; tile_.reset(); row_.reset(); rest_.reset(); onePage = TilePage::Bar - look.top - Line;
	if (!text) return false;
	const int headRoom = look.cols * 8 - 2 * look.pad;
	const auto name = [&](u32 a, u32 z, char16_t *w, bool narrow, int &n) { letters(text.get(), a, z, w, Letters, n); people(w, n); return wide(before, narrow) + wide(std::u16string_view(w, n), narrow); };
	char16_t w[Letters]; int tiles = 0, rows = 0, news = 0;
	walk(look, wide, [&] { ++tiles; }, [&](Kind k, u32 a, u32 z) {
		++rows; news += k == First || prose;
		if (int n; k == Version && !thinHeads) thinHeads = name(a, z, w, false, n) > headRoom;
	});
	if (!news) return false;
	tile_.reset(new (std::nothrow) Tile[tiles]); row_.reset(new (std::nothrow) Row[rows]); rest_.reset(new (std::nothrow) int[tiles + rows + 2]);
	if (!tile_ || !row_ || !rest_) return false;
	int y = 0;
	const auto shut = [&] { if (nTiles) { Tile &t = tile_[nTiles - 1]; t.high = y + Foot - t.y; y = t.y + t.high + look.step - look.high; } };
	walk(look, wide, [&] { shut(); tile_[nTiles++] = {y, 0}; y += Head; }, [&](Kind k, u32 a, u32 z) {
		if (int n; k == Version && name(a, z, w, thinHeads, n) > headRoom) z = fits(text.get(), a, z, w, n, headRoom - wide(before, thinHeads), wide, thinHeads);      // no tile has room for it: it ends where the room does
		row_[nRows++] = {y, u16(a), u16(z - a), u16(k)}; y += Line;
	});
	shut();
	// It rests with a line just under the title box, or with a tile at the first place; and at the end the last tile ends where a list's fourth one does.
	Tile &end = tile_[nTiles - 1]; const int over = end.y + end.high - ((look.shown - 1) * look.step + look.high);
	rest_[nRests++] = 0;
	const auto stop = [&](int at) { if (rest_[nRests - 1] < over && at > rest_[nRests - 1]) rest_[nRests++] = at; };
	for (int i = 0, r = 0; i < nTiles; ++i) {
		stop(tile_[i].y);
		for (; r < nRows && (i + 1 == nTiles || row_[r].y < tile_[i + 1].y); ++r) stop(row_[r].y + look.mid - look.top - (row_[r].kind == Version ? HeadLower : 0));
	}
	stop(over);
	if (over > 0) end.high += rest_[nRests - 1] - over;
	return true;
}
std::u16string TileText::words(int i) const {
	const Row &r = row_[i]; std::u16string o; char16_t w[Letters]; int n;
	if (r.kind == Version && before) o = before;
	for (u32 at = r.at, end = at + r.bytes; at < end;) { at = letters(text.get(), at, end, w, Letters, n); if (r.kind == Version) people(w, n); o.append(w, n); }
	return o;
}
int TileText::rowAt(int y) const {
	int lo = 0, hi = nRows;
	while (lo < hi) { const int m = (lo + hi) / 2; if (row_[m].y + Line > y) hi = m; else lo = m + 1; }
	return lo;
}

// ------------------------------------------------------------------ the way
TileDid TileTextWay::bump(int d) { asked = d; bumped = true; return TileDid::Bump; }
int TileTextWay::near(int to) const {                      // the place nearest to it
	int lo = 0, hi = text->rests() - 1;
	while (lo < hi) { const int m = (lo + hi) / 2; if (text->rest(m) * One >= to) hi = m; else lo = m + 1; }
	return lo && to - text->rest(lo - 1) * One <= text->rest(lo) * One - to ? lo - 1 : lo;
}
TileDid TileTextWay::keys(unsigned pad) {
	const unsigned fresh = pad & ~was; was = pad;
	const int end = text->rests() - 1;
	if (!end || drags) { held = 0; runs = false; return TileDid::Nothing; }
	const int d = (pad & KEY_DOWN ? 1 : 0) - (pad & KEY_UP ? 1 : 0), leap = (fresh & KEY_R ? 1 : 0) - (fresh & KEY_L ? 1 : 0);
	if (leap) {
		if (goal == (leap > 0 ? end : 0)) return bump(leap);
		const int to = text->rest(goal) + leap * text->page(); int g = goal + leap;
		while (g + leap >= 0 && g + leap <= end && (leap > 0 ? text->rest(g + leap) <= to : text->rest(g + leap) >= to)) g += leap;
		goal = g; most = Far; runs = false; held = 0;
		return TileDid::Step;
	}
	if (!d) { held = 0; runs = false; return TileDid::Nothing; }
	if (fresh & (KEY_UP | KEY_DOWN)) {
		held = 0; runs = false; bumped = false;
		if (goal + d < 0 || goal + d > end) return bump(d);
		goal += d; if (std::abs(text->rest(goal) * One - x) <= 3 * TileText::Line * One) most = Speed;
		return TileDid::Step;
	}
	++held;
	if (!runs && std::abs(text->rest(goal) * One - x) <= 4 * One) runs = true;
	if (runs) {
		most = Held + std::clamp(held - 60, 0, 30) * (Speed - Held) / 30;
		while (goal + d >= 0 && goal + d <= end && std::abs(text->rest(goal) * One - x) <= 8 * One) goal += d;
	}
	return !bumped && x == text->rest(d > 0 ? end : 0) * One ? bump(d) : TileDid::Nothing;
}
void TileTextWay::pen(bool touches, int y, bool on) {
	const int end = text->rests() - 1;
	if (touches && !touched) { touched = true; drags = false; from = last = y; at = -1; if (on && end) at = x; n = 0; for (int &l : lately) l = 0; return; }
	if (touches) {
		if (at >= 0 && !drags && std::abs(y - from) > 3) { drags = true; from = y; at = x; v = 0; }
		lately[n++ & 3] = y - last; last = y;
		return;
	}
	if (drags) {                                           // let go: it runs on a little and comes to rest at a line
		const int speed = -(lately[0] + lately[1] + lately[2] + lately[3]) * One / 4;
		goal = near(x + speed * 8); v = std::clamp(speed, -Far, Far); most = std::max(std::abs(v), Speed); runs = false;
	}
	touched = drags = false;
}
bool TileTextWay::tick() {
	const int before = down(), stood = x, end = text->rest(text->rests() - 1) * One;
	if (asked) { nudgeAt = 1; nudgeWay = asked; asked = 0; } else if (nudgeAt && ++nudgeAt > sizeof nudges) nudgeAt = 0;
	if (drags) {                                           // it hangs on the pen, and gives a little at its ends
		const int to = at + (from - last) * One;
		x = to < 0 ? std::max(to / 4, -Give * One) : to > end ? end + std::min((to - end) / 4, Give * One) : to;
		x = std::clamp(x, stood - Pen, stood + Pen); goal = near(x);
	} else {
		const int left = text->rest(goal) * One - x, far = std::abs(left);
		const int want = std::min({most, far, std::max(One, int(root(u32(std::min(far, 400 * One)) * More)))}) * (left < 0 ? -1 : 1);
		const int by = v && (v < 0) != (left < 0) ? 4 * More : More;      // it turns round quickly
		v += std::clamp(want - v, -by, by);
		if (far < 154) { x += left; v = 0; } else x += (v < 0) != (left < 0) || std::abs(v) <= far ? v : left;
		if (x < std::min(stood, 0) || x > std::max(stood, end)) { x = std::clamp(x, std::min(stood, 0), std::max(stood, end)); v = 0; }      // never further past an end than the pen has pulled it
	}
	return down() != before;
}
#endif
