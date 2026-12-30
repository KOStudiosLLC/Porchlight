#!/usr/bin/env python3
"""A save on its way to the flashcard and back is never lost (save_copy_power_cut_test.cpp says how): saveFile.h's copy() on the
real FatFs, the power cut at every sector. Each rule is taken out once and must be missed; and the two places that copy a save
between cards use it and look at its answer.

  python3 tools/host-tests/save_copy_power_cut_test.py [--quick]"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parent.parent; UNI = ROOT / "universal"; FATFS = HERE / "fatfs-r0.14b"
CONTROLS = [
    ("the copy is not compared", "if (!out || !same(from, fresh.c_str())) {", "if (!out) {"),
    ("written straight over the older one", 'const std::string fresh = std::string(to) + ".new",', "const std::string fresh = to,"),
    ("the older one is taken away, not kept", "rename(to, before.c_str()) != 0", "remove(to) != 0"),
    ("what is on loan from another game stays there", "if (look(loan).is == Look::Missing) return true;", "return true;"),
    ("what is on loan from another game is only renamed", "if (to.empty() || copy(loan, to.c_str()) != Made::Whole) return false;\n\treturn away(loan);", "return rename(loan, to.c_str()) == 0;", "names=7"),
    ("what goes is only removed: the loan", "\treturn away(loan);", "\treturn remove(loan) == 0;"),
    ("what goes is only removed: the one before", "\t\taway(before.c_str());", "\t\tremove(before.c_str());"),
    ("what goes is only removed: the loan before", "\taway(bak.c_str());", "\tremove(bak.c_str());"),
    ("a loan whose place a cut left empty stays away", ' || look((std::string(to) + ".before").c_str()).is == Look::There', ""),
    ("a full flashcard takes no loan home", "&& over(loan, to)) made = Made::Whole;", "&& false) made = Made::Whole;"),
    ("written over the old one without a look", "return out && fclose(out) == 0 && same(from, to);", "return out && fclose(out) == 0;"),
    ("the name is not looked for after the last rename", "now.is == Look::There && now.size == source.size ? Made::Whole : Made::Broken", "Made::Whole", "names=7"),
    ("a loan ends although it is not whole at home", "if (made != Made::Whole) return made;\n\tif (crossed(loan, bak))", "if (crossed(loan, bak))"),
]
def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode: sys.exit("FAIL: " + " ".join(map(str, cmd)) + "\n" + r.stdout + r.stderr)
title = (ROOT / "title/arm9/source/main.cpp").read_text(errors="replace"); menu = (ROOT / "romsel_dsimenutheme/arm9/source/main.cpp").read_text(errors="replace")
if title.count("saveToDelete = savepathFc") != 1 or "if (saveBack == SaveFile::Made::Whole) saveToDelete = savepathFc;" not in title: sys.exit("FAIL: the title program takes the original away without asking for the copy")
for name, text in (("title", title), ("menu", menu)):
    cleanup = "SaveFile::away(temporary);"
    if name == "menu" and text.count(cleanup) != 1: sys.exit("FAIL: unguarded launch cleanup")
    if re.search(r"\bremove\((loan|saveToDelete)", text) or text.replace(cleanup, "").count("SaveFile::away(") != 1: sys.exit("FAIL: %s only removes a save that has been copied" % name)
    if re.search(r"\bfcopy\([^;]*(savepath|dsiWare(Pub|Prv|Bnr)Path)", text): sys.exit("FAIL: %s copies a save without looking" % name)
lent = [menu.find(x) for x in ("dsiWareSavesDue() ? bringDSiWareSavesHome()", "!noDSiWareLoan())", "ms().dsiWareSrlPath = std::string(argarray[0]);", "lendDSiWareSaves(NDSHeader)", "if (lent != SaveFile::Made::Whole) {")]
if -1 in lent or lent != sorted(lent) or menu.count("bringDSiWareSavesHome() == SaveFile::Made::Whole;") != 1: sys.exit("FAIL: a DSiWare's save on loan: home first, what is left aside, then the settings, then the copy that is looked at")
with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td); inc = ["-I", UNI / "include", "-I", FATFS, "-I", HERE]
    run(["clang", "-std=c99", "-w", "-O2", "-c", *inc, FATFS / "ff.c", "-o", td / "ff.o"])
    def test(name, text, *args, checked=False):
        d = td / name; d.mkdir(); (d / "saveFile.h").write_text(text)
        san = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if checked else []
        run(["clang++", "-std=c++17", "-w", "-O2", *san, '-DHEADER="%s"' % (d / "saveFile.h"), *inc, HERE / "save_copy_power_cut_test.cpp", td / "ff.o", "-o", d / "t"])
        return subprocess.run([str(d / "t"), *args], capture_output=True, text=True)
    text = (UNI / "include/common/saveFile.h").read_text()
    for name, a, b, *_ in CONTROLS:
        if text.count(a) != 1: sys.exit("FAIL: the control no longer applies: " + name)
    with ThreadPoolExecutor(3) as pool:
        real = pool.submit(test, "real", text, *sys.argv[1:]); memory = pool.submit(test, "memory", text, "--quick", checked=True)
        jobs = [(n, pool.submit(test, "c%d" % i, text.replace(a, b), "--quick", *more)) for i, (n, a, b, *more) in enumerate(CONTROLS)]
        folders = [(n, pool.submit(test, "names%d" % n, text, "--quick", "names=%d" % n)) for n in (5, 7, 8)]
        r = real.result(); sys.stdout.write(r.stdout + r.stderr)
        if r.returncode: sys.exit(1)
        r = memory.result()
        if r.returncode: sys.exit("FAIL: under the memory checker\n" + r.stdout[-1500:] + r.stderr[-3000:])
        for n, j in folders:
            r = j.result()
            if r.returncode: sys.exit("FAIL: with %d more files in the folder\n" % n + r.stdout[-2500:] + r.stderr[-1000:])
            print("with %d more files in the folder: PASS" % n)
        for name, j in jobs:
            r = j.result(); bad = [l for l in r.stdout.splitlines() if l.startswith("FAIL: ")]
            if not r.returncode or not bad: sys.exit("FAIL: NOT caught: " + name + "\n" + r.stdout[-2500:] + r.stderr[-1000:])
            print("control: %s -> caught: %s" % (name, bad[0][6:230]))
print("save_copy_power_cut_test: PASS")
