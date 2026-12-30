#!/usr/bin/env python3
"""Run the real battery-save reader in a private scratch folder, with no game files."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
R = HERE.parents[1] / 'retail'


def execute(step, argv, where):
    try:
        subprocess.run(argv, cwd=where, timeout=45, check=True)
    except (OSError, subprocess.SubprocessError) as e:
        sys.exit(f'FAIL {step} — {e}')


def main():
    os.nice(15)
    with tempfile.TemporaryDirectory(prefix='battery-', dir=os.environ.get('TMPDIR', HERE)) as folder:
        os.environ['TMPDIR'] = str(folder)
        os.environ['ASAN_OPTIONS'] = 'quarantine_size_mb=16:detect_leaks=0'
        execute('compile battery save', ['clang++', '-std=c++17', '-funsigned-char', '-O1',
                '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer',
                '-DHOME_KEEPER', '-DHOME_GUEST', '-DHOME_HUD', '-I', HERE / 'shim',
                '-I', R / 'arm9/include', '-I', R / 'common/include', HERE / 'brew.cpp', '-o', 'check'], folder)
        execute('run battery save', ['./check'], folder)


if __name__ == '__main__':
    main()
