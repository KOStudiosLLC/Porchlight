// The page that turns (manualLeaf.h): both ends are the pictures themselves, the corner is up in the first refresh, more of
// the next page is seen from step to step, nothing outside of the leaf's own way changes, picture upon picture it is the same as each one made whole, no dot is read beside a picture.
#include "manualLeaf.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace ManualLeaf;
int main() {
    std::vector<uint16_t> leaf(Pixels + 64, 0x7C1F), under(Pixels + 64, 0x7C1F), out(Pixels + 64, 0x7C1F);
    for (Span s : {Span{41, 215, 0, 192}, Span{0, 256, 0, 192}, Span{0, 256, 20, 170}, Span{90, 166, 3, 190}, Span{126, 129, 0, 192}, Span{0, 256, 95, 97}}) {
        for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) {
            const bool in = x >= s.left && x < s.right && y >= s.top && y < s.bottom;
            leaf[y * Width + x] = in ? 0x801F : 0x8421; under[y * Width + x] = in ? 0x83E0 : 0x8421;                      // red over green, one ground
        }
        int before = 0;
        for (int age = 0; age <= Life; ++age) {
            const Columns on = compose(out.data(), leaf.data(), under.data(), s, age);
            assert(on.left == 0 && on.right == Width);                                    // made on its own it is new everywhere
            int next = 0, ground = 0, wild = 0;
            for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) {
                const int c = out[y * Width + x], r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
                const bool in = x >= s.left && x < s.right && y >= s.top && y < s.bottom;
                assert(c & 0x8000);
                if (in && g > r) ++next;                                   // the next page, also in the shade
                if (!in && c != 0x8421 && x >= s.right + 1) ++wild;        // nothing goes out to the right
                if (!in && c == 0x8421) ++ground;
            }
            assert(!wild); assert(next >= before); before = next;
            if (!age) assert(!next && std::equal(leaf.begin(), leaf.begin() + Pixels, out.begin()));
            if (age == 2 && s.right - s.left > 60 && s.bottom - s.top > 100) { int moved = 0; for (int i = 0; i < Pixels; ++i) moved += out[i] != leaf[i]; assert(moved > 40); }
            if (age == Life) assert(std::equal(under.begin(), under.begin() + Pixels, out.begin()));
        }
        for (int i = 0; i < 64; ++i) assert(out[Pixels + i] == 0x7C1F);
    }
    // A turn from picture to picture: where only what has changed is laid it is the same as laid whole, and nothing has changed beside the columns it names.
    {
        std::vector<uint16_t> goes(Pixels), was(Pixels); Rows rows; unsigned seed = 7; const auto any = [&] { seed = seed * 1103515245u + 12345u; return uint16_t(0x8000 | (seed >> 12 & 0x7FFF)); };
        std::vector<uint16_t> one(Pixels), two(Pixels); for (int i = 0; i < Pixels; ++i) { one[i] = any(); two[i] = any(); }
        for (Span s : {Span{41, 215, 0, 192}, Span{0, 256, 0, 192}, Span{0, 256, 20, 170}, Span{90, 166, 3, 190}, Span{126, 129, 0, 192}, Span{0, 256, 95, 97}, Span{1, 255, 7, 188}})
            for (int back = 0; back < 2; ++back) for (int step = 1; step < 5; ++step) { bool on = false; for (int k = 1; k <= Life; k += step) {
                const int age = back ? Life - k : k; compose(out.data(), one.data(), two.data(), s, age); was = goes;
                const Columns now = compose(goes.data(), one.data(), two.data(), s, age, &rows, on); assert(std::equal(goes.begin(), goes.end(), out.begin()));
                if (on) for (int i = 0; i < Pixels; ++i) assert(goes[i] == was[i] || (i % Width >= now.left && i % Width < now.right));
                on = true; } }
    }
    // The shade beside the leaf goes down the whole page: from one row to the next it loses two columns at most (found by lane Z on a page that begins at column 45).
    {
        std::vector<uint16_t> white(Pixels, 0xFFFF), out(Pixels);
        for (int left : {0, 21, 41, 45}) for (int age = 1; age < Life; ++age) {
            const Span s{left, Width - left, 0, Height}; compose(out.data(), white.data(), white.data(), s, age); const Fold f = fold(age, s); const int c = int((int64_t(f.nx) * f.at + int64_t(f.ny) * (s.bottom * 256)) / One); int before = -1;
            for (int y = 0; y < Height; ++y) {
                const int d0 = int((int64_t(f.nx) * 128 + int64_t(f.ny) * (y * 256 + 128)) / One) - c, b = int(std::clamp<int64_t>((int64_t(f.round + 1 - d0) * One + int64_t(f.nx) * 256 - 1) / (int64_t(f.nx) * 256), 0, Width)); int n = 0;
                for (int x = std::max(b, s.left); x < std::min(b + 14, s.right); ++x) n += out[y * Width + x] != 0xFFFF;
                assert(before < 0 || before - n <= 2); before = n;
            }
        }
    }
    std::puts("manual_leaf_test: PASS"); return 0;
}
