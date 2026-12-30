// The same row in another order. Every tile goes from where it stands to its own new place, all at once; the chosen one stays
// under its frame. What has no place beside it any more goes out on the side it now lies on, what comes enters from the side it
// lay on. The tiles start softly and brake evenly like every tile that moves by itself (NavCarryMotion::glide), and a new order
// in the middle of it goes on from where each tile is, at the speed it has.
// A place is counted from the chosen tile: -1 the one to its left, 1 to its right. The third on either side is out of sight.
#pragma once
#include <cstdint>
#include <cstdlib>
#include "navCarryMotion.h"
struct NavRowDeal {
    static constexpr int Reach = 3, Places = 2 * Reach + 1;
    static constexpr int8_t Bare = 99;                      // of the row that goes: nothing stands there but an empty place
    static constexpr int8_t Leaving = 50;                   // Leaving + k: the order before sent it out from k, and it is still on its way
    NavCarryMotion::Glide old[Places], now[Places];         // Q8 dots from the middle: the row that goes, the row that comes
    int16_t was[Places] = {};                               // where the tiles of the row that goes were drawn when its picture was taken
    int8_t goal[Places] = {};
    bool on = false, here = false;                          // under way; the row that comes is drawn

    static int place(int k) { return (k * NavCarryMotion::RestPitch + (k < 0 ? -NavCarryMotion::RestSpread : k > 0 ? NavCarryMotion::RestSpread : 0)) * 256; }
    static int near(int k) { return k < -Reach ? -Reach : k > Reach ? Reach : k; }
    static bool in(int k) { return k >= -Reach && k <= Reach; }
    // to[k + Reach]: the new place of the tile that stands at k now.
    void begin(const int8_t (&to)[Places]) {
        for (int k = -Reach; k <= Reach; ++k) {
            const int i = k + Reach;
            old[i] = on && here ? now[i] : NavCarryMotion::Glide{place(k), 0};
            goal[i] = to[i] == Bare ? Bare : int8_t(near(to[i]));
        }
        on = true; here = false;
        taken();
    }
    // The going row's picture is taken where its tiles are now; until then it is drawn itself, on its way already.
    void taken() { for (int i = 0; i < Places; ++i) { now[i] = old[i]; was[i] = int16_t(NavCarryMotion::px(old[i].x)); } }
    // from[k + Reach]: the place, in the row that goes, of the tile that belongs at k. last: the order before; a tile it still has on
    // the way out turns round where it is.
    void deal(const int8_t (&from)[Places], NavRowDeal &last) {
        for (int k = -Reach; k <= Reach; ++k) {
            NavCarryMotion::Glide &g = now[k + Reach];
            const int f = from[k + Reach], out = f - Leaving;
            g = {place(k), 0};
            if (std::abs(k) == Reach || f == Bare) continue;     // out of sight it has no picture: what goes there is drawn by the row that goes, to the end
            if (in(out)) {
                if (last.on && last.leaves(out)) { g = last.old[out + Reach]; last.goal[out + Reach] = Bare; }
                else g = {place(last.goal[out + Reach] < 0 ? -Reach : Reach), 0};
            } else g = std::abs(f) < Reach ? old[f + Reach] : NavCarryMotion::Glide{place(near(f)), 0};
        }
        here = true;
    }
    // The third on either side is not in the picture that was taken: it lay out of sight.
    bool leaves(int k) const { const int g = goal[k + Reach]; return std::abs(k) < Reach && g != Bare && std::abs(g) == Reach; }
    bool bare(int k) const { return goal[k + Reach] == Bare; }
    // One picture. False: every tile is where it belongs.
    bool tick() {
        if (!on) return false;
        bool moves = !here;
        for (int k = -Reach; k <= Reach; ++k) {
            const int i = k + Reach;
            if (!bare(k) && (!here || leaves(k)) && (old[i].x != place(goal[i]) || old[i].v)) {
                NavCarryMotion::glide(old[i], place(goal[i]), NavCarryMotion::StepShape);
                moves = true;
            }
            if (here && (now[i].x != place(k) || now[i].v)) {
                NavCarryMotion::glide(now[i], place(k), NavCarryMotion::StepShape);
                moves = true;
            }
        }
        if (!moves) on = here = false;
        return moves;
    }
    int shift(int k) const { return on && in(k) ? NavCarryMotion::px(now[k + Reach].x - place(k)) : 0; }         // the row that comes
    int gone(int k) const { return in(k) && !bare(k) ? NavCarryMotion::px(old[k + Reach].x) - was[k + Reach] : 0; }   // the row that goes, from its picture
};
