#!/usr/bin/env python3
"""The page is found by the printer's corner marks: double ones, with the page's colour running into them, with a centre cross, with boxes and lines on the page; and where there are none, nothing is made up."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import sys; from pathlib import Path
from PIL import Image, ImageDraw
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'manual-assets'))
from printer_marks import sheets, DPI
W, H, BLEED, LONG = 2480, 1240, 35, 107          # 210 x 105 mm; the bleed; a mark's length

def sheet(x, y, full=True, marks=True, cross=True, missing=()):
    im = Image.new('L', (3300, 2550), 255); d = ImageDraw.Draw(im); r, b = x + W, y + H
    if full: d.rectangle((x - BLEED, y - BLEED, r + BLEED, b + BLEED), fill=120)
    d.rectangle((x + 300, y + 200, x + 900, y + 700), outline=0, width=3); d.line((x + 1500, y + 60, x + 1500, y + 200), fill=0, width=2); d.text((x + 200, y + 100), 'Page', fill=0)
    if marks:
        for i, (cx, cy, sx, sy) in enumerate(((x, y, -1, -1), (r, y, 1, -1), (x, b, -1, 1), (r, b, 1, 1))):
            if i in missing: continue
            for near, far in ((0, BLEED), (BLEED, 0)):
                d.line((cx + sx * near, cy + sy * (far + 1), cx + sx * near, cy + sy * (BLEED + LONG)), fill=0); d.line((cx + sx * (far + 1), cy + sy * near, cx + sx * (BLEED + LONG), cy + sy * near), fill=0)
        if cross:
            m = x + W // 2
            for yy in (y - BLEED - 60, b + BLEED + 60): d.line((m, yy - 50, m, yy + 50), fill=0); d.line((m - 150, yy, m + 150, yy), fill=0)
    return im

at = [(300, 500), (411, 623), (350, 900), (298, 702), (420, 555), (333, 801)]
found, size = sheets([sheet(*at[0]), sheet(*at[1], full=False), sheet(*at[2], cross=False), sheet(*at[3]), sheet(*at[4], missing=(1,)), sheet(*at[5], full=False, missing=(0, 3)), sheet(310, 640, missing=(0, 2))])
assert size and abs(size[0] - W) < 1.5 and abs(size[1] - H) < 1.5, size
assert found.pop() is None, 'both corners of one side are gone: nothing says where the page begins'
for (x, y), m in zip(at, found): assert m and all(abs(p - q) <= 1.5 for p, q in zip(m, (x, y, x + W, y + H))), ((x, y), m)
none, size = sheets([sheet(300, 500, marks=False), sheet(400, 600, full=False, marks=False), sheet(350, 700, marks=False)]); assert size is None and none == [None] * 3
print('PASS printer_marks: six sheets to within a dot and a half, two of them with marks missing; nothing made up where too few or none are left')
