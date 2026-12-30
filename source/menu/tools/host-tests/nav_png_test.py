#!/usr/bin/env python3
"""include/navPng.h, the PNG reader that goes line by line, under sanitizers: every kind of PNG byte for byte, and 1,500 broken files that must neither crash nor hang. With required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import random, struct, subprocess, tempfile, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; HEADER = ROOT / 'romsel_dsimenutheme/arm9/include/navPng.h'; R = random.Random(5)
FLAGS = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror', '-Wno-unknown-pragmas', '-Wno-attributes']
def piece(k, d): return struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
def paeth(l, u, c): p = l + u - c; a, b, d = abs(p - l), abs(p - u), abs(p - c); return l if a <= b and a <= d else u if b <= d else c
def png(w, h, depth, kind, raw, step, level=6, strategy=0, cut=8192, extra=(), wbits=15, memory=9, flush=False, empty=0):
    """raw: the packed lines; each gets a filter in turn"""
    n = len(raw) // h; out = bytearray(); up = bytes(n)
    for y in range(h):
        a = raw[y * n:y * n + n]; f = R.randrange(5); out.append(f)
        for i, v in enumerate(a):
            l = a[i - step] if i >= step else 0; c = up[i - step] if i >= step else 0
            out.append(v - (0, l, up[i], (l + up[i]) >> 1, paeth(l, up[i], c))[f] & 255)
        up = a
    z = zlib.compressobj(level, zlib.DEFLATED, wbits, memory, strategy)
    if flush: z = b''.join(z.compress(bytes(out[at:at + n + 1])) + z.flush(zlib.Z_SYNC_FLUSH) for at in range(0, len(out), n + 1)) + z.flush()   # a program that ends its block with every line
    else: z = z.compress(bytes(out)) + z.flush()
    z = z[:2] + b'\0\0\0\xff\xff' * empty + z[2:]   # blocks with nothing in them
    return b'\x89PNG\r\n\x1a\n' + piece(b'IHDR', struct.pack('>IIBBBBB', w, h, depth, kind, 0, 0, 0)) + b''.join(piece(*e) for e in extra) + b''.join(piece(b'IDAT', z[i:i + cut]) for i in range(0, len(z), cut)) + piece(b'IEND', b'')
def over(c, k): return c if k == 255 else 255 + (((c - 255) * k * 257 + 32768) >> 16)
def picture(w, h, n, noise):
    """w x h x n numbers, 0 to 255: slopes and patches, or noise"""
    return bytes(R.randrange(256) if noise else (x * 3 + y * (c + 1) + (40 if (x // 9 + y // 7) % 3 == 0 else 0)) & 255 for y in range(h) for x in range(w) for c in range(n))
def cases():
    for name, w, h, noise, more in [('small', 37, 23, 0, {}), ('noise', 61, 40, 1, {}), ('wide', 1024, 12, 0, {'cut': 100}), ('stored', 70, 50, 1, {'level': 0}), ('fixed', 80, 40, 0, {'strategy': 4}), ('runs', 300, 200, 0, {'level': 9, 'cut': 5000}), ('one', 1, 1, 1, {}), ('narrow-window', 200, 60, 0, {'wbits': 9}), ('a-block-a-line', 61, 300, 1, {'flush': True}), ('least-memory', 1024, 12, 1, {'level': 1, 'memory': 1}), ('empty-blocks', 61, 40, 1, {'empty': 200})]:
        p = picture(w, h, 3, noise); yield f'{name}-rgb', png(w, h, 8, 2, p, 3, **more), p
        a = picture(w, h, 4, noise); yield f'{name}-rgba', png(w, h, 8, 6, a, 4, **more), bytes(over(a[i * 4 + c], a[i * 4 + 3]) for i in range(w * h) for c in range(3))
        g = picture(w, h, 1, noise); yield f'{name}-grey', png(w, h, 8, 0, g, 1, **more), bytes(v for v in g for _ in range(3))
        g = picture(w, h, 2, noise); yield f'{name}-greya', png(w, h, 8, 4, g, 2, **more), bytes(over(g[i], g[i + 1]) for i in range(0, len(g), 2) for _ in range(3))
        d = picture(w, h, 6, noise); yield f'{name}-deep', png(w, h, 16, 2, d, 6, **more), d[::2]
        for depth in (1, 2, 4, 8):
            most = 1 << depth; v = [x % most for x in picture(w, h, 1, noise)]; rows = b''.join(int(''.join(format(q, f'0{depth}b') for q in v[y * w:y * w + w]).ljust((w * depth + 7) // 8 * 8, '0'), 2).to_bytes((w * depth + 7) // 8, 'big') for y in range(h))
            pal = bytes(R.randrange(256) for _ in range(3 * most)); see = bytes(R.choice((0, 255, 255, 90)) for _ in range(most // 2 or 1))
            yield f'{name}-pal{depth}', png(w, h, depth, 3, rows, 1, extra=[(b'gAMA', b'\0\0\xb1\x8f'), (b'PLTE', pal), (b'tRNS', see)], **more), bytes(over(pal[q * 3 + c], see[q] if q < len(see) else 255) for q in v for c in range(3))
            if depth < 8: yield f'{name}-grey{depth}', png(w, h, depth, 0, rows, 1, **more), bytes(q * 255 // (most - 1) for q in v for _ in range(3))
CASES = list(cases())
def refused():
    p = picture(8, 8, 3, 0); good = png(8, 8, 8, 2, p, 3)
    yield 'interlaced', good[:28] + b'\1' + good[29:]
    yield 'too-wide', png(1025, 1, 8, 2, picture(1025, 1, 3, 0), 3)
    yield 'no-palette', png(8, 8, 8, 3, picture(8, 8, 1, 0), 1)
    yield 'a-jpeg', b'\xff\xd8\xff\xe0' + bytes(400)
    yield 'empty', b''
NOTHING = png(200, 60, 8, 2, picture(200, 60, 3, 1), 3, empty=100000)   # half a megabyte of blocks with nothing in them: one call must not go through them all
def run(tmp, name, change=None):
    work = Path(tmp) / name; work.mkdir(); text = HEADER.read_text()
    if change: assert text.count(change[0]) == 1, (name, text.count(change[0])); text = text.replace(*change)
    (work / 'navPng.h').write_text(text); subprocess.run(['c++', *FLAGS, '-I' + str(work), str(ROOT / 'tools/host-tests/nav_png_test.cpp'), '-o', str(work / 'check')], check=True)
    for n, d, _ in CASES: (work / n).write_bytes(d)
    for n, d in refused(): (work / n).write_bytes(d)
    (work / 'nothing').write_bytes(NOTHING)
    r = subprocess.run(['./check', *(n for n, *_ in CASES), *(n for n, _ in refused()), 'nothing'], cwd=work, capture_output=True, text=True, timeout=300); wrong = [r.stderr[-300:]] if r.returncode else []
    if not wrong:
        wrong = [n for n, _, want in CASES if not (work / (n + '.rgb')).exists() or (work / (n + '.rgb')).read_bytes() != want]
        wrong += [n for n, _ in refused() if f'{n} no' not in r.stdout.splitlines()]
        if 'nothing broken at 0' not in r.stdout.splitlines(): wrong.append('blocks with nothing in them, all gone through')
    return wrong, work, r
with tempfile.TemporaryDirectory(prefix='png-') as tmp:
    wrong, work, r = run(tmp, 'real'); assert not wrong, wrong; print(f'PASS {len(CASES)} kinds of PNG byte for byte, {len(list(refused()))} refused;', r.stderr.strip())
    names = []
    for i in range(1500):   # a byte changed, a piece missing, cut short
        n, d, _ = CASES[R.randrange(len(CASES))]; d = bytearray(d); how = R.randrange(3)
        if how == 0:
            for _ in range(R.randrange(1, 4)): d[R.randrange(len(d))] = R.randrange(256)
        elif how == 1: d = d[:R.randrange(len(d))]
        else: at = R.randrange(len(d)); del d[at:at + R.randrange(1, 40)]
        (work / f'x{i}').write_bytes(d); names.append(f'x{i}')
    r = subprocess.run(['./check', *names], cwd=work, capture_output=True, text=True, timeout=600); assert r.returncode == 0, r.stderr[-1500:]
    said = r.stdout.splitlines(); assert len(said) == 1500; print(f"PASS 1500 broken files: {sum(' no' in s for s in said)} refused, {sum('broken' in s for s in said)} given up on the way, the rest read to the end")
    for name, *change in [('paeth-of-the-wrong-dot', 'p <= q && p <= r ? l : q <= r ? u : c', 'p <= q && p <= r ? l : u'), ('see-through-on-black', 'c : 255 +', 'c : 0 +'), ('long-codes-lost', 'if (!f) return slow(c);', 'if (!f) return -1;'), ('a-match-across-lines-forgotten', 'left -= k; n -= k;', 'n -= k; left = 0;'), ('deep-ones-shifted', 'depth == 16 ? 2 : 1', '1'), ('empty-blocks-without-end', '--blocks < 0 || ', ''), ('no-blocks-earned', 'blocks += 2 + (n >> 6);', '')]:
        wrong, *_ = run(tmp, name, change); assert wrong, name; print('PASS caught negative control:', name, wrong[0][:60].strip())
