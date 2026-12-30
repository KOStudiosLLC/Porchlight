#!/usr/bin/env python3
"""The way into a game out of quick swap (quickSwapZoom.h), step for step."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess as sp, sys, tempfile
R = Path(__file__).resolve().parents[2]; source = R / 'romsel_dsimenutheme/arm9/source'
with tempfile.TemporaryDirectory() as t:
    sp.run(['c++', '-std=c++17', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', str(source), str(Path(__file__).with_suffix('.cpp')), '-o', t + '/zoom'], check=True)
    sys.exit(sp.run([t + '/zoom']).returncode)
