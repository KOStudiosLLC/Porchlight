#!/usr/bin/env python3
"""A press on the Details screen (or the open case) is never lost to a long
loop iteration: the modal's edge keys are sampled at VBlank.

lane/lost-press (2026-09-23). On the Persona 5 theme an A on the Details
screen sometimes did nothing. The frame-exact rig showed why, on every theme:
gameOverview.cpp reads the pad once per iteration with scanKeys()/keysDown(),
and once a second the theme music's card refill makes an iteration of seven or
eight frames; a press that began and ended inside it was seen by nobody (the
key catcher is handed over at the modal's entry). Persona was only the phase.

Two halves, both held here:

  1. behaviour: tools/host-tests/nav_modal_buttons_test.cpp, the real
     NavKeyLatch (navInput.h) driven through the Details loop's read on the
     rig's own measured timeline (every read frame and every VBlank the ISR
     missed, from an instrumented run): every press of two frames or more is
     delivered exactly once, at the modal's next read, within 7 frames; a
     one-frame tap is lost only on the one ISR-blind frame a second; a key
     held at entry is not a press; a nested loop's press is not delivered
     again. Three negative controls inside: the old read loses presses, a
     latch without VBlank sampling loses the same ones, a re-arm without the
     disarm delivers a nested loop's press twice.
  2. structure: navInput.cpp samples the modal latch in navInputVBlank();
     gameOverview.cpp arms it at entry, takes its edges at the read in place
     of keysDown()'s for the edge keys, re-arms after every nested loop that
     scans the pad itself (the launch, the manual reader, the cover, per-game
     settings) and ends it after the loop.

Then it restores the bug in a temporary copy (the old read line) and drops a
re-arm in another, and requires the structural check to fail each time. Runs
from the repository root (or an export of it); needs a C++ compiler and
nothing outside the tree.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
OVERVIEW = SRC / "gameOverview.cpp"
NAVINPUT = SRC / "navInput.cpp"
NAVINPUT_H = SRC / "navInput.h"
MODEL = ROOT / "tools" / "host-tests" / "nav_modal_buttons_test.cpp"

failures = []


def check(ok, what):
    print(("PASS: " if ok else "FAIL: ") + what)
    if not ok:
        failures.append(what)
    return ok


def strip_comments(code):
    out, i, n = [], 0, len(code)
    while i < n:
        c = code[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and code[j] != c:
                j += 2 if code[j] == '\\' else 1
            out.append(code[i:j + 1]); i = j + 1
        elif code.startswith("//", i):
            j = code.find("\n", i); i = n if j < 0 else j
        elif code.startswith("/*", i):
            j = code.find("*/", i); i = n if j < 0 else j + 2
        else:
            out.append(c); i += 1
    return "".join(out)


def structure(overview, navinput, navinput_h):
    """The wiring, as a list of (ok, what). Pure: it reads the given texts."""
    ov = strip_comments(overview)
    ni = strip_comments(navinput)
    nh = strip_comments(navinput_h)
    r = []
    r.append(("navModalButtonsBegin" in nh and "navModalButtonsTake" in nh and "navModalButtonsEnd" in nh,
              "navInput.h declares navModalButtonsBegin/Take/End"))
    vb = ni[ni.find("void navInputVBlank()"):]
    vb = vb[:vb.find("\n}")]
    r.append(("modalButtons.sample(keys)" in vb, "navInputVBlank() samples the modal latch every VBlank"))
    r.append((re.search(r"navModalButtonsTake\(\)\s*\{[^}]*enterCriticalSection[^}]*modalButtons\.take\(readPad\(\)\)", ni) is not None,
              "navModalButtonsTake() takes and re-samples inside one critical section"))
    r.append((re.search(r"navModalButtonsBegin\(unsigned mask, unsigned already\)\s*\{[^}]*modalButtons\.disarm\(\);[^}]*modalButtons\.arm\(mask, readPad\(\)\)", ni) is not None,
              "navModalButtonsBegin() disarms (drops what a nested loop consumed) then arms on the live pad"))
    # The modal can live behind the cold-page gate; inspect the loop's actual
    # function, not the resident wrapper that follows it in that build.
    start = ov.find("bool gameOverviewPage(")
    if start < 0:
        start = ov.find("bool gameOverview(")
    body = ov[start:] if start >= 0 else ""
    loop = body.find("for (;;) {")
    r.append((loop > 0 and "navModalButtonsBegin(modalEdgeKeys, pressedBehind)" in body[:loop] and "navKeyCatcherResync()" in body[:loop],
              "gameOverview arms the modal latch at entry, after handing the catcher over"))
    r.append((re.search(r"modalEdgeKeys\s*=\s*KEY_A\s*\|\s*KEY_B\s*\|\s*KEY_X\s*\|\s*KEY_Y\s*\|\s*KEY_LEFT\s*\|\s*KEY_RIGHT", body) is not None,
              "the modal's edge keys are A, B, X, Y, LEFT and RIGHT (every key the loop acts on by its edge)"))
    read = re.search(r"const unsigned edges = navModalButtonsTake\(\);\s*const unsigned down = \(\(keysDown\(\) & ~modalEdgeKeys\) \| edges\) & ~decided", body)
    r.append((read is not None, "the loop's read takes the edge keys from the latch, not from keysDown() (the old line is gone)"))
    r.append((re.search(r"const unsigned down = keysDown\(\) & ~decided", body) is None, "the old read line (keysDown() alone) is not in gameOverview"))
    for nested in ("gameLaunchRun(", "gameManualInspect(", "gameCoverInspect(", "perGameSettings("):
        at = body.find(nested)
        ok = at > 0 and "navModalButtonsBegin(modalEdgeKeys)" in body[at:at + 400]
        r.append((ok, "a fresh Begin follows %s so what that loop consumed is not delivered again" % nested.rstrip("(")))
    end = body.find("navModalButtonsEnd()")
    r.append((end > loop > 0, "navModalButtonsEnd() follows the loop"))
    return r


def behaviour():
    cxx = shutil.which("c++") or shutil.which("clang++") or shutil.which("g++")
    if not cxx:
        return check(False, "a C++ compiler (c++, clang++ or g++) is on PATH")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "nav_modal_buttons_test")
        cc = subprocess.run([cxx, "-std=gnu++17", "-Wall", "-O2", "-I", str(SRC), str(MODEL), "-o", exe],
                            capture_output=True, text=True)
        if not check(cc.returncode == 0, "nav_modal_buttons_test.cpp compiles against the real navInput.h"):
            print(cc.stderr[-2000:])
            return False
        run = subprocess.run([exe], capture_output=True, text=True)
        lines = run.stdout.splitlines()
        passes = sum(1 for l in lines if l.startswith("PASS"))
        fails = [l for l in lines if l.startswith("FAIL")]
        for l in fails:
            print("  " + l)
        check(run.returncode == 0 and not fails and passes >= 30 and "ALL PASS" in run.stdout,
              "behaviour: the model's rule holds on the rig's measured timeline (%d checks, %d failed)" % (passes, len(fails)))
        return run.returncode == 0


def main():
    print("nav_modal_buttons_test: " + str(ROOT))
    behaviour()
    ov, ni, nh = OVERVIEW.read_text(), NAVINPUT.read_text(), NAVINPUT_H.read_text()
    for ok, what in structure(ov, ni, nh):
        check(ok, "structure: " + what)

    # Negative controls: the bug restored, and one re-arm dropped.
    bug = ov.replace("const unsigned edges = navModalButtonsTake();\n        const unsigned down = ((keysDown() & ~modalEdgeKeys) | edges) & ~decided",
                     "const unsigned down = keysDown() & ~decided")
    check(bug != ov and any(not ok for ok, _ in structure(bug, ni, nh)),
          "negative control: the old read line restored in a copy of gameOverview.cpp fails the structural check")
    at = ov.find("perGameSettings(filename, found, checked);")
    dropped = ov[:at] + ov[at:].replace("navModalButtonsBegin(modalEdgeKeys);", "", 1)
    check(dropped != ov and any(not ok for ok, _ in structure(dropped, ni, nh)),
          "negative control: the re-arm after perGameSettings dropped in a copy fails the structural check")
    novb = ni.replace("modalButtons.sample(keys);", "")
    check(novb != ni and any(not ok for ok, _ in structure(ov, novb, nh)),
          "negative control: the VBlank sample dropped in a copy of navInput.cpp fails the structural check")

    if failures:
        print("FAILED: %d" % len(failures))
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("ALL PASS")


if __name__ == "__main__":
    main()
