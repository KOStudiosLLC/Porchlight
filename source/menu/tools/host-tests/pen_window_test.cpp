// The pen on the small map of a cover, and on the free part of the page (penWindow.h).
#include "penWindow.h"
#include <cstdio>
using namespace PenWindow; using GameCover::View;
static int bad = 0; static void must(bool ok, const char *what, int a = 0, int b = 0, int c = 0) { if (!ok) { ++bad; printf("  %s (%d, %d, %d)\n", what, a, b, c); } }
static bool inside(const View &v) { View q = v; q.clamp(); return q.x == v.x && q.y == v.y; }
struct Place { Rect room, free; };
int main() {
    // Today's page, the new one, and that moved: no place is known to the pen.
    const Place places[] = {{{20, 67, 82, 70}, {0, 12, 256, 144}}, {{24, 46, 208, 115}, {0, 44, 256, 124}}, {{31, 47, 208, 115}, {0, 44, 256, 124}}};
    const int sizes[][2] = {{768, 690}, {256, 230}, {1024, 1024}, {725, 1000}, {400, 192}};
    for (const auto &place : places) for (const auto &size : sizes) for (const int scale : {0, 256, 384, 768}) {
        View start; start.reset(size[0], size[1]); if (scale) start.scale = scale; else start.fit(); start.clamp();
        const Rect map = mapIn(place.room, size[0], size[1]); const int dot = 65536 / start.scale;
        must(map.x >= place.room.x && map.y >= place.room.y && map.x + map.w <= place.room.x + place.room.w && map.y + map.h <= place.room.y + place.room.h, "map outside its room", map.x, map.y, map.w);
        const bool roomX = size[0] * 256 > 2 * start.halfWidth() + 2 * 8 * dot, roomY = size[1] * 256 > 2 * start.halfHeight() + 2 * 8 * dot;
        const bool whole = size[0] * 256 <= 2 * start.halfWidth() && size[1] * 256 <= 2 * start.halfHeight();
        if (whole) for (const bool on : {true, false}) {   // all of it is seen above: the pen moves nothing, on the map or beside it
            View v = start; Pen p; const int px = on ? map.x + map.w / 2 : 200, py = on ? map.y + map.h / 2 : place.free.y + 2; bool moved = false;
            for (int i = 0; i < 20; ++i) moved |= p.step(v, map, place.free, true, px - i, py + i / 2, 1); for (int i = 0; i < 20; ++i) moved |= p.step(v, map, place.free, false, 0, 0, 1);
            must(!moved && !p.moves && v.x == start.x && v.y == start.y, "all of it is seen and the pen moves it", v.x - start.x, v.y - start.y, scale);
        }
        if (!whole) {   // taken in the middle: nothing moves; dragged: it stays under the pen; let go: it stays there
            View v = start; Pen p; Rect w = windowOn(map, v); int px = w.x + w.w / 2, py = w.y + w.h / 2;
            must(!p.step(v, map, place.free, true, px, py, 1), "the pen only touched it and it moved"); must(p.on == Pen::Window && !p.called, "not taken", p.on);
            const View was = v; const int go = 12;
            for (int i = 1; i <= go; ++i) p.step(v, map, place.free, true, px + (roomX ? i : 0), py, 1);
            for (int i = 0; i < 4; ++i) p.step(v, map, place.free, true, px + (roomX ? go : 0), py, 1);
            const int64_t want = std::min<int64_t>(Pen::Axis::high(v.width, v.halfWidth()), was.x + int64_t(go) * 256 * v.width / map.w), one = 256 * v.width / map.w;
            if (roomX) must(v.x >= was.x && std::llabs(std::clamp(v.x, Pen::Axis::low(v.width, v.halfWidth()), Pen::Axis::high(v.width, v.halfWidth())) - want) <= one, "the window is not under the pen", v.x, int(want), int(one));
            for (int i = 0; i < 60; ++i) p.step(v, map, place.free, false, 0, 0, 1);
            must(!p.moves && inside(v), "not at rest inside after letting go", v.x, v.y); if (roomX) must(std::llabs(v.x - want) <= one, "went on after letting go", v.x, int(want));
        }
        if (roomX && roomY) {   // put down beside it: it comes quickly, and no step is a jump
            View v = start; Pen p; const int px = map.x + map.w - 2, py = map.y + map.h - 2; const Rect w = windowOn(map, v);
            if (px > w.x + std::max(w.w, Least) && py > w.y + std::max(w.h, Least)) {
                const int far_ = Pen::Axis::high(v.width, v.halfWidth()) - v.x; int most = 0, n = 0;
                for (; n < 60; ++n) { const int was = v.x; p.step(v, map, place.free, true, px, py, 1); most = std::max(most, std::abs(v.x - was)); if (Pen::Axis::high(v.width, v.halfWidth()) - v.x < dot) break; }
                must(p.on == Pen::Window && p.called, "not called"); must(inside(v), "called over the edge", v.x, v.y); must(n <= 18, "comes slowly", n); must(most <= far_ * 2 / 5 + dot, "jumps", most, far_);
            }
        }
        {   // the picture itself, dot for dot; it slides on and stops; over the edge it gives, less than Give, and comes back
            View v = start; Pen p; const int py = place.free.y + 2, px0 = 200;
            if (!whole && !map.has(px0, py)) {
                p.step(v, map, place.free, true, px0, py, 1); must(p.on == Pen::Picture, "the page's free part does not take the picture", p.on); const int was = v.x;
                for (int i = 1; i <= 5; ++i) p.step(v, map, place.free, true, px0 - i, py, 1);
                if (roomX) must(v.x - was == 5 * dot, "not dot for dot", v.x - was, 5 * dot);
                const int let = v.x; int n = 0; for (; p.moves || !n; ++n) { p.step(v, map, place.free, false, 0, 0, 1); if (n > 90) break; }
                must(n <= 90, "slides for ever"); must(inside(v), "rests outside", v.x); if (roomX) must(v.x > let, "does not slide on");
                p.step(v, map, place.free, true, px0, py, 1); for (int i = 1; i < 200; ++i) p.step(v, map, place.free, true, px0 - i, py, 1);
                const int h = Pen::Axis::high(v.width, v.halfWidth()); if (!roomX || h - start.x < 150 * dot) must(v.x > h, "does not give at the edge", v.x, h); must(v.x - h < Give * dot, "gives too much", (v.x - h) / dot);
                for (n = 0; p.moves || !n; ++n) { p.step(v, map, place.free, false, 0, 0, 1); if (n > 60) break; } must(n <= 40 && inside(v), "does not come back", n, v.x);
            }
        }
        {   // nearer and farther under the pen, a slow pass, the cross in between: always inside once at rest, never far out
            View v = start; Pen p; unsigned seed = 7 + scale;
            for (int i = 0; i < 4000; ++i) {
                seed = seed * 1103515245u + 12345u; const int k = seed >> 16; const bool down = (i / 37) % 3; v.scale += (i / 100) % 3 == 1 ? 8 : (i / 100) % 3 == 2 ? -8 : 0; v.clamp(); if (!(k % 97)) p.drop(), v.clamp();
                p.step(v, map, place.free, down, k % 256, (k >> 4) % 192, 1 + k % 3); View q = v; q.clamp(); const int d = 65536 / v.scale;
                must(std::abs(q.x - v.x) <= Give * d + 2 * d && std::abs(q.y - v.y) <= Give * d + 2 * d, "far outside", (v.x - q.x) / d, (v.y - q.y) / d, i); if (bad > 20) return 1;
            }
            for (int i = 0; i < 90; ++i) p.step(v, map, place.free, false, 0, 0, 1); must(!p.moves && inside(v), "not at rest in the end");
        }
    }
    puts(bad ? "FAIL" : "PASS: the pen on the map and on the page"); return bad != 0;
}
