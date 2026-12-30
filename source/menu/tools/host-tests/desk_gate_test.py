#!/usr/bin/env python3
"""Every check that stands here imports desk_gate before anything else, so that one started by hand on a Mac waits for the one place there."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import ast
import pathlib


def first_import(text):
    for x in ast.parse(text).body:
        if isinstance(x, ast.ImportFrom) and x.module == "__future__":
            continue
        if isinstance(x, (ast.Import, ast.ImportFrom)):
            return isinstance(x, ast.Import) and [a.name for a in x.names] == ["desk_gate"]
    return False


bad = [p.name for p in sorted(pathlib.Path(__file__).resolve().parent.glob("*_test.py")) if not first_import(p.read_text())]
assert not bad, "python3 tools/host-tests/desk_gate.py puts the line into: " + ", ".join(bad)
assert not first_import('"""a"""\nimport os\nimport desk_gate\n'), "control: a late import must be found"
print("PASS: every check waits for the Mac's one place")
