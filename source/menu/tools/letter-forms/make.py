#!/usr/bin/env python3
"""make.py OUT.h [SHEET.png] : the letters of the letter folders as the menu keeps them: every letter in two sizes, four levels a dot, and a colour for each. compose() is what the menu does with them (navLetters.cpp)."""
import sys, colorsys, numpy as np
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); from forms import *
KEYS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ.'
BIG, SMALL = (20, 4.2), (13, 2.8)
def glyph(c, h, t):
    if c == '.': m = mask([('.', x, 0, 5, 5) for x in (0, 7, 14)] if h == 20 else [('.', x, 0, 3, 3) for x in (0, 4, 8)]); w, hh = (19, 5) if h == 20 else (11, 3)
    else: w, hh = int(np.ceil(width(c, h, t) - .15)), h; m = mask([(c, (w - width(c, h, t)) / 2, 0, h, t)])
    return np.clip(np.round(m[:hh, :w] * 3), 0, 3).astype(int)
def lum(c): return sum(w * (x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4) for w, x in zip((.2126, .7152, .0722), c))
def colour(i):      # no pink: that is the frame's
    h = ((.735 + i * .381966) % 1) * 282 / 360; v = .84; s = .68
    while 1.05 / (lum(colorsys.hsv_to_rgb(h, s, v)) + .05) < 3.3: v -= .01
    return tuple(int(x * 31 + .5) for x in colorsys.hsv_to_rgb(h, s, v))
G = {(c, k): glyph(c, *k) for c in KEYS for k in (BIG, SMALL)}; C = [colour(i) for i in range(27)]; C[26] = (13, 14, 17)
def parts(name):
    a, b = (name[0], name[4]) if len(name) == 5 and name[1:4] == ' - ' else ('.', '') if name == 'Other' else (name[0], '')
    if not b: g = G[a, BIG]; return [(g, 16 - (g.shape[1] + 1) // 2, 16 - g.shape[0] // 2)], KEYS.index(a)
    p, q = G[a, SMALL], G[b, SMALL]; dash = 4 if p.shape[1] + q.shape[1] <= 22 else 3; w = p.shape[1] + q.shape[1] + dash + 2; x = 16 - (w + 1) // 2; y = 10; return [(p, x, y), (np.full((2, dash), 3), x + p.shape[1] + 1, y + 6), (q, x + p.shape[1] + dash + 2, y)], KEYS.index(a)
def compose(name):
    P, i = parts(name); a = np.zeros((32, 32, 4)); inset = (3, 2, 1)
    for y in range(32):
        e = min(y, 31 - y); f = inset[e] if e < 3 else 0; tone = (17.4, 16.8, 16.2, 15.6)[y // 8] / 16
        if y == 0: tone = 1.32
        if y == 31: tone = .76
        a[y, f:32 - f, :3] = np.clip(np.array(C[i]) * tone, 0, 31); a[y, f:32 - f, 3] = 255
    for g, x, y in P:
        for v in range(g.shape[0]):
            for u in range(g.shape[1]):
                if g[v, u]: a[y + v, x + u, :3] += (31 - a[y + v, x + u, :3]) * g[v, u] / 3
    a[..., :3] = np.floor(a[..., :3] + .5) * 255 // 31; return a.astype('u1')
def header(out):
    o = ['// Made by tools/letter-forms/make.py: the letters of the letter folders, our own forms. Four levels a dot, two bits, rows one after the other.', '#pragma once', '#include <nds/ndstypes.h>', 'namespace NavLetterForms {', 'struct Form { u16 at; u8 wide, high; };']; D = []
    for n, k in (('big', BIG), ('small', SMALL)):
        F_ = []
        for c in KEYS:
            g = G[c, k]; F_.append('{%d, %d, %d}' % (len(D), g.shape[1], g.shape[0])); f = g.flatten().tolist(); f += [0] * (-len(f) % 4); D += [f[i] | f[i + 1] << 2 | f[i + 2] << 4 | f[i + 3] << 6 for i in range(0, len(f), 4)]
        o.append('constexpr Form %s[27] = {%s};' % (n, ', '.join(F_)))
    o.append('constexpr u8 dots[%d] = {' % len(D)); o += ['    ' + ' '.join('%d,' % v for v in D[i:i + 32]) for i in range(0, len(D), 32)]; o.append('};')
    o.append('constexpr u16 colour[27] = {%s};' % ', '.join('0x%04X' % (r | g << 5 | b << 10) for r, g, b in C)); o.append('}'); Path(out).write_text('\n'.join(o) + '\n'); print(out, len(D), 'bytes of letters')
if __name__ == '__main__':
    header(sys.argv[1])
    if len(sys.argv) > 2:
        import csv
        W = Path(__file__).resolve().parents[1]; c = next(p.parent for p in (W / 'runs/f4d-heap3').rglob('frames.tsv')); R = {int(x['frame']): x for x in csv.DictReader((c / 'frames.tsv').open(), delimiter='\t')}
        bg = np.asarray(Image.open(c / 'screens' / (R[1660]['bottom'] + '.png')).convert('RGB')); tile = bg[96:158, 170:226].copy(); tile[8:45, 10:46] = tile[20, 14]
        N = ['A - B', 'C - D', 'E - J', 'K - L', 'M', 'N - O', 'P', 'Q - R', 'S', 'T - V', 'W - Z', 'Other', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M - N', 'G - I', 'O', 'Q', 'R', 'S - T', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 'X - Z', 'M - W', 'G - Q']
        O = Image.new('RGB', (10 * 116, 4 * 128), (225, 235, 245))
        for i, n in enumerate(N): a = compose(n); t = Image.fromarray(tile.copy()); t.paste(Image.fromarray(a), (12, 10), Image.fromarray(a)); O.paste(t.resize((112, 124), 0), (i % 10 * 116 + 2, i // 10 * 128 + 2)); assert len({tuple(q) for q in a.reshape(-1, 4)}) <= 16, (n, len({tuple(q) for q in a.reshape(-1, 4)}))
        O.save(sys.argv[2])
