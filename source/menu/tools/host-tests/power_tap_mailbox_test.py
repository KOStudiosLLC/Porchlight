#!/usr/bin/env python3
"""The POWER-tap path (HUD spec step 7): the ARM7 -> ARM9 mailbox works, and
the hold path is untouched.

  mailbox      universal/include/common/powerTapReply.h, compiled as C (the
               ARM7) and as C++ (the ARM9): a count is sent only when a tap
               changes it (then the chip registers for M4); the ARM9 takes
               exactly the taps that happened, however many PXI messages it
               missed, across the 24-bit wrap; the "stay off I2C while the
               chip decides" window opens on begin, closes on the decision and
               never outlasts 300 frames
  hold path    a source guard on romsel_dsimenutheme/arm7/source/main.c: every
               line of the tap path is inside `#if MENU_POWER_TAP_REPLY`; in
               there, mcuIrqSet is only ever given the begin and tap events;
               nothing names the hold/shutdown or battery-empty events, Calico's
               shutdown or reset calls, the reset/config/hold-delay registers
               as a write, or any I2C write; the registers read are only 0x80,
               0x81 and 0x12; outside the flag no line touches the power chip's
               handlers at all; the flag defaults to 0 and only
               `make MENU_POWER_TAP_REPLY=1` turns it on
  flag off     with every flag block removed, main.c is byte-for-byte the file
               it was before this lane (checked against `git show <base>` when
               the base commit is present; --base picks it)
  ARM9 sites   every call into the reply from the menu is behind the same flag
  negative     every time: applies mutations that break the hold rule and
               requires each to be caught
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
HEADER = ROOT / "universal" / "include" / "common" / "powerTapReply.h"
ARM7_MAIN = ROOT / "romsel_dsimenutheme" / "arm7" / "source" / "main.c"
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
# The Settings app's ARM7 carries the same POWER-tap reply and, from
# lane/settings-volend, the same volume-button wire: the same guard runs on it.
# Its flag-off base is 591c7721f (the Settings pill merge, the last commit to
# touch that file outside the flag before the wire); the C6 port's own lines
# are the one expected addition, so identity is checked as "the base plus
# exactly these lines" (SETTINGS_PORT below).
SETTINGS_ARM7_MAIN = ROOT / "settings" / "arm7" / "source" / "main.c"
SETTINGS_BASE = "591c7721f"
SETTINGS_PORT = [
"""// The volume pill's end bump (owner decision D5, HUD spec 4.4 "press past the
// limit"). The level alone cannot show a press at an end: 0x40 stays at 31 (or
// 0x41 at 4) and nothing changes. The power chip raises its volume-button
// interrupt for the press itself (melonDS: for every press, at an end too;
// hardware: HUD measurement M2). A press that moved neither the volume (0x40)
// nor the backlight (0x41) since the previous press was at an end: it is
// counted into the status word's VOLEND bits and sent at once. The ARM9 tells
// volume from brightness by SELECT, and the direction by which end it is at.
// Ported line for line from the menu's ARM7 (romsel_dsimenutheme/arm7/source/
// main.c, 490edfe84): same IRQ registration, same counting, same status bits.
static volatile u32 s_volumePresses = 0;   // written by the MCU thread only
static void volumeButtonOnPress(unsigned irq_mask) { (void)irq_mask; s_volumePresses = s_volumePresses + 1; }
static void volumeEndInstall(void) {
\tif (isDSiMode()) mcuIrqSet(MCU_IRQ_VOLBTN, volumeButtonOnPress);   // the DSi power chip only
}
// Once per VBlank, while I2C may be used. `volume`/`backlight`: the levels at the
// last press (0xFF: not read yet).
static void volumeEndService(u32 *seen, u8 *volume, u8 *backlight) {
\tconst u32 presses = s_volumePresses;
\tif (presses == *seen) return;
\t*seen = presses;
\tconst u8 v = my_i2cReadRegister(I2C_PM, I2CREGPM_VOL), b = my_i2cReadRegister(I2C_PM, 0x41);
\tif (v == *volume && b == *backlight) {
\t\tstatus = (status & ~(VOL_MASK | VOLEND_MASK)) | ((v << VOL_OFF) & VOL_MASK) | ((status + (1u << VOLEND_OFF)) & VOLEND_MASK);
\t\tfifoSendValue32(FIFO_USER_03, status);
\t}
\t*volume = v; *backlight = b;
}
""",
"""\tvolumeEndInstall();
""",
"""\tu32 volumePressesSeen = s_volumePresses;
\tu8 volumeAtPress = !i2cBricked && isDSiMode() ? my_i2cReadRegister(I2C_PM, I2CREGPM_VOL) : 0xFF;
\tu8 backlightAtPress = currentBacklightLevel;
""",
"""\t\tif (isDSiMode() && !i2cBricked) volumeEndService(&volumePressesSeen, &volumeAtPress, &backlightAtPress);
""",
]
# The last commit that changed main.c outside the flag (the lid audit). The
# base's own flag blocks are stripped too, so the check is "nothing outside
# the flag changed since", whatever the base. It was fd646af44 (no flag blocks
# yet) until 759364fbe changed main.c outside the flag; the cut's exported
# tree has no git, so only a checkout ran (and failed) this part.
# X2 brightness is the next intentional non-POWER ARM7 change: read 0x41 and
# send the real level. Compare against that commit, while retaining every
# forbidden-handler/write check and its negative controls below.
# C6 (the volume pill's end bump, 490edfe84) is the next: it installs the
# volume-button handler (VOLUME_BUTTON_INSTALL, never a power-button event) and
# reads 0x40/0x41 per press. Compared against that commit from then on.
BASE = "490edfe84"

PROGRAM = r"""
#include "common/powerTapReply.h"
#include <stdio.h>
#include <string.h>
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL: " __VA_ARGS__); printf("\n"); ++failures; } } while (0)
static unsigned rng = 12345;
static unsigned next(void) { rng = rng * 1103515245u + 12345u; return (rng >> 8) & 0xFFFF; }
int main(void) {
    /* the encoding fits a 26-bit PXI immediate */
    CHECK(powerTapMsg(3, 0xFFFFFFFFu) < (1u << 26), "a message does not fit 26 bits");
    CHECK(powerTapMsgKind(powerTapMsg(PowerTapMsg_Registers, 0x123456)) == PowerTapMsg_Registers, "kind lost");
    CHECK(powerTapMsgPayload(powerTapMsg(PowerTapMsg_Taps, 0x1ABCDEF)) == 0xABCDEF, "payload not 24 bits");

    /* ARM7: no change, no send; a change sends the count, then the registers */
    PowerTapArm7 a7; memset(&a7, 0, sizeof a7); a7.registers = 0x0A1F05;
    unsigned int out[2];
    CHECK(powerTapArm7Service(&a7, 0, out) == 0, "sent with no tap");
    CHECK(powerTapArm7Service(&a7, 1, out) == 2 && out[0] == powerTapMsg(PowerTapMsg_Taps, 1) && out[1] == powerTapMsg(PowerTapMsg_Registers, 0x0A1F05), "a tap did not send the count and the registers");
    CHECK(powerTapArm7Service(&a7, 1, out) == 0, "the same count was sent twice");

    /* the whole path: taps counted by the MCU thread, sent once a frame, some
       messages lost, taken by the ARM9 main loop now and then */
    for (int trial = 0; trial < 50; ++trial) {
        PowerTapArm7 s7; memset(&s7, 0, sizeof s7);
        PowerTapArm9 s9; memset((void *)&s9, 0, sizeof s9);
        unsigned int taps = trial == 7 ? 0xFFFFF0u : 0, taken = 0, happened = 0;
        if (trial == 7) { s7.sent = 0xFFFFF0u; s9.latest = 0xFFFFF0u; s9.taken = 0xFFFFF0u; }   /* across the wrap */
        for (int frame = 0; frame < 2000; ++frame) {
            if (next() % 23 == 0) { ++taps; ++happened; }
            if (next() % 97 == 0) { taps += 3; happened += 3; }
            unsigned int m[2]; int n = powerTapArm7Service(&s7, taps, m);
            for (int i = 0; i < n; ++i) if (next() % 5 != 0) powerTapArm9Receive(&s9, m[i]);   /* 1 in 5 lost */
            if (next() % 3 == 0) taken += powerTapArm9Take(&s9);
        }
        /* the ARM7 sends a count only when it changes: after one more tap it is all accounted for */
        ++taps; ++happened;
        { unsigned int m[2]; int n = powerTapArm7Service(&s7, taps, m); for (int i = 0; i < n; ++i) powerTapArm9Receive(&s9, m[i]); }
        taken += powerTapArm9Take(&s9);
        CHECK(taken == happened, "trial %d: took %u taps, %u happened", trial, taken, happened);
        CHECK(powerTapArm9Take(&s9) == 0, "trial %d: taps taken twice", trial);
    }

    /* the registers arrive for M4 */
    PowerTapArm9 r9; memset((void *)&r9, 0, sizeof r9);
    powerTapArm9Receive(&r9, powerTapMsg(PowerTapMsg_Registers, 0x0A1F05));
    CHECK(r9.haveRegisters && r9.registers == 0x0A1F05 && r9.latest == 0, "the register report was lost or taken as taps");

    /* quiet: on while deciding, off after, never past the cap */
    PowerTapArm7 q; memset(&q, 0, sizeof q);
    int quiet = 0;
    for (int f = 0; f < 20; ++f) quiet += powerTapArm7Quiet(&q, 1);
    CHECK(quiet == 20, "not quiet while the chip decides");
    CHECK(powerTapArm7Quiet(&q, 0) == 0 && q.quietFrames == 0, "still quiet after the decision");
    quiet = 0;
    for (int f = 0; f < 1000; ++f) quiet += powerTapArm7Quiet(&q, 1);
    CHECK(quiet == POWER_TAP_QUIET_MAX_FRAMES, "quiet for %d frames, not at most %d", quiet, POWER_TAP_QUIET_MAX_FRAMES);
    printf(failures ? "mailbox FAIL\n" : "mailbox ok\n");
    return failures ? 1 : 0;
}
"""


def run_mailbox():
    ok = True
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        for lang, compiler, ext in (("C (ARM7)", "cc", "c"), ("C++ (ARM9)", "c++", "cpp")):
            src = td / f"mailbox.{ext}"
            src.write_text(PROGRAM)
            exe = td / f"mailbox-{ext}"
            r = subprocess.run([compiler, "-O1", "-Wall", "-Werror", "-Wno-unused-function", "-I", str(ROOT / "universal" / "include"),
                                "-o", str(exe), str(src)], capture_output=True, text=True)
            if r.returncode:
                print(f"  FAIL: the header does not compile as {lang}:\n{r.stderr}")
                ok = False
                continue
            r = subprocess.run([str(exe)], capture_output=True, text=True)
            print(f"{lang}: {r.stdout.strip().splitlines()[-1]}")
            if r.returncode:
                print(r.stdout)
                ok = False
    return ok


# --------------------------------------------------------------------------- the source guard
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
    (r"\bsetPowerButtonCB\b|\bexitflag\s*=", "changes how the menu leaves"),
]
ALLOWED_READS = {"McuReg_PwrBtnTapDelay", "McuReg_PwrBtnHoldDelay", "McuReg_Config"}
# The one power-chip handler outside the flag: the volume buttons (C6, the
# pill's end bump). Exactly this line, at most once; any other install outside
# the flag, or this one naming another event, is still a failure.
VOLUME_BUTTON_INSTALL = "mcuIrqSet(MCU_IRQ_VOLBTN, volumeButtonOnPress);"


def flag_blocks(text):
    """-> (lines inside `#if MENU_POWER_TAP_REPLY` branches, lines outside, stripped text).
    `#else` branches of a flag block count as outside (they are the flag-off code)."""
    inside, outside, kept = [], [], []
    stack = []   # entries: 'flag-on', 'flag-off' (the #else of a flag block), 'other'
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
            kept.append(line)
    if stack:
        raise SystemExit("unbalanced #if in main.c")
    return inside, outside, "".join(kept)


def guard_arm7(text, header_text, makefiles, base_text=None):
    problems = []
    inside, outside, stripped = flag_blocks(text)
    code_inside = [(n, re.sub(r"//.*", "", l)) for n, l in inside]
    for n, line in code_inside:
        for pat, what in FORBIDDEN:
            if re.search(pat, line):
                problems.append(f"main.c:{n} (flag on) {what}: {line.strip()}")
        for m in re.finditer(r"mcuIrqSet\s*\(\s*([^,]+),", line):
            if m.group(1).strip() not in ("MCU_IRQ_PWRBTN_BEGIN", "MCU_IRQ_PWRBTN_RESET"):
                problems.append(f"main.c:{n} replaces a handler other than begin/tap: {m.group(1).strip()}")
        for m in re.finditer(r"i2cReadRegister\s*\(\s*I2C_PM\s*,\s*(\w+)\s*\)", line):
            if m.group(1) not in ALLOWED_READS:
                problems.append(f"main.c:{n} reads a register other than 0x80/0x81/0x12: {m.group(1)}")
    installs = [n for n, l in code_inside if re.search(r"mcuIrqSet\s*\(", l)]
    if len(installs) != 2:
        problems.append(f"expected exactly two handler installs (begin, tap) in the flag, found {len(installs)}")
    if sum(l.count(VOLUME_BUTTON_INSTALL) for _, l in outside) > 1:
        problems.append("the volume-button handler is installed more than once")
    for n, line in outside:
        code = re.sub(r"//.*", "", line).replace(VOLUME_BUTTON_INSTALL, "", 1)
        if re.search(r"powerTap|POWER_TAP|mcuIrqSet|McuReg_PwrBtn", code):
            problems.append(f"main.c:{n} touches the power chip or the tap path outside the flag: {line.strip()}")
    # braces opened inside the flag close inside the flag (the I2C quiet wrappers)
    opened = sum(l.count("{") - l.count("}") for _, l in code_inside)
    if opened != 0:
        problems.append(f"the flag blocks leave {opened:+d} braces open with the flag on")
    if not re.search(r"#ifndef MENU_POWER_TAP_REPLY\s*\n#define MENU_POWER_TAP_REPLY 0\b", header_text):
        problems.append("powerTapReply.h does not default the flag to 0")
    for mk in makefiles:
        mtext = mk.read_text()
        on = re.findall(r"-DMENU_POWER_TAP_REPLY=1", mtext)
        if len(on) != 1 or not re.search(r"ifeq \(\$\(MENU_POWER_TAP_REPLY\),1\)\s*\nCFLAGS \+= -DMENU_POWER_TAP_REPLY=1\s*\nendif", mtext):
            problems.append(f"{mk.parent.name}/Makefile: the flag is not exactly `ifeq ($(MENU_POWER_TAP_REPLY),1) CFLAGS += -D...=1 endif`")
    if base_text is not None:
        base_text = flag_blocks(base_text)[2]
    if base_text is not None and stripped != base_text:
        a, b = base_text.splitlines(), stripped.splitlines()
        first = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), min(len(a), len(b)))
        problems.append(f"with the flag blocks removed main.c differs from {BASE} at line {first + 1}")
    return problems


def reply_guard(reply):
    """navPowerReply.cpp: nothing of it, not even an include, is built with the flag off."""
    if not re.search(r'#include "navPowerReply.h"\n#if MENU_POWER_TAP_REPLY\n', reply) or not reply.rstrip().endswith("#endif"):
        return ["navPowerReply.cpp is not wholly behind the flag"]
    return []


def guard_arm9():
    problems = []
    # The reply's VBlank side is called by the HUD layer's VBlank step
    # (navHudTick.itcm.cpp), no longer by graphics.cpp's handler itself.
    for rel, calls in (("main.cpp", True), ("navHudTick.itcm.cpp", True), ("fileBrowse.cpp", True), ("graphics/graphics.cpp", False)):
        text = (ARM9 / rel).read_text()
        inside, outside, _ = flag_blocks(text)
        for n, line in outside:
            code = re.sub(r"//.*", "", line)
            if re.search(r"powerReply\w*\s*\(|navPowerReply\.h", code):
                problems.append(f"{rel}:{n} reaches the reply outside the flag: {line.strip()}")
        if calls and not any(re.search(r"powerReply\w*\s*\(", l) for _, l in inside):
            problems.append(f"{rel}: no call to the reply behind the flag")
    reply = (ARM9 / "navPowerReply.cpp").read_text()
    return problems + reply_guard(reply)


def guard_settings_arm7(text, header_text, makefiles, base_text=None):
    """The Settings app's ARM7 (settings/arm7/source/main.c) under the same
    guard as the menu's: same flag, same handlers, same one allowed line
    outside the flag (the volume-button install). Its flag-off identity is
    "the base plus exactly the C6 port's lines": with the flag blocks removed
    the file must equal the base with SETTINGS_PORT's four blocks inserted
    (in order) and nothing else changed - so the wire is the only outside-
    flag change this lane makes."""
    problems = guard_arm7(text, header_text, makefiles, None)
    if base_text is not None:
        import difflib
        a = flag_blocks(base_text)[2].splitlines(keepends=True)
        b = flag_blocks(text)[2].splitlines(keepends=True)
        port = [[l + "\n" for l in blk.splitlines()] for blk in SETTINGS_PORT]
        ops = [op for op in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes() if op[0] != "equal"]
        if len(ops) != len(port) or any(op[0] != "insert" or op[1] != op[2] for op in ops):
            problems.append(f"with the flag blocks removed the Settings main.c differs from {SETTINGS_BASE} by more than the C6 port: "
                            + str(ops[:4]))
        else:
            for k, (_, _, _, i1, i2) in enumerate(ops):
                if b[i1:i2] != port[k]:
                    problems.append(f"the Settings C6 port block {k + 1} differs from the guarded lines at {b[i1:i2][:1]}")
    return problems


def main():
    base_arg = BASE
    if "--base" in sys.argv:
        base_arg = sys.argv[sys.argv.index("--base") + 1]
    ok = run_mailbox()
    text = ARM7_MAIN.read_text()
    header_text = HEADER.read_text()
    makefiles = [ROOT / "romsel_dsimenutheme" / "arm7" / "Makefile", ROOT / "romsel_dsimenutheme" / "arm9" / "Makefile"]
    base_text = None
    r = subprocess.run(["git", "-C", str(ROOT), "show", f"{base_arg}:romsel_dsimenutheme/arm7/source/main.c"], capture_output=True, text=True)
    if r.returncode == 0:
        base_text = r.stdout
    settings_text = SETTINGS_ARM7_MAIN.read_text()
    settings_makefiles = [ROOT / "settings" / "arm7" / "Makefile", ROOT / "settings" / "arm9" / "Makefile"]
    settings_base_text = None
    r = subprocess.run(["git", "-C", str(ROOT), "show", f"{SETTINGS_BASE}:settings/arm7/source/main.c"], capture_output=True, text=True)
    if r.returncode == 0:
        settings_base_text = r.stdout
    problems = (guard_arm7(text, header_text, makefiles, base_text) + guard_arm9()
                + guard_settings_arm7(settings_text, header_text, settings_makefiles, settings_base_text))
    for p in problems:
        print("  FAIL:", p)
    ok = ok and not problems
    if not problems:
        print("hold path: only begin and tap are replaced, only 0x80/0x81/0x12 are read, nothing outside the flag"
              + (f"; flag off, main.c is {base_arg}'s byte for byte" if base_text is not None else " (base commit not present: flag-off identity not checked)"))
        print("Settings ARM7: same guard, same one volume-button line outside the flag"
              + (f"; flag off, it is {SETTINGS_BASE} plus exactly the C6 port" if settings_base_text is not None else " (base commit not present: flag-off identity not checked)"))
        print("ARM9: every call into the reply is behind the flag")
    if ok:   # the planted faults, every time
        mutations = [
            ("hold handler replaced", "mcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);",
             "mcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);\n\tmcuIrqSet(MCU_IRQ_PWRBTN_SHUTDOWN, powerTapOnTap);"),
            ("hold delay written", "mcuIrqSet(MCU_IRQ_PWRBTN_BEGIN, powerTapOnBegin);",
             "i2cWriteRegister(I2C_PM, McuReg_PwrBtnHoldDelay, 0x40);\n\tmcuIrqSet(MCU_IRQ_PWRBTN_BEGIN, powerTapOnBegin);"),
            ("a tap still resets", "static void powerTapOnBegin(unsigned irq_mask) { (void)irq_mask; }",
             "static void powerTapOnBegin(unsigned irq_mask) { (void)irq_mask; pmPrepareToReset(); }"),
            ("the install outside the flag", "#if MENU_POWER_TAP_REPLY\n\tpowerTapInstall();\n#endif\n", "\tpowerTapInstall();\n"),
            ("a quiet block left open", "#if MENU_POWER_TAP_REPLY\n\t\t}\n#endif\n\t\tarm7Checkpoint(Arm7Checkpoint_AfterBacklightBlock);",
             "\t\tarm7Checkpoint(Arm7Checkpoint_AfterBacklightBlock);"),
            ("a power event on the volume-button install", VOLUME_BUTTON_INSTALL,
             "mcuIrqSet(MCU_IRQ_VOLBTN | MCU_IRQ_PWRBTN_SHUTDOWN, volumeButtonOnPress);"),
            ("another register read", "| (u32)i2cReadRegister(I2C_PM, McuReg_Config) << 16;",
             "| (u32)i2cReadRegister(I2C_PM, McuReg_Config) << 16 | i2cReadRegister(I2C_PM, McuReg_BatteryState);"),
        ]
        caught = 0
        for what, old, new in mutations:
            if old not in text:
                print(f"  negative control '{what}': pattern not found")
                return 1
            got = guard_arm7(text.replace(old, new, 1), header_text, makefiles, base_text)
            if got:
                caught += 1
                print(f"  negative control '{what}': caught ({got[0][:100]})")
            else:
                print(f"  negative control '{what}': NOT CAUGHT")
        bad_header = header_text.replace("#define MENU_POWER_TAP_REPLY 0", "#define MENU_POWER_TAP_REPLY 1")
        if guard_arm7(text, bad_header, makefiles, base_text):
            caught += 1
            print("  negative control 'flag on by default': caught")
        else:
            print("  negative control 'flag on by default': NOT CAUGHT")
        reply = (ARM9 / "navPowerReply.cpp").read_text()
        ahead = reply.replace('#include "navPowerReply.h"\n', '#include "navPowerReply.h"\n#include "sound.h"\n', 1)
        if ahead == reply or not reply_guard(ahead):
            print("FAIL: negative control 'an include of the reply outside the flag': NOT CAUGHT")
            return 1
        print("  negative control 'an include of the reply outside the flag': caught")
        # the Settings copy, covered the same way
        settings_mutations = [
            ("a power event on the Settings volume-button install", VOLUME_BUTTON_INSTALL,
             "mcuIrqSet(MCU_IRQ_VOLBTN | MCU_IRQ_PWRBTN_SHUTDOWN, volumeButtonOnPress);"),
            ("a second install in the Settings flag", "\tmcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);",
             "\tmcuIrqSet(MCU_IRQ_PWRBTN_RESET, powerTapOnTap);\n\tmcuIrqSet(MCU_IRQ_PWRBTN_SHUTDOWN, powerTapOnTap);"),
        ]
        if settings_base_text is not None:   # only the comparison with that commit sees this one, and this tree's history does not have it
            settings_mutations.append(("an outside-flag change to the Settings file beyond the port", "\tledBlink(0);",
             "\tledBlink(0);\n\ti2cWriteRegister(0x4A, 0x11, 0x01);"))
        s_caught = 0
        for what, old, new in settings_mutations:
            if old not in settings_text:
                print(f"  negative control '{what}': pattern not found")
                return 1
            got = guard_settings_arm7(settings_text.replace(old, new, 1), header_text, settings_makefiles, settings_base_text)
            if got:
                s_caught += 1
                print(f"  negative control '{what}': caught ({got[0][:100]})")
            else:
                print(f"  negative control '{what}': NOT CAUGHT")
        if caught != len(mutations) + 1 or s_caught != len(settings_mutations):
            print("FAIL: a negative control was not caught")
            return 1
        print(f"negative controls: all {caught + s_caught} caught (menu {caught}, Settings {s_caught})")
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
