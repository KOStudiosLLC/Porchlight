#!/usr/bin/env python3
"""Another theme comes through a circle: its movement (themeCircleMotion.h) and the colour both screens are meanwhile (themeColour.h), the real files.
  lines     for every circle of the movement each line of both screens says what is seen of every dot: the theme inside, the ring, the ground beyond, as the hardware reads the three words
  movement  it closes to nothing and opens past every corner, without a step back or a jump; turned round half way it goes on from there
  colour    the hue a person would name; a grey theme gets a grey that is neither black nor white; no picture: none
Every time: changes to the source that must each be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import subprocess
import tempfile

SRC = pathlib.Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source/graphics"
MAIN = r"""
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "themeCircleMotion.h"
#include "themeColour.h"
using namespace ThemeCircleMotion;
// GBATEK: X2 is the first dot beyond, X1 > X2 or X2 == 0 with X1 == 0: nothing. Window 0 goes before window 1.
static uint32_t seen(const Line &l, int x) {
    for (int w = 0; w < 2; ++w) {
        const uint32_t h = l.across >> (w * 16), v = l.down >> (w * 16);
        const int x1 = h >> 8 & 255, x2 = h & 255, y1 = v >> 8 & 255, y2 = v & 255;
        assert(y1 == 0 && y2 == 192);
        if (x >= x1 && x < x2) return l.layers >> (w * 8) & 63;
    }
    return l.layers >> 16 & 63;
}
static void circle(int inner, int outer, uint32_t in, uint32_t ring) {
    for (int e = 0; e < 2; ++e) for (int y = 0; y < 192; ++y) {
        const int far = away(e, y);
        assert(e ? far == 192 + 44 + 114 - y : far == y - 114);
        const Line l = line(half(inner, far), half(outer, far), in, ring, 0);
        for (int x = 0; x < 256; x += 1) {
            const double d = std::hypot(x < 128 ? 127 - x : x - 128, far) , slack = 1.5;       // to the inner edge of the dot
            const uint32_t is = seen(l, x);
            if (inner && d < inner - slack) assert(is == in);
            else if (d > inner + slack && d < outer - slack) assert(is == ring);
            else if (d > std::max(inner, outer) + slack) assert(is == 0);
            else assert(is == in || is == ring || is == 0);
        }
    }
}
static uint16_t rgb(int r, int g, int b) { return 0x8000 | r | g << 5 | b << 10; }
static std::vector<uint16_t> flat(uint16_t c) { return std::vector<uint16_t>(256 * 192, c); }
static uint16_t colourOf(const std::vector<uint16_t> &a, const std::vector<uint16_t> &b) { ThemeColour c; c.add(a.data(), 0x7C1F); c.add(b.data(), 0x7C1F); return c.colour(); }
static int top(uint16_t c) { return std::max({c & 31, c >> 5 & 31, c >> 10 & 31}); }
int main() {
    for (int r : Close) circle(r, 0, 63, 0);
    for (int r : Open) circle(r, r + Rim, 31, 63);
    for (int age = 0; age < RingAfter + RingEvery * 2; ++age) { const int out = ringOut(age); circle(std::max(0, out - RingWide), ringLight(age) ? out : 0, 0, 32); }
    int was = Far;
    for (int r : Close) { assert(r < was && was - r <= 45); was = r; }
    assert(!was && CloseSteps == 14);
    for (int r : Open) { assert(r > was && r - was <= 45); was = r; }
    assert(was * was > 128 * 128 + 350 * 350 && OpenSteps == 12);
    for (int r = 0; r <= Far; ++r) { const int i = closeFrom(r); assert(Close[i] < r || (!r && i == CloseSteps - 1)); assert(!i || Close[i - 1] >= r); }
    for (int a = 0; a < RingAfter; ++a) assert(!ringLight(a) && !ringOut(a));                                 // a prepared theme is there before the first ring
    for (int a = RingAfter; a < RingAfter + RingEvery; ++a) assert(ringLight(a) >= 0 && ringLight(a) <= 5 && (a == RingAfter || ringLight(a) <= ringLight(a - 1)) && ringOut(a) == (a - RingAfter) * 9);
    assert(ringLight(RingAfter) && !ringLight(RingAfter + RingEvery - 1) && ringLight(RingAfter + RingEvery) && !ringOut(RingAfter + RingEvery));
    assert(between(rgb(0, 10, 31), rgb(31, 0, 0), 0, 6) == (rgb(0, 10, 31) & 0x7FFF) && between(rgb(0, 10, 31), rgb(31, 0, 0), 6, 6) == (rgb(31, 0, 0) & 0x7FFF));

    assert(colourOf(flat(rgb(20, 2, 3)), flat(rgb(20, 2, 3))) == rgb(20, 2, 3));                              // as it is
    auto half = flat(rgb(30, 30, 30)); for (int i = 256 * 100; i < 256 * 192; ++i) half[i] = rgb(6, 14, 28);
    const uint16_t blue = colourOf(half, flat(rgb(31, 31, 31))); assert((blue >> 10 & 31) > 24 && (blue & 31) < 9);   // not the paler mean of both
    for (const auto &p : {flat(rgb(0, 0, 0)), flat(rgb(2, 2, 2)), flat(rgb(31, 31, 31))}) {
        const uint16_t c = colourOf(p, p); assert(c & 0x8000); assert(top(c) >= 10 && top(c) <= 23); assert((c & 31) == (c >> 5 & 31) && (c & 31) == (c >> 10 & 31)); }
    assert(colourOf(flat(rgb(5, 5, 8)), flat(rgb(5, 5, 8))) == rgb(6, 6, 10));                                 // a breath of blue is a grey still
    auto flames = flat(rgb(3, 3, 4)); for (int y = 0; y < 16; ++y) for (int x = 0; x < 32; ++x) flames[(y + 100) * 256 + x + 40] = rgb(31, 14, 2);
    const uint16_t night = colourOf(flames, flat(rgb(3, 3, 4))); assert((night & 31) <= (night >> 10 & 31) + 2 && top(night) == 10);
    const uint16_t dark = colourOf(flat(rgb(5, 0, 1)), flat(rgb(5, 0, 1))); assert(top(dark) == 12 && (dark & 31) == 12);
    const uint16_t pale = colourOf(flat(rgb(31, 31, 20)), flat(rgb(31, 31, 20))); assert(((pale & 31) * 5 + (pale >> 5 & 31) * 9 + (pale >> 10 & 31) * 2) / 16 <= 23);
    assert(!colourOf(flat(0), flat(0xFC1F)));                                                                  // holes, and the photo's place
    auto hole = flat(0xFC1F); for (int i = 0; i < 256 * 30; ++i) hole[i] = rgb(3, 20, 6);
    assert(colourOf(hole, hole) == rgb(3, 20, 6));
    puts("ok");
}
"""
WRONG = [
    ("themeCircleMotion.h", "if (a >= 128) { l.layers = in << 16; return l; }", ""),
    ("themeCircleMotion.h", "if (b >= 128) out = ring;", "if (b > 128) out = ring;"),
    ("themeCircleMotion.h", "Lines + Between + TileY - y", "Lines + TileY - y"),
    ("themeCircleMotion.h", "Close[i] >= r", "Close[i] > r"),
    ("themeCircleMotion.h", "r + b) * (r + b) <= n", "r + b) * (r + b) < n / 2"),
    ("themeCircleMotion.h", "115, 87, 63", "115, 125, 63"),
    ("themeCircleMotion.h", "a < 0 || ", ""),
    ("themeColour.h", "(p & 0x7FFF) == key", "false"),
    ("themeColour.h", "s < 4", "s < 0"),
    ("themeColour.h", "dots * 6", "dots * 3"),
    ("themeColour.h", "top < least", "false"),
    ("themeColour.h", "light > most", "false"),
    ("themeColour.h", "weight[hue] += s * s;", "weight[hue] += 1;"),
]


def run(folder, change=None):
    for name in ("themeCircleMotion.h", "themeColour.h"):
        text = (SRC / name).read_text()
        if change and change[0] == name:
            assert text.count(change[1]) == 1, change
            text = text.replace(change[1], change[2])
        (folder / name).write_text(text)
    (folder / "main.cpp").write_text(MAIN)
    made = subprocess.run(["c++", "-std=gnu++17", "-O1", "-Wall", "-I", str(folder), str(folder / "main.cpp"), "-o", str(folder / "t")], capture_output=True, text=True)
    if made.returncode:
        return False, made.stderr[:1500]
    out = subprocess.run([str(folder / "t")], capture_output=True, text=True)
    return out.returncode == 0 and out.stdout == "ok\n", (out.stdout + out.stderr)[:600]


# The card is pulled while the screens are shut: its page takes them and never returns, so the circle has to be gone before it.
page = (SRC.parent / "errorScreen.cpp").read_text()
assert 0 < page.index("navKeyCatcherResync();") < page.index("themeCircleOver();") < page.index("videoSetMode(MODE_0_2D")

with tempfile.TemporaryDirectory() as t:
    good, said = run(pathlib.Path(t))
    assert good, said
    for wrong in WRONG:
        good, said = run(pathlib.Path(t), wrong)
        assert not good, ("not caught", wrong)
print("theme circle: ok, %d changes caught" % len(WRONG))
