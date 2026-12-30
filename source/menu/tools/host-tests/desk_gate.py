"""Imported first by every check here. On a Mac the checks of all lanes share ONE place: a check started by hand waits
for it and runs at the lowest priority (25 Dec 2026: load 180 on one Mac, everybody's own checks at once). Quicker, and
the right way in: probe/checks.sh <clone> <check ...> runs them on the Linux machines. Elsewhere this does nothing.
python3 tools/host-tests/desk_gate.py puts the import into every check that lacks it (after a join).
DESK_GATE is set for the check's own children and by the runner, who hold the place already.
"""
import os
import sys

if __name__ != "__main__" and sys.platform == "darwin" and not os.environ.get("DESK_GATE"):
    import fcntl

    import tempfile
    _dir = tempfile.gettempdir()
    if os.path.isdir(_dir):
        _place = open(_dir + "/dsi-host-checks-on-the-mac.lock", "a")   # held until this program ends
        try:
            fcntl.flock(_place, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError:
            print("waiting: another check has this Mac's one place. Quicker: probe/checks.sh <clone> "
                  + os.path.basename(sys.argv[0]).split(".")[0] + " (runs on the Linux machines)", file=sys.stderr, flush=True)
            fcntl.flock(_place, fcntl.LOCK_EX)
        os.nice(19)
        os.environ["DESK_GATE"] = "held"

if __name__ == "__main__":
    import ast
    import pathlib

    for p in sorted(pathlib.Path(__file__).resolve().parent.glob("*_test.py")):
        text = p.read_text()
        body = ast.parse(text).body
        if any(isinstance(x, ast.Import) and x.names[0].name == "desk_gate" for x in body):
            continue
        doc = isinstance(body[0], ast.Expr) and isinstance(body[0].value, ast.Constant)
        first = next(x for x in body[1 if doc else 0:] if not (isinstance(x, ast.ImportFrom) and x.module == "__future__"))
        lines = text.splitlines(True)
        lines.insert(first.lineno - 1, "import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere\n")
        ast.parse("".join(lines))
        p.write_text("".join(lines))
        print("added to", p.name)
