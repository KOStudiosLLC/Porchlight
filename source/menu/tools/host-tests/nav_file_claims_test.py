#!/usr/bin/env python3
"""Which game a save goes with: the folder's table (navFileOps.h Claims) agrees with the rule (belongsTo()) for every name.

A game moves with its files, so a name the table misses is a save left behind. Two broken tables must be caught: one that
takes the short way for a name that holds its ending twice, and one that forgets the files brought for the menu.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
INC = ROOT / "romsel_dsimenutheme/arm9/include"
CONTROLS = [
    ("the short way for every name", "if (ext.empty() || g.name.find(ext) == base.size())", "if (true)"),
    ("the menu's files forgotten", "for (const auto &k : NavBeside::Kinds) own_[0]", "for (const auto &k : NavBeside::Kinds) if (false) own_[0]"),
]


def run(td, name, header):
    first = td / name
    first.mkdir()
    (first / "navFileOps.h").write_text(header)
    exe = first / "test"
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined", "-I" + str(first), "-I" + str(INC), "-I" + str(ROOT / "universal/include"),
                    str(HERE / "nav_file_claims_test.cpp"), "-o", str(exe)], check=True)
    return subprocess.run([str(exe)], capture_output=True, text=True, errors="replace")


header = (INC / "navFileOps.h").read_text()
with tempfile.TemporaryDirectory(prefix="nav-claims-") as raw:
    td = pathlib.Path(raw)
    got = run(td, "real", header)
    print(got.stdout, got.stderr, sep="", end="")
    if got.returncode:
        sys.exit(1)
    for i, (what, text, broken) in enumerate(CONTROLS):
        if header.count(text) != 1:
            sys.exit(f"FAIL control '{what}': its text is not in navFileOps.h once")
        if not run(td, f"control{i}", header.replace(text, broken)).returncode:
            sys.exit(f"FAIL control not caught: {what}")
        print("  control caught:", what)
