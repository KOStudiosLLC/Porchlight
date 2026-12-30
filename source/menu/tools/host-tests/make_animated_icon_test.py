#!/usr/bin/env python3
"""tools/make-animated-icon.py: the file it writes has the format's sizes, checksums, pictures and steps, and it refuses what a console cannot play."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import struct, subprocess, sys, tempfile, zlib
from pathlib import Path
tool = Path(__file__).resolve().parents[1] / 'make-animated-icon.py'
def crc(b):
    c = 0xFFFF
    for x in b:
        c ^= x
        for _ in range(8): c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    dots = {}
    def pic(n, colours=3, size=32, form=6):           # n also chooses the row filters; form 6: with alpha, 3: a palette
        px = [[(0, 0, 0, 0)] * size for _ in range(size)]
        for k in range(colours): px[(n + k) % size][(n * 5 + k * 3) % size] = (8 * (k + 1) % 256, 8 * k % 256, 248, 255)
        for y in range(size): px[y][y % 7] = (248, 8, 8, 255)
        pal = sorted({c for r in px for c in r}); step = 4 if form == 6 else 1; old = bytes(size * step); raw = b''
        for y, r in enumerate(px):
            line = b''.join(map(bytes, r)) if form == 6 else bytes(pal.index(c) for c in r); f = (n + y) % 5; raw += bytes([f])
            for i, v in enumerate(line):
                a, b, c = line[i - step] if i >= step else 0, old[i], old[i - step] if i >= step else 0
                q = min((abs(b - c), 0, a), (abs(a - c), 1, b), (abs(a + b - 2 * c), 2, c))[2]
                raw += bytes([v - (0, a, b, (a + b) // 2, q)[f] & 255])
            old = line
        chunk = lambda k, b: struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b))
        name = t / ('%d.png' % n); dots[str(name)] = [c for r in px for c in r]
        name.write_bytes(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, form, 0, 0, 0))
            + (chunk(b'PLTE', b''.join(bytes(c[:3]) for c in pal)) + chunk(b'tRNS', bytes(c[3] for c in pal)) if form == 3 else b'') + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
        return str(name)
    def run(*a): r = subprocess.run([sys.executable, '-B', str(tool), str(t / 'o.bin'), *a], capture_output=True, text=True); return r.returncode, (t / 'o.bin').read_bytes() if r.returncode == 0 else b''
    p = [pic(n, form=3 if n == 1 else 6) for n in range(9)]
    rc, b = run('--title', 'Name;Maker', '--once', p[0] + ':30', p[1] + ':8', p[0] + ':255'); assert rc == 0 and len(b) == 0x23C0
    assert struct.unpack_from('<5H', b) == (0x103, crc(b[0x20:0x840]), crc(b[0x20:0x940]), crc(b[0x20:0xA40]), crc(b[0x1240:0x23C0]))
    assert struct.unpack_from('<5H', b, 0x2340) == (30, 0x108, 255, 0x100, 0) and b[0x240:0x254].decode('utf-16-le') == 'Name\nMaker'
    assert b[0x20:0x220] == b[0x1240:0x1440] and b[0x220:0x240] == b[0x2240:0x2260]
    for n in (0, 1):                                  # every dot where the picture has it
        pal = struct.unpack_from('<16H', b, 0x2240)
        for y in range(32):
            for x in range(32):
                v = b[0x1240 + n * 512 + (y // 8 * 4 + x // 8) * 32 + y % 8 * 4 + x % 8 // 2] >> (4 if x & 1 else 0) & 15; r, g, u, a = dots[p[n]][y * 32 + x]
                assert (v == 0) == (a < 128) and (v == 0 or pal[v] == r >> 3 | g >> 3 << 5 | u >> 3 << 10), (n, x, y)
    assert struct.unpack_from('<2H', run(p[0] + ':5')[1], 0x2340) == (5, 0)
    for bad in ([p[0] + ':0'], [p[0] + ':256'], [p[0]], [q + ':5' for q in p], [p[0] + ':5'] * 64, [pic(20, 16) + ':5'], [pic(21, 3, 16) + ':5'], []): assert run(*bad)[0] != 0, bad
print('PASS make_animated_icon_test: sizes, checksums, pictures, steps and titles right; 8 wrong inputs refused')
