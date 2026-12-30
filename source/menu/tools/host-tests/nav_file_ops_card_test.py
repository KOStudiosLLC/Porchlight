#!/usr/bin/env python3
"""Run the production card adapter against disposable host files, not an SD card."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ARM9 = ROOT / "romsel_dsimenutheme/arm9"
with tempfile.TemporaryDirectory(prefix="nav-fileops-card-") as scratch:
    binary = pathlib.Path(scratch) / "probe"
    files = pathlib.Path(scratch) / "files"
    files.mkdir()
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-I" + str(ARM9 / "include"), "-I" + str(ROOT / "universal/include"),
                    str(ARM9 / "source/navFileOpsCard.cpp"),
                    str(ROOT / "tools/host-tests/nav_file_ops_card_test.cpp"),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary), str(files)], check=True)
    rows = pathlib.Path(scratch) / "rows"
    rows.mkdir()
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-I" + str(ARM9 / "include"), "-I" + str(ROOT / "universal/include"),
                    str(ARM9 / "source/navFileOpsCard.cpp"),
                    str(ROOT / "tools/host-tests/nav_file_ops_rows_test.cpp"),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary), str(rows)], check=True)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-I" + str(ARM9 / "include"), "-I" + str(ROOT / "universal/include"),
                    str(ARM9 / "source/navFileOpsCard.cpp"),
                    str(ROOT / "tools/host-tests/nav_file_ops_session_test.cpp"),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary), str(files)], check=True)
