#!/usr/bin/env python3
"""The case never opens empty: its lid waits, moving, for what lies in it (caseLid.h). Four broken ones must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def run(text):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'caseLid.h').write_text(text); (Path(d) / 'caseSine.h').write_text((SRC / 'caseSine.h').read_text())
        subprocess.run(['c++', '-std=c++20', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', d, str(ROOT / 'tools/host-tests/case_lid_waits_test.cpp'), '-o', d + '/t'], check=True)
        return subprocess.run([d + '/t'], capture_output=True, text=True)
good = (SRC / 'caseLid.h').read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
for name, a, b in (('it does not wait', 'if (open && waits &&', 'if (open && false &&'), ('it stands and waits', 'std::max(Creep, (Rim - a) * .2f)', 'std::max(0.f, (Rim - a) * .2f)'),
                   ('it waits for ever', '++waited; ', ''), ('it goes on waiting when all is there', 'if (open && waits && waited', 'if (open && (waits || waited) && waited')):
    assert good.count(a) == 1, name; assert run(good.replace(a, b)).returncode, name + ': not noticed'
case = (SRC / 'gameCase.cpp').read_text(); assert 'interior.lid.waits = details && gameCaseContentsLoading();' in case, 'nobody tells the lid'
print('four broken ones refused')
