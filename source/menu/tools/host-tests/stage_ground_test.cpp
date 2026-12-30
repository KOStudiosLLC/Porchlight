// Does every 3D object on the top screen stand over ONE floor, cast its shadow
// by ONE rule, and keep that shadow on the floor while it moves?
//
// Owner, 2026-09-22: every 3D object (the game case, the Game Card and the
// manual in hand, the folder, the app plaque, the Back arrow, anything added
// later) "must have a proper shadow" that changes smoothly "matching the
// expectation of what you would visually hope the shadow would be doing"; the
// idle motion moving the shadow up and down with the object is "really
// stupid" - a shadow stays on the floor, and height changes its size, softness
// and darkness, never its place (only horizontal motion moves it); the game box
// must never clip into the floor where its own shadow is, or look cramped
// against it. Floor rule chosen by the owner from rendered options the same day:
// "option 2" - straight down, shifted a quarter of the object's rest height
// toward the light's far side (stageGround.h, "the floor's light").
//
// This drives the product's own code - NavObject::State and paint() for the
// folder, the plaque and the arrow; GameCaseInteriorRaster::Scene, GameCaseItem,
// GameCaseInterior, the handling model (GameCaseHandling), the quick launch and
// the cartridge launch for the case, the piece in hand and the card on its own
// - tick by tick, and measures what reaches the screen. gameCase.cpp needs
// libnds, so its state, its per-tick body (gameCaseTick) and its drawing
// (drawExterior, drawInterior) are transcribed here function by function,
// citing them; every function they call is the product's. Art is synthetic:
// shadows and floors do not depend on it.
//
// Checks (each failing line names the object, the drive, the tick and the pose):
//   rule      the floor's light is derived from StageLight (its azimuth), the
//             footprint is dropped straight down and shifted a quarter of the
//             object's rest height toward the light's far side, and the shadow
//             falls on that side of the object.
//   camera    the camera is an input, not a constant (a kind may get its own):
//             moving a camera moves the footprint by exactly as much, a floor
//             line zooms about its own camera's eye line, and a floor line
//             placed with a camera follows that camera.
//   rest      nothing that raises or lowers an object moves or reshapes its
//             footprint: cast() over a sweep of lifts gives the identical
//             outline; on the real drives the shadow's centre row stays put
//             through the idle bob and the A/B lift while the body moves.
//   clear     on EVERY frame of EVERY drive, at least MinClearRows clear rows
//             between an object's lowest pixel and the top of its own shadow,
//             in every column. One exception: the manual in hand. Since 25 December 2026 it lies turned in the hand, and its
//             lowest corner reaches the old floor line; that floor shadow is no longer in the menu for a piece in hand
//             (gameCase.cpp, CASE_OLD_GONE). The one it throws there now is judged in stage_shadow_test.cpp (menu). So `together` asks of
//             it only that nothing of it lies on the case.
//   inside    at rest, every shadow lies wholly inside the arena.
//   steps     frame to frame, a shadow never jumps: its place (across, the
//             middle of its extent; down, its alpha-weighted centre) moves no
//             more than the body's own bounds plus 2 px, and its peak by at
//             most 2 of 31 levels.
//   together  with a piece in hand, drawn in the product's order (the case's
//             shadow, the case, the piece's shadow, the piece): where the two
//             shadows meet, the floor is exactly the darker of the two, and the
//             piece's shadow never paints over the case.
//   shared    each kind's shadow sits on its own registered floor line
//             (NavObject::floorFor, GameCaseInteriorRaster::CaseFloorQ8), and
//             no object is drawn with the shadow code this replaced.
//   split     the ground layer (paint()'s GroundLayer, as navObjectScene.cpp
//             composites it) is always the same picture as a full repaint,
//             never overlaps the body's rectangle, is redrawn only when its key
//             changes, and the two rectangles together composite less than the
//             one rectangle round both would.
//
//   stage_ground_test            exit 0 = every check passes
//   stage_ground_test --verbose  one line per drive with its numbers
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// 24 December 2026: this holds the rules of the OLD shadows, the ones that lie on a floor line. The owner chose another
// look that day (a shadow follows its object, stageShadow.h), which overrules "a shadow stays on the floor", so its rules
// stand in stage_shadow_test.cpp. The old shadows are still one switch away, and this test keeps that way back right:
#define NAV_SOFT_SHADOW 0
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"
#include "gameCaseInteriorRaster.h"
#include "gameCaseInterior.h"
#include "gameCaseItem.h"
#include "gameCaseHandling.h"
#include "gameCaseAutoMotion.h"
#include "gameCaseQuickLaunch.h"
#include "gameCartridgeLaunch.h"
#include "stageGround.h"

using namespace NavObject;
typedef uint16_t u16; typedef uint8_t u8;
static const int W = GameCaseRaster::Width, H = GameCaseRaster::Height;
static int hsin(int a) { return int(std::lround(std::sin(double(a & 32767) * 2 * M_PI / 32768) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos(double(a & 32767) * 2 * M_PI / 32768) * 4096)); }
// [nav:begin]
static const Trig trig{hsin, hcos};
// [nav:end]
struct HostTrig { int sin(int a) const { return hsin(a); } int cos(int a) const { return hcos(a); } };
static const HostTrig itemTrig;
static bool verbose = false;
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

// ------------------------------------------------------------------ synthetic art
static u8 boxTile[64 * 128 / 2]; static u16 boxPal[16];
static u8 icons[4][512]; static u16 pals[4][16];
static void makeArt() {
    for (int k = 0; k < 16; ++k) boxPal[k] = u16(0x8000 | (k * 2) | (k * 2) << 5 | (31 - k) << 10);
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 64; ++x) nav_folder_write(boxTile, 32, x, y, 1 + ((x / 8 + y / 8) & 3));
    for (int i = 0; i < 4; ++i) { memset(icons[i], 0x11 * (i + 1), 512); for (int k = 0; k < 16; ++k) pals[i][k] = u16(0x8000 | (k * 2 + i)); }
}
// [nav:begin]
static Source sourceFor(Kind k) {
    Source s; s.material = boxTile; s.materialPalette = boxPal; s.materialColours = 16;
    s.icon = icons[k == Kind::Folder ? 0 : 3]; s.iconPalette = pals[k == Kind::Folder ? 0 : 3];
    return s;
}
static void attach3(State &st) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = 3; smp.empty = false; smp.unknown = false;
    for (int i = 0; i < 3; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder && st.attachChildren(slot->id, slot->generation, smp)) return;
}
// [nav:end]

// ------------------------------------------------------------------ one frame, measured
static u16 lp[3][GameCaseRaster::Pixels]; static u8 la[3][GameCaseRaster::Pixels];   // 1 body, 2 its shadow
struct Frame {
    bool body = false, shadow = false;
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;          // body bounds (inclusive)
    int sx0 = W, sy0 = H, sx1 = -1, sy1 = -1;          // shadow bounds
    double cx = 0, cy = 0; int peak = 0; long mass = 0; // shadow centroid, peak alpha, alpha sum
    int clear = 9999;                                   // least clear rows, over columns, between the body's lowest pixel and its shadow's top
};
static Frame measure(const u8 *ba, const u8 *sa) {
    Frame f; int bottom[W], top[W];
    for (int x = 0; x < W; ++x) { bottom[x] = -1; top[x] = 9999; }
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        const int i = y * W + x;
        if (ba[i]) { f.body = true; f.bx0 = std::min(f.bx0, x); f.bx1 = std::max(f.bx1, x); f.by0 = std::min(f.by0, y); f.by1 = std::max(f.by1, y); bottom[x] = std::max(bottom[x], y); }
        if (sa[i]) { f.shadow = true; f.sx0 = std::min(f.sx0, x); f.sx1 = std::max(f.sx1, x); f.sy0 = std::min(f.sy0, y); f.sy1 = std::max(f.sy1, y);
                     f.cx += double(x) * sa[i]; f.cy += double(y) * sa[i]; f.mass += sa[i]; f.peak = std::max<int>(f.peak, sa[i]); }
    }
    if (f.mass) { f.cx /= f.mass; f.cy /= f.mass; }
    for (int x = 0; x < W; ++x) {
        if (bottom[x] < 0) continue;
        for (int y = std::max(0, bottom[x] - 60); y < H; ++y) if (sa[y * W + x]) { top[x] = y; break; }
        if (top[x] != 9999) f.clear = std::min(f.clear, top[x] - bottom[x] - 1);
    }
    return f;
}

// ------------------------------------------------------------------ the drive summary and its checks
struct Drive {
    std::string name; int frames = 0, least = 9999, leastTick = -1, worstJump = 0, jumpTick = -1, worstPeak = 0, peakTick = -1;
    double worstStep = 0; int stepTick = -1;
};
static void judgeStep(Drive &d, const Frame &a, const Frame &b, int tick) {
    if (!a.shadow || !b.shadow || !a.body || !b.body) return;
    // A shadow cut by the arena's last row (sliding away as the player zooms
    // toward the viewer) has no meaningful centre; a body cut by an edge has no
    // meaningful bounds.
    if (a.sy1 >= H - 1 || b.sy1 >= H - 1) return;
    auto cut = [](const Frame &f) { return f.bx0 <= 0 || f.bx1 >= W - 1 || f.by0 <= 0 || f.by1 >= H - 1; };
    if (cut(a) || cut(b)) return;
    // How far the body's own bounds moved this frame. A shadow follows a body
    // that moves sideways, grows or shrinks; it never jumps on its own. The
    // allowance grows with the body's own move because the footprint's shape
    // changes with it (a lid swinging, a case turning) - but a shadow that
    // moves while its body does not is caught at 2 px.
    const int bodyMove = std::max({std::abs(b.bx0 - a.bx0), std::abs(b.bx1 - a.bx1), std::abs(b.by1 - a.by1)});
    // Where the shadow is: across, the middle of its extent; down, its
    // alpha-weighted centre. (Across, an alpha-weighted centre is the wrong
    // ruler: a long faint band's column sums differ by a level or two with the
    // rows' sub-pixel phase, and when a piece in hand turns through face-on
    // that pattern flips end for end in one frame - the manual's centre slid
    // 2 px with no pixel changing by more than one level of 31.)
    const double excess = std::hypot((b.sx0 + b.sx1 - a.sx0 - a.sx1) / 2.0, b.cy - a.cy) - 1.25 * bodyMove;
    if (excess > d.worstStep) { d.worstStep = excess; d.stepTick = tick; }
    // Darkness follows the lowest point's height: allow a step for a body whose
    // bottom moved (a lid slamming 20 px in one frame darkens its shadow at once).
    const int dp = std::abs(b.peak - a.peak) - std::abs(b.by1 - a.by1) / 4;
    if (dp > d.worstPeak) { d.worstPeak = dp; d.peakTick = tick; }
}
static void finish(const Drive &d, int minClear) {
    if (verbose) std::printf("  %-26s frames %4d  least clear %3d (tick %d)  shadow step beyond its body %.2f px (tick %d)  darkness step beyond its body %d (tick %d)\n",
                             d.name.c_str(), d.frames, d.least == 9999 ? -1 : d.least, d.leastTick, d.worstStep, d.stepTick, d.worstPeak, d.peakTick);
    CHECK(d.least >= minClear, "clear: %s comes within %d clear rows of its own shadow at tick %d (bar %d)", d.name.c_str(), d.least, d.leastTick, minClear);
    CHECK(d.worstStep <= 2.0, "steps: %s's shadow jumps %.2f px more than its body at tick %d", d.name.c_str(), d.worstStep, d.stepTick);
    CHECK(d.worstPeak <= 2, "steps: %s's shadow darkness steps %d of 31 at tick %d", d.name.c_str(), d.worstPeak, d.peakTick);
}

// [nav:begin]
// ------------------------------------------------------------------ the folder, the plaque, the Back arrow
struct Event { int tick; const char *cmd; };
static void runObject(const char *name, Kind kind, std::vector<Event> script, int end, int minClear, double *centreTravelIdle = nullptr) {
    State *stp = new State; State &st = *stp;
    Drive d; d.name = name; Frame prev; bool havePrev = false; double cyMin = 1e9, cyMax = -1e9;
    uint32_t lastKey = 0; bool lastValid = false;
    const Rect all{0, 0, W, H};
    for (int t = 0; t <= end; ++t) {
        for (const Event &e : script) if (e.tick == t) {
            if (!strcmp(e.cmd, "select")) st.select(kind, 1, sourceFor(kind), false);
            else if (!strcmp(e.cmd, "attach3")) attach3(st);
            else if (!strcmp(e.cmd, "release")) st.release();
            else if (!strcmp(e.cmd, "enter")) st.commit(Action::Enter, st.current().id);
            else if (!strcmp(e.cmd, "back")) st.commit(Action::Back, 0);
        }
        st.tick(1);
        const uint32_t key = st.paintKey();
        if (!st.active() || (lastValid && key == lastKey)) continue;       // navObjectScene's own skip
        lastKey = key; lastValid = true;
        Batch b1, b2;
        memset(la[1], 0, sizeof la[1]); memset(la[2], 0, sizeof la[2]);
        paint(st, b1, trig, lp[1], la[1], all, PaintBody);
        paint(st, b2, trig, lp[2], la[2], all, PaintGround);
        const Frame f = measure(la[1], la[2]); ++d.frames;
        if (f.body && f.shadow && f.clear < d.least) { d.least = f.clear; d.leastTick = t; }
        if (havePrev) judgeStep(d, prev, f, t);
        // the idle: every frame after arrival, while nothing else is going on
        if (centreTravelIdle && f.shadow && st.presence == Max && st.travel == 0 && t > 30) { cyMin = std::min(cyMin, f.cy); cyMax = std::max(cyMax, f.cy); }
        prev = f; havePrev = true;
    }
    if (centreTravelIdle) *centreTravelIdle = cyMax >= cyMin ? cyMax - cyMin : 0;
    finish(d, minClear);
    delete stp;
}
// [nav:end]

// ------------------------------------------------------------------ the case (gameCase.cpp, transcribed)
// gameCase.cpp needs libnds, so its state, gameCaseTick's per-frame body and
// its drawExterior/drawInterior are transcribed here from the file as it stands
// on this branch, function by function (names below); every function they
// call is the product's own. The controls go in exactly as gameOverview.cpp's
// Details loop puts them (gameCaseTurn, gameCaseZoom), and the case and the
// piece in hand move only through the one handling model
// (GameCaseHandling::caseFrame, GameCaseItem::handFrame).
static u16 art[128 * 128 * 2 + 16 * 128], contents[3 * 128 * 128], plastic[128 * 128];
struct CaseSim {
    // gameCase.cpp's state
    int scale = 0, velocity = 0, yaw = -2000, zoom = 4096; uint32_t motionAge = 0;
    bool automatic = true, wanted = true, details = false;
    GameCaseHandling::Hands hands;
    GameCaseInterior::Motion interior; GameCaseInterior::Origin origin;
    GameCaseItem::Held held; GameCaseItem::Settle settle;
    bool quickLaunch = false; GameCaseQuickLaunch::Motion quickMotion;
    struct QuickSource { int scale = 0, velocity = 0, yaw = 0, zoom = 4096; uint32_t motionAge = 0; bool automatic = false, wanted = false; } quickSource;
    GameCartridgeLaunch::Motion launch; int closedYaw = 0;
    uint32_t vblank = 0;   // vblankCount: the selection halo's pulse and the waiting card's hover
    int tilt() const { return -420 + (automatic ? hsin(int(motionAge * 36)) / 56 : 0); }
    int lift() const { return GameCaseRaster::RestLift + (automatic ? hsin(int(motionAge * 36)) / 8 : 0); }
    GameCaseRaster::Pose base() const { return {hsin(yaw), hcos(yaw), hsin(tilt()), hcos(tilt()), scale * zoom / 4096, lift(), scale}; }
    int caseZoom() const { return quickLaunch ? 4096 : origin.captured ? origin.zoom : zoom; }   // caseZoomNow
    // gameOverview.cpp's Details loop, once a frame. In the contents view (the
    // tray open) the D-pad chooses a piece instead and neither call is made.
    void input(int direction, bool newPress, int zoomDir) {
        if (!details || interior.view == GameCaseInterior::View::Open) return;
        if (direction || !automatic) { automatic = false; hands.press(direction, !newPress); }   // gameCaseTurn
        hands.zoom = zoomDir; if (zoomDir) automatic = false;                                    // gameCaseZoom
    }
    void take() {                                                              // gameCaseTake
        if (!details) return;
        if (!interior.active()) { origin.capture(yaw, tilt(), lift(), zoom, automatic, motionAge); closedYaw = ((yaw + 16384) & 32767) - 16384; }
        if (interior.view == GameCaseInterior::View::Closed) hands = {};
        interior.take();
        if (interior.view == GameCaseInterior::View::Item && !interior.extraction) held.pickUp();
    }
    void back() { hands = {}; interior.back(); }                               // gameCaseBack
    void choose(int item) { interior.choose(item); }                           // gameCaseChoose
    void beginQuick(bool withCase) {                                           // gameCaseBeginQuickLaunch
        quickSource = {scale, velocity, yaw, zoom, motionAge, automatic, wanted};
        quickMotion = {}; quickMotion.withCase = withCase;
        quickLaunch = true; wanted = true; automatic = false;
        closedYaw = ((yaw + 16384) & 32767) - 16384; held = {};
        if (!withCase) scale = 0;
        interior.reset(); settle = {}; interior.view = GameCaseInterior::View::Item; interior.selected = 1;
        launch = {};
    }
    bool quickSettled() const { return quickLaunch && quickMotion.settled(); } // gameCaseQuickLaunchSettled
    void prepareLaunch() { launch.begin(held.yaw, held.zoom, quickLaunch && !quickMotion.withCase ? 10 : 0); hands = {}; }   // gameCasePrepareLaunch
    void launchReady() { launch.ready(); }                                     // gameCaseLaunchReady
    void tick() {                                                              // gameCaseTick, one display frame
        ++vblank;
        if (quickLaunch) {
            if (!launch.active()) quickMotion.tick();                          // the label is already read
            interior.hinge = quickMotion.hinge(); interior.extraction = quickMotion.extraction();
            interior.view = GameCaseInterior::View::Item; interior.selected = 1;
            scale = quickMotion.withCase ? quickSource.scale : quickMotion.presence();
            zoom = quickMotion.withCase ? quickSource.zoom : 4096;
            if (launch.active()) { launch.tick(); if (quickMotion.withCase) launch.tick(); }
            return;
        }
        const bool wasInterior = interior.active();
        interior.tick();
        settle.tick(interior);
        const bool returned = wasInterior && !interior.active() && origin.captured;
        if (returned) { yaw = origin.yaw; zoom = origin.zoom; automatic = origin.automatic; motionAge = origin.motionAge; origin.clear(); hands = {}; }
        if (launch.active()) launch.tick();
        else if (interior.view == GameCaseInterior::View::Item) GameCaseItem::handFrame(hands, held, interior, automatic);
        const int target = wanted ? 4096 : 0;                                  // the sleeve and its backdrop are ready
        velocity += (target - scale) * 5 / 32 - velocity * 5 / 8;
        scale = std::clamp(scale + velocity, 0, 4352);
        if (target == 4096 && std::abs(target - scale) < 16 && std::abs(velocity) < 8) { scale = target; velocity = 0; }
        if (target == 0 && scale < 24 && std::abs(velocity) < 32) scale = velocity = 0;
        if (!interior.active() && !returned) {
            const auto moved = GameCaseHandling::caseFrame(hands, yaw, zoom);
            if (!moved.zoomed && automatic) zoom += std::abs(4096 - zoom) < 8 ? 4096 - zoom : (4096 - zoom) / 8;
            if (!moved.turned && automatic) {                                  // a case with a back cover is on show
                ++motionAge;
                const int phase = int(motionAge % GameCaseAutoMotion::Period);
                const int targetYaw = GameCaseAutoMotion::targetYaw(phase, hsin(GameCaseAutoMotion::waveAngle(phase)));
                yaw += (((targetYaw - yaw + 16384) & 32767) - 16384) / 4;
            }
        }
        yaw &= 32767;
    }
};
static GameCaseInteriorRaster::Scene scene;
static GameCaseItem::ClipPatch clipPatch;
// The case's own ground shadow (gameCase.cpp caseGround), or the shadow it had
// before (a deliberate mutant: the checks must catch it).
static void caseGround(const CaseSim &c, u16 *frame, u8 *alpha, int restScale, int restLift) {
#ifdef STAGE_GROUND_MUTANT_OLD_CASE
    (void)c; (void)restScale; (void)restLift; scene.caseShadow(frame, alpha);
#else
    int corners[16][3]; scene.caseCorners(corners);
    scene.groundShadow(frame, alpha, corners, 16, StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, c.caseZoom(), GameCaseInteriorRaster::CaseCamera), restScale, restLift);
#endif
}
// gameCaseTick's picture: drawInterior while the interior is active (a quick
// launch keeps it active), else drawExterior. In the product's order, one or
// more layers at a time: 1 the case (with the seated pieces, the selection
// halo and the lid's clips), 2 its shadow, 4 the piece in hand, 8 the piece's
// shadow, 16 the slot a launching card goes into (the console's, below the
// stage: not part of the piece, so not measured against the piece's shadow).
static void drawCase(const CaseSim &c, u16 *frame, u8 *alpha, int mask) {
    memset(alpha, 0, W * H);
    const GameCaseRaster::Pose base = c.base();
    if (!c.interior.active()) {                                                // drawExterior
        if (base.scale <= 0) return;
        scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = base;
        scene.hingeSin = 0; scene.hingeCos = 4096; scene.shift = 0; scene.offsetZ = 0;
        if (mask & 2) caseGround(c, frame, alpha, c.zoom, GameCaseRaster::RestLift);
        if (mask & 1) { scene.casePanel(false, art + 128 * 128, nullptr, art + 128 * 128 * 2); scene.casePanel(true, art, nullptr, art + 128 * 128 * 2); scene.draw(frame, alpha); }
        return;
    }
    // drawInterior. The contents are read: the manual's two faces and the
    // authentic label.
    const int h = c.interior.hinge, e = c.interior.extraction;
    const int alignYaw = c.quickLaunch ? c.closedYaw * (4096 - h) / 4096 + 512 * h / 4096 : c.origin.yawAt(h);
    const int caseTilt = c.quickLaunch ? -300 + 1938 * GameCaseInterior::Origin::tiltEase(h) / 4096 : c.origin.tiltAt(h);
    const auto tray = GameCaseItem::openCase(itemTrig, base, h, alignYaw, caseTilt, !c.quickLaunch && c.origin.captured ? c.origin.lift : base.lift);
    const GameCaseRaster::Pose p = tray.pose;
    const u16 *manual = contents, *cart = contents + 2 * 128 * 128;
    const bool originalCard = true;
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = p;
    GameCaseItem::openTray(scene, itemTrig, h);
    const int which = c.interior.selected;
    const bool trayShown = (!c.quickLaunch || c.quickMotion.withCase) && (!c.launch.active() || c.launch.casePresence() > 0);
    if (trayShown) {
        // (A fully open tray can come from GameCaseTrayCache instead: the same
        // pixels, saved from this path.)
        if (mask & 2) caseGround(c, frame, alpha, p.scale, p.lift);
        if (mask & 1) {
            scene.casePanel(false, art + 128 * 128, plastic, art + 128 * 128 * 2); scene.casePanel(true, art, plastic, art + 128 * 128 * 2);
            scene.caseHinge(); scene.trayHardware();
            GameCaseItem::drawSeated(scene, itemTrig, tray, manual && !(which == 0 && e), !(which == 1 && e), manual, contents + 128 * 128, cart, !originalCard);
            scene.draw(frame, alpha);
        }
        if (c.launch.active()) { const int presence = c.launch.casePresence(); for (int i = 0; i < W * H; ++i) alpha[i] = u8(alpha[i] * presence / 4096); }
        if ((mask & 1) && c.settle.halo && c.interior.selectable(which)) {
            GameCaseRaster::Point points[4]; GameCaseItem::haloOutline(scene, p, which, points);
            GameCaseInteriorRaster::halo(points, 20 + hsin(int(c.vblank * 200)) / 512, frame, alpha, GameCaseItem::Settle::shown(c.settle.halo));
        }
    }
    if (!e) return;
    auto at = GameCaseItem::place(itemTrig, tray, which, e, c.held);
    if (c.launch.active()) { const int turn = c.launch.angle(); at.pose.scale = c.launch.size(at.pose.scale); at.pose.sinYaw = hsin(turn); at.pose.cosYaw = hcos(turn); }
    if (c.launch.phase == GameCartridgeLaunch::Motion::Preparing && c.launch.frame == GameCartridgeLaunch::Align) at.pose.lift += hsin(int(c.vblank * 160)) / 12;
#if !NAV_SHARED_CAMERA
    // gameCase.cpp's extraction camera and floor, including the return path.
    at.pose.camera = StageCamera::blend(GameCaseInteriorRaster::CaseCamera,
        StageCamera::profile(which == 0 ? StageCamera::Kind::Manual : StageCamera::Kind::Card), e);
#endif
    const bool clips = which == 0 && trayShown && c.settle.clips > 0 && (mask & 1);
    if (clips) clipPatch.keep(scene, itemTrig, tray, frame, alpha);
    scene.count = 0;
    if (mask & 8) {   // the piece in hand's own shadow, under the case's
        int corners[8][3]; GameCaseItem::groundPoints(scene, at, which, corners);
        const int fade = c.launch.active() ? 4096 - GameCartridgeLaunch::ease(c.launch.frame, 0, GameCartridgeLaunch::Align) : 4096;
        GameCaseRaster::Pose sp = at.pose; sp.presence = sp.presence * fade / 4096; scene.pose = sp;
#if !NAV_SHARED_CAMERA
        const int heldFloor = StageCamera::lerp(GameCaseInteriorRaster::CaseFloorQ8,
            which == 0 ? GameCaseInteriorRaster::ManualFloorQ8 : GameCaseInteriorRaster::CardFloorQ8, e);
        const int floor = StageGround::floorRow({heldFloor}, c.caseZoom() * c.held.zoom / 4096, at.pose.camera);
#else
        const int floor = StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, c.caseZoom() * c.held.zoom / 4096, GameCaseInteriorRaster::CaseCamera);
#endif
        scene.groundShadow(frame, alpha, corners, 8, floor,
                           at.pose.scale * 4096 / std::max(1, c.held.zoom), GameCaseRaster::RestLift, at.nudgeX, true);
        scene.pose = at.pose;
    }
    if (mask & 4) {
        GameCaseItem::drawHeld(scene, at, which, manual, contents + 128 * 128, cart, !originalCard);
        if (c.launch.active()) { const int travel = c.launch.travel(); for (int f = 0; f < scene.count; ++f) for (auto &point : scene.faces[f].p) point.y += travel; }
        scene.draw(frame, alpha);
    }
    if (clips) clipPatch.restore(frame, alpha, GameCaseItem::Settle::shown(c.settle.clips));
    if (c.launch.active()) {
        if (c.launch.frame >= GameCartridgeLaunch::Align) for (int y = GameCartridgeLaunch::SlotY; y < H; ++y) memset(alpha + y * W, 0, W);
        if (c.launch.frame > GameCartridgeLaunch::Settle) { const int presence = c.launch.seatedPresence(); for (int i = 0; i < W * H; ++i) alpha[i] = u8(alpha[i] * presence / 4096); }
        const int opacity = c.launch.slotPresence() * 25 / 4096, lip = GameCartridgeLaunch::SlotY;
        if ((mask & 16) && opacity) for (int y = lip - 1; y <= lip + 1; ++y) for (int x = 69; x <= 123; ++x) {
            frame[y * W + x] = y == lip - 1 ? GameCaseRaster::rgb(16, 18, 19) : GameCaseRaster::rgb(3, 5, 6); alpha[y * W + x] = u8(opacity);
        }
    }
}
// Together, in the product's order (drawInterior: the case's shadow, the case,
// then the piece's shadow, then the piece): on the floor, where no body is,
// the two shadows meet as the darker of the two - never the lighter, never the
// sum - and the piece's shadow never paints over the case.
static u16 tp[3][GameCaseRaster::Pixels]; static u8 ta[3][GameCaseRaster::Pixels];
struct Together { long lighter = 0, darker = 0, covered = 0; int tick = -1; };
static void together(const CaseSim &c, int t, Together &g) {
    drawCase(c, tp[0], ta[0], 31);                                   // everything, in order
    drawCase(c, tp[1], ta[1], 23);                                   // everything but the piece's shadow
    drawCase(c, lp[1], la[1], 2); drawCase(c, lp[2], la[2], 8);      // each shadow on its own
    static u16 bp[GameCaseRaster::Pixels]; static u8 ba1[GameCaseRaster::Pixels], ba4[GameCaseRaster::Pixels];
    drawCase(c, bp, ba1, 1); drawCase(c, bp, ba4, 4 | 16);           // each body on its own (the slot with the piece)
    long lighter = 0, darker = 0, covered = 0;
    for (int i = 0; i < W * H; ++i) {
        if (ba4[i]) continue;                                        // under the piece itself
        if (!ba1[i]) { const int want = std::max(la[1][i], la[2][i]); lighter += ta[0][i] < want; darker += ta[0][i] > want; }
        else covered += ta[0][i] != ta[1][i] || tp[0][i] != tp[1][i];
    }
    if ((lighter || darker || covered) && g.tick < 0) g.tick = t;
    g.lighter += lighter; g.darker += darker; g.covered += covered;
}

// Two drives per case run: the case against its own shadow, the piece in hand
// against its own. `insertion`: the cartridge's insert crosses the floor line on
// purpose (the slot is below the stage) and its shadow fades as it turns to the
// slot; those frames are not held to the bar.
static void runCase(const char *name, CaseSim c, int end, const std::function<void(CaseSim &, int)> &drive, int minClear, double *centreTravelIdle = nullptr, bool pieceOnFloor = true) {
    Drive dc; dc.name = std::string(name) + " (case)"; Drive dp; dp.name = std::string(name) + " (piece)";
    Frame pc, pp; bool hc = false, hp = false; double cyMin = 1e9, cyMax = -1e9; Together g; int gFrames = 0;
    for (int t = 0; t <= end; ++t) {
        drive(c, t); c.tick();
        const bool inserting = c.launch.active() && c.launch.frame >= GameCartridgeLaunch::Align;
        drawCase(c, lp[1], la[1], 1); memset(lp[2], 0, sizeof lp[2]); drawCase(c, lp[2], la[2], 2);
        const Frame fc = measure(la[1], la[2]); ++dc.frames;
        if (fc.body && fc.shadow && fc.clear < dc.least) { dc.least = fc.clear; dc.leastTick = t; }
        if (hc) judgeStep(dc, pc, fc, t);
        pc = fc; hc = true;
        if (centreTravelIdle && fc.shadow && c.scale == 4096 && t > 20) { cyMin = std::min(cyMin, fc.cy); cyMax = std::max(cyMax, fc.cy); }
        if (c.interior.extraction && !inserting) {
            drawCase(c, lp[1], la[1], 4); memset(lp[2], 0, sizeof lp[2]); drawCase(c, lp[2], la[2], 8);
            const Frame fp = measure(la[1], la[2]); ++dp.frames;
            if (fp.body && fp.shadow && fp.clear < dp.least) { dp.least = fp.clear; dp.leastTick = t; }
            if (hp) judgeStep(dp, pp, fp, t);
            pp = fp; hp = true;
            together(c, t, g); ++gFrames;
        } else hp = false;
    }
    if (gFrames) {
        if (verbose) std::printf("  %-26s together over %d frames: floor lighter %ld px, darker %ld px, case painted over %ld px\n", name, gFrames, g.lighter, g.darker, g.covered);
        CHECK(!pieceOnFloor || (!g.lighter && !g.darker), "together: %s: where the two shadows meet the floor is %ld px lighter and %ld px darker than the darker shadow (first at tick %d)", name, g.lighter, g.darker, g.tick);
        CHECK(!g.covered, "together: %s: the piece's shadow paints over %ld px of the case (first at tick %d)", name, g.covered, g.tick);
    }
    if (centreTravelIdle) *centreTravelIdle = cyMax >= cyMin ? cyMax - cyMin : 0;
    finish(dc, minClear);
    if (dp.frames) finish(dp, pieceOnFloor ? minClear : -9999);
}

int main(int argc, char **argv) {
    verbose = argc > 1 && !strcmp(argv[1], "--verbose");
    makeArt();
    for (auto &p : art) p = GameCaseRaster::rgb(20, 20, 22); for (auto &p : contents) p = GameCaseRaster::rgb(24, 24, 23);
    GameCaseInteriorRaster::casePlastic(plastic);
    const int bar = StageGround::MinClearRows;

    // ------------------------------------------------------------------ rule
    std::printf("rule\n");
    {
        const double len = std::hypot(double(StageLight::X), double(StageLight::Z));
        CHECK(std::abs(StageGround::AzX - StageLight::X * 4096 / len) <= 1 && std::abs(StageGround::AzZ - StageLight::Z * 4096 / len) <= 1,
              "rule: the floor's light is not StageLight's own direction across the floor (%d, %d)", StageGround::AzX, StageGround::AzZ);
        CHECK(StageGround::LeanPerHeight == 1024, "rule: the owner's option 2 shifts by a quarter of the rest height, not %d/4096", StageGround::LeanPerHeight);
        CHECK(StageGround::LeanX < 0 && StageGround::LeanZ > 0, "rule: the shift must go to the light's far side (left and back)");
        // A plaque-sized box, cast twice from the same pose: once as the product
        // does, once with the shift taken out by hand. The outlines must differ
        // by exactly the shift, projected - i.e. the drop itself is straight down.
        static const int box[8][3] = {{-18,-18,0},{18,-18,0},{18,18,0},{-18,18,0},{-18,-18,6},{18,-18,6},{18,18,6},{-18,18,6}};
        const StageGround::Look l{0, 4096, hsin(-1200), hcos(-1200), 6144, GameCaseRaster::RestLift, 6144, GameCaseRaster::RestLift, 0, 0, 4096};
        const int floor = 120 * 256 + 128;
        const StageGround::Band b = StageGround::cast({box, 8}, l, floor, StageGround::SharedCamera);
        int bx0 = INT32_MAX, bx1 = INT32_MIN; for (int i = 0; i < b.n; ++i) { bx0 = std::min(bx0, b.x[i]); bx1 = std::max(bx1, b.x[i]); }
        // Straight down, the square-on box's footprint would be centred on the
        // camera's axis (x 96); the owner's rule shifts it left by a quarter of
        // its rest height, a few pixels, and never more than that.
        const double centre = (bx0 + bx1) / 512.0;
        CHECK(centre < 96.0 - 1.0, "rule: the plaque's footprint is not shifted toward the light's far side (centre x %.2f)", centre);
        CHECK(centre > 96.0 - 12.0, "rule: the plaque's footprint is shifted too far (centre x %.2f): the shadow must stay under the object", centre);
        // The camera is an input, not a constant (a kind may get its own): move
        // a camera's axis 10 px right and its eye line 6 px down, with the floor
        // line 6 px down too, and the footprint moves exactly that far and
        // nothing else changes; a floor line zooms about its camera's own eye
        // line; a floor line placed with a camera follows its eye line.
        StageGround::Camera moved = StageGround::SharedCamera; moved.axisXQ8 += 10 * 256; moved.eyeRowQ8 += 6 * 256;
        const StageGround::Band m = StageGround::cast({box, 8}, l, floor + 6 * 256, moved);
        bool same = m.n == b.n && m.alphaQ8 == b.alphaQ8 && m.t.penH == b.t.penH && m.t.penV == b.t.penV && m.heightQ8 == b.heightQ8;
        for (int i = 0; same && i < b.n; ++i) same = m.x[i] == b.x[i] + 10 * 256 && m.y[i] == b.y[i] + 6 * 256;
        CHECK(same, "camera: a camera moved by (10, 6) px does not move the footprint by exactly (10, 6) px");
        CHECK(StageGround::floorRow({floor}, 8192, moved) - moved.eyeRowQ8 == 2 * (floor - moved.eyeRowQ8), "camera: a floor line does not zoom about its own camera's eye line");
        const int low = StageGround::lowestRowQ8(box, 8, 0, -1200, 6144, GameCaseRaster::RestLift, StageGround::SharedCamera), lowMoved = StageGround::lowestRowQ8(box, 8, 0, -1200, 6144, GameCaseRaster::RestLift, moved);
        CHECK(std::abs(lowMoved - low - 6 * 256) <= 1, "camera: a floor line placed with a camera does not follow that camera's eye line (%d -> %d)", low, lowMoved);
    }

    // ------------------------------------------------------------------ rest
    std::printf("rest heights only\n");
    {
        static const int box[8][3] = {{-18,-18,0},{18,-18,0},{18,18,0},{-18,18,0},{-18,-18,6},{18,-18,6},{18,18,6},{-18,18,6}};
        for (int yaw = -4000; yaw <= 4000; yaw += 1000) for (int tilt = -1600; tilt <= 800; tilt += 800) {
            StageGround::Look l{hsin(yaw), hcos(yaw), hsin(tilt), hcos(tilt), 6144, GameCaseRaster::RestLift, 6144, GameCaseRaster::RestLift, 0, 0, 4096};
            const StageGround::Band ref = StageGround::cast({box, 8}, l, 125 * 256 + 128, StageGround::SharedCamera);
            for (int lift = GameCaseRaster::RestLift - 8 * 256; lift <= GameCaseRaster::RestLift + 30 * 256; lift += 256) {
                l.liftQ8 = lift;
                const StageGround::Band b = StageGround::cast({box, 8}, l, 125 * 256 + 128, StageGround::SharedCamera);
                bool same = b.n == ref.n; for (int i = 0; same && i < b.n; ++i) same = b.x[i] == ref.x[i] && b.y[i] == ref.y[i];
                CHECK(same, "rest: lifting the object %+d units at yaw %d tilt %d reshaped or moved its footprint", (lift - GameCaseRaster::RestLift) / 256, yaw, tilt);
                if (!same) { yaw = 99999; break; }
                if (lift > l.restLiftQ8) CHECK(b.alphaQ8 < ref.alphaQ8 && b.t.penH > ref.t.penH, "rest: a higher object must cast a lighter, softer shadow (lift %+d)", (lift - GameCaseRaster::RestLift) / 256);
            }
        }
    }

    // ------------------------------------------------------------------ clear, steps, rest on the real drives
    std::printf("every frame of every drive (bar: %d clear rows)\n", bar);
    double idleTravel = 0;
    // [nav:begin]
    runObject("folder idle", Kind::Folder, {{0, "select"}, {1, "attach3"}}, 900, bar, &idleTravel);
    CHECK(idleTravel <= 0.75, "rest: the folder's shadow moves %.2f rows over its idle (it must stay on the floor)", idleTravel);
    runObject("folder enter", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "enter"}}, 420, bar);
    runObject("folder back", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "back"}, {262, "release"}}, 330, bar);
    runObject("folder leave", Kind::Folder, {{0, "select"}, {1, "attach3"}, {240, "release"}}, 300, bar);
    runObject("arrow idle", Kind::Back, {{0, "select"}}, 600, bar, &idleTravel);
    CHECK(idleTravel <= 0.75, "rest: the Back arrow's shadow moves %.2f rows over its idle", idleTravel);
    runObject("arrow commit", Kind::Back, {{0, "select"}, {200, "back"}}, 300, bar);
    runObject("arrow leave", Kind::Back, {{0, "select"}, {200, "release"}}, 260, bar);
    runObject("plaque idle", Kind::App, {{0, "select"}}, 600, bar, &idleTravel);
    CHECK(idleTravel <= 0.75, "rest: the plaque's shadow moves %.2f rows over its idle", idleTravel);
    runObject("plaque back", Kind::App, {{0, "select"}, {200, "back"}, {222, "release"}}, 290, bar);
    runObject("plaque leave", Kind::App, {{0, "select"}, {200, "release"}}, 260, bar);
    // [nav:end]
    CaseSim fresh;
    runCase("case browsing", fresh, 640, [](CaseSim &, int) {}, bar, &idleTravel);
    CHECK(idleTravel <= 1.5, "rest: the browsing case's shadow moves %.2f rows over its turntable", idleTravel);
    { CaseSim c = fresh; c.scale = 4096; runCase("case leaving", c, 60, [](CaseSim &s, int t) { if (t == 5) s.wanted = false; }, bar); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true;
      runCase("case turned and zoomed", c, 360, [](CaseSim &s, int t) {
          if (t < 90) s.input(t < 88 ? 1 : 0, t == 0, 0); else if (t < 130) s.input(0, false, -1);
          else if (t < 240) s.input(0, false, 1); else if (t < 330) s.input(t < 328 ? -1 : 0, t == 240, 0); else s.input(0, false, 0);
      }, bar); }
    { CaseSim c = fresh; c.scale = 4096; c.details = true; c.interior.setAvailable(3);
      runCase("case opened from 32 yaws", c, 32 * 60 - 1, [](CaseSim &s, int t) {
          const int k = t / 60, u = t % 60;
          if (u == 0) { s.interior.reset(); s.origin.clear(); s.settle = {}; s.hands = {}; s.automatic = false; s.yaw = (-2000 + k * 1024) & 32767; }
          if (u == 2) s.take(); if (u == 32) s.back();
      }, bar); }
    for (int item = 0; item < 2; ++item) {
        CaseSim c = fresh; c.scale = 4096; c.details = true; c.interior.setAvailable(3);
        runCase(item ? "card in hand" : "manual in hand", c, 340, [item](CaseSim &s, int t) {
            if (t == 5) s.take(); if (t == 45) { s.choose(item); s.take(); }
            if (t >= 90 && t < 150) s.input(1, t == 90, 0); else if (t >= 150 && t < 200) s.input(0, false, 1); else if (t >= 200) s.input(0, false, 0);
            if (t == 230) s.back(); if (t == 290) s.back();
        }, bar, nullptr, /*pieceOnFloor*/item != 0);
    }
    // gameLaunch.cpp: the quick launch begins; once it has settled the card is
    // prepared (gameCasePrepareLaunch); the launch checks pass 20 frames later
    // (gameCaseLaunchReady).
    for (const bool withCase : {false, true}) {
        CaseSim c = fresh; c.scale = withCase ? 4096 : 0; c.wanted = withCase;
        runCase(withCase ? "quick launch with the case" : "card on its own, launched", c, 150, [prepared = -1](CaseSim &s, int t) mutable {
            if (t == 0) s.beginQuick(s.scale > 0);
            if (prepared < 0 && t > 0 && s.quickSettled()) { s.prepareLaunch(); prepared = t; }
            if (prepared >= 0 && t == prepared + 20) s.launchReady();
        }, bar);
    }

    // ------------------------------------------------------------------ inside
    std::printf("inside the arena at rest\n");
    // [nav:begin]
    {
        static const struct { Kind k; const char *name; } kinds[] = {{Kind::Folder, "folder"}, {Kind::Back, "Back arrow"}, {Kind::App, "plaque"}};
        for (const auto &kd : kinds) {
            State st; st.select(kd.k, 1, sourceFor(kd.k), false); if (kd.k == Kind::Folder) attach3(st);
            for (int t = 0; t < 120; ++t) st.tick(1);
            Batch b; memset(la[2], 0, sizeof la[2]); paint(st, b, trig, lp[2], la[2], Rect{0, 0, W, H}, PaintGround);
            const Frame f = measure(la[2], la[2]);   // the shadow layer alone: its own bounds
            CHECK(f.shadow && f.sy1 < H - 1, "inside: the %s's shadow at rest reaches the arena's last row (%d): it is being cut", kd.name, f.sy1);
            // shared: it lies on the kind's own floor line
            CHECK(std::abs(f.cy - (floorFor(kd.k) / 256.0)) <= 3.0, "shared: the %s's shadow is centred on row %.2f, not on its floor line %.2f", kd.name, f.cy, floorFor(kd.k) / 256.0);
            CHECK(f.cx < 96.0, "rule: the %s's shadow is not on the light's far side (centre x %.2f)", kd.name, f.cx);
        }
    }
    // [nav:end]
    {
        CaseSim c; c.scale = 4096; drawCase(c, lp[2], la[2], 2);
        const Frame f = measure(la[2], la[2]);
        CHECK(f.shadow && f.sy1 < H, "inside: the case's shadow at rest leaves the arena (last row %d)", f.sy1);
        CHECK(std::abs(f.cy - GameCaseInteriorRaster::CaseFloorQ8 / 256.0) <= 3.0, "shared: the case's shadow is centred on row %.2f, not on its floor line %.2f", f.cy, GameCaseInteriorRaster::CaseFloorQ8 / 256.0);
    }

    // ------------------------------------------------------------------ split
    // [nav:begin]
    std::printf("the ground layer, composited apart\n");
    {
        State st; st.select(Kind::Folder, 1, sourceFor(Kind::Folder), false); attach3(st);
        static u16 px[GameCaseRaster::Pixels], fpx[GameCaseRaster::Pixels]; static u8 al[GameCaseRaster::Pixels], fal[GameCaseRaster::Pixels];
        memset(al, 0, sizeof al);
        GroundLayer ground; Rect lastBody; uint32_t lastKey = 0; bool lastValid = false;
        int paints = 0, redraws = 0, keyChanges = 0, mismatches = 0, overlapsBody = 0; uint32_t prevGroundKey = 0; long splitArea = 0, unionArea = 0;
        int idlePaints = 0, idleRedraws = 0;   // after arriving, before Enter
        Rect prevGroundRect;
        for (int t = 0; t <= 900; ++t) {
            if (t == 400) st.commit(Action::Enter, st.current().id);
            st.tick(1);
            const uint32_t key = st.paintKey();
            if (!st.active() || (lastValid && key == lastKey)) continue;
            lastKey = key; lastValid = true; ++paints;
            Batch b; const Rect body = paint(st, b, trig, px, al, lastBody, PaintAll, &ground);
            if (ground.changed) ++redraws;
            if (t > 60 && t < 400) { ++idlePaints; idleRedraws += ground.changed; }
            if (ground.key != prevGroundKey) ++keyChanges;
            prevGroundKey = ground.key;
            // the same state, painted whole from nothing
            Batch fb; memset(fal, 0, sizeof fal); paint(st, fb, trig, fpx, fal, Rect{0, 0, W, H});
            for (int i = 0; i < W * H; ++i) if (al[i] != fal[i] || (al[i] && px[i] != fpx[i])) { ++mismatches; break; }
            if (overlaps(body, ground.rect)) ++overlapsBody;
            // what the scene composites: the body's old+new rect, and the ground's only when it changed
            Rect bodyTouched = body; bodyTouched.unite(lastBody);
            Rect groundTouched; if (ground.changed) { groundTouched = ground.valid ? ground.rect : Rect{}; groundTouched.unite(prevGroundRect); }
            Rect one = body; one.unite(lastBody); if (ground.valid) one.unite(ground.rect); one.unite(prevGroundRect);
            splitArea += bodyTouched.pixels() + groundTouched.pixels(); unionArea += one.pixels();
            lastBody = body; if (ground.changed) prevGroundRect = ground.valid ? ground.rect : Rect{};
        }
        if (verbose) std::printf("  folder idle + Enter: %d paints, ground redrawn %d times (key changed %d; in the idle %d of %d paints), composited %.0f px a paint split against %.0f as one rectangle\n",
                                 paints, redraws, keyChanges, idleRedraws, idlePaints, double(splitArea) / paints, double(unionArea) / paints);
        CHECK(mismatches == 0, "split: on %d paints the kept ground layer is not the picture a full repaint gives", mismatches);
        CHECK(overlapsBody == 0, "split: the ground rectangle overlapped the body's on %d paints", overlapsBody);
        CHECK(redraws <= keyChanges + 1, "split: the ground was redrawn %d times for %d key changes", redraws, keyChanges);
        CHECK(redraws < paints, "split: the ground was redrawn on every paint (%d of %d): nothing is being saved", redraws, paints);
        CHECK(splitArea < unionArea, "split: the two rectangles composite more (%ld) than the one round both (%ld)", splitArea, unionArea);
    }
    // [nav:end]

    std::printf(failures ? "stage_ground_test: %d FAILED\n" : "stage_ground_test: all checks pass\n", failures);
    return failures ? 1 : 0;
}
