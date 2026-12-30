#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>

// THE CARD OF A PAUSED GAME ABOVE THE ROW, and how one of them follows the other. They lie on one strip, each where the selection went to find it, and what the upper screen
// shows of the strip moves on by one place with every step: two neighbours pass together, a third one follows them, and a step back turns the same strip round where it is.
// The way is that of the cards in the quick swap: off softly, there without a swing.
namespace PausedPrint {
constexpr int X = 64, Y = 40, Width = 128, Height = 96, Rim = 4, Foot = 20;      // the picture on the upper screen, the white around it and below it
constexpr int Across = 212, Down = 180;                                          // from card to card
struct Slide {
    static constexpr int Cards = 4;                                              // more are never on their way: from the strongest hold two are seen
    struct Card { uint32_t id = 0; int x = 0, y = 0; };                          // id 0: none
    struct Axis {                                                                // in 1/256 dot
        int at = 0, vel = 0, to = 0, soft = 0;
        void aim(int dots) { to = dots * 256; soft = std::abs(to - at) / 20 + 26; }
        bool rests() const { return at == to; }
        void step() {
            const int d = to - at;
            if (std::abs(d) <= 180 && std::abs(vel) <= 640) { at = to; vel = 0; return; }
            const int most = soft + std::abs(vel) / 4;
            int v = std::max(vel - most, std::min(vel + most, d * 9 / 32));
            if (std::abs(v) < 90) v = d > 0 ? 90 : -90;
            vel = v; at += v;
        }
        int dots() const { return (at + 128) >> 8; }
    };
    Card card[Cards];
    Axis x, y;
    uint32_t now = 0;

    bool active() const { return !x.rests() || !y.rests(); }
    int left(const Card &c) const { return c.x - x.dots(); }                     // so far beside its place
    int top(const Card &c) const { return c.y - y.dots(); }
    // From the card that is up to the next one, which lies to that side. aside: the one that is up is so far beside its place at the moment (it was leaving for a box).
    void change(uint32_t old, uint32_t next, int side, bool vertical, int asideX = 0, int asideY = 0) {
        if (next == old) return;
        if (!active() || now != old) { *this = Slide{}; card[0].id = old; }
        x.at -= asideX * 256; y.at -= asideY * 256;
        const int wayX = vertical ? 0 : side, wayY = vertical ? side : 0;
        Card *is = nullptr;
        for (Card &c : card) if (c.id == next && (c.x * 256 - x.to) * wayX + (c.y * 256 - y.to) * wayY > 0) is = &c;
        if (!is) {
            is = &card[0];
            for (Card &c : card) { if (!c.id) { is = &c; break; } if (far(c) > far(*is)) is = &c; }
            *is = {next, x.to / 256 + wayX * Across, y.to / 256 + wayY * Down};
        }
        x.aim(is->x); y.aim(is->y); now = next;
    }
    void advance(int n) { while (n-- > 0 && active()) { x.step(); y.step(); } }
private:
    int far(const Card &c) const { return std::max(std::abs(left(c)), std::abs(top(c))); }
};
}
