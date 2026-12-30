#pragma once
// navObjectCarry.h - the carried thing answers on the top screen.
//
// The owner, 2026-09-23, on the carry (reordering): picking things up "feels
// flat"; each object should react with its own personality when it is lifted,
// shuffled left and right and put down - somewhere new or back where it was -
// "fluid, alive, natural, magical". The bottom row's glide is lane/carry-motion-1
// (navCarryMotion.h); this is the top screen, where the carried entry's own
// object (the game case, the folder, the app plaque) stays on stage for the
// whole carry - it is the thing in the owner's hand - and answers each beat.
// Proposal and per-object table: ds/cloud-lead-20260923/carry-motion/PERSONALITY.md.
//
// It rises and comes down WITH its tile: its height is the bottom tile's own
// glide (navCarryMotion.h lifting()/landing(), the same ages, the same curve),
// scaled to the object, so what is lifted on one screen is lifted on the other
// in the same frames; and it answers the touch-down on the landing's contact
// tick. On top of that, the same rules as the POWER-tap look (navObjectLook.h),
// and the same outputs, added to the same pose:
//   * a beat KICKS or re-aims springs; nothing is a timeline and nothing
//     restarts: a beat that lands mid-reaction adds to where the object is and
//     how fast it moves, so a press is answered at once and the reaction blends;
//   * no beat waits for anything and nothing waits for a beat - fileBrowse.cpp
//     fires them and goes on (the carry's input is never held back);
//   * the tick an object cannot act (it is leaving, entering, replaced, the
//     player took it into Details) everything held is dropped and the springs
//     decay from where they are; nothing snaps;
//   * every spring comes back to exactly zero, so an object that was carried is
//     bit for bit the object that never was (tools/host-tests/nav_object_carry_test.py).
//
// Outputs: `yaw` (angle units, 32768 a turn, added like Look::yaw), `lift` (Q8 px,
// up, added like Look::liftQ8), `tilt` (angle units, top toward the viewer
// positive), and for the folder `paperCue`/`paperAge` (which of its papers to
// flick, read by State::tick) and `held` (its leaf opens a hair while held).
// Back is pre-rendered (navBackArrowFrames.h): it only ever takes the refusal,
// by placement (placeX), as its look does.
//
// Beats (fileBrowse.cpp carryRun, at the hooks it marks "Motion and sound pass hook"):
//   Lift(height)    X / hold-touch / Up picked it up; its tile rises `height` px
//   Step(dir)       the row slid one slot under it (dir -1 left, +1 right)
//   Bump(dir)       it ran into an end of the row
//   Turn(dir)       L/R turned the page with it
//   Home(dir)       B (or Y) sent it home: it glances back the way it goes
//   Place(height)   dropped somewhere new: it comes down with its tile and
//                   answers as the tile touches its seat
//   PutBack(height) dropped where it was (or brought home): a smaller beat
//   Refuse          the Back tile, which is never lifted, shakes its "no"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include "navCarryMotion.h"   // the tile's lift and landing glide, the family's wobble()

namespace NavObject {

enum class CarryEvent : uint8_t { None, Lift, Step, Bump, Turn, Home, Place, PutBack, Refuse };
enum class CarryWho : uint8_t { Case, Folder, App, Back };

// One object's temperament. Its turn follows a spring, v += (goal - x) / yawK -
// v * yawD / 16 (a low D swings like a hung sign); its height is the tile's
// glide scaled to liftQ8, plus `bob`, the family's wobble() spring, which the
// hop, the jostles and the touch-down kick.
struct CarryPersona {
    int liftQ8;            // held: this far up (Q8 px)
    int hopKick;           // a hop as it comes off: kicked up on the wobble
    int tiltHeld;          // held: tips its top toward the viewer by this (it follows the lift)
    int yawK, yawD;        // its turn's spring
    int stepYaw, stepHold; // a step: turns INTO the move by stepYaw, held stepHold ticks...
    int stepKick;          // ...or is kicked AGAINST it (a sign lagging on its hook)
    int stepBob;           // a jostle per step (kicked down on the wobble)
    int bumpYaw;           // an end of the row: a quick flinch toward it
    int turnYaw;           // a page turn: a bigger turn, held a little longer
    int homeYaw;           // B: a glance back the way it is going home
    int placeDip;          // touch-down somewhere new: pressed into the floor (wobble)
    int placeSwing;        // ...and swings back past front, the other way from its last move
    int sameDip;           // touch-down where it was: a smaller settle
    int sameShrug;         // ...and a shrug: two tiny opposite twitches of this size
    int stepRiffle;        // a step riffles what it holds (the folder's papers): each hops this high (Q8 of its pop), 0 none
};

// The game case (gameCase.cpp): picked up rather than grabbed - it rises about
// 6 px and tips its front toward you a few degrees, its shadow lightening under
// it; it turns into each step and settles back, is set down with a dip and a
// turn back past front; put back where it was it just shrugs.
// The folder (navObjectMotion.h): lifted by its spine - its papers are pressed
// into the pocket, then pop up and lean out, its leaf opens a hair; it turns a
// little into each step, jostled, and its papers sway against the move (their
// inertia, State::tick); set down, the papers land one after another with a pop
// last; put back, one paper sighs up and settles.
// The app plaque: a sign on a hook - it hops as it comes off, swings behind
// every step with an overshoot, lands with a clunk and a bounce; put back it
// only wobbles.
// Back never leaves its slot; refused, it shakes its "no" by placement.
constexpr CarryPersona CarryPersonas[4] = {
    //  lift  hop  tilt  yawK D  stepYaw hold kick bob  bump  turn  home  pDip pSwing sDip shrug riffle
    {  1536,   0,  380,  5, 10,   900,   8,    0,  60,  700, 1400,  900,  300,  300, 110,  240,    0 },  // Case
    {  1024,   0,  260,  5, 10,   700,   7,    0,  90,  520, 1100,  700,  260,  200, 120,    0,  520 },  // Folder
    {  1280, 260,    0,  7,  3,     0,   0,  560,   0,  620,  900,  380,  380,  180,  90,  170,    0 },  // App
    {     0,   0,    0,  5, 10,     0,   0,    0,   0,    0,    0,    0,    0,    0,   0,    0,    0 },  // Back
};

struct CarryBeat {
    static constexpr int ShrugTicks = 8, RefuseTicks = 20, RefuseYaw = 1700, HomeHold = 48, BumpTicks = 3;
    static constexpr int PaperNone = 0, PaperLift = 1, PaperLand = 2, PaperSigh = 3, PaperRiffle = 4;
    static constexpr int BobLimit = 2048;   // above any height it can be let go from
    // The fastest it ever turns or bobs, per tick (angle units, Q8 px): however
    // the beats pile up - a hammered d-pad, L/R queued - it never jumps.
    static constexpr int MaxYawSpeed = 360, MaxBobSpeed = 240;

    bool held = false;
    int height = 0;                     // px its tile rises (the carry's liftTop)
    int liftAge = -1, landAge = -1;     // ticks since the lift / the set-down began; -1 none
    int rise = 0;                       // Q12 of the way up, from the tile's glide
    int riseFrom = 0;                   // where this lift or set-down started (Q12): it goes on from there
    int yaw = 0, yawVel = 0, lift = 0, tilt = 0;
    int bob = 0, bobVel = 0;            // Q8 px, up: the hop, the jostles, the touch-down
    int lean = 0, leanTicks = 0;        // a yaw goal held for a while (a step, a turn, going home)
    int shrug = 0, shrugAmp = 0;        // put back: the shrug's ticks left
    int refuse = 0;                     // Back's "no": ticks left
    bool contactNew = false, contacted = false;
    int lastDir = 0;                    // the last way it moved (the set-down swings back the other way)
    int paperCue = PaperNone, paperAge = 0;   // the folder's papers: which flick, and ticks since it was cued
    int paperDir = 0, paperApex = 0;          // a riffle: the way it runs across the papers, and how high each hops

    static const CarryPersona &persona(CarryWho w) { return CarryPersonas[int(w)]; }

    // A beat reaches this object. `canAct`: the renderer's own verdict (there is
    // an object, it is the carried entry's, nothing else owns it). Never blocks.
    // `arg`: the direction (-1/+1) of a step, bump, turn or homecoming; the
    // tile's lift height (px) for a lift or a set-down.
    bool beat(CarryEvent e, int arg, CarryWho who, bool canAct) {
        const bool took = kick(e, arg, who, canAct);
        // A kick never takes it past its fastest: piled-up beats cannot bank speed.
        yawVel = std::clamp(yawVel, -MaxYawSpeed, MaxYawSpeed);
        bobVel = std::clamp(bobVel, -MaxBobSpeed, MaxBobSpeed);
        return took;
    }
    bool kick(CarryEvent e, int arg, CarryWho who, bool canAct) {
        if (!canAct) return false;
        const CarryPersona &p = persona(who);
        const int dir = arg < 0 ? -1 : arg > 0 ? 1 : 0;
        switch (e) {
        case CarryEvent::Lift:
            if (who == CarryWho::Back || arg <= 0) return false;
            // From wherever it is (a quick re-lift finds it still coming down).
            held = true; height = arg; liftAge = 0; landAge = -1; contacted = false; lastDir = 0; riseFrom = rise;
            bobVel += p.hopKick;
            if (who == CarryWho::Folder) { paperCue = PaperLift; paperAge = 0; }
            return true;
        case CarryEvent::Step:
            if (who == CarryWho::Back || !dir) return false;
            lastDir = dir;
            // Into the step - never less than a turn it is already making that way.
            if (p.stepHold) {
                if (leanTicks > 0 && lean * dir > p.stepYaw) leanTicks = std::max(leanTicks, int(p.stepHold));
                else { lean = dir * p.stepYaw; leanTicks = p.stepHold; }
            }
            yawVel -= dir * p.stepKick;
            bobVel -= p.stepBob;
            // The papers it holds riffle, one after another the way it moved -
            // unless the lift's own pop has not gone yet (that one goes first).
            if (p.stepRiffle && !(paperCue == PaperLift && paperAge <= 8)) { paperCue = PaperRiffle; paperAge = 0; paperDir = dir; paperApex = p.stepRiffle; }
            return true;
        case CarryEvent::Bump:
            if (who == CarryWho::Back || !dir) return false;
            if (p.stepKick) yawVel += dir * p.stepKick;
            else { lean = dir * p.bumpYaw; leanTicks = BumpTicks; }
            bobVel -= p.stepBob + 40;
            return true;
        case CarryEvent::Turn:
            if (who == CarryWho::Back || !dir) return false;
            lastDir = dir;
            if (p.stepKick) yawVel -= dir * p.turnYaw / 3;
            else { lean = dir * p.turnYaw; leanTicks = 2 * p.stepHold + 4; }
            return true;
        case CarryEvent::Home:
            if (who == CarryWho::Back || !dir) return false;
            lastDir = dir;
            if (p.stepKick) yawVel -= dir * p.homeYaw / 3;
            else { lean = dir * p.homeYaw; leanTicks = HomeHold; }
            return true;
        case CarryEvent::Place:
        case CarryEvent::PutBack:
            if (who == CarryWho::Back || !held || arg <= 0) return false;
            // It comes down with its tile, turning back to front on the way.
            held = false; height = arg; landAge = 0; liftAge = -1; contacted = false; riseFrom = rise;
            leanTicks = std::min(leanTicks, 2);
            contactNew = e == CarryEvent::Place;
            return true;
        case CarryEvent::Refuse:
            if (who != CarryWho::Back) return false;
            refuse = RefuseTicks;
            return true;
        default: return false;
        }
    }
    int yawGoal() const {
        int g = leanTicks > 0 ? lean : 0;
        // The shrug: one way for half its ticks, the other way for the rest.
        if (shrug > 0) g += (shrug > ShrugTicks / 2 ? shrugAmp : -shrugAmp);
        // Back's "no": left, right, left, easing off (whole placement px only).
        if (refuse > 0) g += ((refuse / 5) & 1 ? RefuseYaw : -RefuseYaw) * refuse / RefuseTicks;
        return g;
    }
    static void spring(int &x, int &v, int goal, int k, int d, int limit) {
        v = std::clamp(v + (goal - x) / k - v * d / 16, -MaxYawSpeed, MaxYawSpeed);
        x = std::clamp(x + v, -limit, limit);
        if (std::abs(goal - x) < 12 && std::abs(v) < 8) { x = goal; v = 0; }
    }
    // One VBlank.
    void tick(CarryWho who, bool canAct) {
        const CarryPersona &p = persona(who);
        if (!canAct && (liftAge >= 0 || landAge >= 0)) {
            // Let go mid-carry (the object is leaving, entering, replaced): the
            // height it is at goes to the wobble, which settles it from there.
            bob += lift; lift = 0; tilt = 0; rise = 0;
            liftAge = landAge = -1;
        }
        if (!canAct) { held = false; leanTicks = 0; shrug = 0; refuse = 0; paperCue = PaperNone; }
        // Its height: the tile's own glide, the same age (Q12 of the way up).
        if (liftAge >= 0) {
            ++liftAge;
            const NavCarryMotion::Pose t = NavCarryMotion::lifting(uint32_t(liftAge), height);
            rise = riseFrom + (4096 - riseFrom) * (height > 0 ? t.lift * 4096 / height : 0) / 4096;
            if (t.still) liftAge = -1, rise = 4096;   // up: held there
        } else if (landAge >= 0) {
            ++landAge;
            const NavCarryMotion::Pose t = NavCarryMotion::landing(uint32_t(landAge), height);
            rise = riseFrom * (height > 0 ? t.lift * 4096 / height : 0) / 4096;
            if (t.landed && !contacted) {
                // Touch-down, on the tile's own contact tick.
                contacted = true;
                if (contactNew) {
                    bobVel -= p.placeDip;
                    yawVel -= (lastDir ? lastDir : 1) * p.placeSwing;
                    if (who == CarryWho::Folder) { paperCue = PaperLand; paperAge = 0; }
                } else {
                    bobVel -= p.sameDip;
                    if (p.sameShrug) {
                        if (p.stepKick) yawVel += p.sameShrug;   // a hung sign only wobbles
                        else { shrug = ShrugTicks; shrugAmp = p.sameShrug; }
                    }
                    if (who == CarryWho::Folder) { paperCue = PaperSigh; paperAge = 0; }
                }
            }
            if (t.landed) { landAge = -1; rise = 0; }
        } else if (!held) rise = 0;
        lift = p.liftQ8 * rise / 4096;
        tilt = p.tiltHeld * rise / 4096;
        // The family's wobble() (navWobble.h), its speed bounded.
        bobVel = std::clamp(bobVel - bob / WobbleStiff - bobVel / WobbleDamp, -MaxBobSpeed, MaxBobSpeed);
        bob = std::clamp(bob + bobVel, -BobLimit, BobLimit);
        if (std::abs(bob) < 4 && std::abs(bobVel) < 3) { bob = 0; bobVel = 0; }
        spring(yaw, yawVel, yawGoal(), p.yawK, p.yawD, 4096);
        if (leanTicks > 0) --leanTicks;
        if (shrug > 0) --shrug;
        if (refuse > 0) --refuse;
        if (paperCue != PaperNone && ++paperAge > 24) paperCue = PaperNone;
    }
    // Its height over its rest, Q8 px, up.
    int liftQ8() const { return lift + bob; }
    // The player takes the object while it is still answering (Details opens,
    // a quick launch): it goes on from where it is on screen, as the look does.
    void absorbInto(int &angle) {
        angle += yaw;
        yaw = yawVel = 0; lean = leanTicks = 0; shrug = 0; refuse = 0;
    }
    bool idle() const {
        return !held && liftAge < 0 && landAge < 0 && !rise && !lift && !tilt && !bob && !bobVel && !yaw && !yawVel
            && !leanTicks && !shrug && !refuse && paperCue == PaperNone;
    }
    // Back: whole pixels of placement, the look's own lean scale (Look::BackLeanPx
    // for Look::Yaw), so the "no" is never a resampled picture.
    int placeX() const { const int n = yaw * 3, d = 1500; return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d); }
};

}  // namespace NavObject
