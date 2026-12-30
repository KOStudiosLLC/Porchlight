#!/usr/bin/env python3
"""What the page "Options" (pages/pageOptions.cpp, pageButtons.cpp, pageOptionsMenu.cpp) leaves on the card is byte for byte what today's page leaves. Today's own code is cut out of perGameSettings.cpp:
what it loads, which lines it has (linesOf, which both pages ask), what LEFT does, what it saves. Every kind of game on every kind of console, from no file, a used one and a spoilt one, as a file of its own and in the common store; then the
same keys at random on the new page, and today's page brought to the same values. Also the kinds of failure, with the real store. 5 negative controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
HERE = Path(__file__).resolve().parent; R = HERE.parents[1]; A = R / "romsel_dsimenutheme/arm9/source"; U = R / "universal"
today, menu, page = (A / "perGameSettings.cpp").read_text(), (A / "pages/pageOptionsMenu.cpp").read_text(), (A / "pages/pageOptions.cpp").read_text()
def cut(text, start, end, after=0):
    if text.count(start, after) < 1: sys.exit("FAIL: not there: " + start)
    a = text.index(start, after); return text[a:text.index(end, a)]
def fn(head): return re.sub(r"^COLD_PAGE_CODE\(pgs\) ", "", cut(today, head, "\n}\n") + "\n}\n")
load, save = fn("void loadPerGameSettings (std::string filename) {"), fn("COLD_PAGE_CODE(pgs) bool savePerGameSettings (std::string filename) {")
lines = cut(today, "struct GameFile {", "\n};\n") + "\n};\n" + cut(today, "struct GameLines {", "\n};\n") + "\n};\n" + fn("COLD_PAGE_CODE(pgs) static void linesOf(const GameFile &file, GameLines &to) {")
left = cut(today, "\t\t\tif (action == NavArb::ActSetLeft) {\n\t\t\t\tswitch (perGameOp[", "\t\t\t} else if ((action == NavArb::ActSetAccept)") + "\t\t\t}\n"
turned = cut(today, "\t\tif (action == NavArb::ActSetLeft) {\n\t\t\tperGameSettings_remappedKeys[", "\t\t} else if ((action == NavArb::ActSetAccept)") + "\t\t}\n"
kernel = cut(today, "\t\tbool flashcardKernelOnly = ", "\n") + "\n"
# what the rows ask of the console: the menu's own words for it (Home's come out of a note), as they stand
asks = "#define HG_GUEST_VALUE(menu, home) (menu)\n" + "".join(re.findall(r"^static bool " + n + r"\(\) \{.*\}\n", today, re.M)[-1] for n in ("onDSi", "colourMemory", "registersShut"))
variables = asks + fn("int defaultDsiMode() {") + "".join(sorted(set(m + "\n" for m in re.findall(r"^(?:int|bool) perGameSettings_\w+(?:\[12\])? = [^;]+;", today, re.M))))
glue = re.sub(r"^#include .*\n", "", menu, flags=re.M)
def bare(text): return re.sub(r"^#include \"(pageOptions|pageWords|\.\./).*\n", "", text, flags=re.M)
buttons = (A / "pages/pageButtons.cpp").read_text()
def program(menu_part, page_part): return (HERE / "page_options/saves.cpp").read_text().replace("//VARIABLES", variables).replace("//LOAD", load).replace("//SAVE", save).replace("//LINES", lines).replace("//KERNEL", kernel).replace("//LEFT", left).replace("//TURNED", turned).replace("//GLUE", menu_part).replace("//PAGE", bare(page_part)).replace("//BUTTONS", bare(buttons))
CONTROLS = (
    ("LEFT and the kept number disagree for a DS game", 1, "!value ? 0 : says.homebrew || says.half ? 1 : 2;", "!value ? 0 : 1;"),
    ("another variable goes along", 1, "*vars[l] = number(l, v);", "*vars[l] = number(l, v); perGameSettings_region = 0;"),
    ("a line today's page has not", 0, "((is.shown | is.forbidden) >> today[l] & 1) << l;", "1 << l;"),
    ("the options are taken from another place in the list", 0, "{0, 18, 16, 2, 3, 5, 12, 4}", "{0, 18, 16, 2, 3, 12, 5, 4}"),
    ("the kind of failure is lost", 0, "case HomeSettingsFault::Slots: return Slots;", ""),
)
COMMON = ["-std=gnu++17", "-O1", "-w", "-fno-rtti", "-DHOME_SETTINGS_TEST=1"]
def build(d, name, src):
    p = d / name; p.mkdir(); (p / "t.cpp").write_text(src)
    for h in ("pages/pageOptions.h", "pages/pageWords.h", "language.h", "language.inl", "perGameSettings.h"): (p / h).parent.mkdir(exist_ok=True); (p / h).write_text((A / h).read_text())
    c = subprocess.run([os.environ.get("CXX", "c++"), *COMMON, "-I", p, "-I", p / "pages", "-I", HERE / "tile_page", "-I", U / "include", "-I", U / "home_guest/include", "-isystem", d / "shim", p / "t.cpp", *sorted(d.glob("*.o")), "-o", p / "t"], capture_output=True, text=True)
    if c.returncode: return None, c.stderr[:4000]
    (p / "card/sd:/_nds/TWiLightMenu/gamesettings").mkdir(parents=True); (p / "card/fat:/_nds/TWiLightMenu/gamesettings").mkdir(parents=True)
    r = subprocess.run([p / "t"], cwd=p / "card", capture_output=True, text=True, timeout=200); return r.returncode, r.stdout + r.stderr[-1500:]
with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(2) as pool:
    d = Path(t); (d / "shim").mkdir(); (d / "shim/malloc.h").write_text("#include <stdlib.h>\n")
    for s, extra in (("inifile.cpp", []), ("stringtool.cpp", ["-Dvasiprintf=vasprintf"]), ("homeSettingsStore.cpp", [])):
        subprocess.run([os.environ.get("CXX", "c++"), "-std=gnu++17", "-O1", "-w", "-c", *extra, "-I", U / "include", "-I", U / "home_guest/include", "-isystem", d / "shim", U / "source/common" / s, "-o", d / (s + ".o")], check=True)
    jobs = [pool.submit(build, d, "right", program(glue, page))]
    for i, (name, f, old, new) in enumerate(CONTROLS):
        texts = [glue, page]
        if texts[f].count(old) != 1: sys.exit("FAIL: control, not there once: " + name)
        texts[f] = texts[f].replace(old, new); jobs.append(pool.submit(build, d, "control%d" % i, program(*texts)))
    code, out = jobs[0].result(); print(out, end="")
    if code != 0: sys.exit("FAIL")
    for (name, *_), j in zip(CONTROLS, jobs[1:]):
        code, out = j.result()
        if code != 1 or "FAILED" not in out: sys.exit("FAIL: control not caught: " + name + "\n" + out)
    print("PASS, and %d of %d controls caught" % (len(CONTROLS), len(CONTROLS)))
