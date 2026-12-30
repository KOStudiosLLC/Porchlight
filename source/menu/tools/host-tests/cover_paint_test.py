#!/usr/bin/env python3
"""A cover that is moved on the upper screen (coverPaint.h), and five broken ones that must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def run(text, *more):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'coverPaint.h').write_text(text); (Path(d) / 'gameCoverView.h').write_text((SRC / 'gameCoverView.h').read_text())
        subprocess.run(['c++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', *more, '-I', d, str(ROOT / 'tools/host-tests/cover_paint_test.cpp'), '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
good = (SRC / 'coverPaint.h').read_text()
for more in ((), ('-DHOME_GUEST',)):         # the menu moves it by words, Home by dots
    r = run(good, *more); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b, *more in (('rows are moved over each other', 'dy >= 0 ? i : H - 1 - i', 'i'), ('dots are moved over each other', 'if (a < b) {', 'if (true) {'), ('the same in Home', 'if (dy || dx > 0) {', 'if (true) {', '-DHOME_GUEST'), ('the strip above is left out', 'if (dy) draw', 'if (dy > 0) draw'),
                   ('the strip beside is left out', 'if (dx) draw', 'if (dx > 0) draw')):
    assert good.count(a) == (2 if name.startswith('rows') else 1), name      # (the rows stand in both)
    assert run(good.replace(a, b), *more).returncode, name + ': not noticed'
print('five broken ones refused')
