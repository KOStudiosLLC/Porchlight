#!/usr/bin/env python3
"""SELECT menu: one way out to the console's own menu, first in the list, and it
always leads somewhere.

HUD spec decision D1 (approved by the owner, 2026-09-22): a POWER tap in the
menu is answered by the menu ("huh?") instead of leaving it, and the SELECT
menu has the way out, "Leave to DSi Menu". Until 25 Dec 2026 a second line,
"DSi Menu", stood under it and did the same on a card with a copy of the
console's menu. This compiles the REAL navSelectMenuItems.h and checks, over
every console configuration the menu can meet:

  the list     exactly the layout transcribed from fileBrowse.cpp at v59e31
               (the oracle): the way out once and first on every DSi and 3DS,
               never on a DS; inside the menu's slots, title and footer
  the words    (source) "Leave to DSi Menu" on a DSi, "3DS HOME Menu" on a 3DS,
               in both drawings of the list; "DSi Menu" is not a line any more
  the way out  (source) exitToSystemMenu() saves what is pending, tries the
               copy of the menu on the card with Home over it, says one sentence
               if that comes back, and then ends in the ARM7's reset in every
               case: with hiya.dsi only where its system files are, with the
               launcher file from Settings where one is set
  negative     every time: applies mutations that must each be caught
"""
import os
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SRC = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
ARM7 = ROOT / "romsel_dsimenutheme" / "arm7" / "source" / "main.c"
CALICO_MCU = [pathlib.Path(p) for p in (
    os.environ.get("CALICO", "") + "/include/calico/nds/arm7/mcu.h",
    "/opt/devkitpro/calico/include/calico/nds/arm7/mcu.h")]

PROGRAM = r"""
#include "navSelectMenuItems.h"
#include <cstdio>
using namespace NavSelectMenu;
// fileBrowse.cpp selectMenu() at v59e31 (fd646af44),: the oracle.
static void oldItems(const Console &c, int op[5], int &count, int &iconY) {
    int maxCursors = 0; int assignedOp[5] = {-1, -1, -1, -1, -1}; int selIconYpos = 96;
    if (c.kiosk) {
        if (c.dsiFeatures && (c.bothSdAndFlashcard || !c.flashcardFound)) {
            for (int i = 0; i < 3; i++) selIconYpos -= 14;
            assignedOp[0] = 0; assignedOp[1] = 2; assignedOp[2] = 4; maxCursors = 2;
        } else {
            for (int i = 0; i < 2; i++) selIconYpos -= 14;
            if (!c.regularDs) { assignedOp[0] = 0; assignedOp[1] = 4; maxCursors = 1; }
            else if (c.slotGbaFlashcard) { assignedOp[0] = 2; assignedOp[1] = 4; maxCursors = 1; }
            else if (c.gbar2) { assignedOp[0] = 4; }
            else { assignedOp[0] = 3; assignedOp[1] = 4; maxCursors = 1; }
        }
    } else {
        if (c.dsiFeatures && (c.bothSdAndFlashcard || !c.flashcardFound)) {
            for (int i = 0; i < 4; i++) selIconYpos -= 14;
            assignedOp[0] = 0; assignedOp[1] = 1; assignedOp[2] = 2; assignedOp[3] = 4; maxCursors = 3;
        } else {
            for (int i = 0; i < 3; i++) selIconYpos -= 14;
            if (!c.regularDs) { assignedOp[0] = 0; assignedOp[1] = 1; assignedOp[2] = 4; maxCursors = 2; }
            else if (c.slotGbaFlashcard) { assignedOp[0] = 1; assignedOp[1] = 2; assignedOp[2] = 4; maxCursors = 2; }
            else if (c.gbar2) { assignedOp[0] = 1; assignedOp[1] = 4; maxCursors = 1; }
            else { assignedOp[0] = 1; assignedOp[1] = 3; assignedOp[2] = 4; maxCursors = 2; }
        }
    }
    count = maxCursors + 1; iconY = selIconYpos;
    for (int i = 0; i < 5; i++) op[i] = assignedOp[i];
}
int main() {
    int failures = 0, configs = 0, offered = 0;
    for (int bits = 0; bits < 128; ++bits) {
        Console c;
        c.kiosk = bits & 1; c.dsiFeatures = bits & 2; c.bothSdAndFlashcard = bits & 4; c.flashcardFound = bits & 8;
        c.regularDs = bits & 16; c.slotGbaFlashcard = bits & 32; c.gbar2 = bits & 64;
        ++configs;
        int op[5], count, iconY; oldItems(c, op, count, iconY);
        const Items it = items(c);
        auto fail = [&](const char *what) { if (failures < 12) std::printf("  FAIL: config %d: %s\n", bits, what); ++failures; };
        int ways = 0;
        for (int i = 0; i < it.count; ++i) ways += it.op[i] == SystemMenu;
        offered += ways;
        if (!c.regularDs && (ways != 1 || it.op[0] != SystemMenu)) fail("the way out is not there once and first");
        if (it.count != count) fail("the items changed in number");
        for (int i = 0; i < count; ++i) if (it.op[i] != op[i]) fail("an item moved or changed");
        if (it.iconY != iconY) fail("the list is not where it was");
        if (it.count > MaxItems || it.lastCursor() != it.count - 1) fail("more items than the menu has slots");
        // Rows: text at iconY + 4 + 28 i; the cursor 2 px above. Title at 16 (12 high), footer at 160.
        if (it.iconY + 4 - 2 < 16 + 12) fail("the first row runs into the title");
        if (it.iconY + 4 + 28 * (it.count - 1) + 12 > 160) fail("the last row runs into the footer");
    }
    std::printf("%d configurations; the way out offered in %d\n", configs, offered);
    std::printf(failures ? "FAIL\n" : "items ok\n");
    return failures ? 1 : 0;
}
"""


def function_body(src, signature):
    at = src.find(signature)
    if at < 0:
        return None
    depth, i = 0, src.index("{", at)
    for j in range(i, len(src)):
        if src[j] == "{":
            depth += 1
        elif src[j] == "}":
            depth -= 1
            if depth == 0:
                return src[i:j + 1]
    return None


def source_checks(browse, arm7, strings, mcu, main=None):
    main = (SRC / "main.cpp").read_text() if main is None else main
    fails = []
    menu = function_body(browse, "bool selectMenu(SwitchState scrn")   # the way in; its loop is a piece of its own (coldPages.h, ColdPageList)
    menu = menu and menu + (function_body(browse, "const unsigned askedOn) {") or "")
    if not menu:
        return ["selectMenu() not found"]
    if "NavSelectMenu::items(console)" not in menu:
        fails.append("selectMenu() does not take its items from navSelectMenuItems.h")
    if re.search(r"assignedOp\[\d\]\s*=\s*\d", menu):
        fails.append("selectMenu() still builds its own item list (two lists would drift)")
    if browse.count("STR_LEAVE_TO_SYSTEM_MENU") != 2 or "STR_DSI_MENU" in browse \
            or not re.search(r"assignedOp\[i\] == 0\) \{\s*printSmall\([^;]*consoleModel < 2\) \? STR_LEAVE_TO_SYSTEM_MENU : STR_3DS_HOME_MENU", menu) \
            or not re.search(r"case NavSelectMenu::SystemMenu: labels\[i\]=ms\(\)\.consoleModel<2\?STR_LEAVE_TO_SYSTEM_MENU:STR_3DS_HOME_MENU;", browse):
        fails.append("the way out does not carry its name in both drawings of the list")
    m = re.search(r"switch \(assignedOp\[selCursorPosition\]\) \{(.*?)\n\t\t\t\}", menu, re.S)
    if not m or not re.search(r"case 0:\s*default:\s*exitToSystemMenu\(\);\s*break;", m.group(1)):
        fails.append("A on the way out does not run exitToSystemMenu()")
    leave = function_body(browse, "void exitToSystemMenu(void) {")
    if not leave:
        fails.append("exitToSystemMenu() not found")
    else:
        steps = ["fadeType = false;", "navFlushSaveSettings();", "if (loader) {\n", "systemMenuStart(loader);", "navSystemMenuFailed();", "#endif\n\tif (!sdFound() || ms().launcherApp == -1) {",
                 "0x434E4C54", "0x4D454E55", "*(u32 *)(0x02000800) = 0;", 'if (access("sd:/hiya.dsi", F_OK) == 0 && access("sd:/title/00030017", F_OK) == 0) unlaunchSetHiyaBoot();',
                 "else if (const u32 title = systemMenuTitle())", "swiCRC16(0xFFFF, (void *)0x02000308, 0x18)", "unlaunchRomBoot(launcherPath);", "DC_FlushAll();", "fifoSendValue32(FIFO_USER_02, 1);"]
        at = [leave.find(s) for s in steps]
        if -1 in at or at != sorted(at):
            fails.append("exitToSystemMenu() does not go its steps in order: " + str([s for s, a in zip(steps, at) if a < 0] or "order"))
        if not leave.rstrip("} \n\t").split("\n")[-1].strip().startswith("fifoSendValue32(FIFO_USER_02, 1);") or "return;" in leave:
            fails.append("exitToSystemMenu() can end without the console's restart")
    said = function_body(browse, "static void navSystemMenuFailed() {")
    if not said or "navStartFailedBack(line)" not in said or not re.search(r"PAGE_SHOW\(pageSay\(Say::DsiMenu\), -1, true\) < 0\) navFileOpsQuestion\(line,", said):   # the page of wide tiles, or today's dialog
        fails.append("a DSi Menu that did not start is not said")
    handler = function_body(arm7, "static void menuValue32Handler(u32 value, void* data) {")
    # The handler only notes it (it runs inside an interrupt); the main loop does it, first thing in every turn.
    if not handler or not re.search(r"default:\s*returnRequest = true;", handler) \
            or not re.search(r"while \(!exitflag && !pmShouldReset\(\)\) \{\s*if \(returnRequest\) \{ returnRequest = false; ReturntoDSiMenu\(\); \}", arm7):
        fails.append("the ARM7 no longer answers FIFO_USER_02 value 1 with ReturntoDSiMenu()")
    ret = function_body(arm7, "void ReturntoDSiMenu() {")
    writes = re.findall(r"i2cWriteRegister\(0x4A, (0x[0-9A-Fa-f]+), (0x[0-9A-Fa-f]+)\)", ret or "")
    if [(int(a, 16), int(b, 16)) for a, b in writes] != [(0x70, 1), (0x11, 1)]:
        fails.append(f"ReturntoDSiMenu() is not the power chip's warm reset (0x70 = 1, then 0x11 = 1): {writes}")
    if mcu is not None:
        wb = re.search(r"McuReg_User0\s*=\s*(0x[0-9a-fA-F]+)", mcu)
        rst = re.search(r"McuReg_DoReset\s*=\s*(0x[0-9a-fA-F]+)", mcu)
        if not ("McuReg_WarmbootFlag = McuReg_User0" in mcu and wb and int(wb.group(1), 16) == 0x70 and rst and int(rst.group(1), 16) == 0x11):
            fails.append("the pinned Calico's mcuIssueReset() registers are not 0x70/0x11 any more")
    if "ms().launcherApp == 9" not in main or "ms().sysRegion == 9" in main:
        fails.append('the choice "launcher.dsi" leads to a file that is not there')
    for sig in ("void cardStart(const char *loader, bool again) {", "void systemMenuStart(const char *loader) {"):
        start = function_body(main, sig) or ""
        kept = start.find("if (!ini.SaveIniFile(BOOTSTRAP_INI)) { homePaperEnd(); gameWaitPower(false); return; }")
        if kept < 0 or start.count("SaveIniFile(") != 1 or not kept < start.find("runNdsFile("):
            fails.append(sig.split("(")[0].split()[-1] + "() starts the loader though its settings were not saved: the last game would start")
    if 'STRING(LEAVE_TO_SYSTEM_MENU, "Leave to DSi Menu")' not in strings:
        fails.append("the item's string is missing from language.inl")
    return fails


def main():
    ok = True
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "t.cpp").write_text(PROGRAM)
        r = subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", "-I", str(SRC), "-I", str(SRC.parent / "include"), "-o", str(td / "t"), str(td / "t.cpp")], capture_output=True, text=True)
        if r.returncode:
            print(r.stderr[:3000]); print("FAIL: does not compile"); return 1
        r = subprocess.run([str(td / "t")], capture_output=True, text=True)
        print(r.stdout.strip())
        ok = r.returncode == 0
    browse = (SRC / "fileBrowse.cpp").read_text()
    arm7 = ARM7.read_text()
    strings = (SRC / "language.inl").read_text()
    mcu = next((p.read_text() for p in CALICO_MCU if p.exists()), None)
    fails = source_checks(browse, arm7, strings, mcu)
    for f in fails:
        print("  FAIL:", f)
    ok = ok and not fails
    if not fails:
        print("the way out: save, the card's DSi Menu with Home, else a sentence, then the ARM7's ReturntoDSiMenu(): 0x70 = 1, 0x11 = 1"
              + (" (= the pinned Calico's mcuIssueReset registers)" if mcu else ""))
    if ok:   # the planted faults, every time
        leave = function_body(browse, "void exitToSystemMenu(void) {")
        def cutout(what, by=""):
            return browse.replace(leave, leave.replace(what, by))
        mutations = [
            ("nothing said when it comes back", cutout("navSystemMenuFailed();")),
            ("it gives up when it comes back", cutout("navSystemMenuFailed();", "navSystemMenuFailed(); return;")),
            ("nothing saved", cutout("navFlushSaveSettings();")),
            ("the wrong FIFO value", cutout("fifoSendValue32(FIFO_USER_02, 1);", "fifoSendValue32(FIFO_USER_02, 2);")),
            ("hiya.dsi without its files", cutout(' && access("sd:/title/00030017", F_OK) == 0')),
            ("the request only in the cache", cutout("DC_FlushAll();")),
            ("an older request left standing", cutout("*(u32 *)(0x02000800) = 0;")),
            ("the old name", browse.replace("consoleModel<2?STR_LEAVE_TO_SYSTEM_MENU", "consoleModel<2?STR_DSI_MENU")),
        ]
        caught = 0
        for what, text in mutations:
            if text == browse:
                print(f"  negative control '{what}': mutation did not apply"); return 1
            if source_checks(text, arm7, strings, mcu):
                caught += 1; print(f"  negative control '{what}': caught")
            else:
                print(f"  negative control '{what}': NOT CAUGHT")
        arm7_bad = arm7.replace("i2cWriteRegister(0x4A, 0x70, 0x01);", "")
        if source_checks(browse, arm7_bad, strings, mcu):
            caught += 1; print("  negative control 'no warm-boot flag': caught")
        else:
            print("  negative control 'no warm-boot flag': NOT CAUGHT")
        main_now = (SRC / "main.cpp").read_text()
        if source_checks(browse, arm7, strings, mcu, main_now.replace("ms().launcherApp == 9", "ms().sysRegion == 9")):
            caught += 1; print("  negative control 'launcher.dsi by the wrong setting': caught")
        else:
            print("  negative control 'launcher.dsi by the wrong setting': NOT CAUGHT")
        if source_checks(browse, arm7, strings, mcu, main_now.replace("if (!ini.SaveIniFile(BOOTSTRAP_INI)) { homePaperEnd(); gameWaitPower(false); return; }", "ini.SaveIniFile(BOOTSTRAP_INI);")):
            caught += 1; print("  negative control 'the last game starts from an old file': caught")
        else:
            print("  negative control 'the last game starts from an old file': NOT CAUGHT")
        header = (SRC / "navSelectMenuItems.h").read_text()
        bad = header.replace("set({SystemMenu, Settings, Device, Manual}, 4)", "set({SystemMenu, SystemMenu, Settings, Device, Manual}, 4)")
        with tempfile.TemporaryDirectory() as td:
            td = pathlib.Path(td)
            (td / "navSelectMenuItems.h").write_text(bad)
            (td / "t.cpp").write_text(PROGRAM)
            subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", "-I", str(td), "-I", str(SRC.parent / "include"), "-o", str(td / "t"), str(td / "t.cpp")], check=True)
            r = subprocess.run([str(td / "t")], capture_output=True, text=True)
            if r.returncode:
                caught += 1; print("  negative control 'two ways out again': caught")
            else:
                print("  negative control 'two ways out again': NOT CAUGHT")
        if caught != 12:
            print("FAIL: a negative control was not caught"); return 1
        print("negative controls: all 12 caught")
    if ok:
        print("PASS: one way out to the console's menu, first, by its name, and it always ends in the console's restart")
        return 0
    print("FAIL")
    return 1


if __name__ == "__main__":
    sys.exit(main())
