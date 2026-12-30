#pragma once
// How the box of the upper screen goes down behind the hinge, or comes up from there: with the edge of a sheet of the lower screen (8,
// 24, 43 ... of 92 dots). The menu shows it on a layer (topBox.cpp), Home, which has none, as a picture of its start (navEnding.h).
namespace TopBoxMotion {
constexpr int Steps = 8, MidX = 96, MidY = 80;                        // refreshes; the dot of the arena its course is counted from
constexpr unsigned short Edge[Steps + 1] = {0, 356, 1069, 1906, 2618, 3203, 3658, 3976, 4096};   // of 4096: how far it has gone
// `away` of 4096: so many dots lower, so high (4096: all of it): it leans back.
template <class Sin, class Cos> inline void hinge(int away, int &down, int &high, Sin sin, Cos cos) {
    down = 170 * away / 4096 + sin(away * 4) * 3 / 4096; high = cos(419 + 2731 * away / 4096) * 4096 / 4083;
}
}
