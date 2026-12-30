// The real case rasteriser under AddressSanitizer and UndefinedBehavior-
// Sanitizer: random and pathological triangles - slivers, degenerate ones,
// depths inside, at the edges of and far outside the perspective window,
// texture coordinates on the moulded ring, textures only 2 texels wide - each
// with its texture allocated to exactly tw*th texels, so any read past the art,
// any signed overflow and any shift out of range stops the run.
// Built and run by case_raster_oracle.py.
#include "gameCaseRaster.h"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using namespace GameCaseRaster;
int main(int argc, char **argv) {
    const long iterations = argc > 1 ? atol(argv[1]) : 200000;
    std::mt19937 rng(12345);
    auto R = [&](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(rng); };
    std::vector<uint16_t> pixels(Pixels), depth(Pixels); std::vector<uint8_t> alpha(Pixels);
    long inWindow = 0;
    for (long it = 0; it < iterations; ++it) {
        static const int widths[] = {128, 16, 64, 68, 8, 2}, heights[] = {128, 8, 16, 96, 2};
        const int tw = widths[R(0, 5)], th = heights[R(0, 4)];
        std::vector<uint16_t> tex(size_t(tw) * th, uint16_t(0x8000 | R(0, 32767)));
        Point p[3];
        const int mode = R(0, 3);
        for (auto &q : p) {
            q.x = mode == 0 ? R(-64 * 256, (Width + 64) * 256) : R(40 * 256, 150 * 256);
            q.y = mode == 0 ? R(-64 * 256, (Height + 64) * 256) : R(10 * 256, 140 * 256);
            q.u = R(0, tw - 1) << 16; q.v = R(0, th - 1) << 16;
            q.depth = mode == 3 ? R(-100, 70000) : R(10000, 26000);
        }
        if (mode == 2) { p[1].x = p[0].x + R(-300, 300); p[2].x = p[0].x + R(-300, 300); }   // slivers
        if (R(0, 9) == 0) p[2] = p[1];                                                          // degenerate
        bool window = true; for (auto &q : p) window = window && q.depth >= 11000 && q.depth <= 24000;
        inWindow += window;
        std::fill(depth.begin(), depth.end(), uint16_t(R(0, 1) ? 0 : R(0, 65535)));
        const int shade = R(20, 32), shine = R(0, 1) ? 0 : R(0, 8);
        uint16_t *db = R(0, 3) ? depth.data() : nullptr;
        triangle(p[0], p[1], p[2], tex.data(), tw, th, shade, shine, pixels.data(), alpha.data(), rgb(5, 5, 6), db);
        for (auto a : alpha) if (a > 31) { printf("FAIL: coverage byte %d\n", a); return 1; }
    }
    printf("PASS: %ld random triangles, %ld of them wholly inside the perspective window; no sanitizer report\n",
           iterations, inWindow);
    return 0;
}
