#!/usr/bin/env python3
"""The held-A confirmation for deleting a game (lane L, STATES.md section 6).

Drives the real NavHoldConfirm::State (navHoldConfirm.h is included, not
modelled) and checks every way a person could otherwise delete by accident:

  whole     A held for 60 frames from a fresh press confirms, on the 60th
  early     let go at 59 frames: nothing, and the count is back at zero
  taps      twenty 5-frame taps never add up
  run-on    A held from before the screen opened never confirms, however long
  settle    a press begun before the screen has settled does not count
  other     A with another key down does not count; a newly pressed key leaves;
            a key already down when the screen opened is ignored until let go
  stall     a pass that took 10 frames counts as two; thirty passes at least
  away      a pass that took longer than 20 frames (the lid, a sleep) leaves
  bar       the bar follows the hold and empties within a few frames

Negative controls (run every time): each rule taken out must fail this test.
Also a tripwire: the prompt in fileBrowse.cpp reads the hold from the console's
own pad and from this state, and nowhere else.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
HEADER = ARM9 / "include" / "navHoldConfirm.h"

PROGRAM = r'''
#include "navHoldConfirm.h"
#include <cstdio>
using namespace NavHoldConfirm;
static int fails = 0;
static void check(bool ok, const char *what) { if (!ok) { ++fails; std::printf("FAIL %s\n", what); } }
// Opens the screen and lets it settle with nothing pressed.
static State opened() { State s; for (int i = 0; i < ArmFrames; ++i) s.step(false, 0, 1, true); return s; }
int main() {
	{ State s = opened(); Result r = Result::Waiting; int n = 0;
	  while (r == Result::Waiting && n < 200) { r = s.step(true, 0, 1, true); ++n; }
	  check(r == Result::Confirmed && n == HoldFrames, "whole: 60 frames from a fresh press confirms on the 60th"); }
	{ State s = opened(); Result r = Result::Waiting;
	  for (int i = 0; i < HoldFrames - 1; ++i) r = s.step(true, 0, 1, true);
	  check(r == Result::Waiting, "early: 59 frames is not enough");
	  r = s.step(false, 0, 1, true);
	  check(r == Result::Waiting && s.held == 0, "early: letting go puts the count back to zero");
	  for (int i = 0; i < HoldFrames - 1; ++i) r = s.step(true, 0, 1, true);
	  check(r == Result::Waiting, "early: a second hold starts from zero"); }
	{ State s = opened(); bool any = false;
	  for (int t = 0; t < 20; ++t) {
	      for (int i = 0; i < 5; ++i) any |= s.step(true, 0, 1, true) != Result::Waiting;
	      any |= s.step(false, 0, 1, true) != Result::Waiting; }
	  check(!any, "taps: twenty 5-frame taps never add up"); }
	{ State s; bool any = false;
	  for (int i = 0; i < 600; ++i) any |= s.step(true, 0, 1, true) != Result::Waiting;
	  check(!any, "run-on: A held from before the screen opened never confirms"); }
	{ State s; bool any = false;
	  s.step(false, 0, 1, false);
	  for (int i = 0; i < 300; ++i) any |= s.step(true, 0, 1, i > 30) != Result::Waiting;
	  check(!any, "settle: a press begun before the screen settled does not count"); }
	{ State s; bool any = false;
	  for (int i = 0; i < 5; ++i) s.step(false, 0, 1, true);
	  for (int i = 0; i < 300; ++i) any |= s.step(true, 0, 1, true) != Result::Waiting;
	  check(!any, "settle: a press begun before the screen has been up 12 frames does not count"); }
	{ State s = opened(); bool any = false;
	  s.step(false, 2, 1, true);   // (a fresh other key leaves; start again with it held from the start)
	  State t; for (int i = 0; i < ArmFrames; ++i) t.step(false, 2, 1, true);
	  for (int i = 0; i < 300; ++i) any |= t.step(true, 2, 1, true) != Result::Waiting;
	  check(!any, "other: A with another key down does not count");
	  check(t.step(true, 0, 1, true) == Result::Waiting && t.held == 1, "other: the count starts when the other key is let go"); }
	{ State s = opened();
	  for (int i = 0; i < 30; ++i) s.step(true, 0, 1, true);
	  check(s.step(true, 4, 1, true) == Result::Left, "other: a newly pressed key leaves"); }
	{ State s;   // B still down from the first screen: ignored until let go, then B leaves
	  bool left = false;
	  for (int i = 0; i < 30; ++i) left |= s.step(false, 2, 1, true) == Result::Left;
	  check(!left, "other: a key already down when the screen opened does not leave");
	  s.step(false, 0, 1, true);
	  check(s.step(false, 2, 1, true) == Result::Left, "other: let go and pressed again, it leaves"); }
	{ State s = opened(); Result r = Result::Waiting; int n = 0;
	  while (r == Result::Waiting && n < 200) { r = s.step(true, 0, 10, true); ++n; }
	  check(r == Result::Confirmed && n == HoldFrames / MaxStep, "stall: a 10-frame pass counts as two"); }
	{ State s = opened();
	  for (int i = 0; i < 30; ++i) s.step(true, 0, 1, true);
	  check(s.step(true, 0, AwayFrames + 1, true) == Result::Left, "away: a very long pass leaves"); }
	{ State s = opened();
	  for (int i = 0; i < 40; ++i) s.step(true, 0, 1, true);
	  check(s.bar == 40, "bar: follows the hold");
	  int n = 0; while (s.bar > 0 && n < 100) { s.step(false, 0, 1, true); ++n; }
	  check(n >= 2 && n <= 6, "bar: empties within a few frames, not at once"); }
	if (!fails) std::printf("OK\n");
	return fails ? 1 : 0;
}
'''

CONTROLS = {
    "no fresh press needed": ("if (!button && settled && age >= ArmFrames) armed = true;", "armed = true;"),
    "taps add up": ("\t\t\theld = 0;\n", "\t\t\t;\n"),
    "another key does not block": ("} else if (button && !other) {", "} else if (button) {"),
    "another key does not leave": ("if (freshOther) return Result::Left;", ""),
    "a stall holds for you": ("const int add = frames < 1 ? 1 : frames > MaxStep ? MaxStep : frames;", "const int add = frames < 1 ? 1 : frames;"),
    "a sleep does not leave": ("if (frames > AwayFrames) return Result::Left;", ""),
    "half a second is enough": ("constexpr int HoldFrames = 60;", "constexpr int HoldFrames = 30;"),
}


def run(header_text):
    with tempfile.TemporaryDirectory() as td:
        td = pathlib.Path(td)
        (td / "navHoldConfirm.h").write_text(header_text)
        (td / "t.cpp").write_text(PROGRAM)
        cc = subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", "-I", str(td), str(td / "t.cpp"), "-o", str(td / "t")],
                            capture_output=True, text=True)
        if cc.returncode:
            return None, cc.stderr
        r = subprocess.run([str(td / "t")], capture_output=True, text=True)
        return r.returncode == 0, r.stdout


def wiring():
    fb = (ARM9 / "source" / "fileBrowse.cpp").read_text()
    undo = (ARM9 / "source" / "navUndo.cpp").read_text()
    start = fb.index("static int navHideDeletePrompt(")
    body = fb[start:fb.index("\nstatic int navFileOpsQuestion(const NavFileOps::Refusal", start)]
    checks = {
        "the hold is read from the console's own pad": "const u32 raw = keysCurrent();" in body and "navHook" not in body,
        "the hold is judged by NavHoldConfirm": "hold.step((raw & KEY_A) != 0, raw & OtherKeys," in body,
        "only a confirmed hold deletes": body.count("result = 1;") == 1
            and re.search(r"if \(held == NavHoldConfirm::Result::Confirmed\) \{ result = 1;", body) is not None,
        "every key but A counts as another key": all(k in body for k in ("KEY_B", "KEY_X", "KEY_Y", "KEY_L", "KEY_R", "KEY_START",
            "KEY_SELECT", "KEY_UP", "KEY_DOWN", "KEY_LEFT", "KEY_RIGHT", "KEY_TOUCH")),
        "Hide is the first row and the one selected": "std::vector<std::string> rows{hideWord};" in body and "int selected = 0" in body,
        "Delete is offered only where the caller allows": "if (offerDelete) rows.push_back(forGood ? STR_FO_DELETE_MORE : STR_FO_DELETE);" in body,
        "one press takes it only when it can come back": body.count("result = selected ? 1 : 2") == 1
            and "if (selected == 0 || !forGood) { result = selected ? 1 : 2;" in body,
        "for good is planned where the game cannot be put away, and nowhere else": fb.count("NavUndo::remove(folder, name, navFileOpsTitle(CURPOS), forGood)") == 1
            and "Planner().deleteGame(" not in fb and undo.count("Planner().deleteGame(folder, name, title)") == 2
            and "out = forGood ? NavFileMenu::Planner().deleteGame(folder, name, title) : NavFileMenu::Planner().putAway(folder, name, title);" in undo
            and "if (forGood || out.refusal.why != NavFileOps::Why::CardFull) return out;\n\tforGood = true;\n\tforGoodInstead(out, folder, name, title);" in undo,
        "the stock one-press delete is switched off": "constexpr bool stockDelete = false;" in fb
            and "if (stockDelete && (promptAction == NavArb::ActDeleteGame)" in fb and "stockDelete && !isTwlm[CURPOS] && !isDirectory[CURPOS] && !ms().preventDeletion ? NavArb::FCanDelete : 0" in fb,
        "other sheet skins take the same prompt": "if (navLibraryEnabled() || (sheetSkin && !entry->isDirectory && !isTwlm[CURPOS])) {" in fb,
        "the library's prompt for a game is this one": "? navHideDeletePrompt(label.title, label.detail, wasHidden ? STR_FO_SHOW : STR_FO_HIDE, NAV_DELETE && !dirInfoIniFound, forGood)" in fb,
    }
    return [k for k, ok in checks.items() if not ok]


def main():
    text = HEADER.read_text()
    ok, out = run(text)
    if ok is None:
        sys.exit("FAIL: test program did not compile\n" + out)
    if not ok:
        print(out, end="")
        sys.exit(1)
    missed = []
    for name, (old, new) in CONTROLS.items():
        if text.count(old) != 1:
            sys.exit("FAIL: control '%s' no longer matches the header" % name)
        bad, _ = run(text.replace(old, new))
        if bad is None or bad:
            missed.append(name)
    if missed:
        sys.exit("FAIL: broken rules not detected: " + ", ".join(missed))
    broken = wiring()
    if broken:
        sys.exit("FAIL wiring: " + "; ".join(broken))
    print("PASS hold to delete: all %d broken-rule controls detected, prompt wired to it" % len(CONTROLS))


if __name__ == "__main__":
    main()
