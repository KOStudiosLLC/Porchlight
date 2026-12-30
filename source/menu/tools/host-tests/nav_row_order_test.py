#!/usr/bin/env python3
"""The row in another order: slotOrder.h and graphics/navRowDeal.h, the menu's own headers. Every broken copy must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import shutil, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; ARM9 = ROOT / "romsel_dsimenutheme/arm9"
FILES = {"slotOrder.h": ARM9 / "source/slotOrder.h", "navRowDeal.h": ARM9 / "source/graphics/navRowDeal.h",
         "navCarryMotion.h": ROOT / "romsel_dsimenutheme/arm9/source/navCarryMotion.h", "navWobble.h": ROOT / "romsel_dsimenutheme/arm9/source/navWobble.h"}
BROKEN = [
    ("a ring forgets what it put aside", "slotOrder.h", "put(follow(i, i), Hand);", "follow(i, i);", "TABLES"),
    ("a chain begins anywhere", "slotOrder.h", "if (!taken[i]) follow(i, -1);", "if (from[i] < 0) follow(i, -1);", "TABLES"),
    ("the coming tiles start in their old places, not where they are", "navRowDeal.h", "? old[f + Reach] :", "? NavCarryMotion::Glide{place(f), 0} :", "WAY"),
    ("a new order starts from rest", "navRowDeal.h", "on && here ? now[i] :", "false ? now[i] :", "WAY"),
    ("the tiles just out of sight come in too, without a picture", "navRowDeal.h", "std::abs(k) == Reach || f == Bare", "f == Bare", "WAY"),
    ("a tile on its way out that comes back starts at the edge", "navRowDeal.h", "if (last.on && last.leaves(out))", "if (false)", "WAY"),
    ("the row stands still while its picture is taken", "navRowDeal.h", "if (!bare(k) && (!here || leaves(k))", "if (here && !bare(k) && leaves(k)", "WAY"),
    ("a tile that goes stops in sight", "navRowDeal.h", "int8_t(near(to[i]))", "int8_t(near(to[i]) * 2 / 3)", "WAY"),
]
def run(scratch, change=None):
    scratch.mkdir(parents=True)
    for name, path in FILES.items():
        text = path.read_text()
        if change and change[1] == name:
            if text.count(change[2]) != 1: return None, "the broken copy no longer applies: " + change[0]
            text = text.replace(change[2], change[3])
        (scratch / name).write_text(text)
    cxx = shutil.which("clang++") or shutil.which("g++")
    p = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                        "-I", str(scratch), str(Path(__file__).with_suffix(".cpp")), "-o", str(scratch / "t")], capture_output=True, text=True)
    if p.returncode: return None, p.stderr[:3000]
    p = subprocess.run([str(scratch / "t")], capture_output=True, text=True, timeout=300)
    return p.returncode, p.stdout + p.stderr
ok = True
with tempfile.TemporaryDirectory() as td:
    code, out = run(Path(td) / "own"); print(out, end="" if out.endswith("\n") else "\n"); ok = code == 0
    for n, b in enumerate(BROKEN):
        code, out = run(Path(td) / str(n), b)
        caught = code not in (0, None) and ("FAIL: " + b[4] in out or "ERROR" in out or "runtime error" in out)
        print(("PASS: caught - " if caught else "FAIL: not caught - ") + b[0] + ("" if code is not None else "\n" + out)); ok &= caught
print("RESULT:", "PASS" if ok else "FAIL"); sys.exit(not ok)
