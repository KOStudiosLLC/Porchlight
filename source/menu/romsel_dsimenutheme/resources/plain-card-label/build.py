#!/usr/bin/env python3
"""The card of a game whose label is not known: a plain label with a question mark laid in beads. Drawn here from nothing: no scan, no maker's mark, no font.
build.py [PREVIEW.png | --print] -> nitrofiles/graphics/fallback-card-label.bin (128 x 128, RGB555). Needs Pillow and numpy."""
import struct, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
S = 8; U = lambda x: round(x * S)                                # drawn eight times as large
X0, X1, Y0, Y1, TOP = 12, 116, 7, 112, 25                        # the label; where its picture begins, as on a real one
MARK = '''..#####..
.#######.
###...###
##.....##
......###
.....###.
....###..
...###...
...##....
...##....
.........
...##....
...##....'''.split('\n')
def plastic():
    """one grey, a thin groove round the label, the grip's step below it"""
    im = Image.new('RGB', (128 * S, 128 * S), (69, 74, 73)); d = ImageDraw.Draw(im); dark, lit = (38, 45, 46), (82, 87, 86)
    d.rectangle((0, 0, 128 * S, U(1) - 1), fill=(50, 56, 56)); d.rectangle((0, 0, U(1) - 1, 128 * S), fill=(46, 50, 50)); d.rectangle((U(127), 0, 128 * S, 128 * S), fill=(34, 39, 40))
    d.rounded_rectangle((U(10), U(4.8), U(117.4), U(114)), U(3), fill=dark)
    step = [(U(x), U(y)) for x, y in ((0, 113.5), (2.6, 113.5), (4, 115), (4, 119), (7.4, 123.4), (10, 124.6), (119, 124.6), (122, 122.4), (122, 118.6), (123.4, 117), (128, 117))]
    d.line([(x, y + U(.9)) for x, y in step], fill=lit, width=U(.8)); d.line(step, fill=dark, width=U(1)); return im
def bead(d, x, y, r, c):
    dark = tuple(int(q * .72) for q in c); light = tuple(int(q + (255 - q) * .45) for q in c)
    d.ellipse((U(x - r), U(y - r), U(x + r), U(y + r)), fill=dark); d.ellipse((U(x - r + .25), U(y - r + .1), U(x + r - .45), U(y + r - .7)), fill=c)
    d.ellipse((U(x - r * .62), U(y - r * .7), U(x), U(y - r * .1)), fill=light); d.ellipse((U(x - r * .3), U(y - r * .3), U(x + r * .3), U(y + r * .3)), fill=dark)
def card():
    im = plastic(); face = Image.new('RGB', im.size, (247, 246, 243)); d = ImageDraw.Draw(face); cell = 5.2
    for x0, x1, y in ((21, 73, 13), (21, 53, 18)): d.rounded_rectangle((U(x0), U(y - 1.3), U(x1), U(y + 1.3)), U(1.3), fill=(205, 203, 210))      # where a title would stand
    cols, rows = int((X1 - X0) / cell) + 1, int((Y1 - TOP) / cell) + 1; mx, my = (cols - 9) // 2, (rows - 13) // 2
    d.rectangle((0, U(TOP), 128 * S, 128 * S), fill=(120, 108, 158))
    for j in range(rows):
        for i in range(cols):
            on = 0 <= j - my < 13 and 0 <= i - mx < 9 and MARK[j - my][i - mx] == '#'; t = j / (rows - 1)
            bead(d, X0 + (i + .5) * (X1 - X0) / cols, TOP + (j + .5) * (Y1 - TOP) / rows, 2.5, (252, 250, 244) if on else (int(172 - 26 * t), int(160 - 30 * t), int(214 - 24 * t)))
    m = Image.new('L', im.size, 0); e = ImageDraw.Draw(m); e.rounded_rectangle((U(X0), U(Y0), U(X1), U(Y1)), U(3), fill=255); e.polygon([(U(X0), U(Y1 - 8.5)), (U(X0 + 8.5), U(Y1)), (U(X0), U(Y1))], fill=0)
    im.paste(face, (0, 0), m); return im.resize((128, 128), Image.LANCZOS)
if __name__ == '__main__':
    im = card(); out = Path(__file__).resolve().parents[2] / 'nitrofiles/graphics/fallback-card-label.bin'
    dots = struct.pack('<16384H', *[0x8000 | (r >> 3) | (g >> 3) << 5 | (b >> 3) << 10 for r, g, b in np.asarray(im).reshape(-1, 3).tolist()])
    if sys.argv[1:] == ['--print']: sys.stdout.buffer.write(dots); sys.exit()
    out.write_bytes(dots)
    if len(sys.argv) > 1: im.resize((512, 512), Image.NEAREST).save(sys.argv[1])
