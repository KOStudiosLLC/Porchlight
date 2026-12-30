#!/usr/bin/env python3
"""Saves are made and lengthened by universal/include/common/saveFile.h alone, whole or not at all; a card that gives no answer is not an empty card.
Three breaks of the header must be caught, and no place that starts a game may take a size of 0 for "no save" again."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; H = R / 'universal/include/common/saveFile.h'; T = R / 'tools/host-tests/save_file_test.cpp'
def run(header):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'inc/common').mkdir(parents=True); (d / 'inc/common/saveFile.h').write_text(header); (d / 'inc/common/firmFile.h').write_text((H.parent / 'firmFile.h').read_text()); (d / 'run').mkdir()
        subprocess.run(['clang++', '-std=c++17', '-Wall', '-Wextra', '-I', str(d / 'inc'), str(T), '-include', 'algorithm', '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], cwd=d / 'run', capture_output=True, text=True)
s = H.read_text(); r = run(s); print(r.stdout, end='')
if r.returncode: sys.exit('save_file_test: FAIL')
for name, a, b in (('the length is not asked for afterwards', 'after.size == size) return', 'true) return'), ('one ENOENT, or any error, is "no save"', 'errno == ENOENT && ++gone == 2', 'true'), ('not put back', 'cut(path, before.size);\n\t\tconst', ';\n\t\tconst')):
    assert s.count(a) == 1, name; r = run(s.replace(a, b)); print('control:', name, '-> caught' if r.returncode else '-> NOT CAUGHT')
    if not r.returncode: sys.exit('save_file_test: FAIL')
bad = [(f, l.strip()) for f in ('romsel_dsimenutheme/arm9/source/main.cpp', 'romsel_dsimenutheme/arm9/source/fileBrowse.cpp', 'title/arm9/source/main.cpp') for l in (R / f).read_text(errors='replace').splitlines()
       if re.search(r'getFileSize\([^)]*(dsiWare(Pub|Prv|Bnr)Path|savepath(Pub|Prv)|savePath)[^=]*== 0', l) or re.search(r'orgsavesize = getFileSize', l)]
if bad: print(*bad, sep='\n'); sys.exit('save_file_test: FAIL: a size of 0 is taken for "no save"')
print('save_file_test: PASS')
