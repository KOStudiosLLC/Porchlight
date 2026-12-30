#!/usr/bin/env python3
"""Reordering: per-folder order, reset, cancel, failed saves, the Back tile.

The owner's decisions of 2026-09-22 for reordering (see navFolderOrder.h) are
proved here against the menu's own headers - navFolderOrder.h and
navFolderOrderStore.h, included, not modelled - and the REAL
universal/source/common/inifile.cpp, over real files in a scratch directory.

The store reaches the card only through an Io (navFileOpsIo.h); the test hands
it its own card access over real files with switches in front
(nav_reorder_test.cpp FaultIo), so the failures a DSi card can produce are real
failures underneath the real store: a locked card (every write refused), a card
that fills up half way through a write (and says it took it all), a card that
refuses the final write (only the close says so), a card that gives out while
the old file is put back, a file that cannot be read.

The carry's keys are proved the same way: the real VBlank queue and button
latch from navInput.h, sampled frame by frame, with the carry loop's pass
(CarryKeys) run whenever the loop is free and each step blocking it - side by
side with a model of the loop as it was, which lost the same taps.

What the host cannot run - fileBrowse.cpp wiring those proofs into the menu -
gets tripwires: the lines that must be there, checked in the source.

Then the negative controls: the same test is rebuilt against copies of the
headers with one promise broken at a time - no read-back, no restore, a failed
restore trusted, the listing moved before the save, a liftable Back tile, a
drop that overtakes queued taps, and so on - and each broken copy must FAIL the
checks that name that promise. A proof that cannot fail is not a proof.

  python3 tools/host-tests/nav_reorder_test.py

Writes only into a temporary directory. Exits non-zero on any failed check,
any negative control that passes, or any build problem.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
UNI = ROOT / "universal"
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"

# (description, header, text, replacement, a check the break must fail)
MUTANTS = [
    ("the save is not read back", "navFolderOrderStore.h",
     "\t\treturn proved_(next, holds);\n\t}", "\t\treturn true;\n\t}",
     "unstorable folder path: reported as a failed save"),
    ("a failed save does not put the file back", "navFolderOrderStore.h",
     "if (NavFileOps::replaceFile(io(), path_, base.text()) != NavFileOps::Err::Ok) return false;", "return false;",
     "unstorable folder path: reported as a failed save, file untouched"),
    ("a put-back that did not take goes unnoticed", "navFolderOrderStore.h",
     "cardCutOff_ = !putBack_(base, existed);", "putBack_(base, existed);",
     "card giving out, then a good save: after a restart nds, gba and snes all have their orders"),
    ("a card file that is not the menu's is trusted again", "navFolderOrderStore.h",
     "if (cardCutOff_) {", "if (false) {",
     "card giving out, then a good save: after a restart nds, gba and snes all have their orders"),
    ("the save starts from the copy read at boot", "navFolderOrderStore.h",
     "} else if (!readCard_(base, existed)) {\n\t\t\treturn false;\n\t\t}", "} else {\n\t\t\tload_();\n\t\t\tbase = ini_;\n\t\t}",
     "boot read failed: the save kept every other folder's order"),
    ("a row made without the folder's order is saved over it", "navFolderOrderStore.h",
     "if (ofRow && isBlind_(folder) && base.HasItem(Section, folder)) {", "if (false) {",
     "boot read failed: a row made without the folder's order is not saved over it"),
    ("a row that was saved still counts as one without its order", "navFolderOrderStore.h",
     "seen_(folder);   // the order on the card is this very row's", "",
     "boot read failed: a folder without an order is arranged twice in one row"),
    ("the listing moves before the save", "navFolderOrder.h",
     "\tif (!save(names)) return Drop::SaveFailed;\n\tmove(listing, carry.origin, carry.target);",
     "\tmove(listing, carry.origin, carry.target);\n\tif (!save(names)) return Drop::SaveFailed;",
     "locked card: the listing is exactly the previous order"),
    ("the Back tile can be lifted", "navFolderOrder.h",
     "if (back && index == 0) return Lift::BackTile;", "(void)back;",
     "carry: the Back tile cannot be lifted"),
    ("the Back tile's slot can be taken", "navFolderOrder.h",
     "return (p == 0 && back) ? 1 : 0;", "(void)p; return 0;",
     "carry: stepping left stops at slot 1"),
    ("cancel leaves it where it is", "navFolderOrder.h",
     "void cancel() { target = origin; }", "void cancel() {}",
     "carry: cancel after steps and page turns"),
    ("new entries jump ahead of the hand-made order", "navFolderOrder.h",
     "const int unknown = (int)saved.size();", "const int unknown = -1;",
     "listing: entries the order does not know follow it"),
    ("reset forgets nothing", "navFolderOrderStore.h",
     "const bool order = to.erase(Section, folder), aside", "const bool order = false, aside",
     "reset: the folder has no hand-made order any more"),
    ("an order laid anew stays put aside", "navFolderOrderStore.h",
     "to.erase(Aside, folder);\n\t\t\treturn true;\n\t\t}, [&](OrderIni &back) {\n\t\t\tstd::vector", "return true;\n\t\t}, [&](OrderIni &back) {\n\t\t\tstd::vector",
     "aside: an order laid anew is in force"),
    ("an order put aside is not written", "navFolderOrderStore.h",
     "if (to.isAside(folder) == on) return false;", "return false;",
     "aside: kept, a restart says so"),
    ("the drop does not wait for the arrows already queued", "navFolderOrder.h",
     "for (bool more = key != 0; more; more = next(key, repeat))", "for (bool more = false; more; more = next(key, repeat))",
     "keys: Right, Right, Right, A"),
    ("B leaves the taps queued before it for Browse", "navFolderOrder.h",
     "while (next(key, repeat)) {}", "",
     "keys: taps, then B"),
    ("Down in the row above moves the file there", "navFolderOrder.h",
     "m.kind = above ? CarryMove::Back : CarryMove::Drop;", "m.kind = CarryMove::Drop;",
     "keys: Down in the row above"),
    ("a held arrow bumps the row end on every repeat", "navFolderOrder.h",
     "m.kind = (repeat && leaning) ? CarryMove::None : CarryMove::Bump;", "m.kind = CarryMove::Bump;",
     "keys: a held Right runs into the row's end with one bump"),
]

# The wiring the host cannot run. fileBrowse.cpp's carry must take its keys the
# way Part 7 proves them, and the hide/delete prompt must take the pad before
# its first read. Tripwires, not proofs: each fails if the code it names goes.
WIRING = [
    ("the carry turns the d-pad queue and the button latch on as it lifts",
     r"navCarryBegan\(byOwner\);[\s\S]{0,800}?navInputEnable\(true\);\s*navCarryButtonsBegin\("),
    # The frame's wait is carryWaitFrame() since lane/carry-polish: the same wait,
    # woken early by a d-pad press (nav_carry_motion_test.py holds that half).
    ("the carry loop waits for the frame, then reads the owner's keys and a hook's together",
     r"while \(end == CarryEnd::None\) \{(?:\s*//[^\n]*)*\s*bgOperations\(false\);\s*carryWaitFrame\(\);[^{}]{0,300}?scanKeys\(\);[\s\S]{0,1500}?navHookKeys\("),
    ("each pass takes one queued key and goes through CarryKeys",
     r"navInputPoll\(&repeat\);[\s\S]{0,3200}?keys\.pass\("),
    ("a carry step is exactly one step (moveCursor does not read the pad)",
     r"moveCursor\([^;]*carry\.firstSlot\(carry\.page\(\)\), true\);"),
    ("the hide/delete prompt takes the pad before its first read",
     r"NavDialogInput promptInput\(NavArb::CtxPrompt(?:,[^;]*)?\);\s*navInputEnable\(false\);[\s\S]{0,8000}?promptInput.take\(\)"),
    ("a hook's key never starts a carry, by X or by the stock Up",
     r"\(\(pressed & ~navHookOtherKeys\(\) & KEY_X\) && carryByX\) \|\| \(\(pressed & ~navHookOtherKeys\(\) & KEY_UP\) && carryByUp\)"),
    ("a hook is told of the carry from start to end",
     r"static void navOwnerCarryChanged\(bool carrying\) \{\s*navHookCarry\(carrying \? 1 : 0\);"),
]

def wiring():
    src = (ARM9 / "source" / "fileBrowse.cpp").read_text()
    print("\n== wiring (fileBrowse.cpp, which the host cannot run) ==")
    ok = True
    for name, pattern in WIRING:
        hit = re.search(pattern, src) is not None
        print(("PASS" if hit else "FAIL") + ": wiring: " + name)
        ok = ok and hit
    # A carry's start and end are marked in one place each (navHookCarry
    # connects there).
    marks = len(re.findall(r"\bnavCarryBegan\(byOwner\);", src)) == 1 and len(re.findall(r"\bnavCarryEnded\(\);", src)) == 1
    print(("PASS" if marks else "FAIL") + ": wiring: a carry's start and end are marked once each")
    return ok and marks

def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        print("FAIL: command failed: " + " ".join(str(c) for c in cmd))
        sys.exit(1)
    return r

def main():
    wired = wiring()
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "shim").mkdir()
        (td / "shim" / "malloc.h").write_text("#include <stdlib.h>\n")   # stringtool.cpp's newlib header
        (td / "card").mkdir()
        # arm9/source for navInput.h (the VBlank queue and latch), included as is.
        inc = ["-I", str(UNI / "include"), "-I", str(ARM9 / "include"), "-I", str(ARM9 / "source"), "-isystem", str(td / "shim")]
        san = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
        objs = []
        for src in ["source/common/inifile.cpp", "source/common/stringtool.cpp"]:
            o = td / (pathlib.Path(src).stem + ".o")
            # stringtool.cpp only needs newlib's integer-only vasiprintf mapped
            # onto the host's vasprintf.
            extra = [] if "inifile" in src else ["-Dvasiprintf=vasprintf"]
            run(["clang++", "-std=c++17", "-w", *san, "-c", *extra, *inc, str(UNI / src), "-o", str(o)])
            objs.append(str(o))
        exe = td / "nav_reorder_test"
        # The menu's headers are held to -Wall -Wextra -Werror here.
        run(["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *san, *inc,
             str(HERE / "nav_reorder_test.cpp"), *objs, "-o", str(exe)])
        r = subprocess.run([str(exe), str(td / "card")], capture_output=True, text=True)
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        if r.returncode:
            sys.exit(r.returncode)

        print("\n== negative controls: each broken promise must be caught ==")
        caught = 0
        for name, header, old, new, expect in MUTANTS:
            mdir = td / ("mutant-" + str(caught))
            (mdir / "inc").mkdir(parents=True)
            for h in ("navFolderOrder.h", "navFolderOrderStore.h"):
                text = (ARM9 / "include" / h).read_text()
                if h == header:
                    if text.count(old) != 1:
                        print("FAIL: negative control '%s' no longer applies to %s" % (name, h))
                        sys.exit(1)
                    text = text.replace(old, new)
                (mdir / "inc" / h).write_text(text)
            mexe = mdir / "t"
            run(["clang++", "-std=c++17", "-w", *san, "-I", str(UNI / "include"), "-I", str(mdir / "inc"),
                 "-I", str(ARM9 / "include"), "-I", str(ARM9 / "source"), str(HERE / "nav_reorder_test.cpp"), *objs, "-o", str(mexe)])
            (mdir / "card").mkdir()
            m = subprocess.run([str(mexe), str(mdir / "card")], capture_output=True, text=True)
            hit = any(line.startswith("FAIL: ") and expect in line for line in m.stdout.splitlines())
            if m.returncode == 0 or not hit:
                print("FAIL: negative control '%s' was NOT caught (expected a failing check containing '%s')" % (name, expect))
                sys.exit(1)
            caught += 1
            print("PASS: caught - %s" % name)
        print("PASS: all %d negative controls caught" % caught)
    if not wired:
        print("FAIL: the reordering wiring in fileBrowse.cpp (see above)")
        sys.exit(1)

if __name__ == "__main__":
    main()
