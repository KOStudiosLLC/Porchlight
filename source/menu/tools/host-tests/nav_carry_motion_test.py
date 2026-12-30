#!/usr/bin/env python3
"""The carry: lift, step and touch-down read as one motion, answered on time.

The FX-vocabulary lane captured real carries in the emulator rig (2026-09-22)
and found five things in the product itself (fx-vocabulary/VOCABULARY.md,
section 8); lane/carry-polish fixed them. The owner then carried on v59e35 and
said it "feels flat": things teleport. lane/carry-motion-1 measured why in the
rig (ds/cloud-lead-20260923/carry-motion/): the lift moved every neighbour
27 px in one frame and the tile 27 px in its first; each step slid the row
26 px in its first frame; the fall stopped dead from 19 px a frame; and the DSi
carry background's socket (an empty box with a dot) stood empty above the row
for the first frames of the lift and under the falling tile at the drop. This
holds the fixes to numbers.

The motion is the REAL navCarryMotion.h (included, not modelled), driven tick
by tick for both lift heights (82 px on the DSi theme, 64 on the 3DS one) and
both row spreads (7 px on DSi, 0 on 3DS):

  seamless    the lift's tick 0 draws the resting row with the tile seated,
              its last tick the carry's layout with the tile up; the landing's
              tick 0 draws the carry's layout: each hand-over of the row's
              spacing is invisible
  no jump     no tile moves more than 16 px in a frame (the neighbours on
              screen 6; a single step's row 16), and no tile's per-frame move
              changes by more than 6 px from one frame to the next (a burst of
              keys may run the row faster, never with a jolt): every motion starts from rest, speeds up, slows
              down (the old lift, step and fall changed speed by 19-27 px in
              one frame)
  answers     the first frame of the lift, the landing and a step already moves
  one way     every tile travels monotonically; the lifted tile rises and never
              goes past the top; after landing it sinks at most 2 px into its
              seat, comes back up once and never above it; a step never
              overshoots its slot, however fast the keys come
  contact     the row has closed on the tick the tile lands, and the tile is
              pressed into its seat
  settles     lift up within 20 frames, landing at rest within 24, a step's
              76 px within 18; stillFrom() and liftStillFrom() neither early
              nor late
  lean        the raised tile leans at most 3 px into a step, and is upright
              when the row is still
  family      the seat's dip is the family's spring (NavObject::wobble), and
              navObjectMotion.h no longer keeps its own copy of wobble()

What the host cannot run - fileBrowse.cpp and graphics.cpp wiring it into the
menu - gets tripwires: the lines that must be there, in the order they must be
in, checked in the source:

  #1 lift     the raised copy's snapshot and its borrowed icon are in place
              BEFORE movingApp says there is a raised tile; the VBlank handler
              draws the borrowed icon until the tile's own is uploaded
  #2 landing  the lower is the landing (no ease-out loop), and the row takes
              its resting spacing in the same critical section that starts it
  #3 stream   the carry's loop streams the page's unread slots
  #4 order    nothing is written to the text layers until the landing is still
              and one more frame has passed (the 3D picture is a frame behind)
  #5 on time  the carry's wait wakes on a d-pad press; a carry step sets the
              slide's target before anything that can take time; its sound goes
              with the picture (two VBlanks later), not before it
  #6 rise     the lift starts in the step that publishes the raised tile, with
              the row at its resting spacing; the carry's spacing is handed
              over only once the lift is still (no ease-out loop)
  #7 socket   on the DSi theme the carry background (its socket) goes up only
              after the lift is still, and comes down before the landing
  #8 glide    while an entry is lifted the VBlank handler glides the row
              (not NavMotion::follow), draws the lift's pose and the lean
  #9 relist   a drop saved somewhere new renumbers the page under a held row
              (no redraw, no icon upload - clears and theme icons included), so
              the old order and the new are never drawn mixed (they were, for 4
              frames of every such drop; a black tile for 2-3 in a file operation)
  #11 land    that drop comes down as soon as its order is saved - before the
              page is renumbered and refilled (the tile hung ~6 frames in the
              rig, more on a card) - with the row drawn from the old tables in
              the carry's own order (NavCarryMotion::blendSlot, checked above as
              `order` against an independent reorder of the listing); the refill
              after it waits no frame per icon while the row is held, and its
              new icons are up before the raised copy hands the row back; a file
              operation's drop keeps the row as the carry left it until the
              operation publishes its result (it snapped back to the old order)

Then the negative controls: each promise is broken in a copy of the header or
the source - the old throw, the old one-frame close-up, the old one-frame
part at the lift, the old 26-px step, a glide with no brake, a dip that
rebounds above the seat, the old lift order and loop, the socket shown from the
first frame or under the landing, the row following instead of gliding, the
old swiWaitForVBlank wait, no streaming, text straight after the landing, the
sound played at once - and every broken copy must FAIL the check that names
it. A proof that cannot fail is not a proof.

  python3 tools/host-tests/nav_carry_motion_test.py

Writes only into a temporary directory. Exits non-zero on any failed check,
any negative control that passes, or any build problem.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, shutil, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
ARM9 = ROOT / "romsel_dsimenutheme" / "arm9"
SRC = ARM9 / "source"

PROGRAM = r"""
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include "navCarryMotion.h"
using namespace NavCarryMotion;
static int failures = 0;
#define CHECK(id, cond, ...) do { if (!(cond)) { std::printf("  FAIL [" id "] " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

// The row as graphics.cpp draws it, written out here independently of the
// header: at rest, slot d sits at 96 + 58d (and `spread` more away from the
// selection); while an entry is lifted, the row leaves out the lifted entry and
// draws slot position p at 96 + 38 + 76p, so an entry d < 0 is at position d and
// an entry d > 0 at position d - 1.
static int restDrawn(int d, int spread) { return 96 + 58 * d + (d < 0 ? -spread : d > 0 ? spread : 0); }
static int carryDrawn(int d) { return 96 + 38 + 76 * (d < 0 ? d : d - 1); }
// Where tile d is drawn during the lift or the landing (screen x of its box).
static int tileX(int d, const Pose &p, int spread) { return restDrawn(d, spread) + rowOffset(d, p, spread); }

// One motion's frames: the tile's height and every neighbour's x, per tick.
struct Track { int n = 0; int rise[80]; int x[80][9]; };
template <class F> static Track track(F pose, int ticks, int spread) {
    Track t; t.n = ticks + 1;
    for (int k = 0; k <= ticks; ++k) {
        const Pose p = pose(k);
        t.rise[k] = tileRise(p);
        for (int d = -4; d <= 4; ++d) t.x[k][d + 4] = d ? tileX(d, p, spread) : 0;
    }
    return t;
}
// Largest per-frame move, largest change of per-frame move ("jerk" in px).
static void motionStats(const int *v, int n, int &maxStep, int &maxJerk) {
    int prev = 0; maxStep = maxJerk = 0;
    for (int k = 1; k < n; ++k) {
        const int step = v[k] - v[k - 1];
        maxStep = std::max(maxStep, std::abs(step));
        maxJerk = std::max(maxJerk, std::abs(step - prev));
        prev = step;
    }
    maxJerk = std::max(maxJerk, std::abs(prev));   // and it comes to rest, not to a dead stop
}
static void noJump(const char *what, const Track &t) {
    int s, j; motionStats(t.rise, t.n, s, j);
    CHECK("no jump", s <= 16, "%s: the tile moves %d px in one frame (want <= 16)", what, s);
    CHECK("no jump", j <= 6, "%s: the tile's move changes by %d px from one frame to the next (want <= 6)", what, j);
    for (int d = -4; d <= 4; ++d) {
        if (!d) continue;
        int col[80]; bool seen = false;
        for (int k = 0; k < t.n; ++k) { col[k] = t.x[k][d + 4]; if (col[k] + 64 > 0 && col[k] < 256) seen = true; }
        if (!seen) continue;   // a tile that never reaches the screen (|d| >= 3) is not seen to move
        motionStats(col, t.n, s, j);
        CHECK("no jump", s <= 6, "%s: tile %d moves %d px in one frame (want <= 6)", what, d, s);
        CHECK("no jump", j <= 6, "%s: tile %d's move changes by %d px between frames (want <= 6)", what, d, j);
    }
}
static bool monotone(const int *v, int n) {
    int dir = 0;
    for (int k = 1; k < n; ++k) {
        const int s = (v[k] > v[k - 1]) - (v[k] < v[k - 1]);
        if (s && dir && s != dir) return false;
        if (s) dir = s;
    }
    return true;
}

static void runLift(int height, int spread) {
    const int still = liftStillFrom(height);
    const Pose p0 = lifting(0, height), pe = lifting(still, height);
    bool seamless = tileRise(p0) == 0 && tileRise(pe) == height;
    for (int d = -4; d <= 4; ++d) if (d && (tileX(d, p0, spread) != restDrawn(d, spread) || tileX(d, pe, spread) != carryDrawn(d))) seamless = false;
    CHECK("seamless", seamless, "the lift does not start on the resting row and end on the carry's layout");
    const Track t = track([&](int k) { return lifting(k, height); }, still + 2, spread);
    noJump("lift", t);
    CHECK("answers", t.rise[1] >= 1, "the lift's first frame does not move the tile");
    bool oneWay = monotone(t.rise, t.n);
    for (int k = 0; k < t.n; ++k) if (t.rise[k] > height) oneWay = false;
    for (int d = -4; d <= 4; ++d) { if (!d) continue; int col[80]; for (int k = 0; k < t.n; ++k) col[k] = t.x[k][d + 4]; if (!monotone(col, t.n)) oneWay = false; }
    CHECK("one way", oneWay, "a tile reverses, or the tile goes past the top, during the lift");
    CHECK("settles", still <= 20, "the lift is up on tick %d (want <= 20)", still);
    detail::Rise raw(height); int lastMoving = 0;
    for (int k = 1; k <= 60; ++k) { raw.tick(); if (!raw.drawnAtRest()) lastMoving = k; }
    CHECK("settles", still == lastMoving + 1, "liftStillFrom() says %d, the glide last draws away from the top on %d", still, lastMoving);
}

static void runLanding(int height, int spread) {
    const int still = stillFrom(height);
    const Pose p0 = landing(0, height);
    bool seamless = p0.lift == height && !p0.landed && tileRise(p0) == height;
    for (int d = -4; d <= 4; ++d) if (d && tileX(d, p0, spread) != carryDrawn(d)) seamless = false;
    CHECK("seamless", seamless, "tick 0 of the landing does not draw the carry's own layout");
    const Track t = track([&](int k) { return landing(k, height); }, still + 2, spread);
    noJump("landing", t);
    CHECK("answers", t.rise[1] < height, "the landing's first frame does not move the tile");
    int contact = -1;
    for (int k = 1; k <= still + 2; ++k) if (landing(k, height).landed) { contact = k; break; }
    CHECK("contact", contact > 0, "the tile never lands");
    if (contact < 0) return;
    const Pose pc = landing(contact, height);
    bool closed = pc.close == 0;
    for (int d = -4; d <= 4; ++d) if (d && tileX(d, pc, spread) != restDrawn(d, spread)) closed = false;
    CHECK("contact", closed, "the row has not closed on the tick the tile lands");
    int maxDip = 0; for (int k = contact; k <= still; ++k) maxDip = std::max(maxDip, landing(k, height).dip);
    CHECK("contact", maxDip >= 1, "the tile is not pressed into its seat on landing");
    // one way: down to the seat, then the dip goes down once and comes back once, never above
    bool oneWay = true, aboveSeat = false, dipOneWay = true, dipRising = false; int prevDip = 0;
    { int pre[80]; for (int k = 0; k <= contact; ++k) pre[k] = t.rise[k]; if (!monotone(pre, contact + 1)) oneWay = false; }
    for (int d = -4; d <= 4; ++d) { if (!d) continue; int col[80]; for (int k = 0; k < t.n; ++k) col[k] = t.x[k][d + 4]; if (!monotone(col, t.n)) oneWay = false; }
    for (int k = contact; k < t.n; ++k) {
        const Pose b = landing(k, height);
        if (tileRise(b) > 0) aboveSeat = true;
        if (b.dip < prevDip) dipRising = true;
        if (dipRising && b.dip > prevDip) dipOneWay = false;
        prevDip = b.dip;
    }
    CHECK("one way", oneWay, "a tile reverses on its way from the carry's place to the row's");
    CHECK("one way", !aboveSeat, "the tile is drawn above its seat after it landed");
    CHECK("one way", dipOneWay, "the tile's dip goes down again after coming back up");
    CHECK("one way", maxDip <= 2, "the tile sinks %d px into its seat (want <= 2)", maxDip);
    CHECK("settles", still <= 24, "the landing is at rest on tick %d (want <= 24)", still);
    detail::Sim raw(height); int lastMoving = 0;
    for (int k = 1; k <= 60; ++k) { raw.tick(); if (!raw.drawnAtRest()) lastMoving = k; }
    CHECK("settles", still == lastMoving + 1, "stillFrom() says %d, the springs last draw away from rest on %d", still, lastMoving);
    int restAt = -1;
    for (int k = 0; k <= still + 5; ++k) {
        const Pose b = landing(k, height);
        bool rest = b.dip == 0 && b.lift == 0 && b.landed;
        for (int d = -4; d <= 4; ++d) if (d && tileX(d, b, spread) != restDrawn(d, spread)) rest = false;
        if (rest && restAt < 0) restAt = k;
        if (!rest) restAt = -1;
    }
    CHECK("settles", still == restAt, "stillFrom() says %d, the pose is at rest from %d", still, restAt);
    CHECK("settles", landing(still, height).still && landing(still + 50, height).still, "not still after stillFrom()");
}

// A carry step: the row's position glides to targets set by key presses.
static void runSteps(const char *what, const int *keys, const int *targets, int nKeys) {
    Glide g; int x[80]; int T = 0, k = 0, finalT = targets[nKeys - 1];
    x[0] = 0;
    int arrived = -1, lastKey = keys[nKeys - 1], maxLean = 0;
    bool overshoot = false;
    for (int t = 1; t < 80; ++t) {
        while (k < nKeys && keys[k] < t) T = targets[k++];
        glide(g, T * 256, StepShape);
        x[t] = px(g.x);
        maxLean = std::max(maxLean, std::abs(leanPx(g.v)));
        // never past the slot it is heading for (in the direction it is heading)
        if (k == nKeys && ((finalT >= 0 && x[t] > finalT && finalT >= x[0]) || (finalT < x[0] && x[t] < finalT))) overshoot = true;
        if (x[t] == finalT && g.v == 0 && arrived < 0 && k == nKeys) arrived = t;
    }
    int s, j; motionStats(x, 80, s, j);
    const int single = nKeys == 1;
    CHECK("no jump", !single || s <= 16, "%s: the row moves %d px in one frame (want <= 16 for one step)", what, s);
    CHECK("no jump", j <= 6, "%s: the row's move changes by %d px from one frame to the next (want <= 6)", what, j);
    CHECK("answers", x[keys[0] + 1] != 0 || keys[0] > 0, "%s: the frame after the key does not move the row", what);
    CHECK("one way", !overshoot, "%s: the row goes past the slot it is heading for", what);
    CHECK("settles", arrived > 0 && (!single || arrived <= 18), "%s: the row is exactly on its slot at tick %d (want <= 18 for one step)", what, arrived);
    CHECK("lean", maxLean <= 3 && leanPx(0) == 0, "%s: the raised tile leans %d px (want <= 3, upright at rest)", what, maxLean);
    if (arrived > 0) CHECK("settles", arrived - lastKey <= 30, "%s: at rest %d ticks after the last key", what, arrived - lastKey);
}

// The row drawn while the tile rises or comes down, in the carry's own order:
// blendSlot() against the listing reordered independently (take the carried
// entry out, put it in at its seat), for drops left and right, in place, the
// lift itself, and entries carried in from the page before or after.
static void runOrder() {
    int bad = 0;
    for (int page = 0; page < 3; ++page)
        for (int from = 0; from < 120; from += 7)
            for (int seat = 0; seat < 40; ++seat) {
                int order[121], n = 0;
                const int target = page * 40 + seat;
                for (int g = 0; g < 120; ++g) if (g != from) order[n++] = g;   // taken out
                for (int k = n; k > target; --k) order[k] = order[k - 1];
                order[target] = from;                                          // put in at its seat
                for (int pos = 0; pos < 40; ++pos) {
                    if (pos == seat) { if (blendSlot(pos, seat, from - page * 40) != from - page * 40) ++bad; continue; }
                    if (blendSlot(pos, seat, from - page * 40) != order[page * 40 + pos] - page * 40) ++bad;
                }
            }
    CHECK("order", bad == 0, "the row under a rising or landing tile is not the carry's order (%d slots wrong)", bad);
    // With the listing already in that order (a lift, a put-back, a drop renumbered first) it is the page as it is.
    int same = 0;
    for (int seat = 0; seat < 40; ++seat) for (int pos = 0; pos < 40; ++pos) if (blendSlot(pos, seat, seat) != pos) ++same;
    CHECK("order", same == 0, "the row under a tile lifted from its own seat is not the page as it is (%d slots)", same);
}

int main() {
    std::printf("order\n"); runOrder();
    std::printf("lift and landing, height 82, spread 7\n"); runLift(82, RestSpread); runLanding(82, RestSpread);
    std::printf("lift and landing, height 64, spread 0\n"); runLift(64, 0); runLanding(64, 0);
    std::printf("lift and landing, height 82, spread 0\n"); runLift(82, 0); runLanding(82, 0);
    std::printf("steps\n");
    { const int k[] = {0}, t[] = {76}; runSteps("one step right", k, t, 1); }
    { const int k[] = {0}, t[] = {-76}; runSteps("one step left", k, t, 1); }
    { const int k[] = {0, 6}, t[] = {76, 152}; runSteps("two steps, 6 ticks apart", k, t, 2); }
    { const int k[] = {0, 5, 10, 15}, t[] = {76, 152, 228, 304}; runSteps("four steps, a held key's repeat", k, t, 4); }
    { const int k[] = {0, 1, 2}, t[] = {76, 152, 228}; runSteps("three keys in three frames", k, t, 3); }
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("model: all checks hold\n");
    return 0;
}
"""


def build_and_run(header_dir, label):
    """Compile PROGRAM against navCarryMotion.h in header_dir (first) and the tree."""
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O1", "-w", "-I", str(header_dir), "-I", str(SRC),
                             "-I", str(ARM9 / "include"), "-o", str(exe), str(cpp)], capture_output=True, text=True)
        if cc.returncode:
            print((cc.stdout + cc.stderr)[:3000]); sys.exit(f"FAIL: {label}: test program did not compile")
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
        return r.returncode, r.stdout + r.stderr


# ------------------------------------------------------------ tripwires
def read(rel):
    return (ROOT / rel).read_text()


FB = "romsel_dsimenutheme/arm9/source/fileBrowse.cpp"
GR = "romsel_dsimenutheme/arm9/source/graphics/graphics.cpp"
IT = "romsel_dsimenutheme/arm9/source/iconTitle.cpp"
OM = "romsel_dsimenutheme/arm9/source/navObjectMotion.h"
CM = "romsel_dsimenutheme/arm9/source/navCarryMotion.h"


def between(text, start, end):
    a = text.find(start)
    if a < 0: return ""
    b = text.find(end, a + len(start))
    return text[a:b if b > 0 else len(text)]


def tripwires(files):
    """Return the list of (id, message) that fail."""
    fb, gr, it, om, cm = (files[k] for k in (FB, GR, IT, OM, CM))
    bad = []
    run = between(fb, "auto carryRun = [&]", "\n\t\t\t};")
    lift = between(run, "// Lift. Motion and sound pass hook: lift.", "while (!navCarryLiftStill())")
    pub = lift.find("movingApp = carry.origin;")
    if pub < 0 or not all(0 <= lift.find(s) < pub for s in (
            "movingAppIsDir =", "movingAppFolderTile =", "movingAppCustomIcon =", "NavFolderPreview::copySlot(CURPOS, 40);",
            "movingAppSysSettings =", "movingAppIconSlot = CURPOS;")):
        bad.append(("#1 lift", "the raised copy's snapshot and borrowed icon are not set before movingApp is published"))
    if lift.find("getGameInfo(") < pub:
        bad.append(("#1 lift", "the card read for the raised copy's icon happens before it is published (the lift waits on the card)"))
    if "enterCriticalSection" not in lift[:pub]:
        bad.append(("#1 lift", "the lifted layout is not published in one step"))
    if "movingAppIconSlot >= 0 ? movingAppIconSlot : -1" not in gr or "liftedIcon);" not in gr:
        bad.append(("#1 lift", "the VBlank handler does not draw the borrowed icon while the raised copy's own is loading"))
    if "iconUploadPending(6)" not in run:
        bad.append(("#1 lift", "the raised copy takes its own icon without waiting for the upload"))
    if not re.search(r"currentBg == 1 \|\| movingApp != -1 \|\| navTransitionHolding\(\)", it):
        bad.append(("#1 lift", "loadIcon() uploads mid-frame while a carry is on screen"))

    lower = between(run, "auto lower = [&]", "};")
    if "movingAppYpos -= " in lower or "navCarryLand(" not in lower:
        bad.append(("#2 landing", "the lower is not the landing (navCarryLand)"))
    crit = between(lower, "enterCriticalSection", "leaveCriticalSection")
    if "titleboxXspacing = 58" not in crit or "navCarryLand(" not in crit:
        bad.append(("#2 landing", "the row's resting spacing and the landing do not start in one step"))
    if "NavCarryMotion::rowOffset(" not in gr or "NavCarryMotion::tileRise(" not in gr:
        bad.append(("#2 landing", "the VBlank handler does not draw the landing's pose"))

    loop = between(run, "while (end == CarryEnd::None) {", "navCarryButtonsEnd();")
    if "navStreamPageSlot(listing" not in loop:
        bad.append(("#3 stream", "the carry's loop does not stream the page's unread slots"))

    wait = "while (!navCarryLandStill()) bgOperations(true);"
    still = lower.find(wait)
    # the very next statement after the wait (comments aside) is one more frame
    after = re.sub(r"(?m)^\s*//[^\n]*\n", "", lower[still + len(wait):]) if still >= 0 else ""
    extra = 0 if after.lstrip().startswith("bgOperations(true);") else -1
    if still < 0 or extra < 0:
        bad.append(("#4 order", "the landing is not waited out, plus one frame, before the text"))
    tail = run[run.find("auto lower = [&]"):]
    n = tail.find('if (saveFailed) navOrderNotice(')
    e = tail.find("navCarryLandEnd();")
    if n < 0 or e < 0 or n < e:
        bad.append(("#4 order", "the notice is not shown after the landing has ended"))

    wait = between(run, "auto carryWaitFrame = [", "};")
    if "navInputPending()" not in wait or "vblankCount == frame" not in wait:
        bad.append(("#5 on time", "the carry's wait does not wake on a d-pad press"))
    if "bgOperations(true);\n\t\t\t\t\tscanKeys();" in loop or "carryWaitFrame();" not in loop:
        bad.append(("#5 on time", "the carry's loop still sleeps a whole frame before reading the pad"))
    mc = between(fb, "void moveCursor(bool right", "\n}\n")
    dest = mc.find("if (responsive && carryStep) {")
    ens = mc.find("navEnsureSlot(dirContents, CURPOS")
    if dest < 0 or ens < 0 or dest > ens:
        bad.append(("#5 on time", "a carry step does not set the slide's target before the slot fill"))
    if "if (!(carryStep && responsive) && jumpTo < 0) snd().playSelect();" not in mc or mc.count("playSelect()") != 1:
        bad.append(("#5 on time", "a carry step plays its sound inside moveCursor(), ahead of its picture"))
    if "carrySoundAt = vblankCount + 2;" not in run:
        bad.append(("#5 on time", "the carry's sounds are not timed to their picture"))

    # #6 rise: the lift starts with the raised tile, on the resting row, and
    # the carry's spacing is handed over only once it is up.
    crit = between(lift, "enterCriticalSection", "leaveCriticalSection")
    if "movingApp = carry.origin;" not in crit or "navCarryLift(liftTop);" not in crit or "titleboxXspacing = 58;" not in crit:
        bad.append(("#6 rise", "the lift does not start in the step that publishes the raised tile, on the resting row"))
    up = between(run, "while (!navCarryLiftStill())", "showMovingArrow = true;")
    upCrit = between(up, "enterCriticalSection", "leaveCriticalSection")
    if not up or "titleboxXspacing = 76;" not in upCrit or "navCarryLiftEnd();" not in upCrit:
        bad.append(("#6 rise", "the carry's spacing is not handed over in one step once the lift is still"))
    if "titleboxXspacing = 76" in lift or "navCarryLiftEnd()" in lift:
        bad.append(("#6 rise", "the carry's spacing is handed over before the lift is still"))
    if "movingAppYpos += " in run:
        bad.append(("#6 rise", "the old ease-out lift loop is back"))
    if "NavCarryMotion::lifting(" not in gr or "void navCarryLift(int height)" not in gr:
        bad.append(("#6 rise", "the VBlank handler does not draw the lift's pose"))
    # #7 socket: the DSi carry background only while the tile covers its socket.
    head = between(run, "// Lift. Motion and sound pass hook: lift.", "movingApp = carry.origin;")
    if "carryBg = ms().theme == TWLSettings::EThemeDSi ? 0 : 2;" not in head or "currentBg = carryBg;" not in head or "currentBg = 2;\n" in head:
        bad.append(("#7 socket", "the carry background (its empty socket) goes up before the tile has risen"))
    # The rest of that picture: a dot in each gap of the carry's layout, still,
    # under a gliding row - blinking at every step (2026-09-25). The DSi theme
    # keeps the plain bottom for the whole carry.
    if "currentBg = 2;" in up:
        bad.append(("#7 socket", "the DSi carry background (its gap dots, under a gliding row) comes up once the lift is still"))
    # #10 arrow: the carry's one mark rides the tile, drawn under it, and goes in
    # on the press that ends the carry (not after the save).
    # Every place the raised tile is drawn draws the arrow first (the landing
    # into a tile draws both before the row, so both sink behind it).
    arrow = between(gr, "auto drawArrow = [&] {", "\n\t\t\t};")
    if (not arrow or "carryArrowOut <= 0) return;" not in arrow or "(CarryArrowLift - rise) - hidden" not in arrow
            or gr.count("drawRaised();") != 2 or gr.count("drawArrow(); drawRaised();") != 2 or gr.count("drawArrow();") != 2):
        bad.append(("#10 arrow", "the carry's arrow is not drawn under the raised tile, riding its height"))
    if "showMovingArrow && movingApp != -1" in gr or gr.count("tex().movingArrowImage()") != 1:
        bad.append(("#10 arrow", "the carry's arrow is drawn somewhere else too (a pop-in copy)"))
    if "const int goal = showMovingArrow && !carryArrowRecalled ? 256 : 0;" not in gr:
        bad.append(("#10 arrow", "the carry's arrow does not glide in and out"))
    if "(navCarryButtonsPeek() & (KEY_A | KEY_B | KEY_X))) carryArrowRecalled = true;" not in gr:
        bad.append(("#10 arrow", "the press that ends the carry is not answered by the VBlank that reads it"))
    ended = between(run, "navCarryButtonsEnd();", "auto lower = [&]")
    if "showMovingArrow = false;" not in ended:
        bad.append(("#10 arrow", "the press that ends the carry is not answered before the save (the arrow waits for lower())"))
    bgOff = lower.find("if (ms().theme == TWLSettings::EThemeDSi) currentBg = 0;")
    if bgOff < 0 or bgOff > lower.find("navCarryLand("):
        bad.append(("#7 socket", "the carry background is not taken down before the landing starts"))
    # #8 glide: the carried row glides, the lifted tile leans.
    if "if (movingApp != -1) {\n\t\t\t// Carried: the row glides" not in gr or "NavCarryMotion::glide(carryRow" not in gr:
        bad.append(("#8 glide", "the VBlank handler does not glide the row while an entry is lifted"))
    if "NavCarryMotion::leanPx(carryRow.v)" not in gr:
        bad.append(("#8 glide", "the raised tile does not lean into a step"))

    # #9 relist: a drop set down somewhere new is renumbered under a held row
    # (seatInRow: a saved reorder and a file operation's row alike).
    saved = between(run, "if (result == NavFolderOrder::Drop::Saved) {", "} else {")
    seat = between(run, "auto seatInRow = [&](auto reorder) {", "\n\t\t\t\t};")
    h1, ro, mv, gi, h0 = (seat.find(k) for k in ("navCarryRowHold(true);", "reorder();", "movingApp = carry.target;", "getFileInfo(scrn, dirContents, false);", "navCarryRowHold(false);"))
    if min(h1, ro, mv, gi, h0) < 0 or not (h1 < ro < mv < gi < h0) or "seatInRow([] {});" not in saved:
        bad.append(("#9 relist", "the drop's renumbering is not done under a held row"))
    # Startup readiness and the carry hold must both allow an upload.
    if "if (!carryIconsHeld && glReady) {\n\t\texecDeferredIconUpdates();" not in gr or "&& !carryRowHeld) {" not in gr:
        bad.append(("#9 relist", "the VBlank handler draws the row or uploads icons while it is held"))
    # ... and nothing goes into an icon bank behind the held picture: a clear or a
    # theme icon (GBA, NES, unknown...) waits in the same queue as a game's own
    # (a black tile beside a folder made by a drop, rig v59e41).
    it = files[IT]
    if "if (!navCarryRowHeld()) { glClearIconFor(iconLoadOwner, num); return; }" not in it or "if (!navCarryRowHeld()) { glLoadIconFor(iconLoadOwner, num, palSrc, raw, height); return; }" not in it \
            or re.search(r"glLoadIcon(For)?\([^;\n]*tex\(\)\.", it) or it.count("glClearIconFor(") != 1 or it.count("glLoadIconFor(") != 3 or re.search(r"\bgl(Load|Clear)Icon\(", it) or "|| navTransitionHolding() || navCarryRowHeld()) {\n\t\tdeferLoadIcon(" not in it:
        bad.append(("#9 relist", "an icon bank is written behind the held row (a clear or a theme icon goes up at once)"))
    rel = gr.find("if (carryIconsHeld && !carryRowHeld) { carryIconsHeld = false;")
    if rel < 0 or rel > gr.find("&& !carryRowHeld) {") or "carryIconsHeld = false" in between(gr, "void navCarryRowHold(bool held) {", "\n}"):
        bad.append(("#9 relist", "the held icons are let go with the row, not a VBlank after it (one frame mixes them)"))

    # #11 land: the drop comes down once saved, before the renumbering and refill,
    # with the row drawn in the carry's order meanwhile.
    ls, lh = saved.find("lower(NavObject::CarryEvent::Place, NavFx::Beat::Land, overAside.empty());"), saved.find("seatInRow([] {});")
    if ls < 0 or lh < 0 or ls > lh or "lower(" in run[run.find("if (result == NavFolderOrder::Drop::Saved) {") + len(saved):run.find("} else if (end == CarryEnd::Dropped) {")].replace("lower(NavObject::CarryEvent::PutBack, NavFx::Beat::SilentLand);", ""):
        bad.append(("#11 land", "a drop saved somewhere new does not come down before its page is renumbered and refilled"))
    blend = between(gr, "\t\t\t\t\tif (carryBlend) {\n\t\t\t\t\t\tconst int spread", "\n\t\t\t\t\t}")
    if "if (!(carryLanding && carryInto)) i = NavCarryMotion::blendSlot(pos, CURPOS, movingApp - PAGENUM * 40);" not in blend \
            or "if (carryBlend && pos == CURPOS && !(carryLanding && carryInto)) {" not in gr:
        bad.append(("#11 land", "the row under a rising or landing tile is not drawn in the carry's own order"))
    # ... its new icons are up before the raised copy hands the row back (handed
    # over at once, the neighbour folder's picture never came: rig v4-v8) ...
    h0 = seat.find("navCarryRowHold(false);")
    up = seat.find("for (int i = 0; i < 6 && navIconUploadsPending(); i++) bgOperations(true);")
    if h0 < 0 or up < h0:
        bad.append(("#11 land", "a drop hands the row back before the page's new icons are up"))
    # ... and a file operation's drop keeps the row as the carry left it until
    # its result is published (handed back in the old order, the set-down tile
    # turned into its neighbour and the entry jumped home: rig, v59e41).
    fo = between(run, "if (end == CarryEnd::Dropped && navLibraryEnabled() && (fileOpsParentRow || into >= 0)) {", "} else if (end == CarryEnd::Dropped && carry.moved()) {")
    lp, sp = fo.find("lower(placed ? NavObject::CarryEvent::Place : NavObject::CarryEvent::PutBack, NavFx::Beat::Land, false, placed ? into : -1);"), fo.find("if (placed && into < 0 && carry.moved()) seatInRow([&] { NavFolderOrder::move(listing, carry.origin, carry.target); });")
    if lp < 0 or sp < lp:
        bad.append(("#11 land", "a file operation's drop hands the row back in its old order before the result is published"))
    # ... and the refill after it waits no frame per icon while the row is held
    # (nothing of the row is drawn, no icon goes up).
    gfi = between(fb, "void getFileInfo(SwitchState scrn", "\n}\n")
    # The three ranges of icons (the row's left end, middle, right end) share one service step.
    svc = between(gfi, "auto serviceIcon = [&]() {", "\n\t};")
    if "const bool iconWait = !navTransitionHolding() && !navCarryRowHeld() && !rowUnseen\n" not in gfi or "else pageService(iconWait);" not in svc \
            or gfi.count("pageService(iconWait);") != 1 or gfi.count("pageService(true);") \
            or len(re.findall(r"\n\t+serviceIcon\(\);\n\t+pageIcon\(", gfi)) != 3 or gfi.count("\tpageIcon(") != 3 \
            or "bool navCarryRowHeld() { return carryRowHeld; }" not in gr:
        bad.append(("#11 land", "the page refill after a drop waits a frame per icon while the carry's row is held"))

    # #12 pictures: six banks for the whole row, so a tile's picture goes in only
    # once the tile that has its bank is out of view, and nobody else brings one
    # in (cancelled three tiles away, the row stood at home with empty tiles until
    # the next key; two quick steps emptied the tile leaving at the edge).
    pic = between(run, "auto carryPicture = [&](int i, int had) {", "\n\t\t\t\t};")
    waits, loads = pic.find("carryInView(had) && titleboxXpos[dev] != titleboxXdest[dev]; n++) swiWaitForVBlank();"), pic.find("navIconUpdate(listing, i);")
    step = between(run, "auto step = [&](int dir) {", "\n\t\t\t\t};")
    if waits < 0 or loads < waits or "carryPicture(CURPOS + 2 * dir, CURPOS - 4 * dir);" not in step \
            or "if (jumpTo < 0 && !rowAhead && !(carryStep && responsive) && pos >= 0" not in mc:
        bad.append(("#12 pictures", "a carry's step takes the picture of a tile still in view"))
    home = between(run, "auto goHome = [&]", "\n\t\t\t\t};")
    glide = home.find("if (carryInView(i, ahead)) bring(i);\n\t\t\t\t\t\t\tbgOperations(true);")
    rest = home.find("navSlotWindow(first, count);\n\t\t\t\t\t\tfor (int i = first; i < first + count; i++) bring(i);")
    if glide < 0 or rest < glide:
        bad.append(("#12 pictures", "a cancelled carry's row goes home without the pictures of the tiles there"))
    if "(bank[i % 6] >= 0 && carryInView(bank[i % 6]))) return;" not in home:
        bad.append(("#12 pictures", "the way home takes the picture of a tile still in view"))

    # #14 title: the panel, its words and the frame around the tile come and go in one frame. The words are drawn out of
    # sight and laid on their page while the sprites get the one VBlank they need, then picture and page are handed over together.
    both = between(fb, "static void navPanelWithText() {", "\n}")
    order = [both.find(x) for x in ("const u32 at = vblankCount;", "navTextHold(true);", "navPresentTextIfChanged();", "while (vblankCount == at) swiWaitForVBlank();",
                                    "navBottomBgService();", "navTextHold(false);")]
    if -1 in order or order != sorted(order):
        bad.append(("#14 title", "the title panel and its words are not handed over together, a VBlank after the sprites"))
    if not 0 <= lift.find("clearText();\n\t\t\t\tupdateText(false, false);\n\t\t\t\tnavPanelWithText();") < lift.find("navObjectAnnounce("):
        bad.append(("#14 title", "the title's words leave before their panel at the lift"))
    if "updateText(false, false);\n\t\t\t\t\tshowSTARTborder = true;\n\t\t\t\t\tcurrentBg = 1;\n\t\t\t\t\tnavPanelWithText();" not in run:
        bad.append(("#14 title", "the panel stands empty after a drop until its title is drawn"))

    # #13 page: L and R slide the row under the carried tile, which stands still; the white fade is only for themes
    # without the slide. A landing or a held row (no frame drawn, so no slide) waits for it.
    slide, page = between(run, "auto slidePage = [&]", "\n\t\t\t\t};"), between(run, "auto showPage = [&]", "\n\t\t\t\t};")
    at = page.find("if (slidePage(page, slot)) return;")
    if not 0 <= at < page.find("fadeType = false;") or "navTransitionPlay();" not in slide or "movingAppIconSlot >= 0 || !navTransitionBegin(false," not in slide:
        bad.append(("#13 page", "a page turned during a carry goes to white, or takes the borrowed icon from the raised tile"))
    if "navTransitionRowPause(true);\n\t\t\tif (movingApp != -1 && !(carryLanding && carryInto)) { drawArrow(); drawRaised(); }\n\t\t\tnavTransitionRowPause(false);" not in gr:
        bad.append(("#13 page", "the raised tile slides away with the page"))
    if "|| navTransitionActive()); i++) bgOperations(true);" not in between(run, "auto lower = [&]", "enterCriticalSection") \
            or "if (held && movingApp != -1) navTransitionFinish();" not in between(gr, "void navCarryRowHold(bool held) {", "\n}"):
        bad.append(("#13 page", "a landing or a held row does not wait for the page's slide"))

    if "NavObject::wobble(" not in cm or cm.count("glide(g, ") < 2:
        bad.append(("family", "the carry's motion does not use the family's spring and its one glide"))
    if "inline void wobble(" in om or '#include "navWobble.h"' not in om:
        bad.append(("family", "navObjectMotion.h keeps its own copy of wobble()"))
    return bad


# ------------------------------------------------------------ negative controls
HEADER_MUTANTS = [
    ("the old throw: the fall arriving at speed and stopping dead", {"no jump"},
     "constexpr GlideShape LandShape{128, 896, 640};", "constexpr GlideShape LandShape{8192, 1400, 1 << 20};"),
    ("the old close-up: the row jumps to its resting spacing when the tile lands", {"no jump"},
     "\t\tp.dip = px(dip);\n\t\tp.close = openFor(g.x, height);",
     "\t\tp.dip = px(dip);\n\t\tp.close = landed ? 0 : CloseFull;"),
    ("the old lift: the row takes the carry's layout on the first frame", {"no jump", "seamless"},
     "\t\tp.lift = px(g.x);\n\t\tp.close = openFor(g.x, height);\n\t\treturn p;\n\t}\n\tbool drawnAtRest() const { return g.x == height * 256; }",
     "\t\tp.lift = px(g.x);\n\t\tp.close = CloseFull;\n\t\treturn p;\n\t}\n\tbool drawnAtRest() const { return g.x == height * 256; }"),
    ("the old lift: thrown up a third of the way a frame", {"no jump"},
     "constexpr GlideShape LiftShape{96, 768, 512};", "constexpr GlideShape LiftShape{86, 1 << 20, 1 << 20};"),
    ("the old step: NavMotion::follow's 26 px first frame", {"no jump"},
     "constexpr GlideShape StepShape{96, 768, 512};", "constexpr GlideShape StepShape{86, 1 << 20, 1 << 20};"),
    ("a glide with no brake (it overshoots and swings back)", {"one way"},
     "\tif (brakeable < want) want = brakeable;\n\tif (left < 0) want = -want;\n\tconst int dv = want - g.v;\n\tconst int limit = (g.v == 0 || (g.v > 0) == (dv > 0)) ? s.accel : 2 * s.accel;",
     "\t(void)brakeable;\n\tif (left < 0) want = -want;\n\tconst int dv = want - g.v;\n\tconst int limit = s.accel;"),
    ("a dip kicked hard enough to rebound above the seat", {"one way"},
     "constexpr int DipKick     = 420;", "constexpr int DipKick     = 1400;"),
    ("no contact: the tile lands without sinking into its seat", {"contact"},
     "\t\t\tdipVel = DipKick;", "\t\t\tdipVel = 0;"),
    ("the carry's layout one px off the row's", {"seamless"},
     "return d < 0 ? SelectedX + CarryPitch / 2 + d * CarryPitch",
     "return d < 0 ? SelectedX + 1 + CarryPitch / 2 + d * CarryPitch"),
    ("stillFrom() and liftStillFrom() one frame early", {"settles"},
     "\treturn last + 1;\n}", "\treturn last;\n}"),
    ("the landing's row drawn slot by slot as the page is, not in the carry's order", {"order"},
     "\tconst int k = pos < seat ? pos : pos - 1;   // its place among the others\n\treturn k >= from ? k + 1 : k;",
     "\t(void)seat; return pos;"),
    ("a lean that never comes upright", {"lean"},
     "\treturn l > 3 ? 3 : l < -3 ? -3 : l;", "\treturn l >= 0 ? 1 : -1;"),
]

SOURCE_MUTANTS = [
    ("the old lift order: movingApp published before the snapshot", "#1 lift", FB,
     "\t\t\t\tmovingAppIsDir = listing[carry.origin].isDirectory;\n",
     "\t\t\t\tmovingApp = carry.origin;\n\t\t\t\tmovingAppIsDir = listing[carry.origin].isDirectory;\n"),
    ("the raised copy drawn from sprite 6 before it is loaded", "#1 lift", GR,
     "const int liftedIcon = movingAppIconSlot >= 0 ? movingAppIconSlot : -1;",
     "const int liftedIcon = -1;"),
    ("loadIcon() uploading mid-frame during a carry", "#1 lift", IT,
     "currentBg == 1 || movingApp != -1 || navTransitionHolding()", "currentBg == 1 || navTransitionHolding()"),
    ("the old ease-out lower", "#2 landing", FB,
     "navCarryLand(movingAppYpos, into >= 0);", "while (movingAppYpos > 0) { movingAppYpos -= std::max(movingAppYpos / 3, 1); bgOperations(true); }"),
    ("no streaming in the carry", "#3 stream", FB,
     "navStreamPageSlot(listing, !navInputPending() && !navCardBudgetTaken());", "(void)0;"),
    ("text straight after the landing (no pipeline frame)", "#4 order", FB,
     "while (!navCarryLandStill()) bgOperations(true);\n\t\t\t\t\t// The 3D picture a VBlank draws is on screen a frame after the 2D\n\t\t\t\t\t// layers written behind it: one more frame, so the landing's last\n\t\t\t\t\t// pose is up before any text is (the title, or the notice - which\n\t\t\t\t\t// used to show a frame before the row had closed).\n\t\t\t\t\tbgOperations(true);",
     "while (!navCarryLandStill()) bgOperations(true);"),
    ("the old frame wait (swiWaitForVBlank in bgOperations)", "#5 on time", FB,
     "\t\t\t\t\tbgOperations(false);\n\t\t\t\t\tcarryWaitFrame();", "\t\t\t\t\tbgOperations(true);"),
    ("the carry step's target set after the slot fill", "#5 on time", FB,
     "\t\tif (responsive && carryStep) {", "\t\tnavEnsureSlot(dirContents, CURPOS);\n\t\tif (responsive && carryStep) {"),
    ("the step's sound played at once inside moveCursor()", "#5 on time", FB,
     "if (!(carryStep && responsive) && jumpTo < 0) snd().playSelect();", "if (jumpTo < 0) snd().playSelect();"),
    ("the old lift loop: the row snaps to the carry's spacing and the tile eases up", "#6 rise", FB,
     "\t\t\t\t\tnavCarryLift(liftTop);\n", "\t\t\t\t\ttitleboxXspacing = 76;\n"),
    ("the carry's spacing handed over before the lift is up", "#6 rise", FB,
     "\t\t\t\twhile (!navCarryLiftStill()) {", "\t\t\t\ttitleboxXspacing = 76; navCarryLiftEnd();\n\t\t\t\twhile (!navCarryLiftStill()) {"),
    ("the carry background (its socket) from the lift's first frame", "#7 socket", FB,
     "currentBg = carryBg;", "currentBg = 2;"),
    ("the DSi carry background (gap dots) up once the lift is still", "#7 socket", FB,
     "\t\t\t\tshowMovingArrow = true;\n", "\t\t\t\tcurrentBg = 2;\n\t\t\t\tshowMovingArrow = true;\n"),
    ("the arrow popping in over the tile (drawn after it, at a fixed place)", "#10 arrow", GR,
     "int(movingArrowYpos) + (CarryArrowLift - rise) - hidden", "int(movingArrowYpos)"),
    ("the arrow drawn over the tile coming down into another", "#10 arrow", GR,
     "if (movingApp != -1 && carryLanding && carryInto) { drawArrow(); drawRaised(); }",
     "if (movingApp != -1 && carryLanding && carryInto) { drawRaised(); drawArrow(); }"),
    ("the arrow shown or hidden in one frame", "#10 arrow", GR,
     "const int goal = showMovingArrow && !carryArrowRecalled ? 256 : 0;", "const int goal = 256;"),
    ("the arrow recalled only by the carry loop, a VBlank later", "#10 arrow", GR,
     "(navCarryButtonsPeek() & (KEY_A | KEY_B | KEY_X))) carryArrowRecalled = true;", "false) carryArrowRecalled = true;"),
    ("the drop's answer waiting for the save (the arrow only goes in lower())", "#10 arrow", FB,
     "\t\t\t\t// screen for the ~10 frames the save and the refill take.\n\t\t\t\tshowMovingArrow = false;\n",
     "\t\t\t\t// screen for the ~10 frames the save and the refill take.\n"),
    ("the socket left up under the landing tile", "#7 socket", FB,
     "\t\t\t\t\tif (ms().theme == TWLSettings::EThemeDSi) currentBg = 0;\n", ""),
    ("the carried row following (NavMotion::follow) instead of gliding", "#8 glide", GR,
     "if (movingApp != -1) {\n\t\t\t// Carried: the row glides", "if (false) {\n\t\t\t// Carried: the row glides"),
    ("the drop renumbered with the row drawn (the two orders mixed for 4 frames)", "#9 relist", FB,
     "\t\t\t\t\tnavCarryRowHold(true);\n\t\t\t\t\treorder();", "\t\t\t\t\treorder();"),
    ("icons uploaded into a held row", "#9 relist", GR,
     "\tif (!carryIconsHeld && glReady) {\n\t\texecDeferredIconUpdates();", "\tif (glReady) {\n\t\texecDeferredIconUpdates();"),
    ("startup readiness bypasses the held row", "#9 relist", GR,
     "\tif (!carryIconsHeld && glReady) {\n\t\texecDeferredIconUpdates();", "\tif (!carryIconsHeld || glReady) {\n\t\texecDeferredIconUpdates();"),
    ("a cleared icon written behind the held row", "#9 relist", IT,
     "\tif (!navCarryRowHeld()) { glClearIconFor(iconLoadOwner, num); return; }", "\tglClearIconFor(iconLoadOwner, num); return;"),
    ("a theme icon written behind the held row", "#9 relist", IT,
     "\tif (!navCarryRowHeld()) { glLoadIconFor(iconLoadOwner, num, palSrc, raw, height); return; }", "\tglLoadIconFor(iconLoadOwner, num, palSrc, raw, height); return;"),
    ("the icons let go in the same VBlank as the row", "#9 relist", GR,
     "\telse carryRowHeld = false;   // carryIconsHeld ends after the next row is drawn", "\telse carryRowHeld = carryIconsHeld = false;"),
    ("the drop hanging in the air while its page is renumbered and refilled", "#11 land", FB,
     "\t\t\t\t\t\tlower(NavObject::CarryEvent::Place, NavFx::Beat::Land, overAside.empty());\n", ""),
    ("the row handed back before the page's new icons are up", "#11 land", FB,
     "\t\t\t\t\tfor (int i = 0; i < 6 && navIconUploadsPending(); i++) bgOperations(true);\n", ""),
    ("a file operation's drop handed back in the old order (the tile turns into its neighbour)", "#11 land", FB,
     "\t\t\t\t\tif (placed && into < 0 && carry.moved()) seatInRow([&] { NavFolderOrder::move(listing, carry.origin, carry.target); });\n", ""),
    ("the refill waiting a frame per icon under the held row", "#11 land", FB,
     "const bool iconWait = !navTransitionHolding() && !navCarryRowHeld() && !rowUnseen\n", "const bool iconWait = !navTransitionHolding() && !rowUnseen\n"),
    ("one range of the refill waiting a frame per icon by itself", "#11 land", FB,
     "\t\t\t\tserviceIcon();\n\t\t\t\tpageIcon(35 + i);", "\t\t\t\tpageService(true);\n\t\t\t\tpageIcon(35 + i);"),
    ("a cancelled carry's row gliding home with no pictures", "#12 pictures", FB,
     "\t\t\t\t\t\t\tfor (int i = 0; i < 40; i++) if (carryInView(i, ahead)) bring(i);\n", ""),
    ("a cancelled carry's row standing at home with empty tiles", "#12 pictures", FB,
     "\t\t\t\t\t\tfor (int i = first; i < first + count; i++) bring(i);\n", ""),
    ("the way home emptying the tiles it leaves while they are in view", "#12 pictures", FB,
     " || (bank[i % 6] >= 0 && carryInView(bank[i % 6]))) return;", ") return;"),
    ("a quick step emptying the tile still leaving at the edge", "#12 pictures", FB,
     "if (jumpTo < 0 && !rowAhead && !(carryStep && responsive) && pos >= 0", "if (jumpTo < 0 && !rowAhead && pos >= 0"),
    ("a step whose next tile gets no picture", "#12 pictures", FB,
     "carryPicture(CURPOS + 2 * dir, CURPOS - 4 * dir);", "(void)0;"),
    ("the panel up before its title is drawn", "#14 title", FB,
     "\t\t\t\t\tupdateText(false, false);\n\t\t\t\t\tshowSTARTborder = true;\n\t\t\t\t\tcurrentBg = 1;\n", "\t\t\t\t\tcurrentBg = 1;\n\t\t\t\t\tbgOperations(true);\n\t\t\t\t\tupdateText(false);\n"),
    ("the words laid on their page after the panel", "#14 title", FB,
     "\tnavPresentTextIfChanged();\n\twhile (vblankCount == at) swiWaitForVBlank();\n\tnavBottomBgService();\n", "\twhile (vblankCount == at) swiWaitForVBlank();\n\tnavBottomBgService();\n\tnavPresentTextIfChanged();\n"),
    ("the words gone from a panel still up at the lift", "#14 title", FB,
     "\t\t\t\tupdateText(false, false);\n\t\t\t\tnavPanelWithText();\n", "\t\t\t\tupdateText(false);\n"),
    ("a page turned under the carried tile going to white", "#13 page", FB,
     "\t\t\t\t\tif (slidePage(page, slot)) return;\n", ""),
    ("the raised tile sliding away with its page", "#13 page", GR, "\t\t\tnavTransitionRowPause(true);\n", ""),
    ("a landing over a page still sliding", "#13 page", FB, " || navTransitionActive()); i++)", "); i++)"),
    ("the landing's row drawn from the slots as they are", "#11 land", GR,
     "\t\t\t\t\t\tif (!(carryLanding && carryInto)) i = NavCarryMotion::blendSlot(pos, CURPOS, movingApp - PAGENUM * 40);\n", ""),
    ("navObjectMotion.h keeping its own wobble()", "family", OM,
     '#include "navWobble.h"', "inline void wobble(int &p, int &v, int limit) {}"),
]


def main():
    failures = 0
    # 1. the model, as it is
    rc, out = build_and_run(SRC, "model")
    print(out, end="")
    if rc:
        failures += 1
    # 2. the wiring, as it is
    files = {k: read(k) for k in (FB, GR, IT, OM, CM)}
    bad = tripwires(files)
    for tag, msg in bad:
        print(f"  FAIL [{tag}] {msg}")
    print(f"wiring: {'all tripwires hold' if not bad else str(len(bad)) + ' tripwire(s) fail'}")
    failures += len(bad)

    # 3. negative controls on the header
    caught = 0
    for desc, ids, old, new in HEADER_MUTANTS:
        text = files[CM]
        if text.count(old) != 1:
            print(f"  CONTROL BROKEN: '{desc}': pattern not found once in navCarryMotion.h"); failures += 1; continue
        with tempfile.TemporaryDirectory() as td:
            (pathlib.Path(td) / "navCarryMotion.h").write_text(text.replace(old, new))
            rc, out = build_and_run(td, desc)
        hit = {m for m in re.findall(r"FAIL \[([a-z ]+)\]", out)}
        if rc and ids & hit:
            caught += 1
            print(f"  control caught: {desc} -> {', '.join(sorted(ids & hit))}")
        else:
            failures += 1
            print(f"  CONTROL PASSED (should fail {sorted(ids)}): {desc}\n{out}")
    # 4. negative controls on the wiring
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
    print("PASS nav_carry_motion_test: lift, step and touch-down model, wiring tripwires, %d negative controls caught" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())
