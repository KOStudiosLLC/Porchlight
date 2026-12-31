#!/usr/bin/env python3
"""A program without art is started right after the step onto it: its card has its own drawn label, not the unknown card's.

Compiles the REAL openFallbackLabel() of gameCase.cpp against stand-ins. Its art is looked for some refreshes after a step (boxArtLoaded);
until then neither a drawn box nor the wish for one says what it is. A game kept by its ID may still turn out to have a real box: as before.
Breaks that must each be caught: see CONTROLS."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source/gameCase.cpp"
CONTROLS = (("nothing known early", "||early;", ";"),
            ("a game with an ID too", "!*navGameKey(CURPOS,Kept::Inside) && ", ""),
            ("also after its art was looked for", "(!boxArtLoaded || isHomebrew[CURPOS]) && ", ""),
            ("homebrew only until its art was looked for", " || isHomebrew[CURPOS]", ""),
            ("Details too", "early=labelAlone && ", "early="),
            ("although nothing is drawn at all", " && drawnWanted()", ""),
            ("with a picture beside it too", " && !navCoverBeside();", ";"))
MAIN = r'''
#include <cstdio>
#include <cstring>
enum class Kept { Inside, Case };
static int CURPOS = 0; static bool isHomebrew[41]; static bool labelAlone, boxArtLoaded, wanted_, isReady, isAwaited, isSelected, isBeside, insideDrawn, fallbackAttempted, fallbackLoading;
static int contentsFlags, fallbackRead, manualPages; static size_t contentsRead; static FILE *contentsFile, *bookletFile; static const char *insideKey = "";
static struct { char id[8]; int flags; } current;
static bool selectedCase() { return isSelected; }
static bool drawnWanted() { return wanted_; }
static bool navCoverBeside() { return isBeside; }
static bool gameCaseDrawnAwaited() { return isAwaited; }
static const char *navGameKey(int, Kept) { return insideKey; }
struct Booklet { struct { const char *c_str() const { return ""; } } program; int pages = 0; explicit operator bool() const { return pages > 0; } };   // (no program here brings a manual: nav_own_box_test)
namespace GameCaseDrawn { static const char *keyFor(int) { return "~a"; } static const Booklet &booklet(const char *) { static const Booklet none; return none; } static bool is(const char *id) { return *id == '~'; } static bool ready(int) { return isReady; } static bool openCase(int) { return true; } }
static FILE *open_() { return stdin; }
#define fopen(a, b) open_()
@FUNCTION@
struct Want { const char *what; bool alone, loaded, drawn, ready, awaited, selected; const char *id; int flags; const char *key; bool own, beside, home; };
int main() {
    const Want all[] = {
        {"a program, started right after the step", true, false, true, false, false, false, "", 0, "", true},
        {"the same while its plain paper comes in", true, false, true, false, false, true, "~a", 15, "", true},
        {"a program whose box is awaited", true, true, true, false, true, false, "", 0, "", true},
        {"a program with a cover of its own, found", true, true, true, false, false, false, "", 0, "", false},
        {"homebrew whose art was looked for already", true, true, true, false, false, false, "", 0, "", true, false, true},
        {"homebrew with a picture beside it, looked for already", true, true, true, false, false, false, "", 0, "", false, true, true},
        {"a program with a picture beside it, right after the step", true, false, true, false, false, false, "", 0, "", false, true},
        {"a game with an ID, right after the step", true, false, true, false, false, false, "", 0, "ABCD", false},
        {"a game whose real case stands", true, true, true, false, false, true, "ABCD", 7, "ABCD", false},
        {"Details of a program before anything is known", false, false, true, false, false, false, "", 0, "", false},
        {"nothing is ever drawn with these settings", true, false, false, false, false, false, "", 0, "", false}};
    int bad = 0;
    for (const Want &w : all) {
        labelAlone = w.alone; boxArtLoaded = w.loaded; wanted_ = w.drawn; isReady = w.ready; isAwaited = w.awaited; isSelected = w.selected; isBeside = w.beside; isHomebrew[CURPOS] = w.home; strcpy(current.id, w.id); current.flags = w.flags; insideKey = w.key;
        contentsFlags = 0; fallbackAttempted = insideDrawn = unknownCard = false; openFallbackLabel();
        if (insideDrawn != w.own || unknownCard == w.own) { printf("%s: %s\n", w.what, insideDrawn ? "its own label" : "the unknown card"); ++bad; }
    }
    return bad ? 1 : 0;
}
'''


def run(function):
    with tempfile.TemporaryDirectory() as d:
        c = Path(d) / "t.cpp"
        c.write_text(MAIN.replace("@FUNCTION@", function))
        built = subprocess.run(["c++", "-std=c++17", "-w", "-o", d + "/t", str(c)], capture_output=True, text=True)
        if built.returncode:
            sys.exit("case_early_label_test: does not compile\n" + built.stderr[:1500])
        r = subprocess.run([d + "/t"], capture_output=True, text=True)
        return r.returncode, r.stdout


text = SOURCE.read_text()
found = re.search(r"^bool unknownCard=false, askedDrawn=false;.*?^void openFallbackLabel\(\) \{\n.*?^\}\n", text, re.S | re.M)
if not found:
    sys.exit("case_early_label_test: openFallbackLabel() is not there")
code, said = run(found[0])
print(said, end="")
ok = code == 0
for name, a, b in CONTROLS:
    if found[0].count(a) != 1:
        print(f"control {name}: its line is not there once"); ok = False; continue
    caught = run(found[0].replace(a, b))[0] != 0
    print(f"control: {name} -> {'caught' if caught else 'NOT CAUGHT'}")
    ok &= caught
print("case_early_label_test:", "PASS" if ok else "FAIL")
sys.exit(not ok)
