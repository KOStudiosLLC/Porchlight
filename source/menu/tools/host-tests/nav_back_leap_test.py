#!/usr/bin/env python3
"""Back's crouch and hop, and the papers riding the folder, hold their shape.

The owner, 2026-09-22, of the old Back (the folder turned square-on, then held
still for the whole parent listing): "it just kind of goes like 2D I guess for
a second and then stays completely still". Of the first replacement's crouch,
drawn during the listing: "so abrupt and unnatural ... it feels like it got cut
halfway through and then it had to like quickly go back to where it started".
Of squash and stretch: never squeeze the art. And of the papers in every
transition: "do they feel kind of a little stiff the whole time".

This drives the REAL NavObject::State and paint() (the header is included, not
modelled) and checks:

  crouch    B on the selected folder crouches for exactly CrouchTicks ticks
            (the browser draws those itself, before the listing) and then
            holds - fully present, no pops - for as long as the listing takes;
            the papers are pushed down but stay out
  one way   from B to gone the turn never reverses, and once the hop has
            pushed off the rise never reverses
  hop       the moment the parent's selection is announced the hop runs: never
            brighter than it was, gone on exactly its last tick, and the
            parent's folder takes the stage right behind it; Back's state is
            cleared
  carried   during the hop and the Enter the papers move relative to the folder
            (they float, slide and lean) - they are not painted on - and after
            every transition their own springs come exactly to rest
  art       the folder's category art is drawn, on top of its leaf, in every
            crouched and hopping frame while it is still a readable size
  cached    a parent that is ready at once still gets the crouch and the minimum
            charge (ChargeMinTicks) before the hop, fully there - listings
            kept in RAM must not make Back feel different
  edges     the same folder wanted back while crouched stands back up; B on an
            object already on its way out does not crouch it; B during an Enter
            still swinging open cannot strand the object on stage
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace NavObject;
static uint8_t icons[3][512], art[512]; static uint16_t pals[3][16], artPal[16];
static Source folder(bool withArt) { Source s; s.childCount = 0; if (withArt) { s.icon = art; s.iconPalette = artPal; } return s; }
static void attach3(State &st) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = 3; smp.empty = false; smp.unknown = false;
    for (int i = 0; i < 3; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    bool done = false;
    for (Slot *slot : {&st.staging(), &st.current()}) if (!done && slot->kind == Kind::Folder) done = st.attachChildren(slot->id, slot->generation, smp);
    if (!done) { std::printf("FAIL: no folder slot to attach children to\n"); std::exit(1); }
}
static int hsin(int a) { return int(std::lround(std::sin((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static const Trig trig{hsin, hcos};
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)
static int restOf(int i) { return Max + PaperPeek[2][i]; }
static void settle(State &st, uint32_t id, bool withArt) { st.select(Kind::Folder, id, folder(withArt), false); attach3(st); for (int t = 0; t < 120; ++t) st.tick(1); }
static bool papersAtRest(const Slot &o, const int *floor) {
    for (int i = 0; i < 3; ++i) if (o.sheetLift[i] != floor[i] || o.sheetLiftVel[i] || o.sheetShift[i] || o.sheetShiftVel[i] || o.sheetSpin[i] || o.sheetSpinVel[i]) return false;
    return true;
}
// The art face must be drawn, and nothing drawn after it may overlap it.
static std::vector<uint16_t> pixels(GameCaseRaster::Pixels); static std::vector<uint8_t> alpha(GameCaseRaster::Pixels);
static Batch batch;
static int artCheck(const State &st) {   // 1 = art on top, 0 = art not drawn, -1 = art drawn but covered
    paint(st, batch, trig, pixels.data(), alpha.data(), Rect{0, 0, Width, Height});
    int at = -1;
    for (int f = 0; f < batch.count; ++f) if (batch.faces[f].tex == st.current().icon) at = f;
    if (at < 0) return 0;
    auto box = [](const Face &f, int &x0, int &y0, int &x1, int &y1) { x0 = y0 = 1 << 30; x1 = y1 = -(1 << 30);
        for (int k = 0; k < f.n; ++k) { x0 = std::min(x0, f.p[k].x); x1 = std::max(x1, f.p[k].x); y0 = std::min(y0, f.p[k].y); y1 = std::max(y1, f.p[k].y); } };
    int ax0, ay0, ax1, ay1; box(batch.faces[at], ax0, ay0, ax1, ay1);
    // shrink by a pixel: faces that merely share the art's outline do not cover it
    ax0 += 256; ay0 += 256; ax1 -= 256; ay1 -= 256;
    for (int f = at + 1; f < batch.count; ++f) {
        int x0, y0, x1, y1; box(batch.faces[f], x0, y0, x1, y1);
        if (x0 < ax1 && ax0 < x1 && y0 < ay1 && ay0 < y1) return -1;
    }
    return 1;
}

int main() {
    for (int i = 0; i < 3; ++i) { memset(icons[i], 0x11 * (i + 1), 512); for (int k = 0; k < 16; ++k) pals[i][k] = uint16_t(0x8000 | (k * 2 + i)); }
    memset(art, 0x21, 512); for (int k = 0; k < 16; ++k) artPal[k] = uint16_t(0x8000 | 31);

    // ---------------------------------------------------------- crouch, held through a long listing
    State st; settle(st, 1, true);
    CHECK(artCheck(st) == 1, "the category art is not on top of the leaf at rest");
    const BodyMotion rest = bodyMotion(st.travel, st.turn, st.nod, st.crouch, st.hop, st.charge);
    st.commit(Action::Back, 0);
    CHECK(st.leaving, "B on the selected folder did not arm the crouch");
    int crouchedAt = -1, maxAbove = -1 << 30, crouchArtBad = 0, lastYaw = rest.yaw, yawBack = 0, holdDrift = 0;
    for (int t = 0; t < 300; ++t) {
        st.tick(1);
        if (crouchedAt < 0 && st.crouch == CrouchTicks) crouchedAt = t;
        // Once the crouch is drawn, the listing shows one frame in four: the
        // papers must already be still, or they hitch there.
        if (crouchedAt >= 0) for (int i = 0; i < 3; ++i) holdDrift = std::max(holdDrift, std::abs(st.current().sheetLift[i] - std::max(0, restOf(i) - CrouchDuck)));
        CHECK(st.presence == Max, "the crouched folder faded (presence %d at tick %d) while still the selection", st.presence, t);
        const BodyMotion bm = bodyMotion(st.travel, st.turn, st.nod, st.crouch, st.hop, st.charge);
        if (bm.yaw > lastYaw) ++yawBack; lastYaw = bm.yaw;
        if (t > 3) for (int i = 0; i < 3; ++i) maxAbove = std::max(maxAbove, st.current().sheetLift[i] - restOf(i));
        if (t < 40 && artCheck(st) != 1) ++crouchArtBad;
        if (failures > 5) break;
    }
    CHECK(crouchedAt == CrouchTicks - 1, "the crouch took %d ticks (want exactly %d, drawn before the listing)", crouchedAt + 1, CrouchTicks);
    CHECK(st.charge > ChargeTicks, "the charge did not keep counting through a long listing (charge %d)", st.charge);
    CHECK(st.crouch == CrouchTicks, "the crouch let go while still the selection (crouch %d)", st.crouch);
    CHECK(maxAbove <= 20, "a paper rose %d above its rest while crouched (no pops during a Back)", maxAbove);
    for (int i = 0; i < 3; ++i) {
        const int want = std::max(0, restOf(i) - CrouchDuck);
        CHECK(st.current().sheetLift[i] == want, "paper %d sits at %d while crouched, want its duck %d", i, st.current().sheetLift[i], want);
        CHECK(want > Max / 2, "paper %d ducks to %d: that is hidden, not ducking", i, want);
    }
    CHECK(crouchArtBad == 0, "the category art was hidden or covered in %d crouched frames", crouchArtBad);
    CHECK(holdDrift <= 80, "the papers were still moving %d (%.1f px) after the crouch, during the listing's few frames", holdDrift, holdDrift / 270.0);

    // ---------------------------------------------------------- the charge is placement only
    {
        State tr; settle(tr, 1, false); tr.commit(Action::Back, 0);
        int moves = 0, biggestX = 0, deepest = 0, early = 0, keyMoves = 0, lastX = 0; uint32_t lastKey = 0;
        for (int t = 0; t < 60; ++t) {
            tr.tick(1);
            const Placement pl = chargePlacement(tr.leaving, tr.crouch, tr.hop, tr.charge);
            if (tr.crouch < CrouchTicks && (pl.dx || pl.dy)) ++early;
            if (pl.dx != lastX) ++moves; lastX = pl.dx; biggestX = std::max(biggestX, std::abs(pl.dx)); deepest = std::max(deepest, pl.dy);
            // once crouched, NOTHING may reach the rendered pose - not the charge,
            // not the idle sway: the listing draws one frame in four, and a render
            // there costs most of a frame
            if (tr.crouch == CrouchTicks && t > CrouchTicks + 1) { const uint32_t k = tr.paintKey(); if (lastKey && k != lastKey) ++keyMoves; lastKey = k; }
        }
        CHECK(early == 0, "the charge moved the folder before the crouch had finished (%d ticks)", early);
        CHECK(moves >= 10, "the charge barely trembled (%d changes of place in a second)", moves);
        CHECK(biggestX <= 1, "the tremble moved the folder %d px (1 px is a tremble; more is a shake)", biggestX);
        CHECK(deepest >= 1 && deepest <= 3, "the charge sank %d px by placement (want 1-3)", deepest);
        CHECK(keyMoves == 0, "the charge changed the rendered pose %d times: it must be placed, never rendered", keyMoves);
    }

    // ---------------------------------------------------------- card writes wait for stillness
    {
        State q; settle(q, 1, false);
        int quietAtRest = 0; for (int t = 0; t < 600; ++t) { q.tick(1); if (q.quietFor(30)) ++quietAtRest; }
        CHECK(quietAtRest >= 150, "a resting folder was 'quiet' for only %d of 600 ticks: card writes would starve", quietAtRest);
        q.commit(Action::Back, 0);
        bool quietInBack = false; for (int t = 0; t < 40; ++t) { q.tick(1); if (q.quietFor(30)) quietInBack = true; }
        CHECK(!quietInBack, "a folder in the middle of Back reported itself quiet: a save could land in the hop");
        State a; a.select(Kind::Folder, 7, folder(false), false); attach3(a);
        bool quietInArrival = false; for (int t = 0; t < 30; ++t) { a.tick(1); if (a.quietFor(30)) quietInArrival = true; }
        CHECK(!quietInArrival, "an arriving folder reported itself quiet: a save could land in its arrival");
    }

    // ---------------------------------------------------------- hop
    int duck[3]; for (int i = 0; i < 3; ++i) duck[i] = st.current().sheetLift[i];
    st.select(Kind::Folder, 2, folder(false), false); attach3(st);
    int lastPresence = st.presence, goneAt = -1, swapAt = -1, hopArtBad = 0, floatMax = 0, slideMax = 0, leanMax = 0, liftBack = 0, lastLift = -1 << 30;
    for (int t = 0; t < 40; ++t) {
        const bool wasOld = st.current().id == 1;
        st.tick(1);
        if (wasOld && st.current().id == 1) {
            CHECK(st.presence <= lastPresence, "the hop brightened (presence %d -> %d at tick %d)", lastPresence, st.presence, t);
            lastPresence = st.presence;
            const BodyMotion bm = bodyMotion(st.travel, st.turn, st.nod, st.crouch, st.hop, st.charge);
            if (st.hop > 0) { if (bm.yaw > lastYaw) ++yawBack; lastYaw = bm.yaw; }
            if (st.hop >= 3) { if (bm.lift < lastLift) ++liftBack; lastLift = bm.lift; }
            // Only while it is still a readable size: in the last ticks the whole
            // folder is a few pixels across and fading, and the art's own quad
            // legitimately degenerates below the cull.
            if (st.presence >= Max / 3) { const int a = artCheck(st); if (a != 1) { ++hopArtBad; std::printf("  art %d at hop tick %d, presence %d\n", a, st.hop, st.presence); } }
            for (int i = 0; i < 3; ++i) { floatMax = std::max(floatMax, st.current().sheetLift[i] - duck[i]);
                slideMax = std::max(slideMax, std::abs(st.current().sheetShift[i])); leanMax = std::max(leanMax, std::abs(st.current().sheetSpin[i])); }
            if (st.presence == 0 && goneAt < 0) goneAt = t;
        }
        if (st.current().id == 2 && swapAt < 0) swapAt = t;
    }
    CHECK(yawBack == 0, "the turn reversed on %d tick(s) between B and gone (it must only ever go one way)", yawBack);
    CHECK(liftBack == 0, "the rise reversed on %d tick(s) after the push-off", liftBack);
    CHECK(goneAt == HopTicks - 1 || (goneAt < 0 && swapAt == HopTicks - 1), "the hop was gone at tick %d, swapped at %d (want its last tick, %d)", goneAt, swapAt, HopTicks - 1);
    CHECK(swapAt >= 0 && swapAt <= HopTicks + 1, "the parent's folder took the stage at tick %d (want right behind the hop)", swapAt);
    CHECK(!st.leaving && st.hop == 0 && st.crouch == 0, "Back's state survived the swap (leaving %d hop %d crouch %d)", st.leaving, st.hop, st.crouch);
    CHECK(hopArtBad == 0, "the category art was hidden or covered in %d hopping frames", hopArtBad);
    std::printf("  hop: papers floated %.1f px over their duck, slid %.1f px, leaned %d\n", floatMax / 270.0, slideMax / 16.0 * 1.53, leanMax);
    CHECK(floatMax >= 270, "the papers only rose %d over their duck in the hop: rigid, painted on", floatMax);
    CHECK(slideMax >= 8 && leanMax >= 100, "the papers did not slide (%d) or lean (%d) as the folder turned away", slideMax, leanMax);

    // ---------------------------------------------------------- Enter: carried, then exactly still
    State en; settle(en, 1, false);
    en.commit(Action::Enter, en.current().id);
    int eSlide = 0, eMove = 0, restAt = -1;
    const int seat[3] = {Max, Max, Max};
    for (int t = 0; t < 240; ++t) {
        en.tick(1);
        for (int i = 0; i < 3; ++i) { eSlide = std::max(eSlide, std::abs(en.current().sheetShift[i])); eMove = std::max(eMove, std::abs(en.current().sheetSpin[i])); }
        if (restAt < 0 && t > 20 && papersAtRest(en.current(), seat)) restAt = t;
    }
    std::printf("  enter: papers slid %.1f px and leaned %d; exactly at rest from tick %d\n", eSlide / 16.0 * 1.53, eMove, restAt);
    CHECK(eSlide >= 6, "the papers did not slide as the folder lurched open (%d)", eSlide);
    CHECK(restAt >= 0 && restAt <= 150, "the papers were not exactly at rest by 2.5 s after an Enter (from tick %d)", restAt);

    // ---------------------------------------------------------- arrival: carried, then exactly still
    State ar; ar.select(Kind::Folder, 1, folder(false), false); attach3(ar);
    int aRest = -1; int restFloor[3]; for (int i = 0; i < 3; ++i) restFloor[i] = restOf(i);
    for (int t = 0; t < 300; ++t) { ar.tick(1); if (aRest < 0 && t > 30 && papersAtRest(ar.current(), restFloor)) aRest = t; }
    CHECK(aRest >= 0 && aRest <= 90, "after arriving the papers were not exactly at rest within 1.5 s (from tick %d)", aRest);

    // ---------------------------------------------------------- edges
    State same; settle(same, 1, false); same.commit(Action::Back, 0);
    for (int t = 0; t < CrouchTicks; ++t) same.tick(1);
    same.select(Kind::Folder, 1, folder(false), false);
    for (int t = 0; t < 30; ++t) { same.tick(1); CHECK(same.presence == Max, "wanted back while crouched, the folder faded (tick %d)", t); }
    CHECK(!same.leaving && same.crouch == 0, "wanted back while crouched, it did not stand back up (leaving %d crouch %d)", same.leaving, same.crouch);

    State out; settle(out, 1, false); out.select(Kind::Folder, 3, folder(false), false);
    out.tick(1); out.tick(1);
    out.commit(Action::Back, 0);
    CHECK(!out.leaving, "B on a folder already on its way out crouched it");
    int outPresence = out.presence; bool brightened = false;
    for (int t = 0; t < 30; ++t) { const bool old = out.current().id == 1; out.tick(1); if (old && out.current().id == 1) { if (out.presence > outPresence) brightened = true; outPresence = out.presence; } }
    CHECK(!brightened, "a folder already leaving came back up when B was pressed");

    State rev; settle(rev, 1, false); rev.commit(Action::Enter, rev.current().id);
    rev.tick(1); rev.tick(1);
    rev.commit(Action::Back, 0);
    rev.select(Kind::Folder, 4, folder(false), false);
    int revSwap = -1; for (int t = 0; t < 120 && revSwap < 0; ++t) { rev.tick(1); if (rev.current().id == 4) revSwap = t; }
    CHECK(revSwap >= 0, "B during an Enter still swinging open left the folder stranded on stage");

    // ---------------------------------------------------------- a parent already in RAM: the charge still reads
    // With listings kept in memory a revisited parent comes back at once. The
    // hop must still wait for the crouch and ChargeMinTicks of charge, fully
    // there, or Back feels different depending on whether you had been there.
    {
        State q; settle(q, 1, false); q.commit(Action::Back, 0);
        q.select(Kind::Folder, 2, folder(false), false);                      // the parent's selection, announced at once
        int hopAt = -1, dimmed = 0, crouchDone = -1;
        for (int t = 0; t < 80 && hopAt < 0; ++t) {
            q.tick(1);
            if (crouchDone < 0 && q.crouch == CrouchTicks) crouchDone = t;
            if (q.hop > 0) hopAt = t;
            else if (q.current().id == 1 && q.presence < Max) ++dimmed;
        }
        CHECK(hopAt >= 0, "with the parent ready at once, the hop never started");
        // 8 = the charge the owner approved as reading every time (2026-09-22); fixed
        // here, not read from the header, so zeroing the constant fails this test.
        CHECK(hopAt >= CrouchTicks + 8 - 1, "with the parent ready at once the hop pushed off after %d ticks: the charge was cut short (want >= %d)", hopAt + 1, CrouchTicks + 8);
        CHECK(hopAt <= CrouchTicks + ChargeMinTicks + 1, "with the parent ready at once the hop waited %d ticks: longer than the minimum charge", hopAt + 1);
        CHECK(dimmed == 0, "the folder faded in %d ticks while it was still charging", dimmed);
    }

    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
    exe = pathlib.Path(td) / "t"
    cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w",
                         "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"), "-o", str(exe), str(cpp)],
                        capture_output=True, text=True)
    if cc.returncode:
        print((cc.stdout + cc.stderr)[:4000]); sys.exit("FAIL: test program did not compile")
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    print(r.stdout + r.stderr, end="")
    sys.exit(r.returncode)
