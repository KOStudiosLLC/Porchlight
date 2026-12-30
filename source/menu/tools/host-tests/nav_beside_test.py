#!/usr/bin/env python3
"""Files beside a game (include/navBeside.h) and that they go where it goes (include/navFileOps.h), under sanitizers, with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import shutil, subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]
INC = ROOT / 'romsel_dsimenutheme/arm9/include'
flags = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-Wno-unused-parameter']
variants = [('real', None, None, None),
    ('capitals-matter', 'navBeside.h', "if (c >= 'A' && c <= 'Z') c += 32;", '(void)c;'),
    ('mac-copies-count', 'navBeside.h', "|| name[0] == '.'", ''),
    ('nobody-looked-is-all-three', 'navBeside.h', 'Ask = 15', 'Ask = 7'),
    ('left-behind', 'navFileOps.h', 'for (const auto &k : NavBeside::Kinds) out.push_back(NavBeside::file(game, k.kind));', '{}')]
with tempfile.TemporaryDirectory(prefix='beside-') as tmp:
    for name, where, old, new in variants:
        work = Path(tmp) / name; work.mkdir()
        for h in INC.glob('navFileOps*.h'): shutil.copy(h, work)
        shutil.copy(INC / 'navBeside.h', work)
        if old:
            text = (work / where).read_text(); assert text.count(old) == 1, (name, text.count(old)); (work / where).write_text(text.replace(old, new))
        subprocess.run(['c++', *flags, '-I' + str(work), '-I' + str(INC), str(ROOT / 'tools/host-tests/nav_beside_test.cpp'), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check')], capture_output=True, text=True)
        if not old: print(r.stdout, end=''); assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and 'ssertion' in r.stderr, (name, r.stdout, r.stderr); print('PASS caught negative control:', name)
