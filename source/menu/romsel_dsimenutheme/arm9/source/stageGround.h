#pragma once
// THE GROUND: one floor per view and one ground-shadow law for every 3D object
// on the top screen - the game case, the Game Card and the manual in hand, the
// folder, the app plaque and the Back arrow, and anything added later.
//
// What the owner asked for (2026-09-22), and where each part of it lives:
//   * "A shadow stays on the floor; height changes its size, softness and
//     darkness, never its place on the floor (only horizontal motion of the
//     object moves it)." -> cast(): the footprint is dropped from the object's
//     REST height, so the hover, the idle bob, the A/B lift and the hop never
//     move it; the object's CURRENT height feeds only tone().
//   * "An object never touches or passes through its floor, and never looks
//     cramped against its own shadow." -> one floor line per view, placed from
//     every object's measured envelope (Floor* below); each object is placed
//     on it (floorY), and tools/host-tests/stage_ground_test.cpp sweeps every
//     envelope and fails below MinClearRows.
//   * "One light for everything." -> stageLight.h, the owner's pick. The floor
//     is the one named exception (below, "the floor's light"): the ground takes
//     the light's DIRECTION from StageLight, so every ground shadow falls to the
//     left and back like every other shadow, but not its 13-degree elevation.
//   * Everything changes smoothly: every number here is a continuous function
//     of the pose; nothing is picked from a list or switched at a threshold.
//
// THE MODEL, in the order a shadow is made:
//   CAMERA   An input, like the floor line: the projection the object's body is
//            drawn with (Camera, below). Today every kind passes the one shared
//            camera - level, eye line at arena row 80, 1024 units back - so the
//            floor, a level plane some 60 rows below the eye line, is seen at a
//            grazing 3-4 degrees and every footprint is a thin band. (The
//            objects lean back on their own - TiltRest, the case's -420 - and
//            float about eye level, so they are seen a little from below.
//            Nothing here changes how any object is drawn.)
//   FLOOR    One line per view, fixed in the arena. The line is where the point
//            straight under an object's origin lands, whatever the object's size.
//            The one exception is the player's zoom in Details, which is a camera
//            move: the floor zooms about the eye line with the object, so nothing
//            can be zoomed through its floor (floorRow()).
//   CAST     The object's own hull points, turned and tilted exactly as its body
//            is, dropped straight down onto the floor and shifted toward the
//            light's far side by a quarter of the object's REST height (the
//            floor's light, below), and projected by the same camera. A turn, a
//            lean or a fold changes the footprint; a lift does not.
//   TONE     From the height of the object's lowest point above the floor NOW:
//            higher is lighter, with a wider soft edge and a smaller dark core
//            (contact hardening). Continuous by construction.
//   DRAW     The footprint's own outline, column by column: each column's top
//            and bottom from the outline's two edges, at least BandMinHalfT
//            either side of its middle, a horizontal soft edge from the light's
//            spread and a vertical one foreshortened by the floor. Black with
//            alpha into the arena, as every shadow here is written today, so the
//            composite is unchanged. Only the footprint's own pixels are visited.
//
// COST (counted on the host on the product's own drives and priced in
// ARM946E-S instructions from the ROM-flag listing; ds/agent-coordination-
// 20260916/shadow-floor/RESULT.md, src/groundcost.py): a cast is about 700
// plus 300 a point (8-18 points: 3-6k); a draw about 12-20k for the family's
// footprints (300-900 pixels at 8 instructions, 100-250 columns at 5-130).
// key() lets the caller skip both the draw and its composite when nothing that
// decides a pixel changed; the footprint (quarter pixel) and the tone's height
// (half pixel) are on grids fine enough that no pixel shows the step and coarse
// enough that an idle's sway and bob rarely change them.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include "gameCaseRaster.h"
#include "stageLight.h"

#ifndef STAGE_GROUND_VISIT
#define STAGE_GROUND_VISIT() ((void)0)
#endif
namespace StageGround {
using GameCaseRaster::Width; using GameCaseRaster::Height;

// ------------------------------------------------------------------ the camera
// How an object is seen: the projection its BODY is drawn with. Everything here
// that depends on it - where a floor line is placed (lowestRowQ8), how a line
// zooms (floorRow), the footprint's projection and the floor's foreshortening
// (cast) - takes the object's camera as an input, the way it takes the object's
// floor line. Nothing here assumes one camera for the whole screen: today every
// kind passes SharedCamera (NavObject::cameraFor, GameCaseInteriorRaster::
// CaseCamera, each asserted equal to the numbers its body is projected with); a
// kind that gets its own camera passes its own, and its floor line, footprint
// and shadow follow from it with no other change here. The draw and its
// rectangle are in arena pixels and never see a camera.
using Camera = StageCamera::Camera;
// The one camera every object is drawn with today: GameCaseRaster::project(),
// GameCaseInteriorRaster::surfacePoint() and NavObject's own projection (level,
// eye line at arena row 80, 1024 units back, axis down the middle column).
inline constexpr Camera SharedCamera{GameCaseRaster::CameraDistance, GameCaseRaster::ProjectionScale, 96 * 256, GameCaseRaster::CenterY * 256};
static_assert(SharedCamera.axisXQ8 == Width / 2 * 256, "the shared camera looks down the arena's middle column");
constexpr bool sameCamera(const Camera &a, const Camera &b) {
    return StageCamera::same(a,b);
}

// ------------------------------------------------------------------ the floor
// A floor line is the arena row (Q8, through the middle of a pixel row) that
// the point straight under an object's origin lands on, whatever the object's
// size. Each object has its own line, placed at compile time from its own
// geometry (floorUnder(), below, plus what its own animations reach -
// NavObject::floorFor, GameCaseInteriorRaster::CaseFloorQ8), fixed for the
// object's whole presentation. The one thing that moves a line is the player's
// zoom in Details: it brings the object toward the viewer, and its shadow comes
// toward the viewer along the floor with it (floorRow(), about the object's own
// camera's eye line).
struct Floor { int rowQ8; };
constexpr int floorRow(const Floor &f, int zoomQ12, const Camera &cam) { return cam.eyeRowQ8 + int(int64_t(f.rowQ8 - cam.eyeRowQ8) * zoomQ12 / 4096); }
// The family hover: how far above its floor line an object's lowest point sits
// at rest, in arena pixels. And the least clear rows allowed between an
// object's lowest pixel and the top of its own shadow on ANY frame of ANY of
// its animations (tools/host-tests/stage_ground_test.cpp fails below it).
constexpr int HoverPx = 15;
constexpr int MinClearRows = 5;

// Where an object's lowest point is on the arena at a given pose seen by
// `cam`, worked out at compile time (so an object's floor line is a constant,
// not a guess): the same rotation and projection as the body's
// (GameCaseInteriorRaster::surfacePoint), in floating point that never reaches
// the ROM. Angles in the platform's units.
constexpr double cRadians(int units) { return units * (6.283185307179586 / 32768.0); }
constexpr double cSin(double x) { double term = x, sum = x; for (int n = 1; n <= 12; ++n) { term *= -x * x / ((2 * n) * (2 * n + 1)); sum += term; } return sum; }
constexpr double cCos(double x) { double term = 1, sum = 1; for (int n = 1; n <= 12; ++n) { term *= -x * x / ((2 * n - 1) * (2 * n)); sum += term; } return sum; }
constexpr int lowestRowQ8(const int (*points)[3], int count, int yaw, int tilt, int scale, int liftQ8, const Camera &cam) {
    const double sy = cSin(cRadians(yaw)), cy = cCos(cRadians(yaw)), st = cSin(cRadians(tilt)), ct = cCos(cRadians(tilt));
    double lowest = -1e9;
    for (int i = 0; i < count; ++i) {
        const double x = points[i][0], y = points[i][1], z = points[i][2];
        const double rz = -x * sy + z * cy, ry = y * ct - rz * st, depth = y * st + rz * ct;
        #if !NAV_SHARED_CAMERA
        const double lifted = ry - liftQ8 / 256.0;
        const double vy = (lifted * cam.cosPitch - depth * cam.sinPitch) / 4096.0;
        const double vz = (lifted * cam.sinPitch + depth * cam.cosPitch) / 4096.0;
        const double row = cam.eyeRowQ8 / 256.0 + vy * (scale / 4096.0) * (cam.projectionScale * 16.0) / (cam.distance + vz);
#else
        const double row = cam.eyeRowQ8 / 256.0 + (ry - liftQ8 / 256.0) * (scale / 4096.0) * (cam.projectionScale * 16.0) / (cam.distance + depth);
#endif
        if (row > lowest) lowest = row;
    }
    return int(lowest * 256.0 + 0.5);
}
// A floor line HoverPx under a lowest row, through the middle of a pixel row.
constexpr int floorUnder(int lowestQ8) { return ((lowestQ8 >> 8) + HoverPx) * 256 + 128; }

// ------------------------------------------------------------------ the floor's light
// THE FLOOR'S NAMED EXCEPTION TO THE ONE LIGHT (stageLight.h).
//
// StageLight is the owner's pick for the objects: from the right and in front,
// only 13 degrees above the floor - low enough to throw a card's shadow BESIDE
// it on the folder's back. Cast onto the floor as it is, each unit of height
// would push a shadow 3 units left and 3 back: a folder hovering 15 px up would
// lay its shadow about 45 px to its left, and the standing case a streak longer
// than the screen.
//
// So the floor takes the light's DIRECTION across the floor - its azimuth,
// derived here from StageLight::X and Z and never restated - and not its
// elevation: every point is dropped straight down, and the whole footprint is
// then shifted toward the light's far side by a quarter of the object's REST
// height above the floor (5-7 px for the family at rest). The shadow stays under
// the object and falls on the same side as every other shadow on the screen.
// Rest heights only, so the hover and the lift never move it.
//
// Owner's decision, 2026-09-22: "option 2", chosen from rendered options (the
// rejected ones, and why, are in ds/agent-coordination-20260916/shadow-floor/
// RESULT.md: a steep copy of the light streaked 32-48 px past the case;
// straight down was a near-duplicate of this).
constexpr int64_t isqrt64(int64_t v) { int64_t r = 0; while ((r + 1) * (r + 1) <= v) ++r; return r; }
constexpr int AzLen = int(isqrt64(int64_t(StageLight::X) * StageLight::X + int64_t(StageLight::Z) * StageLight::Z));
constexpr int AzX = StageLight::X * 4096 / AzLen, AzZ = StageLight::Z * 4096 / AzLen;   // Q12 unit, across the floor
static_assert(StageLight::Y > 0 && AzLen > 0, "the light comes from above and from one side");
constexpr int LeanPerHeight = 1024;       // Q12: the footprint's shift per unit of rest height (a quarter)
constexpr int LeanX = AzX * LeanPerHeight / 4096, LeanZ = AzZ * LeanPerHeight / 4096;

// ------------------------------------------------------------------ the tone
// Contact hardening, in arena pixels (Q8) of height above the floor line, so a
// big object and a small one read the same at the same visual height. These
// numbers are the whole look; tuned on renders (the packet's stills/ and anim/).
constexpr int PeakAtContact = 10 * 256;    // alpha (of 31, Q8) of a shadow touching the floor
constexpr int PeakHalfQ8    = 28 * 256;    // height at which the peak has fallen to half
constexpr int PenumbraMin   = 3 * 256;     // horizontal soft edge at contact, px Q8
constexpr int PenumbraGain  = 96;          // ... plus this /256 per px of height
constexpr int PenumbraVMin  = 6 * 256;     // the vertical soft edge at contact (px Q8)...
constexpr int PenumbraVGain = 12;          // ... plus this /256 per px of height: a higher object's shadow is more diffuse
// THE BAND'S THICKNESS. The camera sees the floor at a grazing 3-4 degrees, so a
// footprint's own depth is a row or two (host renders: a hairline under the
// folder, three rows tall, that read as a line drawn on the wallpaper). A
// shadow is at least BandMinHalfT either side of its line, then softened by the
// vertical edge: about ten rows in all, a soft oval. A deep footprint (the case
// turned edge-on, 128 units of depth) is thicker than that by its own depth.
constexpr int BandMinHalfT = 2 * 256;
struct Tone { int peakQ8, penH, penV; };
GAME_CASE_ARM inline Tone tone(int heightQ8, int foreshortenQ12) {
    const int h = std::max(0, heightQ8);
    Tone t;
    t.peakQ8 = int(int64_t(PeakAtContact) * PeakHalfQ8 / (PeakHalfQ8 + h));          // halves at PeakHalfQ8, never 0
    t.penH = PenumbraMin + int(int64_t(h) * PenumbraGain >> 8);
    t.penV = std::max(PenumbraVMin + int(int64_t(h) * PenumbraVGain >> 8), int(int64_t(t.penH) * foreshortenQ12 >> 12));
    return t;
}

// ------------------------------------------------------------------ the caster
// What an object hands over to be cast.
struct Caster {
    const int (*points)[3];   // hull points, object units, the frame its mesh is built in (x right, y down, z away);
    int count;                // up to MaxPoints. Include the real lowest point: the tone is read from it.
};
constexpr int MaxPoints = 20;
// The pose, exactly as the body is drawn with it, plus the two numbers that
// say what REST is for this object: its lift and size when settled.
struct Look {
    int sinYaw, cosYaw, sinTilt, cosTilt;   // Q12, the body's own
    int scale;                               // Q12, now (presence and zoom included)
    int liftQ8;                              // now, object units Q8 (GameCaseRaster::Pose::lift)
    int restScale, restLiftQ8;               // settled
    int anchorXQ8, anchorYQ8;                // where the stage placed the object on the arena (whole pixels, Q8)
    int presence;                            // 0..4096: 4096 when the caller fades body and shadow together itself
};
// The footprint, in arena Q8 pixels: the convex outline of the points as they
// land on the floor, and the tone it is drawn in.
struct Band {
    bool valid = false;
    int n = 0; int x[MaxPoints], y[MaxPoints];   // the outline, left to right along its upper edge, back along its lower
    Tone t{};
    int alphaQ8 = 0;           // peak alpha after presence, Q8 of 31
    int heightQ8 = 0;          // the object's lowest point above the floor line now, arena px Q8
};

// Cast the footprint onto the floor line `floorQ8` (floorRow()), seen by the
// camera `cam` the object's body is drawn with.
//
// Shape and place come from the object at REST: each point's height above the
// floor is taken at the settled lift and size, so nothing that raises or
// lowers the object - hover, idle bob, A/B lift, hop, sink - moves or reshapes
// the footprint; a turn, a lean or a fold does, because it moves the points
// relative to each other. The footprint is then drawn at the object's CURRENT
// size about the point under its origin, which stays on the floor line: an
// object that grows or shrinks (arriving, leaving, opening) grows or shrinks
// its shadow in place. Tone reads the height of the object's lowest point
// NOW, measured on the screen exactly as its body is drawn.
GAME_CASE_ARM inline Band cast(const Caster &c, const Look &l, int floorQ8, const Camera &cam) {
    Band b;
    if (l.scale <= 0 || l.restScale <= 0 || c.count <= 0 || l.presence <= 0 || cam.distance <= 0) return b;
    const int64_t cam0 = int64_t(cam.distance) * 4096;
    const int64_t unit = int64_t(l.scale) * cam.projectionScale;      // Q8 px per Q12 unit, before the camera divide
    const int64_t unit0 = int64_t(l.restScale) * cam.projectionScale;
    // The floor below the settled origin, Q12 units: where the line is, seen at
    // the settled size and lift. Fixed for the object's whole presentation.
    const int64_t originRest = int64_t(cam.eyeRowQ8) + l.anchorYQ8 - int64_t(l.restLiftQ8) * 16 * unit0 / cam0;
    #if !NAV_SHARED_CAMERA
    (void)originRest;
    const int64_t row = floorQ8 - cam.eyeRowQ8 - l.anchorYQ8;
    const int64_t planeY = row * cam0 * 4096 / (unit0 * cam.cosPitch - row * cam.sinPitch);
    const int64_t fy = std::max<int64_t>(0, planeY + int64_t(l.restLiftQ8) * 16);
    int64_t refY = planeY, refZ = 0; StageCamera::view(refY,refZ,cam);
    const int refRow = int(refY * unit / (cam0 + refZ));
#else
    const int64_t fy = std::max<int64_t>(0, (floorQ8 - originRest) * cam0 / unit0);
    const int refRow = int(fy * unit / cam0);
#endif
    const int count = std::min(c.count, MaxPoints);
    // The floor's light: the whole footprint's shift toward the light's far
    // side, from the lowest point's REST height.
    int64_t lowestUp = INT64_MAX;
    for (int i = 0; i < count; ++i) {
        const int x = c.points[i][0], y = c.points[i][1], z = c.points[i][2];
        const int64_t rz = -int64_t(x) * l.sinYaw + int64_t(z) * l.cosYaw;
        const int64_t ry = int64_t(y) * l.cosTilt - (rz * l.sinTilt >> 12);
        lowestUp = std::min(lowestUp, std::max<int64_t>(0, fy - ry));
    }
    const int64_t leanX = lowestUp * LeanX >> 12, leanZ = lowestUp * LeanZ >> 12;
    // One long divide per point: the camera term's reciprocal (2^44 / camera,
    // as the body's own projectS() does), then multiplies; and the body's
    // lowest point found by comparing ratios, divided once at the end.
    auto scaled = [](int64_t v, int64_t inv) { return int(v >= 0 ? (v * inv) >> 44 : -((-v * inv) >> 44)); };
    #if NAV_SHARED_CAMERA
    const int64_t fyUnit = fy * unit;
#endif
    int64_t lowNum = 0, lowDen = 0;
    int m = 0;
    int px[MaxPoints], py[MaxPoints];
    for (int i = 0; i < count; ++i) {
        const int x = c.points[i][0], y = c.points[i][1], z = c.points[i][2];
        // The body's own rotation (GameCaseInteriorRaster::surfacePoint), Q12.
        const int64_t rx = int64_t(x) * l.cosYaw + int64_t(z) * l.sinYaw;
        const int64_t rz = -int64_t(x) * l.sinYaw + int64_t(z) * l.cosYaw;
        const int64_t ry = int64_t(y) * l.cosTilt - (rz * l.sinTilt >> 12);
        const int64_t depth = int64_t(y) * l.sinTilt + (rz * l.cosTilt >> 12);
        // Where this point is on the screen NOW, as the body draws it: its row
        // is (ry - lift) * unit / (cam0 + depth) below the eye; keep the largest.
        #if !NAV_SHARED_CAMERA
        int64_t num = ry - int64_t(l.liftQ8) * 16, bodyZ = depth;
        StageCamera::view(num,bodyZ,cam);
        const int64_t bodyCam = cam0 + bodyZ;
#else
        const int64_t bodyCam = cam0 + depth, num = ry - int64_t(l.liftQ8) * 16;
#endif
        if (bodyCam > 0 && (!lowDen || num * lowDen > lowNum * bodyCam)) { lowNum = num; lowDen = bodyCam; }
        // Straight down onto the floor, then the footprint's shift.
        const int64_t gx = rx + leanX, gz = depth + leanZ;
        #if !NAV_SHARED_CAMERA
        int64_t gy = planeY, gdepth = gz; StageCamera::view(gy,gdepth,cam);
        const int64_t camera = cam0 + gdepth;
#else
        const int64_t camera = cam0 + gz;
#endif
        if (camera <= 0) continue;
        const int64_t inv = GameCaseRaster::divide(int64_t(1) << 44, camera);
        // A quarter-pixel grid: a footprint that moves less than that (an
        // idle's sway) keeps its key, so it is neither drawn nor composited again.
        px[m] = ((cam.axisXQ8 + l.anchorXQ8 + scaled(gx * unit, inv) + 32) >> 6) * 64;
        #if !NAV_SHARED_CAMERA
        py[m] = ((floorQ8 + scaled(gy * unit, inv) - refRow + 32) >> 6) * 64;
#else
        py[m] = ((floorQ8 + scaled(fyUnit, inv) - refRow + 32) >> 6) * 64;
#endif   // the floor receding with depth, pinned at the line
        ++m;
    }
    if (m < 2 || !lowDen) return b;
    const int bottomNow = int(cam.eyeRowQ8 + l.anchorYQ8 + lowNum * unit / lowDen);
    // The footprint's outline: Andrew's monotone chain over the landed points
    // (at most 20; an insertion sort, no allocation).
    for (int i = 1; i < m; ++i) { const int ax = px[i], ay = py[i]; int j = i; while (j && (px[j - 1] > ax || (px[j - 1] == ax && py[j - 1] > ay))) { px[j] = px[j - 1]; py[j] = py[j - 1]; --j; } px[j] = ax; py[j] = ay; }
    auto turn = [&](int ox, int oy, int ax, int ay, int bx, int by) { return int64_t(ax - ox) * (by - oy) - int64_t(ay - oy) * (bx - ox); };
    int hx[2 * MaxPoints], hy[2 * MaxPoints], k = 0;
    for (int i = 0; i < m; ++i) { while (k >= 2 && turn(hx[k - 2], hy[k - 2], hx[k - 1], hy[k - 1], px[i], py[i]) <= 0) --k; hx[k] = px[i]; hy[k] = py[i]; ++k; }
    for (int i = m - 2, lower = k + 1; i >= 0; --i) { while (k >= lower && turn(hx[k - 2], hy[k - 2], hx[k - 1], hy[k - 1], px[i], py[i]) <= 0) --k; hx[k] = px[i]; hy[k] = py[i]; ++k; }
    b.n = std::min(k - 1, MaxPoints);
    for (int i = 0; i < b.n; ++i) { b.x[i] = hx[i]; b.y[i] = hy[i]; }
    if (b.n < 2) return b;
    b.heightQ8 = floorQ8 - bottomNow;
    // How much the floor foreshortens depth against width: a floor fy units
    // below the eye, seen from cam.distance, shows a unit of depth as
    // fy / cam.distance of a unit of height.
    #if !NAV_SHARED_CAMERA
    const int foreshorten = std::clamp(int(planeY / cam.distance) + cam.sinPitch, 0, 4096);
#else
    const int foreshorten = std::clamp(int(fy / cam.distance), 0, 4096);
#endif
    // The tone reads the height on a half-pixel grid, for the same reason as
    // the quarter-pixel footprint: an idle bob of a fraction of a pixel does
    // not redraw the shadow for a change no pixel would show.
    b.t = tone(((b.heightQ8 + 64) >> 7) * 128, foreshorten);
    b.alphaQ8 = int(int64_t(b.t.peakQ8) * std::clamp(l.presence, 0, 4096) >> 12);
    b.valid = b.alphaQ8 > 0;
    return b;
}

// The profile across a soft edge: 0 outside, 256 inside, a smoothstep between.
constexpr int RampN = 32;
struct RampTable { uint16_t v[RampN + 1]; };
constexpr RampTable rampTable() {
    RampTable r{};
    for (int i = 0; i <= RampN; ++i) { const int t = i * 256 / RampN; r.v[i] = uint16_t(t * t * (768 - 2 * t) / 65536); }
    return r;
}
inline constexpr RampTable Ramp = rampTable();
// The ramp at every column strength: Soft.v[c][i] is step i of a soft edge
// whose full strength is c (of 31). One byte read per soft-edge pixel, no
// multiply. Steps 0..RampN-1 only: a pixel at the ramp's end is at full strength.
struct SoftTable { uint8_t v[32][RampN]; };
constexpr SoftTable softTable() {
    SoftTable t{};
    for (int c = 0; c < 32; ++c) for (int i = 0; i < RampN; ++i) t.v[c][i] = uint8_t((Ramp.v[i] * c + 128) >> 8);
    return t;
}
inline constexpr SoftTable Soft = softTable();

struct Rect { int x0 = Width, y0 = Height, x1 = 0, y1 = 0; bool empty() const { return x0 >= x1 || y0 >= y1; } };

// Everything the footprint's pixels depend on, at the precision they depend on
// it. Equal keys draw identical pixels, so an unchanged footprint is neither
// drawn nor composited again.
inline uint32_t key(const Band &b) {
    if (!b.valid) return 0;
    uint32_t k = 2166136261u;
    auto mix = [&](int v) { k ^= uint32_t(v); k *= 16777619u; };
    for (int i = 0; i < b.n; ++i) { mix(b.x[i]); mix(b.y[i]); }
    mix(b.t.penH); mix(b.t.penV); mix(b.alphaQ8); mix(b.n);
    return k ? k : 1;
}

// Draw the footprint: black with alpha into the arena. Returns the rectangle
// it wrote.
//
// First the outline's two edges are walked left to right, one column at a
// time: each gives every column its own top or bottom (one add per column, one
// divide where an edge turns a corner). That is the real footprint, whatever
// its shape: a wide band under a case facing front, a narrow deep one under a
// case turned edge-on. The footprint is at least BandMinHalfT either side of
// its middle, softened by the vertical edge, and its ends by the horizontal one.
//
// Then each column is filled from its soft top to its soft bottom in three runs
// whose lengths come from the column's own numbers: the top soft edge, the
// core, the bottom soft edge. A soft-edge pixel is one table read and two
// stores, a core pixel two stores. Rows the soft edge leaves at zero are not
// visited, so the rectangle is only what is drawn. Nothing outside the
// footprint is visited; nothing is divided per column or per pixel.
//
// Under = the floor already holds something (the Game Card or manual in hand
// casts its shadow after the open case has been drawn): a pixel is written only
// where it makes the floor darker than the shadow already there, and never over
// a body - two shadows on one floor from one light meet as the darker of the
// two, never the lighter, and never add.
constexpr uint16_t Black = 0x8000;   // GameCaseRaster::rgb(0, 0, 0)
// The first step of a soft edge that shows at strength c: Soft.v[c][First.v[c]] > 0.
struct FirstTable { uint8_t v[32]; };
constexpr FirstTable firstTable() {
    FirstTable f{};
    for (int c = 0; c < 32; ++c) { int i = 0; while (i < RampN && !Soft.v[c][i]) ++i; f.v[c] = uint8_t(i); }
    return f;
}
inline constexpr FirstTable First = firstTable();
// Each column's y (Q8) on the outline's two edges: the first pass's output.
inline int32_t EdgeA[Width], EdgeB[Width];
// A thin column's shape at full strength (drawBand), at one sub-pixel position
// of its middle: its first row relative to the middle's row, and its alphas.
constexpr int ProfilePhases = 8, ProfileRows = 40;
struct Profile { int first, rows; uint8_t a[ProfileRows]; };
inline Profile Profiles[ProfilePhases];
// One edge, from the outline's leftmost point to its rightmost going `dir`
// round it: its y at every column centre in [px0, px1). Columns left of the
// outline take its left end, columns right of it its right end.
GAME_CASE_ARM inline void walkEdge(const Band &b, int left, int dir, int px0, int px1, int32_t *out) {
    const int n = b.n, x0q = b.x[left];
    auto next = [n, dir](int i) { i += dir; return i < 0 ? i + n : i >= n ? i - n : i; };
    int x1q = x0q;
    for (int i = 0; i < n; ++i) x1q = std::max(x1q, b.x[i]);
    int at = left;
    // A vertical left edge: start at its far end, so the first columns span it.
    for (int k = 0; k < n; ++k) { const int nx = next(at); if (b.x[nx] != x0q || nx == left) break; at = nx; }
    int x = px0;
    for (const int yl = b.y[at]; x < px1 && x * 256 + 128 <= x0q; ++x) out[x] = yl;
    // Segment by segment to the first point on the right end: the columns whose
    // centres lie in (xa, xb], each one add from the one before.
    for (int k = 0; k < n && b.x[at] < x1q; ++k) {
        const int nx = next(at), xa = b.x[at], ya = b.y[at], xb = b.x[nx], dy = b.y[nx] - ya;
        at = nx;
        if (xb <= xa) continue;
        const int last = std::min(px1 - 1, (xb - 128) >> 8);
        if (x > last) continue;
        const int slope = std::abs(dy) < 32768 ? dy * 65536 / (xb - xa)   // Q16 rows per column
                        : int(std::clamp<int64_t>(int64_t(dy) * 65536 / (xb - xa), INT32_MIN, INT32_MAX));
        int y = ya * 256 + int((int64_t(slope) * (x * 256 + 128 - xa)) >> 8);
        for (; x <= last; ++x, y += slope) out[x] = y >> 8;
    }
    for (const int yr = b.y[at]; x < px1; ++x) out[x] = yr;
}
template <bool Under>
GAME_CASE_ARM inline void put(uint16_t *pp, uint8_t *al, int a) {
    if (Under) { const int e = *al; if (a <= e || (e && *pp != Black)) return; }
    *pp = Black; *al = uint8_t(a);
}
// What a column worked out on its own needs from its band.
struct Soft3 {
    uint16_t *pixels; uint8_t *alpha;
    int alphaQ8, peakC, zPeak, penV, hV, hH, invH, invV, rowStep, x0q, x1q, fullL, fullR;
};
// One column worked out on its own (a soft end of the footprint, a deep
// column, or one at the arena's edge): its rows from the first the top soft edge
// shows to the last the bottom one shows, in three runs - the top edge while it
// is the nearer one and not yet penV in, the core while the bottom edge is
// still penV away, the rest. Returns false if nothing shows.
template <bool Under>
GAME_CASE_ARM __attribute__((noinline)) bool softColumn(const Soft3 &k, int x, int t, int u, int &top, int &bottom) {
    int c = k.peakC, z = k.zPeak;
    if (x < k.fullL || x > k.fullR) {           // horizontal: in from the outline's ends by the soft edge
        const int Xc = x * 256 + 128, inH = std::min(Xc - (k.x0q - k.hH), (k.x1q + k.hH) - Xc);
        c = std::min(31, ((Ramp.v[std::clamp(int(int64_t(inH) * k.invH >> 16), 0, RampN)] * k.alphaQ8 >> 8) + 128) >> 8);
        if (c <= 0) return false;
        z = (First.v[c] * k.penV + RampN - 1) / RampN;
    }
    const int outTop = t - k.hV, outBot = u + k.hV;
    top = std::max(0, (outTop + z + 127) >> 8); bottom = std::min(Height - 1, (outBot - z - 128) >> 8);
    if (top > bottom) return false;
    const int yA = std::max(top, std::min({bottom + 1, (outTop + k.penV + 127) >> 8, (outTop + outBot + 256) >> 9}));
    const int yB = std::max(yA, std::min(bottom, (outBot - k.penV - 128) >> 8) + 1);
    int dTop = ((top * 256 + 128) - outTop) * k.invV, dBot = (outBot - (yB * 256 + 128)) * k.invV;
    const uint8_t *soft = Soft.v[c];
    uint8_t *al = k.alpha + top * Width + x; uint16_t *pp = k.pixels + top * Width + x;
    for (int n = yA - top; n > 0; --n, dTop += k.rowStep, al += Width, pp += Width) { STAGE_GROUND_VISIT(); put<Under>(pp, al, soft[dTop >> 16]); }
    for (int n = yB - yA; n > 0; --n, al += Width, pp += Width) { STAGE_GROUND_VISIT(); put<Under>(pp, al, c); }
    for (int n = bottom + 1 - yB; n > 0; --n, dBot -= k.rowStep, al += Width, pp += Width) { STAGE_GROUND_VISIT(); put<Under>(pp, al, soft[dBot >> 16]); }
    return true;
}
template <bool Under>
GAME_CASE_ARM inline Rect drawBand(const Band &b, uint16_t *pixels, uint8_t *alpha) {
    Rect r;
    if (!b.valid || b.n < 2) return r;
    int left = 0, right = 0;
    for (int i = 1; i < b.n; ++i) { if (b.x[i] < b.x[left]) left = i; if (b.x[i] > b.x[right]) right = i; }
    Soft3 k;
    const int penH = std::max(256, b.t.penH), minT = BandMinHalfT;
    k.pixels = pixels; k.alpha = alpha; k.alphaQ8 = b.alphaQ8;
    k.penV = std::max(256, b.t.penV); k.hV = k.penV / 2; k.hH = penH / 2;
    k.x0q = b.x[left]; k.x1q = b.x[right];
    const int px0 = std::max(0, (k.x0q - k.hH) >> 8), px1 = std::min(Width, ((k.x1q + k.hH) >> 8) + 1);
    k.peakC = std::min(31, (b.alphaQ8 + 128) >> 8);   // a column's strength away from the ends
    if (px0 >= px1 || k.peakC <= 0) return r;
    walkEdge(b, left, 1, px0, px1, EdgeA);
    walkEdge(b, left, -1, px0, px1, EdgeB);
    // Positions along a soft edge, in 1/65536ths of a ramp step: per Q8 of distance.
    k.invH = (RampN << 16) / penH; k.invV = (RampN << 16) / k.penV; k.rowStep = k.invV * 256;
    const int full = RampN << 16;
    // Columns at least hFull in from both ends are at full strength: [fullL, fullR].
    const int hFull = ((RampN << 16) + k.invH - 1) / k.invH;
    k.fullL = (k.x0q - k.hH + hFull - 128 + 255) >> 8; k.fullR = (k.x1q + k.hH - hFull - 128) >> 8;
    // How far in from a soft edge's outer end its first visible row can be, at
    // strength c: at least this many Q8 (never more, so no visible row is lost).
    k.zPeak = (First.v[k.peakC] * k.penV + RampN - 1) / RampN;
    // Nearly every column of a footprint is a thin one (its own depth under
    // 2 x BandMinHalfT) at full strength, and all of those are one vertical
    // shape moved up or down: worked out once here at 8 sub-pixel positions of
    // the column's middle, each trimmed to its visible rows, and copied into
    // each such column (1/16 px from the exact shape at worst; the soft edge
    // is at least 6 px, so no pixel moves by more than a rounding).
    Profile *const prof = Profiles;
    const uint8_t *const softPeak = Soft.v[k.peakC];
    bool profiles = true;
    for (int f = 0; f < ProfilePhases && profiles; ++f) {
        const int mid = f * (256 / ProfilePhases) + 128 / ProfilePhases, outTop = mid - minT - k.hV, outBot = mid + minT + k.hV;
        const int y0 = (outTop + k.zPeak + 127) >> 8, y1 = (outBot - k.zPeak - 128) >> 8;
        int dT = ((y0 * 256 + 128) - outTop) * k.invV, dB = (outBot - (y0 * 256 + 128)) * k.invV, rows = 0;
        Profile &p = prof[f]; p.first = y0;
        for (int y = y0; y <= y1; ++y, dT += k.rowStep, dB -= k.rowStep) {
            const int d = std::min(dT, dB), a = d >= full ? k.peakC : softPeak[d >> 16];
            if (!rows && !a) { p.first = y + 1; continue; }   // the soft edge's outermost rows can round to nothing
            if (rows == ProfileRows) { profiles = false; break; }
            p.a[rows++] = uint8_t(a);
        }
        while (rows && !p.a[rows - 1]) --rows;
        p.rows = rows;
    }
    int minTop = Height, maxBottom = -1, firstX = Width, lastX = -1;
    // One column on its own; the band's thin minimum applied first.
    auto alone = [&](int x) {
        int t = EdgeA[x], u = EdgeB[x];
        if (t > u) std::swap(t, u);
        if (u - t < 2 * minT) { const int mid = (t + u) >> 1; t = mid - minT; u = mid + minT; }
        int top, bottom;
        if (!softColumn<Under>(k, x, t, u, top, bottom)) return;
        firstX = std::min(firstX, x); lastX = std::max(lastX, x);
        minTop = std::min(minTop, top); maxBottom = std::max(maxBottom, bottom);
    };
    // The soft ends on their own; between them, the thin columns from their profiles.
    const int xs = profiles ? std::max(px0, k.fullL) : px1, xe = profiles ? std::min(px1 - 1, k.fullR) : px1 - 1;
    int x = px0;
    for (; x < xs; ++x) alone(x);
    if (xs <= xe) {
        const int32_t *ea = EdgeA + xs, *eb = EdgeB + xs;
        int drawn = 0;
        for (; x <= xe; ++x) {
            int t = *ea++, u = *eb++;
            if (t > u) std::swap(t, u);
            if (u - t < 2 * minT) {
                const int mid = (t + u) >> 1;
                const Profile &p = prof[(mid & 255) / (256 / ProfilePhases)];
                const int top = (mid >> 8) + p.first;
                if (top >= 0 && top + p.rows <= Height) {
                    if (!p.rows) continue;
                    uint8_t *al = alpha + top * Width + x; uint16_t *pp = pixels + top * Width + x;
                    const uint8_t *src = p.a;
                    for (int n = p.rows; n > 0; --n, al += Width, pp += Width) { STAGE_GROUND_VISIT(); put<Under>(pp, al, *src++); }
                    if (top < minTop) minTop = top;
                    if (top + p.rows > maxBottom) maxBottom = top + p.rows - 1;
                    ++drawn;
                    continue;
                }
            }
            alone(x);
        }
        if (drawn) { firstX = std::min(firstX, xs); lastX = std::max(lastX, xe); }
    }
    for (; x < px1; ++x) alone(x);
    if (lastX >= 0) { r.x0 = firstX; r.x1 = lastX + 1; r.y0 = minTop; r.y1 = maxBottom + 1; }
    return r;
}
// Onto a floor that holds nothing else here yet (the caller cleared it).
GAME_CASE_ARM inline Rect draw(const Band &b, uint16_t *pixels, uint8_t *alpha) { return drawBand<false>(b, pixels, alpha); }
// Onto a floor that may already hold a shadow or a body (see above).
GAME_CASE_ARM inline Rect drawUnder(const Band &b, uint16_t *pixels, uint8_t *alpha) {
#ifdef STAGE_GROUND_MUTANT_HELD_OVER
    return drawBand<false>(b, pixels, alpha);   // a deliberate mutant: the piece's shadow drawn over the case's
#else
    return drawBand<true>(b, pixels, alpha);
#endif
}
}
