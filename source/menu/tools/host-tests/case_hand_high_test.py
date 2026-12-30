#!/usr/bin/env python3
"""The Game Card in the hand (gameCaseItem.h, place()): however near and however turned, all of it is on the stage; it goes there evenly, without a
step; and at its usual size and smaller, as the start and the end of a game show it, it is where it always was. Two broken ones must be refused."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
MAIN = r'''
#include "gameCaseItem.h"
#include <cmath>
#include <cstdio>
using namespace GameCaseItem;
struct Trig { int sin(int a) const { return int(std::lround(std::sin(a * M_PI / 16384) * 4096)); } int cos(int a) const { return int(std::lround(std::cos(a * M_PI / 16384) * 4096)); } };
struct Box { int top = 1 << 30, bottom = -(1 << 30); };
static Placement at(int yaw, int zoom, int e = 4096) {
    const Trig trig; Pose base{0, 4096, 0, 4096, 4096, GameCaseRaster::RestLift, 4096}; Held h{}; h.yaw = yaw; h.zoom = zoom;
    auto p = place(trig, openCase(trig, base, 4096, 512, 1664, GameCaseRaster::RestLift), 1, e, h); p.pose.camera = StageCamera::profile(StageCamera::Kind::Card); return p;
}
static Box seen(const Placement &p) {                              // Q8 rows of the stage
    Box b; for (int i = 0; i < 8; ++i) { const auto q = GameCaseInteriorRaster::surfacePoint({i & 1 ? 17 : -17, i & 2 ? 18 : -18, i & 4 ? p.z1 : p.z0}, p.pose, 0, 0); b.top = std::min(b.top, int(q.y)); b.bottom = std::max(b.bottom, int(q.y)); }
    return b;
}
int main() {
    int least = 1 << 30, most = 0, step = 0;
    for (int yaw = 0; yaw < 32768; yaw += 128) {
        int last = 0;
        for (int zoom = GameCaseHandling::ZoomMin; zoom <= GameCaseHandling::ZoomMax; zoom += 50) {
            const auto p = at(yaw, zoom); const Box b = seen(p); const int middle = (b.top + b.bottom) / 2; least = std::min(least, b.top); most = std::max(most, b.bottom);
            if (last) step = std::max(step, std::abs(middle - last)); last = middle;
            if (zoom <= 4096 && std::abs(p.pose.lift - GameCaseRaster::RestLift) > 64) { printf("at its usual size it hovers at %d, not %d (yaw %d, zoom %d)\n", p.pose.lift, GameCaseRaster::RestLift, yaw, zoom); return 1; }
        }
    }
    printf("case_hand_high_test: rows %.1f to %.1f of %d; its middle moves by %.2f rows in one refresh at most\n", least / 256., most / 256., GameCaseRaster::Height, step / 256.);
    if (least < 256 || most > (GameCaseRaster::Height - 1) * 256) { puts("it is cut off"); return 1; }
    if (step > 256) { puts("it jumps"); return 1; }
    return 0;
}
'''
def run(text):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'gameCaseItem.h').write_text(text); (d / 'main.cpp').write_text(MAIN)
        subprocess.run(['c++', '-std=c++20', '-O1', '-w', '-D_USE_MATH_DEFINES', '-I', str(d), '-I', str(SRC), '-I', str(ROOT / 'tools/host-tests/shim'), str(d / 'main.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
good = (SRC / 'gameCaseItem.h').read_text(); r = run(good); assert r.returncode == 0, r.stdout + r.stderr; print(r.stdout, end='')
a = 'GameCaseRaster::RestLift * (8192 - held.zoom) / 4096'; assert good.count(a) == 1
for name, b in (('it hovers as before (until 25 December)', 'GameCaseRaster::RestLift'), ('it falls to the ground at once', '-GameCaseRaster::RestLift * 2')):
    x = run(good.replace(a, b)); assert x.returncode, name + ': not noticed'; print('refused:', name, '-', x.stdout.strip().splitlines()[-1])
