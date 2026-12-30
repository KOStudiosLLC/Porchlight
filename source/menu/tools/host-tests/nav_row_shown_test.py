#!/usr/bin/env python3
"""The tile the frame belongs to while the row runs (nav_row_shown_test.cpp, on the shipped graphics/navRowPass.h): every way there is, held, and sent elsewhere in the middle. Four controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; H = 'romsel_dsimenutheme/arm9/source/graphics/navRowPass.h'; test = (Path(__file__).parent / 'nav_row_shown_test.cpp').read_text(); head = (R / H).read_text()
assert test.count('../../' + H) == 1
def run(h):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'navRowPass.h').write_text(h); (d / 't.cpp').write_text(test.replace('../../' + H, 'navRowPass.h'))
        subprocess.run(['c++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined', str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
q = run(head); print(q.stdout.strip()[-1200:])
if q.returncode: sys.exit('nav_row_shown_test: FAIL')
for a, b, what in ((' : x - Early + whole - 1) / whole', ' : x - Early - whole + 1) / whole', 'to the left the tile behind the goal'), (' : x - Early + whole - 1) / whole', ' : x + whole - 1) / whole', 'to the left later than to the right'),
                   ('v ? v > 0 : x < to', 'x < to', 'sent back, the number goes to and fro'),
                   ('framed ? place(d) : open(d)', 'framed ? place(d) : place(d)', 'pulled, the tiles slide over each other')):
    assert head.count(a) == 1
    if not run(head.replace(a, b)).returncode: sys.exit('the control passed: ' + what)
    print('control (%s) fails, as it must' % what)
print('nav_row_shown_test: all right')
