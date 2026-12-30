#!/usr/bin/env python3
"""The control bars in the system font: they still fit, and they still hang on row 181.

    python3 tools/host-tests/system_text_layout_test.py [extra.nftr ...]

Compiles system_text_layout_test.cpp with the menu's REAL FontGraphic.cpp (under ASan
and UBSan) and with the EXACT production code for each bar, cut out of the tree:

  footer       moved: footer B draws the bar from navFooterStrip.h, and
               footer_strip_test.py holds it to these same rules
  measuring    fontHandler.cpp: calcSmallFontInk ... compactFontMarkGap
  hint strips  gameOverview.cpp: the Details hint strip (Turn / Zoom / Auto /
               Inspect, and the Game Card's three) and the open case's two
               centred strips (Choose; Turn Zoom Auto)
  page strip   ThemeTextures.cpp: pagerInkBand / pagerInkBox / pagerMeasure /
               pagerMeasureBand, with pagerLayout.h's pagerOwnedPlan

and draws what each queues through the real FontGraphic::print, in the weight the
real FontGraphic::controlWeight() gives the face: the tree's small font must get
the regular weight, and a copy of it with every stroke doubled - a font whose
lettering is bold, as Persona 5's is - the bold, and the page strip is laid out
again in it; the case's strips, the compact face's, must stay the regular in
both. Every word is the system font's own glyphs, pixel for pixel, on the row-185
baseline - capitals on rows 177..185, centred on the bar axis 181 - at one ink
level; every mark's centre row is 181; mark to word is one system-font space ink
to ink; group gaps at least NAV_GROUP_GAP_MIN; "Prev" and "Next" stay within the
3 px that keeps both words; every page label up to "Page 250 / 250" fits. Then
three negative controls - a baseline a row low, control text in the theme font,
words that would vanish - each must be caught. (The bottom bar's footer is
footer B's since lane/footer-b: footer_strip_test.py holds it to these rules.)

Needs no ../ds and no .git: the fonts and translations come from the tree.
Extra .nftr paths (a theme's small font) are laid out too, in whichever weight
they choose.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import json
import re
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
GFX = SRC / 'graphics'
HERE = Path(__file__).resolve().parent


def between(text, start, end, what):
    a = text.find(start)
    if a < 0:
        raise SystemExit(f'FAIL cannot find the start of {what} ({start!r}); the source moved')
    b = text.find(end, a + len(start))
    if b < 0:
        raise SystemExit(f'FAIL cannot find the end of {what} ({end!r}); the source moved')
    return text[a:b]


def function(text, signature, what):
    """From `signature` to the brace that closes the function body after it. A
    declaration of the same function (signature then ';') is skipped."""
    a = text.find(signature)
    while a >= 0:
        brace, semi = text.find('{', a), text.find(';', a)
        if brace >= 0 and (semi < 0 or brace < semi):
            break
        a = text.find(signature, a + 1)
    if a < 0:
        raise SystemExit(f'FAIL cannot find {what} ({signature!r}); the source moved')
    i = text.index('{', a)
    depth = 0
    in_line_comment = in_block_comment = in_string = in_char = False
    while i < len(text):
        c, n = text[i], text[i + 1] if i + 1 < len(text) else ''
        if in_line_comment:
            in_line_comment = c != '\n'
        elif in_block_comment:
            if c == '*' and n == '/':
                in_block_comment = False
                i += 1
        elif in_string:
            if c == '\\':
                i += 1
            elif c == '"':
                in_string = False
        elif in_char:
            if c == '\\':
                i += 1
            elif c == "'":
                in_char = False
        elif c == '/' and n == '/':
            in_line_comment = True
        elif c == '/' and n == '*':
            in_block_comment = True
        elif c == '"':
            in_string = True
        elif c == "'":
            in_char = True
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                return text[a:i + 1]
        i += 1
    raise SystemExit(f'FAIL {what} never closes')


def slices():
    handler = (GFX / 'fontHandler.cpp').read_text(encoding='utf-8')
    library = (SRC / 'navLibrary.cpp').read_text(encoding='utf-8')
    overview = (SRC / 'gameOverview.cpp').read_text(encoding='utf-8')
    textures = (GFX / 'ThemeTextures.cpp').read_text(encoding='utf-8')
    out = ['// Cut out of the tree by system_text_layout_test.py - the production code, verbatim.\n']
    out.append('// ---- fontHandler.cpp\n')
    out.append(between(handler, '// Ink widths and cap-height centres', 'int calcSmallFontHeight(std::string_view',
                       'the control-bar measuring wrappers'))
    # The footer is footer B's now (graphics/navFooter.h): footer_strip_test.py.
    out.append('\n// ---- gameOverview.cpp, the Details hint strip\n')
    hint = between(overview, 'const char *icons[] = {"\\uE07E"', 'updateText(true, false);', 'the hint strip')
    out.append('static void hintStrip(bool cartridge, bool caseHere, bool drawnBox, int sides) {\n' + hint + '\n}\n')
    out.append('\n// ---- gameOverview.cpp, the open case\'s strips\n')
    start = overview.find('if(interiorView==1) {\n                if(gameCaseItemSelectable(0)&&gameCaseItemSelectable(1))')
    if start < 0:
        raise SystemExit('FAIL cannot find the open case strips in gameOverview.cpp; the source moved')
    end = overview.index('updateText(true,false);', start)
    out.append('static void interiorStrip(int interiorView) {\n' + overview[start:end] + '\n}\n')
    out.append('\n// ---- ThemeTextures.cpp, the page strip\'s measuring\n')
    out.append('#define SCREEN_WIDTH 256\ntypedef PagerInkBox PagerInk;\n')
    for sig in ('PagerBand pagerInkBand(int rows, int wide)', 'PagerInk pagerInkBox(int rows, int wide)',
                'PagerInk pagerMeasure(FontGraphic *font', 'PagerInk pagerMeasureBand(FontGraphic *font'):
        out.append(function(textures, sig, sig) + '\n')
    return ''.join(out)


SHIM_NDS = '''#pragma once
#include <stdint.h>
#include <stdio.h>
typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef int16_t s16;
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64;
typedef volatile u8 vu8; typedef volatile u16 vu16; typedef volatile u32 vu32;
typedef unsigned int uint;
#define ITCM_CODE
#ifndef BIT
#define BIT(n) (1u << (n))
#endif
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32,
       KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048 };
'''
SHIM_LOG = '#pragma once\n#define logPrint(...) ((void)0)\n'
SHIM_TONC = '''#pragma once
#include <string.h>
static inline void tonccpy(void *d, const void *s, unsigned n) { memcpy(d, s, n); }
static inline void toncset16(void *d, unsigned short v, unsigned n) {
	unsigned short *p = (unsigned short *)d; for (unsigned i = 0; i < n; ++i) p[i] = v; }
'''


def nftr_chars(path):
    """Every character an .nftr font maps, read the way FontGraphic's constructor reads it."""
    import struct
    data = Path(path).read_bytes()
    chars = set()
    loc = struct.unpack_from('<I', data, 0x28)[0]
    while loc and loc < len(data):
        first, last = struct.unpack_from('<HH', data, loc)
        kind, loc_next = struct.unpack_from('<II', data, loc + 4)
        p = loc + 12
        if kind == 0:
            chars.update(range(first, last + 1))
        elif kind == 1:
            for i in range(first, last + 1):
                if struct.unpack_from('<H', data, p + 2 * (i - first))[0] != 0xFFFF:
                    chars.add(i)
        elif kind == 2:
            count = struct.unpack_from('<H', data, p)[0]
            for k in range(count):
                chars.add(struct.unpack_from('<H', data, p + 2 + 4 * k)[0])
        loc = loc_next
    return chars


def emboldened(src, dst):
    """A copy of an .nftr font with every stroke one pixel wider to the right -
    each pixel the stronger of itself and its left neighbour - read the way
    FontGraphic's constructor reads the glyph tiles. A font whose lettering is
    bold, made from the tree's own font, so the test needs no theme's."""
    import struct
    data = bytearray(Path(src).read_bytes())
    pos = 0x14 + data[0x14]
    chunk = struct.unpack_from('<I', data, pos)[0]
    width, height = data[pos + 4], data[pos + 5]
    size = struct.unpack_from('<H', data, pos + 6)[0]
    start = pos + 12
    for t in range((chunk - 0x10) // size):
        base = start + t * size

        def level(x, y):
            n = y * width + x
            return (data[base + (n >> 2)] >> ((3 - (n & 3)) * 2)) & 3
        levels = [[level(x, y) for x in range(width)] for y in range(height)]
        for y in range(height):
            for x in range(width):
                v = max(levels[y][x], levels[y][x - 1] if x else 0)
                n = y * width + x
                shift = (3 - (n & 3)) * 2
                data[base + (n >> 2)] = (data[base + (n >> 2)] & ~(3 << shift) & 0xFF) | (v << shift)
    Path(dst).write_bytes(bytes(data))


def system_chars():
    sys.dont_write_bytecode = True    # no __pycache__ beside glyphs.txt
    sys.path.insert(0, str(ROOT / 'tools/system-font'))
    import sysfont
    _, glyphs = sysfont.build()
    return set(glyphs)


def back_labels(font):
    """(kind, label) for every translation of Back: kind says which font carries it."""
    carried, system = nftr_chars(font), system_chars()
    out = set()
    for ini in sorted((ROOT / 'romsel_dsimenutheme/nitrofiles/languages').glob('*/language.ini')):
        for line in ini.read_text(encoding='utf-8', errors='replace').splitlines():
            key, sep, value = line.partition('=')
            value = value.strip()
            if sep and key.strip() == 'BACK' and value:
                codes = {ord(c) for c in value}
                kind = 'system' if codes <= system else 'theme' if codes <= carried else 'none'
                out.add((kind, value))
    return sorted(out)


def main(argv):
    extra = [str(Path(p).resolve()) for p in argv[1:]]
    with tempfile.TemporaryDirectory(prefix='system-text-') as tmp:
        tmp = Path(tmp)
        (tmp / 'shim/common').mkdir(parents=True)
        (tmp / 'shim/nds.h').write_text(SHIM_NDS)
        (tmp / 'shim/common/logging.h').write_text(SHIM_LOG)
        (tmp / 'shim/common/tonccpy.h').write_text(SHIM_TONC)
        # Footer B's real strip/translated carry states are covered by
        # footer_strip_test; this fixture retains the system-text surfaces.
        (tmp / 'sliced.inc').write_text(slices(), encoding='utf-8')
        binary = tmp / 'layout'
        san = ['-fsanitize=address,undefined', '-fno-sanitize-recover=undefined', '-fno-omit-frame-pointer']
        cmd = ['clang++', '-std=gnu++17', '-O1', '-g', *san, '-Wall', '-Wno-unused-function',
               '-Wno-unused-parameter', '-Wno-unused-variable', '-Wno-unused-but-set-variable',
               '-I', str(tmp), '-I', str(tmp / 'shim'), '-I', str(GFX), '-I', str(SRC),
               str(HERE / 'system_text_layout_test.cpp'), str(GFX / 'FontGraphic.cpp'), '-o', str(binary)]
        built = subprocess.run(cmd, capture_output=True, text=True)
        if built.returncode:
            print(built.stdout + built.stderr)
            print('FAIL the layout harness did not compile')
            return 1
        env = dict(os.environ, ASAN_OPTIONS='detect_leaks=0')
        small = ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/font/small.nftr'
        bold = tmp / 'small-emboldened.nftr'
        emboldened(small, bold)
        default = ROOT / '7zfile/_nds/TWiLightMenu/extras/fonts/Default/small.nftr'
        default_bold = tmp / 'default-emboldened.nftr'
        emboldened(default, default_bold)
        fonts = [(small, 'regular'), (bold, 'bold'), (default, 'any'), (default_bold, 'any'), *[(p, 'any') for p in extra]]
        passes = []
        for n, (font, weight) in enumerate(fonts):
            backs = back_labels(font)
            if len(backs) < 20:
                print(f'FAIL only {len(backs)} translations of Back found under nitrofiles/languages')
                return 1
            labels = tmp / f'backs{n}.txt'
            labels.write_text(''.join(f'{k}\t{v}\n' for k, v in backs), encoding='utf-8')
            run = subprocess.run([str(binary), str(ROOT), str(labels), str(font), weight],
                                 capture_output=True, text=True, env=env)
            out = run.stdout + run.stderr
            print(out.rstrip())
            if run.returncode or '\nPASS' not in '\n' + out:
                if 'FAIL' not in out:
                    print('FAIL the layout harness exited %d on %s' % (run.returncode, font))
                return 1
            passes.append(font)
        print(f'PASS system text layout on {len(passes)} font(s), both weights')
        return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
