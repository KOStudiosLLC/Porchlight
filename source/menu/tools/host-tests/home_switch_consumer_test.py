#!/usr/bin/env python3
"""Home's Switch, the menu's side: the request is read, consumed once, and launched
through the menu's own launch path.

Home closes the paused game and reboots with a request in the reboot area:
bit 5 of the word at 0x02000000 and a 256-byte record at 0x02000100
(home_switch.h, nds-bootstrap's own header copied byte for byte). The menu
(romsel_dsimenutheme/arm9/source/homeSwitch*.{h,cpp}) takes it first thing in
dsiMenuTheme(), clears it whatever it holds, and launches the target through
the browse loop's own launch commit.

  1. behaviour: home_switch_consumer_test.cpp runs the real rules
     (homeSwitchRules.h) - once-only consumption, no bit 5 = untouched, 14
     kinds of damaged record, the stale / missing / changed decisions, paths;
  2. the ABI: home_switch.h is the producer's file (pinned sha256), so the two
     sides cannot drift apart silently;
  3. structure: the take is the first statement of dsiMenuTheme(); the Home
     guest build never touches that memory; no key is read before the launch
     and the launch goes through prepareGameLaunch() and the Startup block;
     "Now Loading" stays off while the page is hidden; a launch-check dialog
     reveals the menu.

Then it breaks each rule on purpose in a temporary copy and requires the check
that guards it to fail (7 negative controls). Runs from the repository root or
an export of it (no .git, nothing outside the tree); needs a C++17 compiler.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "romsel_dsimenutheme/arm9/source"
INC = ROOT / "romsel_dsimenutheme/arm9/include"
TEST = ROOT / "tools/host-tests/home_switch_consumer_test.cpp"
# nds-bootstrap home-power 9e35c15 / home-snap: retail/common/include/home_switch.h
ABI_SHA256 = "eab7531f2b4c31f0a16b83c9aee06f39cc6a7fdd7a78c9b879da76c334aaf6b3"

failures = []


def check(ok, what):
    print(("PASS: " if ok else "FAIL: ") + what)
    if not ok:
        failures.append(what)
    return ok


def compiler():
    for c in (os.environ.get("CXX"), "clang++", "c++", "g++"):
        if c and shutil.which(c):
            return c
    sys.exit("FAIL: no C++ compiler (set CXX)")


CXX = compiler()


def run_rules(src_dir, out_dir, quiet=False):
    """Build the behaviour test against the rules in src_dir; True if it passes."""
    exe = Path(out_dir) / "home_switch_consumer_test"
    base = [CXX, "-std=c++17", "-g", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
            "-I", str(src_dir), "-I", str(INC), "-o", str(exe), str(TEST)]
    san = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    b = subprocess.run(base[:1] + san + base[1:], capture_output=True, text=True)
    if b.returncode != 0:
        b = subprocess.run(base, capture_output=True, text=True)
    if b.returncode != 0:
        if not quiet:
            print(b.stderr)
        return False
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    if not quiet:
        sys.stdout.write(r.stdout)
    return r.returncode == 0


def strip_comments(code):
    code = re.sub(r"/\*.*?\*/", "", code, flags=re.S)
    return re.sub(r"//[^\n]*", "", code)


def function_body(code, signature):
    i = code.find(signature)
    if i < 0:
        return ""
    i = code.find("{", i)
    depth = 0
    for j in range(i, len(code)):
        depth += {"{": 1, "}": -1}.get(code[j], 0)
        if depth == 0:
            return code[i + 1:j]
    return ""


def outside_guest_guard(code):
    """The lines of a source that a Home build compiles too: all but those in an #ifndef HOME_GUEST's first part."""
    kept, stack = [], []
    for line in code.split("\n"):
        d = re.match(r"\s*#\s*(ifndef|ifdef|if|elif|else|endif)\b\s*(.*)", line)
        if not d:
            if not any(stack):
                kept.append(line)
        elif d.group(1) in ("ifndef", "ifdef", "if"):
            stack.append(d.group(1) == "ifndef" and d.group(2).strip() == "HOME_GUEST")
        elif d.group(1) == "endif":
            stack.pop()
        else:
            stack[-1] = False
    return "\n".join(kept)


def structure(src):
    """The structural rules on a source folder (the real one or a broken copy)."""
    main = strip_comments((src / "main.cpp").read_text(errors="replace"))
    fb = strip_comments((src / "fileBrowse.cpp").read_text(errors="replace"))
    hs = (src / "homeSwitch.cpp").read_text(errors="replace")
    res = {}
    body = function_body(main, "int dsiMenuTheme(void)")
    first = body.strip().split(";")[0].strip()
    res["capture_first"] = first == "homeSwitchCapture()"
    cap = function_body(strip_comments(hs), "void homeSwitchCapture()")
    res["guest_untouched"] = bool(re.search(r"#ifndef\s+HOME_GUEST\s+taken\s*=\s*HomeSwitch::take\(", cap)) \
        and not re.search(r"RebootAreaBase|0x0?2000000\b", outside_guest_guard(strip_comments(hs)))
    res["no_keys_before_launch"] = bool(re.search(
        r"do\s*\{\s*if\s*\(switchLaunch\)\s*\{\s*pressed\s*=\s*held\s*=\s*0;\s*break;\s*\}", fb))
    commit = re.search(r"if\s*\(switchLaunch\)\s*\{\s*switchLaunch\s*=\s*false;(.*?)\n\t\t\t\}", fb, re.S)
    c = commit.group(1) if commit else ""
    res["normal_launch_path"] = ("prepareGameLaunch({})" in c and "cartridgePlay = true" in c
                                 and "pressed = held = KEY_A" in c and "homeSwitchFinish(" in c)
    asks = function_body(strip_comments(hs), "bool homeSwitchAsks()")
    res["asks_over_the_row"] = (c.find("homeSwitchChecks()") != -1 and c.find("homeSwitchChecks()") < c.find("prepareGameLaunch({})")
                                and "if (!checks || !pending || !hidden) return false;" in asks and "then = HOME_THEN_START" in asks)
    nl = function_body(fb, "static void displayNowLoading(bool force)")
    res["no_now_loading"] = "homeSwitchMenuHidden()" in nl.split(";")[0]
    bg = function_body(main, "void bgOperations(bool waitFrame, bool yieldToNavInput)")
    res["dialog_reveals"] = bool(re.search(r"if\s*\(showdialogbox\s*&&\s*homeSwitchMenuHidden\(\)\)\s*\{\s*homeSwitchRevealMenu\(\);", bg))
    return res


STRUCT_TEXT = {
    "capture_first": "the request is taken by the first statement of dsiMenuTheme(), before settings, log or card",
    "guest_untouched": "the Home guest build never reads or clears 0x02000000 (the paused game's memory there)",
    "no_keys_before_launch": "no key is read before the switch launch (a press cannot move the cursor off the target)",
    "normal_launch_path": "the launch runs prepareGameLaunch() and commits through the Startup block, like a Details launch",
    "asks_over_the_row": "a question of the launch checks, and no other page, waits for the menu that opens at the game",
    "no_now_loading": "'Now Loading' stays off while the switch keeps the page hidden",
    "dialog_reveals": "a launch-check dialog reveals the hidden menu first",
}


def main():
    tmp = Path(tempfile.mkdtemp(prefix="home-switch-consumer."))
    try:
        check(run_rules(SRC, tmp), "behaviour: the real homeSwitchRules.h passes every case")
        abi = hashlib.sha256((INC / "home_switch.h").read_bytes()).hexdigest()
        check(abi == ABI_SHA256, "home_switch.h is nds-bootstrap's record ABI, byte for byte (sha256 %s)" % abi[:16])
        s = structure(SRC)
        for k, what in STRUCT_TEXT.items():
            check(s[k], what)

        print("-- negative controls: each broken copy must fail --")
        rules = (SRC / "homeSwitchRules.h").read_text()
        breaks = [
            ("the record's magic is not cleared", "memcpy(area + RecordOffset + offsetof(HomeSwitchRequest, magic), &cleared, 4);", ""),
            ("bit 5 is not cleared", "    memcpy(area, &word, 4);\n    HomeSwitchRequest r;", "    HomeSwitchRequest r;"),
            ("no stale check", "if (f.lastLaunchKnown && memcmp(f.lastLaunchGameCode, t.activeGameCode, 4) != 0) return Outcome::Stale;", ""),
            ("'RSET' not required", "if (rset != Rset || !(word & HOME_SWITCH_BOOT_BIT)) return t;", "if (!(word & HOME_SWITCH_BOOT_BIT)) return t;"),
        ]
        for n, (what, a, b) in enumerate(breaks):
            d = tmp / ("rules%d" % n)
            d.mkdir()
            if a not in rules:
                check(False, "control '%s' could not be applied (source changed?)" % what)
                continue
            (d / "homeSwitchRules.h").write_text(rules.replace(a, b, 1))
            check(not run_rules(d, d, quiet=True), "control: %s -> the behaviour test fails" % what)

        struct_breaks = [
            ("main.cpp", "capture_first", "the take moved after loadSettings()",
             lambda t: t.replace("\thomeSwitchCapture(); // before anything can write the reboot area (homeSwitch.h)\n", "", 1)
                        .replace("\tms().loadSettings();\n", "\tms().loadSettings();\n\thomeSwitchCapture();\n", 1) if "\thomeSwitchCapture(); // before" in t else t),
            ("homeSwitch.cpp", "guest_untouched", "the guest guard removed",
             lambda t: re.sub(r"#ifndef HOME_GUEST\n((?:\t//[^\n]*\n)*\ttaken = HomeSwitch::take\()", r"#if 1\n\1", t, count=1)),
            ("homeSwitch.cpp", "guest_untouched", "one look at the reboot area behind the guard's end",
             lambda t: re.sub(r"(\tclosed = [^\n]*RebootAreaBase\);\n)#endif\n", r"#endif\n\1", t, count=1)),
            ("fileBrowse.cpp", "no_keys_before_launch", "keys read before the switch launch",
             lambda t: t.replace("if (switchLaunch) { pressed = held = 0; break; }", "", 1)),
        ]
        for n, (fname, key, what, mutate) in enumerate(struct_breaks):
            d = tmp / ("src%d-%s" % (n, key))
            d.mkdir()
            for f in ("main.cpp", "fileBrowse.cpp", "homeSwitch.cpp"):
                shutil.copy(SRC / f, d / f)
            orig = (d / fname).read_text(errors="replace")
            broken = mutate(orig)
            if broken == orig:
                check(False, "control '%s' could not be applied (source changed?)" % what)
                continue
            (d / fname).write_text(broken)
            check(not structure(d)[key], "control: %s -> '%s' fails" % (what, key))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED: %d" % len(failures) if failures else "ALL PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
