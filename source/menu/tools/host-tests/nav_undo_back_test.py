#!/usr/bin/env python3
"""B takes a move back: only what went comes back, and the orders are as they were. The menu's own code on host files, never a card."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ARM9 = ROOT / "romsel_dsimenutheme/arm9"
HEAD = (ARM9 / "include/navFileOpsBack.h").read_text(encoding="utf-8")
CONTROLS = [
    ("it takes nothing home", "if (done.op == Op::Move || done.op == Op::Rename) {", "if (done.op == Op::Move) {"),
    ("the other one's save", "samePath(d.b, s.a); });", "true; });"),
    ("no order of its own", "if (!before.toHadNone) return;", "return;"),
    ("the order is as it was laid", "n.kind = kind; n.pos = pos; }", "n.pos = -1; }"),
    ("lies aside even then", "n.kind = kind; n.a = done.from; n.b = name; n.pos = pos;", "n.kind = NoteKind::OrderSet; n.a = done.from; n.list = before.laid;"),
]


def run(name, head, sanitize):
    with tempfile.TemporaryDirectory(prefix="nav-undo-back-") as scratch:
        t = Path(scratch); (t / "inc").mkdir(); (t / "files").mkdir()
        (t / "inc/malloc.h").write_text("#include <stdlib.h>\n")   # stringtool.cpp's newlib header
        (t / "inc/navFileOpsBack.h").write_text(head, encoding="utf-8")
        subprocess.run(["c++", "-std=c++17", "-w", "-Dvasiprintf=vasprintf", *sanitize, "-I" + str(t / "inc"), "-I" + str(ARM9 / "include"), "-I" + str(ROOT / "universal/include"),
                        str(ARM9 / "source/navFileOpsCard.cpp"), str(ROOT / "universal/source/common/inifile.cpp"), str(ROOT / "universal/source/common/stringtool.cpp"), str(ROOT / "tools/host-tests/nav_undo_back_test.cpp"), "-o", str(t / "probe")], check=True)
        return subprocess.run([str(t / "probe"), str(t / "files")], capture_output=True, text=True)


r = run("as it is", HEAD, ["-fsanitize=address,undefined"])
assert r.returncode == 0, "FAIL: " + r.stdout + r.stderr[-2000:]
for says, old, new in CONTROLS:
    assert HEAD.count(old) == 1, "FAIL: control no longer matches: " + old
    r = run(says, HEAD.replace(old, new), [])
    assert r.returncode and says in r.stdout, "FAIL: broken rule not detected: " + old + "\n" + r.stdout + r.stderr
print("PASS B takes a move back: saves and orders as before; all %d broken ones detected" % len(CONTROLS))
