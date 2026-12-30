#!/usr/bin/env python3
"""The keyboard, drawn (romsel_dsimenutheme/arm9/source/pages/writePage.cpp), in the page of wide tiles: every refresh against a second, plain drawing, the chosen key within two refreshes,
in and out beside a list, every small tile counted, no memory, too few small tiles. ASan + UBSan; then faults are planted, and each has to be found."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; TOP = HERE.parents[1]; ARM = 'romsel_dsimenutheme/arm9/'; DRAW, PAGE = ARM + 'source/pages/writePage.cpp', 'universal/source/tilepage/tilePage.cpp'
FAULTS = [(DRAW, 'if (mapDue || (old && now <= shownAt)) return', 'if (old && now <= shownAt) return'), (DRAW, 'const int r = room ^ 1; u32 *const picture', 'const int r = room; u32 *const picture'), (DRAW, '++kept->small[kept->of[e & 1023]].users;', ';'), (DRAW, 'u16(s.tile | f << 10', 'u16(s.tile | (f & 2) << 10'),
          (DRAW, 'writer.word(k.col / k.wide)) in(c);', 'writer.word(k.col / k.wide)) in(c & 0);'), (DRAW, 'if (s.wide) for (int y = 0; y < s.high; ++y)', 'if (s.wide) for (int y = 0; y < s.high / 2; ++y)'), (DRAW, 'k.letter = kept->says[shown][k.row][k.col]; hot(k);', 'hot(k);'), (DRAW, 'if (hotDue) { hotDue = false; hot(chosen()); roomWith = true; }', ''), (DRAW, 'hotDue = false; roomDue = true; return true;\n}', 'return true;\n}'), (DRAW, 't < end && t + 8 > y)', 't < end && t > y)'),
          (PAGE, 'void pictureLine(u32 *base, const Slot &s) {\n	if (roomOthers) ringAgain(base);', 'void pictureLine(u32 *base, const Slot &s) {'), (PAGE, 'for (int c = -side; c < cols + side; ++c) cell(map, r, col + c) = from[c + side];', 'for (int c = 0; c < cols; ++c) cell(map, r, col + c) = from[c + side];')]
def build(root, out, *how):
    return subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-Wno-unused-function', '-Wno-unused-variable', '-Wno-deprecated-declarations', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', *how, '-DWIDE_TILES=', '-DTILE_COUNTS=',
                           '-I', root / ARM / 'source', '-I', TOP / ARM / 'source', '-I', HERE / 'tile_page', '-I', HERE, '-I', TOP / ARM / 'include', '-I', TOP / ARM / 'source/graphics', '-I', TOP / 'universal/include',
                           TOP / ARM / 'source/navFileOpsCard.cpp', root / 'tools/host-tests/write_page/test.cpp', *(TOP / 'universal/source/tilepage' / f for f in ('tileText.cpp', 'tileTextPage.cpp')), '-o', out], capture_output=True, text=True)
def fault(n, d):
    path, a, b = FAULTS[n]; root = Path(d) / f'fault{n}'
    for p in (DRAW, PAGE, ARM + 'source/language.inl', *(ARM + 'source/pages/' + f for f in ('writePage.h', 'writeName.h', 'writeName.cpp', 'pageWords.h')), ARM + 'source/language.h', 'tools/host-tests/tile_page/test.cpp', 'tools/host-tests/write_page/test.cpp'):
        t = (TOP / p).read_text()
        if p == path:
            if t.count(a) != 1: return f'fault {n}: its place is there {t.count(a)} times: {a}'
            t = t.replace(a, b)
        (root / p).parent.mkdir(parents=True, exist_ok=True); (root / p).write_text(t)
    b_ = build(root, root / 'exe', '-Wno-error', '-w')
    if b_.returncode: return f'fault {n} does not build: {b_.stderr[-400:]}'
    try: r = subprocess.run([root / 'exe'], capture_output=True, text=True, timeout=900)
    except subprocess.TimeoutExpired: return None
    if r.returncode == 0: return f'fault {n} is not found: {a}  ->  {b}'
    print(f'fault {n} noticed: {(r.stdout.strip().splitlines() or r.stderr.strip().splitlines() or [""])[-1][:150]}', flush=True)
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'write_page'; b = build(TOP, exe)
    if b.returncode: sys.exit(b.stderr[-4000:])
    r = subprocess.run([exe], timeout=900)
    if r.returncode: sys.exit('it does not pass')
    for byte in (0x51, 0xD1):                              # memory somebody else has used, as on the console (tile_page_test.py)
        if subprocess.run([exe, '20'], timeout=900, env={**os.environ, 'ASAN_OPTIONS': f'max_malloc_fill_size=16777216:malloc_fill_byte={byte}'}).returncode: sys.exit(f'it does not pass in memory full of {byte:#x}')
    with ThreadPoolExecutor(3) as p: bad = [x for x in p.map(lambda n: fault(n, d), range(len(FAULTS))) if x]
    if bad: sys.exit('\n'.join(bad))
    print(f'{len(FAULTS)} planted faults, all found')
