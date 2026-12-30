#!/usr/bin/env python3
"""kept_names_test.py: the names kept of the menu's folders of one file a game (navKeptNames.cpp, the real file, over real folders).
  before   nothing is claimed before a folder has been read to its end; it is read in pieces, once, and then the card is not used again
  there    no file that is there is ever called absent, whatever its capitals; one that is not there is; other folders, deeper files and odd names are never claimed
  written  a file made is no longer absent, also while the folder is still being read; one that is deleted costs its question; the folder made, renamed or deleted, one above it, a short name (~, but not a drawn case's ~1a2b3c4d.new) or an unknown
           path: nothing is claimed until it has been read anew; a write elsewhere changes nothing; the same card under another device's name counts
  none     a card without the folder: everything in it is absent, until the folder is made; more than 4,096 files: nothing is claimed
  details  readDetails() reads the details' folder and only that, wherever it stands in the list; a list without it does not build
Control: a copy that is not told of a new file must be caught, and one that claims before the end. And the wrappers (navFsHooks.cpp) ask it only for reads. Host only."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, sys, tempfile
from pathlib import Path
M = Path(__file__).resolve().parents[2]; S = M / "romsel_dsimenutheme/arm9/source"
MAIN = r'''
#include "navKeptNames.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <nds.h>
u32 ticks = 0;
#ifdef HOME_GUEST
u32 navTicks() { return 0; }
#else
u32 navTicks() { return ticks += 100; }
#endif
 u32 navTicksToUs(u32 t) { return t; }
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)
using namespace NavKeptNames; static const std::string T = "sd:/_nds/TWiLightMenu/", L = "sd:/_nds/twilightmenu/";
static void put(const std::string &p) { FILE *f = fopen((T + p).c_str(), "wb"); if (!f) abort(); fclose(f); }
static bool gone(const std::string &p) { return absent((T + p).c_str()); }
static int run() { int n = 0; while (n < 10000 && readPiece()) ++n; return n; }
int main(int argc, char **) {
    mkdir("sd:", 0700); mkdir("sd:/_nds", 0700); mkdir("sd:/_nds/TWiLightMenu", 0700); for (const char *d : {"gameinfo", "caseart", "boxart"}) mkdir((T + d).c_str(), 0700);
    std::vector<std::string> have; char b[80]; for (int i = 0; i < 460; ++i) { snprintf(b, sizeof b, "gameinfo/A%03X.ini", i); have.push_back(b); snprintf(b, sizeof b, "caseart/A%03X.bin", i); have.push_back(b); snprintf(b, sizeof b, "boxart/Some Game, The (%d) (En,Fr).nds.png", i); have.push_back(b); }
    have.push_back("gameinfo/library.pack"); have.push_back("gameinfo/.odd.ini"); for (auto &h : have) put(h);
    const auto none = [&] { for (auto &h : have) if (gone(h)) return false; return true; };
    if (argc > 1) {   // who asks for many of the details' files waits for just that folder, wherever it stands in the list
        int n = 0; while (n < 10000 && readDetails()) ++n;
        CHECK(n > 5 && gone("gameinfo/NONE.ini") && none() && !gone("caseart/NONE.bin") && !gone("boxart/NONE.png") && !gone("caseinside/NONE.bin"));
        CHECK(readPiece() && !readDetails()); run(); CHECK(gone("caseart/NONE.bin") && gone("boxart/NONE.png") && none()); puts("ok"); return 0;
    }
    CHECK(!gone("gameinfo/NONE.ini"));
    int n = 0; bool claimed = false; while (readPiece()) { ++n; CHECK(none()); if (!claimed && gone("gameinfo/NONE.ini")) claimed = true; if (n == 6) { CHECK(!claimed); put("gameinfo/LATE.ini"); noteChange((L + "gameinfo/late.ini").c_str()); } CHECK(!gone("gameinfo/LATE.ini")); CHECK(n < 1000); }
    CHECK(claimed && n > 30 && !readPiece()); CHECK(none());
    CHECK(gone("en/caseart/A001.bin") && gone("en/boxart/A001.png") && says((T + "en/caseinside/A001.bin").c_str()) == 0 && says((T + "caseart/A001.bin").c_str()) == 1 && says((T + "en/A001.bin").c_str()) == -1 && says((T + "icons/x.png").c_str()) == -1 && says(nullptr) == -1);
    CHECK(gone("gameinfo/NONE.ini") && gone("caseart/A001.ini") && gone("boxart/A001.png") && gone("caseinside/A001.bin"));
    CHECK(absent("SD:/_NDS/twilightmenu/GAMEINFO/none.INI") && !absent("sd:/_nds/twilightmenu/GAMEINFO/a001.INI"));
    CHECK(!gone("gameinfo") && !gone("gameinfo/") && !gone("gameinfo/x/y.ini") && !gone("icons/none.png") && !gone("gameinfo/NONE~1.INI") && !gone("gameinfo/deep\\x.ini") && !gone("gameinfo/n\xC3\xB6.ini") && !gone("gameinfo/none.") && !gone("gameinfo/none ") && !absent(nullptr) && !absent("") && !absent("s") && !absent("fat:/_nds/TWiLightMenu/gameinfo/NONE.ini") && !absent("gameinfo/NONE.ini"));
    put("caseart/NEWG.bin"); noteChange("fat:/_nds/twilightmenu/caseart/newg.bin"); CHECK(!gone("caseart/NEWG.bin") && gone("caseart/NEWH.bin"));
    unlink((T + "caseart/NEWG.bin").c_str()); noteChange((L + "caseart/newg.bin").c_str()); CHECK(!gone("caseart/NEWG.bin"));
    for (const char *p : {"sd:/roms/nds/a.nds", "sd:/_nds/twilightmenu/settings.ini", "sd:/_nds/twilightmenu/gameinfo/deep/a.ini", "sd:/_nds/twilight", "sd:/_nds/twilightmenu/gameinfo2", "sd:/_nds/twilightmenu/cache/boxes/~1a2b3c4d.new"}) { noteChange(p); CHECK(gone("gameinfo/NONE.ini") && !readPiece()); }
    for (const char *p : {"sd:/_nds/twilightmenu/gameinfo", "sd:/_nds/twilightmenu", "sd:/_nds", "sd:/_nds/", "sd:/", (const char *)nullptr, "sd:/_nds/twilig~1/gameinfo/none.ini", "fat:/_nds"}) { noteChange(p); CHECK(!gone("gameinfo/NONE.ini")); CHECK(run() > 5); CHECK(gone("gameinfo/NONE.ini") && none()); }
    noteChange("sd:/_nds/twilightmenu/gameinfo"); readPiece(); readPiece(); noteChange("sd:/_nds/twilightmenu/gameinfo"); CHECK(run() > 5 && gone("gameinfo/NONE.ini") && none());   // in the middle of it
    mkdir((T + "caseinside").c_str(), 0700); noteChange((L + "caseinside").c_str()); CHECK(!gone("caseinside/A001.bin")); put("caseinside/A001.bin"); run(); CHECK(!gone("caseinside/A001.bin") && gone("caseinside/A002.bin"));
    mkdir((T + "en").c_str(), 0700); mkdir((T + "en/caseart").c_str(), 0700); put("en/caseart/A001.bin"); noteChange((L + "en").c_str()); CHECK(says((T + "en/caseart/A001.bin").c_str()) == -1 && gone("caseart/A001.ini")); CHECK(run() > 3 && says((T + "en/caseart/a001.BIN").c_str()) == 1 && gone("en/caseart/A002.bin") && gone("en/boxart/A001.png"));
    for (int i = 0; i < 4200; ++i) { snprintf(b, sizeof b, "boxart/m%d.png", i); put(b); } noteChange(nullptr); run(); CHECK(!gone("boxart/NONE.png") && gone("gameinfo/NONE.ini") && !readPiece());
    puts("ok"); }
'''
HOME = MAIN[:MAIN.index('int main(')] + r'''
int main() {   // Home: the same folders, and one of any size in steps, without a timer
    for (const char *d : {"sd:", "sd:/_nds", "sd:/_nds/TWiLightMenu"}) mkdir(d, 0700); for (const char *d : {"caseart", "en", "en/caseart"}) mkdir((T + d).c_str(), 0700); char b[80]; put("caseart/A001.bin");
    for (int i = 0; i < 300; ++i) { snprintf(b, sizeof b, "en/caseart/A%03X.bin", i); put(b); }
    CHECK(says((T + "en/caseart/A001.bin").c_str()) == -1); const int n = run(); CHECK(n >= 11 && n < 18 && !readPiece());
    CHECK(says((T + "en/caseart/A001.bin").c_str()) == 1 && says((T + "en/caseart/B001.bin").c_str()) == 0 && says((T + "en/caseinside/A001.bin").c_str()) == 0 && says((T + "caseart/A001.bin").c_str()) == 1 && says((T + "caseart/A002.bin").c_str()) == 0);
    puts("ok"); }
'''
def run(d, name, change=(), home=False, details=False):
    w = d / name; (w / "common").mkdir(parents=True); text = (S / "navKeptNames.cpp").read_text(); head = (S / "navKeptNames.h").read_text()
    for a, b in change: assert text.count(a) + head.count(a) == 1, a; text = text.replace(a, b); head = head.replace(a, b)
    (w / "navKeptNames.cpp").write_text(text); (w / "navKeptNames.h").write_text(head); (w / "main.cpp").write_text(HOME if home else MAIN)
    (w / "nds.h").write_text("#pragma once\n#include <cstdint>\ntypedef uint32_t u32;\n"); (w / "navTrace.h").write_text("#pragma once\n#include <nds.h>\nu32 navTicks(); u32 navTicksToUs(u32);\n")
    (w / "screenClock.h").write_text("#pragma once\n#include <nds.h>\nnamespace ScreenClock { inline u32 now() { static u32 t = 0; return t += 40; } inline u32 us(u32 from) { return now() - from; } }\n")   # Home's clock: 40 us a name
    (w / "common/systemdetails.h").write_text("#pragma once\nstruct Sys { bool isRunFromSD() { return true; } }; inline Sys &sys() { static Sys s; return s; }\n")
    subprocess.run(["c++", "-std=c++20", "-g", "-fsanitize=address,undefined", "-Wall", *(["-DHOME_GUEST"] if home else []), "-I", w, "-o", w / "t", w / "main.cpp", w / "navKeptNames.cpp"], check=True); r = w / "card"; r.mkdir()
    q = subprocess.run([w / "t", *["details"] * details], cwd=r, capture_output=True, text=True); return q.returncode == 0 and q.stdout.strip() == "ok", (q.stdout + q.stderr)[-1200:]
hooks = (S / "navFsHooks.cpp").read_text(); make = (S.parent / "Makefile").read_text()
wired = "if (!NavListingCache::openChangesListing(flags) && NavKeptNames::absent(path))" in hooks and "NavKeptNames::noteChange(ok ? p.c_str() : nullptr);" in hooks and "--wrap=_stat_r" in make
with tempfile.TemporaryDirectory() as td:
    d = Path(td); good, said = run(d, "real")
    if not good: print(said)
    inHome, said = run(d, "home", home=True); print("in Home:", "right" if inHome else "WRONG " + said)
    deaf = run(d, "deaf", [("if (const int i = folderOf(at, name); i >= 0) return sets[i].add(name);", "if (folderOf(at, name) >= 0) return;")])[0]; tilde = run(d, "tilde", [("if (t != path && t[-1] != '/') { path", "{ path")])[0]; early = run(d, "early", [("return state == Known && !file.empty()", "return state != Unknown && !file.empty()"), ("bool known() const { return state == Known; }", "bool known() const { return state != Unknown; }")])[0]
    print("control: not told of a new file ->", "NOT CAUGHT" if deaf else "caught"); print("control: claims before the end ->", "NOT CAUGHT" if early else "caught"); print("control: a drawn case makes it forget ->", "NOT CAUGHT" if tilde else "caught"); print("wrappers:", "right" if wired else "WRONG")
    names = '"en/boxart", "gameinfo", "caseart", "boxart", "caseinside"}'
    last = (names, '"en/boxart", "caseart", "boxart", "caseinside", "gameinfo"}')
    waits = all(run(d, n, c, details=True)[0] for n, c in (("details", ()), ("details-last", (last,))))
    number = run(d, "number", (last, ("return (sets[Details].wanted() || reads == Details) && readPiece(2500, Details);", "return (sets[0].wanted() || reads == 0) && readPiece();")), details=True)[0]
    try: run(d, "without", ((names, '"en/boxart", "caseart", "boxart", "caseinside", "x"}'),)); without = True
    except subprocess.CalledProcessError: without = False
    print("the details' folder is waited for wherever it stands ->", "yes" if waits else "NO"); print("control: it is asked for by its number ->", "NOT CAUGHT" if number else "caught"); print("control: a list without it ->", "NOT CAUGHT" if without else "does not build")
    ok = good and inHome and not deaf and not early and not tilde and wired and waits and not number and not without; print("kept_names_test:", "PASS" if ok else "FAIL"); sys.exit(0 if ok else 1)
