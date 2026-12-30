#!/usr/bin/env python3
"""The carried thing answers on the top screen (lane/carry-motion-2).

The owner (2026-09-23): picking things up "feels flat"; each object should react
with its own personality on the TOP screen when it is lifted, shuffled left and
right and put down - somewhere new or back where it was - and a folder's cards
should reshuffle: "fluid, alive, natural, magical". This drives the REAL
NavObject::State, paint() and CarryBeat (navObjectMotion.h + navObjectCarry.h)
and the REAL card fan (navCarryMotion.h), and checks:

  every kind   a folder (with and without papers) and an app plaque rise with
               their tile, turn at each step, come down and answer the touch-down;
               the pose enters the painted picture; afterwards the object is bit
               for bit its never-carried twin (pose, paint key, pixels), papers too
  personality  the case and the folder turn INTO a step and never against it; the
               plaque swings AGAINST it first and overshoots (a sign on a hook);
               the folder's papers are flicked on the lift and on the set-down; a
               set-down where it was is a smaller beat than one somewhere new
  no jump      no tick moves the turn, the height or the tip more than a bound
               (the whole-pixel size of a gentle frame), in the plain carry and in
               4,000 random carries, rapid presses included
  at once      a step that lands mid-reaction moves the object the step's way on
               the very next tick (compared with the same carry without it): a
               press is never held behind a reaction, it blends
  transitions  a carried folder that is entered, or replaced, lets go at once:
               beats are refused, the springs decay with no jump and are idle
               before the next object takes the stage
  quiet        quietFor() is false while a carry moves (card writes wait)
  Back         refused, the pre-rendered arrow shakes its "no" by placement
               (both sides, whole pixels), its picture key never changes
  cards        a carried folder tile's cards fan a pixel per card while it is up,
               trail each step and swing back, close up one at a time at the
               touch-down (the front one first) and are exactly stacked by the
               landing's last drawn tick; whole pixels, never more than 1 px a tick
  wiring       (source guards) while a carry is up gameCaseTick() yields its
               paint to a waiting arrow; the carry step leaves the top screen alone
               (fileBrowse.cpp moveCursor: no gameCaseLeave, no release, no clear);
               the beats are fired at carryRun's hooks and nothing waits on them;
               gameCase.cpp adds the carry to the closed case's pose, ticks it once
               a frame, drops it with the case; graphics.cpp ticks and draws the fan
  the case     the REAL gameCase.cpp (case_power_tap's stubs): with previews on, the
               case stays on show through the lift's preview release, the carry and
               the set-down, comes round to its front and is held there, never jumps,
               and lets go of the carry when the preview answers or the case leaves;
               lifted at any point of its spin it never turns back against it (only
               just past the front does it square up), speeds up and brakes with no
               jolt, at the box's own turning speed. Run twice: the body of 24
               December (caseMove.h, CASE_BODY), read by its own turn, and the
               case of before, which is still there behind the switch
  --negative   mutations, each of which must fail (nine minutes: only when asked for)
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile, shutil

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cstdlib>
using namespace NavObject;
static uint8_t icons[3][512], art[512]; static uint16_t pals[3][16], artPal[16];
static int hsin(int a) { return int(std::lround(std::sin((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static const Trig trig{hsin, hcos};
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)
// The bounds of "no jump", per tick: a turn of ~4.4 degrees, a height of
// 520 Q8 (about 3 screen px at the objects' 1.5x), a tip of ~1.3 degrees.
constexpr int MaxYawStep = 400, MaxLiftStep = 520, MaxTiltStep = 120;
constexpr int H = 82;   // the DSi theme's lift

static Source sourceFor(Kind k) { Source s; s.childCount = 0; if (k != Kind::Back) { s.icon = art; s.iconPalette = artPal; } return s; }
static void attach(State &st, int n) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = n; smp.empty = n == 0; smp.unknown = false;
    for (int i = 0; i < n; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    bool done = false;
    for (Slot *slot : {&st.staging(), &st.current()}) if (!done && slot->kind == Kind::Folder) done = st.attachChildren(slot->id, slot->generation, smp);
}
static void arrive(State &st, Kind k, uint32_t id, int papers) {
    st.select(k, id, sourceFor(k), false);
    if (k == Kind::Folder) attach(st, papers);
    for (int t = 0; t < 400; ++t) st.tick(1);
}
static std::vector<uint16_t> px(GameCaseRaster::Pixels), px2(GameCaseRaster::Pixels);
static std::vector<uint8_t> al(GameCaseRaster::Pixels), al2(GameCaseRaster::Pixels);
static Batch batch;
static void render(const State &st, std::vector<uint16_t> &p, std::vector<uint8_t> &a) {
    std::fill(p.begin(), p.end(), 0); std::fill(a.begin(), a.end(), 0);
    paint(st, batch, trig, p.data(), a.data(), Rect{0, 0, Width, Height});
}
static bool samePose(const State &a, const State &b) {
    return a.presence == b.presence && a.presenceVel == b.presenceVel && a.flap == b.flap && a.flapVel == b.flapVel
        && a.travel == b.travel && a.travelVel == b.travelVel && a.turn == b.turn && a.turnVel == b.turnVel
        && a.nod == b.nod && a.nodVel == b.nodVel && a.antic == b.antic && a.react == b.react && a.land == b.land
        && a.life == b.life && a.leaving == b.leaving && a.crouch == b.crouch && a.hop == b.hop
        && a.current().kind == b.current().kind && a.current().id == b.current().id;
}
static bool papersStill(const State &st) {
    const Slot &o = st.current();
    for (int i = 0; i < Source::MaxChildren; ++i)
        if (o.sheetLiftVel[i] || o.sheetSpinVel[i] || o.sheetShiftVel[i] || o.sheetSpin[i] || o.sheetShift[i]) return false;
    return o.hopClock == 0;
}

// The plain carry, on the beat alone: lift, two steps right, two left, (one more
// right when it is put somewhere new), the set-down. Returns what it measured.
struct Trace { int maxYawStep = 0, maxLiftStep = 0, maxTiltStep = 0, maxLift = 0, firstYawAfterStep = 0, minYawStep1 = 0, maxYawStep1 = 0,
               placeBeat = 0, idleAt = -1; };
static Trace carryTrace(CarryWho who, bool same, State *st = nullptr, int *paperFlicks = nullptr) {
    CarryBeat solo; Trace tr; int py = 0, pl = 0, pt = 0;
    auto beat = [&](CarryEvent e, int arg) { return st ? st->carryBeat(e, arg) : solo.beat(e, arg, who, true); };
    const CarryBeat &c = st ? st->carry : solo;
    int flicks = 0;
    for (int t = 0; t < 420; ++t) {
        if (t == 0) CHECK(beat(CarryEvent::Lift, H), "kind %d refused the lift at rest", int(who));
        if (t == 30 || t == 60) beat(CarryEvent::Step, 1);
        if (t == 90 || t == 120) beat(CarryEvent::Step, -1);
        if (!same && t == 150) beat(CarryEvent::Step, 1);
        if (t == 180) CHECK(beat(same ? CarryEvent::PutBack : CarryEvent::Place, H), "kind %d refused the set-down", int(who));
        int before[3] = {0, 0, 0};
        if (st) for (int i = 0; i < 3; ++i) before[i] = st->current().sheetLiftVel[i];
        if (st) st->tick(1); else solo.tick(who, true);
        if (st) for (int i = 0; i < 3; ++i) if (st->current().sheetLiftVel[i] > before[i] + 200) ++flicks;
        tr.maxYawStep = std::max(tr.maxYawStep, std::abs(c.yaw - py)); tr.maxLiftStep = std::max(tr.maxLiftStep, std::abs(c.liftQ8() - pl));
        tr.maxTiltStep = std::max(tr.maxTiltStep, std::abs(c.tilt - pt));
        py = c.yaw; pl = c.liftQ8(); pt = c.tilt;
        tr.maxLift = std::max(tr.maxLift, c.liftQ8());
        if (t == 31) tr.firstYawAfterStep = c.yaw;
        if (t > 30 && t < 60) { tr.minYawStep1 = std::min(tr.minYawStep1, c.yaw); tr.maxYawStep1 = std::max(tr.maxYawStep1, c.yaw); }
        if (t >= 192) tr.placeBeat = std::max(tr.placeBeat, std::abs(c.bob) + std::abs(c.yaw));
        if (t > 180 && tr.idleAt < 0 && c.idle()) tr.idleAt = t;
    }
    if (paperFlicks) *paperFlicks = flicks;
    return tr;
}
static const char *whoName(CarryWho w) { return w == CarryWho::Case ? "case" : w == CarryWho::Folder ? "folder" : w == CarryWho::App ? "app" : "Back"; }

static void personality() {
    for (CarryWho w : {CarryWho::Case, CarryWho::Folder, CarryWho::App}) {
        const Trace n = carryTrace(w, false), s = carryTrace(w, true);
        const char *nm = whoName(w);
        CHECK(n.maxLift >= CarryBeat::persona(w).liftQ8 * 9 / 10, "%s: never rose (%d)", nm, n.maxLift);
        CHECK(n.maxYawStep <= MaxYawStep && n.maxLiftStep <= MaxLiftStep && n.maxTiltStep <= MaxTiltStep,
              "%s: a jump in the plain carry (yaw %d, height %d, tip %d per tick)", nm, n.maxYawStep, n.maxLiftStep, n.maxTiltStep);
        if (w == CarryWho::App) {
            CHECK(n.firstYawAfterStep < -40, "app: did not swing against the step first (%d)", n.firstYawAfterStep);
            CHECK(n.maxYawStep1 > 60, "app: no overshoot through front after the step (%d)", n.maxYawStep1);
        } else {
            CHECK(n.firstYawAfterStep > 40, "%s: did not turn into the step (%d)", nm, n.firstYawAfterStep);
            CHECK(n.minYawStep1 >= 0, "%s: turned against the step (%d)", nm, n.minYawStep1);
            CHECK(n.maxYawStep1 >= CarryBeat::persona(w).stepYaw * 3 / 4, "%s: the turn into the step is not readable (%d)", nm, n.maxYawStep1);
        }
        CHECK(n.placeBeat > 0 && s.placeBeat > 0, "%s: no answer to the touch-down (new %d, same %d)", nm, n.placeBeat, s.placeBeat);
        CHECK(s.placeBeat < n.placeBeat, "%s: put back where it was is not the smaller beat (same %d, new %d)", nm, s.placeBeat, n.placeBeat);
        CHECK(n.idleAt > 0 && n.idleAt < 180 + 90 && s.idleAt > 0 && s.idleAt < 180 + 90, "%s: not back at rest in 1.5 s after the set-down (%d, %d)", nm, n.idleAt, s.idleAt);
        std::printf("  %s: rise %d, step turn %d..%d, place beat %d (same spot %d), rest at +%d\n", nm, n.maxLift, n.minYawStep1, n.maxYawStep1, n.placeBeat, s.placeBeat, n.idleAt - 180);
    }
    // Three temperaments, not one with three sizes.
    const Trace c = carryTrace(CarryWho::Case, false), f = carryTrace(CarryWho::Folder, false), a = carryTrace(CarryWho::App, false);
    CHECK(c.maxLift != f.maxLift && f.maxLift != a.maxLift && c.maxYawStep1 != f.maxYawStep1, "the objects carry alike");
}

// The real objects, against their never-carried twins.
static void everyKind(Kind k, int papers, bool same) {
    State a, b; arrive(a, k, 7, papers); arrive(b, k, 7, papers);
    char name[48]; std::snprintf(name, sizeof name, "%s%s %s", k == Kind::Folder ? "folder" : "app", k == Kind::Folder ? (papers ? " with papers" : " (empty)") : "", same ? "same spot" : "new spot");
    const CarryWho who = a.carryWho();
    // The twin ticks in lock step (carryTrace ticks `a` 420 times).
    State bt = b;
    int flicks = 0;
    std::vector<State> states; (void)states;
    // Run the carry on a, with pixel checks along the way.
    bool pixelsMoved = false, keyMoved = false;
    {
        State aa = a, bb = bt;
        aa.carryBeat(CarryEvent::Lift, H);
        for (int t = 0; t < 40; ++t) { aa.tick(1); bb.tick(1); if (t == 14) aa.carryBeat(CarryEvent::Step, 1);
            if (aa.paintKey() != bb.paintKey()) keyMoved = true;
            if (t == 20) { render(aa, px, al); render(bb, px2, al2); pixelsMoved = px != px2 || al != al2;
                // The carry's turn must enter the pose as the family's own turn does.
                State cc = aa; cc.turn += cc.carry.yaw; cc.carry.yaw = 0; cc.look.yaw = 0;
                static std::vector<uint16_t> p3(GameCaseRaster::Pixels); static std::vector<uint8_t> a3(GameCaseRaster::Pixels);
                State dd = aa; dd.look.yaw = 0; render(dd, px, al); render(cc, p3, a3);
                CHECK(px == p3 && al == a3, "%s: the carry's turn does not turn the object the way `turn` does", name); }
        }
    }
    CHECK(pixelsMoved, "%s: the carry did not change a single painted pixel", name);
    CHECK(keyMoved, "%s: the carry never changed the paint key (it would not be repainted)", name);
    const Trace tr = carryTrace(who, same, &a, &flicks);
    for (int t = 0; t < 420; ++t) b.tick(1);
    if (k == Kind::Folder && papers) CHECK(flicks >= 2 * papers, "%s: the papers were not flicked on the lift and the set-down (%d flicks)", name, flicks);
    CHECK(a.carry.idle(), "%s: the carry is not idle 240 ticks after the set-down", name);
    CHECK(samePose(a, b), "%s: the object did not come back to exactly its never-carried pose", name);
    if (k == Kind::Folder && papers) {
        int t = 0; while (t < 900 && !(papersStill(a) && papersStill(b) && a.current().hopWait == b.current().hopWait)) { a.tick(1); b.tick(1); ++t; }
        CHECK(papersStill(a), "%s: the papers never came to rest after the carry", name);
    }
    if (samePose(a, b) && (k != Kind::Folder || !papers || (papersStill(a) && papersStill(b)))) {
        render(a, px, al); render(b, px2, al2);
        CHECK(px == px2 && al == al2, "%s: at rest after the carry the picture differs from the never-carried twin", name);
        if (k != Kind::Folder || !papers) CHECK(a.paintKey() == b.paintKey(), "%s: at rest the paint key differs from the twin", name);
    }
    (void)tr;
}

// 4,000 random carries on the beat alone: bounds every tick, and a step that
// lands mid-reaction moves the object its way on the very next tick.
static uint32_t rng = 12345;
static int roll(int n) { rng = rng * 1664525u + 1013904223u; return int((rng >> 8) % unsigned(n)); }
static void fuzz() {
    int worstYaw = 0, worstLift = 0, worstTilt = 0, lateAnswers = 0, notRest = 0, steps = 0;
    for (int run = 0; run < 4000; ++run) {
        const CarryWho who = CarryWho(roll(3));
        CarryBeat c; int py = 0, pl = 0, pt = 0;
        const int n = 1 + roll(14);
        int t = 0;
        c.beat(CarryEvent::Lift, H, who, true);
        for (int e = 0; e < n + 1; ++e) {
            const int gap = roll(4) == 0 ? roll(3) : roll(40);   // rapid presses too
            for (int g = 0; g < gap; ++g, ++t) {
                c.tick(who, true);
                worstYaw = std::max(worstYaw, std::abs(c.yaw - py)); worstLift = std::max(worstLift, std::abs(c.liftQ8() - pl)); worstTilt = std::max(worstTilt, std::abs(c.tilt - pt));
                py = c.yaw; pl = c.liftQ8(); pt = c.tilt;
            }
            if (e == n) { c.beat(roll(2) ? CarryEvent::Place : CarryEvent::PutBack, H, who, true); break; }
            const int kind = roll(10);
            const int dir = roll(2) ? 1 : -1;
            if (kind < 7) {
                CarryBeat twin = c;
                const CarryPersona &p = CarryBeat::persona(who);
                const int want = p.stepKick ? -dir : dir;
                // Answered: it moves the step's way at once - unless it was already
                // turning that way at full speed, or already held turned that way at
                // least as far as a step turns it (the step then keeps it there).
                const bool already = twin.yawVel * want + p.stepKick >= CarryBeat::MaxYawSpeed || (!p.stepKick && twin.leanTicks > 0 && twin.lean * dir >= p.stepYaw);
                c.beat(CarryEvent::Step, dir, who, true);
                CarryBeat probe = c; probe.tick(who, true); twin.tick(who, true);
                ++steps;
                const int moved = (probe.yaw - twin.yaw) * want;
                // (or the next tick finds it turning that way as fast as it ever turns)
                if (moved < 0 || (moved == 0 && !already && twin.yawVel * want < CarryBeat::MaxYawSpeed)) { if (getenv("CARRY_DEBUG") && lateAnswers < 12) std::printf("    late: who %d dir %d moved %d twin yaw %d v %d\n", int(who), dir, moved, twin.yaw, twin.yawVel); ++lateAnswers; }
            } else if (kind == 7) c.beat(CarryEvent::Bump, dir, who, true);
            else if (kind == 8) c.beat(CarryEvent::Turn, dir, who, true);
            else c.beat(CarryEvent::Home, dir, who, true);
        }
        int rest = -1;
        for (int g = 0; g < 400; ++g) {
            c.tick(who, true);
            worstYaw = std::max(worstYaw, std::abs(c.yaw - py)); worstLift = std::max(worstLift, std::abs(c.liftQ8() - pl)); worstTilt = std::max(worstTilt, std::abs(c.tilt - pt));
            py = c.yaw; pl = c.liftQ8(); pt = c.tilt;
            if (c.idle()) { rest = g; break; }
        }
        if (rest < 0 || rest > 150) ++notRest;
    }
    std::printf("  4000 carries: worst per tick yaw %d, height %d, tip %d; %d steps, %d not answered on the next tick; %d not at rest in 2.5 s\n",
                worstYaw, worstLift, worstTilt, steps, lateAnswers, notRest);
    CHECK(worstYaw <= MaxYawStep && worstLift <= MaxLiftStep && worstTilt <= MaxTiltStep, "a random carry jumped (yaw %d, height %d, tip %d)", worstYaw, worstLift, worstTilt);
    CHECK(lateAnswers == 0, "%d steps were not answered on the next tick", lateAnswers);
    CHECK(notRest == 0, "%d random carries did not come to rest", notRest);
}

static void transitions() {
    // Entered while carried (a quick A after the drop).
    {
        State a; arrive(a, Kind::Folder, 3, 3);
        a.carryBeat(CarryEvent::Lift, H);
        for (int t = 0; t < 10; ++t) a.tick(1);
        a.commit(Action::Enter, 3);
        CHECK(!a.carryBeat(CarryEvent::Step, 1), "a step was taken by a folder being entered");
        int prevY = a.carry.yaw, prevL = a.carry.liftQ8(), worst = 0;
        bool heldAfter = false;
        for (int t = 0; t < 120; ++t) { a.tick(1); worst = std::max({worst, std::abs(a.carry.yaw - prevY), std::abs(a.carry.liftQ8() - prevL)}); prevY = a.carry.yaw; prevL = a.carry.liftQ8(); if (a.carry.held) heldAfter = true; }
        CHECK(!heldAfter, "the carry held on through an Enter");
        CHECK(worst <= MaxLiftStep, "letting go for an Enter jumped %d", worst);
        CHECK(a.carry.idle(), "the carry did not settle during the Enter");
    }
    // Replaced (the player moves on after the drop, mid-reaction).
    {
        State a; arrive(a, Kind::App, 5, 0);
        a.carryBeat(CarryEvent::Lift, H);
        for (int t = 0; t < 30; ++t) a.tick(1);
        a.carryBeat(CarryEvent::Place, H);
        for (int t = 0; t < 12; ++t) a.tick(1);
        a.select(Kind::App, 6, sourceFor(Kind::App), false);
        int idleAt = -1, swapAt = -1, prevL = a.carry.liftQ8(), worst = 0;
        for (int t = 0; t < 200; ++t) { a.tick(1); worst = std::max(worst, std::abs(a.carry.liftQ8() - prevL)); prevL = a.carry.liftQ8();
            if (idleAt < 0 && a.carry.idle()) idleAt = t; if (swapAt < 0 && a.current().id == 6) swapAt = t; }
        CHECK(worst <= MaxLiftStep, "a replaced object's carry jumped %d", worst);
        CHECK(idleAt >= 0 && (swapAt < 0 || idleAt <= swapAt), "the carry was still moving when the next object took the stage (idle %d, swap %d)", idleAt, swapAt);
    }
    // Reset (another owner takes the top screen).
    { State a; arrive(a, Kind::Folder, 4, 0); a.carryBeat(CarryEvent::Lift, H); a.tick(1); a.reset(); CHECK(a.carry.idle(), "reset() kept the carry"); }
}

static void quiet() {
    State a; arrive(a, Kind::App, 2, 0);
    CHECK(a.quietFor(30), "an app at rest is not quiet");
    a.carryBeat(CarryEvent::Lift, H);
    int loud = 0; for (int t = 0; t < 40; ++t) { a.tick(1); if (!a.quietFor(30)) ++loud; }
    CHECK(loud == 40, "quietFor() said quiet during a carry (%d of 40 ticks loud)", loud);
}

static void back() {
    State a, b; arrive(a, Kind::Back, 9, 0); arrive(b, Kind::Back, 9, 0);
    CHECK(!a.carryBeat(CarryEvent::Lift, H), "Back took a lift (it is never lifted)");
    CHECK(a.carryBeat(CarryEvent::Refuse, 0), "Back refused its own \"no\"");
    int minX = 0, maxX = 0; bool keyMoved = false;
    for (int t = 0; t < 60; ++t) { a.tick(1); b.tick(1); minX = std::min(minX, a.carry.placeX()); maxX = std::max(maxX, a.carry.placeX()); if (a.paintKey() != b.paintKey()) keyMoved = true; }
    CHECK(minX <= -1 && maxX >= 1, "Back's \"no\" did not shake both ways (%d..%d px)", minX, maxX);
    CHECK(maxX <= 3 && minX >= -3, "Back's \"no\" leans further than its look (%d..%d px)", minX, maxX);
    CHECK(!keyMoved, "Back's \"no\" changed its picture key (it must be re-placed, never re-rendered)");
    CHECK(a.carry.idle() && a.carry.placeX() == 0, "Back's \"no\" did not come back to rest");
}

// A carried folder's papers riffle at each step, one after another the way it
// moved (2026-09-25: "a folder's cards to reshuffle dynamically").
static void riffle() {
    for (int dir : {1, -1}) {
        State a; arrive(a, Kind::Folder, 3, 3);
        a.carryBeat(CarryEvent::Lift, H);
        for (int t = 0; t < 60; ++t) a.tick(1);
        CHECK(a.carryBeat(CarryEvent::Step, dir), "riffle: the folder refused a step");
        int firstAt[3] = {-1, -1, -1};
        for (int t = 0; t < 20; ++t) {
            int before[3]; for (int i = 0; i < 3; ++i) before[i] = a.current().sheetLiftVel[i];
            a.tick(1);
            for (int i = 0; i < 3; ++i) if (firstAt[i] < 0 && a.current().sheetLiftVel[i] > before[i] + 200) firstAt[i] = t;
        }
        const int f = dir > 0 ? 0 : 2, l = dir > 0 ? 2 : 0;
        CHECK(firstAt[0] >= 0 && firstAt[1] >= 0 && firstAt[2] >= 0, "riffle: a step did not flick every paper (%d %d %d)", firstAt[0], firstAt[1], firstAt[2]);
        CHECK(firstAt[f] < firstAt[1] && firstAt[1] < firstAt[l], "riffle: the papers did not go one after another the way it moved (dir %d: %d %d %d)", dir, firstAt[0], firstAt[1], firstAt[2]);
        CHECK(firstAt[f] <= 2, "riffle: the first paper went %d ticks after the step", firstAt[f]);
        std::printf("  riffle %+d: papers flicked at ticks %d %d %d after the step\n", dir, firstAt[0], firstAt[1], firstAt[2]);
    }
    // Only the folder riffles: it is the folder's parameter, not a code path.
    CHECK(CarryBeat::persona(CarryWho::Folder).stepRiffle > 0 && !CarryBeat::persona(CarryWho::Case).stepRiffle && !CarryBeat::persona(CarryWho::App).stepRiffle,
          "riffle: not the folder's own parameter");
}

// The card fan, VBlank by VBlank as graphics.cpp ticks it.
static void cards() {
    NavCarryMotion::CardFan f; NavCarryMotion::Glide row;
    int prev[2][2] = {{0, 0}, {0, 0}}, worst = 0;
    auto step = [&](bool held, int land) {
        NavCarryMotion::fanTick(f, held, row.v, land);
        for (int k = 1; k <= 2; ++k) {
            worst = std::max({worst, std::abs(NavCarryMotion::fanX(f, k) - prev[k - 1][0]), std::abs(NavCarryMotion::fanY(f, k) - prev[k - 1][1])});
            prev[k - 1][0] = NavCarryMotion::fanX(f, k); prev[k - 1][1] = NavCarryMotion::fanY(f, k);
        }
    };
    for (int t = 0; t < 40; ++t) step(true, -1);
    CHECK(NavCarryMotion::fanX(f, 1) == 1 && NavCarryMotion::fanX(f, 2) == 2 && NavCarryMotion::fanY(f, 2) < 0, "held, the cards are not fanned a pixel a card (%d, %d)", NavCarryMotion::fanX(f, 1), NavCarryMotion::fanX(f, 2));
    int minBack = 99, maxBack = -99;
    for (int s = 0; s < 2; ++s) {
        const int target = (s + 1) * 76 * 256;
        for (int t = 0; t < 30; ++t) { NavCarryMotion::glide(row, target, NavCarryMotion::StepShape); step(true, -1);
            minBack = std::min(minBack, NavCarryMotion::fanX(f, 2)); maxBack = std::max(maxBack, NavCarryMotion::fanX(f, 2)); }
    }
    CHECK(minBack < 2, "the cards did not trail a step (back card %d..%d)", minBack, maxBack);
    CHECK(maxBack > 2, "the cards did not swing back through after a step (back card %d..%d)", minBack, maxBack);
    int firstHome[2] = {-1, -1};
    const int still = NavCarryMotion::stillFrom(H);
    const int backHeld = NavCarryMotion::fanX(f, 2);
    for (int a = 0; a <= still; ++a) {
        step(false, a);
        if (a == 1) CHECK(NavCarryMotion::fanX(f, 2) == backHeld, "the back card closed up with the front one, not after it (%d -> %d)", backHeld, NavCarryMotion::fanX(f, 2));
        for (int k = 0; k < 2; ++k) if (firstHome[k] < 0 && NavCarryMotion::fanX(f, k + 1) == 0 && NavCarryMotion::fanY(f, k + 1) == 0) firstHome[k] = a;
    }
    CHECK(firstHome[0] >= 0 && firstHome[1] >= 0 && firstHome[0] < firstHome[1], "the cards did not close up one at a time, the front one first (%d, %d)", firstHome[0], firstHome[1]);
    CHECK(NavCarryMotion::fanAtRest(f), "the cards are not exactly stacked by the landing's last drawn tick (%d)", still);
    CHECK(worst <= 1, "a card moved %d px in one tick", worst);
    std::printf("  cards: fanned 1/2 px, back card %d..%d px through the steps, stacked again at landing ticks %d and %d of %d\n", minBack, maxBack, firstHome[0], firstHome[1], still);
}

int main() {
    for (int i = 0; i < 512; ++i) { art[i] = uint8_t(i * 37 + 11); for (int j = 0; j < 3; ++j) icons[j][i] = uint8_t(i * (13 + j * 7) + j); }
    for (int i = 0; i < 16; ++i) { artPal[i] = uint16_t(0x8000 | (i * 2) | (i << 5) | ((31 - i) << 10)); for (int j = 0; j < 3; ++j) pals[j][i] = uint16_t(0x8000 | ((i + j * 5) & 31) | ((i * 3 & 31) << 5)); }
    std::printf("personality\n"); personality();
    std::printf("every kind\n");
    for (int same = 0; same < 2; ++same) { everyKind(Kind::Folder, 3, same); everyKind(Kind::Folder, 0, same); everyKind(Kind::App, 0, same); }
    std::printf("no jump, at once\n"); fuzz();
    std::printf("transitions\n"); transitions();
    std::printf("quiet\n"); quiet();
    std::printf("Back\n"); back();
    std::printf("riffle\n"); riffle();
    std::printf("cards\n"); cards();
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""



# The REAL gameCase.cpp on the host, with case_power_tap's platform stubs (the
# harness that power_tap_states_test.py uses): a game's case on show with
# previews on, the key that lifts releasing the preview (which forgets that the
# game has none), the carry, the set-down, the preview answering again.
CASE_PROGRAM = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "nds.h"
#include "graphics/ThemeTextures.h"
#include "common/twlmenusettings.h"
volatile u32 vblankCount = 1000;
bool ThemeTextures::locked = false;
static ThemeTextures theTex;
ThemeTextures &tex() { return theTex; }
static HostSettings theSettings;
HostSettings &ms() { return theSettings; }
char gameTid[40][5]; bool isTwlm[40]; int bnrRomType[41]; bool isHomebrew[41]; bool isValid[40]; bool isDirectory[40];
static bool hostFallback = true;
bool navLibraryEnabled() { return true; }
bool navLibraryCaseArt() { return true; }
void navLogNote(const char *) {}
bool navTrace(void) { return false; }
u32 navTicks(void) { return 0; }
u32 navTicksToUs(u32) { return 0; }
bool clipFadeWaits() { return false; }   // no clip becomes the front of a box here
void clipFadeNoBox(bool) {}
bool gamePreviewCaseFallback() { return hostFallback; }
bool gamePreviewOwnsTopScreen(void) { return false; }
bool gamePreviewLeaving() { return false; }   // no clip's last picture stands in these scenes
bool gamePreviewBusy(void) { return false; }
bool gameSfxPriming(void) { return false; }
bool cardRunBusy(void) { return false; }
bool navHeldMoves() { return false; }
#include "navObjectScene.h"
bool navObjectTick(int, u16 *, u8 *) { return false; }
bool navObjectOnStage() { return false; }
bool navObjectFolderOpens() { return false; }
bool navObjectFolderWanted() { return false; }
bool navObjectFolderBrings() { return false; }
bool navObjectWanted() { return false; }
void navObjectReset() {}
void navObjectTaken() {}
void navObjectRepaint() {}
bool navTransitionActive() { return false; }
bool navTransitionHolding() { return false; }
void navObjectRelease() {}
#include "gameCaseHost.h"
#include "gameCase.cpp"
#include "rowCoversHost.h"
static u16 cover[128 * 128];
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)
int main() {
    for (int i = 0; i < 128 * 128; ++i) cover[i] = u16(0x8000 | (i * 7 & 0x7fff));
    ms().gamePreview = true;
    ms().cursorPosition[0] = 3;
    memcpy(gameTid[3], "NOCE", 5); isValid[3] = true; bnrRomType[3] = 0;
    gameCaseFront(cover, nullptr, 128, 128); boxArtLoaded = true;
    for (int t = 0; t < 30; ++t) { ++vblankCount; gameCaseTick(); }
    current.flags |= 2;   // front and back, as a case's own art is (flags=3 on the rig)
    for (int t = 0; t < 210; ++t) { ++vblankCount; gameCaseTick(); }
    CHECK(current.id[0] && scale == 4096, "the case is not on show before the lift");
    // X: Browse releases the preview first (fileBrowse.cpp releasePresentation).
    hostFallback = false;
    CHECK(gameCaseCarryBeat(int(NavObject::CarryEvent::Lift), 82), "the case refused the lift");
    int prevYaw = (yaw + carryBeat.yaw) & 32767, prevLift = carryBeat.liftQ8(), worstYaw = 0, worstLift = 0, gone = 0, maxLift = 0;
    auto tick = [&](int n) {
        for (int t = 0; t < n; ++t) {
            ++vblankCount; gameCaseTick();
            if (!current.id[0] || scale != 4096) ++gone;
            const int y = (yaw + carryBeat.yaw) & 32767;
            worstYaw = std::max(worstYaw, std::abs(((y - prevYaw + 16384) & 32767) - 16384)); prevYaw = y;
            worstLift = std::max(worstLift, std::abs(carryBeat.liftQ8() - prevLift)); prevLift = carryBeat.liftQ8();
            maxLift = std::max(maxLift, carryBeat.liftQ8());
        }
    };
    tick(160);
    CHECK(motionAge % GameCaseAutoMotion::Period == 0, "held, the case did not come round to its front (phase %u)", motionAge % GameCaseAutoMotion::Period);
    for (int s = 0; s < 4; ++s) { gameCaseCarryBeat(int(NavObject::CarryEvent::Step), s < 2 ? 1 : -1); tick(20); }
    gameCaseCarryBeat(int(NavObject::CarryEvent::Place), 82);
    tick(40);
    hostFallback = true;   // the preview answers for the game again
    tick(120);
    CHECK(gone == 0, "the case left the stage on %d ticks of the carry", gone);
    CHECK(maxLift >= 1400, "the case never rose (%d)", maxLift);
    CHECK(worstYaw <= GameCaseAutoMotion::TurnTop && worstLift <= 520, "the case jumped (turn %d, height %d per tick)", worstYaw, worstLift);
    CHECK(carryBeat.idle() && !carryKept, "the case's carry did not end (idle %d, kept %d)", int(carryBeat.idle()), int(carryKept));
    // Moved on after a carry: the case goes, and nothing of the carry stays.
    gameCaseCarryBeat(int(NavObject::CarryEvent::Lift), 82); tick(5); gameCaseLeave(); tick(80);
    CHECK(!carryKept && carryBeat.idle() && !current.id[0], "a case let go mid-carry kept the carry (kept %d)", int(carryKept));
    std::printf("  the case: on show every tick of the carry, rose %d, turn/height steps %d/%d per tick, held square at its front\n", maxLift, worstYaw, worstLift);
    // Lifted at every point of its spin: on round the way it spins to its front
    // (squaring up only just past it), never a jolt, then held there.
    int backwards = 0, slow = 0, jolts = 0, fastest = 0, worstJolt = 0, squared = 0, tail = 0;
#if CASE_BODY
    // The body turns by its own clock (caseMove.h): it stands and sways, goes round to its back, stands, goes on round. Lifted at
    // every ninth refresh of that. A spring brings it: it may settle by a degree or two at its front, never swing back.
    int lifts = 0, latest = 0, settled = 0; float most = 0; bool wentOn = false, fromBack = false;
    for (int at = 30; at < 30 + 2 * CaseMove::TurnAfter; at += 9, ++lifts) {
        gameCaseLeave(); tick(40); hostFallback = true;
        gameCaseFront(cover, nullptr, 128, 128); boxArtLoaded = true; tick(20); current.flags |= 2;
        CHECK(current.id[0] && scale == 4096, "refresh %d: the case is not back on show", at);
        body = CaseMove::Body{}; bodyYaw = yaw = CaseMove::units(body.yaw()) & 32767; int before = yaw;
        for (int t = 0; t < at; ++t) { before = yaw; ++vblankCount; gameCaseTick(); }
        const float turned = body.turn.x, left = body.goal - turned; const bool on = body.goal > 0 && (turned > 12 || left > 3);
        wentOn |= on && turned > 20 && turned < 160; fromBack |= on && fabsf(turned - 180) < 2;
        hostFallback = false; gameCaseCarryBeat(int(NavObject::CarryEvent::Lift), 82);
        int prev = yaw, prevV = ((yaw - before + 16384) & 32767) - 16384, front = -1, last = 0; float gone = 0, high = 0, back = 0;
        for (int t = 1; t <= 260; ++t) {
            ++vblankCount; gameCaseTick();
            const int v = ((yaw - prev + 16384) & 32767) - 16384; prev = yaw; gone += v * (360 / 32768.f); high = std::max(high, gone); back = std::max(back, high - gone);
            fastest = std::max(fastest, std::abs(v)); if (std::abs(v - prevV) > 60) ++jolts; worstJolt = std::max(worstJolt, std::abs(v - prevV)); prevV = v;
            if (front < 0 && fabsf(body.turn.x) < 1 && std::abs(v) < 16) front = t;
            if (v) last = t;
        }
        if (on) { most = std::max(most, back); if (back > 3) ++backwards; }
        else if (fabsf(gone) < 20) squared = 1;
        if (front < 0 || front > 145) ++slow; latest = std::max(latest, front);
        settled = std::max(settled, last - front); if (last - front > 60) ++tail;
        const int off = ((yaw - CaseMove::units(CaseMove::Yaw) + 16384) & 32767) - 16384;
        CHECK(std::abs(off) <= 2, "lifted at refresh %d the case stands %d units off its front", at, off);
        gameCaseCarryBeat(int(NavObject::CarryEvent::Place), 82); tick(60);
    }
    CHECK(wentOn && fromBack, "no lift was tried in the middle of its turn and from its back");
    CHECK(backwards == 0, "a lifted case turned back against its spin (%d lifts, most %.0f degrees)", backwards, most);
    CHECK(squared, "a case lifted at its front did not stay there");
    CHECK(tail == 0, "the case creeps on after it came round (%d lifts, up to %d ticks, each a re-render)", tail, settled);
    CHECK(slow == 0, "a lifted case was not at its front within 145 ticks (%d lifts)", slow);
    CHECK(fastest <= 560 && jolts == 0, "the come-round jolts (fastest %d a tick, %d changes of speed over 60, worst %d)", fastest, jolts, worstJolt);
    std::printf("  the case: lifted at %d moments of its turning, never swung back (settles by %.1f degrees), fastest %d a tick, worst change %d, at its front after %d, quite still %d later\n", lifts, most, fastest, worstJolt, latest, settled);
#else
    for (int ph = 0; ph < GameCaseAutoMotion::Period; ph += 9) {
        gameCaseLeave(); tick(40); hostFallback = true;
        gameCaseFront(cover, nullptr, 128, 128); boxArtLoaded = true; tick(20); current.flags |= 2;
        CHECK(current.id[0] && scale == 4096, "phase %d: the case is not back on show", ph);
        motionAge = u32(ph); for (int t = 0; t < 40; ++t) { ++vblankCount; gameCaseTick(); }   // idling there, its turn caught up
        // Its idle speed as it is lifted: the first tick of the come-round is
        // measured against it too.
        const int idleFrom = yaw; ++vblankCount; gameCaseTick();
        const int from = int(motionAge % GameCaseAutoMotion::Period);
        hostFallback = false;
        gameCaseCarryBeat(int(NavObject::CarryEvent::Lift), 82);
        int prev = yaw, prevV = ((yaw - idleFrom + 16384) & 32767) - 16384, front = -1;
        bool turning = false;   // the short way: moving back to its front (it may brake its spin first)
        for (int t = 0; t < 180; ++t) {
            ++vblankCount; gameCaseTick();
            const int v = ((yaw - prev + 16384) & 32767) - 16384; prev = yaw;
            // The rule is the header's one constant (ComeRoundOnward: on round, or the
            // short way); either way, once it turns it never turns against that way.
            if (from > GameCaseAutoMotion::ShortWayZone && v < 0) ++backwards;
            if (from <= GameCaseAutoMotion::ShortWayZone && from > 0 && v > 0 && (turning || GameCaseAutoMotion::ComeRoundOnward)) ++backwards;
            if (from <= GameCaseAutoMotion::ShortWayZone && from > 0 && v < 0) squared = 1, turning = true;
            fastest = std::max(fastest, std::abs(v));
            if (std::abs(v - prevV) > 60) ++jolts;   // two thirds of a degree a tick of change in its turning speed
            worstJolt = std::max(worstJolt, std::abs(v - prevV));
            prevV = v;
            if (front >= 0 && v) ++tail;   // at its front it is still: no sub-degree tail re-rendered a tick
            if (front < 0 && motionAge % GameCaseAutoMotion::Period == 0 && std::abs(v) < 16) front = t;
        }
        if (front < 0 || front > 120) ++slow;   // a whole turn at the box's speed, ramps included
        gameCaseCarryBeat(int(NavObject::CarryEvent::Place), 82); tick(60);
    }
    CHECK(backwards == 0, "a lifted case turned back against its spin (%d ticks)", backwards);
    CHECK(squared, "a case lifted just past its front did not square up the short way");
    CHECK(tail == 0, "the case creeps on after it came round (%d ticks of sub-degree turn, each a re-render)", tail);
    CHECK(slow == 0, "a lifted case was not at its front within 120 ticks (%d lifts)", slow);
    CHECK(fastest <= GameCaseAutoMotion::TurnTop && jolts == 0, "the come-round jolts (fastest %d a tick, %d changes of speed over 60, worst %d)", fastest, jolts, worstJolt);
    std::printf("  the case of before: lifted at 60 points of its spin, never turned back, fastest %d a tick, worst change %d\n", fastest, worstJolt);
#endif
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""


def body(src, head):
    at = src.find(head)
    if at < 0:
        return ""
    depth, i = 0, src.find("{", at)
    while i < len(src):
        depth += src[i] == "{"; depth -= src[i] == "}"
        if depth == 0:
            return src[at:i + 1]
        i += 1
    return src[at:]


def wiring(arm9):
    fails = []
    fb = (arm9 / "source" / "fileBrowse.cpp").read_text()
    mc = body(fb, "void moveCursor(bool right, const std::vector<DirEntry> &dirContents")
    if not re.search(r"if \(!carryStep && \(jumpTo >= 0 \|\| !gameCaseRides\(right \? 1 : -1\)\)\) \{\s*gameCaseLeaveNow\(\);[^\n]*\n\s*gameCaseLeave\(true, right \? 1 : -1\);\s*\}", mc) or mc.count("gameCaseLeave(") != 1:
        fails.append("moveCursor: a carry step must not let the case go (the top screen is the thing in the hand)")
    if "if (!navCanSwap) { if (!carryStep) navObjectRelease(); }" not in mc:
        fails.append("moveCursor: a carry step must not release the object")
    if "if (!navSwapped && boxArtLoaded && !carryStep)" not in mc:
        fails.append("moveCursor: a carry step must not clear the art")
    cr = body(fb, "auto carryRun = [&](bool byTouch, bool byOwner) -> CarryEnd {")
    for hook in ("navCarryTopBeat(NavObject::CarryEvent::Lift, liftTop)", "navCarryTopBeat(NavObject::CarryEvent::Step, dir)",
                 "navCarryTopBeat(NavObject::CarryEvent::Bump, dir)", "navCarryTopBeat(NavObject::CarryEvent::Turn, m.dir)",
                 "navCarryTopBeat(NavObject::CarryEvent::Home,", "navCarryTopBeat(beat, movingAppYpos)",
                 "lower(NavObject::CarryEvent::Place, NavFx::Beat::Land, overAside.empty())", "lower(NavObject::CarryEvent::PutBack",
                 "lower(placed ? NavObject::CarryEvent::Place : NavObject::CarryEvent::PutBack, NavFx::Beat::Land, false, placed ? into : -1)"):
        if hook not in cr:
            fails.append(f"carryRun: the beat is not fired at its hook ({hook})")
    for m in re.finditer(r"while\s*\(([^;{]*)\)", cr):
        if re.search(r"navCarryTopBeat|CarryBeat|carryBeat|gameCaseLooking|navObjectLooking|navObjectQuietFor", m.group(1)):
            fails.append("carryRun waits on the top screen's reaction: " + m.group(0))
    if "gameCaseYield = navCarryYieldsTop;" not in body(fb, "static void navCarryBegan(bool byOwner) {") \
            or "gameCaseYield = nullptr;" not in body(fb, "static void navCarryEnded() {") \
            or "static bool navCarryYieldsTop() { return navInputPending(); }" not in fb:
        fails.append("a carry must hand the top screen's paint over to a waiting arrow for its whole length")
    if not re.search(r"void gameCaseTick\(\) \{(?:\s*//[^\n]*|\s*#[^\n]*|\s*if \(Sways::alone \? navBurstRuns\(\) : navBurstTick\(\)\) return;[^\n]*|\s*if \(!Sways::alone && handWaits[^\n]*|\s*if \(!Sways::alone\) (?:Sways::ends|RowCovers::polls)\(\);)*\s*if \(gameCaseYield && gameCaseYield\(\)\) return;", (arm9 / "source" / "gameCase.cpp").read_text()):
        fails.append("gameCaseTick() must yield when the carry says so, before it draws: only a burst, and a game lifted in one, come first")
    if "navCarryTopBeat(NavObject::CarryEvent::Refuse)" not in fb:
        fails.append("the refused Back tile must shake its object's \"no\"")
    gc = (arm9 / "source" / "gameCase.cpp").read_text()
    if gc.count("NavObject::CarryBeat carryBeat;") != 1:
        fails.append("gameCase.cpp must hold exactly one CarryBeat")
    if not re.search(r"look\.tick\(caseCanLook\(\)\);\s*carryBeat\.tick\(NavObject::CarryWho::Case, caseCarryCanAct\(\)\);", gc):
        fails.append("the case's carry must tick once per elapsed tick, beside the look")
    for need in ("(lookOnCase ? carryBeat.yaw : 0)", "(lookOnCase ? carryBeat.liftQ8() : 0)", "(lookOnCase ? carryBeat.tilt : 0)"):
        if need not in gc:
            fails.append(f"the closed case's pose must take the carry ({need})")
    for reset in ("look = NavObject::Look{};   // a new case: nothing of the old look carries over\n    carryBeat = NavObject::CarryBeat{};",
                  "if (!current.id[0]) carryBeat = NavObject::CarryBeat{};"):
        if reset not in gc:
            fails.append("the case's carry must end with the case")
    if "wanted = false; selectedVb = vblankCount; carryKept = false;" not in gc or "details || asksDetails || carryKept ||" not in gc:
        fails.append("the case must be kept on show through the carry, and let go when it leaves")
    gr = (arm9 / "source" / "graphics" / "graphics.cpp").read_text()
    if "NavCarryMotion::fanTick(carryFan, !carryLanding, carryRow.v, carryLanding ? int(vblankCount - carryLandStart) : -1);" not in gr:
        fails.append("graphics.cpp must tick the carried folder's cards once a VBlank")
    # Every beat of a carry the object holds is taken however long ago it was
    # last drawn (a 4-frame main-loop stall dropped a step's turn and riffle).
    sc = (arm9 / "source" / "navObjectScene.cpp").read_text()
    if "(e != NavObject::CarryEvent::Lift && e != NavObject::CarryEvent::Refuse && state.carry.held)" not in body(sc, "bool navObjectCarryBeat(int event, int arg) {"):
        fails.append("a carried object must take every beat of its carry, drawn lately or not")
    # A finished file operation moves the selection in place (navFileOpsPublish, by navRowInPlace):
    # a case the carry kept must let go when the selection is no longer its entry
    # (it stayed over the folder a drop had made: rig, v59e41 + this lane).
    pub = body(fb, "static int navRowInPlace(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents, std::vector<DirEntry> now, int selected, bool fileWork = false, int slide = 0) {")
    if "navRowInPlace(" not in body(fb, "static void navFileOpsPublish(SwitchState scrn, std::vector<std::vector<DirEntry>> &contents) {") \
            or "if (!navBurstAbove() && !renamed && (row.empty() || (oldIndex < (int)before.size() && !same(row[selected], before[oldIndex])))) gameCaseLeave();" not in pub \
            or pub.find("gameCaseLeave();") > pub.find("boxArtLoaded = false;"):
        fails.append("a file operation's in-place publish must let a carried case go when the selection moved")
    if "NavCarryMotion::fanX(carryFan, k)" not in gr or "NavCarryMotion::fanY(carryFan, k)" not in gr:
        fails.append("the raised folder tile's cards must be drawn where the fan puts them")
    return fails


NEGATIVE = [
    # (file, old, new, what must fail)
    ("fileBrowse.cpp", "if (!carryStep && (jumpTo >= 0 || !gameCaseRides(right ? 1 : -1))) {", "if (jumpTo >= 0 || !gameCaseRides(right ? 1 : -1)) {", "wiring: the case let go on a step"),
    ("fileBrowse.cpp", "if (!navSwapped && boxArtLoaded && !carryStep)", "if (!navSwapped && boxArtLoaded)", "wiring: the art cleared on a step"),
    ("navObjectCarry.h", "    {  1024,   0,  260,  5, 10,   700,   7,", "    {  1024,   0,  260,  5, 10,     0,   7,", "personality: a folder that does not turn into a step"),
    ("navObjectCarry.h", "    {  1280, 260,    0,  7,  3,     0,   0,  560,", "    {  1280, 260,    0,  7,  3,   560,   6,    0,", "personality: a plaque that leads instead of swinging"),
    ("navObjectCarry.h", "contactNew = e == CarryEvent::Place;", "contactNew = true;", "personality: same spot as big as a new one"),
    ("navObjectCarry.h", "        if (std::abs(goal - x) < 12 && std::abs(v) < 8) { x = goal; v = 0; }\n", "", "rest: a spring that never snaps home"),
    ("navObjectCarry.h", "MaxYawSpeed = 360, MaxBobSpeed = 240;", "MaxYawSpeed = 3600, MaxBobSpeed = 2400;", "no jump: no bound on its speed"),
    ("navObjectCarry.h", "        if (!canAct) { held = false; leanTicks = 0; shrug = 0; refuse = 0; paperCue = PaperNone; }\n", "", "transitions: holding on through an Enter"),
    ("navObjectCarry.h", "            yawVel -= dir * p.stepKick;\n", "            yawVel -= dir * p.stepKick; if (leanTicks > 2) { leanTicks = 0; yaw = 0; yawVel = 0; return true; }\n", "at once: a step that restarts"),
    ("navObjectMotion.h", "        if (!carry.idle()) return false;\n", "", "quiet"),
    ("navObjectMotion.h", "        if (current().kind != Kind::Back) { k ^= uint32_t(carry.yaw + 16384) * 2860486313u;", "        if (false) { k ^= uint32_t(carry.yaw + 16384) * 2860486313u;", "every kind: the key misses the carry"),
    ("navObjectMotion.h", "BodyMotion bm = bodyMotion(t, st.turn + st.look.yaw + st.carry.yaw,", "BodyMotion bm = bodyMotion(t, st.turn + st.look.yaw,", "every kind: the pose misses the turn"),
    ("navCarryMotion.h", "if (landAge >= 0) out = landAge < FanRestackGap * k;", "if (landAge >= 0) out = false;", "cards: all at once"),
    ("navCarryMotion.h", "constexpr int FanSpreadX = 256, FanSpreadY = 160;", "constexpr int FanSpreadX = 0, FanSpreadY = 0;", "cards: no fan"),
    ("gameCase.cpp", "(details || asksDetails || carryKept || rowCase || heldShown[0] ||", "(details || asksDetails || rowCase || heldShown[0] ||", "the case: dropped when the lift releases the preview"),
    ("gameCase.cpp", "            if (!carryBeat.held) { ++motionAge; comeRound = {}; }\n", "            if (true) { ++motionAge; comeRound = {}; }\n", "the case: spins on in the hand"),
    ("navObjectCarry.h", " 120,    0,  520 },  // Folder", " 120,    0,    0 },  // Folder", "riffle: a step that does not riffle the papers"),
    ("navObjectMotion.h", "const int order = carry.paperDir > 0 ? ci : n - 1 - ci;", "const int order = ci;", "riffle: always the same way round"),
    ("gameCaseAutoMotion.h", "    const int goal = curve(c.dir > 0 ? Period : 0, sine);\n", "    const int goal = curve(c.dir > 0 ? Period / 2 : 0, sine);\n",
     "the case: held at its back"),
    ("caseMove.h", "if (goal > 0 && a > 0 && (a > 12 || left > 3)) a -= 360;", "", "the case: its body swings back the short way"),
    ("caseMove.h", "        if (front) {\n", "        if (false) {\n", "the case: its body turns on by itself in the hand"),
    ("caseMove.h", "if (fabsf(turn.x) < .3f && fabsf(turn.v) < .04f) turn = {0, 0};", "", "the case: its body creeps on at its front"),
    ("caseMove.h", "turn.to(std::min(goal, turn.x + (front ? 130 : 180)), .0042f, .105f);", "turn.to(goal, .0042f, .105f);", "the case: its body whirls when it has a long way to go"),
    ("gameCaseAutoMotion.h", "        c.dir = p <= ShortWayZone ? -1 : 1;", "        c.dir = p <= Period / 2 ? -1 : 1;", "the case: back the short way against its spin"),
    ("gameCaseAutoMotion.h", "    c.speed += dv > TurnAccel ? TurnAccel : dv < -2 * TurnBrake ? -2 * TurnBrake : dv;", "    c.speed = want;", "the case: a come-round with no ramp (a jolt)"),
    ("gameCase.cpp", "            if (comeRound.on) yaw = comeRound.pos;\n            else yaw += delta / 4;", "            if (comeRound.on) yaw += (((comeRound.pos - yaw + 16384) & 32767) - 16384) / 4;\n            else yaw += delta / 4;",
     "the case: eased after its come-round (a creeping tail)"),
    ("gameCase.cpp", "    if (gameCaseYield && gameCaseYield()) return;\n", "", "wiring: the top screen's paint holds a waiting step back"),
    ("navObjectScene.cpp", "(e != NavObject::CarryEvent::Lift && e != NavObject::CarryEvent::Refuse && state.carry.held)",
     "((e == NavObject::CarryEvent::Place || e == NavObject::CarryEvent::PutBack) && state.carry.held)", "wiring: a step dropped by a main-loop stall"),
    ("fileBrowse.cpp", "!same(row[selected], before[oldIndex])))) gameCaseLeave();", "!same(row[selected], before[oldIndex])))) (void)0;",
     "wiring: a carried case kept over the folder a file operation made"),
]


KIT = HERE / "case_power_tap"
UNI = HERE.parent.parent / "universal" / "include"


def run_program(arm9):
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w",
                             "-I", str(arm9 / "source"), "-I", str(arm9 / "include"), "-o", str(exe), str(cpp)],
                            capture_output=True, text=True)
        if cc.returncode:
            return 2, (cc.stdout + cc.stderr)[:4000]
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=600)
        out, rc = r.stdout + r.stderr, r.returncode
        # The case: its own translation unit, the stubs found before the platform.
        d = pathlib.Path(td) / "case"
        shutil.copytree(KIT / "stubs", d)
        shutil.copy(arm9 / "source" / "gameCase.cpp", d / "gameCase.cpp")
        (d / "h.cpp").write_text(CASE_PROGRAM)
        for new in (1, 0):   # the body that is built (caseSwitch.h), and the case of before
            exe = d / f"h{new}"
            cc = subprocess.run(["c++", "-std=c++17", "-O2", "-w", "-DMENU_POWER_TAP_REPLY=1", f"-DCASE_BODY={new}", "-I", str(d), "-I", str(arm9 / "source"),
                                 "-I", str(arm9 / "include"), "-I", str(UNI), "-o", str(exe), str(d / "h.cpp")], capture_output=True, text=True)
            if cc.returncode:
                return 2, out + f"the case harness does not build (CASE_BODY={new}):\n" + cc.stderr[:4000]
            r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=600)
            out += f"the case (the real gameCase.cpp, {'its body' if new else 'as before, behind the switch'})\n" + r.stdout + r.stderr
            rc = rc or r.returncode
        return rc, out


def negative_controls():
    bad = 0
    for fname, old, new, what in NEGATIVE:
        with tempfile.TemporaryDirectory() as td:
            copy = pathlib.Path(td) / "arm9"
            shutil.copytree(ARM9 / "source", copy / "source", ignore=shutil.ignore_patterns("*.o", "*.d"))
            shutil.copytree(ARM9 / "include", copy / "include")
            f = copy / "source" / fname
            text = f.read_text()
            if old not in text:
                print(f"  negative control '{what}': mutation site not found in {fname}"); bad += 1; continue
            f.write_text(text.replace(old, new, 1))
            rc, out = run_program(copy)
            fails = wiring(copy)
            if rc == 0 and not fails:
                print(f"  negative control '{what}': the mutated tree PASSED - the test does not guard it"); bad += 1
            else:
                print(f"  negative control '{what}': fails as it must")
    # The owner's open call on the come-round is one constant: its other value
    # must be a working rule too (it turns the short way, never against it).
    with tempfile.TemporaryDirectory() as td:
        copy = pathlib.Path(td) / "arm9"
        shutil.copytree(ARM9 / "source", copy / "source", ignore=shutil.ignore_patterns("*.o", "*.d"))
        shutil.copytree(ARM9 / "include", copy / "include")
        f = copy / "source" / "gameCaseAutoMotion.h"
        text = f.read_text()
        if text.count("constexpr bool ComeRoundOnward = true;") != 1:
            print("  the come-round's other choice: the one constant is not there"); bad += 1
        else:
            f.write_text(text.replace("constexpr bool ComeRoundOnward = true;", "constexpr bool ComeRoundOnward = false;"))
            rc, out = run_program(copy)
            if rc or wiring(copy):
                print("  the come-round's other choice (the short way) does not hold:\n" + out[-1500:]); bad += 1
            else:
                print("  the come-round's other choice (ComeRoundOnward = false, the short way) holds: a one-line change")
    return bad


def main():
    if "--negative" in sys.argv:
        bad = negative_controls()
        print(f"negative controls: all {len(NEGATIVE)} fail as they must" if not bad else f"FAIL: {bad} negative controls did not fail")
        sys.exit(1 if bad else 0)
    rc, out = run_program(ARM9)
    print(out, end="")
    print("wiring (source guards)")
    fails = wiring(ARM9)
    # The planted faults run only when asked for (--negative); that each still has its place in today's code is asked every time.
    fails += [f"the planted fault '{what}' has no place in {fname} any more" for fname, old, _, what in NEGATIVE
              if old not in (ARM9 / "source" / fname).read_text()]
    for f in fails:
        print("  FAIL:", f)
    if rc or fails:
        print("FAIL")
        sys.exit(1)
    print("PASS: the carried object rises and comes down with its tile, answers every beat in its own way at once, never jumps, "
          "comes back bit for bit, lets go for a transition; the folder's cards fan and restack; the carry keeps the top screen")


if __name__ == "__main__":
    main()
