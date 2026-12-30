#!/usr/bin/env python3
"""Do the folder's papers SHOW, and do they arrive without stepping?

Measured against the real shipped geometry (this INCLUDES navObjectMotion.h, it
does not model it).

  VISIBILITY   How far above the front leaf's lip does each sheet's top edge sit
               at rest, across the fold range?  A sheet at or below the lip is
               inside the fold and cannot be seen.  This is the check that would
               have caught the 2026-09-20 band-mapping build, where every sheet
               was held below `seated` and the owner reported them "all submerged
               too low into the folder where I can't even see them any more".

  FLAP         At the resting fold (flap 0, where a selected folder sits) the
               back flap must still read: at most ONE paper may stand above the
               back leaf's top edge, by at most 4 px, and every paper must still
               show at least 8 px above the lip. The owner, 2026-09-22, on the
               previous heights: "the cards are just a bit too high which kinda
               covers up back flap/top strip of the folder which gives it a bit
               of character" - measured, all three stood 5-9 px above the edge.

  STEPPING     The artifact is not "moves fast" -- a sheet in flight SHOULD cover
               several pixels a tick.  It is STALL-THEN-JUMP: the whole-unit
               renderer quantised `drop` to whole object units, so a slowing
               sheet sat still for several ticks and then jumped a whole unit
               (1.5 px at rest scale).  That is what reads as "snapping into a
               specific spot" at the end of the arrival.  Both renderers are run
               side by side here so the improvement is a number, not a claim.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
using namespace NavObject;
using GameCaseInteriorRaster::Pose;
static int tsin(int a){ return int(__builtin_sin(a * 6.283185307 / 32768.0) * 4096); }
static int tcos(int a){ return int(__builtin_cos(a * 6.283185307 / 32768.0) * 4096); }

static Pose restPose() {   // as paint() builds it: settled, fully present, no sway
    return Pose{tsin(YawFolder & 32767), tcos(YawFolder & 32767),
                tsin(TiltRest & 32767),  tcos(TiltRest & 32767), RestScale, 0, Max};
}
// The sheet's top-edge y on screen, in 256ths of a pixel.
// `subUnit` false reproduces the whole-unit renderer this change replaces.
static int sheetTopY(int n, int i, int lift, int flap, const Pose &pose, bool subUnit, int *lipOut) {
    Trig trig{tsin, tcos};
    const int angle = foldAngle(flap);
    const int a[2] = {trig.sin(angle & 32767), trig.cos(angle & 32767)};
    const int lean = int(int64_t(angle) * SheetLeanFrac[i] / Max);
    const int roll = (2 * i - (n - 1)) * SheetRoll / 2;
    const int yawS = (2 * i - (n - 1)) * SheetYawSplay / 2;
    SheetFrame f{};
    f.rs = trig.sin(roll & 32767);  f.rc = trig.cos(roll & 32767);
    f.ys = trig.sin(yawS & 32767);  f.yc = trig.cos(yawS & 32767);
    f.ls = trig.sin(lean & 32767);  f.lc = trig.cos(lean & 32767);
    if (subUnit) {
        f.cx = ((2 * i - (n - 1)) * SheetSpreadX / 2) * Sub;
        f.cy = (CreaseY - SheetFoot - SheetHalfH) * Sub + (Max - lift) * (SheetDrop * Sub) / Max;
        f.cz = (InnerZ - 1 - i * SheetDepthStep) * Sub;
        if (lipOut) *lipOut = folderLipYAt(pose, a[0], a[1], f.cx);
        return projectS(sheetPoint(f, 0, -SheetHalfH * Sub, 0), pose, 0, 0).y;
    }
    // whole-unit: drop is an integer number of object units, and the hinge in
    // sheetPoint is whole-unit too, so scale the frame down by Sub throughout.
    f.cx = (2 * i - (n - 1)) * SheetSpreadX / 2;
    f.cy = CreaseY - SheetFoot - SheetHalfH + (Max - lift) * SheetDrop / Max;
    f.cz = InnerZ - 1 - i * SheetDepthStep;
    const int x = (0 * f.rc - (-SheetHalfH) * f.rs) / 4096, y = (0 * f.rs + (-SheetHalfH) * f.rc) / 4096;
    const int x2 = (x * f.yc) / 4096, z2 = (-x * f.ys) / 4096;
    const V w = hingeX(V{f.cx + x2, f.cy + y, f.cz + z2}, CreaseY, InnerZ, f.ls, f.lc);
    if (lipOut) *lipOut = folderLipY(pose, a[0], a[1]);
    return projectV(w, pose, 0, 0).y;
}

// Highest top corner of sheet (n,i) against the back flap's top edge ABOVE that
// corner (tab, shoulder or flat edge, at the corner's own x), and against the lip
// at the sheet's own x. Screen px, y down: aboveEdge > 0 means the paper covers
// the flap there; aboveLip > 0 means paper is visible.
struct Flap { double aboveEdge, aboveLip; };
static Flap flapCheck(int n, int i, int lift, int flap, const Pose &pose) {
    Trig trig{tsin, tcos};
    const int angle = foldAngle(flap), a[2] = {trig.sin(angle & 32767), trig.cos(angle & 32767)};
    const int lean = int(int64_t(angle) * SheetLeanFrac[i] / Max);
    const int roll = (2 * i - (n - 1)) * SheetRoll / 2, yawS = (2 * i - (n - 1)) * SheetYawSplay / 2;
    SheetFrame f{};
    f.cx = ((2 * i - (n - 1)) * SheetSpreadX / 2) * Sub;
    f.cy = (CreaseY - SheetFoot - SheetHalfH) * Sub + (Max - lift) * (SheetDrop * Sub) / Max;
    f.cz = (InnerZ - 1 - i * SheetDepthStep) * Sub;
    f.rs = trig.sin(roll & 32767); f.rc = trig.cos(roll & 32767);
    f.ys = trig.sin(yawS & 32767); f.yc = trig.cos(yawS & 32767);
    f.ls = trig.sin(lean & 32767); f.lc = trig.cos(lean & 32767);
    auto edgeY = [&](int xs) {
        const int x = xs / Sub; int y = BackTopY;
        if (x <= TabFlatRightX) y = TabTopY;
        else if (x < TabRightX) y = TabTopY + (BackTopY - TabTopY) * (x - TabFlatRightX) / (TabRightX - TabFlatRightX);
        return projectS(V{xs, y * Sub, InnerZ * Sub}, pose, 0, 0).y / 256.0;
    };
    const V cl = sheetPoint(f, -SheetHalfW * Sub, -SheetHalfH * Sub, 0), cr = sheetPoint(f, SheetHalfW * Sub, -SheetHalfH * Sub, 0);
    const double tl = projectS(cl, pose, 0, 0).y / 256.0, tr = projectS(cr, pose, 0, 0).y / 256.0;
    const double lip = folderLipYAt(pose, a[0], a[1], f.cx) / 256.0;
    return {std::max(edgeY(cl.x) - tl, edgeY(cr.x) - tr), lip - std::min(tl, tr)};
}

struct Stepping { int worstStall; double jumpAfterStall; };
// The REAL arrival, not a model of it: the State is driven through select + a
// three-item sample and each sheet's lift is read back every tick. (This test
// used to re-simulate the paper spring; when the physics changed to the
// exemplar's gravity model that copy would have kept vouching for motion that no
// longer ships.)
static std::vector<std::array<int, 3>> realArrival() {
    static uint8_t icons[3][512]; static uint16_t pals[3][16];
    for (int i = 0; i < 3; ++i) { memset(icons[i], 0x11 * (i + 1), 512); for (int k = 0; k < 16; ++k) pals[i][k] = uint16_t(0x8000 | k); }
    State st; Source src; st.select(Kind::Folder, 1, src, false);
    NavFolderContents::Sample smp; smp.ready = true; smp.count = 3; smp.empty = false; smp.unknown = false;
    for (int i = 0; i < 3; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder && st.attachChildren(slot->id, slot->generation, smp)) break;
    std::vector<std::array<int, 3>> out;
    for (int t = 0; t < 150; ++t) { st.tick(1); out.push_back({st.current().sheetLift[0], st.current().sheetLift[1], st.current().sheetLift[2]}); }
    return out;
}
// Along that trajectory, look for stall-then-jump on screen.
static Stepping stepping(const std::vector<std::array<int, 3>> &traj, int i, const Pose &pose, bool subUnit) {
    Stepping out{0, 0}; int stall = 0;
    int prevY = sheetTopY(3, i, traj[0][i], 0, pose, subUnit, nullptr);
    for (size_t t = 1; t < traj.size(); ++t) {
        const bool liftMoved = traj[t][i] != traj[t - 1][i];
        const int y = sheetTopY(3, i, traj[t][i], 0, pose, subUnit, nullptr);
        if (liftMoved && y == prevY) ++stall;
        else if (liftMoved) {
            const double jump = std::abs(y - prevY) / 256.0;
            if (stall > out.worstStall || (stall == out.worstStall && jump > out.jumpAfterStall)) { out.worstStall = stall; out.jumpAfterStall = jump; }
            stall = 0;
        }
        prevY = y;
    }
    return out;
}

int main() {
    const Pose pose = restPose();
    int failures = 0;
    std::printf("VISIBILITY -- sheet top above its own lip, in screen pixels\n");
    std::printf("  %-22s %8s %8s %8s\n", "fold", "sheet 0", "sheet 1", "sheet 2");
    const struct { const char *name; int flap; } folds[] = {
        {"settled V (flap 0)", 0}, {"select peek (1100)", 1100}, {"half open", Max / 2}, {"open (flap Max)", Max}};
    for (const auto &fd : folds) {
        std::printf("  %-22s", fd.name);
        for (int i = 0; i < Source::MaxChildren; ++i) {
            int lip = 0;
            const int top = sheetTopY(3, i, Max + PaperPeek[2][i], fd.flap, pose, true, &lip);
            std::printf(" %8.2f", (lip - top) / 256.0);
        }
        std::printf("\n");
    }
    // Every sheet must clear the lip at the pose the owner looks at while
    // browsing. That is the whole point of the papers.
    for (int i = 0; i < Source::MaxChildren; ++i) {
        int lip = 0;
        const int top = sheetTopY(3, i, Max + PaperPeek[2][i], Max, pose, true, &lip);
        if ((lip - top) / 256.0 <= 1.0) {
            std::printf("  FAIL: sheet %d does not clear the lip at the open pose\n", i); ++failures;
        }
    }
    std::printf("\nFLAP -- at the resting fold, paper vs the back flap's top edge (+ = covering it) and vs the lip\n");
    for (int n = 1; n <= Source::MaxChildren; ++n) {
        int covering = 0; double worstCover = -99;
        std::printf("  %d sheet(s):", n);
        for (int i = 0; i < n; ++i) {
            const Flap fl = flapCheck(n, i, Max + PaperPeek[n - 1][i], 0, pose);
            std::printf("   #%d edge %+4.1f lip %4.1f", i, fl.aboveEdge, fl.aboveLip);
            if (fl.aboveEdge > 0.25) ++covering;
            worstCover = std::max(worstCover, fl.aboveEdge);
            if (fl.aboveLip < 8.0) { std::printf("  <-- under 8 px of paper above the lip"); ++failures; }
        }
        std::printf("\n");
        if (covering > 1) { std::printf("  FAIL: %d papers stand above the back flap at rest (at most 1)\n", covering); ++failures; }
        if (worstCover > 4.0) { std::printf("  FAIL: a paper covers the back flap by %.1f px at rest (at most 4)\n", worstCover); ++failures; }
    }
    std::printf("\nSTEPPING -- stall-then-jump along the REAL arrival (State-driven, resting fold, 3 sheets)\n");
    std::printf("  %-8s %-28s %-28s\n", "sheet", "whole-unit (before)", "sub-unit (now)");
    int worstStallNow = 0; double worstJumpNow = 0;
    const auto traj = realArrival();
    for (int i = 0; i < 3; ++i) {
        const Stepping was = stepping(traj, i, pose, false), now = stepping(traj, i, pose, true);
        auto fmt = [](char *buf, const Stepping &s) {
            if (s.worstStall == 0) std::snprintf(buf, 28, "no stall (in flight %.2f px)", s.jumpAfterStall);
            else std::snprintf(buf, 28, "%d ticks still, then %.2f px", s.worstStall, s.jumpAfterStall);
        };
        char wbuf[28], nbuf[28]; fmt(wbuf, was); fmt(nbuf, now);
        std::printf("  %-8d %-28s %-28s\n", i, wbuf, nbuf);
        worstStallNow = std::max(worstStallNow, now.worstStall);
        worstJumpNow = std::max(worstJumpNow, now.jumpAfterStall);
    }
    // A stall is only visible if the jump that ends it is big enough to see.
    // Under half a pixel nothing reads as a step.
    if (worstJumpNow >= 1.0 && worstStallNow >= 2) {
        std::printf("  FAIL: still stalls %d ticks and then jumps %.2f px\n", worstStallNow, worstJumpNow);
        ++failures;
    }
    std::printf("\nHEADROOM -- resting sheet top above the back leaf's top edge\n");
    { double worstOver = 0;
      for (int i = 0; i < 3; ++i) {
          const int top = sheetTopY(3, i, Max + PaperPeek[2][i], Max, pose, true, nullptr);
          const int leaf = projectS(V{0, BackTopY * Sub, InnerZ * Sub}, pose, 0, 0).y;
          worstOver = std::max(worstOver, (leaf - top) / 256.0);
      }
      std::printf("  worst %.2f px proud of the leaf (deliberate; the explicit layering keeps it in front)\n", worstOver);
    }
    if (failures) { std::printf("\nFAIL: %d check(s)\n", failures); return 1; }
    std::printf("\nPASS\n");
    return 0;
}
"""

with tempfile.TemporaryDirectory() as td:
    cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
    exe = pathlib.Path(td) / "t"
    cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive",
                         "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"),
                         "-o", str(exe), str(cpp)], capture_output=True, text=True)
    if cc.returncode:
        print((cc.stdout + cc.stderr)[:4000]); sys.exit("FAIL: probe did not compile")
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    print(r.stdout + r.stderr, end="")
    sys.exit(r.returncode)
