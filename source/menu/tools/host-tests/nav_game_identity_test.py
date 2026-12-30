#!/usr/bin/env python3
"""The real identity rule (include/navGameIdentity.h) under sanitizers, with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / 'romsel_dsimenutheme/arm9/include/navGameIdentity.h'
flags = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror']
variants = [('real', None, None),
    ('homebrew-trusted', 'if (homebrew || !idUsable(id)) return;', 'if (!idUsable(id)) return;'),
    ('borrowed-id-under-the-same-key', ' if (is != Is::Other && !apart) return;\n', ' if (!apart) return;\n'),
    ('own-things-of-a-copy-unseen', ' if (is != Is::Other && !apart) return;\n', ' if (is != Is::Other) return;\n'),
    ('icon-not-asked', 'if (its && original) return its == original ? Is::Copy : Is::Other;', ''),
    ('any-word-will-do', 'return said * 2 >= all ? Is::Copy : Is::Other;', 'return said * 20 >= all ? Is::Copy : Is::Other;'),
    ('abbreviations-doubted', ' && !shortFor(w, record);', ';'),
    ('new-in-newer', 'return w.size() > 3 && joined.find(w) != joined.npos;', 'return joined.find(w) != joined.npos;'),
    ('other-languages-doubted', 'if (std::string_view("EOTUPVWXYZ").find(id[3]) == std::string_view::npos) return false;', '(void)id;'),
    ('list-without-end', 'if (rows.size() < Most) ', '')]
with tempfile.TemporaryDirectory(prefix='identity-') as tmp:
    for name, old, new in variants:
        work = Path(tmp) / name; work.mkdir(); text = HEADER.read_text()
        if old: assert text.count(old) == 1, (name, text.count(old)); text = text.replace(old, new)
        (work / HEADER.name).write_text(text)
        subprocess.run(['c++', *flags, '-Wno-unused-parameter', '-Wno-unused-function', '-I' + str(work), str(ROOT / 'tools/host-tests/nav_game_identity_test.cpp'), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check')], capture_output=True, text=True)
        if not old: print(r.stdout, end=''); assert r.returncode == 0, r.stderr
        else: assert r.returncode != 0 and 'ssertion' in r.stderr, (name, r.stdout, r.stderr); print('PASS caught negative control:', name)
