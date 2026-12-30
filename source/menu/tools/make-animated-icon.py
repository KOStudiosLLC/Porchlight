#!/usr/bin/env python3
"""Make an animated icon (a DSi banner, 9,152 bytes) from pictures.

  make-animated-icon.py <out.bin> [--title "Name;Maker"] [--once] <picture.png>:<refreshes> ...

Pictures are 32x32; at most 8 different ones, 15 colours in all, clear stays clear. <refreshes> is how long that step
stays (60 is one second, 255 the most); the same picture may come again, up to 63 steps. The first step is also the still
icon. --once: play once and stay on the last step. PNG files with 8 bits a channel or a palette, not interlaced.
Ship it inside your program (ndstool -c game.nds ... -t out.bin) or put it on the card as
_nds/TWiLightMenu/icons/<file name>.bin, for example "My Game.nds.bin"; a folder's is "<folder name>.bin"."""
import struct, sys, zlib
def die(m): sys.exit('make-animated-icon: ' + m)
def crc(b):
    c = 0xFFFF
    for x in b:
        c ^= x
        for _ in range(8): c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c
def tiles(px):
    return bytes(px[y * 32 + x] | px[y * 32 + x + 1] << 4 for ty in range(0, 32, 8) for tx in range(0, 32, 8) for y in range(ty, ty + 8) for x in range(tx, tx + 8, 2))
def png(path):
    """(width, height, [(r, g, b, a) ...])"""
    d = open(path, 'rb').read()
    if d[:8] != b'\x89PNG\r\n\x1a\n': die('%s is not a PNG file' % path)
    at, idat, plte, trns = 8, b'', b'', b''
    while at < len(d):
        n, kind = struct.unpack_from('>I4s', d, at); body = d[at + 8:at + 8 + n]; at += 12 + n
        if kind == b'IHDR': w, h, bits, form, _, _, lace = struct.unpack('>IIBBBBB', body)
        elif kind == b'PLTE': plte = body
        elif kind == b'tRNS': trns = body
        elif kind == b'IDAT': idat += body
    if lace or form not in (0, 2, 3, 4, 6) or (bits != 8 and (form != 3 or bits > 8)): die('%s: save it as an ordinary PNG, 8 bits a channel, not interlaced' % path)
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[form]; step = max(1, ch * bits // 8); line = (w * ch * bits + 7) // 8
    raw = zlib.decompress(idat); old = bytearray(line); out = []
    for y in range(h):
        f = raw[y * (line + 1)]; r = bytearray(raw[y * (line + 1) + 1:(y + 1) * (line + 1)])
        for i in range(line):
            a = r[i - step] if i >= step else 0; b = old[i]; c = old[i - step] if i >= step else 0
            if f == 1: r[i] = r[i] + a & 255
            elif f == 2: r[i] = r[i] + b & 255
            elif f == 3: r[i] = r[i] + (a + b) // 2 & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c); r[i] = r[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c) & 255
        for x in range(w):
            if form == 3:
                v = r[x * bits // 8] >> (8 - bits - x * bits % 8) & (1 << bits) - 1; out.append((*plte[v * 3:v * 3 + 3], trns[v] if v < len(trns) else 255))
            else:
                v = r[x * ch:x * ch + ch]
                q = (v[0],) * 3 if ch < 3 else tuple(v[:3]); al = v[-1] if ch in (2, 4) else 255
                if trns and form in (0, 2) and (q[:1] if form == 0 else q) == tuple(trns[1::2]): al = 0
                out.append((*q, al))
        old = r
    return w, h, out
def main(a):
    if len(a) < 2: die(__doc__)
    out, a, title, once, steps = a[0], a[1:], 'Homebrew', False, []
    while a:
        x = a.pop(0)
        if x == '--title': title = a.pop(0) if a else die('--title needs a text')
        elif x == '--once': once = True
        else:
            p, _, n = x.rpartition(':')
            if not p or not n.isdigit() or not 1 <= int(n) <= 255: die('"%s": give <picture.png>:<1..255>' % x)
            steps.append((p, int(n)))
    if not steps: die('no pictures')
    if len(steps) > 63: die('%d steps, 63 is the most' % len(steps))
    pics, colours, order = [], [], []
    for p, n in steps:
        try: w, h, dots = png(p)
        except OSError as e: die(str(e))
        if (w, h) != (32, 32): die('%s is %dx%d, not 32x32' % (p, w, h))
        px = []
        for i in range(1024):
            r, g, b, al = dots[i]
            if al < 128: px.append(0); continue
            c = r >> 3 | (g >> 3) << 5 | (b >> 3) << 10
            if c not in colours: colours.append(c)
            px.append(colours.index(c) + 1)
        if len(colours) > 15: die('more than 15 colours by %s' % p)
        if px not in pics: pics.append(px)
        order.append((pics.index(px), n))
    if len(pics) > 8: die('%d different pictures, 8 is the most' % len(pics))
    b = bytearray(0x23C0); pal = struct.pack('<16H', 0, *(colours + [0] * (15 - len(colours))))
    b[0:2] = b'\x03\x01'; b[0x20:0x220] = tiles(pics[0]); b[0x220:0x240] = pal
    text = title.replace(';', '\n').encode('utf-16-le')
    if len(text) > 254: die('the title is too long (127 letters at most)')
    for k in range(8): b[0x240 + k * 256:0x240 + k * 256 + len(text)] = text
    for k in range(8):
        b[0x1240 + k * 512:0x1440 + k * 512] = tiles(pics[k] if k < len(pics) else pics[0]); b[0x2240 + k * 32:0x2260 + k * 32] = pal
    words = [i << 8 | n for i, n in order] + ([0x0100] if once else [])
    struct.pack_into('<%dH' % len(words), b, 0x2340, *words)
    for at, lo, hi in ((2, 0x20, 0x840), (4, 0x20, 0x940), (6, 0x20, 0xA40), (8, 0x1240, 0x23C0)): struct.pack_into('<H', b, at, crc(b[lo:hi]))
    open(out, 'wb').write(b); print('%s: %d pictures, %d colours, %d steps, %.1f s%s' % (out, len(pics), len(colours), len(order), sum(n for _, n in order) / 59.83, ', once' if once else ', over and over'))
if __name__ == '__main__': main(sys.argv[1:])
