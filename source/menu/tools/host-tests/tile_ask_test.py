#!/usr/bin/env python3
"""A question and a message as pages of wide tiles (universal/source/tilepage/tileAsk.cpp): the harmless tile in the frame, B and it go back to the same line, only A on the other one does it, a message without and with a way out, no memory, a long name. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'tile_ask'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', HERE / 'tile_ask/test.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=60)
