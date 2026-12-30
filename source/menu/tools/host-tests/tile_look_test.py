#!/usr/bin/env python3
"""What the page of wide tiles takes out of a theme (universal/source/tilepage/tileLook.cpp): 400 themes made up in the test, the page's limits, the room and the check of the kept piece; ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROOT = HERE.parents[1]
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'tile_look'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-DWIDE_TILES=1', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-ffp-contract=off', '-fno-exceptions', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'tile_page', '-I', ROOT / 'universal/include', HERE / 'tile_look/test.cpp', ROOT / 'universal/source/tilepage/tileLook.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=600)
