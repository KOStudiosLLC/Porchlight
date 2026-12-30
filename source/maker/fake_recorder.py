#!/usr/bin/env python3
"""Stands in for dsclip-record in the test: speaks the same commands and "runs" a tiny made-up game: black, a title that waits for START, a list
of languages, then a landscape that moves only while a direction is held. With DSCLIP_FAKE=menus the list never ends."""
import sys, struct, os
import numpy as np
Y, X = np.mgrid[:192, :256]; out = sys.stdout.buffer; buf = open(sys.argv[2], 'wb', buffering=0); trap = os.environ.get('DSCLIP_FAKE') == 'menus'
g = dict(f=0, mode='black', x=0, y=0, line=0, held=0); kept = {}; last = [None, None]
RED = [0x1F, 0x2A5F, 0x03E0, 0x7C00, 0x7FE0, 0x56B5]
def land(x, y): u, v = X + x, Y + y; return (((u // 9 * 7 + v // 11 * 5) % 23 + 4) | ((u // 31 + v // 23 * 3) % 25 + 4) << 5 | ((u * v >> 11) % 20 + 5) << 10)
def screen(s):
    if g['mode'] == 'black': return np.zeros((192, 256), int)
    if g['mode'] == 'title': return ((X // 8 * 5 + Y // 8 * 3) % 28 + 2) | ((X // 16 * 7) % 30) << 5 | (s * 20 + 5) << 10
    if g['mode'] == 'list':
        p = np.full((192, 256), 0x6318); r = Y // 32; text = (Y % 32 > 10) & (Y % 32 < 22) & (X > 60) & (X < 190) & (X * 7 + Y * 5 & 8 > 0)
        return np.where(text, np.where(r == g['line'], RED[0], 0x1084), p) if s else p
    return land(g['x'] * (1 + s), g['y'])
def frame(keys):
    new = keys & ~g['held']; g['held'] = keys; g['f'] += 1; m = g['mode']
    if m == 'black' and g['f'] > 100: g['mode'] = 'title'
    elif m == 'title' and new & 8: g['mode'] = 'list'
    elif m == 'list':
        if new & 0xC0: g['line'] = (g['line'] + (1 if new & 0x80 else -1)) % 6
        if new & 1 and not trap: g['mode'] = 'land'
    elif m == 'land': g['x'] += 2 * (bool(keys & 16) - bool(keys & 32)); g['y'] += 2 * (bool(keys & 128) - bool(keys & 64))
for l in sys.stdin.buffer:
    w = l.decode().split()
    if w[0] == 'quit': break
    if w[0] == 'save': kept[w[1]] = dict(g); out.write(b'\1'); out.flush(); continue
    if w[0] == 'load': out.write(bytes([w[1] in kept])); out.flush(); g = dict(kept[w[1]]); continue
    n, every, a, b = int(w[4]), int(w[5]), g['f'] * 802, b''
    for i in range(n):
        frame(int(w[1], 16))
        if i % every: continue
        for s in (0, 1):
            p = screen(s).astype('<u2'); d = np.ones(192, bool) if last[s] is None else (p != last[s]).any(1); last[s] = p; b += np.packbits(d, bitorder='little').tobytes() + p[d].tobytes()
        b += bytes(64)
    m = n * 802; b += np.repeat((np.sin(np.arange(a, a + m) * .06) * 6000).astype('<i2'), 2).tobytes(); buf.seek(0); buf.write(b); out.write(struct.pack('<2I', len(b), m)); out.flush()
