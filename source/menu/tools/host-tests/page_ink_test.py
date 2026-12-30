#!/usr/bin/env python3
"""The three inks of a page of words (graphics/navPageInk.h): exactly the old greys on white and on black paper; on any other paper every ink reads,
its softer steps lie between the paper and the ink, and the quiet one is never the strongest."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/arm9/source/graphics'
C = r'''
#include <cstdio>
#include <cstdint>
#include "navPageInk.h"
static int bad;
static void no(const char *w, int a, int b) { if (++bad < 9) printf("FAIL %s: %04x %d\n", w, a, b); }
int main() {
    const int tones[3][3] = {{20, 10, 2}, {23, 14, 5}, {26, 20, 13}};
    for (int dark = 0; dark < 2; ++dark) {
        const NavPageInk k = nav_page_ink(dark ? 0 : 0x7FFF, dark ? 0x7FFF : 0);
        for (int p = 0; p < 3; ++p) for (int c = 0; c < 3; ++c) { const int v = dark ? tones[p][c] : 31 - tones[p][c]; if (k.own || k.step[p][c] != (v | v << 5 | v << 10)) no("the old greys", p, c); }
    }
    int own = 0, n = 0;
    for (int r = 0; r < 32; r += 3) for (int g = 0; g < 32; g += 3) for (int b = 0; b < 32; b += 3) {
        const uint16_t paper = r | g << 5 | b << 10; const unsigned light = nav_ink_light(paper);
        const bool dark = nav_ink_contrast(0, light) > nav_ink_contrast(nav_ink_light(0x7FFF), light);     // ThemeTextures::dialogInk sees to that
        const NavPageInk k = nav_page_ink(dark ? 0 : 0x7FFF, paper); ++n; own += k.own;
        for (int p = 0; p < 3; ++p) {
            const unsigned a = nav_ink_light(k.step[p][0]), h = nav_ink_light(k.step[p][1]), i = nav_ink_light(k.step[p][2]);
            if (nav_ink_contrast(i, light) < 36) no("reads", paper, nav_ink_contrast(i, light));
            if (dark ? !(a <= light && h <= a && i <= h) : !(a >= light && h >= a && i >= h)) no("steps in order", paper, p);
        }
        if (nav_ink_contrast(nav_ink_light(k.step[2][2]), light) > nav_ink_contrast(nav_ink_light(k.step[0][2]), light)) no("the quiet one is quiet", paper, 0);
        if (nav_page_mix(k.step[1][0], k.paper, 8, 8) != k.paper) no("fades into the paper", paper, 0);
    }
    printf("%s: %d papers, %d with inks of their own\n", bad ? "FAIL" : "PASS page ink", n, own);
    return bad != 0;
}
'''
with tempfile.TemporaryDirectory() as d:
    (Path(d) / 't.cpp').write_text(C)
    subprocess.run(['clang++', '-std=c++17', '-Wall', '-I', str(R), '-o', d + '/t', d + '/t.cpp'], check=True)
    sys.exit(subprocess.run([d + '/t']).returncode)
