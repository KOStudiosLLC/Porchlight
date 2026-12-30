#!/usr/bin/env python3
"""Draws the floating bubbles of the Homebrew Launcher skin (romsel_dsimenutheme/gfx/bubbles.png) from circles: a ring, lit from the upper left. Needs Pillow."""
from pathlib import Path
from PIL import Image
COLOURS = [(255, 0, 255), (52, 120, 214), (96, 164, 232), (120, 196, 250), (150, 216, 246), (236, 246, 250)]     # 0 is see-through
im = Image.new('P', (32, 64), 0); im.putpalette([v for c in COLOURS for v in c] + [0] * (768 - 18))
for cx, cy, r in ((9.5, 6.5, 2.4), (23.5, 7.5, 3.6), (6.5, 21.5, 4.7), (23.5, 23.5, 7.2), (15.5, 47.5, 15.4)):
    edge = 1.0 if r < 12 else 1.7
    for y in range(64):
        for x in range(32):
            dx, dy = x - cx, y - cy; d = (dx * dx + dy * dy) ** .5; light = -(dx + dy) / (1.4142 * r)        # 1 towards the upper left, -1 away
            if d > r + .3: continue
            if d > r - edge: im.putpixel((x, y), 5 if light > .85 else 4 if light > .25 else 3 if light > -.3 else 2 if light > -.75 else 1)
            elif r > 4 and .52 < d / r < .74 and light > .46: im.putpixel((x, y), 5)                          # the window's shine
            elif r > 12 and .74 < d / r < .84 and light < -.55 and (x + y) % 2: im.putpixel((x, y), 2)        # and its answer below
im.save(Path(__file__).resolve().parents[2] / 'romsel_dsimenutheme/gfx/bubbles.png', bits=4)
