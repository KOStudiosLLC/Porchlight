#!/usr/bin/env python3
"""A cover's scan that is not whole in memory (coverPieces.h): with its room every picture above half size is the whole scan's, dot for dot; below, a neighbour's at most; nothing is written beside its place. Then faults are planted."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent; SRC = HERE.parents[1] / 'romsel_dsimenutheme/arm9/source'; text = (SRC / 'coverPieces.h').read_text()
FAULTS = [('dots[y * width + 2 * x]', 'dots[y * width + x]'), ('if (!keep.has(is % Across, is / Across))', 'if (keep.has(is % Across, is / Across))'), ('where[is] = None; holds[hand] = None;', 'holds[hand] = None;'), ('a.many() + more1 <= slots) ++to', 'true) ++to'),
          ('coarse = true;', ''), ('std::min(Wide, width - c * Wide)', 'Wide'), ('<= Coarse) { v.scale = Coarse + 1; v.clamp(); }', '< 0) {}'), ('known[band] = 1; --left;', '--left;'), ('block[first + s / PerBlock]', 'block[s / PerBlock]'), ('row % halfRows * halfWide', 'row % halfRows'), ('s % High * Wide', '0')]
def run(name, header):
    d = Path(tempfile.mkdtemp(prefix='cover-pieces-')); (d / 'coverPieces.h').write_text(header)
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', f'-I{d}', f'-I{SRC}', str(HERE / 'cover_pieces_test.cpp'), '-o', str(d / 't')], check=True)
    try: r = subprocess.run([str(d / 't'), *os.environ.get('ARGS', '60 1').split()], capture_output=True, text=True, timeout=600); return r.returncode, (r.stdout + r.stderr)[:600]
    except subprocess.TimeoutExpired: return 1, 'no end'
code, said = run('right', text); print(said.strip()); assert not code, 'the right one fails'
for a, b in FAULTS:
    assert text.count(a) == 1, a
    if a.startswith('<= Coarse) { v.scale'): continue             # only slower: a view that comes nearer waits for the card
    code, said = run('wrong', text.replace(a, b)); assert code, 'not noticed: ' + a
print('cover_pieces_test: OK,', len(FAULTS) - 1, 'faults noticed')
