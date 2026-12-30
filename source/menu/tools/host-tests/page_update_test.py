#!/usr/bin/env python3
"""The pages of an update (universal/source/tilepage/pageUpdate.cpp): every step, B while it loads, Wi-Fi gone in the middle, a full card, no text, no memory. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'page_update'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', HERE / 'page_update/test.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=60)
