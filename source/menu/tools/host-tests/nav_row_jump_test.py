#!/usr/bin/env python3
"""L and R to the end of a page: never longer than 21 pictures, however far (nav_row_jump_test.cpp, on the shipped graphics/navRowPass.h). Two controls: with the old top speed for every way, and with the jump's strength kept for a step that comes late in it, it has to fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; H = 'romsel_dsimenutheme/arm9/source/graphics/navRowPass.h'; test = (Path(__file__).parent / 'nav_row_jump_test.cpp').read_text(); head = (R / H).read_text()
a = 'if (!run && far > Jump) wide'; assert head.count(a) == 1 and test.count('../../' + H) == 1
def run(h):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'navRowPass.h').write_text(h); (d / 't.cpp').write_text(test.replace('../../' + H, 'navRowPass.h'))
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined', str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
q = run(head); print(q.stdout.strip()[-400:])
if q.returncode: sys.exit(1)
if not run(head.replace(a, 'if (false) wide')).returncode: sys.exit('the control passed: this test sees nothing')
print('control (old top speed) fails, as it must')
b = 'if (goal != sent) {'; assert head.count(b) == 1
if not run(head.replace(b, 'if (false) {')).returncode: sys.exit('the second control passed: this test does not see a thrown step')
print('control (a late step with the strength of the jump) fails, as it must')
