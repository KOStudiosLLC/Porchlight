// Is everything the player can handle in Details - turned with the D-pad,
// zoomed with L and R - handled the same way?
//
// Owner, 2026-09-22: the box is "quite fast and satisfying to rotate"; the Game
// Card is noticeably slower and less satisfying. He wants one system for
// everything that can be spun - the box, the card, the manual, anything added
// later - with deliberate, named exceptions only. The box is the reference;
// speed is judged as on-screen feel, i.e. how fast an object's edges cross the
// screen, not raw angle or raw zoom units. Zoom is held to the same rule.
//
// This runs the product's own code path. gameCase.cpp moves the closed case
// with GameCaseHandling::caseFrame(hands,yaw,zoom) and the piece in hand with
// GameCaseItem::handFrame(hands,held,interior,automatic), and nothing else; the
// controls go in through Hands::press and Hands::zoom exactly as gameCaseTurn
// and gameCaseZoom put them. This test makes those same calls, so a change to
// how any object is turned or zoomed - including which object gets which feel
// - is a change to what it measures. It also reads gameCase.cpp and fails if
// those two calls are not there, verbatim, or if anything else in the file
// reads the controls or writes a turn or zoom formula of its own.
//
// For every object in GameCaseHandling::Objects, the D-pad held 40 frames and
// released, then L/R likewise, measuring:
//   turn   full speed (units a frame, degrees a second), the frame of the hold
//          on which full speed is first reached, frames still turning after
//          release, and how fast its outer edges cross the screen at full
//          speed at its usual size, px/s;
//   zoom   the rate while held (units a frame), frames still zooming after
//          release, the zoom range, and how fast its outer edges move while
//          zooming at its usual size, px/s.
// The usual size is measured from the object's real mesh and pose (the Scene
// geometry through surfacePoint), not taken from the header.
// It fails if, for any object that does not declare an exception by name:
//   - either edge speed differs from the box's by more than 3%,
//   - any frame of its turning ramp is not the model's (a third of full speed
//     plus a sixteenth per frame held, capped), or it reaches full speed on a
//     different frame from the box,
//   - it turns or zooms on any frame after release, or zooms unevenly,
//   - its zoom range differs from the box's,
//   - the edge the header declares for it is more than 2% off the measured one.
// The box itself must keep exactly its old feel: 152 on the first frame, +24 a
// frame, 384 from the 11th frame on; 32 zoom units a frame between 3072 and 6144.
//
//   case_handling_test <path to gameCase.cpp>     exit 0 = every object conforms
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "gameCaseHandling.h"
#include "caseLid.h"
#include "caseMove.h"
#include "gameCaseInterior.h"
#include "gameCaseItem.h"

using GameCaseRaster::Pose;
using GameCaseInteriorRaster::Scene;

static int hsin(int a) { return int(std::lround(std::sin(double(a & 32767) * 2.0 * M_PI / 32768.0) * 4096.0)); }
static int hcos(int a) { return int(std::lround(std::cos(double(a & 32767) * 2.0 * M_PI / 32768.0) * 4096.0)); }
struct HostTrig { int sin(int a) const { return hsin(int16_t(a)); } int cos(int a) const { return hcos(int16_t(a)); } };
static const HostTrig trig;
static Scene scene;

constexpr double FramesPerSecond = 59.8261; // the DS's display refresh
constexpr double FrameMs = 1000.0 / FramesPerSecond;
static double degreesPerSecond(double units) { return units * 360.0 / 32768.0 * FramesPerSecond; }

// Half the on-screen width of whatever the scene holds, facing the viewer.
static double halfWidth() {
    double worst = 0;
    for (int f = 0; f < scene.count; ++f) for (const auto &p : scene.faces[f].p)
        worst = std::max(worst, std::abs(p.x - 96 * 256) / 256.0);
    return worst;
}
// The closed case at its usual pose (Details, 1x, squarely facing), as
// drawExterior builds it.
static double boxWidth() {
    const int tilt = -420;
    scene.count = 0; scene.pose = Pose{hsin(0), hcos(0), hsin(tilt), hcos(tilt), 4096, GameCaseRaster::RestLift, 4096};
    scene.hingeSin = 0; scene.hingeCos = 4096; scene.shift = 0; scene.offsetY = 0; scene.offsetZ = 0;
    scene.casePanel(false, nullptr, nullptr, nullptr);
    scene.casePanel(true, nullptr, nullptr, nullptr);
    return halfWidth();
}
// A piece fully in hand at 1x, facing the viewer, as drawInterior builds it.
static double pieceWidth(int item) {
    const Pose base{hsin(0), hcos(0), hsin(-420), hcos(-420), 4096, GameCaseRaster::RestLift, 4096};
    const auto tray = GameCaseItem::openCase(trig, base, 4096, 512, 1638, GameCaseRaster::RestLift);
    const auto at = GameCaseItem::place(trig, tray, item, 4096, GameCaseItem::Held{});
    scene.count = 0;
    GameCaseItem::drawHeld(scene, at, item, nullptr, nullptr, nullptr, true);
    return halfWidth();
}

// One object under the player's hands, through the product's own calls.
struct Handled {
    std::string name;
    GameCaseHandling::Hands hands;
    int yaw = 0, zoom = 4096;                 // the closed case
    GameCaseItem::Held held;                  // a piece in hand
    GameCaseInterior::Motion interior;
    explicit Handled(const std::string &n) : name(n) {
        interior.view = GameCaseInterior::View::Item; interior.hinge = interior.extraction = 4096;
        interior.selected = n == "manual" ? 0 : 1;
    }
    int facing() const { return name == "box" ? yaw : held.yaw; }
    int size() const { return name == "box" ? zoom : held.zoom; }
    void frame() {
        if (name == "box") GameCaseHandling::caseFrame(hands, yaw, zoom); // gameCaseTick, closed case
        else GameCaseItem::handFrame(hands, held, interior, false);       // gameCaseTick, in hand
    }
};
static int angleStep(int before, int after) {
    int d = before - after;
    if (d > 16384) d -= 32768;
    if (d < -16384) d += 32768;
    return d;
}
// The D-pad held right for `hold` frames, then released for `rest`: the turn
// of every frame. gameOverview reads the D-pad once a frame, `held` false on
// the frame the key goes down; gameCaseTurn passes it to Hands::press.
static std::vector<int> turning(const std::string &name, int hold, int rest) {
    Handled o(name); std::vector<int> turns;
    for (int f = 0; f < hold + rest; ++f) {
        o.hands.press(f < hold ? 1 : 0, f != 0);
        const int before = o.facing(); o.frame(); turns.push_back(angleStep(before, o.facing()));
    }
    return turns;
}
// R held for `hold` frames, then released for `rest` (gameCaseZoom sets
// Hands::zoom): the zoom change of every frame, starting from `from`.
static std::vector<int> zooming(const std::string &name, int direction, int hold, int rest, int from, int *last = nullptr) {
    Handled o(name); std::vector<int> steps;
    if (name == "box") o.zoom = from; else o.held.zoom = from;
    for (int f = 0; f < hold + rest; ++f) {
        o.hands.zoom = f < hold ? direction : 0;
        const int before = o.size(); o.frame(); steps.push_back(o.size() - before);
    }
    if (last) *last = o.size();
    return steps;
}

static std::string slurp(const char *path) {
    std::ifstream in(path);
    std::stringstream s; s << in.rdbuf();
    return s.str();
}
static std::string squeeze(const std::string &s) { std::string out; for (char c : s) if (c != ' ' && c != '\t' && c != '\n' && c != '\r') out += c; return out; }
static int occurrences(const std::string &hay, const std::string &needle) {
    int n = 0; for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) ++n;
    return n;
}

int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: case_handling_test <path to gameCase.cpp>\n"); return 2; }
    int failures = 0;
    auto fail = [&](const std::string &what) { printf("  FAIL %s\n", what.c_str()); ++failures; };

    // The reference.
    const double boxEdge = boxWidth();
    const auto box = turning("box", 40, 10);
    const int boxTop = *std::max_element(box.begin(), box.end());
    const double boxTurnEdge = boxEdge * boxTop * 2 * M_PI / 32768.0 * FramesPerSecond;
    int boxRamp = 0;
    for (int f = 0; f < 40; ++f) if (box[f] == boxTop) { boxRamp = f + 1; break; }
    for (int f = 0; f < 40; ++f) {
        const int want = std::min(384, 128 + 24 * (f + 1));
        if (box[f] != want) { fail("the box's turn on frame " + std::to_string(f + 1) + " is " + std::to_string(box[f]) + ", its reference feel is " + std::to_string(want)); break; }
    }
    int boxMax = 0, boxMin = 0;
    const auto boxZoom = zooming("box", 1, 20, 5, 4096);
    zooming("box", 1, 200, 0, 4096, &boxMax); zooming("box", -1, 200, 0, 4096, &boxMin);
    for (int f = 0; f < 20; ++f) if (boxZoom[f] != 32) { fail("the box zooms " + std::to_string(boxZoom[f]) + " on frame " + std::to_string(f + 1) + ", its reference feel is 32"); break; }
    if (boxMax != 6144 || boxMin != 3072) fail("the box's zoom range is " + std::to_string(boxMin) + ".." + std::to_string(boxMax) + ", its reference is 3072..6144");
    const double boxZoomEdge = boxEdge * boxZoom[0] / 4096.0 * FramesPerSecond;

    printf("%-7s %25s %6s %24s %-26s  %s\n", "", "turn: top/f  deg/s  ramp", "stop", "edge px  edge px/s", "zoom: /f range  edge px/s", "");
    for (const auto &o : GameCaseHandling::Objects) {
        const std::string name = o.name;
        const double edge = name == "box" ? boxEdge : pieceWidth(name == "manual" ? 0 : 1);
        // Turning.
        const auto turns = turning(name, 40, 10);
        const int top = *std::max_element(turns.begin(), turns.end());
        int ramp = 0, turnStop = 0;
        for (int f = 0; f < 40; ++f) if (turns[f] == top) { ramp = f + 1; break; }
        for (int f = 40; f < 50; ++f) if (turns[f]) turnStop = f - 40 + 1;
        const double turnEdge = edge * top * 2 * M_PI / 32768.0 * FramesPerSecond;
        // Zooming.
        int zMax = 0, zMin = 0;
        const auto zin = zooming(name, 1, 20, 5, 4096), zout = zooming(name, -1, 20, 5, 4096);
        zooming(name, 1, 200, 0, 4096, &zMax); zooming(name, -1, 200, 0, 4096, &zMin);
        const int rate = zin[0];
        bool even = true; int zoomStop = 0;
        for (int f = 0; f < 20; ++f) even = even && zin[f] == rate && zout[f] == -rate;
        for (int f = 20; f < 25; ++f) if (zin[f] || zout[f]) zoomStop = f - 20 + 1;
        const double zoomEdge = edge * rate / 4096.0 * FramesPerSecond;

        const std::string note = o.exception ? std::string("exception: ") + o.exception : "model";
        printf("%-7s %9d %6.1f %6d  %4.0f ms %8.1f %9.1f   %4d %d..%d %9.1f  %s\n", o.name, top, degreesPerSecond(top), ramp,
               turnStop * FrameMs, edge, turnEdge, rate, zMin, zMax, zoomEdge, note.c_str());
        if (o.exception) continue;
        if (std::abs(turnEdge / boxTurnEdge - 1) > 0.03)
            fail(name + ": turning, its edges cross the screen at " + std::to_string(int(turnEdge)) + " px/s, the box's at " + std::to_string(int(boxTurnEdge)));
        if (ramp != boxRamp) fail(name + ": full turning speed on frame " + std::to_string(ramp) + ", the box on frame " + std::to_string(boxRamp));
        for (int f = 0; f < 40; ++f) {
            const int want = std::min(top, top / 3 + top * (f + 1) / 16);
            if (turns[f] != want) { fail(name + ": frame " + std::to_string(f + 1) + " of its turning ramp is " + std::to_string(turns[f]) + ", the model says " + std::to_string(want)); break; }
        }
        if (turnStop) fail(name + ": still turning " + std::to_string(turnStop) + " frame(s) after release");
        if (std::abs(zoomEdge / boxZoomEdge - 1) > 0.03)
            fail(name + ": zooming, its edges move at " + std::to_string(zoomEdge) + " px/s, the box's at " + std::to_string(boxZoomEdge));
        if (!even) fail(name + ": zooms unevenly while held");
        if (zoomStop) fail(name + ": still zooming " + std::to_string(zoomStop) + " frame(s) after release");
        if (zMin != boxMin || zMax != boxMax) fail(name + ": zoom range " + std::to_string(zMin) + ".." + std::to_string(zMax) + ", the box's " + std::to_string(boxMin) + ".." + std::to_string(boxMax));
        if (std::abs(o.edgeQ8 / 256.0 / edge - 1) > 0.02)
            fail(name + ": the header says its edge is " + std::to_string(o.edgeQ8 / 256.0) + " px, its mesh measures " + std::to_string(edge));
    }
    printf("\nat 0.75x / 1.5x zoom every object's edges cross at %.0f / %.0f px/s turning (the box's, as before)\n",
           boxTurnEdge * 0.75, boxTurnEdge * 1.5);

    // The closed case as it is shown (caseMove.h, CASE_BODY): the same turn a frame while a key is down; let go, it runs out softly.
    {
        CaseMove::Body body; GameCaseHandling::Hands hands; float before = body.hand, coast = 0; int late = 0;
        for (int f = 0; f < 80; ++f) {
            hands.press(f < 40 ? 1 : 0, f != 0); body.tick(hands, false, false, true, false);
            const float turned = (before - body.hand) * 32768 / 360; before = body.hand;
            if (f < 40) { const int want = GameCaseHandling::turnStep(GameCaseHandling::Box, f + 1); if (std::fabs(turned - want) > 1) { fail("the case's body turns " + std::to_string(turned) + " on frame " + std::to_string(f + 1) + ", the model says " + std::to_string(want)); break; } }
            else { coast += turned; if (std::fabs(turned) >= 1) late = f - 39; }
        }
        printf("the case's body: turns as the box does; let go, it runs on by %.1f degrees in %d frames\n", coast * 360 / 32768, late);
        if (coast < 0 || coast * 360 / 32768 > 12 || late > 24) fail("the case's body runs on too far after the key is up");
    }

    // The product moves them only through those two calls.
    const std::string source = squeeze(slurp(argv[1]));
    if (source.empty()) fail(std::string("cannot read ") + argv[1]);
    const struct { const char *call; const char *what; } calls[] = {
        {"GameCaseHandling::caseFrame(hands,yaw,zoom)", "the closed case"},
        {"GameCaseItem::handFrame(hands,held,interior,automatic)", "the piece in hand"},
    };
    for (const auto &c : calls) {
        const int n = occurrences(source, c.call);
        if (n != 1) fail(std::string("gameCase.cpp should move ") + c.what + " with exactly one " + c.call + ", found " + std::to_string(n));
    }
    // Nothing else reads the controls or turns and zooms things itself.
    for (const char *bad : {"hands.turn", "hands.heldFrames", "hands.apply(", "turnStep(", ".turnTop", ".zoomStep",
                            "manualDirection", "zoomDirection", "heldFrames", "yaw-=", "yaw+=", "zoom+=", "zoom=std::clamp(zoom",
                            "held.yaw=", "held.yaw-=", "held.yaw+=", "held.zoom="})
        for (size_t at = source.find(bad); at != std::string::npos; at = source.find(bad, at + 1)) {
            // Allowed: the idle Auto presentation (yaw += delta / 4; zoom eases to 4096).
            const std::string around = source.substr(at, 80);
            if (!strcmp(bad, "yaw+=") && around.rfind("yaw+=delta/4;", 0) == 0) continue;
            // And a case on its way in or out of Home's row, which nobody holds then: turned aside, its light with it.
            if (!strcmp(bad, "yaw+=") && around.rfind("yaw+=CaseBody::lightGoes=side*78", 0) == 0) continue;
            if (!strcmp(bad, "zoom+=") && around.rfind("zoom+=std::abs(4096-zoom)<8?4096-zoom:(4096-zoom)/8;", 0) == 0) continue;
            fail(std::string("gameCase.cpp has its own ") + bad + " (at \"" + around.substr(0, 32) + "\"): the controls go through gameCaseHandling.h only");
        }

    printf("\n%s: %d problem(s) over %zu objects\n", failures ? "FAIL" : "PASS", failures, std::size(GameCaseHandling::Objects));
    return failures ? 1 : 0;
}
