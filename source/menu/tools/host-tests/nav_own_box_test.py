#!/usr/bin/env python3
"""include/navOwnBox.h under sanitizers: finding a program's own pictures in its file table (and nothing in a broken one), and bringing a picture to a face's size. With required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import random, struct, subprocess, tempfile
from pathlib import Path
from own_box_files import nds
ROOT = Path(__file__).resolve().parents[2]; HEADER = ROOT / 'romsel_dsimenutheme/arm9/include/navOwnBox.h'; TEST = Path(__file__).with_suffix('.cpp'); R = random.Random(9)
FLAGS = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror', '-Wno-unknown-pragmas']
NAMES = ('front.png', 'back.png', 'spine.png', 'label.png', 'manual.bin', 'box.bin'); MOST = [1024 * 1024] * 4 + [128 * 1024 * 1024, 1024 * 1024]

def expected(place, folder='gamebox/'):
    low = {k.lower(): v for k, v in place.items()}; return [low.get(folder + n, (0, 0)) for n in NAMES] + [low.get(folder + 'en/' + n, (0, 0)) for n in NAMES]
P = lambda n: bytes(R.randrange(256) for _ in range(n))
MANY = {f'level{i:04}.dat': b'x' for i in range(3000)}
TREES = {
    'all': ({'gamebox': {'front.png': P(900), 'back.png': P(700), 'spine.png': P(60), 'label.png': P(80), 'manual.bin': P(333), 'box.bin': P(99), 'en': {'front.png': P(33), 'label.png': P(44)}}}, 'oe'),
    'front': ({'data': {'x.bin': P(10)}, 'gamebox': {'front.png': P(5)}, 'z.bin': P(3)}, 'oo'),
    'capitals': ({'GameBox': {'FRONT.PNG': P(5), 'En': {'Front.png': P(6)}}}, 'oe'),
    'english-only': ({'gamebox': {'en': {'front.png': P(6), 'back.png': P(8)}}}, 'ee'),
    'no-front': ({'gamebox': {'back.png': P(5), 'label.png': P(9)}}, '--'),
    'among-many': (dict(MANY, gamebox={'front.png': P(77)}), 'oo'),
    'deep-elsewhere': ({'data': {'gamebox': {'front.png': P(5)}}}, '--'),
    'a-file': ({'gamebox': P(50)}, '--'),
    'none': ({'a': P(4)}, '--'),
    'too-large': ({'gamebox': {'front.png': bytes(1024 * 1024 + 1), 'back.png': bytes(1024 * 1024)}}, '--'),
    'only-a-manual': ({'gamebox': {'manual.bin': bytes(1024 * 1024 + 1), 'en': {'manual.bin': P(70)}}}, '--'),
    'empty-file': ({'gamebox': {'front.png': b'', 'back.png': P(4)}}, '--'),
}

def exact(p, w, h, W, H, sw, sh):
    """The mean of the dots under each texel, 0 to 255 as fractions of whole numbers; None in a margin"""
    iw, ih = W, H; a, b = w * sh, h * sw
    if a > b + b // 30: ih = max(1, (H * b + a // 2) // a)
    elif b > a + a // 30: iw = max(1, (W * a + b // 2) // b)
    left, top = (W - iw) // 2, (H - ih) // 2; out = [None] * (W * H)
    spans = lambda n, m: [[(d, min((t + 1) * n, (d + 1) * m) - max(t * n, d * m)) for d in range(t * n // m, -(-(t + 1) * n // m))] for t in range(m)]
    xs, ys = spans(w, iw), spans(h, ih)
    for v in range(ih):
        for u in range(iw):
            out[(top + v) * W + left + u] = [sum(p[(y * w + x) * 3 + c] * nx * ny for y, ny in ys[v] for x, nx in xs[u]) / (w * h) for c in range(3)]
    return out, iw < W or ih < H

SHAPES = [(512, 460, 128, 128, 128, 115), (128, 115, 128, 128, 128, 115), (1024, 920, 128, 128, 128, 115), (400, 400, 128, 128, 128, 115), (300, 700, 128, 128, 128, 115), (1000, 90, 128, 128, 128, 115), (1, 1, 128, 128, 128, 115), (97, 61, 128, 128, 128, 115),
          (64, 460, 16, 128, 16, 115), (16, 115, 16, 128, 16, 115), (416, 416, 104, 105, 104, 105), (1024, 1, 128, 128, 128, 115), (1, 1024, 16, 128, 16, 115)]

def run(work, header=None):
    """What is wrong, or None"""
    src = TEST.read_text()
    if header is not None: (work / 'navOwnBox.h').write_text(header); src = src.replace('../../romsel_dsimenutheme/arm9/include/navOwnBox.h', str(work / 'navOwnBox.h'))
    else: src = src.replace('../../romsel_dsimenutheme/arm9/include/navOwnBox.h', str(HEADER))
    (work / 't.cpp').write_text(src); exe = work / 't'
    subprocess.run(['c++', *FLAGS, str(work / 't.cpp'), '-o', str(exe)], check=True)
    go = lambda *a: subprocess.run([str(exe), *map(str, a)], capture_output=True, text=True, timeout=120)
    roms = []
    for i, (name, (tree, sides)) in enumerate(TREES.items()):
        rom, place = nds(tree, i % 3); at = work / f'{name}.nds'; at.write_bytes(rom)
        want = [w if w[1] and w[1] <= MOST[k % 6] else (0, 0) for k, w in enumerate(expected(place))]; roms.append((name, at, rom, want, sides))
    r = go('find', *[x[1] for x in roms])
    if r.returncode: return 'find: ' + r.stderr[-300:]
    for (name, _, rom, want, sides), line in zip(roms, r.stdout.splitlines()):
        f = line.split(); got = [tuple(map(int, x.split(':'))) for x in f[2:14]]
        if f[0] != '1' or got != want or ''.join(f[14:]) != sides: return f'{name}: {line} instead of {want} {sides}'
        if int(f[1]) > 14 + 200 * (name == 'among-many'): return f'{name}: {f[1]} reads'
    broken = []
    small = [x for x in roms if len(x[2]) < 200000]
    for i in range(1500):
        rom = bytearray(R.choice(small)[2]); fnt = 0x4000
        for _ in range(R.randrange(1, 6)):
            at = R.choice([R.randrange(0x40, 0x50), R.randrange(fnt, min(len(rom), fnt + 400)), R.randrange(fnt, min(len(rom), fnt + 1200))]); rom[at] = R.choice([0, 1, 127, 128, 129, 255, R.randrange(256)])
        if i % 5 == 0: rom = rom[:R.randrange(len(rom))]
        p = work / f'b{i}.nds'; p.write_bytes(rom); broken.append((p, len(rom)))
    for i in range(0, len(broken), 100):
        r = go('find', *[b[0] for b in broken[i:i + 100]])
        if r.returncode: return 'a broken program: ' + r.stderr[-300:]
        for (_, length), line in zip(broken[i:i + 100], r.stdout.splitlines()):
            if any(int(a) + int(n) > length or int(n) > 1024 * 1024 for a, n in (x.split(':') for x in line.split()[2:14])): return 'a broken program: a picture outside the file'
    for p, _ in broken: p.unlink()
    # The finished box (box.bin): used where it was made from the very pictures beside it, and nowhere else.
    def made(pictures, **other):
        marks = b''.join(struct.pack('<I4s', len(p), p[-16:-12]) if p else bytes(8) for p in pictures); sides = sum(1 << i for i, p in enumerate(pictures) if p)
        whole = bytearray((other.get('name', b'TWBX\1') + bytes([other.get('sides', sides), 0, 0]) + marks).ljust(512, b'\0') + P(9) + bytes(69632 - 9)); return bytes(whole[:other.get('length', len(whole))])
    a, b, c, d = P(900), P(700), P(60), P(800); near = a[:-14] + bytes([a[-14] ^ 1]) + a[-13:]; own = lambda f, k, s, x: {n: v for n, v in zip(('front.png', 'back.png', 'spine.png', 'box.bin'), (f, k, s, x)) if v}
    boxes = [('whole', own(a, b, c, made((a, b, c))), '7 0'), ('front alone', own(a, None, None, made((a, None, None))), '1 0'), ('no back', own(a, None, c, made((a, None, c))), '5 0'), ('without', own(a, b, c, None), '0 0'),
             ('another front', own(d, b, c, made((a, b, c))), '0 0'), ('longer, the same end', own(b'x' * 20 + a, b, c, made((a, b, c))), '0 0'), ('as long, another end', own(near, b, c, made((a, b, c))), '0 0'), ('a back came', own(a, b, c, made((a, None, c))), '0 0'), ('the spine went', own(a, b, None, made((a, b, c))), '0 0'),
             ('too short', own(a, b, c, made((a, b, c), length=70143)), '0 0'), ('another version', own(a, b, c, made((a, b, c), name=b'TWBX\2')), '0 0'), ('no front in it', own(a, b, c, made((a, b, c), sides=6)), '0 0'), ('a side too many', own(a, None, c, made((a, None, c), sides=7)), '0 0'),
             ('a tiny picture', own(P(9), None, None, made((P(9), None, None))), '0 0'), ('English', dict(own(a, b, c, made((a, b, c))), en=own(d, None, None, made((d, None, None)))), '7 1'), ("English, the other one's", dict(own(a, b, c, None), en=own(d, None, None, made((a, b, c)))), '0 0')]
    files = []
    for i, (_, tree, _) in enumerate(boxes): p = work / f'box{i}.nds'; p.write_bytes(nds({'gamebox': tree}, i % 3)[0]); files.append(p)
    r = go('made', *files)
    if r.returncode: return 'a finished box: ' + r.stderr[-300:]
    for (name, _, want), line in zip(boxes, r.stdout.splitlines()):
        if line.strip() != want: return f'a finished box, {name}: {line.strip()} instead of {want}'
    books = []
    for i in range(400):   # booklets: the first four as they should be, the rest with something wrong in the head or the table
        n = (1, 8, 200, 254)[i % 4]; sizes = [R.randrange(1, 900) for _ in range(n)]; table = 32 + (n + 1) * 4; at = [table + 65536 + R.randrange(9)]
        for s in sizes: at.append(at[-1] + s)
        b = bytearray(struct.pack('<4sBBHII16x', b'TWMB', 1, 0, n, at[-1], table) + struct.pack(f'<{n + 1}I', *at)); b += bytes(at[-1] - len(b))
        if i >= 4:
            for _ in range(R.randrange(1, 4)): k = R.choice([R.randrange(16), R.randrange(32, table)]); b[k] = R.choice([0, 1, 255, R.randrange(256)])
            if i % 9 == 0: b = b[:R.choice([R.randrange(40), R.randrange(len(b))])]
        p = work / f'book{i}'; p.write_bytes(b); books.append((p, n, at, len(b), table))
    r = go('book', *[b[0] for b in books])
    if r.returncode: return 'booklets: ' + r.stderr[-300:]
    lines = r.stdout.splitlines(); refused = sum(l.startswith('0 ') for l in lines)
    for i, ((p, n, at, length, table), line) in enumerate(zip(books, lines)):
        pages, covers, *places = line.split(); places = [tuple(map(int, x.split(':'))) for x in places]; p.unlink()
        if i < 4 and (int(pages) != n or int(covers) != table or places != [(a, b - a) for a, b in zip(at, at[1:])]): return f'a booklet of {n} pages: {line[:200]}'
        if int(pages) and (int(covers) + 65536 > length or any(s and (a < 32 + 4 * int(pages) or a + s > length) for a, s in places)): return 'a broken booklet: something outside of it'
    if not 40 < refused < 396: return f'{refused} of 396 broken booklets refused'
    for w, h, W, H, sw, sh in SHAPES:
        p = bytes((x * 5 + y * 3 + c * 40 if (x // 11 + y // 13) % 2 else R.randrange(256)) & 255 for y in range(h) for x in range(w) for c in range(3)); (work / 'in').write_bytes(p)
        want, margins = exact(p, w, h, W, H, sw, sh); r = go('fit', work / 'in', w, h, W, H, sw, sh, work / 'out')
        if r.stdout.strip() != f'1 {int(margins)}': return f'{w} x {h}: {r.stdout.strip()} {r.stderr[-300:]}'
        got = struct.unpack(f'<{W * H}H', (work / 'out').read_bytes()); off = [0.0] * 3
        for g, e in zip(got, want):
            if not g >> 15: return f'{w} x {h}: a texel left out'
            if e:
                for c in range(3):
                    d = (g >> 5 * c & 31) - e[c] * 31 / 255; off[c] += d
                    if abs(d) > 1.02: return f'{w} x {h}: a colour is off by {d:.2f} steps'
        n = sum(e is not None for e in want)
        if n > 2000 and max(map(abs, off)) / n > .06: return f'{w} x {h}: too light or dark by {max(off, key=abs) / n:.3f} steps'
        if margins and len({g for g, e in zip(got, want) if e is None}) > 64: return f'{w} x {h}: a margin is no even colour'
    for w, h in ((512, 460), (97, 61), (1024, 30), (30, 1024), (2, 2), (1, 1), (1, 9)):   # as large as it is, and half as large
        p = bytes(R.randrange(256) for _ in range(w * h * 3)); (work / 'in').write_bytes(p)
        for half in (0, 1):
            W, H = (max(1, w // 2), max(1, h // 2)) if half else (w, h); r = go('whole', work / 'in', w, h, half, work / 'out')
            if r.stdout.strip() != f'{W} {H}': return f'whole {w} x {h}: {r.stdout.strip()} {r.stderr[-300:]}'
            got = struct.unpack(f'<{W * H}H', (work / 'out').read_bytes()); at = lambda x, y, c: p[(min(y, h - 1) * w + min(x, w - 1)) * 3 + c]
            if half and h == 1: continue   # (one line has no second one: nothing smaller is ever asked for)
            for i, g in enumerate(got):
                x, y = i % W, i // W
                for c in range(3):
                    e = sum(at(2 * x + a, 2 * y + b, c) for a in (0, 1) for b in (0, 1)) / 4 if half else at(x, y, c)
                    if not g >> 15 or abs((g >> 5 * c & 31) - e * 31 / 255) > 1.02: return f'whole {w} x {h}, half {half}: a dot is wrong'
    if go('fit', work / 'in', 1025, 4, 128, 128, 128, 115, work / 'out').stdout.strip() == '1 0': return 'too wide a picture is taken'
    return None

CONTROLS = [('Booklet::u32(h + 8 + i * 8) != s.size || ', ''), ('memcmp(h + 12 + i * 8, sum, 4) || ', ''), ('box.size != Size || ', ''), (' || bool(h[5] & 1 << i) != bool(s)', ''), ('s.size < 16 || ', ''), ('from < to && to <= size', 'from < to'), ('length - covers < uint32_t(Covers)', 'false'), ('i == Manual ? LargestManual : LargestFile', 'LargestFile'), ('return at <= all && size <= all - at;', 'return at <= all + size;'), ('return size <= most &&', 'return most &&'), ("*a >= 'A' && *a <= 'Z' ? *a + 32 : *a", '*a'), ('sum[i] += row[i] * n', 'sum[i] += row[i] * (n > 1 ? n - 1 : n)'),
            ('v < top || v >= top + inH || u < left', 'v < top || u < left'), ('english[Front] && (inEnglish || !own[Front])', 'english[Front] && (inEnglish || true)'), (' || span[1] <= span[0]', ''), ('const int v = y++ >> 1;', 'const int v = y++ / 3;')]
with tempfile.TemporaryDirectory() as t:
    wrong = run(Path(t))
    if wrong: raise SystemExit('nav_own_box_test: ' + wrong)
text = HEADER.read_text(); caught = 0
for a, b in CONTROLS:
    assert text.count(a) >= 1, a
    with tempfile.TemporaryDirectory() as t:
        if run(Path(t), text.replace(a, b, 1)) is None: raise SystemExit(f'nav_own_box_test: the control "{a[:50]}" was not caught')
    caught += 1
print(f'nav_own_box_test: {len(TREES)} programs, 1500 broken ones, {len(SHAPES)} pictures against exact means, {caught} controls caught')
