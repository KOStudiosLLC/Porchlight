#!/usr/bin/env python3
"""Reorder or file operation: decided by the dwell, never guessed.

The v59e41 candidate turned every drop onto a game into "make a folder" in the
library view, so reordering was gone from the DSi theme. The lead's design
(2026-09-25, under the owner's delegation, iPhone-like) - navFolderOrder.h
CarryDwell:

  - a step leaves the carried entry in the GAP between two tiles; dropping
    there is a REORDER (decision 112);
  - held still in the gap for DwellFrames (0.5 s) with no key down, the tile it
    last stepped over comes under it and opens to receive it; dropping then is
    the FILE OPERATION: a game onto a game makes a folder (145), anything onto a
    folder goes into it (113);
  - moving again closes it and goes on from the gap; B only closes it ("Not
    now") and it stays closed until the next step; the dwell never starts while
    stepping quickly or while an arrow is held; the Back tile never opens.

The dwell is the REAL navFolderOrder.h (included, not modelled), driven pass by
pass the way fileBrowse.cpp's carry loop drives it, with the menu's own timings
written out here independently: a held arrow repeats after 18 frames and then
every 6 (navInput.h NavDpad), a step's glide is ~14 frames to rest (rig), and a
loop pass can take more than one VBlank. Which tile it opens is checked against
the row as it is on screen, written out independently (the listing without the
entry, the gap at the target). The into-landing's row is the REAL
navCarryMotion.h: it starts exactly where the hovered row is and ends at rest.

What the host cannot run - fileBrowse.cpp and graphics.cpp wiring the dwell
into the carry, the drop and the landing - gets tripwires.

Then the negative controls: the headers are rebuilt with one promise broken at
a time, and the wiring is copied with one line broken at a time; each broken
copy must FAIL the check that names that promise.

  python3 tools/host-tests/nav_carry_dwell_test.py

Writes only into a temporary directory. Exits non-zero on any failed check,
any negative control that passes, or any build problem.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
SRC = ARM9 / "source"
INC = ARM9 / "include"

PROGRAM = r"""
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <algorithm>
#include "navFolderOrder.h"
#include "navCarryMotion.h"
using NavFolderOrder::Carry;
using NavFolderOrder::CarryDwell;
static int failures = 0;
#define CHECK(id, cond, ...) do { if (!(cond)) { std::printf("  FAIL [" id "] " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

// The menu's timings, written out here (not taken from the headers).
constexpr int FirstRepeat = 18, RepeatEvery = 6;   // navInput.h NavDpad
constexpr int GlideFrames = 14;                    // a step's glide to rest (rig, v59e41)
constexpr int HalfSecond = 30;                     // the lead's "about 0.5 s"

enum Key { None = 0, Right, Left, KeyB, KeyY, KeyL, KeyR };
enum class Drop { PutBack, Reorder, MakeFolder, MoveInto, MoveHere };
static const char *name(Drop d) {
    switch (d) { case Drop::PutBack: return "put back"; case Drop::Reorder: return "reorder";
    case Drop::MakeFolder: return "make a folder"; case Drop::MoveInto: return "move into"; default: return "move here"; }
}

// A row of entries: 'B' the Back tile, 'G' a game, 'F' a folder.
struct Sim {
    std::string kinds;
    bool parentRow = false;   // lifted UP into the parent row
    Carry c;
    CarryDwell d;
    int passFrames = 1;       // VBlanks one loop pass takes
    int glide = 0, frame = 0, opens = 0, openedAt = -1;
    bool cancelled = false, anyReceives = false;
    Sim(const std::string &k, int origin, bool parent = false) : kinds(k), parentRow(parent) {
        c.begin(origin, (int)k.size(), k[0] == 'B');
    }
    // fileBrowse.cpp's receives(): never Back, any folder, a game only in its own row.
    bool receives(int i) const {
        if (anyReceives) return true;
        if (kinds[i] == 'B') return false;
        if (kinds[i] == 'F') return true;
        return !parentRow && kinds[c.origin] != 'F';
    }
    // One pass of the carry loop: `press` this pass, `held` a key down.
    void pass(Key press, bool held) {
        frame += passFrames;
        if (press != None && d.open >= 0) {   // any key closes an open tile first; B only closes
            d.close();
            glide = GlideFrames;
            if (press == KeyB) press = None;
        }
        if (press == Right || press == Left) {
            const int dir = press == Right ? 1 : -1;
            if (c.step(dir)) { d.stepped(dir); glide = GlideFrames; }
        } else if (press == KeyL || press == KeyR) {
            if (c.turn(press == KeyR ? 1 : -1)) { d.turned(); glide = GlideFrames; }
        } else if (press == KeyB) {
            cancelled = true;
        }
        const bool atRest = glide == 0;
        glide = std::max(0, glide - passFrames);
        if (d.tick(c, atRest, held || press != None, passFrames, [&](int i) { return receives(i); })) {
            ++opens;
            openedAt = frame;
            glide = GlideFrames;   // the half-step glide under the entry
        }
    }
    void idle(int frames) { for (int f = 0; f < frames; f += passFrames) pass(None, false); }
    void tap(Key k, int gap) { pass(k, true); idle(gap - passFrames); }
    // A held arrow: the press, its repeats after 18 and every 6, then let go.
    void hold(Key k, int frames) {
        for (int f = 0; f < frames; f += passFrames) {
            const bool fire = f == 0 || (f >= FirstRepeat && (f - FirstRepeat) % RepeatEvery < passFrames);
            pass(fire ? k : None, true);
        }
    }
    // fileBrowse.cpp's drop: into the open tile, or into the gap.
    Drop drop() const {
        const int into = d.open;
        if (parentRow || into >= 0) {
            if (into >= 0 && kinds[into] == 'F') return Drop::MoveInto;
            if (parentRow) return Drop::MoveHere;
            return Drop::MakeFolder;
        }
        return c.moved() ? Drop::Reorder : Drop::PutBack;
    }
};

// The tile last stepped over, from the row as it is on screen: the listing
// without the carried entry, with the gap at the target.
static int passedOnScreen(const std::string &kinds, int origin, int target, int lastDir) {
    std::vector<int> row;
    for (int i = 0; i < (int)kinds.size(); ++i) if (i != origin) row.push_back(i);
    if (!lastDir) return -1;
    const int k = lastDir > 0 ? target - 1 : target;   // before the gap, or after it
    if (k < 0 || k >= (int)row.size() || k / 40 != target / 40) return -1;
    return kinds[row[k]] == 'B' ? -1 : row[k];
}

static const std::string Row = "BGGFGFGGFG";

static void quickPass() {
    // Walking the row with taps up to 0.5 s apart opens nothing, and a drop at
    // the end is a reorder.
    for (int gap = 6; gap <= HalfSecond; ++gap) {
        for (int pf = 1; pf <= 2; ++pf) {
            Sim s(Row, 1);
            s.passFrames = pf;
            for (int i = 0; i < 6; ++i) s.tap(Right, gap);
            CHECK("quick pass", s.opens == 0, "taps %d frames apart (%d a pass): a tile opened %d time(s)", gap, pf, s.opens);
            CHECK("quick pass", s.drop() == Drop::Reorder, "taps %d frames apart: the drop was '%s', not a reorder", gap, name(s.drop()));
        }
    }
    // The fastest walk that opens anything pauses over 0.66 s on a tile.
    int first = 0;
    for (int gap = 6; gap <= 120 && !first; ++gap) {
        Sim s(Row, 1);
        for (int i = 0; i < 3; ++i) s.tap(Right, gap);
        if (s.opens) first = gap;
    }
    CHECK("quick pass", first >= GlideFrames + HalfSecond - 4, "a pause of %d frames between taps opened a tile", first);
}

static void heldArrow() {
    // A held arrow walks the row and leans on its end: nothing opens while it
    // is down, however long; let go, the tile it last passed opens.
    for (int pf = 1; pf <= 3; ++pf) {
        Sim s(Row, 1);
        s.passFrames = pf;
        s.hold(Right, 240);
        CHECK("held arrow", s.opens == 0, "a held Right (%d frame(s) a pass) opened a tile", pf);
        CHECK("held arrow", s.c.target == (int)Row.size() - 1, "a held Right ended at %d, not the row's end", s.c.target);
        s.idle(90);
        const int want = passedOnScreen(Row, 1, s.c.target, +1);
        CHECK("held arrow", s.d.open == want, "let go at the end: open %d, the tile last passed is %d", s.d.open, want);
    }
}

static void gapDrop() {
    // Dropped in the gap - at once or after any wait short of the dwell - it
    // is a reorder, never a new folder.
    for (int wait = 0; wait < GlideFrames + HalfSecond - 2; ++wait) {
        Sim s(Row, 1);
        s.pass(Right, true);
        s.idle(wait);
        CHECK("gap drop", s.drop() == Drop::Reorder, "dropped %d frames after a step: '%s'", wait, name(s.drop()));
    }
    // A carried folder next to a game: nothing ever opens; it stays a reorder.
    {
        Sim s("BGFGG", 2);
        s.tap(Right, 8);
        s.idle(600);
        CHECK("gap drop", s.opens == 0 && s.drop() == Drop::Reorder, "a folder held beside a game: '%s', %d open(s)", name(s.drop()), s.opens);
    }
    // Lifted and held still, never stepped: nothing opens, it goes back.
    {
        Sim s(Row, 4);
        s.idle(600);
        CHECK("gap drop", s.opens == 0 && s.drop() == Drop::PutBack, "held still where it was lifted: '%s'", name(s.drop()));
    }
}

static void dwellOpens() {
    // Every origin, every walk of up to three steps: held still after it, the
    // tile it last stepped over opens (if it can take the entry) and the drop
    // is that tile's operation; otherwise nothing opens and it is a reorder.
    const Key keys[2] = {Right, Left};
    int walks = 0;
    for (int origin = 1; origin < (int)Row.size(); ++origin)
        for (int n = 1; n <= 3; ++n)
            for (int bits = 0; bits < (1 << n); ++bits) {
                Sim s(Row, origin);
                int lastDir = 0, lastStep = -1;
                bool endsOnStep = false;
                for (int i = 0; i < n; ++i) {
                    const Key k = keys[(bits >> i) & 1];
                    const int before = s.c.target;
                    s.pass(k, true);
                    endsOnStep = s.c.target != before;
                    if (endsOnStep) { lastDir = k == Right ? 1 : -1; lastStep = s.frame; }
                    s.idle(7);
                }
                s.idle(120);
                ++walks;
                const int want = passedOnScreen(Row, origin, s.c.target, lastDir);
                const bool takes = want >= 0 && s.receives(want);
                CHECK("dwell opens", s.d.open == (takes ? want : -1), "origin %d, walk %d/%d: open %d, want %d", origin, n, bits, s.d.open, takes ? want : -1);
                if (takes) {
                    const Drop op = Row[want] == 'F' ? Drop::MoveInto : Drop::MakeFolder;
                    CHECK("dwell opens", s.drop() == op, "origin %d onto %d: '%s', want '%s'", origin, want, name(s.drop()), name(op));
                    // 0.5 s at rest, after the step's own glide (a walk that ends on a
                    // bump at the row's end counts from the bump instead).
                    const int after = s.openedAt - lastStep;
                    if (endsOnStep)
                        CHECK("dwell timing", after >= GlideFrames + HalfSecond - 2 && after <= GlideFrames + HalfSecond + 2,
                              "opened %d frames after the last press (want %d +- 2)", after, GlideFrames + HalfSecond);
                } else {
                    CHECK("dwell opens", s.drop() == (s.c.moved() ? Drop::Reorder : Drop::PutBack), "origin %d, walk %d/%d: '%s' with nothing open", origin, n, bits, name(s.drop()));
                }
            }
    CHECK("dwell opens", walks == 9 * 14, "%d walks", walks);
}

static void backTile() {
    // Not even a state that says it stepped right onto slot 1 opens the Back tile
    // (the tile the header opens, with nothing else refusing it).
    Sim s(Row, 3);
    s.anyReceives = true;
    s.c.target = 1;
    s.d.stepped(+1);
    CHECK("back tile", s.d.passed(s.c) == -1, "the Back tile was the tile to open (%d)", s.d.passed(s.c));
    s.idle(120);
    CHECK("back tile", s.d.open == -1, "the Back tile opened");
    // Walking left to the first slot and waiting opens the tile passed, never Back.
    Sim w(Row, 3);
    w.tap(Left, 8); w.tap(Left, 8); w.tap(Left, 8);
    w.idle(120);
    CHECK("back tile", w.c.target == 1 && w.d.open != 0, "at the first slot: target %d, open %d", w.c.target, w.d.open);
}

static void pages() {
    // Two pages. A page turn has stepped over nothing: nothing opens until a step.
    std::string big = "B";
    for (int i = 1; i < 45; ++i) big += (i % 5 == 0) ? 'F' : 'G';
    Sim s(big, 6);
    s.tap(Left, 8);   // stepped over a tile, then turned before it could open
    s.tap(KeyR, 8);
    s.idle(240);
    CHECK("pages", s.c.page() == 1 && s.opens == 0, "after a page turn: page %d, %d open(s) (open %d)", s.c.page(), s.opens, s.d.open);
    s.tap(Right, 8);
    s.idle(120);
    const int want = passedOnScreen(big, 6, s.c.target, +1);
    CHECK("pages", want >= 40 && s.d.open == want, "a step on page 2: open %d, want %d", s.d.open, want);
    // A tile on another page never opens.
    Sim p(big, 5);
    p.anyReceives = true;
    p.c.target = 40;
    p.d.stepped(+1);
    CHECK("pages", p.d.passed(p.c) == -1, "the tile before page 2's first slot (page 1) was the tile to open (%d)", p.d.passed(p.c));
}

static Sim opened(const std::string &row, int origin, Key k) {
    Sim s(row, origin);
    s.tap(k, 8);
    s.idle(120);
    return s;
}

static void bCloses() {
    Sim s = opened(Row, 1, Right);   // origin 1 steps right past entry 2 (a game)
    CHECK("b closes", s.d.open == 2, "setup: open %d", s.d.open);
    s.pass(KeyB, true);
    CHECK("b closes", s.d.open == -1 && !s.cancelled && s.c.active(), "B: open %d, cancelled %d", s.d.open, s.cancelled);
    CHECK("b closes", s.d.hoverShift() == 0, "B: the row still hovers %d px", s.d.hoverShift());
    s.idle(600);
    CHECK("b closes", s.d.open == -1 && s.opens == 1, "10 s after B: open %d, opened %d time(s)", s.d.open, s.opens);
    CHECK("b closes", s.drop() == Drop::Reorder, "dropped after B: '%s'", name(s.drop()));
    s.pass(KeyB, true);
    CHECK("b closes", s.cancelled, "a second B did not put it back");
    // After B, the next step and a pause open the next tile.
    Sim t = opened(Row, 1, Right);
    t.pass(KeyB, true);
    t.tap(Right, 8);
    t.idle(120);
    CHECK("b closes", t.d.open == 3, "a step after B: open %d, want 3", t.d.open);
}

static void movingOn() {
    Sim s = opened(Row, 1, Right);
    const int before = s.c.target;
    s.tap(Right, 8);
    CHECK("moving on", s.d.open == -1 && s.c.target == before + 1, "Right on an open tile: open %d, target %d", s.d.open, s.c.target);
    CHECK("moving on", s.drop() == Drop::Reorder, "dropped just after moving on: '%s'", name(s.drop()));
    // Y, L and R close it too (Y then goes on to its prompt, L/R turn the page).
    for (Key k : {KeyY, KeyL, KeyR}) {
        Sim t = opened(Row, 1, Right);
        t.pass(k, true);
        CHECK("moving on", t.d.open == -1, "key %d left the tile open", (int)k);
    }
    // At a row end, a bump closes it and nothing opens again until a step.
    Sim e(Row, 7);
    e.tap(Right, 8); e.tap(Right, 8);
    e.idle(120);
    CHECK("moving on", e.d.open == 9 && !e.c.canStep(+1), "setup at the end: open %d, target %d", e.d.open, e.c.target);
    e.tap(Right, 8);
    e.idle(240);
    CHECK("moving on", e.d.open == -1, "a bump at the row end: open %d again", e.d.open);
}

static void receiving() {
    // A game onto a game: make a folder. Anything onto a folder: into it. A
    // folder onto a game: nothing. Lifted into the parent row: folders only.
    struct Case { const char *row; int origin; Key k; bool parent; Drop want; };
    const Case cases[] = {
        {"BGG", 1, Right, false, Drop::MakeFolder},
        {"BGF", 1, Right, false, Drop::MoveInto},
        {"BFG", 1, Right, false, Drop::Reorder},     // a folder over a game
        {"BFF", 1, Right, false, Drop::MoveInto},
        {"BGFG", 1, Right, false, Drop::MoveInto},
        {"BFGG", 2, Left, false, Drop::MoveInto},
        {"BGFG", 2, Right, false, Drop::Reorder},   // a folder over a game
        {"BGG", 1, Right, true, Drop::MoveHere},     // parent row, over a game
        {"BGF", 1, Right, true, Drop::MoveInto},     // parent row, over a folder
    };
    for (const Case &k : cases) {
        Sim s(k.row, k.origin, k.parent);
        s.tap(k.k, 8);
        s.idle(120);
        CHECK("receives", s.drop() == k.want, "%s from %d%s: '%s', want '%s'", k.row, k.origin, k.parent ? " (parent row)" : "", name(s.drop()), name(k.want));
    }
}

static void hoverSide() {
    Sim r = opened(Row, 1, Right), l = opened(Row, 6, Left);
    CHECK("hover side", r.d.hoverShift() == NavCarryMotion::HoverShift, "stepped right: the row glides %d, want +%d", r.d.hoverShift(), NavCarryMotion::HoverShift);
    CHECK("hover side", l.d.hoverShift() == -NavCarryMotion::HoverShift, "stepped left: the row glides %d, want -%d", l.d.hoverShift(), NavCarryMotion::HoverShift);
}

static void vblanks() {
    // Frames, not passes: a loop that takes two or three VBlanks a pass opens
    // the tile just as soon.
    for (int pf = 1; pf <= 3; ++pf) {
        Sim s(Row, 1);
        s.passFrames = pf;
        s.pass(Right, true);
        const int pressed = s.frame;
        s.idle(200);
        const int after = s.openedAt - pressed;
        CHECK("vblanks", after >= GlideFrames + HalfSecond - 3 && after <= GlideFrames + HalfSecond + 3,
              "%d VBlank(s) a pass: opened %d frames after the press (want %d +- 3)", pf, after, GlideFrames + HalfSecond);
    }
}

// The row as graphics.cpp draws it at rest (slot d at 96 + 58d, spread away
// from the selection) and hovered (the receiving tile at 96, the rest a carry
// pitch apart), written out here.
static int restDrawn(int d, int spread) { return 96 + 58 * d + (d < 0 ? -spread : d > 0 ? spread : 0); }
static int hoverDrawn(int d) { return 96 + 76 * d; }

static void intoLanding() {
    for (int spread : {7, 0})
        for (int height : {82, 64}) {
            const int last = NavCarryMotion::stillFrom(height) + 4;
            int prev[9] = {};
            for (int age = 0; age <= last; ++age) {
                const NavCarryMotion::Pose p = NavCarryMotion::landing(age, height);
                for (int d = -4; d <= 4; ++d) {
                    if (!d) continue;
                    const int x = restDrawn(d, spread) + NavCarryMotion::rowOffsetInto(d, p, spread);
                    if (age == 0) CHECK("into landing", x == hoverDrawn(d), "h%d s%d: tile %d starts at %d, the hovered row has it at %d", height, spread, d, x, hoverDrawn(d));
                    else CHECK("into landing", std::abs(x - prev[d + 4]) <= 16, "h%d s%d: tile %d jumps %d px at tick %d", height, spread, d, x - prev[d + 4], age);
                    if (age == last) CHECK("into landing", x == restDrawn(d, spread), "h%d s%d: tile %d ends at %d, rest is %d", height, spread, d, x, restDrawn(d, spread));
                    prev[d + 4] = x;
                }
            }
        }
}

static void targetOpens() {
    // The tile opens on the family's spring (NavObject::wobble): one overshoot
    // - the pocket's sheet (15 px open) peaks at most 5 px over - then no more
    // than a pixel's ripple, settled within half a second; and it shuts shut,
    // never past closed.
    NavCarryMotion::TargetOpen t;
    int peak = 0, ticks = 0, ripple = 0;
    bool back = false;   // come back down to open after the overshoot
    for (; ticks < 60; ++ticks) {
        NavCarryMotion::targetTick(t, true);
        const int px = NavCarryMotion::openPx(t, 15);
        peak = std::max(peak, t.x);
        if (peak > NavCarryMotion::OpenFull && t.x <= NavCarryMotion::OpenFull) back = true;
        if (back) ripple = std::max(ripple, std::abs(px - 15));
        if (t.x == NavCarryMotion::OpenFull && t.v == 0) break;
    }
    CHECK("target opens", ticks < 30, "still opening after %d ticks", ticks);
    CHECK("target opens", NavCarryMotion::openPx({peak, 0}, 15) <= 20, "the sheet overshoots to %d px of 15", NavCarryMotion::openPx({peak, 0}, 15));
    CHECK("target opens", ripple <= 1, "after its overshoot the sheet still moves %d px", ripple);
    int low = 0;
    for (ticks = 0; ticks < 60; ++ticks) {
        NavCarryMotion::targetTick(t, false);
        low = std::min(low, t.x);
        if (t.x == 0 && t.v == 0) break;
    }
    CHECK("target opens", ticks < 40 && low == 0, "shutting: %d ticks, lowest %d", ticks, low);
}

int main() {
    std::printf("the dwell (DwellFrames %d)\n", CarryDwell::DwellFrames);
    CHECK("dwell value", CarryDwell::DwellFrames == HalfSecond, "DwellFrames is %d, not 0.5 s", CarryDwell::DwellFrames);
    quickPass(); heldArrow(); gapDrop(); dwellOpens(); backTile(); pages();
    bCloses(); movingOn(); receiving(); hoverSide(); vblanks();
    std::printf("the landing into a tile\n");
    intoLanding(); targetOpens();
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("model: all checks hold\n");
    return 0;
}
"""


def build_and_run(header_dir, label):
    """Compile PROGRAM against the headers in header_dir (first) and the tree."""
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O1", "-Wall", "-Wno-unused-function", "-I", str(header_dir),
                             "-I", str(INC), "-I", str(SRC), "-o", str(exe), str(cpp)], capture_output=True, text=True)
        if cc.returncode:
            print((cc.stdout + cc.stderr)[:3000]); sys.exit(f"FAIL: {label}: test program did not compile")
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
        return r.returncode, r.stdout + r.stderr


# ------------------------------------------------------------ tripwires
FB = "romsel_dsimenutheme/arm9/source/fileBrowse.cpp"
GR = "romsel_dsimenutheme/arm9/source/graphics/graphics.cpp"
FO = "romsel_dsimenutheme/arm9/include/navFolderOrder.h"
CM = "romsel_dsimenutheme/arm9/source/navCarryMotion.h"


def read(rel):
    return (ROOT / rel).read_text()


def between(text, start, end):
    a = text.find(start)
    if a < 0: return ""
    b = text.find(end, a + len(start))
    return text[a:b if b > 0 else len(text)]


def tripwires(files):
    """Return the list of (id, message) that fail."""
    fb, gr = files[FB], files[GR]
    bad = []
    run = between(fb, "auto carryRun = [&]", "\n\t\t\t};")
    loop = between(run, "while (end == CarryEnd::None) {", "\n\t\t\t\t}\n")
    # The drop: into the open tile, else the gap.
    decide = run.find("const int into = end == CarryEnd::Dropped ? dwell.open : -1;")
    fileop = run.find("if (end == CarryEnd::Dropped && navLibraryEnabled() && (fileOpsParentRow || into >= 0)) {")
    reorder = run.find("} else if (end == CarryEnd::Dropped && carry.moved()) {")
    if not (0 <= decide < fileop < reorder):
        bad.append(("drop decides", "fileBrowse.cpp: the drop is a file operation only onto the open tile (into = dwell.open) or in the parent row; the gap drop reorders"))
    ops = between(run, "if (end == CarryEnd::Dropped && navLibraryEnabled() && (fileOpsParentRow || into >= 0)) {", "} else if (end == CarryEnd::Dropped && carry.moved()) {")
    if ("const auto &target = listing[into >= 0 ? into : carry.target];" not in ops
            or "if (into >= 0 && target.isDirectory && target.name != \"..\") {" not in ops
            or "} else if (fileOpsParentRow) {" not in ops):
        bad.append(("drop decides", "fileBrowse.cpp: the operation's target is the open tile; a game makes a folder only onto it"))
    # The loop: any key closes the open tile (the mask has L and R in it); B only closes it; DOWN puts the entry into it, but does as B in the row above.
    if not re.search(r"const unsigned leave = KEY_B \| \(fileOpsParentRow \? KEY_DOWN : 0\);\s*if \(dwell\.open >= 0 && \(pressed & \(leave \| KEY_Y \| \(NavDpad::Mask & ~KEY_DOWN\)\)\)\) \{\s*closeTarget\(\);\s*pressed &= ~leave; held &= ~leave;", loop):
        bad.append(("b closes", "fileBrowse.cpp: a key on an open tile closes it, and B does no more (the entry stays carried)"))
    # The dwell's tick: at rest, no key down or waiting, counted in VBlanks.
    if ("const bool keyDown = ((padHeld | pressed) & carryKeys) || navInputPending();" not in loop
            or "const int frames = int(vblankCount - dwellVb);" not in loop
            or "dwell.tick(carry, titleboxXpos[dev] == titleboxXdest[dev], keyDown, frames, receives)" not in loop):
        bad.append(("dwell tick", "fileBrowse.cpp: the dwell counts VBlanks at rest with no key down or queued"))
    if ("constexpr unsigned carryKeys = KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | NavDpad::Mask;" not in loop
            or "const u32 padHeld = keysHeld();" not in loop):
        bad.append(("dwell tick", "fileBrowse.cpp: every carry key holds the dwell back"))
    # A step goes on from the gap; a page turn or a lift to the parent row has stepped over nothing.
    step = between(run, "auto step = [&](int dir) {", "\n\t\t\t\t};")
    if not (0 <= step.find("closeTarget();") < step.find("moveCursor(dir > 0") < step.find("if (CURPOS != from) dwell.stepped(dir);")):
        bad.append(("steps", "fileBrowse.cpp: a step closes the open tile, then steps, then counts from the tile it passed"))
    if "if (carry.turn(m.dir)) { closeTarget(); dwell.turned();" not in run:
        bad.append(("steps", "fileBrowse.cpp: a page turn closes the tile and forgets the tile passed"))
    if not re.search(r"fileOpsLiftParent\(\);\s*dwell\.turned\(\);", loop):
        bad.append(("steps", "fileBrowse.cpp: lifted to the parent row, nothing has been stepped over"))
    # What can receive.
    rec = between(run, "auto receives = [&](int index) {", "};")
    if ('if (e.name == ".." || NavGames::letterByPath(e.fullPath) >= 0) return false;' not in rec or "if (e.isDirectory) return true;" not in rec
            or "return navEntryHere(e) && !fileOpsParentRow && !listing[carry.origin].isDirectory && fileOpsFromLetter < 0;" not in rec):
        bad.append(("receives", "fileBrowse.cpp: never Back or a letter, any folder, a game only for a game in its own row of the card"))
    # The footer says which drop A makes, and what B does.
    foot = between(run, "auto carryFooter = [&] {", "};")
    if not all(w in foot for w in ('"Put in folder"', '"Make a folder"', '"Move out of folder"', '"Put here"', '"Put back"', 'dwell.open >= 0 || fileOpsParentRow ? "Back" : "Cancel"')):
        bad.append(("footer", "fileBrowse.cpp: the carry's footer names the drop A makes and what B does"))
    if "carryFooter();   // the bar says which drop A makes" not in run:
        bad.append(("footer", "fileBrowse.cpp: the footer is up from the start of the carry"))
    # The open tile's glide and the landing into it.
    if "titleboxXdest[dev] = CURPOS * titleboxXspacing - dwell.hoverShift();" not in run:
        bad.append(("hover", "fileBrowse.cpp: the open tile glides under the entry"))
    if "lower(placed ? NavObject::CarryEvent::Place : NavObject::CarryEvent::PutBack, NavFx::Beat::Land, false, placed ? into : -1);" not in run:
        bad.append(("into landing", "fileBrowse.cpp: a placed drop onto the open tile lands into it"))
    loopStart = gr.find("for (int pos = std::max(visibleCentre - maxIconNumber, 0);")
    before = gr.find("if (movingApp != -1 && carryLanding && carryInto) { drawArrow(); drawRaised(); }")
    after = gr.find("if (movingApp != -1 && !(carryLanding && carryInto)) { drawArrow(); drawRaised(); }")
    if not (0 <= before < loopStart < after):
        bad.append(("into landing", "graphics.cpp: landing into a tile, the entry and its arrow are drawn before the row (they sink behind it); otherwise after"))
    if "navCarryTarget(-2);" not in between(fb, "static int navRowInPlace(", "\n}\n"):
        bad.append(("into landing", "fileBrowse.cpp: the published result lets the open tile go"))
    # The top screen while a drop into a tile is made (carry polish, 2026-09-25):
    # from the landing's start it shows the result - the folder it goes into, or
    # the one being made with its two games' cards - never the carried case, and
    # hands back to Browse at the publish, where the folder's contents are read again.
    low = between(run, "auto lower = [&]", "\n\t\t\t\t};")
    beat = low.find("navCarryTopBeat(beat, movingAppYpos);")
    if not (0 <= beat < low.find("if (into >= 0) { gameCaseLeave(); carryResultService(); }")
            < low.find("if (into >= 0) while (!navCarryLandStill()) { bgOperations(true); carryResultService(); }")):
        bad.append(("top result", "fileBrowse.cpp: landing into a tile, the case lets go and the result is offered every pass of the landing"))
    call = ops.find("lower(placed ? NavObject::CarryEvent::Place")
    if not (0 <= ops.find("carryResult.on = true;") < call and 0 <= ops.find("carryResult.made = !target.isDirectory;") < call
            and 0 <= ops.find("carryResult.name = select;") < call):
        bad.append(("top result", "fileBrowse.cpp: the result (made or gone into, its name) is known before the landing"))
    busy = between(fb, "const bool fileOpsBusy = navBrowseWorks();", "if (!fileOpsBusy) {")
    if "carryResultService();" not in busy:
        bad.append(("top result", "fileBrowse.cpp: while the operation runs, the result keeps the top screen"))
    pub = between(fb, "static void navFileOpsRowsAnnounce() {", "\n}\n")
    if "navFileOpsRowsAnnounce();" not in between(fb, "static void navFileOpsPublish(", "const std::string cwd") or "carryResult.on = false;" not in pub or "NavFolderContentsCoordinator::announce(false," not in pub:
        bad.append(("top result", "fileBrowse.cpp: the publish hands the top screen back and the folder's contents are read again"))
    service = between(fb, "static void carryResultService() {", "\n}\n")
    if "for (const int from : {carryResult.slot, 40})" not in service or "navObjectAttachChildren(" not in service:
        bad.append(("top result", "fileBrowse.cpp: a folder being made shows its two games, the target first (the order the card lists them)"))
    if "if (carryResult.on) { navFileOpsProgress = STR_FO_WORKING;" not in run:
        bad.append(("top result", "fileBrowse.cpp: the panel says the change is being made, not the title of the tile it went into"))
    # The row lifted UP into: the carried entry reads its picture from where it is.
    if ("carried.fullPath = NavFileOps::join(fileOpsOriginFolder, fileOpsCarried.name);" not in run
            or "listing.insert(listing.begin() + (back ? 1 : 0), carried);" not in run):
        bad.append(("parent row", "fileBrowse.cpp: the entry carried up keeps its own path, so its tile is never empty"))
    if "if (!dirContents[idx].fullPath.empty()) {" not in between(fb, "static void navFolderTileFill(", "\n}\n"):
        bad.append(("parent row", "fileBrowse.cpp: a folder listed away from where it is reads its picture from its own path"))
    return bad


# (description, the check ids the break must fail, header, old, new)
HEADER_MUTANTS = [
    ("the dwell counts while a key is down", {"held arrow"}, FO,
     "if (!atRest || keyDown) { still = 0; return false; }", "if (!atRest) { still = 0; return false; }"),
    ("the dwell counts while the row still glides", {"quick pass", "gap drop", "dwell timing"}, FO,
     "if (!atRest || keyDown) { still = 0; return false; }", "if (keyDown) { still = 0; return false; }"),
    ("the dwell is a quarter of a second", {"quick pass", "dwell value", "gap drop"}, FO,
     "static constexpr int DwellFrames = 30;", "static constexpr int DwellFrames = 15;"),
    ("the dwell counts loop passes, not VBlanks", {"vblanks"}, FO,
     "if (frames > 0) still = still + frames < DwellFrames ? still + frames : DwellFrames;",
     "if (frames > 0) still = still + 1 < DwellFrames ? still + 1 : DwellFrames;"),
    ("the Back tile can open", {"back tile"}, FO,
     "if (c.back && index == 0) return -1;   // the Back tile never opens", ""),
    ("a tile on another page can open", {"pages"}, FO,
     "if (row < 0 || row > c.count - 2 || row / PageSize != c.page()) return -1;", "if (row < 0 || row > c.count - 2) return -1;"),
    ("the tile on the wrong side of the gap opens", {"dwell opens"}, FO,
     "const int row = lastDir > 0 ? c.target - 1 : c.target;", "const int row = lastDir > 0 ? c.target : c.target - 1;"),
    ("B closes the tile but it opens again under a still hand", {"b closes"}, FO,
     "\t\topen = -1;\n\t\tlastDir = 0;\n\t\treturn true;", "\t\topen = -1;\n\t\treturn true;"),
    ("a page turn remembers the tile passed", {"pages"}, FO,
     "void turned() { lastDir = 0; still = 0; open = -1; }", "void turned() { still = 0; open = -1; }"),
    ("the row glides the wrong way under the entry", {"hover side"}, FO,
     "int hoverShift() const { return open < 0 ? 0 : (lastDir > 0 ? 38 : -38); }", "int hoverShift() const { return open < 0 ? 0 : (lastDir > 0 ? -38 : 38); }"),
    ("the landing into a tile starts from the resting row", {"into landing"}, CM,
     "const int travel = (SelectedX + d * CarryPitch - restX(d, spread)) * p.close;", "const int travel = closeTravel(d, spread) * p.close;"),
    ("the open tile folds past shut", {"target opens"}, CM,
     "if (t.x < 0 && !open) { t.x = 0; t.v = 0; }", ""),
]

# (description, the tripwire id it must trip, file, old, new)
SOURCE_MUTANTS = [
    ("every drop onto a tile is a file operation (the candidate)", "drop decides", FB,
     "const int into = end == CarryEnd::Dropped ? dwell.open : -1;", "const int into = end == CarryEnd::Dropped ? carry.target : -1;"),
    ("a gap drop in its own row runs the file operation", "drop decides", FB,
     "if (end == CarryEnd::Dropped && navLibraryEnabled() && (fileOpsParentRow || into >= 0)) {",
     "if (end == CarryEnd::Dropped && navLibraryEnabled()) {"),
    ("the operation takes the gap's neighbour, not the open tile", "drop decides", FB,
     "const auto &target = listing[into >= 0 ? into : carry.target];", "const auto &target = listing[carry.target];"),
    ("B on an open tile puts the entry back", "b closes", FB,
     "pressed &= ~leave; held &= ~leave;", ""),
    ("the dwell counts with a key queued", "dwell tick", FB,
     "const bool keyDown = ((padHeld | pressed) & carryKeys) || navInputPending();",
     "const bool keyDown = ((padHeld | pressed) & carryKeys);"),
    ("the dwell counts loop passes", "dwell tick", FB,
     "dwell.tick(carry, titleboxXpos[dev] == titleboxXdest[dev], keyDown, frames, receives)",
     "dwell.tick(carry, titleboxXpos[dev] == titleboxXdest[dev], keyDown, 1, receives)"),
    ("a step leaves the tile open", "steps", FB,
     "closeTarget();   // a step goes on from the gap", ""),
    ("a page turn remembers the tile passed", "steps", FB,
     "if (carry.turn(m.dir)) { closeTarget(); dwell.turned();", "if (carry.turn(m.dir)) { closeTarget();"),
    ("the Back tile can receive", "receives", FB,
     'if (e.name == ".." || NavGames::letterByPath(e.fullPath) >= 0) return false;', "if (NavGames::letterByPath(e.fullPath) >= 0) return false;"),
    ("a letter can receive", "receives", FB,
     'if (e.name == ".." || NavGames::letterByPath(e.fullPath) >= 0) return false;', 'if (e.name == "..") return false;'),
    ("a game from elsewhere in the row can receive: its namesake here would be moved", "receives", FB,
     "return navEntryHere(e) && !fileOpsParentRow", "return !fileOpsParentRow"),
    ("the footer never says a folder will be made", "footer", FB,
     '"Make a folder"', '"Put here"'),
    ("over an open tile the footer says B ends the carry", "footer", FB,
     'dwell.open >= 0 || fileOpsParentRow ? "Back" : "Cancel"', 'fileOpsParentRow ? "Back" : "Cancel"'),
    ("the open tile stays where it was", "hover", FB,
     "titleboxXdest[dev] = CURPOS * titleboxXspacing - dwell.hoverShift();", "titleboxXdest[dev] = CURPOS * titleboxXspacing;"),
    ("the landing into a tile is drawn over it", "into landing", GR,
     "if (movingApp != -1 && carryLanding && carryInto) { drawArrow(); drawRaised(); }", ""),
    ("the publish keeps the tile open", "into landing", FB,
     "navCarryTarget(-2);   // the tile the carry went into is the result's now", ""),
    ("the carried case stays on the top screen (the candidate)", "top result", FB,
     "if (into >= 0) { gameCaseLeave(); carryResultService(); }", ""),
    ("the result is offered once, and the leaving case releases it", "top result", FB,
     "if (into >= 0) while (!navCarryLandStill()) { bgOperations(true); carryResultService(); }", ""),
    ("the result is not known before the landing", "top result", FB,
     "carryResult.on = true;", "carryResult.on = false;"),
    ("the result lets go while the operation runs", "top result", FB,
     "carryResultService();   // the top screen shows a carry's result meanwhile", ""),
    ("the publish keeps the folder's old contents", "top result", FB,
     "carryResult.on = false;\n\tNavFolderContentsCoordinator::announce(false, 0, 0, 0, nullptr, nullptr, false, true, navActiveExtensionList);",
     "carryResult.on = false;"),
    ("the made folder's cards in the wrong order", "top result", FB,
     "for (const int from : {carryResult.slot, 40})", "for (const int from : {40, carryResult.slot})"),
    ("the panel says the title of the tile it went into", "top result", FB,
     "if (carryResult.on) { navFileOpsProgress = STR_FO_WORKING;", "if (false) { navFileOpsProgress = STR_FO_WORKING;"),
    ("the entry carried up is read from its parent folder (an empty tile)", "parent row", FB,
     "carried.fullPath = NavFileOps::join(fileOpsOriginFolder, fileOpsCarried.name);", ""),
    ("a folder carried up looks for its picture in the parent folder", "parent row", FB,
     "if (!dirContents[idx].fullPath.empty()) {", "if (false) {"),
]


def main():
    failures = 0
    rc, out = build_and_run(SRC, "model")
    print(out, end="")
    if rc:
        failures += 1
    files = {k: read(k) for k in (FB, GR, FO, CM)}
    bad = tripwires(files)
    for tag, msg in bad:
        print(f"  FAIL [{tag}] {msg}")
    print(f"wiring: {'all tripwires hold' if not bad else str(len(bad)) + ' tripwire(s) fail'}")
    failures += len(bad)

    caught = 0
    for desc, ids, rel, old, new in HEADER_MUTANTS:
        text = files[rel]
        if text.count(old) != 1:
            print(f"  CONTROL BROKEN: '{desc}': pattern found {text.count(old)} times in {rel}"); failures += 1; continue
        with tempfile.TemporaryDirectory() as td:
            # Both headers from the copy, the broken one broken.
            for r in (FO, CM):
                t = files[r].replace(old, new) if r == rel else files[r]
                (pathlib.Path(td) / pathlib.Path(r).name).write_text(t)
            rc, out = build_and_run(td, desc)
        hit = set(re.findall(r"FAIL \[([a-z ]+)\]", out))
        if rc and ids & hit:
            caught += 1
            print(f"  control caught: {desc} -> {', '.join(sorted(ids & hit))}")
        else:
            failures += 1
            print(f"  CONTROL PASSED (should fail {sorted(ids)}): {desc}\n{out}")
    for desc, tag, rel, old, new in SOURCE_MUTANTS:
        text = files[rel]
        if text.count(old) != 1:
            print(f"  CONTROL BROKEN: '{desc}': pattern found {text.count(old)} times in {rel}"); failures += 1; continue
        mutated = dict(files); mutated[rel] = text.replace(old, new)
        tags = {t for t, _ in tripwires(mutated)}
        if tag in tags:
            caught += 1
            print(f"  control caught: {desc} -> {tag}")
        else:
            failures += 1
            print(f"  CONTROL PASSED (should fail {tag}): {desc}")
    total = len(HEADER_MUTANTS) + len(SOURCE_MUTANTS)
    print(f"negative controls: {caught}/{total} caught")
    if failures:
        print(f"FAIL: {failures} problem(s)")
        return 1
    print("PASS nav_carry_dwell_test: reorder vs file operation by the dwell (quick passes, held arrows, gap drops, B, "
          "the Back tile, pages, VBlanks), the landing into a tile, wiring tripwires, %d negative controls caught" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())
