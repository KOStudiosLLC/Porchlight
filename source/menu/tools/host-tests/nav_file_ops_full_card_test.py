#!/usr/bin/env python3
"""A full card, a read-only folder or a folder a Mac has opened never holds up the file operations or the menu's start. Each cure is taken out once and must be missed."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import shutil, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; I = R / 'romsel_dsimenutheme/arm9/include'
def run(edits=()):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); inc = d / 'inc'; inc.mkdir()
        for h in I.glob('nav*.h'): shutil.copy(h, inc)
        shutil.copy(R / 'universal/include/common/navDeletedFolder.h', inc)   # the menu's own of that name only leads there
        for a, b in edits:
            h = inc / 'navFileOps.h'; s = h.read_text(); assert s.count(a) == 1, (s.count(a), a); h.write_text(s.replace(a, b))
        subprocess.run(['clang++', '-std=c++17', '-I', str(inc), str(R / 'tools/host-tests/nav_file_ops_full_card_test.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
r = run(); print(r.stdout, end='')
if r.returncode: sys.exit('nav_file_ops_full_card_test: FAIL')
for name, a, b in (
    ('notes without room hold the operation open', 'return e == Err::Ok || e == Err::Full; }', 'return e == Err::Ok; }'),
    ('a removal stops an undo', 'if (s.kind == StepKind::Remove) {   //', 'if (s.kind == StepKind::Remove) return finish(Result::Unfinished, failure_);\n\t\t\tif (false) {   //'),
    ('a removal stops an undo at the start', 'if (st == State::Done && s.kind == StepKind::Remove) continue;', 'if (st == State::Done && s.kind == StepKind::Remove) { out.kind = Recovery::Unfinished; return out; }'),
    ('.DS_Store is a file of the player', 'if (macView(name)) return true;', ''),
    ('.DS_Store is moved up', 'if (macView(x.name)) continue;', '')):
    r = run([(a, b)]); print('control:', name, '-> caught' if r.returncode else '-> NOT CAUGHT')
    if not r.returncode: sys.exit('nav_file_ops_full_card_test: FAIL')
print('nav_file_ops_full_card_test: PASS')
