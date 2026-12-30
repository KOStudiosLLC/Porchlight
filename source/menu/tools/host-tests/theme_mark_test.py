#!/usr/bin/env python3
"""The one rule for the colour of what is chosen (navSelectSheet.h, markOf): the first colour of the theme's own frame that dots really have and that stands out; never the see-through magenta."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
S = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source'
src = r'''
#include "navSelectSheet.h"
#include <cstdio>
using namespace NavSelectSheet;
int bad = 0; void is(const char *what, uint16_t got, uint16_t want) { if (got != want) { ++bad; std::printf("FAIL %s: %04x, not %04x\n", what, got, want); } }
int main() {
    const uint16_t magenta = 0x7c1f, orange = rgb15(30, 10, 4), blue = rgb15(9, 11, 25), white = 0x7fff, green = rgb15(9, 31, 16), red = rgb15(26, 2, 0), grey = rgb15(9, 9, 9);
    uint16_t f[16] = {magenta, white, magenta, magenta, orange}, o[16] = {magenta, 0, red};
    f[1] = blue; is("magenta that no dot has", markOf(f, 1u << 0 | 1u << 1 | 1u << 4, o, 0, blue, white), orange);
    is("magenta that a dot has", markOf(f, 0xffff, o, 0, blue, white), orange);
    uint16_t s[16] = {magenta, green, white, 0}; is("a colour that only the palette has", markOf(s, 1u << 0 | 1u << 2 | 1u << 3, o, 0, 0, white), white);
    is("the same where dots have it", markOf(s, 0xe, o, 0, 0, white), green);
    uint16_t g[16] = {magenta, 0, grey}; is("no colour in the frame: the sheet's strongest", markOf(g, 6, o, 6, 0, white), red);
    is("the sheet's, only what dots have", markOf(g, 6, o, 2, 0, white), grey);
    is("no pictures at all: the words' ink", markOf(nullptr, 0, nullptr, 0, 0, white), white);
    const uint16_t rose = rgb15(24, 19, 19);
    is("a frame all see-through, words with a tint: the sheet's strongest", markOf(g, 1, o, 6, 0, rose), red);
    is("the same without any colour in the sheet: the words' ink", markOf(g, 1, o, 2, 0, rose), rose);
    std::printf("%d wrong\n", bad); return bad != 0;
}'''
with tempfile.TemporaryDirectory() as d:
    (Path(d) / 't.cpp').write_text(src); subprocess.run(['c++', '-std=c++20', '-I', str(S), '-o', d + '/t', d + '/t.cpp'], check=True)
    r = subprocess.run([d + '/t']).returncode
print('RESULT:', 'FAIL' if r else 'PASS'); sys.exit(r)
