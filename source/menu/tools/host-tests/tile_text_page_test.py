#!/usr/bin/env python3
"""A text to read, drawn on the lower screen (universal/source/tilepage/tileTextPage.cpp) in the page of wide tiles: every refresh against a second, plain drawing, at rest, on the
move and while a list and the text go past each other. ASan + UBSan; then faults are planted, and each has to be found.
Not seen here, for a refresh is looked at as a whole and the main loop is never late: that a row's small tiles rest for two refreshes before others take them, and that what lies behind gives its own first."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; TOP = HERE.parents[1]; D = 'universal/source/tilepage/'; TEXT, PAGE = D + 'tileTextPage.cpp', D + 'tilePage.cpp'
FAULTS = [(TEXT, 'above <= look.centre ? above', 'above <= look.centre ? look.centre'), (TEXT, 'text.rowAt(y0 - 12)', 'text.rowAt(y0 + 8)'), (TEXT, 'if (free) back(s);', 'if (free) s.own = 0;'),
          (TEXT, 'if (whole(d)) {', 'if (true) {'), (TEXT, 'trim = past * 2 > every ? every - past : -past;', 'trim = 0;'), (TEXT, 'made.poor |= any;', ''), (TEXT, 'even = even && from[l] == middle;', ''), (TEXT, 'back(kept->plain);', ''), (TEXT, 'told = leaving = false; trim = 0;', 'return e;'),
          (PAGE, 'h->mv.ends || h->mv.holds || h->edge.on()) {', 'h->mv.ends || h->edge.on()) {'),
          (PAGE, 'if (h->mv.on || h->mv.ends) h->later[id >> 5] |=', 'if (false) h->later[id >> 5] |='), (PAGE, 'if (past) past->closes();', ''), (PAGE, ': past ? beside : lift;', ': lift;'), (PAGE, 'else if (self) selfLay(v, mapLo, mapHi); h->mv.newLaid', 'h->mv.newLaid')]
def build(root, out, *how):
    return subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-Wno-unused-function', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', *how, '-DWIDE_TILES=', '-DTILE_COUNTS=',
                           '-I', HERE / 'tile_page', '-I', TOP / 'universal/include', root / 'tools/host-tests/tile_text_page/test.cpp', root / D / 'tileText.cpp', root / TEXT, '-o', out], capture_output=True, text=True)
def fault(n, d):
    path, a, b = FAULTS[n]; root = Path(d) / f'fault{n}'
    for p in (TEXT, PAGE, D + 'tileText.cpp', 'tools/host-tests/tile_page/test.cpp', 'tools/host-tests/tile_text_page/test.cpp'):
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
    exe = Path(d) / 'tile_text_page'; b = build(TOP, exe)
    if b.returncode: sys.exit(b.stderr[-4000:])
    r = subprocess.run([exe], timeout=900)
    if r.returncode: sys.exit('it does not pass')
    for byte in (0x51, 0xD1):                              # memory somebody else has used, as on the console (tile_page_test.py)
        if subprocess.run([exe], timeout=900, env={**os.environ, 'LOOK': '0', 'ASAN_OPTIONS': f'max_malloc_fill_size=16777216:malloc_fill_byte={byte}'}).returncode: sys.exit(f'it does not pass in memory full of {byte:#x}')
    with ThreadPoolExecutor(3) as p: bad = [x for x in p.map(lambda n: fault(n, d), range(len(FAULTS))) if x]
    if bad: sys.exit('\n'.join(bad))
    print(f'{len(FAULTS)} planted faults, all found')
