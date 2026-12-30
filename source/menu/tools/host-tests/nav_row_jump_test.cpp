// The row's movement (graphics/navRowPass.h): a jump to the end of a page (L, R) takes no longer than 21 pictures, however far
// it is; turned round on the way, or followed by a step or a held arrow, it still comes to rest on the tile it was last sent to,
// and never passes it. Steps and held arrows keep their speed.
#include "../../romsel_dsimenutheme/arm9/source/graphics/navRowPass.h"
#include <cstdio>
static int bad = 0;
static void ok(bool c, const char *what, int n) { if (!c) { ++bad; std::printf("WRONG: %s (%d)\n", what, n); } }
static constexpr int T = NavRowPass::Tile;
static int run(NavRowPass &r, int &pos, int goal, int from) {            // pictures until rest; never past the goal
    int n = 0;
    while (r.tick(pos, goal, false) && n < 400) { ++n; ok(goal >= from ? pos <= goal : pos >= goal, "went past its goal", goal / T); }
    ok(pos == goal, "rest on another tile", goal / T);
    return n;
}
int main() {
    for (int t = 1; t <= 39; ++t) for (int back = 0; back < 2; ++back) {
        NavRowPass r; int pos = back ? t * T : 0; const int from = pos; r.at(pos);
        const int n = run(r, pos, back ? 0 : t * T, from);
        ok(n <= 21, "a jump takes more than 21 pictures", t);
        if (t == 1) ok(n <= 8, "a step takes more than 8 pictures", n);
    }
    for (int t = 6; t <= 39; ++t) for (int at = 1; at < 19; ++at) {      // the other shoulder on the way
        NavRowPass r; int pos = 0; r.at(0);
        for (int i = 0; i < at; ++i) r.tick(pos, t * T, false);
        int n = 0; while (r.tick(pos, 0, false) && n < 400) ++n;
        ok(pos == 0, "turned round: rest on another tile", t); ok(n <= 26, "turned round: more than 26 pictures", t * 100 + at);
        int m = 0; r.at(pos = 0); for (int i = 0; i < at; ++i) r.tick(pos, t * T, false);
        while (r.tick(pos, (t - 1) * T, false) && m < 400) ++m;           // a step back on the way
        ok(pos == (t - 1) * T, "a step on the way: rest on another tile", t); ok(m <= 26, "a step on the way: more than 26 pictures", t * 100 + at);
    }
    for (int t = 7; t <= 38; ++t) for (int at = 8; at <= 19; ++at) for (int d = -1; d <= 1; d += 2) {      // a step in the last pictures of a jump is a step, not a throw
        NavRowPass r; int pos = 0, n = 0, most = 0; r.at(0);
        for (int i = 0; i < at; ++i) r.tick(pos, t * T, false);
        if (t * T - pos > T / 3) continue;
        for (;; ++n) { const int was = pos; if (n > 99 || !r.tick(pos, (t + d) * T, false)) break; most = std::max(most, std::abs(pos - was)); }
        ok(pos == (t + d) * T, "a late step: rest on another tile", t); ok(n >= 4 && n <= 10, "a late step: not 4 to 10 pictures", n); ok(most <= 24, "a late step: more than 24 dots in a picture", most);
    }
    { NavRowPass r; int pos = 0, most = 0; r.at(0); run(r, pos, 22 * T, 0);    // after a jump a step is a step, a held arrow a held arrow
      const int n = run(r, pos, 21 * T, pos); ok(n <= 8, "the step after a jump", n);
      for (int i = 0; i < 60; ++i) { const int was = pos; r.tick(pos, 0, true); most = std::max(most, was - pos); }
      ok(most <= 13, "a held arrow faster than a tile in six pictures and a quarter", most); }
    std::printf(bad ? "nav_row_jump_test: %d wrong\n" : "nav_row_jump_test: all right\n", bad);
    return bad != 0;
}
