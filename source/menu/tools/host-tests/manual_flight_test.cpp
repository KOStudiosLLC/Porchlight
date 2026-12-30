// The booklet from the hand to its first page (manualFlight.h, manualHand.h): the cover's own place in the page is found whichever
// way it was cut; at the end every dot of the page is the page's; on its way it never goes back; nothing is written beside a picture.
#include "manualHand.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace ManualFlight;
struct Trig { static int sin(int a) { return int(std::lround(4096 * std::sin((a & 32767) * M_PI / 16384))); } static int cos(int a) { return sin(a + 8192); } };
int main() {
    constexpr int N = 256 * 192;
    std::vector<uint16_t> bare(N, 0xBDEF), page(N + 64, 0x7C1F), out(N + 64, 0x7C1F), face(Face * Face), back(Face * Face, 0x801F);
    const auto print = [](float u, float v) {                      // something with a place: a tone, bars, a disc
        const float x = u - .4f, y = v - .6f; int c = 8 + int(u * 14); if (int(v * 9) % 3 == 0) c = 28; if (x * x + y * y < .04f) c = 3;
        return uint16_t(0x8000 | c | (31 - c) << 5 | int(v * 31) << 10);
    };
    for (Span s : {Span{41, 215, 0, 192}, Span{32, 224, 0, 192}, Span{0, 256, 20, 172}}) for (Part want : {Part{0, 0, 1, 1}, Part{-.163f, -.184f, 1.163f, 1.132f}, Part{.047f, 0, .953f, 1}, Part{0, -.2f, 1.18f, 1.12f}}) {
        std::fill_n(page.begin(), N, uint16_t(0x9084));
        for (int y = s.top; y < s.bottom; ++y) for (int x = s.left; x < s.right; ++x) page[y * 256 + x] = print((x + .5f - s.left) / (s.right - s.left), (y + .5f - s.top) / (s.bottom - s.top));
        for (int j = 0; j < Face; ++j) for (int i = 0; i < Face; ++i) {
            const float u = ((i + .5f) / Face - want.u0) / (want.u1 - want.u0), v = ((j + .5f) / Face - want.v0) / (want.v1 - want.v0);
            face[j * Face + i] = u < 0 || v < 0 || u >= 1 || v >= 1 ? 0xFFFF : print(u, v);
        }
        static Finder finder; finder.begin(face.data(), page.data(), 256, s); while (finder.step()) {}
        const Part got = finder.part();
        assert(std::fabs(got.u0 - want.u0) < .015f && std::fabs(got.u1 - want.u1) < .015f && std::fabs(got.v0 - want.v0) < .015f && std::fabs(got.v1 - want.v1) < .015f);
        const Quad end = coverAt(s, got);
        for (int yaw : {0, 3000, -9000, 16384, 30000}) {
            float tall = 0;
            for (int age = 0; age <= Life; ++age) {
                const float w = way(age); const int over = age * 32 / Life; const auto a = ManualHand::at(Trig{}, yaw, 4096, w, end);
                assert(a.cover.x[1] > a.cover.x[0] - 1 && a.cover.y[3] > a.cover.y[0]);
                const float now = a.cover.y[3] - a.cover.y[0] + a.cover.y[2] - a.cover.y[1]; if (yaw == 0 && end.y[2] - end.y[1] > 130) { assert(now >= tall - .5f); tall = now; }
                compose(out.data(), {bare.data(), 32 - int(20 * w + .5f), a.cover, a.far, a.back ? back.data() : face.data(), page.data(), s, got, over, w});
                for (int i = 0; i < N; ++i) assert(out[i] & 0x8000);
                if (!age && !yaw) assert(out[0] == 0xBDEF && out[N - 1] == 0xBDEF);
                if (!age && yaw == 16384) assert((out[96 * 256 + 128] & ~1) == 0x801E);        // it shows its back
            }
            int wrong = 0; for (int y = s.top; y < s.bottom; ++y) for (int x = s.left; x < s.right; ++x) wrong += out[y * 256 + x] != page[y * 256 + x];
            assert(!wrong);
        }
        for (int i = 0; i < 64; ++i) assert(out[N + i] == 0x7C1F);
    }
    std::puts("manual_flight_test: PASS"); return 0;
}
