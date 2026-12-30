#!/usr/bin/env python3
"""quietFor(30) means: no pixel of the top-screen object changes for 30 ticks.

The menu's writers wait for State::quietFor() (navObjectMotion.h), so that a
write never holds up an animation. This drives the REAL State and paints the
REAL picture (paint()) on every tick, with the idle sway off, for 30 seconds in
each of sixteen scenarios: a folder with no, one, two and three papers, folders
in which one or all of the first three things have no icon, a program's
plaque, the Back arrow, a folder that takes another's place, a plaque and a
folder that are looked at and carried, and a folder that is entered. The papers' dice are rolled four ways.

  still     from a quiet tick on, the picture stays the same for 30 ticks,
            unless a button is pressed in between
  handed    the stage is quiet 28 ticks after an empty folder, a plaque or the
            arrow is chosen, 48 ticks after a folder with papers
  not idle  most of the 30 seconds is quiet, and the papers do hop in between

Nine small breaks of the source must each be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#define NAV_OBJECT_IDLE_LIFE 0
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "case_raster/nds_trig_host.h"
using namespace NavObject;
static constexpr int Ahead = 30, Ticks = 1800;
static uint8_t icons[3][512], art[512]; static uint16_t pals[3][16], artPal[16];
static const Trig trig{[](int a) { return sinLerp(a); }, [](int a) { return cosLerp(a); }};
static Batch batch;
static int bad = 0;

static Source sourceFor(Kind k) { Source s; s.childCount = 0; if (k != Kind::Back) { s.icon = art; s.iconPalette = artPal; } return s; }
static void attach(State &st, int n, int without = 0) {   // without: the bits of the things that have no icon
    NavFolderContents::Sample smp; smp.ready = true; smp.count = n; smp.empty = n == 0; smp.unknown = false;
    for (int i = 0; i < n; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = !(without >> i & 1);
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder && st.attachChildren(slot->id, slot->generation, smp)) return;
}
struct Picture { std::vector<uint16_t> px; std::vector<uint8_t> al; };
static Picture picture(const State &st) {
    Picture p{std::vector<uint16_t>(GameCaseRaster::Pixels), std::vector<uint8_t>(GameCaseRaster::Pixels)};
    if (st.presence > 0) paint(st, batch, trig, p.px.data(), p.al.data(), Rect{0, 0, Width, Height});
    for (int i = 0; i < GameCaseRaster::Pixels; ++i) if (!p.al[i]) p.px[i] = 0;
    return p;
}
static int differ(const Picture &a, const Picture &b) { int n = 0; for (int i = 0; i < GameCaseRaster::Pixels; ++i) n += a.px[i] != b.px[i] || a.al[i] != b.al[i]; return n; }
enum Event { None, Replace, Look_, Carry, Enter };
struct Scenario { const char *name; Kind kind; int papers; Event event; int handed; int without; };
static void run(const Scenario &s, unsigned roll) {
    State st; st.select(s.kind, 7, sourceFor(s.kind), false);
    if (s.kind == Kind::Folder) attach(st, s.papers, s.without);
    Picture last; int shown = -1, firstQuiet = -1, quiet = 0, changes = 0, broken = 0;
    std::vector<int> open;      // the quiet ticks since the last press
    std::vector<bool> counted(Ticks);
    for (int t = 0; t < Ticks; ++t) {
        bool pressed = false;
        if (t == 300 && s.event != None) {
            pressed = true;
            if (s.event == Replace) { st.select(s.kind, 8, sourceFor(s.kind), false); attach(st, s.papers, s.without); }
            if (s.event == Look_ && !st.look.press(st.lookCanAct(), Look::HoldTicks)) { printf("  FAIL: %s: the look was refused\n", s.name); ++bad; }
            if (s.event == Carry && !st.carryBeat(CarryEvent::Lift, 82)) { printf("  FAIL: %s: the lift was refused\n", s.name); ++bad; }
            if (s.event == Enter) st.commit(Action::Enter, 7);
        }
        if (t == 340 && s.event == Carry) { pressed = true; st.carryBeat(CarryEvent::Place, 82); }
        if (pressed) open.clear();
        st.tick(1);
        if (st.current().paperTick == 1) st.current().paperRng = roll;
        const Picture now = picture(st);
        if (shown < 0 && st.presence > 0) shown = t;
        const int d = t ? differ(last, now) : 0;
        if (d) {
            ++changes;
            for (int q : open) if (q >= t - Ahead && !counted[q]) {
                counted[q] = true;
                if (broken++ < 2) printf("  FAIL: %s, dice %u: quiet at tick %d, but %d pixels change at tick %d\n", s.name, roll, q, d, t);
            }
        }
        if (st.quietFor(Ahead) && shown >= 0) { ++quiet; if (firstQuiet < 0) firstQuiet = t; open.push_back(t); }
        last = now;
    }
    if (firstQuiet < 0 || firstQuiet > s.handed) { printf("  FAIL: %s: first quiet at tick %d, wanted by %d\n", s.name, firstQuiet, s.handed); ++broken; }
    if (quiet < Ticks * 6 / 10) { printf("  FAIL: %s: quiet on only %d of %d ticks\n", s.name, quiet, Ticks); ++broken; }
    if (changes < 5 || (s.papers && s.without != 7 && s.event != Enter && changes < 100)) { printf("  FAIL: %s: only %d ticks moved a pixel: nothing was tested\n", s.name, changes); ++broken; }
    bad += broken;
    printf("  %s, dice %u: quiet from tick %d, on %d of %d ticks; a pixel moved on %d\n",
           s.name, roll, firstQuiet, quiet, Ticks, changes);
}
// Information only: nobody chooses anything in the folder just entered, and it leaves by itself.
static void note() {
    State st; st.select(Kind::Folder, 7, sourceFor(Kind::Folder), false); attach(st, 0);
    int quietUntil = -1, leaves = -1;
    for (int t = 0; t < 700 && leaves < 0; ++t) {
        if (t == 300) st.commit(Action::Enter, 7);
        if (t == 306) st.select(Kind::None, 0, Source{}, false);
        st.tick(1);
        if (t > 306 && st.presence < Max) leaves = t; else if (st.quietFor(Ahead)) quietUntil = t;
    }
    printf("  note, not a check: a folder entered on a row that shows nothing leaves by itself at tick %d; quietFor(%d) still says quiet at tick %d\n", leaves, Ahead, quietUntil);
}
int main(int argc, char **) {
    for (int i = 0; i < 3; ++i) { for (int k = 0; k < 512; ++k) icons[i][k] = uint8_t(k * 7 + i * 31); for (int k = 0; k < 16; ++k) pals[i][k] = uint16_t(0x8000 | (k * 2131 + i * 77)); }
    for (int k = 0; k < 512; ++k) art[k] = uint8_t(k * 5);
    for (int k = 0; k < 16; ++k) artPal[k] = uint16_t(0x8000 | k * 2003);
    const Scenario all[] = {
        {"an empty folder", Kind::Folder, 0, None, 28}, {"one paper", Kind::Folder, 1, None, 48}, {"two papers", Kind::Folder, 2, None, 48},
        {"three papers", Kind::Folder, 3, None, 48}, {"a plaque", Kind::App, 0, None, 28}, {"the arrow", Kind::Back, 0, None, 28},
        {"a folder for another", Kind::Folder, 3, Replace, 48}, {"a plaque looked at", Kind::App, 0, Look_, 28}, {"a plaque carried", Kind::App, 0, Carry, 28},
        {"looked at", Kind::Folder, 3, Look_, 48}, {"carried", Kind::Folder, 3, Carry, 48},
        {"entered", Kind::Folder, 3, Enter, 48},
        {"the first without an icon", Kind::Folder, 3, None, 48, 1}, {"the middle one without", Kind::Folder, 3, None, 48, 2}, {"the last without", Kind::Folder, 3, None, 48, 4},
        {"none with an icon", Kind::Folder, 3, None, 48, 7}};
    for (const auto &s : all) for (unsigned roll : {1u, 23758u, 31677u, 364275u}) {
        if (roll != 1 && !s.papers) continue;
        run(s, roll);
        if (argc > 1 && bad) return 1;   // a control: the first catch is enough
    }
    if (argc == 1) note();
    return bad ? 1 : 0;
}
"""

SPEED = ("            if (o.source.childHasIcon[ci]   // a paper without an icon is never drawn and never lands\n"
         "                && (!o.sheetLanded[ci] || o.sheetLiftVel[ci] || o.sheetSpinVel[ci] || o.sheetShiftVel[ci]\n"
         "                    || o.sheetSpin[ci] || o.sheetShift[ci])) return false;   // a rocking paper has no speed on the tick it turns round\n")
CONTROLS = [
    ("quietFor() does not ask the papers", "navObjectMotion.h", SPEED, ""),
    ("quietFor() asks a paper for its speed, not for its place", "navObjectMotion.h", SPEED,
     "            if (!o.sheetLanded[ci] || o.sheetLiftVel[ci] || o.sheetSpinVel[ci] || o.sheetShiftVel[ci]) return false;\n"),
    ("quietFor() waits for a paper that has no icon", "navObjectMotion.h", "            if (o.source.childHasIcon[ci]   // a paper without", "            if (true   // a paper without"),
    ("quietFor() does not see a hop coming", "navObjectMotion.h", "        if (o.hopWait >= 0 && o.hopWait < ticks) return false;\n", ""),
    ("quietFor() does not ask the look", "navObjectMotion.h", "        if (!look.idle()) return false;\n", ""),
    ("quietFor() does not ask the carry", "navObjectMotion.h", "        if (!carry.idle()) return false;\n", ""),
    ("quietFor() does not ask how fast the object moves", "navObjectMotion.h",
     "        if (presenceVel || flapVel || travelVel || turnVel || nodVel || anticVel || reactVel || landVel) return false;\n        if (nod || antic || react || land) return false;\n", ""),
    ("the beat springs never come to rest", "navWobble.h", "    if (std::abs(p) < 4 && std::abs(v) < 3) { p = 0; v = 0; }\n", ""),
    ("a paper's rock is let go four times too early", "navObjectMotion.h", SPEED,
     "            if (o.source.childHasIcon[ci] && (!o.sheetLanded[ci] || o.sheetLiftVel[ci] || std::abs(o.sheetSpinVel[ci]) > 40 || o.sheetShiftVel[ci])) return false;\n"),
]


def run(work, name, control=None):
    folder = work / name
    folder.mkdir()
    arm9 = ARM9
    if control:
        what, where, old, new = control
        arm9 = folder
        for part in ("source", "include"):   # every header: each finds its neighbours by its own place
            for h in (ARM9 / part).rglob("*.h"):   # those in folders too (graphics/draw2d.h)
                to = folder / part / h.relative_to(ARM9 / part)
                to.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(h, to)
        text = (folder / "source" / where).read_text()
        if text.count(old) != 1:
            raise SystemExit(f"nav_quiet_pixels_test: FAIL ({what}: its line is in {where} {text.count(old)} times, wanted once)")
        (folder / "source" / where).write_text(text.replace(old, new))
    (folder / "t.cpp").write_text(PROGRAM)
    flags = ["-O2"] if control else ["-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    built = subprocess.run(["clang++", "-std=c++17", "-w", *flags, "-I", str(arm9 / "source"), "-I", str(arm9 / "include"), "-I", str(HERE),
                             "-o", str(folder / "t"), str(folder / "t.cpp")], capture_output=True, text=True)
    if built.returncode:
        raise SystemExit(f"nav_quiet_pixels_test: FAIL ({name} does not build)\n{built.stderr[:3000]}")
    ran = subprocess.run([str(folder / "t"), *(["control"] if control else [])], capture_output=True, text=True)
    return ran.returncode, ran.stdout + ran.stderr


def main():
    with tempfile.TemporaryDirectory(prefix="nav-quiet-pixels-") as work:
        work = pathlib.Path(work)
        code, said = run(work, "source")
        print(said, end="")
        missed = 0
        for n, control in enumerate(CONTROLS):
            got, out = run(work, f"control{n}", control)
            caught = got == 1 and "FAIL:" in out
            missed += not caught
            print(f"control: {control[0]} -> {'caught' if caught else 'NOT CAUGHT'}")
            if caught and "--why" in sys.argv:
                print("    " + next(l for l in out.splitlines() if "FAIL:" in l).strip())
        if code or missed:
            print("nav_quiet_pixels_test: FAIL")
            return 1
    print("nav_quiet_pixels_test: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
