#pragma once
// A cover's scan where there is no room for all of it: Home beside a waiting game. It is some 768 x 680 dots, 1 MB. What is here instead: every second dot of
// every second row, always, and round what is seen just now all dots, in small pieces that come from the card again when they are wanted. The painter takes one
// dot of the scan for each of the screen's, so down to half size what is seen is dot for dot what the menu shows, and below that a neighbour at most.
// Reading is somebody else's: next() says which rows, put() takes them.
#include "coverPaint.h"
#include <cstring>

struct CoverPieces {
	using View = GameCover::View; using Place = CoverPaint::Place;
	static constexpr int Wide = 64, High = 8, Dots = Wide * High, PerBlock = 32, BlockDots = PerBlock * Dots, BlockBytes = BlockDots * 2, Halves = 16, Fine = 32, Most = PerBlock * Fine, Coarse = 128;
	static constexpr int Across = 1024 / Wide, Bands = 1024 / High;
	static constexpr uint16_t None = 0xFFFF;
	struct Area { int l = 0, r = 0, t = 0, b = 0; bool has(int c, int row) const { return c >= l && c < r && row >= t && row < b; } int many() const { return (r - l) * (b - t); } };      // of pieces; r and b: the first that are not in it
	int width = 0, height = 0, across = 0, bands = 0, slots = 0, left = 0;      // left: so many bands have not been read at all yet
	uint16_t *block[Halves + Fine] = {}; int blocks = 0;          // whoever makes one of these gives the memory, a block at a time and from anywhere: the first ones hold the half
	static int halves(int w, int h) { const int rows = BlockDots / ((w + 1) >> 1); return (((h + 1) >> 1) + rows - 1) / rows; }
	static int wish(int w, int h) { return halves(w, h) + std::min(Fine, (((w + Wide - 1) / Wide) * ((h + High - 1) / High) + PerBlock - 1) / PerBlock); }      // more is of no use
	void more(uint16_t *b) { block[blocks++] = b; if (blocks > first) slots += PerBlock; }      // also while it is seen
	void begins(int w, int h) {                                  // nothing of this scan is here. At least halves() blocks are
		width = w; height = h; across = (w + Wide - 1) / Wide; left = bands = (h + High - 1) / High; hand = 0;
		halfWide = (w + 1) >> 1; halfRows = BlockDots / halfWide; first = halves(w, h); slots = std::min(blocks - first, Fine) * PerBlock;
		memset(where, 0xFF, sizeof where); memset(holds, 0xFF, sizeof holds); memset(known, 0, sizeof known);
	}
	bool can(const View &v) const {                              // it can be shown, if need be out of the half
		const Area s = seen(v);
		for (int b = s.t; b < s.b; ++b) if (!known[b] && (v.scale <= Coarse || !there(b, s.l, s.r))) return false;
		return true;
	}
	bool fine(const View &v) const {                             // as good as it will be
		if (v.scale <= Coarse) return can(v);
		const Area s = seen(v), a = wanted(v);
		for (int b = std::max(s.t, a.t); b < std::min(s.b, a.b); ++b) if (!there(b, std::max(s.l, a.l), std::min(s.r, a.r))) return false;
		return can(v);
	}
	// The band to read next for one who looks at this; -1: all is here. First what is seen, then what was never read, then what a movement would bring.
	int next(const View &v) const {
		const Area s = seen(v), a = wanted(v);
		for (int b = s.t; b < s.b; ++b) if (v.scale <= Coarse ? !known[b] : a.has(a.l, b) ? !there(b, std::max(s.l, a.l), std::min(s.r, a.r)) : !known[b]) return b;
		if (left) for (int i = 0; i < bands; ++i) if (const int b = (s.t + i) % bands; !known[b]) return b;
		for (int k = 0; k < bands; ++k) for (const int b : {s.b - 1 + k, s.t - k}) if (b >= a.t && b < a.b && !there(b, a.l, a.r)) return b;
		return -1;
	}
	static int rowOf(int band) { return band * High; }
	int rowsOf(int band) const { return std::min(High, height - band * High); }
	void put(int band, const uint16_t *dots, const View &v) {    // whole rows of the scan
		const int rows = rowsOf(band);
		if (!known[band]) {
			for (int y = 0; y < rows; y += 2) { uint16_t *const to = half((rowOf(band) + y) >> 1); for (int x = 0; x < halfWide; ++x) to[x] = dots[y * width + 2 * x]; }
			known[band] = 1; --left;
		}
		const Area a = wanted(v); if (band < a.t || band >= a.b) return;
		for (int c = a.l; c < a.r; ++c) if (where[band * Across + c] == None) {
			const int s = slot(a); if (s < 0) return;
			uint16_t *const to = at(s); const int n = std::min(Wide, width - c * Wide);
			for (int y = 0; y < rows; ++y) memcpy(to + y * Wide, dots + y * width + c * Wide, n * 2);
			holds[s] = band * Across + c; where[holds[s]] = s;
		}
	}
	// As CoverPaint::part(). true: some of it came out of the half although it is seen larger than that.
#if defined(__arm__)
	__attribute__((target("arm"), optimize("O2"), noinline))
#endif
	bool part(const Place &p, uint16_t *out, int x0, int x1, int y0, int y1) const {
		bool coarse = false;
		for (int x = x0; x < x1; ++x) { const int s = int(int64_t(p.left + x) * 65536 / p.scale >> 8); columns[x] = s >= 0 && s < width ? s : -1; }
		for (int y = y0; y < y1; ++y) {
			const int s = int(int64_t(p.top + y) * 65536 / p.scale >> 8); uint16_t *const to = out + y * CoverPaint::W;
			if (s < 0 || s >= height) { std::fill(to + x0, to + x1, CoverPaint::Beside); continue; }
			const uint16_t *const small = half(s >> 1);
			if (p.scale <= Coarse) { for (int x = x0; x < x1; ++x) to[x] = columns[x] >= 0 ? small[columns[x] >> 1] : CoverPaint::Beside; continue; }
			const uint16_t *const index = where + (s / High) * Across; const int row = s % High * Wide;
			for (int x = x0; x < x1;) {
				const int c = columns[x]; if (c < 0) { to[x++] = CoverPaint::Beside; continue; }
				const int piece = c / Wide, end = (piece + 1) * Wide; const uint16_t i = index[piece];
				if (i != None) { const uint16_t *const from = at(i) + row; do to[x] = from[columns[x] & (Wide - 1)]; while (++x < x1 && columns[x] >= 0 && columns[x] < end); }
				else { coarse = true; do to[x] = small[columns[x] >> 1]; while (++x < x1 && columns[x] >= 0 && columns[x] < end); }
			}
		}
		return coarse;
	}
	// What a view shows of the scan, in pieces.
	Area seen(const View &v) const {
		const Place p = Place::of(v); Area a;
		const auto dot = [&](int at, int most) { return std::clamp(int(int64_t(at) * 65536 / p.scale >> 8), 0, most - 1); };
		a.l = dot(p.left, width) / Wide; a.r = dot(p.left + CoverPaint::W - 1, width) / Wide + 1; a.t = dot(p.top, height) / High; a.b = dot(p.top + CoverPaint::H - 1, height) / High + 1;
		return a;
	}
	// What is to be here: that, and round it as much as there is room for. Of a small view what it would show at half size, for one who comes nearer.
	Area wanted(View v) const {
		if (v.scale <= Coarse) { v.scale = Coarse + 1; v.clamp(); }
		Area a = seen(v);
		while (a.many() > slots) { if ((a.b - a.t) * High > (a.r - a.l) * Wide * 3 / 4) (a.b - a.t) & 1 ? ++a.t : --a.b; else (a.r - a.l) & 1 ? ++a.l : --a.r; }
		for (bool more = true; more;) {                              // a row on each side, or a column, whichever it is shorter in
			more = false;
			for (const bool rows : {(a.b - a.t) * High <= (a.r - a.l) * Wide, (a.b - a.t) * High > (a.r - a.l) * Wide}) {
				const int more1 = rows ? a.r - a.l : a.b - a.t; int &from = rows ? a.t : a.l, &to = rows ? a.b : a.r;
				if (from > 0 && a.many() + more1 <= slots) --from, more = true;
				if (to < (rows ? bands : across) && a.many() + more1 <= slots) ++to, more = true;
				if (more) break;
			}
		}
		return a;
	}
	uint16_t *half(int row) const { return block[row / halfRows] + row % halfRows * halfWide; }      // every second dot of the scan's row 2 * row
private:
	mutable int16_t columns[CoverPaint::W];
	uint16_t where[Bands * Across], holds[Most]; uint8_t known[Bands]; int hand = 0, halfWide = 1, halfRows = 1, first = Halves;
	uint16_t *at(int s) const { return block[first + s / PerBlock] + s % PerBlock * Dots; }
	bool there(int band, int l, int r) const { for (int c = l; c < r; ++c) if (where[band * Across + c] == None) return false; return true; }
	int slot(const Area &keep) {                                 // one with nothing in it, or with something that is not wanted any more
		for (int n = 0; n < slots; ++n) {
			hand = hand + 1 < slots ? hand + 1 : 0; const uint16_t is = holds[hand];
			if (is == None) return hand;
			if (!keep.has(is % Across, is / Across)) { where[is] = None; holds[hand] = None; return hand; }
		}
		return -1;
	}
};
