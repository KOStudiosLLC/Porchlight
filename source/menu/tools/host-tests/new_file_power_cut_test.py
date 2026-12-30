#!/usr/bin/env python3
"""A power cut while a new file is made never costs another one (new_file_power_cut_test.cpp says how): saveFile.h and inifile.cpp
on the real FatFs, cut at every sector. The rule (common/firmFile.h) is taken out place by place and must be missed; and every
place that makes a file at a game's start uses it.

  python3 tools/host-tests/new_file_power_cut_test.py [--quick]"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parent.parent; UNI = ROOT / "universal"; FATFS = HERE / "fatfs-r0.14b"
SAVE, INI, FIRM = "include/common/saveFile.h", "source/common/inifile.cpp", "include/common/firmFile.h"
CONTROLS = [
    ("a save is only closed (as before)", SAVE, "\t\tif (!failed) firmFile(f, path);\n", ""),
    ("a new .ini is only closed", INI, "\t\t\tfirmFile(f, m_sFileName.c_str());\n", ""),
    ("an .ini that grows is only closed", INI, "\t\t} else {\n\t\t\tfirmFile(f, path);\n\t\t}\n", "\t\t}\n"),
    ("the driver is not made to write", FIRM, "if (attr >= 0) FAT_setAttr(path, attr);", "(void)attr;"),
]
def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode: sys.exit("FAIL: " + " ".join(map(str, cmd)) + "\n" + r.stdout + r.stderr)
# Every fopen(..., "wb") here belongs to a game's start or the menu's own small files: its file is firm before it is closed.
MENU = ROOT / "romsel_dsimenutheme/arm9/source"
for f, n in ((MENU / "main.cpp", 2), (MENU / "cheat.cpp", 1), (MENU / "esrbSplash.cpp", 1), (MENU / "gameCaseDrawn.cpp", 1), (UNI / "source/nds_loader/nds_bootstrap_loader.c", 1)):
    t = f.read_text(errors="replace"); made = [m.end() for m in re.finditer(r'\bfopen\([^;]*"wb"\)', t)]
    if len(made) != n or any(not 0 <= t[a:].find("firmFile(") < t[a:].find("fclose(") for a in made): sys.exit("FAIL: %s makes a new file and only closes it" % f.name)
for f in (MENU / "fileCopy.cpp", ROOT / "settings/arm9/source/common/fileCopy.cpp"):
    if not re.search(r"firmFile\(destinationFile, \w+(\.c_str\(\))?\);\n[^\n]*\n?[^\n]*fclose\(destinationFile\) == 0", f.read_text(errors="replace")): sys.exit("FAIL: a copied file is only closed: %s" % f)
if "firmFile(f, tmp.c_str());\n\t\tok = f && (fclose(f) == 0)" not in (MENU / "graphics/themePackIo.cpp").read_text(): sys.exit("FAIL: a prepared theme is only closed")
if "if (wrote && more) firmFile(f, Path);" not in (MENU / "rowCovers.cpp").read_text(): sys.exit("FAIL: the covers' file grows and is only closed")
if "firmPath(path.c_str());\n\t\tif (fsync(fd)" not in (MENU.parent / "include/navFolderOrderStore.h").read_text(): sys.exit("FAIL: a new order file is only closed")
if "firmPath(p.c_str());\n if (fsync(fd)" not in (MENU / "navFileOpsCard.cpp").read_text(): sys.exit("FAIL: the file operations' own files are only closed")
with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td); (td / "shim").mkdir(); (td / "shim/malloc.h").write_text("#include <stdlib.h>\n")
    base = ["-I", FATFS, "-I", HERE, "-isystem", td / "shim"]; inc = ["-I", UNI / "include", *base]
    run(["clang", "-std=c99", "-w", "-O2", "-c", *inc, FATFS / "ff.c", "-o", td / "ff.o"])
    run(["clang++", "-std=c++17", "-w", "-O2", "-c", "-Dvasiprintf=vasprintf", *inc, UNI / "source/common/stringtool.cpp", "-o", td / "st.o"])
    def test(name, change, *args, checked=False):
        d = td / name; (d / "include/common").mkdir(parents=True); (d / "source/common").mkdir(parents=True)
        for f in (SAVE, INI, FIRM): (d / f).write_text(change(f, (UNI / f).read_text()))
        san = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if checked else []
        run(["clang++", "-std=c++17", "-w", "-O2", *san, '-DHEADER="%s"' % (d / SAVE), '-DINIFILE="%s"' % (d / INI), "-I", d / "include", *inc, HERE / "new_file_power_cut_test.cpp", td / "ff.o", td / "st.o", "-o", d / "t"])
        return subprocess.run([str(d / "t"), *args], capture_output=True, text=True)
    for name, f, a, b in CONTROLS:
        if (UNI / f).read_text().count(a) != 1: sys.exit("FAIL: the control no longer applies: " + name)
    with ThreadPoolExecutor(2) as pool:
        same = lambda f, t: t
        real = pool.submit(test, "real", same, *sys.argv[1:]); memory = pool.submit(test, "memory", same, "--quick", "--small", checked=True)
        jobs = [(n, pool.submit(test, "c%d" % i, lambda f, t, g=g, a=a, b=b: t.replace(a, b) if f == g else t, "--quick")) for i, (n, g, a, b) in enumerate(CONTROLS)]
        r = real.result(); sys.stdout.write(r.stdout + r.stderr)
        if r.returncode: sys.exit(1)
        r = memory.result()
        if r.returncode: sys.exit("FAIL: under the memory checker\n" + r.stdout[-1500:] + r.stderr[-3000:])
        for name, j in jobs:
            r = j.result(); bad = [l for l in r.stdout.splitlines() if l.startswith("FAIL: ")]
            if not r.returncode or not bad: sys.exit("FAIL: NOT caught: " + name + "\n" + r.stdout[-2500:] + r.stderr[-1000:])
            print("control: %s -> caught: %s" % (name, bad[0][6:260]))
print("new_file_power_cut_test: PASS")
