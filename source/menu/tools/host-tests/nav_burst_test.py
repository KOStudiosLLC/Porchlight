#!/usr/bin/env python3
"""What is deleted goes to pieces (navBurstDraw.h): it begins as the thing, ends with nothing, never touches the bar or the last line, sends every
dot it changes, and coming back is the same backwards. The menu's own drawing on the desk, with controls that must fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / "romsel_dsimenutheme/arm9/source"; HEAD = (SRC / "navBurstDraw.h").read_text(encoding="utf-8")
CONTROLS = [
    ("a line that is not the stage's", "if (Y < Top0 || Y >= Under) continue;", "if (Y < 0 || Y >= 192) continue;"),
    ("something is left", "const int life = 15 + c * (BurstLife - 15) / 256;", "const int life = 15 + c * (BurstLife + 15) / 256;"),
    ("it begins as the thing", "const int near = One + (d * 12 - 900) * e / One", "const int near = One * 3 / 4"),
    ("whole again it is not the thing", "if (from[x]) to[x] = from[x];", "to[x] = from[x];"),
    ("a change that is not sent", "sent.x0 = std::min<int>(sent.x0, r.from);", ""),
]


def run(head, sanitize):
    with tempfile.TemporaryDirectory(prefix="nav-burst-") as scratch:
        t = Path(scratch); (t / "navBurstDraw.h").write_text(head, encoding="utf-8")
        subprocess.run(["c++", "-std=c++20", "-O1", "-w", *sanitize, "-I" + str(t), "-I" + str(SRC), "-I" + str(ROOT / "romsel_dsimenutheme/arm9/include"), "-I" + str(ROOT / "universal/include"),
                        str(ROOT / "tools/host-tests/nav_burst_test.cpp"), "-o", str(t / "probe")], check=True)
        return subprocess.run([str(t / "probe")], capture_output=True, text=True)


r = run(HEAD, ["-fsanitize=address,undefined"]); assert r.returncode == 0, "FAIL: " + r.stdout[:1500] + r.stderr[-1500:]
for name, a, b in CONTROLS:
    assert HEAD.count(a) == 1, (name, HEAD.count(a)); r = run(HEAD.replace(a, b), []); assert r.returncode and name in r.stdout, "the control goes through: " + name + " " + r.stdout[:300]
# A key pressed while it flies: kept from the first picture on (A and START from the new name on), answered at once, and Undo then runs it backwards.
B = (SRC / "fileBrowse.cpp").read_text(encoding="utf-8"); at = B.index("\tnavBurstGo(CURPOS);"); part = B[at:B.index("navFileOpsRows.clear();", at)]
order = ["navBurstGo(CURPOS);", "navKeyCatcherViewChanging(KEY_X | KEY_Y);", "titleUpdate(", "navKeyCatcherViewReady();", "while (navBurstRuns() && !navInputPending() && !navKeyCatcherBanked())", "navBurstHurry();"]
where = [part.find(x) for x in order]; assert -1 not in where and where == sorted(where), "a key in the burst waits or is lost: %s" % where
assert "way == Flies && done && done->op == Op::PutBack) stop(true)" in (SRC / "navBurst.cpp").read_text(encoding="utf-8"), "Undo in the middle of it has nothing left to bring back"
lift = B[B.index("navCarryTopBeat(NavObject::CarryEvent::Lift, liftTop);"):]; assert "!navBurstOnStage()" in lift[:lift.index("clearBoxArt();")], "the next tile lifted wipes the pieces off the upper screen, and they come back"
N = (SRC / "navBurst.cpp").read_text(encoding="utf-8"); tick = N[N.index("bool navBurstTick() {"):]
assert -1 < tick.find("if (came && unsent()) return true;") < tick.index("stageShuts()"), "the stage is shut over the last cracks: the thing that came back is drawn and never sent"
print("nav_burst_test: ok, %d controls fail" % len(CONTROLS))
