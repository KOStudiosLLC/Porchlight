#pragma once
// How another theme comes, a step a refresh (themeCircle.cpp). Dots from the middle of the chosen tile; the far corner of the upper screen is 376 away.
// Pure: tools/host-tests/theme_circle_test.py.
#include <stdint.h>
namespace ThemeCircleMotion {
constexpr int Lines = 192, Between = 44, TileY = 114, Far = 380;   // Between: the gap between the screens
constexpr uint16_t Close[] = {338, 296, 255, 216, 180, 146, 115, 87, 63, 42, 25, 12, 4, 0};
constexpr uint16_t Open[] = {12, 30, 52, 78, 108, 141, 176, 213, 252, 293, 336, 380};
constexpr int CloseSteps = sizeof(Close) / 2, OpenSteps = sizeof(Open) / 2, Rim = 7;
inline int closeFrom(int r) { int i = 0; while (i < CloseSteps - 1 && Close[i] >= r) ++i; return i; }   // turned round while it opened: on from there
// While the theme is not there yet a soft ring runs outwards from the tile, again and again; not for one that was prepared, which is there before the first.
constexpr int RingAfter = 24, RingEvery = 56, RingWide = 26;
inline int ringOut(int age) { return age < RingAfter ? 0 : (age - RingAfter) % RingEvery * 9; }
inline int ringLight(int age) { const int a = (age - RingAfter) % RingEvery; return a < 0 || a >= 24 ? 0 : 5 - a / 5; }   // of 16
constexpr int GroundSteps = 6, TurnSteps = 10;                      // until the ground behind a dimmed page is the colour; from one colour to another
inline uint16_t between(uint16_t a, uint16_t b, int k, int of) {
	uint16_t is = 0;
	for (int s = 0; s < 15; s += 5) { const int x = a >> s & 31, y = b >> s & 31; is |= (x + (y - x) * k / of) << s; }
	return is;
}
constexpr int root(int n) { int r = 0; for (int b = 256; b; b >>= 1) if ((r + b) * (r + b) <= n) r += b; return r; }
// A line's three words for the engine's windows (WIN0H and WIN1H, WIN0V and WIN1V, WININ and WINOUT). In the inner circle, `a` dots wide to each side, the
// layers `in` are seen, in the ring round it up to `b` `ring`, beyond `out`. A window has no right edge at 256: a circle as wide as the line is said as "beyond".
struct Line { uint32_t across, down, layers; };
inline Line line(int a, int b, uint32_t in, uint32_t ring, uint32_t out) {
	Line l = {0, Lines | Lines << 16, 0};
	if (a >= 128) { l.layers = in << 16; return l; }
	if (a) l.across = uint32_t((128 - a) << 8 | (128 + a));
	if (b >= 128) out = ring;
	else if (b > a) l.across |= uint32_t((128 - b) << 8 | (128 + b)) << 16;
	l.layers = in | ring << 8 | out << 16;
	return l;
}
inline int away(int engine, int y) { return engine ? Lines + Between + TileY - y : y - TileY; }          // the second engine is above
inline int half(int r, int far) { const int n = r * r - far * far; return n > 0 && r > 0 ? (n >= 128 * 128 ? 128 : root(n)) : 0; }
}
