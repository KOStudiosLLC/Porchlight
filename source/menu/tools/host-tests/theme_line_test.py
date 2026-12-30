#!/usr/bin/env python3
"""The line "Theme" in the SELECT list: the real navThemeLine.cpp, against a card and an engine made here.
  names     found folders in a person's order, files and hidden ones left out, the set one there even without its folder
  resting   a name passed on the way prepares nothing; the one the bar rests on is prepared once
  leaving   another line, or the list closed: the set name again, and what was prepared is let go
  A         the set name: nothing; another: it comes; one that needs the restart: said first, done with the second A
Every time: changes to the source that must each be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import pathlib
import subprocess
import tempfile

SRC = pathlib.Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source"
STUBS = {
    "nds.h": "#pragma once\n#include <cstdint>\ntypedef uint32_t u32;\nunsigned keysHeld();\n",
    "common/systemdetails.h": "#pragma once\nstruct Sys { bool sd = true; bool isRunFromSD() { return sd; } }; Sys &sys();\n",
    "common/twlmenusettings.h": "#pragma once\n#include <string>\nstruct Ms { std::string dsi_theme; bool kioskMode=false; }; Ms &ms();\n",
    "language.h": "#pragma once\n#include <string>\nextern const std::string STR_BACK, STR_TH_THEME, STR_TH_OTHERS, STR_TH_USE, STR_TH_RESTART;\n",
    "navCatalogue.h": "#pragma once\nbool navCardBudgetTaken();\n",
    "gamePreview.h": "#pragma once\nbool gamePreviewBusy();\n",
    "cardRun.h": "#pragma once\nbool cardRunBusy();\n",
    "navInput.h": "#pragma once\nbool navInputPending();\n",
    "navSelectSheetView.h": "#pragma once\n#include <string>\nbool navSelectViewEnabled(); std::string navSelectViewName(const std::string &, const std::string &);\n",
    "dirent.h": "#pragma once\n#define DT_DIR 4\n#define DT_REG 8\nstruct dirent { unsigned char d_type; char d_name[256]; }; struct DIR; DIR *opendir(const char *); dirent *readdir(DIR *); int closedir(DIR *);\n",
}
MAIN = r"""
#include <cassert>
#include <cstdio>
#include <cstring>
#include "nds.h"
#include "dirent.h"
#include "common/systemdetails.h"
#include "common/twlmenusettings.h"
#include "language.h"
#include "navThemeLine.h"
volatile u32 vblankCount = 0;
const std::string STR_BACK = "Back", STR_TH_THEME = "Theme", STR_TH_OTHERS = "Other themes", STR_TH_USE = "Use it", STR_TH_RESTART = "Restart to use it";
static Ms settings; Ms &ms() { return settings; } static Sys machine; Sys &sys() { return machine; }
unsigned keysHeld() { return 0; } bool navCardBudgetTaken() { return true; } static bool film = false, run = false; bool gamePreviewBusy() { return film; } bool cardRunBusy() { return run; } bool navInputPending() { return false; } bool navSelectViewEnabled() { return true; }
std::string navSelectViewName(const std::string &, const std::string &name) { return name; }
struct DIR { int at; }; static DIR dir; static int opened = 0;
static dirent card[] = {{4, "."}, {4, ".."}, {4, "yoshi"}, {8, "read me.txt"}, {4, "Zelda"}, {4, ".Trashes"}, {4, "Cinnamoroll"}, {4, "white"}, {8, "._white"}};
DIR *opendir(const char *p) { assert(!strcmp(p, "sd:/_nds/TWiLightMenu/dsimenu/themes")); ++opened; dir.at = 0; return &dir; }
dirent *readdir(DIR *d) { return d->at < int(sizeof card / sizeof *card) ? &card[d->at++] : nullptr; } int closedir(DIR *) { return 0; }
static std::vector<std::string> ahead; static std::string used, now; static int known = -1, truth = 1, served = 0, freed = 0; static bool circle = false;
void themeUse(const std::string &n) { used = n; } bool themeUseNow(const std::string &n) { if (circle) now = n; return circle; } void themeAhead(const std::string &n) { ahead.push_back(n); known = -1; }
int themeFits(const std::string &n) { return n == ms().dsi_theme ? 1 : known; } bool themeFitsNow(const std::string &) { return known = truth; }
void themeLiveService(bool cardFree, bool, bool, bool) { ++served; freed += cardFree; }
static bool pass(int refreshes) { bool news = false; while (refreshes--) { ++vblankCount; news |= themeLineStep(); } return news; }
int main() {
    ms().dsi_theme = "WHITE";                                   // as somebody wrote it in the settings: the card says white
    assert(themeLineThere() && themeLineThere() && opened == 1);
    assert(themeLineName() == "white" && themeLineSays() == "\u2039 white \u203a" && themeLineKeys().empty());
    std::vector<std::string> all; themeLineAt(true);
    for (int i = 0; i < 4; ++i) { all.push_back(themeLineName()); themeLineTurn(1); }
    assert((all == std::vector<std::string>{"white", "yoshi", "Zelda", "Cinnamoroll"}) && themeLineName() == "white");
    assert(themeLineKeys() == "\uE001 Back   \uE07E Other themes" && !pass(60) && ahead.empty() && served == 60);
    // the row's mark that the card is taken is an old one in here; a film or a run of the card is not
    assert(freed == 60); film = true; pass(5); film = false; run = true; pass(5); run = false; assert(freed == 60); pass(1); assert(freed == 61);
    // on the way through, and at rest
    themeLineTurn(1); pass(10); themeLineTurn(1); pass(15); assert(ahead.empty() && themeLineKeys() == "\uE001 Back   \uE000 Use it");
    pass(40); assert(ahead == std::vector<std::string>{"Zelda"});
    known = 1; assert(!pass(5)); themeLineTurn(-1); assert(themeLineName() == "yoshi"); pass(30); assert(ahead.back() == "yoshi" && ahead.size() == 2);
    // left alone
    themeLineAt(false); assert(ahead.back().empty() && ahead.size() == 3 && themeLineName() == "white" && themeLineKeys().empty() && used.empty());
    themeLineAt(false); assert(ahead.size() == 3 && !pass(60) && ahead.size() == 3);
    // back on the set name after another one was prepared: that one is let go all the same
    themeLineAt(true); themeLineTurn(1); pass(30); assert(ahead.back() == "yoshi"); themeLineTurn(-1); pass(30); themeLineAt(false); assert(ahead.back().empty());
    themeLineAt(true); themeLineTurn(1); pass(30); themeLineTurn(-1); assert(themeLineTake() == ThemeLine::Same); themeLineAt(false); assert(ahead.back().empty()); ahead.resize(3);
    // A
    themeLineAt(true); assert(themeLineTake() == ThemeLine::Same && used.empty());
    themeLineTurn(1); assert(themeLineTake() == ThemeLine::Comes && used == "yoshi");
    themeLineAt(false); assert(ahead.size() == 3 && themeLineName() == "yoshi"); ms().dsi_theme = "yoshi"; assert(themeLineThere() && themeLineName() == "yoshi" && opened == 1);
    // A where the circle can be: it has come already, and nothing is left to come
    { circle = true; used.clear(); themeLineAt(true); themeLineTurn(1); const std::string name = themeLineName(); assert(themeLineAnswers() && themeLineTake() == ThemeLine::Comes && now == name && used.empty());
      const size_t n = ahead.size(); themeLineAt(false); assert(ahead.size() == n); circle = false; ms().dsi_theme = "yoshi"; themeLineThere(); assert(themeLineName() == "yoshi"); }
    // one that needs the restart: known in time, or only when A asks
    for (bool intime : {true, false}) {
        truth = 0; used.clear(); themeLineAt(true); themeLineTurn(1);
        if (intime) { pass(30); known = 0; assert(pass(1) && !pass(5)); }
        else { assert(themeLineKeys().find("Use it") != std::string::npos && themeLineTake() == ThemeLine::Ask); }
        assert(themeLineKeys() == "\uE001 Back   \uE000 Restart to use it");
        assert(themeLineTake() == ThemeLine::Restart && themeLineName() == "Zelda" && used.empty()); themeLineAt(false);
    }
    // the next name says nothing of the last one
    themeLineAt(true); themeLineTurn(1); assert(themeLineTake() == ThemeLine::Ask); themeLineTurn(1); assert(themeLineKeys().find("Use it") != std::string::npos); themeLineAt(false);
    // its folder is gone, or it was changed by somebody else meanwhile
    ms().dsi_theme = "Gone"; assert(themeLineThere() && themeLineName() == "Gone"); themeLineAt(true); themeLineTurn(1); assert(themeLineName() == "white"); themeLineAt(false);
    // the refusal of a change that was taken: the set one stands there again
    truth = 1; themeLineAt(true); themeLineTurn(1); assert(themeLineTake() == ThemeLine::Comes); themeLineAt(false); themeLineThere(); assert(themeLineName() == "Gone");
    NavThemeNames none; none.take({}, ""); none.turn(1); assert(!none.other());
    std::puts("PASS names, rest, leaving, A and the restart");
}
"""
BAD = [("prepares on the way", "vblankCount - s_turned < 20", "vblankCount - s_turned < 1"),
       ("asks again and again", "		s_asked = true;\n		themeAhead", "		themeAhead"),
       ("keeps what was only looked at", "	s.at = s.set;\n	starts();\n}\nvoid themeLineTurn", "	starts();\n}\nvoid themeLineTurn"),
       ("lets nothing go", 'if (!s_taken) themeAhead("");', ""),
       ("lets go only from another name", "if (!s_taken) themeAhead", "if (s.other()) themeAhead"),
       ("lets go what was taken", "	s_taken = true;\n", ""),
       ("reads the folder of the card in front", 'sys().isRunFromSD() ? "sd:/_nds', 'sys().isRunFromSD() ? "/_nds'),
       ("restarts without a word", "return said ? ThemeLine::Restart : ThemeLine::Ask;", "return ThemeLine::Restart;"),
       ("the last name's word stays", "static void starts() { s_asked = false; s_fits = -1;", "static void starts() { s_asked = false;"),
       ("comes twice", "if (!themeUseNow(name)) themeUse(name);", "themeUseNow(name); themeUse(name);"),
       ("believes the row's old mark", "!gamePreviewBusy()", "!navCardBudgetTaken()"),
       ("reads beside a run of the card", " && !cardRunBusy()", ""),
       ("lists files", "e->d_type == DT_DIR && ", "")]


def run(t, code):
    (t / "navThemeLine.cpp").write_text(code)
    built = subprocess.run([os.environ.get("CXX", "clang++"), "-std=c++17", "-O1", "-w", "-DNAV_SELECT_SHEET=1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-I", str(t),
                            str(t / "navThemeLine.cpp"), str(t / "main.cpp"), "-o", str(t / "t")], capture_output=True, text=True)
    assert built.returncode == 0, built.stderr[:3000]
    return subprocess.run([str(t / "t")], capture_output=True, text=True)


def main():
    with tempfile.TemporaryDirectory(prefix="theme-line-") as td:
        t = pathlib.Path(td)
        (t / "common").mkdir()
        for name, text in STUBS.items():
            (t / name).write_text(text)
        for name in ("navThemeLine.h", "themeLive.h"):
            (t / name).write_text((SRC / name).read_text())
        (t / "main.cpp").write_text(MAIN)
        code = (SRC / "navThemeLine.cpp").read_text().replace("<dirent.h>", '"dirent.h"')
        good = run(t, code)
        assert good.returncode == 0, good.stdout + good.stderr
        print(good.stdout.strip(), flush=True)
        for what, old, new in BAD:
            assert code.count(old) == 1, what
            assert run(t, code.replace(old, new)).returncode, ("not caught", what)
            print("REJECTED", what, flush=True)


if __name__ == "__main__":
    main()
