// Reads each PNG named on the command line with include/navPng.h, out of pieces of odd sizes, and writes <name>.rgb; prints "name width height" or "name no" / "name broken at line".
#include "navPng.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
struct From { FILE *f; int turn = 0; };
static int some(void *of, uint8_t *to, int most) { From &a = *static_cast<From *>(of); const int odd[] = {1, 7, 4096, 33, 511, 12}; int n = odd[a.turn++ % 6]; if (n > most) n = most; return int(fread(to, 1, n, a.f)); }
int main(int c, char **v) {
	auto png = std::make_unique<NavPng::Reader>(); fprintf(stderr, "%zu bytes\n", sizeof(NavPng::Reader)); assert(sizeof(NavPng::Reader) < 60000);
	for (int i = 1; i < c; ++i) {
		From a{fopen(v[i], "rb")}; assert(a.f);
		if (!png->begin(some, &a)) { printf("%s no\n", v[i]); fclose(a.f); continue; }
		std::vector<uint8_t> all; std::vector<uint8_t> line(png->width * 3); bool good = true;
		while (png->y < png->height) { if (!png->line(line.data())) { good = false; break; } all.insert(all.end(), line.begin(), line.end()); }
		if (good) { assert(!png->line(line.data())); printf("%s %d %d\n", v[i], png->width, png->height); FILE *o = fopen((std::string(v[i]) + ".rgb").c_str(), "wb"); fwrite(all.data(), 1, all.size(), o); fclose(o); }
		else printf("%s broken at %d\n", v[i], png->y);
		fclose(a.f);
	}
}
