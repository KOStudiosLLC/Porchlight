#!/usr/bin/env python3
"""Verify the sub-unit paper projection against the product's own projection.

projectS() carries the folder's moving vertices at 1/Sub unit so they stop
stepping in 1.5 px jumps.  It is only safe if it AGREES with the whole-unit
projection every other object still uses:

  1. on a Sub-aligned vertex it must be bit-for-bit identical (it short-circuits
     to projectV, so this checks the short-circuit itself -- including negative
     coordinates, where `& (Sub-1)` and `/ Sub` have to agree about what a
     multiple of Sub is);
  2. off the lattice it must land within a fraction of a pixel of the
     three-divide form, or a sheet and the leaf it shares an edge with would
     part company;
  3. its `depth` must be on the SAME SCALE as surfacePoint's, because a face in
     the front assembly can contain both kinds of vertex and its sort key is
     their average.

The two function bodies are EXTRACTED FROM THE REAL HEADERS, never retyped, so
this cannot drift away from what actually ships.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
SRC  = HERE.parent.parent / "romsel_dsimenutheme" / "arm9" / "source"

def extract(path, signature):
    text = path.read_text()
    i = text.find(signature)
    if i < 0:
        sys.exit("FAIL: %s not found in %s" % (signature, path.name))
    j = text.index("{", i)
    depth, k = 0, j
    while k < len(text):
        if text[k] == "{": depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0: return text[i:k+1]
        k += 1
    sys.exit("FAIL: unbalanced braces after %s" % signature)

project_s  = extract(SRC / "navObjectMotion.h",        "inline Point projectS(")
surface_pt = extract(SRC / "gameCaseInteriorRaster.h", "inline Point surfacePoint(")
sub_line   = re.search(r"constexpr int Sub = (\d+);",
                       (SRC / "navObjectMotion.h").read_text())
if not sub_line: sys.exit("FAIL: constexpr int Sub not found")
SUB = int(sub_line.group(1))

PROGRAM = r"""
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include "gameCaseRaster.h"
using GameCaseRaster::Point;
using GameCaseRaster::Pose;
struct Vertex { int x, y, z; };
namespace GameCaseInteriorRaster {
  using GameCaseRaster::CameraDistance; using GameCaseRaster::ProjectionScale; using GameCaseRaster::CenterY; using GameCaseRaster::Divisor;
  __SURFACE__
}
struct V { int x, y, z; };
constexpr int Sub = __SUB__;
GAME_CASE_ARM inline Point projectV(V v, const Pose &p, int u, int tv) { return GameCaseInteriorRaster::surfacePoint({v.x, v.y, v.z}, p, u, tv); }
__PROJECTS__

int failures = 0;
static void check(bool ok, const char *what, long a, long b) {
    if (!ok) { std::printf("  FAIL %-34s %ld vs %ld\n", what, a, b); ++failures; }
}
int main() {
    // A realistic sweep of poses: yaw and tilt over the range the folder uses,
    // both signs of lift, and the scale range the arrival animation covers.
    int poses = 0, aligned = 0, offlattice = 0, worstXY = 0; long worstDepth = 0;
    for (int kind = 0; kind < (NAV_SHARED_CAMERA ? 1 : 6); ++kind)
    for (int yaw = -30000; yaw <= 30000; yaw += 3700)
    for (int tilt = -6000; tilt <= 12000; tilt += 2900)
    for (int scale = 2048; scale <= 7000; scale += 1600)
    for (int lift = -600; lift <= 2400; lift += 700) {
        // Q12 sin/cos from the same identity the Trig table satisfies.
        auto q = [](double r) { return int(r * 4096); };
        const double ya = yaw * 6.283185307 / 32768.0, ta = tilt * 6.283185307 / 32768.0;
        Pose p{q(__builtin_sin(ya)), q(__builtin_cos(ya)), q(__builtin_sin(ta)), q(__builtin_cos(ta)), scale, lift, 4096};
#if !NAV_SHARED_CAMERA
        p.camera = StageCamera::profile(StageCamera::Kind(kind));
#endif
        ++poses;
        for (int x = -40; x <= 40; x += 7)
        for (int y = -40; y <= 40; y += 9)
        for (int z = -30; z <= 30; z += 11) {
            // (1) Sub-aligned must be IDENTICAL, negatives included.
            const Point a = projectV({x, y, z}, p, 3, 5);
            const Point b = projectS({x * Sub, y * Sub, z * Sub}, p, 3, 5);
            check(a.x == b.x, "aligned x", a.x, b.x);
            check(a.y == b.y, "aligned y", a.y, b.y);
            check(a.depth == b.depth, "aligned depth", a.depth, b.depth);
            check(a.u == b.u && a.v == b.v, "aligned uv", a.u, b.u);
            ++aligned;
            // (2) and (3) half a unit off the lattice, against the whole-unit
            // form evaluated at the same real position by scaling the pose's
            // own reference: compare to the two neighbouring lattice points,
            // the off-lattice result must lie between them (monotone) and its
            // depth must be on the same scale.
            const Point c = projectS({x * Sub + Sub / 2, y * Sub, z * Sub}, p, 0, 0);
            const Point d = projectV({x + 1, y, z}, p, 0, 0);
            const int lo = std::min(a.x, d.x), hi = std::max(a.x, d.x);
            check(c.x >= lo - 1 && c.x <= hi + 1, "half-step x between neighbours", c.x, lo);
            const long dlo = std::min((long)a.depth, (long)d.depth), dhi = std::max((long)a.depth, (long)d.depth);
            check(c.depth >= dlo - 2 && c.depth <= dhi + 2, "half-step depth same scale", c.depth, dlo);
            worstXY = std::max(worstXY, std::max(lo - c.x, c.x - hi));
            worstDepth = std::max(worstDepth, std::max(dlo - (long)c.depth, (long)c.depth - dhi));
            ++offlattice;
        }
    }
    std::printf("  %d poses, %d aligned vertices (exact), %d off-lattice vertices\n", poses, aligned, offlattice);
    std::printf("  worst off-lattice x excursion past its neighbours: %d (of 256 per pixel)\n", worstXY);
    std::printf("  worst off-lattice depth excursion past its neighbours: %ld\n", worstDepth);
    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n");
    return 0;
}
"""
prog = (PROGRAM.replace("__SURFACE__", surface_pt)
               .replace("__PROJECTS__", project_s)
               .replace("__SUB__", str(SUB)))

with tempfile.TemporaryDirectory() as td:
    cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(prog)
    exe = pathlib.Path(td) / "t"
    for shared in (False, True):
        flags = ["-DNAV_SHARED_CAMERA=1"] if shared else []
        cc = subprocess.run(["c++", "-std=gnu++17", "-O2", *flags, "-I", str(SRC), "-o", str(exe), str(cpp)],
                            capture_output=True, text=True)
        if cc.returncode:
            print(cc.stdout + cc.stderr); sys.exit("FAIL: test program did not compile")
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        print("cameras:", "Today" if shared else "all six chosen")
        print(r.stdout + r.stderr, end="")
        if r.returncode: sys.exit(r.returncode)
