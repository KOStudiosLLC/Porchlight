#pragma once
// How the lid of a game case moves: a thumb, a latch, a lid with weight that falls the second half by itself, and lies. No platform in it.
#include <algorithm>
#include <cmath>
#include "caseSine.h"
namespace CaseBody {
struct Lid {
    float a = 0, w = 0; bool open = false; int press = 0; float knock = 0; bool hurry = false;   // degrees; hurry: a key was pressed before it lay flat
    // What lies in the case is still being read: the lid goes on up to where only the rim behind it is seen, slower and slower, and never
    // stops; it goes on from there as soon as all is there. Not for ever: what never comes is not waited for.
    static constexpr float Rim = 34, Creep = .12f; static constexpr int Longest = 90; bool waits = false; int waited = 0;
    void set(bool o) { if (o == open) return; open = o; hurry = false; waited = 0; if (o && a <= 0) press = 2; else w += o ? 2 : -3; }
    // One refresh. knock: how fast it struck, open (positive) or shut (negative).
    void tick() {
        knock = 0; if (press) { if (!--press) w = 4.2f; return; } if (open ? a >= 180 && w == 0 : a <= 0) return;
        const float side = open ? 1.f : -1.f, fall = -cosine(a * float(M_PI) / 180); const bool hand = open ? a < 105 : a > 72;
        w += (hand ? side * .72f : 0) + fall * .50f; w *= .985f; w = std::clamp(w, -13.f, 15.f); if (hurry && open) w = std::min(20.f, std::max(w, 9.f) + 1.6f); if (open && waits && waited < Longest && a < Rim + Longest * Creep) { ++waited; w = std::min(w, std::max(Creep, (Rim - a) * .2f)); }
        else if (waited && open && a < 60) { waited = Longest; w = std::max(w, 3.f); }   // all is there: a push, or it would be later than a lid that never waited
        a += w;
        if (a >= 180) { knock = w; a = 180; w = w > 2.2f && !hurry ? -w * .24f : 0; hurry = false; } if (a <= 0) { knock = w; a = 0; w = 0; }
    }
};
}
