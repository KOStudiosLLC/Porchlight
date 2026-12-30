// png_rows_test.py: every file named: PngRows against lodepng, dot for dot; then the same file damaged, which must end, inside its own memory.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "pngRows.h"
#include "common/lodepng.h"
static int rows(const std::vector<unsigned char> &f, std::vector<unsigned char> &out, unsigned &w, unsigned &h)
{
	auto p = std::make_unique<PngRows>();
	if (!p->open(f.data(), f.size())) return 0;
	w = p->width; h = p->height; out.assign(w * h * 4, 0x55);
	return p->run([&](unsigned y, const PngRows::Dot *d) { memcpy(&out[y * w * 4], d, w * 4); }) ? 1 : -1;
}
int main(int n, char **a)
{
	int same = 0, left = 0, wrong = 0; unsigned seed = 1;
	for (int i = 1; i < n; ++i) {
		std::vector<unsigned char> f, x, y; unsigned w = 0, h = 0, v = 0, u = 0;
		if (lodepng::load_file(f, a[i]) || f.empty()) { printf("cannot read %s\n", a[i]); return 1; }
		const unsigned bad = lodepng::decode(x, w, h, f);
		const int r = rows(f, y, v, u);
		if (!r) { ++left; printf("left to lodepng: %s\n", a[i]); }
		else if (bad || r < 0 || w != v || h != u || x != y) { ++wrong; printf("WRONG: %s (lodepng %u, rows %d)\n", a[i], bad, r); }
		else ++same;
		for (int k = 0; k < 40; ++k) {
			auto g = f;
			if (k & 1) g.resize(33 + (seed = seed * 1103515245 + 12345) % (g.size() - 33));
			else for (int m = 0; m < 3; ++m) { seed = seed * 1103515245 + 12345; g[33 + (seed >> 8) % (g.size() - 33)] ^= 1 << (seed & 7); }
			rows(g, y, v, u);
		}
	}
	printf("same %d left %d wrong %d\n", same, left, wrong);
	return wrong ? 1 : 0;
}
