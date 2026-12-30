#!/usr/bin/env python3
"""Keys held at a hand-off never reach the next program's own start-up keys.

Collision C1 (ds/agent-coordination-20260916/input-arbitration/COLLISIONS.md):
B, X, Y, LEFT or RIGHT still held when an SD-card nds-bootstrap launch was
prepared silently set that game's memory-protection patch, and nds-bootstrap
itself reads B (crash screen off for five titles) and L+R+DOWN+A (RAM dump) the
moment it starts a game. The fix has two halves, and this test holds both:

  1. behaviour: the real launchWaitForKeysUp(), extracted from
     universal/source/nds_loader/nds_loader_arm9.c and compiled against a
     scripted pad, returns on its first look when nothing is held (a normal
     A-to-launch never waits), waits exactly until every button is let go,
     ignores the pen and the lid, and gives up after 180 frames (a stuck
     button delays a launch, it never hangs it);
  2. structure: runNds() and bootstrapHbRunNds() call it before the loader
     takes the console; every reboot hand-off in the menu calls it before
     its FIFO_USER_02 reboot (the screen of a menu that has stopped, where no
     interrupt runs, counts frames itself and waits for A alone); and the menu writes PATCH_MPU_REGION/SIZE as 0,
     with SetMPUSettings() and its key read gone.

Then it breaks each half on purpose in a temporary copy and requires the check
that guards it to fail. Runs from the repository root (or an export of it);
needs a C compiler (cc, clang or gcc) and nothing outside the tree.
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
LOADER = "universal/source/nds_loader/nds_loader_arm9.c"
BOOTSTRAP = "universal/source/nds_loader/nds_bootstrap_loader.c"
MENU_SOURCES = "romsel_dsimenutheme/arm9/source"
MAIN = MENU_SOURCES + "/main.cpp"
STOP = MENU_SOURCES + "/navNoMemory.cpp"

failures = []


def check(ok, what):
    print(("PASS: " if ok else "FAIL: ") + what)
    if not ok:
        failures.append(what)
    return ok


def strip_comments(code):
    """C/C++ comments out, string literals kept (the checks look for calls)."""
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
            j = code.find("*/", i + 2); out.append(" "); i = n if j < 0 else j + 2
        else:
            out.append(c); i += 1
    return "".join(out)


def function_body(code, name):
    """The text of `name(...) { ... }` (its first definition), or None."""
    for m in re.finditer(r'\b' + re.escape(name) + r'\s*\([^;{]*\)\s*\{', code):
        start = m.end() - 1
        depth, i = 0, start
        while i < len(code):
            depth += (code[i] == '{') - (code[i] == '}')
            i += 1
            if depth == 0:
                return code[start:i]
    return None


# A function definition starts at column 0 in these sources ("void f(...) {");
# control statements are indented, so they never match.
FUNC_HEAD = re.compile(r'^[A-Za-z_][^\n;{}()]*\([^;{}]*\)\s*(?:const\s*)?\{', re.M)


def enclosing_function(code, pos):
    """From the start of the function that contains `pos` up to `pos`."""
    last = None
    for m in FUNC_HEAD.finditer(code, 0, pos):
        last = m
    return code[last.start():pos] if last else code[:pos]


# ------------------------------------------------------------------ behaviour --
HARNESS = r'''
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
typedef uint32_t u32;
#define KEY_A (1u<<0)
#define KEY_B (1u<<1)
#define KEY_SELECT (1u<<2)
#define KEY_START (1u<<3)
#define KEY_RIGHT (1u<<4)
#define KEY_LEFT (1u<<5)
#define KEY_UP (1u<<6)
#define KEY_DOWN (1u<<7)
#define KEY_R (1u<<8)
#define KEY_L (1u<<9)
#define KEY_X (1u<<10)
#define KEY_Y (1u<<11)
#define KEY_LID (1u<<12)      /* this SDK (calico's libnds): the hinge */
#define KEY_DEBUG (1u<<13)
#define KEY_TOUCH (1u<<14)
/* A scripted pad: script[f] is what is held on frame f; frames after the
   script hold nothing unless `forever` is set. */
static uint32_t g_script[256]; static int g_length, g_frame, g_waits; static uint32_t g_forever;
static uint32_t keysCurrent(void) { return g_frame < g_length ? g_script[g_frame] : g_forever; }
static void swiWaitForVBlank(void) { ++g_frame; if (++g_waits > 100000) { puts("FAIL: never returned"); exit(3); } }
@@SOURCE@@
static int run(const uint32_t *held, int n, uint32_t tail) {
    for (int i = 0; i < n; ++i) g_script[i] = held[i];
    g_length = n; g_frame = 0; g_waits = 0; g_forever = tail;
    launchWaitForKeysUp();
    return g_waits;
}
int main(void) {
    int bad = 0;
    #define EXPECT(cond, what) do { if (cond) printf("PASS: %s\n", what); else { printf("FAIL: %s\n", what); bad = 1; } } while (0)
    { const uint32_t none[1] = {0};
      EXPECT(run(none, 1, 0) == 0, "nothing held: the launch goes on its first look, no frame waited"); }
    { const uint32_t a[6] = {KEY_A, KEY_A, KEY_A, KEY_A, KEY_A, 0};
      EXPECT(run(a, 6, 0) == 5, "A held 5 more frames: waits exactly until it is let go"); }
    { static const uint32_t all[12] = {KEY_A, KEY_B, KEY_SELECT, KEY_START, KEY_RIGHT, KEY_LEFT, KEY_UP, KEY_DOWN, KEY_R, KEY_L, KEY_X, KEY_Y};
      int ok = 1;
      for (int k = 0; k < 12; ++k) { uint32_t h[4] = {all[k], all[k], all[k], 0}; if (run(h, 4, 0) != 3) ok = 0; }
      EXPECT(ok, "each of the twelve buttons held counts (X and Y included)"); }
    { const uint32_t pen[1] = {KEY_TOUCH}; const uint32_t lid[1] = {KEY_LID}; const uint32_t dbg[1] = {KEY_DEBUG};
      EXPECT(run(pen, 1, KEY_TOUCH) == 0 && run(lid, 1, KEY_LID) == 0 && run(dbg, 1, KEY_DEBUG) == 0,
             "the pen, the lid and the debug key are not buttons: no wait"); }
    { const uint32_t roll[6] = {KEY_A, KEY_A | KEY_B, KEY_B, KEY_B | KEY_L | KEY_R, KEY_L, 0};
      EXPECT(run(roll, 6, 0) == 5, "keys rolling from one to another: waits until all are up"); }
    { const uint32_t stuck[1] = {KEY_L};
      EXPECT(run(stuck, 1, KEY_L) == 180, "a stuck button: gives up after 180 frames (3 s), never hangs"); }
    return bad;
}
'''


def compiler():
    for cc in ("cc", "clang", "gcc"):
        if shutil.which(cc):
            return cc
    return None


def helper_source(loader_text):
    """The #defines and the function, exactly as the loader has them."""
    m = re.search(r'#define LAUNCH_BUTTONS.*?\nvoid launchWaitForKeysUp\(void\) \{', loader_text, re.S)
    if not m:
        return None
    body = function_body(loader_text[m.start():], "launchWaitForKeysUp")
    if not body:
        return None
    head = loader_text[m.start():m.end() - 1]
    return head + body


def behaviour(tree, scratch, quiet=False):
    src = helper_source((tree / LOADER).read_text())
    if src is None:
        return False, "launchWaitForKeysUp() not found in " + LOADER
    cc = compiler()
    if cc is None:
        return False, "no C compiler"
    c = scratch / "harness.c"
    c.write_text(HARNESS.replace("@@SOURCE@@", src))
    exe = scratch / "harness"
    p = subprocess.run([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(c), "-o", str(exe)],
                       capture_output=True, text=True)
    if p.returncode:
        return False, "harness did not build:\n" + p.stderr
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    if not quiet:
        sys.stdout.write(r.stdout)
    return r.returncode == 0, r.stdout


# ------------------------------------------------------------------ structure --
def structure(tree, quiet=False):
    results = []
    def ok(cond, what):
        results.append((cond, what))
    for path, fn in ((LOADER, "runNds"), (BOOTSTRAP, "bootstrapHbRunNds")):
        code = strip_comments((tree / path).read_text())
        body = function_body(code, fn)
        if body is None:
            ok(False, "%s() not found in %s" % (fn, path)); continue
        w = body.find("launchWaitForKeysUp();")
        c = body.find("launchCommit();")
        d = body.find("irqDisable(IRQ_ALL);")
        ok(w >= 0 and 0 <= w < c and w < d, "%s() waits for the buttons before the loader takes the console" % fn)
    reboots = 0
    for f in sorted((tree / MENU_SOURCES).glob("*.cpp")):
        code = strip_comments(f.read_text())
        for m in re.finditer(r'fifoSendValue32\(\s*FIFO_USER_02\s*,\s*1\s*\)', code):
            reboots += 1
            before = enclosing_function(code, m.start())
            if f.name == "navNoMemory.cpp":
                # The stopped menu's last screen: every interrupt is held, so the shared wait (one
                # VBlank a look) would never return. It restarts on A, pressed and let go, and then waits
                # for all twelve buttons by the screen's line counter, three seconds at most.
                ok(re.search(r'while \(aDown_\(\)\) frame_\(\);\s*while \(!aDown_\(\)\) frame_\(\);\s*while \(aDown_\(\)\) frame_\(\);\s*allUp_\(\);'
                             r'\s*irqUnlock\(g_held\);\s*$', before) is not None
                   and "return (REG_KEYINPUT & KEY_A) == 0;" in code
                   and re.search(r'i < 180 && \(keysCurrent\(\) & \(' + r' \| '.join("KEY_" + k for k in "A B SELECT START RIGHT LEFT UP DOWN R L X Y".split()) + r'\)\); \+\+i\) frame_\(\);', code) is not None,
                   "navNoMemory.cpp: the stopped menu restarts only when A has been pressed and let go and no button is held")
                continue
            ok("launchWaitForKeysUp();" in before,
               "%s:%d waits for the buttons before its reboot" % (f.name, code[:m.start()].count("\n") + 1))
    ok(reboots >= 5, "found the menu's reboot hand-offs (%d)" % reboots)
    main = strip_comments((tree / MAIN).read_text())
    ok("SetMPUSettings" not in main and "mpuregion" not in main and "mpusize" not in main,
       "the menu's held-key MPU hotkey is gone (SetMPUSettings, mpuregion, mpusize)")
    writes = re.findall(r'"PATCH_MPU_(?:REGION|SIZE)",\s*([^;]*?)\)\s*;', main)
    ok(len(writes) >= 2 and all(w.strip() == "0" for w in writes),
       "every PATCH_MPU_REGION/SIZE the menu writes is 0 (nds-bootstrap's own choice), never a key (%d writes)" % len(writes))
    if not quiet:
        for cond, what in results:
            print(("PASS: " if cond else "FAIL: ") + what)
    return all(c for c, _ in results), results


# ---------------------------------------------------------- negative controls --
CONTROLS = [
    ("the wait taken out of runNds()", LOADER,
     "\tlaunchWaitForKeysUp();\n\t// From here the loader owns IRQs/VRAM", "\t// From here the loader owns IRQs/VRAM", "structure"),
    ("the wait taken out of the Unlaunch reboot", MAIN,
     "\tlaunchWaitForKeysUp();\t\t\t\t// nothing held reaches Unlaunch's own hotkeys\n", "", "structure"),
    ("the stopped menu restarts with A still down", STOP,
     "    while (aDown_()) frame_();\n    allUp_();\n    irqUnlock(g_held);", "    irqUnlock(g_held);", "structure"),
    ("the old MPU key read put back", MAIN,
     '(input-arbitration COLLISIONS C1).\n\tini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_REGION", 0);',
     '(input-arbitration COLLISIONS C1).\n\tscanKeys(); int mpuregion = (keysHeld() & KEY_B) ? 1 : 0;\n\tini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_REGION", mpuregion);', "structure"),
    ("a key read straight into the ini", MAIN,
     '(input-arbitration COLLISIONS C1).\n\tini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_REGION", 0);',
     '(input-arbitration COLLISIONS C1).\n\tini.SetInt("NDS-BOOTSTRAP", "PATCH_MPU_REGION", (keysHeld() & KEY_B) ? 1 : 0);', "structure"),
    ("X and Y no longer count as held", LOADER,
     "| KEY_R | KEY_L | KEY_X | KEY_Y)", "| KEY_R | KEY_L)", "behaviour"),
    ("no limit on the wait", LOADER,
     "#define LAUNCH_KEYS_UP_MAX_FRAMES 180", "#define LAUNCH_KEYS_UP_MAX_FRAMES 100000", "behaviour"),
    ("the wait looks once and never again", LOADER,
     "\t\tswiWaitForVBlank();\n\t}\n}", "\t\treturn;\n\t}\n}", "behaviour"),
]


def copy_tree(dst):
    for rel in (LOADER, BOOTSTRAP):
        (dst / rel).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(ROOT / rel, dst / rel)
    (dst / MENU_SOURCES).mkdir(parents=True, exist_ok=True)
    for f in (ROOT / MENU_SOURCES).glob("*.cpp"):
        shutil.copy(f, dst / MENU_SOURCES / f.name)


def main():
    scratch_root = os.environ.get("BUILDER2_FIXTURE_ROOT")
    with tempfile.TemporaryDirectory(dir=scratch_root if scratch_root and os.path.isdir(scratch_root) else None) as tmp:
        tmp = Path(tmp)
        good, out = behaviour(ROOT, tmp)
        if not good and "FAIL" not in out:
            check(False, out.strip())
        failures.extend(l for l in out.splitlines() if l.startswith("FAIL"))
        s_ok, _ = structure(ROOT)
        if not s_ok:
            failures.append("structure")
        caught = 0
        for what, rel, old, new, kind in CONTROLS:
            work = tmp / ("neg%d" % caught)
            shutil.rmtree(work, ignore_errors=True)
            copy_tree(work)
            text = (work / rel).read_text()
            if text.count(old) != 1:
                check(False, "negative control '%s': its text occurs %d times in %s" % (what, text.count(old), rel))
                continue
            (work / rel).write_text(text.replace(old, new))
            if kind == "behaviour":
                g, _ = behaviour(work, work, quiet=True)
            else:
                g, _ = structure(work, quiet=True)
            if check(not g, "negative control caught: " + what):
                caught += 1
        check(caught == len(CONTROLS), "%d of %d negative controls caught" % (caught, len(CONTROLS)))
    print("SUMMARY: %s" % ("0 failures" if not failures else "%d failures" % len(failures)))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
