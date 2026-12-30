#!/usr/bin/env python3
"""One offline standing check for the menu, Home, loader and updater checkouts."""
import argparse
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
BASE = HERE.parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--loader', type=Path, default=BASE/'loader')
    parser.add_argument('--updates', type=Path, default=BASE/'updates')
    parser.add_argument('--returned-row', type=Path, action='append', default=[])
    opts = parser.parse_args()
    rows = []
    for path in opts.returned_row:
        if not path.is_file():
            sys.exit(f'FAIL missing emulator row {path}')
        rows.extend(['--returned-row', str(path.resolve())])
    roots = [('menu and Home', HERE/'check.py', rows),
             ('loader', opts.loader.resolve()/'tests/card/check.py', []),
             ('updates', opts.updates.resolve()/'tools/card-tests/check.py', [])]
    for name, path, _ in roots:
        if not path.is_file():
            sys.exit(f'FAIL missing {name} check at {path}')
    start = time.monotonic()
    # All suites put generated data under this one fresh directory.
    with tempfile.TemporaryDirectory(prefix='standing-', dir=os.environ.get('TMPDIR', HERE)) as folder:
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE='1', TMPDIR=str(Path(folder).resolve()))
        for name, path, extra in roots:
            print(f'Checking {name}', flush=True)
            cmd = [sys.executable, '-B', '-u', path, *extra]
            try:
                with subprocess.Popen(cmd, cwd=folder, env=env, start_new_session=True) as proc:
                    try:
                        rc = proc.wait(timeout=max(0, 295 - (time.monotonic()-start)))
                    except subprocess.TimeoutExpired:
                        os.killpg(proc.pid, signal.SIGTERM)
                        proc.wait(timeout=3)
                        sys.exit(f'FAIL {name} exceeded the five-minute budget')
            except (OSError, subprocess.SubprocessError) as error:
                sys.exit(f'FAIL {name} — {error}')
            if rc:
                sys.exit(f'FAIL {name} returned {rc}')
    elapsed = time.monotonic() - start
    if elapsed >= 300:
        sys.exit(f'FAIL elapsed {elapsed:.1f}s, standing limit is 300s')
    print(f'PASS menu, Home, loader and updates on synthetic cards in {elapsed:.1f}s')


if __name__ == '__main__':
    main()
