#!/usr/bin/env python3
"""The input arbiter as the menu wires it: navInput.cpp's own code, frame by frame.

  python3 tools/host-tests/input_wiring_test.py [--only NAME] [--verbose]

input_arbitration_test.py proves the arbiter and its table. This proves the
seam: navInput.cpp's OWN functions (the VBlank handler, the D-pad queue's poll
and enable, the key catcher's hand-over and launch, the arbiter's API) are cut
out of the source and compiled into input_wiring_test.cpp with the real
NavDpad and NavKeyCatcher (navInput.h), the real NavArbiterWiring
(navArbiterWiring.h) and the real arbiter and table. Only the pad read, the IRQ
mask and the trace are stand-ins. It checks: paging at once with no computer
linked and held back only while the lock is live; a shoulder pressed between a
VBlank and the loop's own poll judged before the D-pad queue sees it; the
lock's 0.5 s ring; rollover order; a dialog, a carry and a launch owning the
pad; a page decided while the queue is off dropped and counted; nothing paged
under SELECT; and, over 4,000 random scripts with no computer linked, the D-pad
queue delivering exactly what it delivered before the arbiter existed.

What the host cannot run - fileBrowse.cpp's browse loop calling this seam - gets
tripwires: the lines that must be there, in the order that matters.

Then the negative controls: each breaks one piece of the seam in a scratch copy
and the check that names it must FAIL. Writes only into a temporary directory.
Exit 0 only if everything passed.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SOURCE = ROOT / "romsel_dsimenutheme" / "arm9" / "source"
NAVINPUT = SOURCE / "navInput.cpp"
FILEBROWSE = SOURCE / "fileBrowse.cpp"
DIALOG = SOURCE / "navDialogInput.h"
WIRING = SOURCE / "navArbiterWiring.h"
HARNESS = HERE / "input_wiring_test.cpp"
OVERVIEW = SOURCE / "gameOverview.cpp"
MAIN = SOURCE / "main.cpp"
TILEPAGE = SOURCE / "graphics" / "tilePageMenu.cpp"

GLUE_FUNCTIONS = ["navPadBackToRow", "judge", "readPad", "sampleArrows", "sampleArrowsNow", "navInputEnable", "navInputEnabled",
                  "navInputVBlank", "navArbiterOwn", "navArbiterEnter", "navArbiterContext", "navArbiterConditionBits", "navInputLidClosed", "navDialogTake", "navArbiterConditions", "navArbiterTake", "navArbiterRing",
                  "navArbiterJudge", "brightnessHandler", "navConsoleEventsEnable", "navArbiterBrightnessService",
                  "navConsolePostPowerTap", "navConsoleEventTake", "navInputPoll", "navInputPending", "navInputStepDue", "navInputButtonFirst", "navKeyCatcherBusyBut", "navKeyCatcherResync", "navModalButtonsBegin", "navModalButtonsTake",
                  "navKeyCatcherEnd", "navKeyCatcherViewBuilding", "navKeyCatcherViewReady", "navKeyCatcherSuspend", "navKeyCatcherTake",
                  "navKeyCatcherViewChanging", "navKeyCatcherKeys", "navCarryButtonsBegin", "navCarryButtonsTake",
                  "navCarryButtonsEnd", "navReaderInputBegin"]


def strip_comments(text):
    """Blank out // and /* */ comments and string literals, keeping line breaks."""
    out, i, n = [], 0, len(text)
    while i < n:
        c, nxt = text[i], text[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            j = text.find("\n", i); j = n if j < 0 else j
            out.append(" " * (j - i)); i = j
        elif c == "/" and nxt == "*":
            j = text.find("*/", i + 2); j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j])); i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            j = min(j + 1, n)
            out.append(" " * (j - i)); i = j
        else:
            out.append(c); i += 1
    return "".join(out)


def function(code, name):
    """The definition (not a declaration) of `name`, whole."""
    for m in re.finditer(r"^(?:static\s+)?(?:void|unsigned|bool|uint32_t|int)\s+" + name + r"\s*\(", code, re.M):
        brace, semi = code.find("{", m.end()), code.find(";", m.end())
        if brace < 0 or (0 <= semi < brace):
            continue
        end, depth = brace + 1, 1
        while depth:
            depth += (code[end] == "{") - (code[end] == "}")
            end += 1
        return code[m.start():end]
    raise ValueError("navInput.cpp has no definition of %s()" % name)


def glue(navinput):
    """navInput.cpp's own pieces, in an order the harness can compile."""
    asserts = re.findall(r"^static_assert\(.*?\);\s*$", navinput, re.M | re.S)
    if len(asserts) < 2:
        raise ValueError("navInput.cpp lost its static_asserts on the key bits")
    decl = re.search(r"^static NavArbiterWiring wiring;$", navinput, re.M)
    if not decl:
        raise ValueError("navInput.cpp has no 'static NavArbiterWiring wiring;'")
    block = re.search(r"^// ==== BEGIN console events.*?^// ==== END console events ====$", navinput, re.M | re.S)
    if not block:
        raise ValueError("navInput.cpp lost its console-events block")
    masks = []
    for name in ("NavCatcherMask", "NavCatcherViewBound"):
        match = re.search(r"^static const unsigned " + name + r"\s*=\s*[^;]+;", navinput, re.M)
        if not match:
            raise ValueError("navInput.cpp has no %s definition" % name)
        masks.append(match.group(0))
    parts = asserts + [decl.group(0), block.group(0)] + masks + [function(navinput, f) for f in GLUE_FUNCTIONS]
    return "\n".join(parts)


def body_of(code, name):
    return strip_comments(function(code, name))


def structure(navinput, filebrowse, overview=None):
    """Tripwires for what the host cannot run. Returns failure lines."""
    bad = []
    if overview is None:
        overview = OVERVIEW.read_text()
    ov = strip_comments(overview)
    for needle, why in (("NavDpadPause dpadPause;", "Details must pause the D-pad queue while it owns the pad: its arrows would replay into Browse after it closes (lane/sheet-press-leak)"),
                        ("navArbiterOwn(interiorView && !comesRound ? NavArb::CtxInterior : NavArb::CtxDetails);", "Details must own the pad (the case's inside apart, once it has come round)"),
                        ("const unsigned down = ((keysDown() & ~modalEdgeKeys) | edges) & ~decided, held = keysHeld() & ~decided;", "Details must mask what the arbiter decided out of its own reads (its edge keys come from the VBlank latch, lane/lost-press)"),
                        ("if (action == NavArb::ActCoverInspect) coverRequested = true;", "the cover must open on the arbiter's SELECT tap"),
                        ("if (!interiorView && coverRequested && caseHere && !drawnBox && sides > 0) {", "the cover must open on the arbiter's SELECT tap, not on SELECT's press"),
                        ("navArbiterBrightnessService(dsiBrightness);", "Details must ask the ARM7 to watch the backlight while SELECT matters")):
        if needle not in ov:
            bad.append("gameOverview.cpp: " + why)
    if "down & KEY_SELECT" in ov:
        bad.append("gameOverview.cpp: SELECT's press is read again beside the arbiter's tap")
    nav = strip_comments(navinput)
    if "REG_KEYINPUT" in nav:
        bad.append("navInput.cpp reads REG_KEYINPUT itself: every sampler must get readPad()'s judged read")
    # sampleKeysForTrace() is the raw read: only readPad(), the hand-overs and navArbiterOwn() may take it.
    allowed = ["readPad", "navKeyCatcherResync", "navKeyCatcherEnd", "navArbiterOwn", "navArbiterEnter", "sampleKeysForTrace", "navInputVBlank",
               "navReaderInputBegin"]
    spans = []
    for name in allowed:
        try:
            f = function(navinput, name)
            start = navinput.index(f)
            spans.append((start, start + len(f)))
        except ValueError:
            pass
    for m in re.finditer(r"sampleKeysForTrace\(\)", nav):
        if not any(a <= m.start() < b for a, b in spans) and not nav[max(0, m.start() - 40):m.start()].rstrip().endswith("static unsigned"):
            line = nav.count("\n", 0, m.start()) + 1
            bad.append("navInput.cpp:%d reads the raw pad outside readPad(): a sampler there would see a press the arbiter decided" % line)
    try:
        vb = body_of(navinput, "navInputVBlank")
        judged = vb.find("judge(")
        samplers = [i for i in (vb.find(x) for x in ("reader.sample", "sampleCancel", "catcher.sample", "carryButtons.sample", "modalButtons.sample", "sampleArrows")) if i >= 0]
        if judged < 0 or "takeConsoleEvents()" not in vb[judged:judged + 80] or (samplers and min(samplers) < judged):
            bad.append("navInputVBlank() must judge the pad, with the console's events, before any sampler reads it")
        if "sampleArrows(keys)" not in vb:
            bad.append("navInputVBlank() must give the D-pad queue the judged read (sampleArrows(keys))")
    except ValueError as e:
        bad.append(str(e))
    fb = strip_comments(filebrowse)
    # A publication helper can also mark its row ready. This tripwire belongs
    # to the input-taking Browse loop, not the first ready call in the file.
    browse = fb.find("std::string browseForFile(")
    ready = fb.find("navKeyCatcherViewReady();", max(browse, 0))
    own = fb.find("navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);", max(ready, 0))
    if browse < 0 or ready < 0 or own < 0 or not (0 < own - ready < 400):
        bad.append("fileBrowse.cpp: the browse loop must name itself the owner (Browse/Recent) right after navKeyCatcherViewReady()")
    # The browse loop is anchored on its own D-pad poll (the SELECT menu makes
    # some of the same calls earlier in the file).
    poll = fb.find("navMove = navInputPoll(&navMoveRepeat);")
    cond = fb.rfind("navArbiterConditions(navArbiterBrowseConditions());", 0, max(poll, 0))
    if cond < 0 or poll < 0 or not (0 < poll - cond < 1200):
        bad.append("fileBrowse.cpp: the browse loop must set the arbiter's conditions on every pass, before its navInputPoll()")
    scan = fb.find("held = keysDownRepeat();", fb.find("navArbiterConditions(navArbiterBrowseConditions());"))
    judge = fb.find("const unsigned navDecided = navArbiterJudge();", max(scan, 0))
    if scan < 0 or judge < 0 or judge - scan > 400 or "pressed &= ~navDecided;" not in fb[judge:judge + 200]:
        bad.append("fileBrowse.cpp: the browse loop must mask what the arbiter decided out of its own keysDown(), right after reading it")
    if "while (held & KEY_SELECT)" in fb or "fifoSendValue32(FIFO_USER_04" in fb:
        bad.append("fileBrowse.cpp: the old SELECT loop (or its own brightness request) is back beside the arbiter's")
    for needle, why in (("else if (action == NavArb::ActSelectMenu) navSelectMenuRequested = true;", "a SELECT tap must reach the dispatch"),
                        ("else if (action == NavArb::ActDefaultFolder) navDefaultFolderRequested = true;", "SELECT+X must reach the dispatch"),
                        ("navArbiterBrightnessService(dsiFeatures() && ms().consoleModel < 2);", "the ARM7 must be asked to watch the backlight while SELECT matters"),
                        ("if (held || navSelectMenuRequested || navDefaultFolderRequested) break;", "a SELECT decision must wake the dispatch"),
                        ("navConsoleEventsEnable(dsiFeatures() && !sys().i2cBricked());", "the volume level must be watched for the HUD where the chip can be read")):
        if needle not in fb:
            bad.append("fileBrowse.cpp: " + why)
    for needle, why in (("NavDialogInput dialogInput(NavArb::CtxSelectMenu, navArbiterBrowseConditions());", "the SELECT menu must own the pad, under Browse's conditions"),
                        ("pressed = dialogInput.take();", "the SELECT menu must consume registry intents"),
                        ("if (pressed == NavArb::ActMenuClose) {", "the SELECT menu must close on B or the arbiter's SELECT tap, not on SELECT's press")):
        if needle not in fb:
            bad.append("fileBrowse.cpp: " + why)
    if "wiring.own(NavArb::CtxReader" not in nav:
        bad.append("navInput.cpp: the reader must own the pad (a SELECT tap there is not Details')")
    if "pressed = (pressed & ~navKeyCatcherKeys()) | navCaught;" not in fb or "held    = (held    & ~navKeyCatcherKeys()) | navCaught;" not in fb:
        bad.append("fileBrowse.cpp: Browse must replace every catcher-owned key in pressed and held with the catcher's delivery")
    if not re.search(r"if \(navHookHoldLive\(\)\) cond \|= NavArb::FHookHold;", fb):
        bad.append("fileBrowse.cpp: FHookHold must come from navHookHoldLive()")
    merge = fb.find("navHookKeys(keysHeld(), &pressed, &held);", max(poll, 0))
    take = fb.find("(action = navArbiterTake()) != 0", max(poll, 0))
    toggle = fb.find("if (action == NavArb::ActHookHold) navHookHoldDone();", max(poll, 0))
    ring = fb.find("navHookHoldRing(navArbiterRing());", max(poll, 0))
    if min(merge, take, toggle, ring) < 0 or not (take < toggle < ring < merge and merge - take < 800):
        bad.append("fileBrowse.cpp: the browse loop must read the arbiter's decisions (the lock) and its ring right before a hook adds its keys")
    # (caseGone: in Home a picture of the case went out by itself, late; the menu has no such thing)
    if ("if (waitFrame && !caseGone && !(yieldToNavInput && (navInputPending() || navInputStepDue()))) {" not in strip_comments(MAIN.read_text())
            or "constexpr bool caseGone = false;" not in MAIN.read_text()):
        bad.append("main.cpp: bgOperations() must not wait for another refresh when a press waits or a held arrow's step is due, and only in the browse loop (yieldToNavInput)")
    resync = [m.start() for m in re.finditer(r"navKeyCatcherResync\(true\);", fb)]
    carry = fb.find("navArbiterOwn(NavArb::CtxCarry);")
    if carry < 0 or not any(0 < carry - r < 300 for r in resync):
        bad.append("fileBrowse.cpp: the carry must name itself the owner right after its navKeyCatcherResync(true), which leaves it the arrows")
    return bad


def build_and_run(scratch, navinput, wiring_text, verbose=False, dialog_text=None, page_text=None):
    """Returns (compiled, exit code, output)."""
    scratch.mkdir(parents=True, exist_ok=True)
    src = scratch / "src"
    src.mkdir(exist_ok=True)
    shutil.copy(SOURCE / "navInput.h", src / "navInput.h")
    (src / "navDialogInput.h").write_text(dialog_text if dialog_text is not None else (SOURCE / "navDialogInput.h").read_text())
    (src / "gameWait.h").write_text("#pragma once\ninline bool gameWaitQuestion(bool) { return false; }\n")   # whose POWER is while a sheet stands: launch_power_test.py
    shutil.copy(SOURCE / "navConsoleEvents.h", src / "navConsoleEvents.h")
    (src / "navArbiterWiring.h").write_text(wiring_text)
    try:
        harness = HARNESS.read_text()
        if harness.count("// NAVINPUT_GLUE") != 1:
            raise ValueError("input_wiring_test.cpp must hold exactly one glue marker")
        if harness.count("// TILEPAGE_GLUE") != 1:
            raise ValueError("input_wiring_test.cpp must hold exactly one place for tilePagePad()")
        page = function(page_text if page_text is not None else TILEPAGE.read_text(), "tilePagePad")
        code = harness.replace("// NAVINPUT_GLUE", glue(navinput)).replace("// TILEPAGE_GLUE", page)
    except ValueError as e:
        return False, 1, "FAIL: [GLUE] %s\n" % e
    test = scratch / "input_wiring_test.cpp"
    test.write_text(code)
    cxx = shutil.which("clang++") or shutil.which("g++")
    if not cxx:
        raise SystemExit("FAIL: no C++ compiler (clang++ or g++) on PATH")
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "-fno-omit-frame-pointer",
             "-Wno-unused-function", "-Wno-unused-variable"]
    if cxx.endswith("clang++"):
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
    p = subprocess.run([cxx, *flags, "-I", str(src), "-I", str(ROOT / "universal" / "include"),
                        str(test), "-o", str(scratch / "t")], capture_output=True, text=True)
    if p.returncode:
        return False, 1, p.stderr
    r = subprocess.run([str(scratch / "t")], capture_output=True, text=True, timeout=600)
    return True, r.returncode, r.stdout + r.stderr


# name, file ("navInput.cpp", "navArbiterWiring.h", "navDialogInput.h" or "fileBrowse.cpp"), old, new, tag that must fail, what it models
CONTROLS = [
    ("step-due-with-the-queue-off", "navInput.cpp",
     "    if (!active) return false;   // the queue is off: nobody takes the step\n", "",
     "STEP", "a theme without the queue: nobody takes the step, and the loop never waits again"),
    ("step-due-a-refresh-early", "navInput.cpp",
     "dpad.due(vblankCount);", "dpad.due(vblankCount + 1);",
     "STEP", "the loop goes round without a wait before the step has come"),
    ("sheet-arrows-replay", "navDialogInput.h",
     "    NavDpadPause dpad;   // given back after the owner is (members go last)\n", "    struct { void end() {} } dpad;\n",
     "MODAL", "a sheet leaves Browse's D-pad queue sampling: arrows pressed in Preferences move Browse after it closes"),
    ("held-arrow-repeats-after-sheet", "navInput.cpp",
     "    dpad.reset(keys, vblankCount, heldIsStale);", "    dpad.reset(keys, vblankCount); (void)heldIsStale;",
     "MODAL", "an arrow held as a sheet closes starts repeating in Browse 18 frames later"),
    ("closed-sheet-keeps-the-pad", "navDialogInput.h",
     "        navPadBackToRow();\n", "",
     "MODAL", "a press while the closed sheet still goes away is lost"),
    ("early-b-keeps-the-pad", "navInput.cpp",
     "navEarlyLeave = false; showdialogbox = false; navPadBackToRow(); }", "navEarlyLeave = false; showdialogbox = false; }",
     "MODAL", "a press right after the B that leaves Details is lost"),
    ("one-b-twice", "navInput.cpp",
     "    keysBefore |= result & modalButtons.level & KEY_B;", "    //",
     "MODAL", "the B that shuts the open case leaves Details too"),
    ("details-arrows-replay", "gameOverview.cpp",
     "\tNavDpadPause dpadPause;\n", "",
     "FILE", "Details leaves Browse's D-pad queue sampling while it turns and scrolls the case"),
    ("modal-exit-keeps-catcher-bank", "navDialogInput.h",
     "        navKeyCatcherResync();\n        navArbiterEnter(previous,",
     "        navArbiterEnter(previous,",
     "MODAL", "the B that answered a modal opened from Browse's idle wait is delivered to Browse again"),
    ("modal-take-stale-latch", "navInput.cpp",
     "    scanKeys();   // libnds's latch only",
     "    // libnds's latch only",
     "MODAL", "keysHeld() stays as it was when the modal opened (a phantom edge on return)"),
    ("modal-same-context-reuse", "navInput.cpp",
     "wiring.arb.setContext(ctx, conditions, keys & NavArb::Physical & ~behind, vblankCount);",
     "wiring.own(ctx, keys, vblankCount); (void)conditions;",
     "MODAL", "a nested dialog must have a fresh generation even when the context name is unchanged"),
    ("poll-reads-raw", "navInput.cpp",
     "    sampleArrows(readPad());\n",
     "    sampleArrows(sampleKeysForTrace());\n",
     "RACE", "the loop's poll feeds the D-pad queue the raw pad: a shoulder pressed mid-frame pages before the lock can hold it"),
    ("vblank-reads-raw", "navInput.cpp",
     "        sampleArrows(keys);\n        if (!waiting",
     "        sampleArrows(raw);\n        if (!waiting",
     "PAGE", "the VBlank feeds the D-pad queue the raw pad: a linked shoulder pages on its press and the lock pages too"),
    ("nothing-owned", "navArbiterWiring.h",
     "static constexpr uint32_t Owned = NavArb::KL | NavArb::KR;",
     "static constexpr uint32_t Owned = 0;",
     "LOCK", "no claim is honoured: the lock's shoulders page on the way to it"),
    ("queue-sampled-first", "navInput.cpp",
     "    const unsigned keys = judge(raw, takeConsoleEvents());\n",
     "    if (active) dpad.sample(raw & ~wiring.mask, vblankCount);\n    const unsigned keys = judge(raw, takeConsoleEvents());\n",
     "ORDER", "the D-pad queue samples before the arbiter pushes its page: the arrow overtakes the page it caused"),
    ("dialog-keeps-browse", "navInput.cpp",
     "    wiring.own(NavArb::CtxDialog,keys,vblankCount);\n",
     "",
     "OWNER", "a dialog takes the pad but Browse's rows stay live: L+R locks from inside the dialog"),
    ("launch-keeps-browse", "navInput.cpp",
     "    wiring.own(NavArb::CtxCommitted,sampleKeysForTrace(),vblankCount);\n",
     "",
     "OWNER", "a launch is committed but Browse's rows stay live: L+R locks during the hand-off"),
    ("owner-restarts-every-pass", "navArbiterWiring.h",
     "if (ctx != arb.context()) arb.setContext(",
     "if (true) arb.setContext(",
     "LOCK", "naming the owner on every pass starts a new context each time: no chord ever forms"),
    ("volume-never-read", "navInput.cpp",
     "            if (lastVolume >= 0 && volume != lastVolume) events |= volume > lastVolume ? NavArb::EVolUp : NavArb::EVolDown;",
     "            (void)0;",
     "HUD", "the volume level is never compared: no volume event reaches the HUD"),
    ("end-press-unsigned", "navInput.cpp",
     "            if (volumeEndPressed) e.sign = endSign(lastVolume, 31);",
     "            (void)0;",
     "HUD", "a volume press at an end reaches the HUD without its direction: the pill shows but never bumps"),
    ("end-press-dropped", "navInput.cpp",
     "        if (lastVolumeEnds >= 0 && ends != lastVolumeEnds) {",
     "        if (false) {",
     "HUD", "the ARM7's end-press count is never read: a press at 31 or 0 shows nothing"),
    ("hud-queue-keeps-oldest", "navInput.cpp",
     "    if (consoleCount >= 8) { consoleHead = (consoleHead + 1) % 8; --consoleCount; ++consoleOverflow; }",
     "    if (consoleCount >= 8) { ++consoleOverflow; return; }",
     "HUD", "a full queue keeps the oldest events: the HUD would first see minutes-old ones"),
    ("page-pushed-while-off", "navInput.cpp",
     "        return active && dpad.push(bit, vblankCount);",
     "        return dpad.push(bit, vblankCount);",
     "QUEUE", "a page decided while the D-pad queue is off is queued anyway"),
    ("no-conditions", "fileBrowse.cpp",
     "				navArbiterConditions(navArbiterBrowseConditions());\n",
     "",
     "FILE", "the browse loop never tells the arbiter the lock is live (or that it stopped being live)"),
    ("drain-after-merge", "fileBrowse.cpp",
     "				navHookHoldRing(navArbiterRing());\n",
     "",
     "FILE", "the ring's click is never played"),
    ("carry-not-owned", "fileBrowse.cpp",
     "				navArbiterOwn(NavArb::CtxCarry);\n",
     "",
     "FILE", "a carry stays Browse to the arbiter: its page turns wait for a lock that is not there"),
    ("lockable-not-asked", "fileBrowse.cpp",
     "	if (navHookHoldLive()) cond |= NavArb::FHookHold;\n",
     "",
     "FILE", "the lock is never live"),
    ("modifier-claims-ignored", "navArbiterWiring.h",
     "        mask = (arb.claimed() & Owned) | arb.modifierClaimed();",
     "        mask = arb.claimed() & Owned;",
     "SELECT", "the keys under SELECT reach the key catcher and keysDown(): SELECT+A activates, SELECT+X lifts"),
    ("browse-y-not-caught", "navInput.cpp",
     "static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START;",
     "static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_X | KEY_START;",
     "BROWSE", "a four-frame Y press inside a slow Browse pass disappears"),
    ("browse-x-not-caught", "navInput.cpp",
     "static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START;",
     "static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_Y | KEY_START;",
     "BROWSE", "a four-frame X press inside a slow Browse pass disappears"),
    ("browse-start-not-caught", "navInput.cpp",
     "static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_START;",
     "static const unsigned NavCatcherMask = KEY_A | KEY_B | KEY_X | KEY_Y;",
     "BROWSE", "a four-frame START press inside a slow Browse pass disappears"),
    ("browse-y-crosses-view", "navInput.cpp",
     "static const unsigned NavCatcherViewBound = KEY_A | KEY_X | KEY_Y | KEY_START;",
     "static const unsigned NavCatcherViewBound = KEY_A | KEY_X | KEY_START;",
     "BROWSE", "an undelivered Y press acts on a newly built page"),
    ("browse-merge-omitted", "fileBrowse.cpp",
     "pressed = (pressed & ~navKeyCatcherKeys()) | navCaught;",
     "pressed = (pressed & ~(KEY_A | KEY_B)) | navCaught;",
     "FILE", "Browse's pressed merge still reads raw X, Y and START"),
    ("no-brightness-event", "navInput.cpp",
     "    if (brightnessReported) { brightnessReported = false; events |= NavArb::EBrightness; }",
     "    if (brightnessReported) { brightnessReported = false; }",
     "SELECT", "the ARM7's brightness report never reaches the arbiter: SELECT+VOL opens the SELECT menu"),
    ("level-button-unheard", "navInput.cpp",
     "    if (levelButton) { levelButton = false; wiring.arb.levelPressed(); }",
     "    if (levelButton) { levelButton = false; }",
     "HUD", "a chip that moves the level late: SELECT+VOL opens the SELECT menu"),
    ("brightness-never-asked", "navInput.cpp",
     "    if (want && !watching) { fifoSendValue32(FIFO_USER_04, 1); asked = true; }",
     "    if (false) { fifoSendValue32(FIFO_USER_04, 1); asked = true; }",
     "SELECT", "the ARM7 is never asked to watch the backlight"),
    ("keysdown-unmasked", "fileBrowse.cpp",
     "					pressed &= ~navDecided;\n",
     "",
     "FILE", "the browse loop reads SELECT+X's X as a lift"),
    ("old-select-loop-back", "fileBrowse.cpp",
     "			if (navDefaultFolderRequested) {",
     "			while (held & KEY_SELECT) { held = 0; }\n			if (navDefaultFolderRequested) {",
     "FILE", "the old SELECT loop runs beside the arbiter's SELECT"),
    ("cover-on-press", "gameOverview.cpp",
     "        if (!interiorView && coverRequested && caseHere && !drawnBox && sides > 0) {",
     "        if (!interiorView && (down & KEY_SELECT) && caseHere && !drawnBox && sides > 0) {",
     "FILE", "Details opens the cover on SELECT's press again: brightening the screen there opens it (C4)"),
    ("select-menu-closes-on-press", "fileBrowse.cpp",
     "		if (pressed == NavArb::ActMenuClose) {",
     "		if ((pressed & KEY_B) || (pressed & KEY_SELECT)) {",
     "FILE", "the SELECT menu closes on SELECT's press again"),
    ("reader-not-owned", "navInput.cpp",
     "    wiring.own(NavArb::CtxReader, sampleKeysForTrace(), vblankCount);\n",
     "",
     "SELECT", "the reader keeps Details' rows: a SELECT tap while reading reopens the cover"),
    ("browse-not-owned", "fileBrowse.cpp",
     "			navArbiterOwn(navLibraryRecent() ? NavArb::CtxRecent : NavArb::CtxBrowse);\n\t\t\tnavKeyTraceDrain();\n",
     "\t\t\tnavKeyTraceDrain();\n",
     "FILE", "after a dialog the arbiter never gives the pad back to Browse: no lock, no held-back shoulders"),
    ("button-order-lost", "navInput.cpp",
     "(!dpad.pending() || (int32_t)(catcher.slotAt[0] - dpad.oldestAt()) < 0)", "true",
     "ORDER", "Y behind a step opens Details of the tile that is being left"),
    ("arrows-run-on", "navInput.cpp",
     "    if (!readsArrows) active=false;\n", "    (void)readsArrows;\n",
     "ORDER", "an arrow pressed in Details moves the row after it"),
    ("sheet-forgets-b", "navDialogInput.h",
     "navArbiterEnter(context, this->base, behind);", "navArbiterEnter(context, this->base); (void)behind;",
     "ORDER", "a B right behind the press that opens a sheet leaves the sheet open"),
    ("select-forgets-b", "navInput.cpp",
     "catcher.answersBeside(KEY_SELECT, it.frame - NavArb::Arbiter::TapGrace);", "{}",
     "ORDER", "a B right behind SELECT leaves the SELECT menu open"),
    ("home-b-overtakes", "navInput.cpp",
     "((catcher.pending()|catcher.answering)&~keys)!=0", "(catcher.pending()&~keys)!=0",
     "ORDER", "B closes Home while the loop is still opening Details for the Y before it"),
    ("page-hides-select", "tilePageMenu.cpp",
     "	return TilePage::keys(pad, pen.px, pen.py) | select;", "	return TilePage::keys(pad, pen.px, pen.py); (void)select;",
     "SELECT", "SELECT held for the brightness closes Your DSi: the arbiter sees it go down and up at once"),
    ("page-out-of-a-notice-hides-select", "tilePageMenu.cpp",
     "	if (stage == On && w->pill) return pad & KEY_SELECT;", "	if (stage == On && w->pill) return 0;",
     "SELECT", "the same while the page opens out of a notice"),
    ("page-in-the-making-hides-select", "tilePageMenu.cpp",
     "	if (stage != On) return select;", "	if (stage != On) return 0; (void)select;",
     "SELECT", "the same while the page is made ready"),
    ("browse-not-ready", "fileBrowse.cpp",
     "\t\t\t// holding is not read as a fresh press.\n\t\t\tnavKeyCatcherViewReady();\n",
     "\t\t\t// holding is not read as a fresh press.\n",
     "FILE", "a ready call in a file-operation helper must not hide a missing Browse input hand-off"),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", help="run only this negative control")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()
    navinput, filebrowse, wiring_text = NAVINPUT.read_text(), FILEBROWSE.read_text(), WIRING.read_text()
    overview = OVERVIEW.read_text()
    ok = True
    scratch = Path(tempfile.mkdtemp(prefix="input-wiring-"))
    try:
        if not args.only:
            problems = structure(navinput, filebrowse, overview)
            for p in problems:
                print("FAIL: [FILE]", p)
            if problems:
                ok = False
            else:
                print("PASS: [FILE] navInput.cpp gives every sampler the judged read; fileBrowse.cpp names the owner, "
                      "sets the conditions, reads the lock before a hook adds its keys, and the carry owns its pad")
            built, code, out = build_and_run(scratch / "real", navinput, wiring_text)
            if not built:
                print(out)
                print("FAIL: the harness does not build against navInput.cpp")
                ok = False
            else:
                lines = out.splitlines()
                print("\n".join(l for l in lines if args.verbose or l.startswith(("FAIL", "SUMMARY", "PASS: [SAME]"))))
                if code != 0 or not re.search(r"^SUMMARY: \d+ checks, 0 failures$", out, re.M):
                    print("FAIL: the wiring failed on the real navInput.cpp")
                    ok = False
                else:
                    passed = sum(1 for l in lines if l.startswith("PASS:"))
                    print("PASS: navInput.cpp's own glue, the real D-pad queue and key catcher, the real arbiter: %d scenarios" % passed)
        caught = 0
        chosen = [c for c in CONTROLS if not args.only or c[0] == args.only]
        for name, fname, old, new, tag, what in chosen:
            texts = {"navInput.cpp": navinput, "navArbiterWiring.h": wiring_text, "fileBrowse.cpp": filebrowse, "gameOverview.cpp": overview,
                     "navDialogInput.h": DIALOG.read_text(), "tilePageMenu.cpp": TILEPAGE.read_text()}
            n = texts[fname].count(old)
            if n != 1:
                print("FAIL: %s: its text occurs %d times in %s (must be once)" % (name, n, fname))
                ok = False
                continue
            texts[fname] = texts[fname].replace(old, new)
            failed = set()
            if tag == "FILE":
                if structure(texts["navInput.cpp"], texts["fileBrowse.cpp"], texts["gameOverview.cpp"]):
                    failed.add("FILE")
            else:
                built, code, out = build_and_run(scratch / name, texts["navInput.cpp"], texts["navArbiterWiring.h"],
                                                 dialog_text=texts["navDialogInput.h"], page_text=texts["tilePageMenu.cpp"])
                if not built:
                    print("FAIL: %s does not build:\n%s" % (name, out[:1500]))
                    ok = False
                    continue
                failed = set(re.findall(r"^FAIL: \[([A-Z]+)\]", out, re.M))
                if args.verbose:
                    print(out)
            if tag in failed:
                caught += 1
                print("PASS: %s caught by %s  (%s)" % (name, ", ".join(sorted(failed)), what))
            else:
                print("FAIL: %s (%s) was not caught: failing checks %s, expected %s" % (name, what, sorted(failed) or "none", tag))
                ok = False
        print("negative controls: %d of %d caught" % (caught, len(chosen)))
        if caught != len(chosen):
            ok = False
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
