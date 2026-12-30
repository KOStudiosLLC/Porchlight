#!/usr/bin/env python3
"""Writing a name on the lower screen (romsel_dsimenutheme/arm9/source/pages/writeName.cpp): keys, pen, capitals, accents, taking back, the longest name against the card's own planner, the words offered, what comes out. ASan + UBSan, and six changes to the program that must be noticed."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[1]; ARM = ROOT / 'romsel_dsimenutheme/arm9'
WRONG = [('text_.empty() ? Did::Nothing : erase(true)', 'erase(true)'),                       # B held leaves the page
         ('stood_ < Seen || i >= shown_', 'i >= shown_'),                                    # a word nobody has seen yet is taken
         ('unsigned was_ = 0xFFFF', 'unsigned was_ = 0'),                                    # a key held from before counts
         ("(ending_.empty() && t[n - 1] == u'.')", 'false'),                                 # a folder's name ends with a dot
         ('(game ? 10 :', '(game ? 0 :'),                                                    # no room left for the save's path
         ('else if (undo_) text_ = before_;', '')]                                          # a word goes letter by letter
def build(d, pages, name):
    exe = Path(d) / name
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', pages, '-I', HERE / 'tile_page', '-I', HERE, '-I', ARM / 'include', '-I', ARM / 'source/graphics', '-I', ARM / 'source', '-I', ROOT / 'universal/include', ARM / 'source/navFileOpsCard.cpp', HERE / 'write_name/test.cpp', '-o', exe], check=True)
    return exe
def run(exe, d): (Path(d) / (exe.name + '.card')).mkdir(); return subprocess.run([exe, Path(d) / (exe.name + '.card')], capture_output=True, text=True, timeout=300)
with tempfile.TemporaryDirectory() as d:
    r = run(build(d, ARM / 'source', 'right'), d); print(r.stdout, end=''); assert r.returncode == 0, r.stderr[-2500:]
    for i, (a, b) in enumerate(WRONG):
        p = Path(d) / f'wrong{i}/pages'; p.mkdir(parents=True); n = 0
        for f in ('writeName.h', 'writeName.cpp'): s = (ARM / 'source/pages' / f).read_text(); n += s.count(a); (p / f).write_text(s.replace(a, b))
        assert n == 1, (a, n); r = run(build(d, p.parent, f'w{i}'), d); assert r.returncode and 'FAILED' in r.stdout, f'not noticed: {a}'; print('noticed:', r.stdout.strip()[:110])
