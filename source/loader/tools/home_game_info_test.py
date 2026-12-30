#!/usr/bin/env python3
"""Focused launch-identity capture check using the production helper."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='home-game-info-') as tmp:
    exe = Path(tmp) / 'test'
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I' + str(ROOT / 'retail/common/include'),
                    str(ROOT / 'tools/home_game_info_test.c'), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
