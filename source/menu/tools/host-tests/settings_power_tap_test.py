#!/usr/bin/env python3
"""The Settings app answers a POWER tap like the menu (HUD spec 4.8, the port
DECISIONS row 202 waits for). Modelled on power_tap_mailbox_test.py.

  behaviour   tools/host-tests/settings_power_tap_test.cpp, compiled against
              the real shared code (common/powerTapReply.h, the ARM7->ARM9
              mailbox, and common/settingsPowerTap.h, the notice rules): a tap
              posts once and shows one "No game paused" line with the wrong
              sound, cleared after ~2 s or on the next key; a hold powers off
              and is never intercepted; a tap with the lid shut is ignored and
              forgotten; taps that pile up are one notice. The negative
              control inside the model: with Calico's DEFAULT begin handler
              (today's shipped Settings: begin requests the exit) the same tap
              is never answered - the run proves the model catches that.
  ARM7 guard  a source guard on settings/arm7/source/main.c, the same rules
              the menu's own tap path is held to: every line of the tap path
              inside `#if MENU_POWER_TAP_REPLY`; in there mcuIrqSet is only
              ever given begin and tap; nothing names the hold/shutdown or
              battery events, Calico's shutdown/reset calls, the reset
              registers or warm-boot flag, any I2C write, or `exitflag =`;
              the only registers read are 0x80, 0x81, 0x12; exactly two
              handler installs; the I2C-quiet wrappers open and close inside
              the flag; outside the flag no line touches the tap path.
  ARM9 guard  settings/arm9/source/main.cpp: every powerTap/POWER_TAP line is
              behind the flag, and the flag block really calls the service
              and answers with the line and snd_wrong.
  ships ON    both settings Makefiles carry the flag ON by default, evaluated
              with GNU make (the v59e36 lesson: a flag no release build
              passes is a feature that never ships); MENU_POWER_TAP_REPLY=0
              turns it off.
  negative    every time: applies mutations that break each rule and requires
              each to be caught.

Runs from the repository root as `python3 tools/host-tests/settings_power_tap_test.py`.
Standard library only.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
CPP = HERE / "settings_power_tap_test.cpp"
ARM7_MAIN = ROOT / "settings" / "arm7" / "source" / "main.c"
ARM9_MAIN = ROOT / "settings" / "arm9" / "source" / "main.cpp"
ARM7_MAKEFILE = ROOT / "settings" / "arm7" / "Makefile"
ARM9_MAKEFILE = ROOT / "settings" / "arm9" / "Makefile"
HEADER = ROOT / "universal" / "include" / "common" / "powerTapReply.h"
RULES = ROOT / "universal" / "include" / "common" / "settingsPowerTap.h"


def run_behaviour():
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        exe = td / "settings_power_tap"
        r = subprocess.run(["c++", "-O1", "-Wall", "-Werror", "-Wno-unused-function",
                            "-I", str(ROOT / "universal" / "include"), "-o", str(exe), str(CPP)],
                           capture_output=True, text=True)
        if r.returncode:
            print("  FAIL: the behaviour model does not compile:\n" + r.stderr)
            return False
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        print("behaviour: " + r.stdout.strip().replace("\n", "\nbehaviour: "))
        return r.returncode == 0


# ------------------------------------------------------------------ guards
FORBIDDEN = [
    (r"MCU_IRQ_PWRBTN_SHUTDOWN", "names the hold (shutdown) event"),
    (r"MCU_IRQ_BATTERY_EMPTY", "names the battery-empty event"),
    (r"\bmcuIssueShutdown\b", "calls Calico's shutdown"),
    (r"\bmcuIssueReset\b", "calls Calico's reset"),
    (r"\bpmicIssueShutdown\b", "calls the PMIC shutdown"),
    (r"\bpmPrepareToReset\b", "requests a reset"),
    (r"\b(my_)?i2cWriteRegister8?\b", "writes an I2C register"),
    (r"McuReg_DoReset|\b0x11\b", "names the chip's reset register"),
    (r"\bMcuReg_WarmbootFlag\b", "names the warm-boot flag"),
    (r"\bsetPowerButtonCB\b|\bexitflag\s*=", "changes how Settings leaves"),
]
ALLOWED_READS = {"McuReg_PwrBtnTapDelay", "McuReg_PwrBtnHoldDelay", "McuReg_Config"}
# The one power-chip handler allowed outside the flag (C6, the pill's end bump):
# exactly this line, at most once - the menu's power_tap_mailbox_test rule.
VOLUME_BUTTON_INSTALL = "mcuIrqSet(MCU_IRQ_VOLBTN, volumeButtonOnPress);"


def flag_blocks(text):
    """-> (lines inside `#if MENU_POWER_TAP_REPLY`, lines outside). Same
    shape as power_tap_mailbox_test.py: an #else of a flag block is outside."""
    inside, outside = [], []
    stack = []
    for n, line in enumerate(text.splitlines(keepends=True), 1):
        s = line.strip()
        if re.match(r"#\s*if\s+MENU_POWER_TAP_REPLY\b", s):
            stack.append("flag-on")
            continue
        if re.match(r"#\s*if(n?def)?\b", s):
            stack.append("other")
        elif re.match(r"#\s*else\b", s) and stack and stack[-1] in ("flag-on", "flag-off"):
            stack[-1] = "flag-off"
            continue
        elif re.match(r"#\s*endif\b", s):
            if stack and stack[-1] in ("flag-on", "flag-off"):
                stack.pop()
                continue
            if stack:
                stack.pop()
        if "flag-on" in stack:
            inside.append((n, line))
        else:
            outside.append((n, line))
    if stack:
        raise SystemExit("unbalanced #if in " + ARM7_MAIN.name)
    return inside, outside


def guard_arm7(text):
    problems = []
    inside, outside = flag_blocks(text)
    code_inside = [(n, re.sub(r"//.*", "", l)) for n, l in inside]
    for n, line in code_inside:
        for pat, what in FORBIDDEN:
            if re.search(pat, line):
                problems.append(f"arm7 main.c:{n} (flag on) {what}: {line.strip()}")
        for m in re.finditer(r"mcuIrqSet\s*\(\s*([^,]+),", line):
            if m.group(1).strip() not in ("MCU_IRQ_PWRBTN_BEGIN", "MCU_IRQ_PWRBTN_RESET"):
                problems.append(f"arm7 main.c:{n} replaces a handler other than begin/tap: {m.group(1).strip()}")
        for m in re.finditer(r"i2cReadRegister\s*\(\s*I2C_PM\s*,\s*(\w+)\s*\)", line):
            if m.group(1) not in ALLOWED_READS:
                problems.append(f"arm7 main.c:{n} reads a register other than 0x80/0x81/0x12: {m.group(1)}")
    installs = [n for n, l in code_inside if re.search(r"mcuIrqSet\s*\(", l)]
    if len(installs) != 2:
        problems.append(f"expected exactly two handler installs (begin, tap) in the flag, found {len(installs)}")
    if not any(re.search(r"powerTapInstall\s*\(\s*\)", l) for _, l in code_inside):
        problems.append("the flag never installs the handlers behind the flag")
    if not any(re.search(r"powerTapService\s*\(\s*\)", l) for _, l in code_inside):
        problems.append("the main loop never services the tap path behind the flag")
    # The one power-chip handler outside the flag: the volume buttons (C6, the
    # pill's end bump, ported to the Settings ARM7 by lane/settings-volend).
    # Exactly this line, at most once; any other install outside the flag, or
    # this one naming another event, is still a failure - the same rule the
    # menu's power_tap_mailbox_test applies to romsel_dsimenutheme/arm7.
    if sum(l.count(VOLUME_BUTTON_INSTALL) for _, l in outside) > 1:
        problems.append("the volume-button handler is installed more than once")
    for n, line in outside:
        code = re.sub(r"//.*", "", line).replace(VOLUME_BUTTON_INSTALL, "", 1)
        if re.search(r"powerTap|POWER_TAP|mcuIrqSet|McuReg_PwrBtn", code):
            problems.append(f"arm7 main.c:{n} touches the power chip or the tap path outside the flag: {line.strip()}")
    opened = sum(l.count("{") - l.count("}") for _, l in code_inside)
    if opened != 0:
        problems.append(f"the flag blocks leave {opened:+d} braces open with the flag on")
    return problems


def guard_arm9(text):
    problems = []
    inside, outside = flag_blocks(text)
    for n, line in outside:
        code = re.sub(r"//.*", "", line)
        if re.search(r"powerTap|POWER_TAP|settingsPowerTap|No game paused", code):
            problems.append(f"arm9 main.cpp:{n} reaches the tap reply outside the flag: {line.strip()}")
    joined = "".join(l for _, l in inside)
    for pat, what in ((r"settingsPowerTapService\s*\(", "the per-frame service"),
                      (r"pxiSetHandler\s*\(\s*\(PxiChannel\)\s*POWER_TAP_PXI_CHANNEL", "the User5 receiver"),
                      (r"snd_wrong", "the wrong sound"),
                      (r"No game paused", "the line")):
        if not re.search(pat, joined):
            problems.append(f"the flag block has no {what}")
    return problems


def guard_makefile(path):
    problems = []
    text = path.read_text()
    on = re.findall(r"-DMENU_POWER_TAP_REPLY=1", text)
    if len(on) != 1 or not re.search(
            r"MENU_POWER_TAP_REPLY \?= 1\n(?:.+\n)*?ifeq \(\$\(MENU_POWER_TAP_REPLY\),1\)\s*\nCFLAGS \+= -DMENU_POWER_TAP_REPLY=1\s*\nendif", text):
        problems.append(f"{path.parent.name}/Makefile: the flag is not `?= 1` with the exact ifeq/CFLAGS/endif block")
    return problems


def make_evaluates_on(makefile, extra_vars):
    """Evaluate the flag block with GNU make, like power_reply_default_test."""
    lines = makefile.read_text().splitlines()
    start = next((i for i, ln in enumerate(lines) if ln.startswith("# HUD spec 4.8")), None)
    if start is None:
        return None
    ifeq = next((j for j in range(start, len(lines)) if lines[j].strip() == "ifeq ($(MENU_POWER_TAP_REPLY),1)"), None)
    if ifeq is None:
        return None
    end = next((k for k in range(ifeq + 1, len(lines)) if lines[k].strip() == "endif"), None)
    if end is None:
        return None
    block = "\n".join(lines[start:end + 1]) + "\nCFLAGS_UNUSED :=\nall:\n\t@echo $(CFLAGS)\n"
    with tempfile.NamedTemporaryFile("w", suffix=".mk", delete=False) as f:
        f.write(block)
        tmp = f.name
    try:
        env = {k: v for k, v in os.environ.items() if k != "MENU_POWER_TAP_REPLY"}
        r = subprocess.run(["make", "-s", "-f", tmp] + extra_vars, capture_output=True, text=True, env=env)
        return "-DMENU_POWER_TAP_REPLY=1" in r.stdout
    finally:
        pathlib.Path(tmp).unlink()


def guard_ships_on():
    problems = []
    for mk in (ARM7_MAKEFILE, ARM9_MAKEFILE):
        problems += guard_makefile(mk)
        if make_evaluates_on(mk, []) is not True:
            problems.append(f"{mk.parent.name}/Makefile: a default (release) build does not carry the flag ON")
        if make_evaluates_on(mk, ["MENU_POWER_TAP_REPLY=0"]) is not False:
            problems.append(f"{mk.parent.name}/Makefile: MENU_POWER_TAP_REPLY=0 does not turn it off")
    return problems


def guard_header():
    problems = []
    text = HEADER.read_text()
    if not re.search(r"#ifndef MENU_POWER_TAP_REPLY\s*\n#define MENU_POWER_TAP_REPLY 0\b", text):
        problems.append("powerTapReply.h does not default the flag to 0 (the Makefile is what turns it on)")
    if not re.search(r"#define\s+POWER_TAP_PXI_CHANNEL\s+28\b", text):
        problems.append("POWER_TAP_PXI_CHANNEL is no longer PxiChannel_User5 (28): Settings and the menu must share one channel")
    if not RULES.is_file():
        problems.append("common/settingsPowerTap.h is missing")
    return problems


def main():
    ok = run_behaviour()
    problems = (guard_arm7(ARM7_MAIN.read_text()) + guard_arm9(ARM9_MAIN.read_text())
                + guard_ships_on() + guard_header())
    for p in problems:
        print("  FAIL:", p)
    ok = ok and not problems
    if not problems:
        print("ARM7: only begin and tap are replaced, only 0x80/0x81/0x12 are read, nothing outside the flag")
        print("ARM9: the reply is behind the flag and answers with the service, the User5 receiver, the line and the sound")
        print("ships ON: both settings Makefiles carry the flag by default (=0 turns it off), evaluated with GNU make")
    if ok:   # the planted faults, every time
        text = ARM7_MAIN.read_text()
        arm9 = ARM9_MAIN.read_text()
        mutations = [
            ("a tap still exits (today's default)", ARM7_MAIN, text,
             "static void powerTapOnBegin(unsigned irq_mask) { (void)irq_mask; }",
             "static void powerTapOnBegin(unsigned irq_mask) { (void)irq_mask; exitflag = true; }",
             guard_arm7),
            ("the hold handler replaced", ARM7_MAIN, text,
             "\tmcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);",
             "\tmcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);\n\tmcuIrqSet(MCU_IRQ_PWRBTN_SHUTDOWN, powerTapOnTap);",
             guard_arm7),
            ("the hold delay written", ARM7_MAIN, text,
             "\tmcuIrqSet(MCU_IRQ_PWRBTN_BEGIN, powerTapOnBegin);",
             "\ti2cWriteRegister(I2C_PM, McuReg_PwrBtnHoldDelay, 0x40);\n\tmcuIrqSet(MCU_IRQ_PWRBTN_BEGIN, powerTapOnBegin);",
             guard_arm7),
            ("the install outside the flag", ARM7_MAIN, text,
             "#if MENU_POWER_TAP_REPLY\n\tpowerTapInstall();\n#endif\n",
             "\tpowerTapInstall();\n",
             guard_arm7),
            ("a quiet block left open", ARM7_MAIN, text,
             "\t\t\tfifoSendValue32(FIFO_USER_03, status);\n\t\t}\n#if MENU_POWER_TAP_REPLY\n\t\t}\n#endif\n",
             "\t\t\tfifoSendValue32(FIFO_USER_03, status);\n\t\t}\n",
             guard_arm7),
            ("the ARM9 service outside the flag", ARM9_MAIN, arm9,
             "#if MENU_POWER_TAP_REPLY\n\t\t\t// HUD spec 4.8: answer a POWER tap the ARM7 posted (heldNow is\n\t\t\t// this frame's pad read, so the lid rule sees the same state the\n\t\t\t// sleep above does).\n\t\t\tsettingsPowerTapService(heldNow);\n#endif\n",
             "\t\t\tsettingsPowerTapService(heldNow);\n",
             guard_arm9),
        ]
        caught = 0
        for what, path, base, old, new, guard in mutations:
            if old not in base:
                print(f"  negative control '{what}': pattern not found")
                return 1
            got = guard(base.replace(old, new, 1))
            if got:
                caught += 1
                print(f"  negative control '{what}': caught ({got[0][:100]})")
            else:
                print(f"  negative control '{what}': NOT CAUGHT")
        # the Makefile default flipped off must be caught by the make evaluation
        bad_mk = ARM7_MAKEFILE.read_text().replace("MENU_POWER_TAP_REPLY ?= 1", "MENU_POWER_TAP_REPLY ?= 0")
        with tempfile.TemporaryDirectory() as td:
            fake = pathlib.Path(td) / "arm7"
            fake.mkdir()
            (fake / "Makefile").write_text(bad_mk)
            if guard_makefile(fake / "Makefile"):
                caught += 1
                print("  negative control 'flag off by default': caught")
            else:
                print("  negative control 'flag off by default': NOT CAUGHT")
        if caught != len(mutations) + 1:
            print("FAIL: a negative control was not caught")
            return 1
        print(f"negative controls: all {caught} caught")
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
