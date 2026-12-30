#!/usr/bin/env python3
"""A game's options and its buttons as pages of wide tiles (pages/pageOptions.cpp, pageButtons.cpp): which lines, what they say, what A, LEFT and RIGHT do, what cannot be changed and why, a paused game, a program, a save the card does not take. ASan + UBSan; 9 negative controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; R = HERE.parents[1]; A = R / "romsel_dsimenutheme/arm9/source"
options, buttons = (A / "pages/pageOptions.cpp").read_text(), (A / "pages/pageButtons.cpp").read_text()
CONTROLS = (   # what is broken, the file, the old text, the new one: the test has to say no to each
    ("the clock stays free in DSi mode", 0, "return (l == OptCpu || (l == OptVram && says.half)) && dsiMode();", "return l == OptVram && says.half && dsiMode();"),
    ("a DS game goes into DSi mode with a 1", 0, "!value ? 0 : says.homebrew || says.half ? 1 : 2;", "!value ? 0 : 1;"),
    ("the wish it was read with is lost", 0, "if (counts(l, old.v[l]) == value) return old.v[l];", ""),
    ("the same as for all games is kept as a wish", 0, "return value == shared(l) ? l == OptLanguage ? -2 : -1 : value;", "return value;"),
    ("it saves what nobody has changed", 0, "return old.stand() || keep()", "return keep()"),
    ("a refused save leaves the new values on the page", 0, "now.take(); old.put(); return false;", "now.take(); return false;"),
    ("a second refusal is not said", 0, "if (!keep()) return TileGo::instead(notSaved());", "keep();"),
    ("Reset is there with nothing changed", 1, "if (changed()) to.does", "if (true) to.does"),
    ("the missing button is not looked for", 1, "if (!(there >> k & 1)) return k;", "if (!(there >> k & 1)) return -1;"),
)
def run(d, name, texts):
    p = d / name; (p / "pages").mkdir(parents=True); (p / "pages/pageOptions.cpp").write_text(texts[0]); (p / "pages/pageButtons.cpp").write_text(texts[1])
    for h in ("pages/pageOptions.h", "pages/pageWords.h", "language.h", "language.inl", "perGameSettings.h"): (p / h).write_text((A / h).read_text())
    c = subprocess.run([os.environ.get("CXX", "c++"), "-std=gnu++17", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-unused-variable", "-Wno-unused-function", "-fno-exceptions", "-fno-rtti", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                        "-I", p, "-I", HERE / "tile_page", "-I", R / "universal/include", HERE / "page_options/test.cpp", "-o", p / "t"], capture_output=True, text=True)
    if c.returncode: return None, c.stderr[-3000:]
    r = subprocess.run([p / "t"], capture_output=True, text=True, timeout=60); return r.returncode, r.stdout + r.stderr[-1500:]
with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(2) as pool:
    d = Path(t); jobs = [pool.submit(run, d, "right", (options, buttons))]
    for i, (name, f, old, new) in enumerate(CONTROLS):
        texts = [options, buttons]
        if texts[f].count(old) != 1: sys.exit("FAIL: control, not there once: " + name)
        texts[f] = texts[f].replace(old, new); jobs.append(pool.submit(run, d, "control%d" % i, texts))
    code, out = jobs[0].result(); print(out, end="")
    if code != 0: sys.exit("FAIL")
    for (name, *_), j in zip(CONTROLS, jobs[1:]):
        code, out = j.result()
        if code != 1 or "FAILED" not in out: sys.exit("FAIL: control not caught: " + name + "\n" + out)
    print("PASS, and %d of %d controls caught" % (len(CONTROLS), len(CONTROLS)))
