#!/usr/bin/env python3
"""The order file's saves survive a power cut at every card write.

A reorder drop (and Reset this folder's order) saves extras/gameorder.ini. It
used to rewrite the file in place, so a power cut half way left half of the old
file and half of the new - or a file cut short, every folder's order with it.
The store now replaces the file through the file operations' power-cut-safe
replace (navFileOpsIo.h replaceFile(), settleReplace()).

This proves it with the REAL order store (navFolderOrderStore.h) over the file
operations' FAT simulator and power switch (nav_file_ops_test.cpp, included),
over real files, with the real universal/source/common/inifile.cpp: every save
cut before each card write and half way through each file write, then booted
(and the boot's own clean-up cut at each of its writes), then the cuts inside
one FatFs call. Each boot must read the old order file or the new one, whole,
with nothing left beside it (nav_order_save_test.cpp says exactly what).

Then the negative controls: the test is rebuilt against copies of the store
with one rule broken, and each must FAIL the check that names it - first of
all the old in-place save, which this change replaces.

  python3 tools/host-tests/nav_order_save_test.py

Writes only into a temporary directory. Exits non-zero on any failed check,
any negative control that passes, or any build problem. The main run is built
with -Wall -Wextra -Werror under ASan and UBSan.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
UNI = ROOT / "universal"
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
STORE = "navFolderOrderStore.h"

# (the broken rule, [(text, replacement), ...] in the store, substrings the FAIL line must hold)
MUTANTS = [
    ("the old in-place save: the file is rewritten where it stands",
     [("\t\tif (NavFileOps::replaceFile(io(), path_, next.text()) != NavFileOps::Err::Ok) return false;\n\t\treturn proved_(next, holds);",
       "\t\tNavFileOps::Info was;\n"
       "\t\tif (!io().info(path_, was)) return false;\n"
       "\t\tconst NavFileOps::Err e = was.exists ? io().overwrite(path_, 0, next.text()) : io().create(path_, next.text());\n"
       "\t\tif (e != NavFileOps::Err::Ok) return false;\n"
       "\t\treturn proved_(next, holds);")],
     ["a reorder drop: power cuts", "neither the old one nor the new one"]),
    ("a save the power cut short is not put right before the first read after a boot",
     [("\t\t\tNavFileOps::settleReplace(io(), path_);\n\t\t\tunread_ = !readCard_(fresh, there);",
       "\t\t\tunread_ = !readCard_(fresh, there);")],
     ["a reorder drop: power cuts"]),
    ("the old file is set aside before the new one is complete",
     [("\t\tif (NavFileOps::replaceFile(io(), path_, next.text()) != NavFileOps::Err::Ok) return false;\n\t\treturn proved_(next, holds);",
       "\t\tNavFileOps::Info was;\n"
       "\t\tif (!io().info(path_, was)) return false;\n"
       "\t\tif (was.exists && io().remove(path_) != NavFileOps::Err::Ok) return false;\n"
       "\t\tif (io().create(path_, next.text()) != NavFileOps::Err::Ok) return false;\n"
       "\t\treturn proved_(next, holds);")],
     ["a reorder drop: power cuts"]),
]


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        print("FAIL: command failed: " + " ".join(str(c) for c in cmd))
        sys.exit(1)
    return r


def main():
    for need in (ARM9 / "include" / STORE, ARM9 / "include" / "navFileOpsIo.h", HERE / "nav_file_ops_test.cpp"):
        if not need.is_file():
            print("FAIL: missing " + str(need.relative_to(ROOT)))
            sys.exit(1)
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "shim").mkdir()
        (td / "shim" / "malloc.h").write_text("#include <stdlib.h>\n")   # stringtool.cpp's newlib header
        inc = ["-I", str(UNI / "include"), "-I", str(ARM9 / "include"), "-I", str(ARM9 / "source"), "-I", str(HERE), "-isystem", str(td / "shim")]
        san = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
        objs = {"san": [], "plain": []}
        for kind, flags in (("san", san), ("plain", ["-O1"])):
            for src in ["source/common/inifile.cpp", "source/common/stringtool.cpp"]:
                o = td / (kind + "-" + pathlib.Path(src).stem + ".o")
                extra = ["-Dvasiprintf=vasprintf"] if "stringtool" in src else []
                run(["clang++", "-std=c++17", "-w", *flags, "-c", *extra, *inc, str(UNI / src), "-o", str(o)])
                objs[kind].append(str(o))
        exe = td / "nav_order_save_test"
        # The store is held to -Wall -Wextra -Werror here.
        run(["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *san, *inc, str(HERE / "nav_order_save_test.cpp"), *objs["san"], "-o", str(exe)])
        (td / "card").mkdir()
        r = subprocess.run([str(exe), str(td / "card")], capture_output=True, text=True)
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        if r.returncode:
            sys.exit(r.returncode)

        print("\n== negative controls: each broken rule must be caught ==")
        caught = 0
        for name, edits, expect in MUTANTS:
            mdir = td / ("mutant-" + str(caught))
            (mdir / "inc").mkdir(parents=True)
            text = (ARM9 / "include" / STORE).read_text()
            for old, new in edits:
                if text.count(old) != 1:
                    print("FAIL: negative control '%s' no longer applies to %s (%d matches)" % (name, STORE, text.count(old)))
                    sys.exit(1)
                text = text.replace(old, new)
            (mdir / "inc" / STORE).write_text(text)
            mexe = mdir / "t"
            run(["clang++", "-std=c++17", "-w", "-O1", "-I", str(mdir / "inc"), *inc, str(HERE / "nav_order_save_test.cpp"), *objs["plain"], "-o", str(mexe)])
            (mdir / "card").mkdir()
            m = subprocess.run([str(mexe), str(mdir / "card")], capture_output=True, text=True)
            hit = [line for line in m.stdout.splitlines() if line.startswith("FAIL: ") and all(e in line for e in expect)]
            if m.returncode == 0 or not hit:
                print("FAIL: negative control '%s' was NOT caught (expected a failing check holding %s)" % (name, expect))
                sys.stdout.write(m.stdout[-3000:])
                sys.exit(1)
            caught += 1
            print("PASS: caught - %s\n      %s" % (name, hit[0][:400]))
        print("PASS: all %d negative controls caught" % caught)


if __name__ == "__main__":
    main()
