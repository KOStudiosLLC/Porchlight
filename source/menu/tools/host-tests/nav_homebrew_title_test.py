#!/usr/bin/env python3
"""What a homebrew banner says (include/navHomebrewTitle.h) under sanitizers, with required failing controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
ROOT = Path(__file__).resolve().parents[2]; INC = ROOT / 'romsel_dsimenutheme/arm9/include'
FLAGS = ['-std=c++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-Wno-unused-function']
VARIANTS = [('real', None, None), ('version-is-an-author', 'starts("ver") || ', ''), ('address-says-nothing', 'said.author = owner;', ''), ('any-last-line-is-an-author', "std::string_view(\"!?.\").find(rest.back().back()) == std::string_view::npos", 'true'), ('author-said-twice', 'if (r != said.author) ', ''), ('sonic-2-is-sonic', "(v || title.find('.', at) != title.npos)", 'true')]
with tempfile.TemporaryDirectory(prefix='homebrew-') as tmp:
    for name, old, new in VARIANTS:
        work = Path(tmp) / name; work.mkdir(); text = (INC / 'navHomebrewTitle.h').read_text()
        if old: assert text.count(old) == 1, (name, text.count(old)); text = text.replace(old, new)
        (work / 'navHomebrewTitle.h').write_text(text)
        subprocess.run(['c++', *FLAGS, '-I' + str(work), '-I' + str(INC), str(ROOT / 'tools/host-tests/nav_homebrew_title_test.cpp'), '-o', str(work / 'check')], check=True)
        r = subprocess.run([str(work / 'check')], capture_output=True, text=True)
        if not old: print(r.stdout, end=''); assert r.returncode == 0, r.stdout + r.stderr
        else: assert r.returncode != 0 and 'ssertion' in r.stderr, (name, r.stdout, r.stderr); print('PASS caught negative control:', name)
