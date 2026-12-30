#!/usr/bin/env python3
"""The pen on the small map of a cover and on the free part of the page (penWindow.h), and four broken ones that must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def run(text):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'penWindow.h').write_text(text); (Path(d) / 'gameCoverView.h').write_text((SRC / 'gameCoverView.h').read_text())
        subprocess.run(['c++', '-std=c++20', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', d, str(ROOT / 'tools/host-tests/pen_window_test.cpp'), '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
good = (SRC / 'penWindow.h').read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('a place of its own', 'x.wish = aim(px, map.x,', 'x.wish = aim(px, 20,'), ('no hold: the middle jumps under the pen', 'called = on == Window && !window;', 'called = on == Window;'),
                   ('it stays over the edge', 'e + d * 3 / 4', 'e + d'), ('a whole picture gives', 'on = whole ? Else :', 'on =')):
    assert good.count(a) == 1, name; assert run(good.replace(a, b)).returncode, name + ': not noticed'
print('four broken ones refused')
