#!/usr/bin/env python3
"""A short press inside a long browse pass is never lost to the idle tail.

lane/browse-lost-press (2026-09-23). The browse loop scans the pad once per
iteration, and once a second the theme music's card refill makes one iteration
7-8 frames long (the rig lost 2/60 four-frame Y taps on Browse, Cinnamoroll). A complete press that began and
ended inside it was seen by nobody: `keysDown()` had already been read before
it, and the next `keysDown()` comes after it. The key catcher (NavKeyCatcher)
is armed across the whole browse state machine to cover exactly this span, but
only for the keys its mask names. Commit 86b8c45a2 widened that mask from A and
B to also X, Y and START, so a short press of any of them inside a long pass is
banked and delivered on the next take instead of vanishing.

This guard reads the source files (they cannot be built on the host) and checks
the four halves of that fix:

  1. NavCatcherMask contains KEY_A, KEY_B, KEY_X, KEY_Y and KEY_START - the
     catcher samples all five.
  2. NavCatcherViewBound contains KEY_A, KEY_X, KEY_Y and KEY_START but NOT
     KEY_B - B is the back latch; it means "leave the screen I am on" and may
     cross a view change, so it must not be discarded when the page is rebuilt.
  3. navInput.cpp defines `unsigned navKeyCatcherKeys()` returning
     NavCatcherMask, and navInput.h declares it - the browse loop asks the
     catcher which keys it owns rather than hard-coding the set.
  4. fileBrowse.cpp's merge of the catcher's delivery uses navKeyCatcherKeys()
     for BOTH `pressed` and `held`, and no line still merges navCaught with a
     hard-coded `~(KEY_A | KEY_B)` - the old two-key mask is gone.

The constants are parsed tolerantly: whitespace and the order of the OR terms
do not matter. Runs from the repository root as
`python3 tools/host-tests/browse_catcher_keys_test.py`; exits 0 on success and
non-zero with a clear FAIL line otherwise. Standard library only.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
NAVINPUT = SRC / "navInput.cpp"
NAVINPUT_H = SRC / "navInput.h"
FILEBROWSE = SRC / "fileBrowse.cpp"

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


def or_terms(text):
    """The set of identifiers in an OR expression, tolerant of whitespace."""
    return set(re.findall(r"\b[A-Za-z_][A-Za-z0-9_]*\b", text)) & {
        t for t in re.findall(r"\b[A-Za-z_][A-Za-z0-9_]*\b", text)
        if t.startswith("KEY_")
    }


def mask_terms(code, name):
    """The KEY_* terms named in a `name = ... ;` definition, or None."""
    m = re.search(name + r"\s*=\s*(.*?);", code, re.DOTALL)
    if not m:
        return None
    return or_terms(m.group(1))


def main():
    print("browse_catcher_keys_test: " + str(ROOT))

    for path in (NAVINPUT, NAVINPUT_H, FILEBROWSE):
        if not check(path.is_file(), "%s exists" % path.name):
            pass

    ni = strip_comments(NAVINPUT.read_text()) if NAVINPUT.is_file() else ""
    nh = strip_comments(NAVINPUT_H.read_text()) if NAVINPUT_H.is_file() else ""
    fb = strip_comments(FILEBROWSE.read_text()) if FILEBROWSE.is_file() else ""

    # (1) NavCatcherMask contains A, B, X, Y and START.
    mask = mask_terms(ni, "NavCatcherMask")
    want_mask = {"KEY_A", "KEY_B", "KEY_X", "KEY_Y", "KEY_START"}
    check(mask is not None and want_mask <= mask,
          "NavCatcherMask contains KEY_A, KEY_B, KEY_X, KEY_Y and KEY_START")

    # (2) NavCatcherViewBound contains A, X, Y and START but NOT B.
    bound = mask_terms(ni, "NavCatcherViewBound")
    want_bound = {"KEY_A", "KEY_X", "KEY_Y", "KEY_START"}
    check(bound is not None and want_bound <= bound and "KEY_B" not in bound,
          "NavCatcherViewBound contains KEY_A, KEY_X, KEY_Y and KEY_START but not KEY_B")

    # (3) navInput.cpp defines unsigned navKeyCatcherKeys() returning
    #     NavCatcherMask, and navInput.h declares it.
    defn = re.search(r"unsigned\s+navKeyCatcherKeys\s*\(\s*\)\s*\{[^}]*return\s+NavCatcherMask\s*;", ni)
    decl = re.search(r"unsigned\s+navKeyCatcherKeys\s*\(\s*\)\s*;", nh)
    check(defn is not None,
          "navInput.cpp defines unsigned navKeyCatcherKeys() returning NavCatcherMask")
    check(decl is not None,
          "navInput.h declares unsigned navKeyCatcherKeys()")

    # (4) fileBrowse.cpp merges the catcher's delivery with navKeyCatcherKeys()
    #     for both pressed and held, and no line still uses ~(KEY_A | KEY_B).
    pressed_ok = re.search(r"pressed\s*=\s*\(pressed\s*&\s*~navKeyCatcherKeys\(\)\)\s*\|\s*navCaught\s*;", fb) is not None
    held_ok = re.search(r"held\s*=\s*\(held\s*&\s*~navKeyCatcherKeys\(\)\)\s*\|\s*navCaught\s*;", fb) is not None
    check(pressed_ok,
          "fileBrowse.cpp merges the catcher's delivery into `pressed` with navKeyCatcherKeys()")
    check(held_ok,
          "fileBrowse.cpp merges the catcher's delivery into `held` with navKeyCatcherKeys()")
    # Only the lines that merge the catcher's delivery: other code may use A|B.
    stale_hardcoded = any(re.search(r"~\s*\(\s*KEY_A\s*\|\s*KEY_B\s*\)", ln)
                          for ln in fb.splitlines() if "navCaught" in ln)
    check(not stale_hardcoded,
          "no line in fileBrowse.cpp still merges navCaught with a hard-coded ~(KEY_A | KEY_B)")

    if failures:
        print("FAILED: %d" % len(failures))
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("ALL PASS")


if __name__ == "__main__":
    main()
