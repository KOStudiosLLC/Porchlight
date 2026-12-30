#!/usr/bin/env python3
"""The page that turns, and five broken ones that must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source/manualLeaf.h'
def run(text):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'manualLeaf.h').write_text(text)
        subprocess.run(['c++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', d, str(ROOT / 'tools/host-tests/manual_leaf_test.cpp'), '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
good = SRC.read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('it goes back a little', '116, 131, 147', '116, 101, 147'), ('the corner waits', '{0, 15, 28,', '{0, 0, 0,'),
                   ('its shade is left behind', 'std::clamp(b + 14, 0, Width)', 'std::clamp(b + 2, 0, Width)'), ('nor the one on the other side', 'std::max(0, from - 7)', 'std::max(0, from - 1)'),
                   ('its shade ends where the leaf is left of the page', 'b < s.right)  ', 'b < s.right && b > s.left)  ')):
    assert good.count(a) == 1, name; assert run(good.replace(a, b)).returncode, name + ': not noticed'
print('five broken ones refused')
