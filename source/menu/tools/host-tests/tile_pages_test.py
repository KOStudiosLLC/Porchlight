#!/usr/bin/env python3
"""Pages of wide tiles that open one out of another (universal/source/tilepage/tilePages.cpp): keys, the way back to the same line, a page in another's place, lines that come and go, no memory. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'tile_pages'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', HERE / 'tile_pages/test.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=60)
