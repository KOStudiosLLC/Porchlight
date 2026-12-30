#!/usr/bin/env python3
"""The pen turns the case, the card and the manual in Details. Five broken ones must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import shutil, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def run(**changed):
    with tempfile.TemporaryDirectory() as d:
        for f, t in changed.items(): (Path(d) / (f + '.h')).write_text(t)
        subprocess.run(['c++', '-std=gnu++20', '-O1', '-w', '-DSTAGE_ROOM_FIXED', '-I', d, '-I', str(SRC), '-I', str(ROOT / 'romsel_dsimenutheme/arm9/include'), str(ROOT / 'tools/host-tests/pen_turns_case_test.cpp'), '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
h, m = (SRC / 'gameCaseHandling.h').read_text(), (SRC / 'caseMove.h').read_text()
r = run(gameCaseHandling=h, caseMove=m); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('all of the way at once', 'open * Part[every] / 256', 'open'), ('the wrong way round', 'yaw -= pulled *', 'yaw += pulled *'), ('it never runs out', 'drift = drift * 7 / 8;', ''), ('the arrow and the pen at once', 'if (turn) penGone();', ''), ('it stops dead', 'else { pulled = drift;', 'else { drift = 0; pulled = drift;')):
    assert h.count(a) == 1, name; assert run(gameCaseHandling=h.replace(a, b), caseMove=m).returncode, name + ': not noticed'
o = (SRC / 'gameOverview.cpp').read_text(); assert o.count('gameCasePen(true, 0);') == 1 and 'touch.py < 158' in o, 'nobody asks the pen'
assert '(held & KEY_TOUCH) && touchRead(&touch)' in o, 'a pen lifted since the keys were read has the place 0, 0: the case whirls round'
print('five broken ones refused')
