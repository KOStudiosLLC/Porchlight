#!/usr/bin/env python3
"""Paused-game selection must use captured path identity, never game code."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='home-selection-') as tmp:
    exe = Path(tmp) / 'test'
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I' + str(ROOT / 'universal/home_guest/include'),
                    str(ROOT / 'tools/host-tests/home_guest_selection_test.cpp'),
                    '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
