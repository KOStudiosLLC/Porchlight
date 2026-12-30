#!/usr/bin/env python3
"""Deleted, on the real FatFs, the power cut at every sector (nav_deleted_power_cut_test.cpp says how). Each rule is taken out once
and must be missed. The same operations on the simulated card, with all other file operations: nav_file_ops_test.py.

  python3 tools/host-tests/nav_deleted_power_cut_test.py [--quick]"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parent.parent; INC = ROOT / "romsel_dsimenutheme/arm9/include"; FATFS = HERE / "fatfs-r0.14b"
CONTROLS = [
    ("nobody writes down where the game came from", "navFileOpsNotes.h", "\t\t\t\te = list.put(g, true);\n", ""),
    ("a list that was cut off while it was made stays", "navFileOps.h", "if (!settled || !list.read() || list.settle() != Err::Ok) {", "if (!settled) {", "--first"),
    ("so does a journal", "navFileOps.h", "if (!any) read = journal.settle() == Err::Ok && journal.newest(rec, any);\n", "", "--first"),
    ("the journal says that it is whole before it is", "navFileOpsIo.h", "\t\tconst Err e = ensure();\n", "\t\tif (!info.exists) { std::string all = journalSlotBytes(0, \"\"); all.resize(JournalBytes); return io_.create(path_, all); }\n\t\tconst Err e = ensure();\n", "--start"),
    ("two names for one file are no reason not to remove it", "navFileOps.h", "if (sharesData(i, home) || list.hasTwoNames(i.id)) return", "if (false) return"),
    ("a full card stays full", "navFileOps.h", "\tif (could < need) return e;\n", "\treturn e;\n"),
]
def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode: sys.exit("FAIL: " + " ".join(map(str, cmd)) + "\n" + r.stdout + r.stderr)
with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td)
    run(["clang", "-std=c99", "-w", "-O2", "-c", "-I", FATFS, FATFS / "ff.c", "-o", td / "ff.o"])
    def test(name, edit, *args, checked=False):
        d = td / name; (d / "inc").mkdir(parents=True)
        for h in INC.glob("nav*.h"): shutil.copy(h, d / "inc")
        if edit:
            h = d / "inc" / edit[1]; s = h.read_text()
            if s.count(edit[2]) != 1: return None
            h.write_text(s.replace(edit[2], edit[3]))
        san = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if checked else []
        run(["clang++", "-std=c++17", "-w", "-O2", *san, "-I", d / "inc", "-I", FATFS, "-I", HERE, HERE / "nav_deleted_power_cut_test.cpp", td / "ff.o", "-o", d / "t"])
        return subprocess.run([str(d / "t"), *args], capture_output=True, text=True)
    with ThreadPoolExecutor(2) as pool:
        real = pool.submit(test, "real", None, *sys.argv[1:]); memory = pool.submit(test, "memory", None, "--quick", checked=True)
        jobs = [(c[0], pool.submit(test, "c%d" % i, c, c[4] if len(c) > 4 else "--quick")) for i, c in enumerate(CONTROLS)]
        r = real.result(); sys.stdout.write(r.stdout + r.stderr)
        if r.returncode: sys.exit(1)
        r = memory.result()
        if r.returncode: sys.exit("FAIL: under the memory checker\n" + r.stdout[-1500:] + r.stderr[-3000:])
        for name, j in jobs:
            r = j.result()
            if r is None: sys.exit("FAIL: the control no longer applies: " + name)
            bad = [l for l in r.stdout.splitlines() if l.startswith("FAIL: ")]
            if not r.returncode or not bad: sys.exit("FAIL: NOT caught: " + name + "\n" + r.stdout[-2500:] + r.stderr[-1000:])
            print("control: %s -> caught: %s" % (name, bad[0][6:250]))
print("nav_deleted_power_cut_test: PASS")
