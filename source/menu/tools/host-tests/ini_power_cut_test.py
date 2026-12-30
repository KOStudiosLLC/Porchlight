#!/usr/bin/env python3
"""Settings survive a power cut at every sector of their save (ini_power_cut_test.cpp says how).

The real universal/source/common/inifile.cpp on the real FatFs. Then with one of its rules taken out at a time: each must be
caught, the first being the save of before, which rewrote the file with no copy beside.

  python3 tools/host-tests/ini_power_cut_test.py [--quick]"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
HERE = pathlib.Path(__file__).resolve().parent; UNI = HERE.parent.parent / "universal"; FATFS = HERE / "fatfs-r0.14b"
INI = UNI / "source/common/inifile.cpp"
CONTROLS = [
    ("no copy beside (the save of before)", "if (card >= 0 && !keepIniCopy(", "if (false && !keepIniCopy("),
    ("the copy is taken without its checksum", " && crc == head.crc", ""),
    ("the copy is struck out before the file is written", "return (closeWritten(f) && room) || without();", "closeWritten(f); return strikeIniCopy(card);"),
    ("the copy is not struck out after a save", "if (card >= 0) iniCopySeen[card] = strikeIniCopy(card);", ""),
    ("the file's old end stays in a repair", " && ftruncate(fileno(to), head.textBytes) == 0", ""),
    ("a full card saves nothing", "return (closeWritten(f) && room) || without();", "return closeWritten(f) && room;"),
    ("a full card's empty copy file stops the save", "\tif (fgetc(f) == EOF && !ferror(f)) return fclose(f) == 0;", "\t"),
    ("a save does not finish the cut one first", "\tfinishIniCopy(m_sFileName);\n", ""),
]
# Home writes to the card too (HOME_WRITES): the same file, built as Home is.
HOME = ["-DHOME_GUEST", "-DHOME_WRITES=1", "-I", UNI / "home_guest/include"]
HOME_CONTROLS = [
    ("Home saves with no copy beside", "#if !defined(HOME_GUEST) || HOME_WRITES", "#if !defined(HOME_GUEST)"),
    ("Home finishes a cut save before it may write", "\tHG_UNWRITTEN_RETURN(IniRecovery::Checked);", "\t"),
]
def run(cmd):
    r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    if r.returncode: sys.exit("FAIL: " + " ".join(map(str, cmd)) + "\n" + r.stdout + r.stderr)
with tempfile.TemporaryDirectory() as td:
    td = pathlib.Path(td); (td / "shim").mkdir(); (td / "shim/malloc.h").write_text("#include <stdlib.h>\n"); (td / "shim/nds").mkdir(); (td / "shim/nds/system.h").write_text("")
    inc = ["-I", UNI / "include", "-I", FATFS, "-I", HERE, "-isystem", td / "shim"]
    run(["clang", "-std=c99", "-w", "-O2", "-c", *inc, FATFS / "ff.c", "-o", td / "ff.o"])
    run(["clang++", "-std=c++17", "-w", "-O2", "-c", "-Dvasiprintf=vasprintf", *inc, UNI / "source/common/stringtool.cpp", "-o", td / "st.o"])
    def test(name, text, *args, checked=False, home=False):
        d = td / name; d.mkdir(); (d / "inifile.cpp").write_text(text)
        san = ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if checked else []
        run(["clang++", "-std=c++17", "-w", "-O2", *san, *(["-DHAS_COPY"] if "iniCopySeen" in text and not (home and "|| HOME_WRITES" not in text) else []), *(HOME if home else []), '-DINIFILE="%s"' % (d / "inifile.cpp"), *inc, HERE / "ini_power_cut_test.cpp", td / "ff.o", td / "st.o", "-o", d / "t"])
        return subprocess.run([str(d / "t"), *args], capture_output=True, text=True)
    text = INI.read_text(); jobs = []
    for i, (name, a, b) in enumerate(CONTROLS + HOME_CONTROLS):
        if text.count(a) != 1: sys.exit("FAIL: the control no longer applies: " + name)
    with ThreadPoolExecutor(2) as pool:
        real = pool.submit(test, "real", text, *sys.argv[1:]); memory = pool.submit(test, "memory", text, "--quick", checked=True)
        jobs = [(n, pool.submit(test, "c%d" % i, text.replace(a, b), "--quick")) for i, (n, a, b) in enumerate(CONTROLS)]
        jobs += [(n, pool.submit(test, "h%d" % i, text.replace(a, b), "--quick", home=True)) for i, (n, a, b) in enumerate(HOME_CONTROLS)]
        home = pool.submit(test, "home", text, *sys.argv[1:], home=True)
        r = real.result(); sys.stdout.write(r.stdout + r.stderr)
        if r.returncode: sys.exit(1)
        r = home.result(); sys.stdout.write("As Home:\n" + r.stdout + r.stderr)
        if r.returncode: sys.exit(1)
        r = memory.result()
        if r.returncode: sys.exit("FAIL: under the memory checker\n" + r.stdout[-1500:] + r.stderr[-3000:])
        for name, j in jobs:
            r = j.result(); bad = [l for l in r.stdout.splitlines() if l.startswith("FAIL: ")]
            if not r.returncode or not bad: sys.exit("FAIL: NOT caught: " + name + "\n" + r.stdout[-2000:] + r.stderr[-1000:])
            print("control: %s -> caught: %s" % (name, bad[0][6:230]))
print("ini_power_cut_test: PASS")
