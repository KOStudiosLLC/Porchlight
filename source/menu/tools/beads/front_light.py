#!/usr/bin/env python3
"""front_light.py -> front_light.json and the same table for include/navBeadFront.h (printed): the light on one bead and on one peg of the box's
front, seen from straight above, for the three bead sizes the front may use, the one of the sheet inside and the two of the card's label. A bead is N/D texels wide and M/E high; the light repeats after N x M
texels. Each texel: bead (128: the colour itself), shine (0-255 of white), peg (128: the board itself), white (0-255 on the board)."""
import json; from pathlib import Path; import numpy as np
SIZES = [(7, 2, 4, 1), (13, 4, 11, 3), (3, 1, 10, 3), (14, 3, 5, 1), (13, 4, 8, 3), (3, 1, 5, 2)]; FINE = 32
HOLE, FLOOR, GAP, LIT, SHADE, SPEC, PEG = .17, .44, .36, .55, .40, .60, .16
def light(n, d, m, e):
    x = (np.arange(n * FINE) + .5) / FINE * d / n; y = (np.arange(m * FINE) + .5) / FINE * e / m; a, b = np.meshgrid(x % 1 - .5, y % 1 - .5); r = np.hypot(a, b)
    slope = -(a * .62 + b * .78) / np.maximum(r, 1e-6); k = np.clip((r - HOLE) / (.5 - HOLE), 0, 1); face = np.where(k > .5, 1, -1) * (1 - np.sin(k * np.pi))      # the ring is highest at its middle
    bead = 1 + np.where(slope * face > 0, LIT, SHADE) * slope * face; bead = np.where(r < HOLE, FLOOR, np.where(r < .52, bead, GAP)); shine = np.where(r < .52, SPEC * np.exp(-((a + .21) ** 2 + (b + .25) ** 2) / .009), 0)
    top = r < .20; low = (np.hypot(a - .14, b - .14) < .22) & ~top; peg = np.where(top, 1 - PEG, np.where(low, 1 - PEG * .6, 1)); white = np.where(top, PEG, 0)
    mean = lambda v: v.reshape(m, FINE, n, FINE).mean((1, 3)).ravel(); return [[int(round(v)) for v in mean(q) * f] for q, f in ((bead, 128), (shine, 255), (peg, 128), (white, 255))]
if __name__ == '__main__':
    table = [{'size': s, 'light': [list(t) for t in zip(*light(*s))]} for s in SIZES]; Path(__file__).with_suffix('.json').write_text(json.dumps(table, separators=(',', ':')) + '\n')
    for t in table: print('\t// %d/%d x %d/%d\n\t' % t['size'] + ' '.join('{%d, %d, %d, %d},' % tuple(q) for q in t['light']))
