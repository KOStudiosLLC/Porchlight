#!/usr/bin/env python3
"""graphics/pngRows.h, the PNG reader for a theme prepared beside the running menu: the same dots as lodepng for every kind of PNG the
menu can meet (made here, and every PNG of nitrofiles), and an end inside its own memory for damaged ones (ASan, UBSan).
More files: png_rows_test.py FILE..."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile, zlib, struct, random
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[1]; A9 = ROOT / 'romsel_dsimenutheme/arm9/source/graphics'; U = ROOT / 'universal'
def png(w, h, depth, kind, rows, level, extra=b'', pieces=1):
    ch = lambda n, d: struct.pack('>I', len(d)) + n + d + struct.pack('>I', zlib.crc32(n + d))
    z = zlib.compressobj(level, zlib.DEFLATED, 15, 8, zlib.Z_FIXED if level == 1 else zlib.Z_DEFAULT_STRATEGY); d = z.compress(rows) + z.flush(); n = max(1, len(d) // pieces)
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, depth, kind, 0, 0, 0)) + extra + b''.join(ch(b'IDAT', d[i:i + n]) for i in range(0, len(d), n)) + ch(b'IEND', b'')
def main():
    R = random.Random(7); ch = lambda n, d: struct.pack('>I', len(d)) + n + d + struct.pack('>I', zlib.crc32(n + d))
    with tempfile.TemporaryDirectory() as t:
        t = Path(t); files = []
        for kind, depths in ((0, (1, 2, 4, 8, 16)), (2, (8, 16)), (3, (1, 2, 4, 8)), (4, (8, 16)), (6, (8, 16))):
            for depth in depths:
                for level in (0, 1, 9):
                    for clear in (0, 1):
                        w, h = R.choice(((256, 192), (31, 7), (1, 1), (17, 64))); n = (w * depth * {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind] + 7) // 8
                        rows = b''.join(bytes([R.randrange(5)]) + bytes((R.randrange(256) if R.random() < .1 else x * y >> 5 & 255) for x in range(n)) for y in range(h)); extra = b''
                        if kind == 3: extra = ch(b'PLTE', bytes(R.randrange(256) for _ in range(3 * (1 << depth)))) + (ch(b'tRNS', bytes(R.randrange(256) for _ in range(1 << depth >> 1))) if clear else b'')
                        elif clear and kind == 0: extra = ch(b'tRNS', struct.pack('>H', 1))
                        elif clear and kind == 2: extra = ch(b'tRNS', struct.pack('>HHH', 0, 0, 0))
                        f = t / ('%d-%d-%d-%d.png' % (kind, depth, level, clear)); f.write_bytes(png(w, h, depth, kind, rows, level, extra, R.choice((1, 3)))); files.append(f)
        files += sorted((ROOT / 'romsel_dsimenutheme/nitrofiles').rglob('*.png')) + [Path(f) for f in sys.argv[1:]]
        exe = t / 'test'
        subprocess.run(['c++', '-std=gnu++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I%s' % A9, '-I%s' % (U / 'include'), str(HERE / 'png_rows_test.cpp'), str(U / 'source/lodepng/lodepng.cpp'), '-o', str(exe)], check=True)
        r = subprocess.run([str(exe)] + [str(f) for f in files], capture_output=True, text=True); last = (r.stdout.strip().splitlines() or [''])[-1]
        if r.returncode or 'left 0 wrong 0' not in last: print('FAIL png_rows_test:\n' + r.stdout[-3000:] + r.stderr[-3000:]); return 1
        print('PASS png_rows_test: %d PNGs as lodepng reads them, dot for dot; damaged ones end' % len(files)); return 0
if __name__ == '__main__': sys.exit(main())
