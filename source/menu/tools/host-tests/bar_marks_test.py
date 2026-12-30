#!/usr/bin/env python3
"""One-screen mode's page bar: forty marks in a few sprites, dot for dot what forty sprites showed.

Compiles the real graphics/barMarks.h. Marks with every dot inked (a theme's own may be) lie over each other: later over earlier.
Checked for every number of programs and for settings in the row; and that graphics.cpp draws the bar this way. Planted faults: CONTROLS."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source/graphics"
CONTROLS = (("earlier over later", "if (dot) out", "if (dot && !(out[to / 2] >> (to & 1) * 4 & 15)) out"),
            ("one kind runs into the next", " && kind(i + many) == is", ""),
            ("a run of six", "Most = 5", "Most = 6"),
            ("a sprite for each", "many < most && ", "many < 1 && "))
MAIN = r'''
#include <cstdio>
#include <cstdlib>
#include "barMarks.h"
using namespace BarMarks;
static uint8_t marks[128], made[Wide * High];
static int dotOf(const uint8_t *p, int wide, int x, int y) { const int k = y * wide + x; return p[k / 2] >> (k & 1) * 4 & 15; }
int main() {
    int most = 0, bad = 0;
    for (int look = 0; look < 40; ++look) {
        srand(look); const int inked = look % 4;   // 0: all eight dots; 1 to 3: with holes
        for (int i = 0; i < 128; ++i) marks[i] = 0;
        for (int k = 0; k < 256; ++k) { const int x = k % 8; const bool on = inked == 0 || (inked == 1 && x > 1 && x < 6) || (inked > 1 && rand() % inked); if (on) marks[k / 2] |= (1 + rand() % 15) << (k & 1) * 4; }
        make(made, marks);
        for (int programs = 0; programs <= Places; ++programs) for (int set = 0; set < 3; ++set) {
            auto kind = [&](int i) { return i >= programs ? 1 : set && i < set * 2 - 1 ? 2 : 0; };   // settings first in the row: none, one, three
            uint8_t was[8][256] = {}, is[8][256] = {}; int sprites = 0;
            for (int i = 0; i < Places; ++i) for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) if (int d = dotOf(marks, 8, x, kind(i) * 8 + y)) was[y][27 + i * 5 + x] = d;
            draw(Most, kind, [&](int i, int k, int many) { ++sprites; for (int y = 0; y < 8; ++y) for (int x = 0; x < Wide; ++x) if (int d = dotOf(made, Wide, x, (k * Most + many - 1) * 8 + y)) is[y][27 + i * 5 + x] = d; });
            if (memcmp(was, is, sizeof was)) ++bad;
            if (sprites > most) most = sprites;
        }
    }
    printf("%d of 4920 bars differ, at most %d sprites for the forty marks\n", bad, most);
    return bad || most > 10;
}
'''


def run(header):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "barMarks.h").write_text(header)
        (Path(d) / "t.cpp").write_text(MAIN)
        b = subprocess.run(["c++", "-std=c++17", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-o", d + "/t", d + "/t.cpp"], capture_output=True, text=True)
        if b.returncode:
            return None, b.stderr[:600]
        r = subprocess.run([d + "/t"], capture_output=True, text=True)
        return r.returncode, r.stdout


header = (SOURCE / "barMarks.h").read_text()
code, said = run(header)
print(said, end="")
ok = code == 0
for name, a, b in CONTROLS:
    if header.count(a) != 1:
        print(f"control {name}: its place is not there once"); ok = False; continue
    code = run(header.replace(a, b))[0]
    caught = code is not None and code != 0
    print(f"control: {name} -> {'caught' if caught else 'NOT CAUGHT'}")
    ok &= caught
bar = (SOURCE / "graphics.cpp").read_text()
if bar.count("BarMarks::draw(several ? BarMarks::Most : 1,") != 1 or "bipXpos" in bar:
    print("graphics.cpp does not draw the bar's marks this way"); ok = False
print("bar_marks_test:", "PASS" if ok else "FAIL")
sys.exit(not ok)
