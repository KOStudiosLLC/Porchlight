#!/usr/bin/env python3
"""The model of what is printed on a bead box: the letters of its title, the spine and the game card (the front: front_model.py). Whole numbers only; include/navBeadPrint.h is the same in C++
and must give the same bytes (tools/host-tests/nav_beads_test.py).
    box_model.py <folder with beads.py, beads.bin and ref/> <letters.bin> <out folder>
Lengths are in 1/256 of a picture pixel unless their name says otherwise. The mask is the title drawn upright at two pixels to one."""
import struct, sys
from pathlib import Path
SPREAD = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)
MASK_W, MASK_H = 236, 68
DOTS = [46] * 3
CREAM = (252, 248, 238)
clamp = lambda v, lo, hi: lo if v < lo else hi if v > hi else v
wide8 = lambda c: (c * 527 + 23) >> 6
def rgb(p): return wide8(p & 31), wide8(p >> 5 & 31), wide8(p >> 10 & 31)
def pixel(c, x, y):
    n = SPREAD[(y & 3) * 4 + (x & 3)]; q = [min(31, (v * 496 // 255 + n) >> 4) for v in c]; return 0x8000 | q[0] | q[1] << 5 | q[2] << 10
def mix(a, b, t): return tuple(x + ((y - x) * t >> 8) for x, y in zip(a, b))      # t: 0-256
def root(v):
    r = 0; b = 1 << 30
    while b > v: b >>= 2
    while b:
        if v >= r + b: v -= r + b; r = (r >> 1) + b
        else: r >>= 1
        b >>= 2
    return r
def away(u, v, w, h, r):
    """how far a point lies outside a rounded rectangle w x h that begins at 0,0; inside: below zero"""
    x = abs(u - (w >> 1)) - ((w >> 1) - r); y = abs(v - (h >> 1)) - ((h >> 1) - r)
    return (root(x * x + y * y) if x > 0 and y > 0 else max(x, y)) - r

class Letters:
    def __init__(s, path):
        s.d = d = open(path, 'rb').read(); assert d[:4] == b'BLET'; s.n, s.em, s.w, s.h, s.base = struct.unpack_from('<H4B', d, 6); s.first = struct.unpack_from('<256H', d, 16)
        s.codes = {struct.unpack_from('<H', d, 528 + 4 * i)[0]: i for i in range(s.n)}
    def has(s, c): return c in s.codes
    def advance(s, c): return s.d[528 + 4 * s.codes[c] + 2]
    def level(s, c, x, y): i = y * s.w + x; return s.d[528 + 4 * s.n + s.codes[c] * (s.w * s.h // 4) + (i >> 2)] >> (6 - 2 * (i & 3)) & 3

class Print:
    """The title in the mask, at a size (letters' em in mask pixels) and in one or two lines."""
    def __init__(s, letters): s.l = letters; s.mask = bytearray(MASK_W * MASK_H)
    def length(s, t, size): return sum(s.l.advance(c) for c in t) * size * 16 // 7      # 1/256 of a mask pixel
    def fit(s, title, room, most, two, least):
        """-> size, lines. room: mask pixels; two: the largest size two lines may have (0: one line only). A longer title takes three, one size below `least`"""
        t = title
        for size in range(most, least - 1, -1):
            if s.length(t, size) <= room * 256: return size, [t]
            if size <= two:
                b = s.best(t, size, room * 256)
                if b: return size, list(b)
        if two:
            least -= 1; b = s.breaks(t) if len(t) > 1 else []; best = None        # the evenest three; a break inside a word of a script without spaces costs extra
            for n, (p, q) in enumerate(b):
                for v, w in b[n + 1:]:
                    long = [s.length(x, least) for x in (t[:p], t[q:v], t[w:])]
                    if v <= q or max(long) > room * 256: continue
                    uneven = sum((x >> 6) ** 2 for x in long) + ((p == q) + (v == w)) * 131072
                    if best is None or uneven < best[0]: best = uneven, [t[:p], t[q:v], t[w:]]
            if best: return least, best[1]
        a = []; rest = t; at = 0                                                # too long: fill, then cut
        while two and len(a) < 2:
            cuts = [(p, q) for p, q in s.breaks(t) if p > at and s.length(t[at:p], least) <= room * 256]
            if not cuts: break
            p, q = cuts[-1]; a.append(t[at:p]); at = q; rest = t[at:]
        while rest and s.length(rest + DOTS, least) > room * 256: rest = rest[:-1]
        while rest and rest[-1] == 32: rest = rest[:-1]
        return least, a + [rest + DOTS]
    @staticmethod
    def breaks(t):
        """where a second line may begin: (end of the first, start of the second)"""
        out = [(i, i + 1) for i in range(1, len(t) - 1) if t[i] == 32]
        solid = lambda c: 0x3000 <= c < 0xFF00
        out += [(i, i) for i in range(1, len(t)) if solid(t[i - 1]) and solid(t[i])]
        return sorted(out) or [(i, i) for i in range(1, len(t))]
    def best(s, t, size, space):
        """the evenest two lines that fit; a break inside a word of a script without spaces costs extra"""
        if len(t) < 2: return None
        fit = [(w + (space // 8 if p == q else 0), n, p, q) for n, (p, q) in enumerate(s.breaks(t)) if (w := max(s.length(t[:p], size), s.length(t[q:], size))) <= space]
        if fit: _, _, p, q = min(fit); return t[:p], t[q:]
    def line(s, t, size, x, base):
        """x: where it begins, 1/256 of a mask pixel; base: the row of its baseline"""
        L = s.l; k = 1536 * size; pen = 0
        for c in t:
            at = x + pen * size * 16 // 7; pen += L.advance(c)
            for my in range(max(0, base - L.base * size // L.em - 1), min(MASK_H, base + (L.h - L.base) * size // L.em + 2)):
                for mx in range(max(0, (at >> 8) - 3), min(MASK_W, (at >> 8) + L.w * size // L.em + 2)):
                    got = 0
                    for j in range(3):
                        v = ((my - base) * 6 + 2 * j + 1) * L.em + L.base * 6 * size
                        if v < 0 or v >= L.h * 6 * size: continue
                        for i in range(3):
                            u = ((mx * 6 + 2 * i + 1) * 256 - 6 * at) * L.em + 2 * k
                            if 0 <= u < L.w * k: got += L.level(c, u // k, v // (6 * size))
                    if got: o = my * MASK_W + mx; s.mask[o] = min(255, s.mask[o] + got * 255 // 27)
    def four(s, x, y):
        """how much ink lies on one picture pixel, 0-256: the mask's four whose first is x, y"""
        t = sum(s.mask[j * MASK_W + i] for j in (y, y + 1) for i in (x, x + 1) if 0 <= i < MASK_W and 0 <= j < MASK_H) >> 2; return t + (t >> 7)

PAIRS = [((246, 196, 64), (60, 62, 130)), ((250, 246, 236), (226, 84, 76)), ((40, 48, 96), (250, 196, 80)), ((250, 246, 236), (40, 150, 140)), ((255, 214, 98), (150, 84, 190)), ((250, 246, 236), (60, 120, 214)), ((60, 44, 70), (250, 150, 170))]
def plain_icon(icon): return len({c[:3] for c in icon if c[3]}) < 2
def fill_holes(icon):
    """what an icon leaves open on all sides becomes white; what is open to the edge stays open"""
    out = set(); todo = [i for i in range(1024) if not icon[i][3] and (i % 32 in (0, 31) or i // 32 in (0, 31))]
    while todo:
        i = todo.pop()
        if i in out: continue
        out.add(i); todo += [j for j, inside in ((i - 1, i % 32), (i + 1, i % 32 < 31), (i - 32, i > 31), (i + 32, i < 992)) if inside and not icon[j][3]]
    if sum(not icon[i][3] for i in range(1024) if i % 32 in (0, 31) or i // 32 in (0, 31)) >= 62:   # a cut-out figure: also what reaches the outside through a corner
        todo = list(out); out = set()
        while todo:
            i = todo.pop()
            if i in out: continue
            out.add(i); todo += [j * 32 + k for j in range(max(0, i // 32 - 1), min(32, i // 32 + 2)) for k in range(max(0, i % 32 - 1), min(32, i % 32 + 2)) if not icon[j * 32 + k][3]]
    return [c if c[3] or i in out else (31, 31, 31, 1) for i, c in enumerate(icon)]
def letter_icon(letters, title, seed):
    """the first letters of the title in beads, for a program without an icon; title: codes"""
    ink, ground = PAIRS[seed % 7]; up = lambda c: c - 32 if 97 <= c <= 122 else c; low = lambda c: c + 32 if 65 <= c <= 90 else c
    w = [x for x in ''.join(' ' if chr(c) in ' -_' else chr(c) for c in title).split(' ') if x]; said = [up(ord(x[0])) for x in w[:2]]
    if len(w) == 1 and len(w[0]) > 1 and said[0] < 128: said.append(low(ord(w[0][1])))
    for size in range(28, 7, -1):
        p = Print(letters); p.line(said, size, 40 * 256, 40); on = [(i % MASK_W, i // MASK_W) for i, v in enumerate(p.mask) if v > 120]
        x0, x1, y0, y1 = (min(x for x, _ in on), max(x for x, _ in on), min(y for _, y in on), max(y for _, y in on)) if on else (MASK_W, -1, MASK_H, -1)
        if x1 - x0 < 24 and y1 - y0 < 22: break
    left, top = 16 - (x1 - x0 + 1 >> 1), 16 - (y1 - y0 + 1 >> 1); on = {(x - x0 + left, y - y0 + top) for x, y in on}; out = []
    bead = lambda c: tuple(v >> 3 for v in c) + (1,)
    for y in range(32):
        for x in range(32):
            dx, dy = abs(2 * x - 31), abs(2 * y - 31); q = max(0, dx - 19) ** 2 + max(0, dy - 19) ** 2
            out.append(bead(ink) if (x, y) in on or q <= 153 and (q >= 97 or dx > 29 or dy > 29) else (0, 0, 0, 0) if q > 153 else bead(tuple(v * 141 >> 8 for v in ground)) if (x - 1, y - 1) in on else bead(ground))
    return out

PAPER = [(240, 104, 88), (84, 196, 168), (248, 186, 66), (86, 160, 232), (158, 130, 224), (244, 136, 170), (28, 142, 156), (240, 226, 198), (52, 66, 124)]
DEEP = [(132, 24, 48), (6, 90, 98), (190, 66, 22), (24, 58, 152), (72, 40, 144), (160, 30, 98), (6, 60, 92), (178, 62, 36), (20, 22, 68)]      # each paper's deep tone, for the title to stand on
def tall(rows):
    """128 x 115 -> 128 x 128"""
    out = []
    for y in range(128):
        at = max(0, (2 * y + 1) * 115 - 128); i = at >> 8; f = at & 255; a = rows[i]; b = rows[min(114, i + 1)]
        for x in range(128):
            n = SPREAD[(y & 3) * 4 + (x & 3)]; p, q = a[x], b[x]
            out.append(0x8000 | sum(((((p >> k & 31) * (256 - f) + (q >> k & 31) * f) >> 4) + n >> 4) << k for k in (0, 5, 10)))
    return out

def spine(letters, icon, title, own):
    """16 x 128, read from the top down: the box's own colour behind the icon, sinking into its deep tone, the title straight on that"""
    p = Print(letters); size, lines = p.fit(title, 206, 24, 0, 18); p.line(lines[0], size, 6 * 256, (2048 + size * 45 + 64) >> 7); out = []; deep = DEEP[PAPER.index(tuple(own))]
    for y in range(128):
        u = y * 256 + 128; k = clamp((u - 8 * 256) // 14, 0, 256); ground = mix(own, deep, k * k * (768 - 2 * k) >> 16)
        for x in range(16):
            v = (15 - x) * 256 + 128; c = ground
            for off, dark in ((128, True), (0, False)):       # the icon, 13 x 13, its shadow half a pixel off
                hit = 0; add = [0, 0, 0]
                for j in range(4):
                    for i in range(4):
                        a, b = (u - 448 - off + i * 64 - 96) * 32 // 3328, (v - 384 - off + j * 64 - 96) * 32 // 3328
                        if 0 <= a < 32 and 0 <= b < 32 and icon[b * 32 + a][3]: hit += 1; add = [q + wide8(k) for q, k in zip(add, icon[b * 32 + a])]
                if hit: c = mix(c, (0, 0, 0), hit * 8) if dark else mix(c, tuple(q // hit for q in add), hit * 16)
            mx, my = 2 * (y - 18), 2 * (15 - x)
            if y >= 18: c = mix(mix(c, tuple(q >> 1 for q in deep), p.four(mx - 1, my - 1) * 190 >> 8), CREAM, p.four(mx, my))
            out.append(pixel(c, x, y))
    return out

def card(label):
    """128 x 128, the game card's face; label: its 106 rows of 104 colours (front_model.sticker)"""
    out = []
    for y in range(128):
        for x in range(128):
            u, v = x * 256 + 128, y * 256 + 128
            c = (96, 106, 108) if y < 2 else (30, 34, 36) if x < 3 and y >= 108 else (44, 50, 52) if y >= 125 else (84, 93, 95) if x < 3 else (48, 54, 56) if x >= 125 else (66, 74, 76)
            if 116 <= y < 122: c = mix(c, (44, 50, 52), clamp(((122 * 256 - v) * 7 // 6) - abs(u - 64 * 256) + 128, 0, 256))
            c = mix(c, (46, 52, 54), clamp(128 - away(u - 2714, v - 1178, 27341, 27853, 1536), 0, 256))
            lu, lv = u - 12 * 256, v - 6 * 256; d = max(away(lu, lv, 104 * 256, 106 * 256, 1280), (lv - lu - 95 * 256) * 181 >> 8); on = clamp(128 - d, 0, 256)
            if on: c = mix(c, label[clamp(y - 6, 0, 105)][clamp(x - 12, 0, 103)], on)
            out.append(pixel(c, x, y))
    return out

def box(B, letters, icon, title):
    """front, back, spine, card; B: the module beads.py. title: a list of codes"""
    import front_model
    name = ''.join(map(chr, title)); title = title[:64]; icon = letter_icon(letters, title, B.crc(name)) if plain_icon(icon) else fill_holes(icon); own = B.paper(icon, name)
    front = front_model.front(B.tables(), letters, icon, title, own); b = B.draw(icon, name); return front, tall([b[y * 128:y * 128 + 128] for y in range(115)]), spine(letters, icon, title, own), card(front_model.sticker(B.tables(), icon, own))
