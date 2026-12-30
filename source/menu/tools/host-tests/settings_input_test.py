#!/usr/bin/env python3
"""The Settings app's two input rules: build, run, and prove the test can fail.

  python3 tools/host-tests/settings_input_test.py [--only NAME] [--keep] [--verbose]

C21: the Settings app's macro-mode screen swap is SELECT's TAP - release,
clean (a volume or brightness event while held uses it up, with the 2-frame
grace for a late report), within the 30-frame limit. The old code swapped on
SELECT's press, so the console's SELECT+volume brightness swapped the screens
too (COLLISIONS.md C21).

C8: the in-game hotkey setters refuse a chord that contains or sits inside
another live game shortcut and say which one (COLLISIONS.md C8). The old code
stored any 2+ keys held 1 s.

Both rules live in universal/include/common/settingsInput.h, on top of the
menu's own arbiter and table (navInputArbiter.h, navShortcutTable.h); the
settings ARM9 build and this test compile the same sources.

1. The test: tools/host-tests/settings_input_test.cpp, -Wall -Wextra -Werror
   with the address and undefined-behaviour sanitizers. It must print
   "0 failures" and exit 0.
2. Negative controls: each breaks ONE rule in a scratch copy of the header -
   most of them reproduce today's shipped behaviour - and must make the named
   family FAIL. A control that still passes fails this run.

Writes only into a temporary directory. Exit 0 only if everything passed.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
COMMON = ROOT / "universal" / "include" / "common"
SOURCES = {
    "navInputArbiter.h": COMMON / "navInputArbiter.h",
    "navShortcutTable.h": COMMON / "navShortcutTable.h",
    "settingsInput.h": COMMON / "settingsInput.h",
    "settings_input_test.cpp": HERE / "settings_input_test.cpp",
}

# name, file, old text (must occur exactly once), new text, tags that must FAIL, what it models
CONTROLS = [
    ("NC-C21-acts-on-press", "settingsInput.h",
     "        arb_.step(held, events, 0, frame);\n"
     "        NavArb::Intent it;\n"
     "        bool swap = false;\n"
     "        while (arb_.take(it))\n"
     "            if (it.action == NavArb::ActAppScreenSwap) swap = true;\n"
     "        return swap;\n",
     "        static uint32_t prevHeld = 0;   // neg: today's settingsgui.cpp:29\n"
     "        const bool pressSwap = (held & NavArb::KSelect) && !(prevHeld & NavArb::KSelect);\n"
     "        prevHeld = held;\n"
     "        arb_.step(held, events, 0, frame);\n"
     "        NavArb::Intent it;\n"
     "        while (arb_.take(it)) (void)it;\n"
     "        return pressSwap;\n",
     ["C21"], "the old Settings: SELECT swaps the screens on its press, brightness or not"),
    ("NC-C21-events-ignored", "settingsInput.h",
     "        arb_.step(held, events, 0, frame);",
     "        arb_.step(held, events * 0u, 0, frame);   // neg: the console's events never reach the tap",
     ["C21"], "SELECT+volume in Settings: the brightness report exists but the tap ignores it, and the screens still swap"),
    ("NC-C8-accepts-anything", "settingsInput.h",
     "    keys &= NavArb::Physical;\n"
     "    if (NavArb::popcount(keys & NavArb::Buttons) < 2) return -2; // too few buttons\n",
     "    keys &= NavArb::Physical; (void)rows; (void)n; (void)self; (void)cond; (void)keys;\n"
     "    return -1;   // neg: today's setter stores any 2+ keys held 1 s\n",
     ["C8"], "the old setter: L+R or START+SELECT is stored and every L+R in a game opens Home"),
    ("NC-C8-stylus-counts", "settingsInput.h",
     "    if (NavArb::popcount(keys & NavArb::Buttons) < 2) return -2; // too few buttons\n",
     "",
     ["C8"], "a stylus plus one button stored as a 'two key' game hotkey"),
]


def compiler():
    for cxx in ("clang++", "g++"):
        if shutil.which(cxx):
            return cxx
    raise SystemExit("FAIL: no C++ compiler (clang++ or g++) on PATH")


def build(cxx, src_dir, out):
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "-fno-omit-frame-pointer"]
    if cxx == "clang++":
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
    cmd = [cxx, *flags, "-I", str(src_dir), str(src_dir / "settings_input_test.cpp"), "-o", str(out)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    return p.returncode == 0, p.stderr


def run(binary):
    p = subprocess.run([str(binary)], capture_output=True, text=True, timeout=300)
    return p.returncode, p.stdout + p.stderr


def stage(dest):
    dest.mkdir(parents=True, exist_ok=True)
    for name, path in SOURCES.items():
        if not path.is_file():
            raise SystemExit("FAIL: %s is missing" % path.relative_to(ROOT))
        shutil.copy(path, dest / name)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", help="run only this negative control")
    ap.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1), help="controls built at once")
    ap.add_argument("--keep", action="store_true", help="keep the scratch directory")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()
    cxx = compiler()
    scratch = Path(tempfile.mkdtemp(prefix="settings-input-"))
    ok = True
    try:
        real = scratch / "real"
        stage(real)
        if not args.only:
            good, err = build(cxx, real, real / "test")
            if not good:
                print(err)
                raise SystemExit("FAIL: the test does not build")
            code, out = run(real / "test")
            if args.verbose or code:
                print(out)
            else:
                print("\n".join(l for l in out.splitlines() if l.startswith(("PASS:", "settings input:"))))
            print("\n".join(l for l in out.splitlines() if l.startswith("SUMMARY:")))
            if code != 0 or not re.search(r"^SUMMARY: \d+ checks, 0 failures$", out, re.M):
                print("FAIL: the test failed on the real header")
                ok = False
            else:
                print("PASS: the real header and table (%s)" % cxx)

        chosen = [c for c in CONTROLS if not args.only or c[0] == args.only]
        if args.only and not chosen:
            raise SystemExit("FAIL: no negative control named %s" % args.only)

        def control(spec):
            """One broken copy: (caught, report lines)."""
            name, fname, old, new, tags, what = spec
            work = scratch / name
            stage(work)
            text = (work / fname).read_text()
            n = text.count(old)
            if n != 1:
                return False, ["FAIL: %s: the mutation's text occurs %d times in %s (must be once)" % (name, n, fname)]
            (work / fname).write_text(text.replace(old, new))
            good, err = build(cxx, work, work / "test")
            if not good:
                return False, ["FAIL: %s does not build:\n%s" % (name, err[:2000])]
            code, out = run(work / "test")
            failed_tags = set(re.findall(r"^FAIL: \[([A-Za-z0-9-]+)\]", out, re.M))
            missing = [t for t in tags if t not in failed_tags]
            if code == 0 or missing:
                lines = ["FAIL: %s (%s) was not caught: exit %d, failing families %s, expected %s"
                         % (name, what, code, sorted(failed_tags) or "none", tags)]
                if args.verbose:
                    lines.append(out)
                return False, lines
            return True, ["PASS: %s caught by %s  (%s)" % (name, ", ".join(sorted(failed_tags)), what)]

        with ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
            results = list(pool.map(control, chosen))
        caught = 0
        for good, lines in results:
            caught += good
            print("\n".join(lines))
        print("negative controls: %d of %d caught" % (caught, len(chosen)))
        if caught != len(chosen):
            ok = False
    finally:
        if args.keep:
            print("scratch: %s" % scratch)
        else:
            shutil.rmtree(scratch, ignore_errors=True)
    if not ok:
        print("FAIL: settings input tests")
        sys.exit(1)
    print("PASS: settings input tests")


if __name__ == "__main__":
    main()
