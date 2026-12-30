#!/usr/bin/env python3
"""The footer's ink clears the contrast floor on every theme this tree ships.

    python3 tools/host-tests/footer_contrast_test.py [theme-folder ...]

The footer's words are the system font now: one ink level, so every pixel of a word
is exactly the ink, and the contrast a word has is the ink against the bar under it -
no anti-aliased edge to soften it, none to rescue it either. navFooterBar.h keeps the
theme's own bar without the old scroll bar's dots, or lays a flat plate where the words
would not be readable on it; navFooterInk.h picks the ink from what is there then. This
test compiles both - the shipped rules, not copies - and runs them on every DSi skin in the
tree, on each of the three bottom backgrounds the footer can sit on (bottom,
bottom_bubble, bottom_moving):

  the baked-in skin   romsel_dsimenutheme/nitrofiles/themes/dsi/white (.grf)
  the eight examples  romsel_dsimenutheme/resources/dsimenu_theme_examples/dsi/*
                      (dark, white, blue, green, pink, purple, red, yellow; .bmp)

and checks that the ink is at least NAV_FOOTER_CONTRAST_FLOOR (60 of 255, Rec.601
luma) from EVERY dot of the bar the footer can use - not only from the bar's mean - and
that no dot of the old scroll bar is left.
Theme folders given on the command line (a skin off a card) are checked the same
way and reported; .png, .bmp and .grf backgrounds are read.

Negative controls: a skin whose own ink is its bar's colour must be rescued by the
rule (and fails the floor when the rule is taken out), and a bar split between dark
and light, which no single ink can serve, must fail the per-column check.

Standard library and a C compiler only; needs no ../ds and no .git.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GFX = ROOT / 'romsel_dsimenutheme/arm9/source/graphics'
THEMES = ROOT / 'romsel_dsimenutheme'
BAR_X0, BAR_X1, BAR_ROW = 19, 237, 173          # navFooterBar.h's columns and the row above the first it changes
BACKGROUNDS = ('bottom', 'bottom_bubble', 'bottom_moving')

HARNESS = r'''
#include <stdio.h>
#include <string.h>
#include "navFooterBar.h"
/* stdin: "<mode> <themeInk> <19 * 256 colours, rows 173..191>" per bar; mode 1 = the ink rule taken out (the theme's ink as it
   stands), 2 = the bar as it is, dots and all, and no plate, 3 = another picture of the same theme (the ink at rest is held). stdout: "<ink> <floor> <meanDiff> <minDiff> <minX> <minY> <dots before> <dots after> <plate>". */
int main(void) {
	int mode;
	unsigned themeInk, v;
	static uint16_t px[256 * 192], was[256 * 192];
	while (scanf("%d %x", &mode, &themeInk) == 2) {
		for (int i = 173 * 256; i < 192 * 256; ++i) { if (scanf("%x", &v) != 1) return 2; px[i] = (uint16_t)v; }
		memcpy(was, px, sizeof px);
		const int before = nav_bar_dotted(px);
		static uint16_t rest;
		uint16_t own = rest, mean = nav_footer_bar(px, (uint16_t)themeInk, mode == 3, &own);
		if (mode != 3) rest = own;
		if (mode == 2) memcpy(px, was, sizeof px);
		const uint16_t ink = mode == 1 ? (uint16_t)themeInk : own;
		int meanDiff = nav_ink_luma601(ink) - nav_ink_luma601(mean), minDiff = 1 << 20, mx = -1, my = -1, plate = 1;
		if (meanDiff < 0) meanDiff = -meanDiff;
		for (int y = 174; y < 191; ++y) for (int x = 19; x < 237; ++x) {
			int d = nav_ink_luma601(ink) - nav_ink_luma601(px[y * 256 + x]);
			if (d < 0) d = -d;
			if (d < minDiff) { minDiff = d; mx = x; my = y; }
		}
		for (int y = 174; y < 192; ++y) for (int x = 19; x < 237; ++x) plate &= px[y * 256 + x] == was[173 * 256 + x];
		/* outside the words' columns nothing may change */
		for (int y = 173; y < 192; ++y) for (int x = 0; x < 256; ++x) if ((x < 19 || x >= 237 || y == 173) && px[y * 256 + x] != was[y * 256 + x]) return 3;
		printf("%04X %d %d %d %d %d %d %d %d\n", ink, NAV_FOOTER_CONTRAST_FLOOR, meanDiff, minDiff, mx, my, before, nav_bar_dotted(px), plate);
		fflush(stdout);
	}
	return 0;
}
'''


# ------------------------------------------------------------ image readers
def lz77(body, size):
    out = bytearray()
    i = 0
    while len(out) < size:
        flags = body[i]
        i += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if flags & (0x80 >> bit):
                b0, b1 = body[i], body[i + 1]
                i += 2
                disp = (((b0 & 15) << 8) | b1) + 1
                for _ in range((b0 >> 4) + 3):
                    out.append(out[-disp])
            else:
                out.append(body[i])
                i += 1
    return bytes(out)


def grf_row(path, rows):
    """A 16-bit direct-colour GRF (grit -gb -gB16), the rows as RGB555."""
    raw = path.read_bytes()
    if raw[:4] != b'RIFF' or raw[8:12] != b'GRF ':
        raise ValueError(f'{path}: not a GRF')
    chunks, off, end = {}, 12, 8 + struct.unpack_from('<I', raw, 4)[0]
    while off + 8 <= end:
        size = struct.unpack_from('<I', raw, off + 4)[0]
        chunks[raw[off:off + 4]] = raw[off + 8:off + 8 + size]
        off += 8 + size + (size & 1)
    w, h = struct.unpack_from('<II', chunks[b'HDR '], 8)
    gfx = chunks[b'GFX ']
    head = struct.unpack_from('<I', gfx, 0)[0]
    kind, size = head & 0xFF, head >> 8
    data = gfx[4:4 + size] if kind == 0 else lz77(gfx[4:], size)
    if size != w * h * 2:
        raise ValueError(f'{path}: not 16-bit direct colour')
    return [[c & 0x7FFF for c in struct.unpack_from('<%dH' % w, data, 2 * row * w)] for row in rows]


def bmp_row(path, rows):
    """A 16-bit BMP (BI_BITFIELDS or 5-5-5), the rows as RGB555, top row 0."""
    raw = path.read_bytes()
    data_off = struct.unpack_from('<I', raw, 10)[0]
    w, h = struct.unpack_from('<ii', raw, 18)
    bpp, comp = struct.unpack_from('<HI', raw, 28)
    if bpp != 16:
        raise ValueError(f'{path}: {bpp} bits per pixel')
    masks = struct.unpack_from('<III', raw, 54) if comp == 3 else (0x7C00, 0x03E0, 0x001F)
    stride = (w * 2 + 3) & ~3
    every = []
    for row in rows:
        y = h - 1 - row if h > 0 else row
        out = []
        for x in range(w):
            v = struct.unpack_from('<H', raw, data_off + y * stride + 2 * x)[0]
            chans = []
            for m in masks:
                shift = (m & -m).bit_length() - 1
                bits = bin(m).count('1')
                c = (v & m) >> shift
                chans.append(c >> (bits - 5) if bits >= 5 else c << (5 - bits))
            r, g, b = chans
            out.append(r | (g << 5) | (b << 10))
        every.append(out)
    return every


def png_row(path, rows):
    """A PNG (8-bit grey, RGB, RGBA or palette, or a palette of fewer bits; not interlaced), the rows as grit's RGB555."""
    raw = path.read_bytes()
    if raw[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError(f'{path}: not a PNG')
    off, idat, plte = 8, b'', None
    while off < len(raw):
        size = struct.unpack_from('>I', raw, off)[0]
        tag = raw[off + 4:off + 8]
        body = raw[off + 8:off + 8 + size]
        if tag == b'IHDR':
            w, h, depth, ctype, _, _, inter = struct.unpack('>IIBBBBB', body)
        elif tag == b'PLTE':
            plte = body
        elif tag == b'IDAT':
            idat += body
        off += 12 + size
    if (depth != 8 and not (ctype == 3 and depth < 8)) or inter:
        raise ValueError(f'{path}: depth {depth} interlace {inter} not read')
    chans = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    data = zlib.decompress(idat)
    stride = (w * chans * depth + 7) // 8
    prev, every = bytearray(stride), []
    for y in range(max(rows) + 1):
        f = data[y * (stride + 1)]
        line = bytearray(data[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - chans] if i >= chans else 0
            b, c = prev[i], prev[i - chans] if i >= chans else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        if y not in rows:
            continue
        dots = prev
        if depth < 8:                                                 # a small palette: several dots a byte, the first highest
            dots = [prev[x * depth // 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1) for x in range(w)]
        out = []
        for x in range(w):
            px = dots[x * chans:(x + 1) * chans]
            if ctype == 3:
                r, g, b = plte[3 * px[0]:3 * px[0] + 3]
            elif ctype in (0, 4):
                r = g = b = px[0]
            else:
                r, g, b = px[0], px[1], px[2]
            out.append((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10))
        every.append(out)
    return every


def background_row(folder, name):
    for sub, ext, reader in (('background', '.grf', grf_row), ('background', '.png', png_row),
                             ('background', '.bmp', bmp_row), ('background_grit', '.bmp', bmp_row)):
        path = folder / sub / (name + ext)
        if path.exists():
            return path, reader(path, range(BAR_ROW, 192))
    return None, None


def theme_ink(folder):
    """FontPaletteTitlebox4, defaulting to FontPalette4, defaulting to 0xA108 (ThemeConfig.cpp)."""
    ini = folder / 'theme.ini'
    keys = {}
    if ini.exists():
        for line in ini.read_text(encoding='utf-8', errors='replace').splitlines():
            m = re.match(r'\s*(\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)', line)
            if m:
                keys.setdefault(m.group(1), int(m.group(2), 0))
    return keys.get('FontPaletteTitlebox4', keys.get('FontPalette4', 0xA108)) & 0xFFFF


def shipped():
    out = [('dsi/white (baked in)', THEMES / 'nitrofiles/themes/dsi/white')]
    examples = THEMES / 'resources/dsimenu_theme_examples/dsi'
    for d in sorted(examples.iterdir()):
        if d.is_dir() and (d / 'theme.ini').exists() and (d / 'background_grit').is_dir():
            out.append((f'example {d.name}', d))
    return out


def main(argv):
    extra = [(f'card {Path(p).name}', Path(p)) for p in argv[1:]]
    with tempfile.TemporaryDirectory(prefix='footer-contrast-') as tmp:
        tmp = Path(tmp)
        (tmp / 'h.c').write_text(HARNESS)
        binary = tmp / 'ink'
        built = subprocess.run(['cc', '-std=c99', '-O1', '-Wall', '-Werror', '-I', str(GFX),
                                str(tmp / 'h.c'), '-o', str(binary)], capture_output=True, text=True)
        if built.returncode:
            print(built.stdout + built.stderr + 'FAIL navFooterBar.h did not compile')
            return 1
        proc = subprocess.Popen([str(binary)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

        def ask(mode, ink, rows):
            proc.stdin.write(f'{mode} {ink:04X} ' + ' '.join(f'{c:04X}' for r in rows for c in r) + '\n')
            proc.stdin.flush()
            got = proc.stdout.readline().split()
            return (int(got[0], 16), *map(int, got[1:]))

        failures, checked, reported = [], 0, 0
        themes = shipped()
        if len(themes) < 9:
            failures.append(f'only {len(themes)} shipped DSi skins found in the tree')
        for label, folder in themes + extra:
            ink0 = theme_ink(folder)
            for name in BACKGROUNDS:
                try:
                    path, row = background_row(folder, name)
                except ValueError as e:
                    failures.append(f'{label} {name}: {e}')
                    continue
                if row is None:
                    continue
                ink, floor, mean_diff, min_diff, mx, my, before, after, plate = ask(0 if name == BACKGROUNDS[0] else 3, ink0, row)
                kept = 'its own ink' if ink == ink0 else f'rescued from {ink0:04X}'
                own = 'flat' if plate else 'own bar, dots out' if before else 'own bar'
                line = (f'{label:24s} {name:14s} {own:17s} ink {ink:04X} ({kept}): {min_diff} from the bar at its '
                        f'closest dot ({mx}, {my}), {mean_diff} from its mean')
                print(('     ' if (label, folder) in themes else 'CARD ') + line)
                if (label, folder) in themes:
                    checked += 1
                    rest = ink if name == BACKGROUNDS[0] else rest
                    if ink != rest:
                        failures.append(f'{label} {name}: ink {ink:04X}, but {rest:04X} at rest')
                    if min_diff < floor:
                        failures.append(f'{label} {name}: ink {ink:04X} is {min_diff} from the bar at '
                                        f'({mx}, {my}), under the floor of {floor}')
                    if after:
                        failures.append(f'{label} {name}: the old scroll bar still shows')
                else:
                    reported += 1
        if checked < 20:
            failures.append(f'only {checked} bars checked; the tree ships 9 skins with 2-3 bottom backgrounds each')

        # Negative controls.
        full = lambda c: [[c] * 256 for _ in range(19)]
        def dotted(c, dot):
            rows = full(c)
            for y in (8, 9):
                for k in range(40):
                    rows[y][30 + 5 * k] = rows[y][31 + 5 * k] = dot
            return rows
        flat = full(0x5EF7)                                        # a mid-light bar
        floor, rescued = ask(0, 0x5EF7, flat)[1:4:2]
        bare = ask(1, 0x5EF7, flat)[3]
        split = [([0x0421] * 128 + [0x7FFF] * 128) for _ in range(19)]   # half near-black, half white
        light, dark = ask(0, 0x2108, dotted(0x7FFF, 0x2108)), ask(0, 0x7FFF, dotted(0x0421, 0x7FFF))
        left = ask(2, 0x2108, dotted(0x7FFF, 0x2108))
        shaded = [[0x739C] * 256] + [[0x2108] * 256 if y % 2 else [0x6318] * 256 for y in range(18)]   # stripes no one ink serves
        plate = ask(0, 0x2108, shaded)
        controls = [
            ('an ink the colour of its bar is rescued by the rule', rescued >= floor),
            ('... and fails the floor with the rule taken out', bare < floor),
            ('a bar split dark and light fails the per-dot check', ask(0, 0x7FFF, split)[3] < floor),
            ('dots darker than the bar go, and so do lighter ones', light[6:8] == (1, 0) and dark[6:8] == (1, 0)),
            ('... and are seen, and too close, when they are left', left[7] == 1 and left[3] < floor),
            ('a bar the words can not be read on gets the plate', plate[8] == 1 and plate[3] >= floor),
        ]
        proc.stdin.close()
        proc.wait()
        missed = 0
        for name, ok in controls:
            print(f'control {name:58s} {"caught" if ok else "MISSED"}')
            missed += not ok
        for f in failures:
            print('FAIL ' + f)
        if failures or missed:
            print(f'FAIL {len(failures)} failure(s), {missed} control(s) missed')
            return 1
        print(f'PASS footer contrast: {checked} bars on {len(themes)} shipped skins keep the footer ink at least '
              f'{floor} from every dot of the bar' + (f'; {reported} card bar(s) reported' if extra else '') +
              f'; {len(controls)} controls hold')
        return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
