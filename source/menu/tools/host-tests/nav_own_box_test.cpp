// include/navOwnBox.h: the finder over .nds files, and the shrinker over raw pictures. Driven by nav_own_box_test.py.
#include "../../romsel_dsimenutheme/arm9/include/navOwnBox.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace NavOwnBox;
static int reads;
static bool some(void *of, uint32_t at, void *to, uint32_t size) { ++reads; FILE *f = (FILE *)of; return !fseek(f, at, SEEK_SET) && fread(to, 1, size, f) == size; }
int main(int argc, char **argv) {
	if (argc > 2 && !strcmp(argv[1], "find")) {
		for (int n = 2; n < argc; ++n) {
			FILE *f = fopen(argv[n], "rb"); if (!f) return 2;
			fseek(f, 0, SEEK_END); const long length = ftell(f); reads = 0;
			Program p(some, f, length); Found found;
			const bool open = p.open(); if (open) found = p.look();
			printf("%d %d", open, reads);
			for (const Where *w : {found.own, found.english}) for (int i = 0; i < Parts; ++i) printf(" %u:%u", w[i].at, w[i].size);
			for (const bool en : {false, true}) { const Where *s = found.sides(en); printf(" %c", !s ? '-' : s == found.own ? 'o' : 'e'); }
			printf("\n"); fclose(f);
		}
		return 0;
	}
	if (argc > 2 && !strcmp(argv[1], "made")) {   // the sides of the finished box that lies beside the pictures, for the program's own and for the English one
		for (int n = 2; n < argc; ++n) {
			FILE *f = fopen(argv[n], "rb"); if (!f) return 2;
			fseek(f, 0, SEEK_END); const long length = ftell(f); Program p(some, f, length); const Found found = p.open() ? p.look() : Found{};
			for (const Where *w : {found.own, found.english}) printf("%d ", w[Front] ? Finished::of(some, f, w[Box], w) : 0);
			printf("\n"); fclose(f);
		}
		return 0;
	}
	if (argc > 2 && !strcmp(argv[1], "book")) {   // each file is a booklet: its pages, its covers, where each page lies
		for (int n = 2; n < argc; ++n) {
			FILE *f = fopen(argv[n], "rb"); if (!f) return 2;
			fseek(f, 0, SEEK_END); const long length = ftell(f); uint8_t h[Booklet::Head] = {}, two[8]; Booklet b;
			const bool good = length >= Booklet::Head && some(f, 0, h, sizeof(h)) && b.head(h, length);
			printf("%d %u", good ? b.pages : 0, good ? b.covers : 0);
			for (int i = 0; good && i < b.pages; ++i) { if (!some(f, Booklet::entry(i), two, 8)) return 3; const Where w = b.page(two); printf(" %u:%u", w.at, w.size); }
			printf("\n"); fclose(f);
		}
		return 0;
	}
	if (argc == 10 && !strcmp(argv[1], "fit")) {   // in w h wide tall shapeW shapeH across out
		const int w = atoi(argv[3]), h = atoi(argv[4]), wide = atoi(argv[5]), tall = atoi(argv[6]), sw = atoi(argv[7]), sh = atoi(argv[8]);
		std::vector<uint8_t> in(w * h * 3); FILE *f = fopen(argv[2], "rb"); if (!f || fread(in.data(), 1, in.size(), f) != in.size()) return 2; fclose(f);
		std::vector<uint16_t> out((wide + 3) * tall + 8, 0x1234); static Fit fit;
		if (!fit.begin(w, h, wide, tall, sw, sh, out.data() + 4, wide + 3)) { puts("refused"); return 0; }
		for (int y = 0; y < h; ++y) fit.line(in.data() + y * w * 3);
		const bool whole = fit.end();
		for (int i = 0; i < 4; ++i) if (out[i] != 0x1234 || out[out.size() - 1 - i] != 0x1234) { puts("outside"); return 1; }
		for (int y = 0; y + 1 < tall; ++y) for (int x = 0; x < 3; ++x) if (out[4 + y * (wide + 3) + wide + x] != 0x1234) { puts("outside"); return 1; }
		f = fopen(argv[9], "wb"); for (int y = 0; y < tall; ++y) fwrite(out.data() + 4 + y * (wide + 3), 2, wide, f); fclose(f);
		printf("%d %d\n", whole, fit.margins());
		return 0;
	}
	if (argc == 7 && !strcmp(argv[1], "whole")) {   // in w h half out
		const int w = atoi(argv[3]), h = atoi(argv[4]); const bool half = atoi(argv[5]); const int W = Whole::side(w, half), H = Whole::side(h, half);
		std::vector<uint8_t> in(w * h * 3); FILE *f = fopen(argv[2], "rb"); if (!f || fread(in.data(), 1, in.size(), f) != in.size()) return 2; fclose(f);
		std::vector<uint16_t> out(W * H); static Whole whole; whole.begin(w, h, half, out.data());
		for (int y = 0; y < h; ++y) whole.line(in.data() + y * w * 3);
		f = fopen(argv[6], "wb"); fwrite(out.data(), 2, out.size(), f); fclose(f); printf("%d %d\n", W, H);
		return 0;
	}
	return 2;
}
