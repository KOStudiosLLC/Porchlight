// Which tile the frame belongs to while the row is on its way (graphics/navRowPass.h, shown()): the number, the title's change, the tile behind the frame
// and the word under it all follow it. On every way it goes towards the goal, never past it and never back. Sent back in the middle, the row still rolls on
// a little: then the number goes with the row, turns round when the row does, once, and is never a tile the row is not on or just coming to.
#include <cstdio>
#include <cstdlib>
#include "../../romsel_dsimenutheme/arm9/source/graphics/navRowPass.h"
static constexpr int T = NavRowPass::Tile;
static int bad = 0;
struct Way {
    NavRowPass r; int pos, last; const char *what; int from; bool said = false, sentBack = false;
    Way(const char *w, int tile) : pos(tile * T), last(tile), what(w), from(tile) { r.at(pos); }
    bool tick(int goal, bool run = false) {
        const int was = pos; const bool moved = r.tick(pos, goal * T, run); const int s = r.shown(goal * T);
        bool wrong = last <= goal ? s < last || s > goal : s > last || s < goal;
        if (sentBack) wrong = (s - last) * (pos - was) < 0 || std::abs(s * T - pos) > (r.counting ? T / 2 : 35);
        if (wrong && !said) { said = true; if (bad++ < 12) std::printf("WRONG (%s from %d): %d, then %d, on the way to %d at %d dots\n", what, from, last, s, goal, pos); }
        last = s; return moved;
    }
    void rest(int goal) { for (int n = 0; n < 400 && tick(goal); ++n) {} if (last != goal || pos != goal * T) { ++bad; std::printf("WRONG (%s): rests as %d, not %d\n", what, last, goal); } }
};
int main() {
    int right = 0, left = 0;
    for (int a = 0; a < 40; ++a) for (int b = 0; b < 40; ++b) if (a != b) { Way w("a way", a); w.rest(b); }
    // one step changes over as early to the left as to the right
    for (int side = 0; side < 2; ++side) { Way w("one step", 20); const int goal = side ? 19 : 21; int n = 0; while (w.last == 20 && n < 60) { w.tick(goal); ++n; } (side ? left : right) = n; }
    if (left != right) { ++bad; std::printf("WRONG: one step changes over after %d refreshes to the right, %d to the left\n", right, left); }
    // held: a tile every six pictures, let go anywhere
    for (int side = -1; side < 2; side += 2) for (int held = 1; held < 200; ++held) {
        Way w("held", side > 0 ? 0 : 39); int goal = side > 0 ? 1 : 38;
        for (int n = 1; n <= held; ++n) { if (n > 18 && n % 6 == 0) goal = std::clamp(goal + side, 0, 39); w.tick(goal, n > 18); }
        w.rest(goal);
    }
    // turned round, or sent further, in the middle of a way
    std::srand(1);
    for (int side = -1; side < 2; side += 2) for (int turn = 1; turn < 9; ++turn) for (int back = 0; back < 3; ++back) {      // one step, and back again: the number is never a third time another
        Way w("a step and back", 20); w.sentBack = true; int changes = 0, seen = 20;
        for (int n = 0; n < 60; ++n) { const int goal = n < turn ? 20 + side : 20 + side - side * (back + 1); if (goal < 0) break; w.tick(goal); changes += w.last != seen; seen = w.last; }
        if (changes > 2 + back) { ++bad; std::printf("WRONG (a step and back after %d refreshes): the number changes %d times\n", turn, changes); }
    }
    for (int i = 0; i < 200000; ++i) {
        Way w("sent elsewhere", std::rand() % 40); w.sentBack = true; int goal = w.from;
        for (int k = 0; k < 4; ++k) { goal = std::rand() % 3 ? std::clamp(goal + (std::rand() % 2 ? 1 : -1), 0, 39) : std::rand() % 40; const bool run = std::rand() % 4 == 0; for (int n = std::rand() % 14; n > 0; --n) w.tick(goal, run); }
        w.rest(goal);
    }
    // pulled by the stylus, without the frame: no two tiles nearer than at rest, and at rest the same row
    for (int x = 0; x <= 39 * T * 256; x += 64) {
        NavRowPass r; r.x = x;
        int near = 0, moved = 0;
        for (int s = 1; s < 40; ++s) near += r.tileX(s, false) - r.tileX(s - 1, false) < T - 1;
        for (int s = 0; s < 40; ++s) moved += x % (T * 256) == 0 && r.tileX(s, false) != r.tileX(s);
        if (near || moved) { ++bad; std::printf("WRONG (pulled) at %d: %d tiles too near, %d at rest elsewhere\n", x, near, moved); break; }
    }
    std::printf("%d wrong; one step changes over after %d refreshes to the right and %d to the left\n", bad, right, left);
    return bad != 0;
}
