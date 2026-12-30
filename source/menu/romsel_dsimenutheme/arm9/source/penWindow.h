#pragma once
// The pen on a picture of which only a part is seen above. On the page below lies a small map of it with a window: what is seen.
// The pen takes the window, which stays under it, or, put down beside the window on the map, calls it there. Anywhere else on
// the free part of the page it takes the picture itself along, as a page in the manual's reader (manualReading.h): it slides on
// a little when it is let go, and gives a little over its edge. Pure arithmetic. Where map and free part lie is the caller's:
// nothing here knows a place on the screen.
#include "gameCoverView.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace PenWindow {
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    constexpr bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
// The map of a picture, as large as it fits into `room`, in its middle. Its sides are the picture's: a dot of it is as wide as it is high.
constexpr Rect mapIn(const Rect &room, int width, int height) {
    const int w = std::max(1, std::min(room.w, room.h * width / std::max(1, height))), h = std::max(1, std::min(room.h, room.w * height / std::max(1, width)));
    return {room.x + (room.w - w) / 2, room.y + (room.h - h) / 2, w, h};
}
// The window on that map: what the view shows, cut off at the picture's edges.
inline Rect windowOn(const Rect &map, const GameCover::View &v) {
    const auto on = [](int at, int size, int long_) { return int(int64_t(std::clamp(at, 0, size * 256)) * long_ / (size * 256)); };
    const int l = on(v.x - v.halfWidth(), v.width, map.w), r = on(v.x + v.halfWidth(), v.width, map.w), t = on(v.y - v.halfHeight(), v.height, map.h), b = on(v.y + v.halfHeight(), v.height, map.h);
    return {map.x + l, map.y + t, r - l, b - t};
}
constexpr int Least = 32;                     // a small window is still taken by a pen that comes down this near: so many dots, about its middle
constexpr int Give = 28;                      // over the edge the picture gives, less and less, never as much as this (dots above)

struct Pen {
    // One way of the picture, across or down. Q8 of its own dots, as the view.
    struct Axis {
        int64_t wish = 0; int at = 0, grip = 0, last = 0, speed = 0;
        static int low(int size, int half) { return size * 256 <= 2 * half ? size * 128 : half; }
        static int high(int size, int half) { return size * 256 <= 2 * half ? size * 128 : size * 256 - half; }
        static int give(int over, int most) { return int(int64_t(over) * most / (most + std::abs(over))); }
        int bound(int size, int half, int most) const {
            const int l = low(size, half), h = high(size, half), w = int(std::clamp<int64_t>(wish, -(1 << 24), 1 << 24)); return w < l ? l + give(w - l, most) : w > h ? h + give(w - h, most) : w;
        }
    } x, y;
    enum On : uint8_t { Off, Window, Picture, Else } on = Off;
    bool called = false, moves = false;       // called: the window is on its way to the pen; moves: something of this is still under way

    // One pass, `elapsed` refreshes after the last. `down`: the pen is down and its place known. True: the view is another one.
    bool step(GameCover::View &v, const Rect &map, const Rect &free, bool down, int px, int py, int elapsed) {
        elapsed = std::clamp(elapsed, 1, 4);
        const int hw = v.halfWidth(), hh = v.halfHeight(), dot = 65536 / v.scale, most = Give * dot, wasX = v.x, wasY = v.y;
        // What the keys did to the view since is where it goes on from.
        if (!moves) { x.at = v.x; y.at = v.y; }
        if (down && on == Off) {
            const Rect w = windowOn(map, v); const int cx = w.x + w.w / 2, cy = w.y + w.h / 2, rw = std::max(w.w, Least), rh = std::max(w.h, Least);
            const bool window = Rect{cx - rw / 2, cy - rh / 2, rw, rh}.has(px, py);
            const bool whole = v.width * 256 <= 2 * hw && v.height * 256 <= 2 * hh;            // all of it is seen: there is nothing to move
            on = whole ? Else : window || map.has(px, py) ? Window : free.has(px, py) ? Picture : Else; called = on == Window && !window;
            if (on != Else) {
                x.wish = x.at; y.wish = y.at; x.speed = y.speed = 0; x.last = px; y.last = py;
                x.grip = x.at - aim(px, map.x, map.w, v.width, hw); y.grip = y.at - aim(py, map.y, map.h, v.height, hh); moves = true;
            }
        } else if (!down && on != Off) { if (on == Window) x.speed = y.speed = 0; on = Off; }
        if (!moves) return false;
        for (int i = 0; i < elapsed; ++i) {
            if (on == Window) {
                if (called) { x.grip -= x.grip / 3 + sign(x.grip); y.grip -= y.grip / 3 + sign(y.grip); }
                x.wish = aim(px, map.x, map.w, v.width, hw) + x.grip; y.wish = aim(py, map.y, map.h, v.height, hh) + y.grip;
                near(x, v.width, hw, most); near(y, v.height, hh, most);
            } else if (on == Picture) {
                if (!i) { pull(x, px, dot, elapsed); pull(y, py, dot, elapsed); x.at = x.bound(v.width, hw, most); y.at = y.bound(v.height, hh, most); }
            } else { free_(x, v.width, hw, dot); free_(y, v.height, hh, dot); }
        }
        v.x = x.at; v.y = y.at;
        if (on == Off && !x.speed && !y.speed && still(x, v.width, hw) && still(y, v.height, hh)) moves = false;
        return v.x != wasX || v.y != wasY;
    }
    // The keys have it: the pen's part is over, and whatever stood over an edge is back at once with the view's own clamp.
    void drop() { on = on == Off ? Off : Else; moves = false; x.speed = y.speed = 0; }
private:
    static int sign(int n) { return (n > 0) - (n < 0); }
    static int across(int p, int from, int n, int size) { return int(int64_t((p - from) * 256 + 128) * size / std::max(1, n)); }     // the picture's dot under the middle of this one of the map
    // Called to a place near the map's edge, the window goes as far as the picture does and no farther: it does not give there.
    int aim(int p, int from, int n, int size, int half) const { const int to = across(p, from, n, size); return called ? std::clamp(to, Axis::low(size, half), Axis::high(size, half)) : to; }
    // A dot of the map is up to thirty of the picture above: it is not jumped to, the greater part of the way is made in every refresh.
    void near(Axis &a, int size, int half, int most) { const int to = a.bound(size, half, most), d = to - a.at; a.at += std::abs(d) < 16 ? d : d * 5 / 8; }
    void pull(Axis &a, int p, int dot, int elapsed) { const int d = (a.last - p) * dot; a.last = p; a.wish += d; a.speed = (a.speed + d / elapsed) / 2; }
    static void free_(Axis &a, int size, int half, int dot) {
        const int l = Axis::low(size, half), h = Axis::high(size, half);
        if (a.at < l || a.at > h) { const int e = a.at < l ? l : h, d = a.at - e; a.speed = 0; a.at = std::abs(d) < dot / 2 ? e : e + d * 3 / 4; return; }
        if (!a.speed) return;
        a.at += a.speed; a.speed = a.speed * 15 / 16; if (std::abs(a.speed) < dot / 6) a.speed = 0;
        if (a.at < l) a.at = l, a.speed = 0; else if (a.at > h) a.at = h, a.speed = 0;
    }
    static bool still(const Axis &a, int size, int half) { return a.at >= Axis::low(size, half) && a.at <= Axis::high(size, half); }
};
}
