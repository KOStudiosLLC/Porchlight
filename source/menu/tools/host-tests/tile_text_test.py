#!/usr/bin/env python3
"""A text to read on the lower screen (universal/source/tilepage/tileText.cpp) and the pages "What's new" and "Version history" (pageNews.cpp): where lines break, heights, resting places, how it
moves, one version and back, no text, a damaged file, 512 versions, no memory. ASan + UBSan; then faults are planted, and each has to be found."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; TOP = HERE.parents[1]; TEXT, PAGE = 'universal/source/tilepage/tileText.cpp', 'universal/source/tilepage/pageNews.cpp'
FAULTS = [(TEXT, 'have + int(a - to) * gap + dots <= room', 'have + int(a - to) * gap + dots <= room + 4'), (TEXT, 'have + int(a - to) * gap + dots <= room', 'have + dots <= room'),
          (TEXT, '	lo = whole(lo);', ''), (TEXT, 'more > end - at', 'more > end + 4 - at'), (TEXT, '&& z - from <= MostBytes', ''),
          (TEXT, 'if (over > 0) end.high +=', 'if (over > 99999) end.high +='), (TEXT, '== Version ? HeadLower : 0', '== Version ? 0 : 0'), (TEXT, '!bumped && x ==', 'x =='), (TEXT, 'goal = near(x + speed * 8)', 'goal = near(x)'),
          (TEXT, 'if (!end || drags)', 'if (drags)'), (TEXT, 'std::abs(y - from) > 3', 'std::abs(y - from) > 0'), (TEXT, 'v && (v < 0) != (left < 0) ? 4 * More', 'v && (v < 0) != (left < 0) ? More'),
          (PAGE, 'offered.empty() ?', 'false ?'), (PAGE, 'm > 12', 'm > 13'), (PAGE, 'if (n) return TileGo', 'if (n || true) return TileGo'), (PAGE, 'if (!p->count) return nullptr;', ''), (PAGE, 'p->second = !heads', 'p->second = heads')]
def build(root, out, *how):
    return subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-g', '-Wall', '-Wextra', '-Werror', '-fno-exceptions', '-fno-rtti', *how, '-I', HERE / 'tile_page', '-I', TOP / 'universal/include',
                           root / 'tools/host-tests/tile_text/test.cpp', '-o', out], capture_output=True, text=True)
def fault(n, d):
    path, a, b = FAULTS[n]; root = Path(d) / f'fault{n}'
    for p in (TEXT, PAGE, 'universal/source/tilepage/tilePages.cpp', 'tools/host-tests/tile_text/test.cpp'):
        t = (TOP / p).read_text()
        if p == path:
            if t.count(a) != 1: return f'fault {n}: its place is there {t.count(a)} times: {a}'
            t = t.replace(a, b)
        (root / p).parent.mkdir(parents=True, exist_ok=True); (root / p).write_text(t)
    b_ = build(root, root / 'exe', '-O1', '-Wno-error', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all')
    if b_.returncode: return f'fault {n} does not build: {b_.stderr[-400:]}'
    (root / 'files').mkdir()
    try: r = subprocess.run([root / 'exe', root / 'files'], capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired: return None
    return f'fault {n} is not found: {a}  ->  {b}' if r.returncode == 0 else None
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'tile_text'; b = build(TOP, exe, '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all')
    if b.returncode: sys.exit(b.stderr[-4000:])
    (Path(d) / 'files').mkdir(); subprocess.run([exe, Path(d) / 'files'], check=True, timeout=120)
    with ThreadPoolExecutor(3) as p: bad = [x for x in p.map(lambda n: fault(n, d), range(len(FAULTS))) if x]
    if bad: sys.exit('\n'.join(bad))
    print(f'{len(FAULTS)} planted faults, all found')
