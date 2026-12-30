// The pen turns what stands above in Details (gameCaseHandling.h, caseMove.h): the side facing the player stays under it, however
// seldom the page's loop comes round; let go in a movement it runs out and stops; held still and let go it stands; the arrows win.
#include "caseLid.h"
#include "caseMove.h"
#include <cstdio>
#include <cstdlib>
using namespace GameCaseHandling;
static int bad; static void must(bool ok, const char *what, double a = 0, double b = 0) { if (!ok) { ++bad; printf("FAIL %s (%.2f, %.2f)\n", what, a, b); } }
int main() {
    for (const Object &o : Objects) for (int every : {1, 2, 3}) {
        Hands h; int yaw = 0, zoom = 4096, was = 0, most = 0, least = 1 << 20; h.penMoves(0); int dots = 0;
        for (int f = 0; f < 60; ++f) {                                  // 3 dots a refresh to the right, told every so many refreshes
            dots += 3; if (f % every == every - 1) h.penMoves(dots), dots = 0;
            h.penFrame(); h.apply(o.feel, yaw, zoom); if (f > 12) { most = std::max(most, was - yaw); least = std::min(least, was - yaw); } was = yaw;
        }
        const double dot = 32768 / (2 * M_PI) / (o.edgeQ8 / 256.);       // what one dot is at its edge
        must(std::abs(-yaw / dot - 180) < 14, "it does not stay under the pen", -yaw / dot, 180);
        must(least > 0 && most <= least * 3.2 , "it goes in jerks", least, most);
        h.penUp(); int last = yaw, step = most, n = 0; const int from = yaw;
        while (h.pulls() && n < 200) { h.penFrame(); h.apply(o.feel, yaw, zoom); must(last - yaw <= step + 1, "it speeds up after it was let go", last - yaw, step); step = last - yaw; last = yaw; ++n; }
        must(n > 12 && n < 60, "it does not run out in good time", n); must((from - yaw) / dot > 6 && (from - yaw) / dot < 60, "it runs too far, or not at all", (from - yaw) / dot); must(step < 3 * dot, "it stops with a jolt", step, dot);
    }
    { Hands h; int yaw = 0, zoom = 4096; h.penMoves(40); for (int f = 0; f < 30; ++f) h.penFrame(), h.apply(Box, yaw, zoom); const int at = yaw; must(h.busy(), "the pen on it is no hand");
      h.penUp(); for (int f = 0; f < 30; ++f) h.penFrame(), h.apply(Box, yaw, zoom); must(yaw == at, "held still and let go it runs", yaw, at); must(!h.busy(), "it is never free again"); }
    { Hands h, k; int a = 0, b = 0, z = 4096; h.penMoves(50); h.penFrame(); h.apply(Box, a, z); a = 0; for (int f = 0; f < 20; ++f) { h.press(1, f); k.press(1, f); h.penFrame(); k.penFrame(); h.apply(Box, a, z); k.apply(Box, b, z); } must(a == b, "the arrow does not win", a, b);
      for (int f = 0; f < 20; ++f) { h.press(0, false); k.press(0, false); h.penFrame(); k.penFrame(); h.apply(Box, a, z); k.apply(Box, b, z); } must(a == b, "the arrow let go, the pen of before pulls again", a, b); }
    { CaseMove::Body c; Hands h; for (int f = 0; f < 200; ++f) c.tick(h, true, false, true, false); const float from = c.yaw(); h.penMoves(0); h.penFrame(); c.tick(h, false, false, true, false); must(std::fabs(c.yaw() - from) < .6f, "it jumps as the pen comes down", c.yaw(), from);
      const float at = c.yaw(); for (int f = 0; f < 60; ++f) h.penMoves(2), h.penFrame(), c.tick(h, false, false, true, false); must(std::fabs(at - c.yaw() - 120 * 81 * 360 / 32768.) < 6, "the closed case does not follow", at - c.yaw());
      h.penUp(); float last = c.yaw(); int n = 0; do { last = c.yaw(); h.penFrame(); c.tick(h, false, false, true, false); } while (std::fabs(c.yaw() - last) > .01f && ++n < 200); must(n > 8 && n < 70, "the closed case does not come to rest", n); }
    if (!bad) puts("PASS pen_turns_case: box, card and manual"); return bad != 0;
}
