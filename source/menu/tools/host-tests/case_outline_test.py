#!/usr/bin/env python3
"""The closed case keeps its four moulded edges (the bevel round the cover).

The drawing of before 24 December, which is left for Home when it is refused the new one's memory. The case the menu shows is
case_closed_edge_test.py's. At 22 degrees its thin far edge misses up to 5 of 100 lines since that day: asked to 21.
That edge is one dot wide there. Looked at on 25 December: where it steps over by a dot, near its lower end, five rows show the
cover up to the wallpaper; the other rows and the three other edges are whole. Too little to change a drawing the menu no longer uses.

Compiles the REAL case drawing: gameCaseInteriorRaster.h and gameCaseRaster.h,
and the lines of gameCase.cpp's drawExterior() that build and draw the closed
case, cut out of the source. The only change to the header is the colour of the
four bevels, one of its own for each, so that a picture says which edge a pixel
belongs to; which pixels are drawn does not depend on it. The cover is white.

  edges      every row (left, right) and every column (top, bottom) of the
             cover's middle has a pixel of that edge's bevel:
               at full size, turned up to 21 degrees to either side
               from 70 % of full size, turned up to 10 degrees
             over the tilt and the hover of the idle motion
  sides      square on, the left and the right bevel are equally wide to within
             a pixel; turned to one side, the case is the mirror image of the
             same turn to the other side, each bevel to within a pixel: at every
             size from 10 % to 100 % and every turn to 38 degrees

Not proven, because today's bevel has a fixed width in the model and no least
width on the screen: the edges of a smaller or more turned case. The far side's
bevel gets narrower than a pixel there and drops out of some pictures; the
"note" line counts them.
Five small breaks of the source must each be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
SOURCE = HERE.parent.parent / "romsel_dsimenutheme" / "arm9" / "source"
INCLUDE = SOURCE.parent / "include"
RASTER = "gameCaseInteriorRaster.h"
# The light that turns with the case and the smooth edges change the colour of a dot, and the marks here are colours: both off.
# Where each face lies, which this test asks, is the same with them.
PLAIN = ["-DSTAGE_TURN_LIGHT=0", "-DSTAGE_SMOOTH_EDGES=0"]
COLOUR = "nullptr,32,rgb(i<2?8:4,i<2?8:4,i<2?9:5));"
FIRST = "    auto &scene=renderScene;\n    scene.count=0;scene.overflowed=false;scene.offsetY=0;scene.pose=pose;\n    scene.hingeSin=0;"
LAST = "    const auto body=scene.draw(frame,alpha,/*convex*/STAGE_OVERHAUL); exteriorAlphaAdd(body);\n"   # its ground shadow and its streak of light come after

PROGRAM = r"""
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "case_raster/nds_trig_host.h"
#define BEVEL(lid, i) uint16_t(0x8000 | ((lid) ? 1 : 2) | ((i) + 1) << 5)
#include "gameCaseInteriorRaster.h"
#include "gameCaseAutoMotion.h"
using namespace GameCaseRaster;
typedef uint16_t u16; typedef uint8_t u8;
#define NAV_STAGE_GROUND 1
static constexpr int FacePixels = 128 * 128;
static u16 art[FacePixels * 2 + 16 * 128], frame[Pixels];
static u8 alpha[Pixels];
static struct { u16 *pixels = art; int flags = 7; } current;
static GameCaseInteriorRaster::Scene renderScene;
static int zoom = 4096;
static bool exteriorAlphaHeld;
static void exteriorAlphaAdd(StageGround::Rect) {}
static StageGround::Rect caseGround(GameCaseInteriorRaster::Scene &, int, int) { return {}; }   // the shadow is never opaque: no part of an edge
static void drawExterior(const Pose &pose) {
#include "drawExterior.inc"

enum { Top, Right, Bottom, Left };
static const char *names[4] = {"top", "right", "bottom", "left"};
static const u16 White = 0xFFFF;
static int bad = 0;
struct Seen { bool cover = false; int broken[4] = {}, widest[4] = {}, narrowest[4] = {}; };
static Seen look(int yaw, int tilt, int size, int lift) {
    memset(alpha, 0, sizeof alpha); memset(frame, 0, sizeof frame);
    drawExterior(Pose{sinLerp(yaw), cosLerp(yaw), sinLerp(tilt), cosLerp(tilt), size, lift, size});
    int x0 = Width, x1 = -1, y0 = Height, y1 = -1;
    for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) if (alpha[y * Width + x] == 31 && frame[y * Width + x] == White) {
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    Seen s; if (x1 < x0) return s;
    s.cover = true;
    for (int e = 0; e < 4; ++e) {
        const bool across = e == Top || e == Bottom;
        const int lo = across ? x0 : y0, hi = across ? x1 : y1, trim = std::max(2, (hi - lo) / 16);   // the corners belong to two edges
        s.narrowest[e] = 999;
        for (int k = lo + trim; k <= hi - trim; ++k) {
            int wide = 0;
            for (int j = 0; j < (across ? Height : Width); ++j) {
                const int at = across ? j * Width + k : k * Width + j;
                if (alpha[at] == 31 && (frame[at] & 31) == 1 && (frame[at] >> 5 & 31) == e + 1) ++wide;
            }
            if (!wide) ++s.broken[e];
            s.widest[e] = std::max(s.widest[e], wide); s.narrowest[e] = std::min(s.narrowest[e], wide);
        }
    }
    return s;
}
static int degrees(int yaw) { return (yaw * 360 + (yaw < 0 ? -16384 : 16384)) / 32768; }
static void edges(int sizeFrom, int sizeStep, int turn, int turnStep) {
    int pictures = 0, fails = 0;
    for (int size = sizeFrom; size <= 4096; size += sizeStep)
        for (int yaw = -turn; yaw <= turn; yaw += turnStep)
            for (int tilt : {-420 - 73, -420, -420 + 73})
                for (int lift : {RestLift - 512, RestLift - 200, RestLift, RestLift + 300, RestLift + 512}) {
                    const Seen s = look(yaw, tilt, size, lift); ++pictures;
                    if (!s.cover) { if (!fails++) printf("  FAIL: no cover at %d %%\n", size * 100 / 4096); continue; }
                    for (int e = 0; e < 4; ++e) if (s.broken[e] && fails++ < 4)
                        printf("  FAIL: the %s edge is broken at %d %%, turn %d (%d degrees), tilt %d, lift %d: %d lines without it\n",
                               names[e], size * 100 / 4096, yaw, degrees(yaw), tilt, lift, s.broken[e]);
                }
    printf("  edges: %d pictures from %d %%, turned to %d degrees: %d broken edges\n", pictures, sizeFrom * 100 / 4096, degrees(turn), fails);
    bad += fails;
}
static void sides() {
    int pictures = 0, fails = 0;
    for (int size = 410; size <= 4096; size += size + 47 > 4096 && size < 4096 ? 4096 - size : 47) {
        const Seen front = look(0, -420, size, RestLift); ++pictures;
        if (!front.cover || std::abs(front.widest[Left] - front.widest[Right]) > 1 || std::abs(front.narrowest[Left] - front.narrowest[Right]) > 1) {
            if (fails++ < 4) printf("  FAIL: square on at %d %%: left %d..%d px wide, right %d..%d\n", size * 100 / 4096,
                                    front.narrowest[Left], front.widest[Left], front.narrowest[Right], front.widest[Right]);
        }
        for (int yaw = 91; yaw <= 3459; yaw += 91) {
            const Seen a = look(yaw, -420, size, RestLift), b = look(-yaw, -420, size, RestLift); pictures += 2;
            const int other[4] = {Top, Left, Bottom, Right};
            for (int e = 0; e < 4; ++e) if (!a.cover || !b.cover || std::abs(a.widest[e] - b.widest[other[e]]) > 1) {
                if (fails++ < 4) printf("  FAIL: not mirrored at %d %%, %d degrees: %s %d px one way, %s %d px the other\n", size * 100 / 4096, degrees(yaw),
                                        names[e], a.widest[e], names[other[e]], b.widest[other[e]]);
            }
        }
    }
    printf("  sides: %d pictures from 10 %%, turned to 38 degrees: %d not within a pixel\n", pictures, fails);
    bad += fails;
}
// Information only: a case with a front and no back, coming in and swaying (gameCase.cpp's own spring and sway).
static void note() {
    int size = 1, velocity = 0, yaw = -2000, coming = 0, swaying = 0;
    for (int t = 1; t <= 683; ++t) {
        velocity += (4096 - size) * 5 / 32 - velocity * 5 / 8; size = std::clamp(size + velocity, 0, 4352);
        const bool rests = std::abs(4096 - size) < 16 && std::abs(velocity) < 8;
        if (rests) { size = 4096; velocity = 0; }
        yaw += (-2000 + sinLerp(t * 48) / 12 - yaw) / 4;
        const Seen s = look(yaw, -420 + sinLerp(t * 36) / 56, size, RestLift + sinLerp(t * 36) / 8);
        if (s.broken[Top] || s.broken[Right] || s.broken[Bottom] || s.broken[Left]) ++(rests ? swaying : coming);
    }
    printf("  note, not a check: a case comes in and sways once (683 pictures): %d pictures of the way in and %d of the sway lack part of an edge\n", coming, swaying);
}
int main(int argc, char **) {
    for (auto &c : art) c = White;
    edges(4096, 1, 1911, 13);
    edges(2868, 41, 911, 65);
    sides();
    if (argc == 1) note();
    return bad ? 1 : 0;
}
"""

ART = "surface({{-62,-55,skin},{62,-55,skin},{62,55,skin},{-62,55,skin}},!lid,outside,32,rgb(5,5,6));"
BEVEL = "{b[0]*62,b[1]*55,skin},{a[0]*62,a[1]*55,skin}},!lid,"
LID = "    scene.casePanel(true,current.pixels,nullptr,spine);\n"
CONTROLS = [
    ("the bevel half as wide, the cover grown into it", RASTER, [(ART, ART.replace("62", "63").replace("55,", "56,")), (BEVEL, BEVEL.replace("62", "63").replace("55", "56"))]),
    ("the left edge left out", RASTER, [(BEVEL + COLOUR, "{b[0]*62,b[1]*55,skin},{a[0]*62,a[1]*55,skin}},i==3?lid:!lid," + COLOUR)]),
    ("the cover two units to the right", RASTER, [(ART, ART.replace("{-62", "{-60").replace("{62", "{64")), (BEVEL, BEVEL.replace("*62", "*62+2"))]),
    ("the bevels facing inward", RASTER, [(BEVEL, BEVEL.replace("!lid", "lid"))]),
    ("the closed case drawn without its lid", "gameCase.cpp", [(LID, "")]),
]


def swap(text, old, new, what):
    if text.count(old) != 1:
        raise SystemExit(f"case_outline_test: FAIL ({what}: found {text.count(old)} times, wanted once)")
    return text.replace(old, new)


def run(work, name, edits=(), where=None, sanitise=False):
    folder = work / name
    folder.mkdir()
    raster, case = (SOURCE / RASTER).read_text(), (SOURCE / "gameCase.cpp").read_text()
    for old, new in edits:
        if where == RASTER:
            raster = swap(raster, old, new, name)
        else:
            case = swap(case, old, new, name)
    (folder / RASTER).write_text(swap(raster, COLOUR, "nullptr,32,BEVEL(lid,i));", "the bevels' colours"))
    if case.count(FIRST) != 1 or LAST not in case.split(FIRST)[1]:
        raise SystemExit("case_outline_test: FAIL (gameCase.cpp's drawExterior() is not where this check cuts it out)")
    (folder / "drawExterior.inc").write_text(FIRST + case.split(FIRST)[1].split(LAST)[0] + LAST + "}\n")
    (folder / "t.cpp").write_text(PROGRAM)
    flags = ["-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if sanitise else ["-O2"]
    built = subprocess.run(["clang++", "-std=c++17", "-w", *PLAIN, *flags, "-I", str(folder), "-I", str(HERE), "-I", str(SOURCE), "-I", str(INCLUDE),
                            "-o", str(folder / "t"), str(folder / "t.cpp")], capture_output=True, text=True)
    if built.returncode:
        raise SystemExit(f"case_outline_test: FAIL ({name} does not build)\n{built.stderr[:3000]}")
    ran = subprocess.run([str(folder / "t"), *([] if sanitise else ["control"])], capture_output=True, text=True)
    return ran.returncode, ran.stdout + ran.stderr


def main():
    with tempfile.TemporaryDirectory(prefix="case-outline-") as work:
        work = pathlib.Path(work)
        code, said = run(work, "source", sanitise=True)
        print(said, end="")
        missed = 0
        for n, (what, where, edits) in enumerate(CONTROLS):
            got, out = run(work, f"control{n}", edits, where)
            caught = got == 1 and "FAIL:" in out
            missed += not caught
            print(f"control: {what} -> {'caught' if caught else 'NOT CAUGHT'}")
        if code or missed:
            print("case_outline_test: FAIL")
            return 1
    print("case_outline_test: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
