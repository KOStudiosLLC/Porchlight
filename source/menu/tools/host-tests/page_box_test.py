#!/usr/bin/env python3
"""The game's box (pages/pageBox.cpp): what A and B say and do shut, open and with a piece in the hand; a key before the box can is not lost; the strip above names what works. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'page_box'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'page_box', '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', HERE / 'page_box/test.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=60)
