#!/usr/bin/env python3
"""The booklet from the hand to its first page, and two broken ones that must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def run(text):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'manualFlight.h').write_text(text); (Path(d) / 'manualHand.h').write_text((SRC / 'manualHand.h').read_text())
        subprocess.run(['c++', '-std=c++20', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-include', 'cstdlib', '-I', d, '-I', str(SRC), str(ROOT / 'tools/host-tests/manual_flight_test.cpp'), '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
good = (SRC / 'manualFlight.h').read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('the cover is always taken for whole', 'if (best * 4 > whole * 3)', 'if (true)'), ('the page a dot aside', 'p.at.left - p.part.u0 * kx, ky', 'p.at.left + 1 - p.part.u0 * kx, ky')):
    assert good.count(a) == 1, name; assert run(good.replace(a, b)).returncode, name + ': not noticed'
print('two broken ones refused')
