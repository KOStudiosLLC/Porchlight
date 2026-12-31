#!/usr/bin/env python3
"""One game's page (pages/pageGame.cpp): which lines are there, what they say, and that the number of its save is written once, before the start, or not at all. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'page_game'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'page_box', '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', HERE / 'page_game/test.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=60)
