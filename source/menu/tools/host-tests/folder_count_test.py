#!/usr/bin/env python3
"""A folder's page: what is in it, counted name by name while the row rests, is what the look before a folder goes says. Each rule is taken out once and must be missed. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, shutil, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; I = R / 'romsel_dsimenutheme/arm9/include'
def run(edit=None):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); inc = d / 'inc'; inc.mkdir(); src = d / 'romsel_dsimenutheme/arm9/source/pages'; src.mkdir(parents=True); at = d / 'tools/host-tests'; at.mkdir(parents=True)
        for h in I.glob('nav*.h'): shutil.copy(h, inc)
        shutil.copy(R / 'universal/include/common/navDeletedFolder.h', inc)   # the menu's own of that name only leads there
        s = (R / 'romsel_dsimenutheme/arm9/source/pages/folderCount.h').read_text()
        if edit: assert s.count(edit[0]) == 1, edit; s = s.replace(*edit)
        (src / 'folderCount.h').write_text(s); shutil.copy(R / 'tools/host-tests/folder_count_test.cpp', at)
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', inc, at / 'folder_count_test.cpp', '-o', d / 't'], check=True)
        return subprocess.run([d / 't'], capture_output=True, text=True, timeout=300)
r = run(); print(r.stdout + r.stderr, end='')
if r.returncode: sys.exit('folder_count_test: FAIL')
for name, a, b in (('the saves folder counts', '!sameName(name, SavesFolder) && ', ''), ('a dot hides nothing', " || name[0] == '.'", ''), ('hidden games are games', 'hidden || ', '')):
    r = run((a, b)); print('control:', name, '-> caught' if r.returncode else '-> NOT CAUGHT')
    if not r.returncode: sys.exit('folder_count_test: FAIL')
print('folder_count_test: PASS')
