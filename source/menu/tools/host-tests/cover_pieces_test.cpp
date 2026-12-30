// CoverPieces against the whole scan: random scans, views and movements; the card gives a band now and then.
#include "coverPieces.h"
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
#define NEED(x) do { if (!(x)) { printf("%s:%d: %s (case %d, step %d, scale %d)\n", __FILE__, __LINE__, #x, one, step, v.scale); return 1; } } while (0)
int main(int argc, char **argv) {
	const int cases = argc > 1 ? atoi(argv[1]) : 60; std::mt19937 dice(argc > 2 ? atoi(argv[2]) : 1); const auto any = [&](int n) { return int(dice() % n); };
	long exact = 0, coarse = 0; int one = 0, step = 0; GameCover::View v;
	for (one = 0; one < cases; ++one) {
		const int w = one % 3 ? 700 + any(70) : 1 + any(1024), h = one % 3 ? 640 + any(60) : 1 + any(1024), most = CoverPieces::wish(w, h) - CoverPieces::halves(w, h), blocks = one % 5 == 0 ? any(8) : one % 5 == 1 ? most : 14;
		std::vector<uint16_t> scan(w * h); for (auto &d : scan) d = dice() | 0x8000;
		std::vector<std::unique_ptr<uint16_t[]>> room; auto in = std::make_unique<CoverPieces>(); const auto more = [&] { room.emplace_back(new uint16_t[CoverPieces::BlockDots]); in->more(room.back().get()); };
		for (int i = 0; i < CoverPieces::halves(w, h) + blocks - (one % 4 == 0 && blocks > 2 ? 2 : 0); ++i) more();
		in->begins(w, h); v.reset(w, h); CoverPaint::Place laid; std::vector<uint16_t> out(256 * 192), whole(256 * 192); bool rough = false;
		for (step = 0; step < 400; ++step) {
			const GameCover::View old = v; const int way = step / 40 % 4;
			if (way == 0) v.scale += any(3) * 8; else if (way == 1) v.scale -= any(3) * 8; else if (way == 2) v.x += (any(9) - 2) * 65536 / v.scale, v.y += (any(9) - 6) * 65536 / v.scale; else if (!any(20)) v.fit();
			if (one % 7 == 0 && !any(60)) { v.scale = 129 + any(130); v.x = any(w) * 256; v.y = any(h) * 256; }
			if (one % 4 == 0 && blocks > 2 && (step == 100 || step == 200)) more();      // room that comes later
			v.clamp(); if (!in->can(v)) v = old;
			for (int n = any(3); n--;) if (const int b = in->next(v); b >= 0) {
				NEED(b < in->bands); const std::vector<uint16_t> card(scan.begin() + in->rowOf(b) * w, scan.begin() + (in->rowOf(b) + in->rowsOf(b)) * w); in->put(b, card.data(), v); }
			if (!in->can(v)) continue;                                // only before the first picture of all
			if (rough && in->fine(v)) laid.scale = 0, rough = false;
			const auto p = CoverPaint::Place::of(v); const bool anew = laid.scale != p.scale; if (anew) rough = false;
			CoverPaint::paint([&](int x0, int x1, int y0, int y1) { rough |= in->part(p, out.data(), x0, x1, y0, y1); }, p, out.data(), laid);
			CoverPaint::part(scan.data(), w, h, p, whole.data(), 0, 256, 0, 192);
			if (v.scale > CoverPieces::Coarse && !rough) { NEED(out == whole); ++exact; }
			else for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) if (out[y * 256 + x] != whole[y * 256 + x]) {      // the dot beside it, up or to the left
				const int sx = int(int64_t(p.left + x) * 65536 / p.scale >> 8), sy = int(int64_t(p.top + y) * 65536 / p.scale >> 8); NEED(sx >= 0 && sx < w && sy >= 0 && sy < h); NEED(out[y * 256 + x] == scan[(sy & ~1) * w + (sx & ~1)]); }
			coarse += rough;
		}
		for (step = 0; in->next(v) >= 0; ++step) { NEED(step < 400); const int b = in->next(v); in->put(b, scan.data() + in->rowOf(b) * w, v); }      // it comes to an end
		NEED(in->can(v) && in->fine(v) && !in->left);
		if (blocks >= 14 && w <= 768) for (const int scale : {129, 160, 256, 700}) for (const int x : {0, w / 2, w}) for (const int y : {0, h / 3, h}) {      // with all its memory every picture is the whole scan's
			v.scale = scale; v.x = x * 256; v.y = y * 256; v.clamp(); step = 0; while (in->next(v) >= 0) { NEED(++step < 400); in->put(in->next(v), scan.data() + in->rowOf(in->next(v)) * w, v); }
			const auto p = CoverPaint::Place::of(v); NEED(!in->part(p, out.data(), 0, 256, 0, 192)); CoverPaint::part(scan.data(), w, h, p, whole.data(), 0, 256, 0, 192); NEED(out == whole);
		}
	}
	printf("%d scans, %ld pictures dot for dot, %ld partly out of the half\n", cases, exact, coarse);
	return !(exact > cases * 40 && coarse > 0);
}
