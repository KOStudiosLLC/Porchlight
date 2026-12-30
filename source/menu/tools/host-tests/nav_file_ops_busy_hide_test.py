#!/usr/bin/env python3
"""Paused-game protection for hide/unhide (home-busy-hide-20260927).

nav_file_ops_busy_hide_test.cpp, built against the real navFileOps.h
(included, not modelled) with the same discipline as nav_file_ops_test.py:
-Wall -Wextra -Werror under ASan+UBSan. The card is a small in-memory Io, so
the run is bounded and writes nothing to any real storage.

  python3 tools/host-tests/nav_file_ops_busy_hide_test.py

Builds into a temporary folder. Exits non-zero on
any FAIL or build problem.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
_scratch = tempfile.TemporaryDirectory()
SCRATCH = pathlib.Path(_scratch.name)


def main():
    header = ARM9 / "include" / "navFileOps.h"
    if not header.is_file():
        print("FAIL: missing romsel_dsimenutheme/arm9/include/navFileOps.h")
        sys.exit(1)
    SCRATCH.mkdir(exist_ok=True)
    exe = SCRATCH / "nav_file_ops_busy_hide_test"
    build = ["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
             "-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-fno-omit-frame-pointer",
             "-I", str(ARM9 / "include"),
             str(HERE / "nav_file_ops_busy_hide_test.cpp"), "-o", str(exe)]
    r = subprocess.run(build, capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    sys.stderr.write(r.stderr)
    if r.returncode:
        print("FAIL: build failed")
        sys.exit(1)
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    sys.stderr.write(r.stderr)
    sys.exit(r.returncode)


if __name__ == "__main__":
    main()
