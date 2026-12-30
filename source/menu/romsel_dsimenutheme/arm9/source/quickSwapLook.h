// QUICK SWAP, the numbers everything on the page moves with (quickSwapCards.h).
#pragma once
#include "quickSwapRules.h"

namespace QuickSwap {

struct Fx {                                // 16.16; the console has no fractions of its own
    int32_t v = 0;
    constexpr Fx() {}
    constexpr Fx(int i) : v(i * 65536) {}
    constexpr Fx(double d) : v(int32_t(d * 65536 + (d < 0 ? -.5 : .5))) {}
    static constexpr Fx raw(int32_t r) { Fx f; f.v = r; return f; }
    constexpr Fx operator-() const { return raw(-v); }
    Fx &operator+=(Fx o) { v += o.v; return *this; }
    Fx &operator-=(Fx o) { v -= o.v; return *this; }
    Fx &operator*=(Fx o) { v = int32_t(int64_t(v) * o.v >> 16); return *this; }
    int round() const { return (v + 32768) >> 16; }
};
constexpr Fx operator+(Fx a, Fx b) { return Fx::raw(a.v + b.v); }
constexpr Fx operator-(Fx a, Fx b) { return Fx::raw(a.v - b.v); }
constexpr Fx operator*(Fx a, Fx b) { return Fx::raw(int32_t(int64_t(a.v) * b.v >> 16)); }
inline Fx operator/(Fx a, Fx b) { return Fx::raw(b.v ? int32_t(int64_t(a.v) * 65536 / b.v) : 0); }
constexpr bool operator<(Fx a, Fx b) { return a.v < b.v; }
constexpr bool operator>(Fx a, Fx b) { return a.v > b.v; }
constexpr bool operator<=(Fx a, Fx b) { return a.v <= b.v; }
constexpr bool operator>=(Fx a, Fx b) { return a.v >= b.v; }
constexpr Fx abs(Fx a) { return a.v < 0 ? -a : a; }
constexpr Fx clamp(Fx v, Fx a, Fx b) { return v < a ? a : v > b ? b : v; }
constexpr Fx mix(Fx a, Fx b, Fx t) { return a + (b - a) * t; }
inline Fx smooth(Fx t) { t = clamp(t, 0, 1); return t * t * (Fx(3) - Fx(2) * t); }
inline Fx sinTurn(int32_t turn) {          // 65536 = once round
    turn &= 65535;
    const bool neg = turn >= 32768; turn &= 32767;
    if (turn > 16384) turn = 32768 - turn;
    const Fx z = Fx::raw(turn * 4), q = z * z, r = z * (Fx(1.5706268) - q * (Fx(.6432292) - q * Fx(.0727102)));
    return neg ? -r : r;
}

}  // namespace QuickSwap
