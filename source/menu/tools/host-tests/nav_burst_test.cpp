// What is deleted goes to pieces (navBurstDraw.h): the picture alone, on both screens. nav_burst_test.py builds it.
#include "navBurstDraw.h"
#include <cmath>
#include <cstdio>
#include <vector>
struct Trig { int sin(int a) const { return int(std::lround(4096 * std::sin(a * 2 * M_PI / 32768))); } int cos(int a) const { return int(std::lround(4096 * std::cos(a * 2 * M_PI / 32768))); } } trig;
static int bad = 0;
static void is(bool ok, const char *what, int at = 0) { if (!ok) { printf("FAIL %s (%d)\n", what, at); ++bad; } }
int main() {
    using namespace NavBurst;
    constexpr uint16_t Bar = 0x8421, Back = 0xA108; constexpr int W = 128, H = 116, X0 = 32, Y0 = 2;   // high up: its cloud reaches over the edge of the stage
    std::vector<uint16_t> screen(256 * 192, Bar), back(256 * Stage::High, Back), dots(W * H);
    for (int y = Stage::Top; y < Stage::Top + Stage::High; ++y) for (int x = 0; x < 256; ++x) screen[y * 256 + x] = Back;
    for (size_t i = 0; i < dots.size(); ++i) dots[i] = uint16_t(0x8000 | (i % 31 + 1) | (i / W % 31) << 5);
    dots[0] = dots[W - 1] = 0;                                              // a round corner
    for (int v = 0; v < 3; ++v) for (int u = 0; u < 3; ++u) dots[(H / 2 + v) * W + W / 2 + u] = 0;   // and a hole: the stage is seen through it
    Stage st; st.screen = screen.data(); st.clean();
    Shot s; s.dots = dots.data(); s.x0 = X0; s.y0 = Y0; s.w = W; s.h = H; s.cx = (X0 + W / 2) * 256; s.cy = (Y0 + H / 2) * 256;
    auto pieces = [&] { int n = 0; for (int y = Stage::Top; y < Stage::Top + Stage::High; ++y) for (int x = 0; x < 256; ++x) n += screen[y * 256 + x] != Back; return n; };
    std::vector<uint16_t> seen[BurstLife + 1]; std::vector<uint16_t> was = screen;
    for (int age = 0; age <= BurstLife; ++age) {
        Sent sent; wipe(st, sent, back.data()); burst(st, sent, trig, s, age, One); seen[age] = screen;
        // All that changed on the screen lies in what is sent to it.
        for (int y = 0; y < 192; ++y) for (int x = 0; x < 256; ++x) if (screen[y * 256 + x] != was[y * 256 + x]) is(x >= sent.x0 && x < sent.x1 && y >= sent.y0 && y < sent.y1, "a change that is not sent", age * 1000 + y);
        is(!(sent.x0 & 1) && !(sent.x1 & 1), "sent in halves of a word", age); was = screen;
    }
    // The bar above and the line below are not the burst's.
    for (int y = 0; y < 192; ++y) if (y < Stage::Top || y >= Stage::Top + Stage::High) for (int x = 0; x < 256; ++x) is(screen[y * 256 + x] == Bar, "a line that is not the stage's", y);
    // At its first picture it is the thing itself, at its last nothing.
    int same = 0; for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) same += seen[0][(Stage::Top + Y0 + y) * 256 + Stage::Left + X0 + x] != Back; is(same >= W * H * 97 / 100, "it begins as the thing", same);
    is(pieces() == 0, "something is left", pieces());
    // Back is the same with the age running down.
    for (int age = BurstLife; age >= 0; --age) { Sent sent; wipe(st, sent, back.data()); burst(st, sent, trig, s, age, One); is(screen == seen[age], "another picture on the way back", age); }
    // Come together, it is the thing to the dot, and nothing beside it.
    { Sent sent; wipe(st, sent, back.data()); stand(st, sent, s); for (int y = 0; y < Stage::High; ++y) for (int x = 0; x < 256; ++x) {
        const int u = x - Stage::Left - X0, v = y - Y0; const uint16_t c = u >= 0 && u < W && v >= 0 && v < H ? dots[v * W + u] : 0; is(screen[(Stage::Top + y) * 256 + x] == (c ? c : Back), "whole again it is not the thing", y * 1000 + x); }
      is(sent.x0 <= Stage::Left + X0 && sent.x1 >= Stage::Left + X0 + W && sent.y0 <= Stage::Top + Y0 && sent.y1 >= Stage::Top + Y0 + H, "whole again it is not sent"); wipe(st, sent, back.data()); is(pieces() == 0, "it does not go again"); }
    // The tile below: whole at 0, each piece in its place; gone by the end; no piece shares a turn with the one beside it; back is the same.
    for (int k = 0; k < Below::Turns; ++k) { const auto t = Below::turn(trig, k, 0); is(t.seen && t.m[0] >= 254 && t.m[0] <= 258 && !t.m[1] && !t.m[2] && t.m[3] >= 254 && t.m[3] <= 258, "turned at the start", k); is(!Below::turn(trig, k, BurstLife).seen, "a piece is left", k); }
    for (int r = 0; r < Below::Cells; ++r) for (int c = 0; c < Below::Cells; ++c) {
        const auto p = Below::place(r, c, 0); is(p.x == c * 16 - 24 && p.y == r * 16 - 24, "not in its place", r * 4 + c);
        if (c) is(Below::turnOf(r, c) != Below::turnOf(r, c - 1), "turns as its neighbour", r * 4 + c);
        if (r) is(Below::turnOf(r, c) != Below::turnOf(r - 1, c), "turns as the one above", r * 4 + c);
        for (int age = 0; age < BurstLife; ++age) { const auto q = Below::place(r, c, age); is(q.x > -128 - 16 && q.x < 128 + 16, "far off the screen", age); }
    }
    is(!Below::puff(0) && Below::puff(4) > One / 2 && !Below::puff(15), "the cloud");
    if (!bad) puts("ok"); return bad != 0;
}
