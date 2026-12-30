// A cover that is moved is the picture that was there, some dots on: after any way there it is dot for dot the one painted whole.
#include "coverPaint.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace CoverPaint;
int main() {
    int moves = 0, short_ = 0;
    for (const auto &[w, h] : {std::pair<int, int>{768, 688}, {300, 1024}, {200, 150}, {257, 193}}) {
        std::vector<uint16_t> scan(w * h); for (int i = 0; i < w * h; ++i) scan[i] = uint16_t(0x8000 | (i * 7919u >> 3 & 0x7FFF)); for (auto &d : scan) if (d == Beside) d = 0xFFFF;
        GameCover::View fit; fit.reset(w, h); fit.fit();
        for (int scale : {fit.fitScale(), 100, 131, 200, 256, 300, 511, 512, 768}) {
            GameCover::View v; v.reset(w, h); v.scale = scale; v.clamp(); std::vector<uint16_t> a(W * H, 0x1234), b(W * H); Place was;
            srand(3); paint(scan.data(), w, h, Place::of(v), a.data(), was);
            for (int i = 0; i < 150; ++i) {
                const int far = i % 25 == 24 ? 400 : i % 3 ? 9 : 40, dot = 65536 / v.scale; const auto before = v;
                v.x += (rand() % (2 * far + 1) - far) * dot * (i % 4 != 1); v.y += (rand() % (2 * far + 1) - far) * dot * (i % 4 != 2) + rand() % 99;
                if (i % 7) v.clamp();                                  // (a pen may hold it a little over its edge)
                const Place p = Place::of(v); paint(scan.data(), w, h, p, a.data(), was); Place none; std::fill(b.begin(), b.end(), 0x4321); paint(scan.data(), w, h, p, b.data(), none);
                if (a != b) { printf("%d x %d at %d, move %d: not the picture painted whole\n", w, h, v.scale, i); return 1; }
                ++moves; if (std::abs(v.x - before.x) < W * dot && std::abs(v.y - before.y) < H * dot) ++short_;
                // at the picture's edge nothing beside it is seen, where the picture is wider than the screen
                if (i % 7 && w * v.scale / 256 >= W + 1) for (int y = 0; y < H; ++y) if (a[y * W + W - 1] == Beside && h * v.scale / 256 > H) { printf("%d x %d at %d: a strip beside the picture\n", w, h, v.scale); return 1; }
            }
        }
    }
    assert(short_ > 1000); printf("PASS cover_paint: %d moves dot for dot, %d of them moved and not painted\n", moves, short_);
}
