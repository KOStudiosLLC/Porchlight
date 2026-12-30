#!/usr/bin/env python3
"""The POWER-tap reply is compiled into every release build by default.

the test DSi, 2026-09-23: the accepted reply was never in a card build because no cut
passed the flag - `make MENU_POWER_TAP_REPLY=1` was required and no release
build passed it, so the feature never shipped. It is now ON by default; this
guard keeps it that way.

For each of romsel_dsimenutheme/arm9/Makefile and romsel_dsimenutheme/arm7/Makefile
the test cuts out the block that starts at the line beginning with
`# HUD spec step 7` and ends at the first line that is exactly `endif` AFTER
the line `ifeq ($(MENU_POWER_TAP_REPLY),1)`, writes it into a temporary
makefile followed by an `all:` target that echoes CFLAGS, and runs GNU make
(`make -s -f <tmp>`) with a clean environment (MENU_POWER_TAP_REPLY and
HOME_GUEST dropped from os.environ) plus per-case command-line variables.
It then checks whether the output contains `-DMENU_POWER_TAP_REPLY=1`.

Required results:
  arm9 default                          -> ON
  arm9 HOME_GUEST=1                     -> OFF (Home guest build keeps it off)
  arm9 MENU_POWER_TAP_REPLY=0           -> OFF
  arm9 MENU_POWER_TAP_REPLY=1 HOME_GUEST=1 -> ON (an explicit request wins)
  arm7 default                          -> ON
  arm7 MENU_POWER_TAP_REPLY=0           -> OFF

Runs from the repository root as
`python3 tools/host-tests/power_reply_default_test.py`; exits 0 on success and
non-zero with a clear FAIL line otherwise. Standard library only.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ARM9_MAKEFILE = ROOT / "romsel_dsimenutheme" / "arm9" / "Makefile"
ARM7_MAKEFILE = ROOT / "romsel_dsimenutheme" / "arm7" / "Makefile"

failures = []


def check(ok, what):
    print(("PASS: " if ok else "FAIL: ") + what)
    if not ok:
        failures.append(what)
    return ok


def extract_block(path):
    """Cut out the block from `# HUD spec step 7` to the first `endif` after
    `ifeq ($(MENU_POWER_TAP_REPLY),1)`. Returns the text or None."""
    lines = path.read_text().splitlines()
    start = None
    for i, ln in enumerate(lines):
        if ln.startswith("# HUD spec step 7"):
            start = i
            break
    if start is None:
        return None
    # Find the ifeq line after start
    ifeq_idx = None
    for j in range(start, len(lines)):
        if lines[j].strip() == "ifeq ($(MENU_POWER_TAP_REPLY),1)":
            ifeq_idx = j
            break
    if ifeq_idx is None:
        return None
    # Find the first line that is exactly `endif` after ifeq_idx
    end_idx = None
    for k in range(ifeq_idx + 1, len(lines)):
        if lines[k].strip() == "endif":
            end_idx = k
            break
    if end_idx is None:
        return None
    return "\n".join(lines[start:end_idx + 1]) + "\n"


def run_make(block_text, extra_vars):
    """Write block + all target into a temp makefile, run make, return stdout."""
    tmp_fd, tmp_path = tempfile.mkstemp(suffix=".mk")
    try:
        with os.fdopen(tmp_fd, "w") as f:
            f.write(block_text)
            f.write("all:\n")
            f.write("\t@echo CFLAGS=$(CFLAGS)\n")
        # CFLAGS too: make imports the environment, and an inherited
        # -DMENU_POWER_TAP_REPLY=1 would read as ON whatever the Makefile says.
        env = {k: v for k, v in os.environ.items()
               if k not in ("MENU_POWER_TAP_REPLY", "HOME_GUEST", "CFLAGS")}
        cmd = ["make", "-s", "-f", tmp_path]
        for var in extra_vars:
            cmd.append(var)
        result = subprocess.run(cmd, capture_output=True, text=True, env=env)
        # A make error must not read as OFF (that would pass the OFF cases).
        if result.returncode != 0:
            sys.exit("FAIL: make exited %d on the extracted block:\n%s" % (result.returncode, result.stderr))
        return result.stdout
    finally:
        os.unlink(tmp_path)


def main():
    print("power_reply_default_test: " + str(ROOT))

    cases = [
        (ARM9_MAKEFILE, [], True, "arm9 default"),
        (ARM9_MAKEFILE, ["HOME_GUEST=1"], False, "arm9 HOME_GUEST=1"),
        (ARM9_MAKEFILE, ["MENU_POWER_TAP_REPLY=0"], False, "arm9 MENU_POWER_TAP_REPLY=0"),
        (ARM9_MAKEFILE, ["MENU_POWER_TAP_REPLY=1", "HOME_GUEST=1"], True, "arm9 MENU_POWER_TAP_REPLY=1 HOME_GUEST=1"),
        (ARM7_MAKEFILE, [], True, "arm7 default"),
        (ARM7_MAKEFILE, ["MENU_POWER_TAP_REPLY=0"], False, "arm7 MENU_POWER_TAP_REPLY=0"),
    ]

    for makefile_path, extra_vars, expected_on, label in cases:
        if not check(makefile_path.is_file(), "%s exists" % makefile_path.name):
            continue
        block = extract_block(makefile_path)
        if not check(block is not None, "%s: block extracted" % makefile_path.name):
            continue
        output = run_make(block, extra_vars)
        got_on = "-DMENU_POWER_TAP_REPLY=1" in output
        vars_str = " ".join(extra_vars) if extra_vars else "(none)"
        expected_str = "ON" if expected_on else "OFF"
        got_str = "ON" if got_on else "OFF"
        check(got_on == expected_on,
              "%s [%s]: expected %s, got %s" % (label, vars_str, expected_str, got_str))

    if failures:
        print("FAILED: %d" % len(failures))
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("ALL PASS")


if __name__ == "__main__":
    main()
