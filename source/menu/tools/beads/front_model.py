"""The model of the drawn box's front: the program's icon laid in beads, one for each of its points, on a pegged board in the box's own colour,
seen from straight above, the title standing at the foot. Whole numbers only; include/navBeadFront.h is the same in C++ and must give the same
bytes (tools/host-tests/nav_beads_test.py). It fills the 128 x 128 of the face itself: a texel is 115/128 as high as it is wide.
The light on a bead is front_light.py's. Light is added up as light (beads.bin's two tables), never as colour numbers."""
import json, struct
from pathlib import Path
from box_model import Print, DEEP, PAPER, CREAM, MASK_W, MASK_H, clamp, mix, pixel
SIZES = [(tuple(t['size']), t['light']) for t in json.loads(Path(__file__).with_name('front_light.json').read_text())]
STICKER = 4                                                 # the front may take the first three
TOP = 4                                                               # texels above the icon: one row of pegs
LAST = 58; UP = 2 * 110 - LAST                                        # the last baseline's row in the mask; how far the mask's top lies below the picture's, in mask pixels

class Title:
    """Towards the foot the board sinks into a deep tone of its own colour, and the title stands on that, straight, as large as it may be."""
    def __init__(s, letters, title, own):
        p = s.p = Print(letters); size, lines = p.fit(title, 224, 31, 20, 18); s.size, s.lines = size, lines; step = size * 136
        first = LAST - (step * (len(lines) - 1) >> 7)
        for i, l in enumerate(lines): p.line(l, size, (MASK_W << 7) - (p.length(l, size) >> 1), first + (step * i >> 7))
        s.fade = (UP + first << 7) - size * 91 - 6 * 256; s.deep = DEEP[PAPER.index(tuple(own))]      # it begins 6 above the capitals; 1/256 of a picture pixel
    def sunk(s, y): t = clamp(((2 * y + 1) * 115 - s.fade) // 7, 0, 256); return t * t * (768 - 2 * t) >> 16
    def clear(s): return (s.fade + 7 * 128) // 230                     # so many rows of the face are more board than title
    def ink(s, x, y, low=0, left=0):
        """how much of a texel the letters cover, 0-256"""
        at = y * 115 - UP * 64 - low * 64; j = at >> 6; f = at & 63; mx = 2 * x - 10 - left; t = 0
        for k, w in ((j, 64 - f), (j + 1, min(64, 51 + f)), (j + 2, max(0, f - 13))):
            if 0 <= k < MASK_H: t += w * sum(s.p.mask[k * MASK_W + i] for i in (mx, mx + 1) if 0 <= i < MASK_W)
        t = t * 285 >> 16; return t + (t >> 7)

def lay(icon, clear, size=None):
    """-> which size of bead, and the texel at which the icon's first point lies. The largest that keeps all but four rows of the icon above the title."""
    rows = [i // 32 for i in range(1024) if icon[i][3]]; cols = [i % 32 for i in range(1024) if icon[i][3]]; r0, r1, c0, c1 = min(rows), max(rows), min(cols), max(cols); room = clear - TOP
    for k, ((n, d, m, e), _) in enumerate(SIZES[:3]):
        if size is not None and k != size: continue
        tall = (r1 - r0 + 1) * m // e; lost = r1 - r0 + 1 - room * e // m
        if lost <= 4 or k == 2 or size is not None: break
    return k, (128 - (c1 - c0 + 1) * n // d >> 1) - c0 * n // d, TOP + max(0, room - tall >> 1) - r0 * m // e

class Laid:
    """an icon laid in beads, one for each of its points, on a pegged board: `own` is the board's colour, `size` one of SIZES, (left, top) the texel of the icon's first point"""
    def __init__(s, tables, icon, own, size, left, top): s.up, s.down = tables; s.icon, s.left, s.top = icon, left, top; s.size, s.light = SIZES[size]; s.board = [s.up[v >> 3] for v in own]; s.lit = [(s.up[v] * 243 >> 8) + 10 for v in range(32)]
    def there(s, x, y): n, d, m, e = s.size; i, j = (x - s.left) * d // n, (y - s.top) * e // m; return x >= 0 and 0 <= i < 32 and 0 <= j < 32 and s.icon[j * 32 + i][3]
    def at(s, x, y):
        n, d, m, e = s.size; all = d * e; inv = (65536 + all - 1) // all; v = y - s.top; j = v * e // m; low = max(0, (v + 1) * e - (j + 1) * m); u = x - s.left; i = u * d // n; far = max(0, (u + 1) * d - (i + 1) * n)
        c = [0, 0, 0]; lies = 0; bead, shine, peg, white = s.light[v % m * n + u % n]
        for q, wj in ((j, e - low), (j + 1, low)):
            for p, wi in ((i, d - far), (i + 1, far)):
                if wi * wj and 0 <= p < 32 and 0 <= q < 32 and s.icon[q * 32 + p][3]: lies += wi * wj; c = [o + s.lit[z] * wi * wj for o, z in zip(c, s.icon[q * 32 + p])]
        c = [o * inv >> 16 for o in c]; add = (3286 + 5 * sum(c)) * shine >> 13; bare = (all - lies) * inv >> 8; c = [o * bead >> 7 for o in c]; add = add * (256 - bare) >> 8
        if bare:
            g = 282 - ((x + y) * 57 >> 8)                                   # daylight from the upper left, the shadow of the beads to the lower right
            for dx, dy, f in ((2, 2, 45), (3, 4, 50), (5, 6, 58)):
                if s.there(x - dx, y - dy): g = g * f >> 6
            for z in range(3): q = (s.board[z] * g >> 8) * peg >> 7; q += max(0, 1023 - q) * white >> 8; c[z] += q * bare >> 8
        return tuple(s.down[min(1023, o + add)] for o in c)

def front(tables, letters, icon, title, own, size=None):
    T = Title(letters, title, own); k, left, top = lay(icon, T.clear(), size); laid = Laid(tables, icon, own, k, left, top); dark = tuple(v >> 1 for v in T.deep); out = []
    for y in range(128):
        a = T.sunk(y)
        for x in range(128):
            c = T.deep
            if a < 256:
                c = laid.at(x, y)
                if a: c = mix(c, T.deep, a)
            if a:
                q = T.ink(x, y, 2, 1); c = mix(c, dark, q * 190 >> 8) if q else c
                q = T.ink(x, y); c = mix(c, CREAM, q) if q else c
            out.append(pixel(c, x, y))
    return out

def reach(icon): r = [i // 32 for i in range(1024) if icon[i][3]]; c = [i % 32 for i in range(1024) if icon[i][3]]; return min(r), max(r), min(c), max(c)
def sticker(tables, icon, own):
    """104 x 106, the card's label: the icon in beads and nothing else. One as wide as the label is laid a little smaller, so that the board shows all round"""
    r0, r1, c0, c1 = reach(icon); k = STICKER + (c1 - c0 > 28); n, d, m, e = SIZES[k][0]
    laid = Laid(tables, icon, own, k, (104 - (c1 - c0 + 1) * n // d >> 1) - c0 * n // d, (106 - (r1 - r0 + 1) * m // e >> 1) - r0 * m // e); return [[laid.at(x, y) for x in range(104)] for y in range(106)]
