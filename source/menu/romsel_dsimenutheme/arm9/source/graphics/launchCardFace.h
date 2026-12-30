#pragma once
#include <nds/ndstypes.h>
#include "launchCardMotion.h"
// THE CARD AS EVERY START SHOWS IT, flat to the player: the label itself, narrowed to the card's width, in the outline of a DS
// card. One place for it: the start (launchCard.cpp) and a Switch inside Home (navEnding.h) show the same card.
namespace LaunchCardFace {
constexpr int Side = 128, LabelWide = 121;             // the label's 128 dots on the card's face
constexpr u32 DarkStage = 9 * 8 * 36 * 33;             // the theme's picture is dark where the card stands: this sum of its light, or less
inline u16 lit(u16 p, int g) {
    const u32 rb = p & 0x7C1F, gr = p & 0x03E0;
    return 0x8000 | ((rb + ((0x7C1F - rb) * g >> 4)) & 0x7C1F) | ((gr + ((0x03E0 - gr) * g >> 4)) & 0x03E0);
}
inline int greyOf(u16 p) { const int r = p & 31, g = p >> 5 & 31, b = p >> 10 & 31, m = r < g ? r : g; return m < b ? m : b; }
// Where the clip lies on the finished card (launchCardMotion.h): the rows of the label's picture; the clip's width there and how far its
// middle is from the card's, 1/16 dot. Is there a strip, and where does the foot begin: from the white beside the code upwards, the first row that is darker.
struct Opening { int roof, foot, wide, mid; };
inline Opening opening(const u16 *face, int stride = Side) {
    using namespace LaunchCardMotion;
    const auto white = [=](int y) { int s = 0; for (int x = 24; x < 44; ++x) s += greyOf(face[y * stride + x]); return s; };
    int full = 0, roof = LabelTop, foot = LabelEnd;
    for (int y = 104; y < 108; ++y) if (const int w = white(y); w > full) full = w;
    if (white(9) >= 20 * 24 && white(10) >= 20 * 24 && full >= 20 * 24) {
        roof = StripEnd;
        for (foot = FootMost; foot >= FootLeast && white(foot - 1) >= full - 24; --foot);
        if (foot < FootLeast) foot = FootMostly;                // the picture is as white as the foot
    }
    const int wide = (foot - roof) * 64 / 3;
    return {roof, foot, wide > 100 * 16 ? wide : 100 * 16, (roof + foot - Side) * 8};
}
inline u32 lightOf(u16 p) { return (p & 31) * 2 + (p >> 5 & 31) * 5 + (p >> 10 & 31); }
struct Edge { int left, right; };
inline Edge edge(int y) {
    constexpr u8 first[] = {7, 6, 5}, last[] = {5, 5, 6, 6, 7, 7, 8, 10, 12, 14}, right[] = {123, 122, 121};
    const int foot = y - (Side - 10);
    return {y < 3 ? first[y] : foot >= 0 ? last[foot] : 4, y < 3 ? Side - first[y] : foot >= 7 ? right[foot - 7] : 124};
}
// The label's column for each of the card's. Worked out once: two divisions a dot took longer than all the rest of the card.
struct Columns { s16 of[Side + 1]; constexpr Columns() : of() { for (int x = 0; x <= Side; ++x) of[x] = (2 * (x - 4) + 1) * Side / (2 * LabelWide); } };
inline constexpr Columns columns;
// Row `y` of the card. A dark card on a dark theme would be a label in the air: light runs along its edge there.
inline void row(const u16 *label, u16 *to, int y, bool dark) {
    const Edge e = edge(y); const u16 *const from = label + y * Side;
    for (int x = 0; x < Side; ++x) {
        if (x < e.left || x >= e.right) { to[x] = 0; continue; }
        const int i = columns.of[x]; const u16 a = from[i], b = from[i + 1];
        to[x] = (columns.of[x + 1] > i + 1 ? (a & b & 0x7FFF) + ((a ^ b) >> 1 & 0x3DEF) : a) | 0x8000;    // a column that finds no place is shared with its neighbour: a letter keeps its strokes
    }
    if (!dark) return;
    to[e.left] = lit(to[e.left], y < 40 ? 7 : 5); to[e.right - 1] = lit(to[e.right - 1], 4);
    if (!y) for (int x = e.left; x < e.right; ++x) to[x] = lit(to[x], 7);
}
}
