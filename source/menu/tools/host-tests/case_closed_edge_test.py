#!/usr/bin/env python3
"""The closed case of 24 December (caseBody.h on caseStage.h) shows its whole edge round the cover.

Compiles the REAL drawing, CaseStage::closed, unchanged, and judges only its pictures. Each pose is drawn four times: with a
white and a black cover, over a green and a violet wallpaper. How far a dot follows the cover is the cover's share of it, how far
it follows the wallpaper is the wallpaper's, and the rest is the case's plastic. The stage holds rubbish before every picture.

  rubbish   no dot of it is left
  closed    nowhere, corners included, does a dot that is all but cover touch one that is all but wallpaper (85 of 100)
  wide      in every row and every column of the cover's middle the plastic on that side is at least LEAST dots wide, added up
            over the dots it shares
  true      how wide it is on average is what the case's measures (128 by 114, 14 deep; the cover 1.9 inside) give when they
            are projected here once more, to within NEAR dots

over two kinds of poses:
  moved     the menu's own motion (caseMove.h): it comes to rest, sways and shows its back by itself for 1600 refreshes; turned
            by hand all the way round, held closer (1.5) and away (0.75). A cover turned more than 42 degrees away is left out:
            the far rim is by its measures under half a dot wide there
  grid      turned -42 to 42 degrees by 2, tilt -10 to 2 by 3, at 0.75, 1 and 1.5 of its size
What this does not ask: the film's gleam (switched off), the pictures on spine and opening side, the shadow, the open case.
Breaks of the source that must each be caught: see CONTROLS.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
SOURCE = HERE.parent.parent / "romsel_dsimenutheme" / "arm9" / "source"

PROGRAM = r"""
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "caseStage.h"
#include "caseMove.h"
using namespace CaseBody;
static constexpr int W = 256, H = 192, Row = CaseStage::Row, Tall = CaseStage::Rows;
static constexpr float LEAST = LEAST_DOTS, NEAR = NEAR_DOTS;
static constexpr uint16_t Rubbish = 0x801F, Wall[2] = {0x83E0, 0xFC1F};   // red; green, violet
static uint16_t stage[W * H], wall[W * H], cover[128 * 128], shot[4][W * H];
static uint32_t strength[StageUnder::Kept::Room / 4 + 1];
static int16_t solidLeft[Tall], solidRight[Tall];
static StageCompose::Covered covered;
static StageUnder::Kept kept;
static int green(uint16_t c) { return c >> 5 & 31; }
static int red(uint16_t c) { return c & 31; }
static int blue(uint16_t c) { return c >> 10 & 31; }
static int bad = 0, told = 0, pictures = 0;
static float least = 99, off = 0;
static void picture(const Pose &p, uint16_t paper, uint16_t behind, uint16_t *to) {
    for (auto &c : cover) c = paper;
    for (auto &c : wall) c = behind;
    for (auto &c : stage) c = Rubbish;
    kept.valid = false; kept.strength = strength; for (int y = 0; y < Tall; ++y) { covered.x0[y] = -CaseStage::Column; covered.x1[y] = W - CaseStage::Column; }   // the last picture may have been anywhere
    CaseStage::To t{stage + Row * W + CaseStage::Column, nullptr, wall + Row * W + CaseStage::Column, nullptr, covered, kept, StageShadow::law(0, 0, StageShadow::Behind), solidLeft, solidRight};
    CaseStage::closed(t, p, Art{cover, cover, nullptr, nullptr});
    memcpy(to, stage, sizeof stage);
}
struct D2 { double x, y; };
static D2 project(const Pose &p, double x, double y, double z) {   // written here once more, on purpose not the header's
    const double cy = cos(p.yaw), sy = sin(p.yaw), ct = cos(p.tilt), st = sin(p.tilt), cr = cos(p.roll), sr = sin(p.roll);
    const double X1 = x * cy + z * sy, Z1 = -x * sy + z * cy, Y2 = y * ct - Z1 * st, Zy = y * st + Z1 * ct;   // yaw, then tilt, then roll
    const double Xy = X1 * cr - Y2 * sr, Yt = X1 * sr + Y2 * cr;
    const double k = p.scale * 1536. / (1536. + Zy + p.z); return {128 + p.x + Xy * k, 100 + p.y + Yt * k};
}
static void fail(const Pose &p, const char *what, float a, float b) {
    ++bad; if (told++ < 6) printf("  FAIL: %s (%.2f, %.2f) at yaw %.1f tilt %.1f roll %.1f z %.0f\n", what, a, b, p.yaw / Deg, p.tilt / Deg, p.roll / Deg, p.z);
}
static void judge(const Pose &p) {
    ++pictures;
    for (int i = 0; i < 4; ++i) picture(p, i & 1 ? 0x8000 : 0xFFFF, Wall[i >> 1], shot[i]);
    static float ofCover[W * H], ofWall[W * H], plastic[W * H]; int full = 1; bool rubbish = false;
    for (int i = Row * W; i < (Row + Tall) * W; ++i) {
        full = std::max(full, green(shot[2][i]) - green(shot[3][i]));   // the light on the paper: how far white is from black
        for (auto &s : shot) rubbish |= s[i] == Rubbish;
    }
    if (rubbish) fail(p, "rubbish is left on the stage", 0, 0);
    int x0 = W, x1 = -1, y0 = H, y1 = -1;
    for (int y = Row; y < Row + Tall; ++y) for (int x = 0; x < W; ++x) {
        const int i = y * W + x;
        ofCover[i] = std::min(1.f, float(green(shot[2][i]) - green(shot[3][i]) + red(shot[0][i]) - red(shot[1][i])) / (2 * full));
        ofWall[i] = std::clamp((green(shot[1][i]) - green(shot[3][i]) + red(shot[3][i]) - red(shot[1][i]) + blue(shot[3][i]) - blue(shot[1][i])) / 93.f, 0.f, 1.f);
        plastic[i] = std::max(0.f, 1 - ofCover[i] - ofWall[i]); if (plastic[i] < .1f) plastic[i] = 0;   // 31 steps a colour, and the light's grain
        if (ofCover[i] > .9f) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    }
    if (x1 < x0) { fail(p, "no cover", 0, 0); return; }
    for (int y = Row + 1; y < Row + Tall - 1; ++y) for (int x = 1; x < W - 1; ++x) {
        const int i = y * W + x; if (ofCover[i] < .85f) continue;
        for (int j : {i - 1, i + 1, i - W, i + W}) if (ofWall[j] > .85f) { fail(p, "cover touches wallpaper at", x, y); x = W; y = H; break; }
    }
    // the cover's middle: far enough from its corners that roll and tilt never bring one in
    const bool front = cos(p.yaw) > 0; const double zp = front ? -7 : 7, zr = front ? -390 / 64. : 390 / 64.;
    const int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    for (int side = 0; side < 4; ++side) {
        const bool row = side < 2; const int from = row ? y0 + (y1 - y0) / 5 : x0 + (x1 - x0) / 5, to = row ? y1 - (y1 - y0) / 5 : x1 - (x1 - x0) / 5; double sum = 0; int n = 0; float thin = 99;
        // Where an edge of the case (a straight line, so its picture is one) lies in row or column `at`.
        auto lies = [&](double at, double inset, double z) { const double s = side % 2 ? 1 : -1; D2 q[2]; for (int e = 0; e < 2; ++e) { const double u = e ? 40 : -40; q[e] = row ? project(p, s * (front ? 1 : -1) * (64 - inset), u, z) : project(p, u, s * (57 - inset), z); }
            const double t = row ? (at - q[0].y) / (q[1].y - q[0].y) : (at - q[0].x) / (q[1].x - q[0].x); return row ? q[0].x + (q[1].x - q[0].x) * t : q[0].y + (q[1].y - q[0].y) * t; };
        double want = 0; bool outside = false;
        for (int k = from; k <= to; ++k) {
            const double a = lies(k + .5, 0, zr), b = lies(k + .5, 0, -zr), c = lies(k + .5, .9, zp), paper = lies(k + .5, 1.9, zp), rim = side % 2 ? std::max({a, b, c}) : std::min({a, b, c}); want += fabs(rim - paper);
            // a case held close may run off the stage: a side that is not wholly on it is not asked
            if (row ? rim < 1 || rim > W - 1 : rim < Row + 1 || rim > Row + Tall - 1) outside = true;
            float w = 0; if (row) for (int x = side ? cx : 0; x < (side ? W : cx); ++x) w += plastic[k * W + x]; else for (int y = side == 3 ? cy : Row; y < (side == 3 ? Row + Tall : cy); ++y) w += plastic[y * W + k];
            thin = std::min(thin, w); sum += w; ++n;
        }
        if (outside) continue;
        static const char *thinName[4] = {"the left edge is thin", "the right edge is thin", "the upper edge is thin", "the lower edge is thin"}, *offName[4] = {"the left edge has another width", "the right edge has another width", "the upper edge has another width", "the lower edge has another width"};
        if (n < 8) continue; want /= n;
        least = std::min(least, thin); if (thin < LEAST) fail(p, thinName[side], thin, LEAST);
        const float is = sum / n; if (fabsf(is - float(want)) > off) off = fabsf(is - float(want)); if (fabsf(is - float(want)) > NEAR) fail(p, offName[side], is, want);
    }
}
int main() {
    CaseBody::look.gloss = 0;
    auto seen = [](const Pose &p) { return fabsf(cosf(p.yaw)) > .743f; };
    { CaseMove::Body b; GameCaseHandling::Hands none{}; for (int t = 0; t < 1600; ++t) { b.tick(none, true, false, true, false); const Pose p = b.pose({}); if (t % EVERY == 0 && seen(p)) judge(p); } }
    for (int zoom : {0, 1, -1}) { CaseMove::Body b; GameCaseHandling::Hands h{}; for (int t = 0; t < 420; ++t) { h.zoom = t < 140 ? zoom : 0; h.turn = t < 150 ? 0 : t < 330 ? 1 : 0; b.tick(h, false, false, true, false); const Pose p = b.pose({}); if (t % EVERY == 0 && seen(p)) judge(p); } }
    const int moved = pictures;
    for (float zoom : {.75f, 1.f, 1.5f}) for (int yaw = -42; yaw <= 42; yaw += 2) for (int tilt = -10; tilt <= 2; tilt += 3) { Pose p; p.yaw = yaw * Deg; p.tilt = tilt * Deg; p.z = Eye * (1 / zoom - 1); judge(p); }
    printf("  %d pictures of the menu's motion, %d of the grid: %d faults; thinnest %.2f dots, furthest from the measures %.2f\n", moved, pictures - moved, bad, least, off);
    return bad ? 1 : 0;
}
"""
LEAST, NEAR = .35, .3   # on kit j12n (509912254): thinnest 0.41, furthest 0.18

BODY = "caseBody.h"
CONTROLS = [
    ("the cover grown to the case's rim", BODY, "outlineAt(c, 1.9f, 3.0f, 2.6f);", "outlineAt(c, .2f, 3.0f, 2.6f);"),
    ("the cover one unit to the right", BODY, "px[i] = int16_t(c[i].x * 64);", "px[i] = int16_t(c[i].x * 64 + 64);"),
    ("the shell a unit smaller", BODY, "outlineAt(a, 0); outlineAt(b, .9f);", "outlineAt(a, 1); outlineAt(b, 1.3f);"),
    ("the case half as deep", BODY, "zs = front ? -390 : 390;", "zs = front ? -195 : 195;"),
    ("a wall towards us left out of the outline", BODY, "wall[i] = turned(pf[j], pf[i], pb[i]);", "wall[i] = false;"),
    ("the wallpaper keeps free more than the cover fills", "caseStage.h", "holes[h++] = {y0, y1, p.a + Row, p.b + Row};", "{ static int16_t a[Rows], b[Rows]; for (int y = 0; y < Rows; ++y) { a[y] = int16_t(p.a[y + Row] - 24); b[y] = int16_t(p.b[y + Row] + 24); } holes[h++] = {y0, y1, a, b}; }"),
]


def run(work, name, where=None, old=None, new=None, sanitise=False):
    folder = work / name
    folder.mkdir()
    for f in ("caseBody.h", "caseStage.h", "caseOpen.h", "caseMove.h", "caseLid.h", "caseInside.h"):   # beside each other, so that a changed one is the one that is read
        text = (SOURCE / f).read_text()
        if f == where:
            if text.count(old) != 1:
                raise SystemExit(f"case_closed_edge_test: FAIL ({name}: its line is there {text.count(old)} times in {f}, wanted once)")
            text = text.replace(old, new)
        (folder / f).write_text(text)
    (folder / "t.cpp").write_text(PROGRAM)
    flags = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize=shift", "-fno-sanitize-recover=all", "-DEVERY=3"] if sanitise else ["-O2", "-DEVERY=9"]
    built = subprocess.run(["clang++", "-std=c++17", "-w", *flags, "-DSTAGE_ROOM_FIXED", f"-DLEAST_DOTS={LEAST}", f"-DNEAR_DOTS={NEAR}", "-I", str(folder), "-I", str(SOURCE), "-I", str(SOURCE.parent / "include"),
                            "-I", str(HERE), "-o", str(folder / "t"), str(folder / "t.cpp")], capture_output=True, text=True)
    if built.returncode:
        raise SystemExit(f"case_closed_edge_test: FAIL ({name} does not build)\n{built.stderr[:3000]}")
    ran = subprocess.run([str(folder / "t")], capture_output=True, text=True)
    return ran.returncode, ran.stdout + ran.stderr


def main():
    with tempfile.TemporaryDirectory(prefix="case-closed-edge-") as work:
        work = pathlib.Path(work)
        code, said = run(work, "source", sanitise=True)
        print(said, end="")
        missed = 0
        for n, (what, where, old, new) in enumerate(CONTROLS):
            got, out = run(work, f"control{n}", where, old, new)
            caught = got == 1 and "FAIL:" in out
            missed += not caught
            print(f"control: {what} -> {'caught' if caught else 'NOT CAUGHT'} {out.strip().splitlines()[-1] if out.strip() else ''}")
        if code or missed:
            print("case_closed_edge_test: FAIL")
            return 1
    print("case_closed_edge_test: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
