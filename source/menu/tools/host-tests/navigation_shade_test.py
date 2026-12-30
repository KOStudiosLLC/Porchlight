#!/usr/bin/env python3
"""navigationShade.h without library divisions: every pixel it shades and every
footer it measures is exactly what the division version gave, on the host.

nav_shadow_pixel() divided each channel's product by 255 (a quotient and a
remainder) and nav_footer_opacity() each luma by 10; the ARM9 has no divider, so
each was a library call per channel per pixel: a visible share of the menu's
start-up (__udivsi3 in the guest's sampling profile, home-stage3 STATUS). They
now multiply (exact over their whole input ranges).

Exhaustive: nav_shadow_pixel for all 65,536 pixels x 256 opacities x the 16
dither cells; nav_shadow_row (the row form the top border uses) for every pixel
at every opacity, dither row and row start; nav_footer_opacity for 2,000 random
192-row screens plus flat and two-tone ones. The previous code is below as it was in navigationShade.h at
SHADE_BASE. Negative controls: three mutants must be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
HEADER = ROOT / 'romsel_dsimenutheme' / 'arm9' / 'include' / 'navigationShade.h'

HARNESS = r'''
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "navigationShade.h"

static inline uint16_t old_shadow_pixel(uint16_t pixel, uint8_t opacity, unsigned x, unsigned y) {
    static const uint8_t bayer[16] = {0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5};
    const unsigned threshold = bayer[(y&3)*4+(x&3)]*16+8;
    uint16_t out = pixel & 0x8000;
    for (unsigned shift = 0; shift <= 10; shift += 5) {
        const unsigned channel = (pixel >> shift) & 31;
        const unsigned product = channel * (255-opacity);
        unsigned shaded = product/255;
        if (product%255 > threshold && shaded < channel) ++shaded;
        out |= (uint16_t)(shaded << shift);
    }
    return out;
}

static inline unsigned old_footer_opacity(const uint16_t *pixels) {
    unsigned histogram[32] = {0}, sum = 0, low = 0, high = 31;
    for (unsigned i = 146*256; i < 192*256; ++i) {
        const unsigned p = pixels[i];
        ++histogram[(3*(p&31)+6*((p>>5)&31)+((p>>10)&31))/10];
    }
    for (unsigned i = 0; i < 32; ++i) {
        sum += histogram[i];
        if (sum <= 46*256/10) low = i+1;
        if (sum > 46*256*9/10) { high = i; break; }
    }
    const unsigned spread = high-low;
    const unsigned opacity = 72+(spread > 8 ? (spread-8)*6 : 0);
    return opacity < 200 ? opacity : 200;
}

static uint16_t screen[256*192];

int main(void) {
    long bad = 0, n = 0;
    for (unsigned p = 0; p < 65536; ++p)
        for (unsigned o = 0; o < 256; ++o)
            for (unsigned c = 0; c < 16; ++c) {
                const uint16_t a = old_shadow_pixel((uint16_t)p, (uint8_t)o, c & 3, c >> 2);
                const uint16_t b = nav_shadow_pixel((uint16_t)p, (uint8_t)o, c & 3, c >> 2);
                ++n;
                if (a != b && bad++ < 5) printf("FAIL pixel %04x opacity %u cell %u: %04x, was %04x\n", p, o, c, b, a);
            }
    // nav_shadow_row: every pixel value at every opacity, dither row (y & 3),
    // dither column and row start (x0 & 3) exactly what nav_shadow_pixel gives.
    static uint16_t row[256];
    long rowPixels = 0;
    for (unsigned o = 0; o < 256; ++o)
        for (unsigned y = 0; y < 4; ++y)
            for (unsigned x0 = 0; x0 < 4; ++x0)
                for (unsigned base = 0; base < 65536; base += 256) {
                    for (unsigned i = 0; i < 256; ++i) row[i] = (uint16_t)(base + ((i + x0 * 7u + y * 13u) & 255u));
                    nav_shadow_row(row, 256, (uint8_t)o, x0, y + 4 * (base >> 14));
                    for (unsigned i = 0; i < 256; ++i) {
                        const uint16_t p = (uint16_t)(base + ((i + x0 * 7u + y * 13u) & 255u));
                        const uint16_t want = old_shadow_pixel(p, (uint8_t)o, x0 + i, y + 4 * (base >> 14));
                        ++rowPixels;
                        if (row[i] != want && bad++ < 10)
                            printf("FAIL row pixel %04x opacity %u x %u y %u: %04x, was %04x\n", p, o, x0 + i, y, row[i], want);
                    }
                }
    printf("navigation shade rows: %ld pixels compared\n", rowPixels);
    srand(20260925);
    long screens = 0;
    for (int k = 0; k < 2004; ++k) {
        for (unsigned i = 0; i < 256*192; ++i) {
            if (k == 0) screen[i] = 0;
            else if (k == 1) screen[i] = 0x7FFF;
            else if (k == 2) screen[i] = (i & 1) ? 0x7FFF : 0;
            else if (k == 3) screen[i] = (uint16_t)(i * 2654435761u >> 17);
            else screen[i] = (uint16_t)rand();
        }
        ++screens;
        const unsigned a = old_footer_opacity(screen), b = nav_footer_opacity(screen);
        if (a != b && bad++ < 10) printf("FAIL footer screen %d: %u, was %u\n", k, b, a);
    }
    printf("navigation shade: %ld pixels and %ld footers compared, %ld different\n", n, screens, bad);
    return bad ? 1 : 0;
}
'''

MUTANTS = [
    ('the quotient one high on larger products', 'unsigned shaded = (product * 0x8081u) >> 23;',
     'unsigned shaded = (product * 0x8100u) >> 23;'),
    ('the dither rounding at the threshold', 'if (product - shaded * 255u > threshold', 'if (product - shaded * 255u >= threshold'),
    ('the footer luma bucket off', '* 205u) >> 11];', '* 204u) >> 11];'),
    ("the row's dither column ignores where the row starts", 'const uint8_t *t = table[(x0 + i) & 3];',
     'const uint8_t *t = table[i & 3];'),
    ("the row's dither threshold transposed", 'const unsigned threshold = nav_shade_bayer[(y&3)*4+c]*16+8;',
     'const unsigned threshold = nav_shade_bayer[c*4+(y&3)]*16+8;'),
]


def fail(msg):
    print('FAIL navigation_shade_test: ' + msg)
    sys.exit(1)


def run(tmp, text, tag):
    d = tmp / tag
    d.mkdir()
    (d / 'navigationShade.h').write_text(text)
    (d / 't.c').write_text(HARNESS)
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang')
    r = subprocess.run([cc, '-std=c11', '-O2', '-I%s' % d, str(d / 't.c'), '-o', str(d / 't')], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(d / 't')], capture_output=True, text=True, timeout=600)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    src = HEADER.read_text()
    with tempfile.TemporaryDirectory(prefix='navshade.') as tmp:
        tmp = pathlib.Path(tmp)
        rc, out = run(tmp, src, 'real')
        if rc != 0:
            fail('the multiplication differs from the division:\n' + out)
        print(out.strip().splitlines()[-1])
        caught = 0
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from navigationShade.h; update the control' % name)
            rc, out = run(tmp, src.replace(old, new), 'm%d' % caught)
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:120]))
            caught += 1
    print('PASS navigation_shade_test: the shade and the footer measure are exactly the division versions; '
          '%d of %d negative controls caught' % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
