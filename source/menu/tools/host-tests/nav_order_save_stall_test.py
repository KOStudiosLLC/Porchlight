#!/usr/bin/env python3
"""The order file's save must not bring back the 1.9 s freeze.

In 2026-09 (v59e26, commit 852e595a9) the menu froze for up to 1.9 s after a
settings or history save: reopening an existing file "wb" makes FatFs free its
clusters and rewind the volume's next-free-cluster hint to them, and the next
time the menu's log needed a new cluster FatFs read the FAT from that early
cluster across every used one after it. The order file's saves now REPLACE the
file (a new .tmp, two renames, the old file removed); removing and renaming
must not rewind the hint either.

This measures it on the real FatFs (R0.14b, the base of devkitPro's libfat,
vendored in tools/host-tests/fatfs-r0.14b) over a 32 GiB RAM card laid out like
a full one, with the REAL order store (navFolderOrderStore.h) saving through an
Io over FatFs: after each of five saves the log grows by one cluster, and the
FAT sectors that one write reads are counted - for the "wb" save of before
852e595a9 (the control: it must show the scan), today's in-place save, and the
replace. nav_order_save_stall_test.cpp says exactly how.

  python3 tools/host-tests/nav_order_save_stall_test.py [-v]

Builds into a temporary directory; exits non-zero on any failed check or build
problem. The test's own code is held to -Wall -Wextra -Werror under ASan and
UBSan.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
UNI = ROOT / "universal"
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
FATFS = HERE / "fatfs-r0.14b"


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        print("FAIL: command failed: " + " ".join(str(c) for c in cmd))
        sys.exit(1)
    return r


def main():
    for need in (FATFS / "ff.c", FATFS / "ff.h", FATFS / "ffconf.h", FATFS / "diskio.h", ARM9 / "include" / "navFolderOrderStore.h"):
        if not need.is_file():
            print("FAIL: missing " + str(need.relative_to(ROOT)))
            sys.exit(1)
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "shim").mkdir()
        (td / "shim" / "malloc.h").write_text("#include <stdlib.h>\n")   # stringtool.cpp's newlib header
        inc = ["-I", str(UNI / "include"), "-I", str(ARM9 / "include"), "-I", str(FATFS), "-isystem", str(td / "shim")]
        san = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer"]
        objs = []
        o = td / "ff.o"
        run(["clang", "-std=c99", "-w", *san, "-c", "-I", str(FATFS), str(FATFS / "ff.c"), "-o", str(o)])
        objs.append(str(o))
        for src in ["source/common/inifile.cpp", "source/common/stringtool.cpp"]:
            o = td / (pathlib.Path(src).stem + ".o")
            extra = ["-Dvasiprintf=vasprintf"] if "stringtool" in src else []
            run(["clang++", "-std=c++17", "-w", *san, "-c", *extra, *inc, str(UNI / src), "-o", str(o)])
            objs.append(str(o))
        exe = td / "nav_order_save_stall_test"
        run(["clang++", "-std=c++17", "-Wall", "-Wextra", "-Werror", *san, *inc, str(HERE / "nav_order_save_stall_test.cpp"), *objs, "-o", str(exe)])
        r = subprocess.run([str(exe), *sys.argv[1:]], capture_output=True, text=True)
        sys.stdout.write(r.stdout)
        sys.stderr.write(r.stderr)
        sys.exit(r.returncode)


if __name__ == "__main__":
    main()
