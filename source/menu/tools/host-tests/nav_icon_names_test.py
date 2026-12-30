#!/usr/bin/env python3
"""The names in icons/ (include/navIconNames.h) under sanitizers, with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / 'romsel_dsimenutheme/arm9/include/navIconNames.h'
flags = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror']
variants = [('real', None, None),
    ('capitals-matter', "(c >= 'A' && c <= 'Z' ? c + 32 : c)", '(c)'),
    ('unread-means-none', 'if (!known || name.empty()', 'if (name.empty()'),
    ('accents-trusted', 'if (foreign && !plain(name)) return true;', ''),
    ('one-new-name-refuses-all', 'return has(sum(".bin", s)) || has(sum(".png", s));', '(void)s; return !sums.empty() || has(0);'),
    ('no-limit', 'if (sums.size() >= Most) { forget(); return; }', '')]
with tempfile.TemporaryDirectory(prefix='icon-names-') as tmp:
    for name, old, new in variants:
        work = Path(tmp) / name; work.mkdir(); text = HEADER.read_text()
        if old: assert text.count(old) == 1, (name, text.count(old)); text = text.replace(old, new)
        (work / HEADER.name).write_text(text)
        subprocess.run(['c++', *flags, '-Wno-unused-private-field', '-I' + str(work), str(ROOT / 'tools/host-tests/nav_icon_names_test.cpp'), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check')], capture_output=True, text=True)
        if not old: print(r.stdout, end=''); assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and 'ssertion' in r.stderr, (name, r.stdout, r.stderr); print('PASS caught negative control:', name)
