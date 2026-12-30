// Does the piece in hand - the Game Card or the manual - ever JUMP on its way
// back into the open case, or does anything around its seat pop as it lands
// or lifts?
//
// Owner, 2026-09-22, on hardware: take the card out, zoom in on it and/or turn
// it, put it back without zooming out first, and "the card travels back to a
// position offset far to the right of its slot, then teleports into the
// correct slot on the last frame". Review of the fix, the same day: the
// manual's cover still shifted about a pixel on landing (the tray drew it with
// a different mesh), the lid's clips popped over it on landing and vanished on
// lifting, and the selection halo popped on at landing.
//
// This drives the product's own code, tick by tick, through the calls
// gameCase.cpp makes: GameCaseInterior::Motion (the hinge and extraction
// springs), GameCaseHandling::Hands and GameCaseItem::handFrame (the controls),
// GameCaseItem::Settle (the clips' and the halo's presence), and for every
// picture the same pieces drawInterior() draws with, in its order: the tray,
// GameCaseItem::drawSeated, haloOutline + halo, ClipPatch::keep, place +
// drawHeld, ClipPatch::restore - through the raster's own Scene and
// surfacePoint.
//
// GEOMETRY, for every drive, from the moment B is pressed until the piece is
// seated (pick-up drives: from A until it is in hand). Motion is measured on
// eight points fixed to the piece and its turning centre; the seat on the
// piece's real mesh - every vertex of every face that carries its own art
// (the manual's cover and back, the card's label), keyed by texel, taken from
// the faces the product actually built.
//   swap    the largest step, real mesh and fixed points, between the last
//           frame in hand and the first frame seated. Under a pixel.
//   arrive  where the motion itself lands: the piece placed at extraction 0,
//           drawn in hand, against the piece the tray draws. Under 0.05 px,
//           same mesh (the same texels, all of them).
//   spike   no frame moves the centre or any point more than twice as far as
//           the larger of the frames either side of it, unless it moves less
//           than a pixel; no frame turns the piece more than twice as far as
//           its neighbours, unless by under a degree. (The extraction spring's
//           own last step - it snaps the final 12 of 4096 to rest - turns a
//           half-turned piece about half a degree; that is allowed.)
//   centre  the largest step of the piece's centre, against the largest step
//           of an ordinary put-back of the same piece at the same case zoom.
//           The bound grows only with the straight-line distance this drive
//           covers - a piece zoomed in starts higher - with 20% slack for the
//           shape of the path, and never drops below the ordinary step.
//   past    how far the centre ever goes beyond its slot (or behind where it
//           started), along the line it travels. Under a pixel.
//   turn    with nothing pressed, the piece's yaw and tilt move only as the
//           extraction moves: no frame turns it by more than the whole way
//           times that frame's share of the extraction, plus 0.2 degrees.
//   corner  the largest per-frame step of any fixed point: reported.
// And, independent of any drive:
//   sweep   the placement at every extraction value 0..4096 for a spread of
//           zooms, turns and case zooms: the centre moves no more than a
//           quarter pixel, the facing no more than 0.1 degrees, between
//           neighbouring values (whole-unit offsets once made 0.7-3.6 px steps).
//   seats   at every hinge angle and case zoom, the piece the tray draws is
//           the piece in hand at extraction 0: the same texels, within 0.05 px.
//
// PICTURES. Every frame composed as the menu shows it (alpha over a light
// ground), compared pixel by pixel; a pixel "changes" when any channel moves
// by more than 8 of 255.
//   swap    the frame with the piece in flight at extraction 0 against the
//           frame with it seated, both pieces, three case zooms, fresh and
//           after zooming and turning it: at most 40 pixels change (the manual
//           was 390 to 1138; what is left is single pixels where the tray's
//           own walls stand a hair in front of the seated piece's edge).
//   land    the real landing frame (after a lift and a put-back, same cases)
//           changes at most 40 pixels more than the same last step would
//           with the piece still in hand (at the landing frame's clips and
//           halo): the landing adds nothing but the swap. (The spring's last
//           step is its biggest late one - it snaps the final 13 of 4096 - so
//           the landing frame moves more than the frame before it.)
//   clips   how much of the lid's clips is on screen, read back from the
//           pixels of every frame of the lift and the landing, moves by at
//           most 0.4 of the whole between two frames (a pop moves 1.0).
//   halo    the same for the selection halo, at most 0.35 a frame (an eased
//           8-frame fade moves about 0.19; the halo's own blending and the
//           piece passing over it make the reading noisy).
//   clip@   on the landing frame the clips move at most 0.02 more (they are
//   halo@   back already) and the halo at most 0.1 (it is only starting).
//   clips   the seated manual covers none of the lid's clips' pixels.
//   room    every clip fits ClipPatch's capacity at every case zoom.
//
//   case_putback_test                    exit 0 = every drive and check passes
//   case_putback_test --frames <dir> <drive>
//       writes the tray as drawInterior draws it, one 192x152 PPM per frame,
//       for one of the simple drives (for looking at the motion)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "gameCaseHandling.h"
#include "gameCaseInterior.h"
#include "gameCaseItem.h"

using GameCaseRaster::Pose;
using GameCaseRaster::Pixels;
using GameCaseRaster::Width;
using GameCaseRaster::Height;
using GameCaseInteriorRaster::Point;
using GameCaseInteriorRaster::Scene;
using GameCaseInteriorRaster::Vertex;
using GameCaseInterior::View;

static int hsin(int a) { return int(std::lround(std::sin(double(a & 32767) * 2.0 * M_PI / 32768.0) * 4096.0)); }
static int hcos(int a) { return int(std::lround(std::cos(double(a & 32767) * 2.0 * M_PI / 32768.0) * 4096.0)); }
struct HostTrig { int sin(int a) const { return hsin(int16_t(a)); } int cos(int a) const { return hcos(int16_t(a)); } };
static const HostTrig trig;
static Scene scene; // one arena, as gameCase.cpp's renderScene
static GameCaseItem::ClipPatch clipPatch;

static double degrees(int angle) { return angle * 360.0 / 32768.0; }
static double wrapDeg(double d) { while (d > 180) d -= 360; while (d <= -180) d += 360; return d; }

// The piece's own art, and the case's. Separate arrays, so a face's texture
// pointer says which printed surface it is.
static uint16_t cover[128 * 128], backCover[128 * 128], label[128 * 128], outside[128 * 128], plastic[128 * 128];
static void textures() {
    for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
        const int i = y * 128 + x, check = ((x / 16) + (y / 16)) & 1, fine = ((x / 5) + (y / 5)) & 1;
        cover[i] = GameCaseRaster::rgb(28, 8 + check * 6 + fine * 3, 6);
        backCover[i] = GameCaseRaster::rgb(20, 20 - fine * 4, 24);
        label[i] = GameCaseRaster::rgb(4 + check * 4, 12 + fine * 3, 28);
        outside[i] = GameCaseRaster::rgb(6 + (x >> 3), 10, 14 + (y >> 4));
    }
    GameCaseInteriorRaster::casePlastic(plastic);
}

// Eight points fixed to the piece, in the frame its mesh is built in, and the
// point it turns about.
static Vertex corner(int item, int i, int z0, int z1) {
    const int sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1;
    const bool back = i & 4;
    if (item == 1) return {sx * 17, sy * 18, back ? z1 : z0};
    return {sx * 52, sy * 51, back ? 1 : -1};
}
static Vertex anchor(int item, int z0, int z1) { return item == 1 ? Vertex{0, 0, (z0 + z1) / 2} : Vertex{0, 0, 0}; }

// Real-mesh points: every vertex of every face carrying the piece's own art,
// keyed by texture and texel.
using Key = uint32_t;
struct Pt { double x, y; };
using Mesh = std::map<Key, Pt>;
static void collect(const Scene &sc, int first, Mesh &out) {
    for (int f = first; f < sc.count; ++f) {
        const auto &face = sc.faces[f];
        const Key tex = face.texture == cover ? 1 : face.texture == backCover ? 2 : face.texture == label ? 3 : 0;
        if (!tex) continue;
        for (const auto &p : face.p) out[tex << 16 | Key(p.u >> 16 & 255) << 8 | Key(p.v >> 16 & 255)] = {p.x / 256.0, p.y / 256.0};
    }
}
// Worst distance over the texels both meshes have; `same` says whether they
// have exactly the same texels.
static double meshStep(const Mesh &a, const Mesh &b, bool *same = nullptr) {
    double worst = 0; size_t common = 0;
    for (const auto &kv : a) {
        auto it = b.find(kv.first);
        if (it == b.end()) continue;
        ++common;
        worst = std::max(worst, std::hypot(kv.second.x - it->second.x, kv.second.y - it->second.y));
    }
    if (same) *same = common == a.size() && common == b.size() && common > 0;
    return worst;
}

struct Frame {
    double x[8], y[8];
    double ax, ay;    // the turning centre, projected
    double yaw, tilt; // the piece's own facing, degrees
    Mesh mesh;
    int e;
    bool seated;
    double cx() const { return ax; }
    double cy() const { return ay; }
};
static double cornerStep(const Frame &a, const Frame &b) {
    double worst = 0;
    for (int i = 0; i < 8; ++i) worst = std::max(worst, std::hypot(a.x[i] - b.x[i], a.y[i] - b.y[i]));
    return worst;
}
static double centreStep(const Frame &a, const Frame &b) { return std::hypot(a.cx() - b.cx(), a.cy() - b.cy()); }

// gameCase.cpp's state while Details is open, and the calls it makes.
struct Sim {
    int scale = 4096, zoom = 4096, yaw = -2000;
    bool automatic = false;
    uint32_t motionAge = 0;
    GameCaseInterior::Motion interior;
    GameCaseInterior::Origin origin;
    GameCaseItem::Held held;
    GameCaseItem::Settle settle;
    GameCaseHandling::Hands hands;

    int tilt() const { return -420 + (automatic ? hsin(int(motionAge * 36)) / 56 : 0); }
    int lift() const { return GameCaseRaster::RestLift + (automatic ? hsin(int(motionAge * 36)) / 8 : 0); }
    Pose base() const { return {hsin(yaw), hcos(yaw), hsin(tilt()), hcos(tilt()), scale * zoom / 4096, lift(), scale}; }
    GameCaseItem::Tray tray() const {
        const int h = interior.hinge;
        return GameCaseItem::openCase(trig, base(), h, origin.yawAt(h), origin.tiltAt(h),
                                      origin.captured ? origin.lift : base().lift);
    }
    // gameOverview.cpp, once per frame outside the contents view.
    void input(int direction, bool newPress, int zoomDir) {
        if (interior.view == View::Open) return;
        if (direction || !automatic) { automatic = false; hands.press(direction, !newPress); } // gameCaseTurn
        hands.zoom = zoomDir;                                                              // gameCaseZoom
        if (zoomDir) automatic = false;
    }
    void take() { // gameCaseTake
        if (!interior.active()) origin.capture(yaw, tilt(), lift(), zoom, automatic, motionAge);
        if (interior.view == View::Closed) hands = {};
        interior.take();
        if (interior.view == View::Item && !interior.extraction) held.pickUp();
    }
    void back() { hands = {}; interior.back(); } // gameCaseBack
    void tick() { // gameCaseTick, one display frame, interior branch
        interior.tick();
        settle.tick(interior);
        if (interior.view == View::Item) GameCaseItem::handFrame(hands, held, interior, automatic);
    }
    // The piece placed at extraction e and drawn in hand (e > 0 in the product).
    Frame placedAt(int e) const {
        Frame f{};
        const int which = interior.selected;
        const auto at = GameCaseItem::place(trig, tray(), which, e, held);
        scene.count = 0;
        GameCaseItem::drawHeld(scene, at, which, cover, backCover, label, false);
        collect(scene, 0, f.mesh);
        for (int i = 0; i < 8; ++i) {
            const Point p = GameCaseInteriorRaster::surfacePoint(scene.transform(corner(which, i, at.z0, at.z1), false), scene.pose, 0, 0);
            f.x[i] = (p.x + at.nudgeX) / 256.0; f.y[i] = p.y / 256.0;
        }
        const Point c = GameCaseInteriorRaster::surfacePoint(scene.transform(anchor(which, at.z0, at.z1), false), scene.pose, 0, 0);
        f.ax = (c.x + at.nudgeX) / 256.0; f.ay = c.y / 256.0;
        f.yaw = std::atan2(at.pose.sinYaw, at.pose.cosYaw) * 180 / M_PI;
        f.tilt = std::atan2(at.pose.sinTilt, at.pose.cosTilt) * 180 / M_PI;
        f.e = e; f.seated = false;
        return f;
    }
    // The piece as the tray draws it, seated. Its mesh comes from the faces
    // drawSeated builds; its fixed points from the seat's own frame.
    Frame seatedPiece() const {
        Frame f{};
        const int which = interior.selected;
        const auto t = tray();
        scene.count = 0; scene.pose = t.pose;
        GameCaseItem::openTray(scene, trig, t.hinge);
        GameCaseItem::drawSeated(scene, trig, t, which == 0, which == 1, cover, backCover, label, false);
        collect(scene, 0, f.mesh);
        if (which == 0) {
            // The manual's seat is the hand's frame at extraction 0.
            const auto at = GameCaseItem::place(trig, t, 0, 0, GameCaseItem::Held{});
            GameCaseItem::holdFrame(scene, at);
            for (int i = 0; i < 8; ++i) {
                const Point p = GameCaseInteriorRaster::surfacePoint(scene.transform(corner(0, i, at.z0, at.z1), false), scene.pose, 0, 0);
                f.x[i] = (p.x + at.nudgeX) / 256.0; f.y[i] = p.y / 256.0;
            }
            const Point c = GameCaseInteriorRaster::surfacePoint(scene.transform(anchor(0, at.z0, at.z1), false), scene.pose, 0, 0);
            f.ax = (c.x + at.nudgeX) / 256.0; f.ay = c.y / 256.0;
            f.yaw = degrees(GameCaseItem::seatYaw(t, 0));
        } else {
            scene.pose = t.pose; GameCaseItem::openTray(scene, trig, t.hinge); scene.offsetY = GameCaseItem::CardSeatY;
            for (int i = 0; i < 8; ++i) {
                const Point p = GameCaseInteriorRaster::surfacePoint(
                    scene.transform(corner(1, i, GameCaseItem::CardSeatFront, GameCaseItem::CardSeatBack), false), scene.pose, 0, 0);
                f.x[i] = p.x / 256.0; f.y[i] = p.y / 256.0;
            }
            const Point c = GameCaseInteriorRaster::surfacePoint(
                scene.transform(anchor(1, GameCaseItem::CardSeatFront, GameCaseItem::CardSeatBack), false), scene.pose, 0, 0);
            f.ax = c.x / 256.0; f.ay = c.y / 256.0;
            scene.offsetY = 0;
            f.yaw = degrees(t.yaw);
        }
        f.tilt = degrees(t.tilt);
        f.e = 0; f.seated = true;
        return f;
    }
    // What drawInterior() draws for the selected piece this frame.
    Frame capture() const { return interior.extraction ? placedAt(interior.extraction) : seatedPiece(); }
    // Where the motion itself ends: the piece placed at extraction 0.
    Frame arrival() const { return placedAt(0); }
    // Tick until the springs and the tray's settling are all at rest.
    void settleDown(int limit = 400) {
        for (int i = 0; i < limit; ++i) {
            const bool still = interior.hinge == (interior.view != View::Closed ? 4096 : 0)
                            && interior.extraction == (interior.view == View::Item ? 4096 : 0);
            GameCaseItem::Settle next = settle; next.tick(interior);
            if (still && next.clips == settle.clips && next.halo == settle.halo) return;
            tick();
        }
    }
};

// ------------------------------------------------------------- pictures ---
static uint16_t px[Pixels];
static uint8_t al[Pixels];
// drawInterior(), in its order, for the selected piece at extraction `e`:
// `inFlight` draws it in hand (the product does exactly when e > 0), with
// the clips and the halo at the given presences.
static void paintAt(const Sim &s, int e, bool inFlight, int clips, int halo) {
    const int which = s.interior.selected;
    const auto t = s.tray();
    memset(al, 0, sizeof al);
    scene.count = 0; scene.overflowed = false; scene.pose = t.pose;
    GameCaseItem::openTray(scene, trig, t.hinge);
    scene.caseShadow(px, al);
    scene.casePanel(false, outside, plastic, nullptr);
    scene.casePanel(true, outside, plastic, nullptr);
    scene.caseHinge(); scene.trayHardware();
    GameCaseItem::drawSeated(scene, trig, t, !(which == 0 && inFlight), !(which == 1 && inFlight), cover, backCover, label, false);
    scene.draw(px, al);
    if (halo && s.interior.selectable(which)) {
        Point points[4]; GameCaseItem::haloOutline(scene, t.pose, which, points);
        GameCaseInteriorRaster::halo(points, 20, px, al, GameCaseItem::Settle::shown(halo));
    }
    if (inFlight) {
        const auto at = GameCaseItem::place(trig, t, which, e, s.held);
        const bool withClips = which == 0 && clips > 0;
        if (withClips) clipPatch.keep(scene, trig, t, px, al);
        scene.count = 0;
        GameCaseItem::drawHeld(scene, at, which, cover, backCover, label, false);
        scene.draw(px, al);
        if (withClips) clipPatch.restore(px, al, GameCaseItem::Settle::shown(clips));
    }
}
// The frame the product draws now.
static void paint(const Sim &s) { paintAt(s, s.interior.extraction, s.interior.extraction > 0, s.settle.clips, s.settle.halo); }
using RGB = std::vector<unsigned char>;
static RGB compose() {
    RGB out(Pixels * 3);
    for (int i = 0; i < Pixels; ++i) {
        const int a = al[i]; const uint16_t c = px[i]; const int bg = 235;
        auto ch = [&](int v) { return (unsigned char)((v * 255 / 31 * a + bg * (31 - a)) / 31); };
        out[i * 3] = ch(c & 31); out[i * 3 + 1] = ch((c >> 5) & 31); out[i * 3 + 2] = ch((c >> 10) & 31);
    }
    return out;
}
static int channelDiff(const RGB &a, const RGB &b, int i) {
    return std::max({std::abs(a[i * 3] - b[i * 3]), std::abs(a[i * 3 + 1] - b[i * 3 + 1]), std::abs(a[i * 3 + 2] - b[i * 3 + 2])});
}
struct Change { int count = 0, worst = 0; };
static Change change(const RGB &a, const RGB &b, const std::vector<uint8_t> *mask = nullptr) {
    Change c;
    for (int i = 0; i < Pixels; ++i) {
        if (mask && !(*mask)[i]) continue;
        const int d = channelDiff(a, b, i);
        if (d > 8) ++c.count;
        c.worst = std::max(c.worst, d);
    }
    return c;
}
static void writePPM(const std::string &path, const RGB &img) {
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) { perror(path.c_str()); exit(2); }
    fprintf(f, "P6\n%d %d\n255\n", Width, Height); fwrite(img.data(), 1, img.size(), f); fclose(f);
}

// ------------------------------------------------------------------ drives ---
struct Drive {
    std::string name;
    int item;
    int caseZoom = 4096;
    bool automatic = false;
    std::function<void(Sim &)> inHand; // after the pick-up settles, before B
    bool pickUpWindow = false;         // measure a pick-up instead of a put-back
    bool pressing = false;             // the player turns the piece inside the window
    std::function<void(Sim &, std::vector<Frame> &)> custom; // full control
};
static void hold(Sim &s, int ticks, int direction, int zoomDir) {
    for (int i = 0; i < ticks; ++i) { s.input(direction, i == 0, zoomDir); s.tick(); }
    s.input(0, false, 0);
}
static Sim openedCase(const Drive &d) {
    Sim s; s.zoom = d.caseZoom; s.automatic = d.automatic; s.motionAge = 37;
    s.interior.setAvailable(3);
    s.take(); s.settleDown();                   // A: open the case
    s.interior.choose(d.item);
    s.settleDown();
    return s;
}
static std::vector<Frame> run(const Drive &d, Sim *out = nullptr) {
    std::vector<Frame> frames;
    Sim s = openedCase(d);
    if (d.custom) { d.custom(s, frames); if (out) *out = s; return frames; }
    s.take(); s.settleDown();                   // A: take the piece out
    if (d.inHand) d.inHand(s);
    s.settleDown();
    frames.push_back(s.capture());
    s.back();                                   // B: put it back
    for (int i = 0; i < 200; ++i) { s.input(0, false, 0); s.tick(); frames.push_back(s.capture()); if (frames.back().seated && frames[frames.size() - 2].seated) break; }
    if (out) *out = s;
    return frames;
}

struct Result {
    double swap = 0, arrive = 0, centre = 0, corner = 0, past = 0, turnExcess = 0, distance = 0;
    double spikeCentre = 0, spikeCorner = 0, spikeTurn = 0;
    bool sameMesh = true;
};
// How far any step goes beyond both `floor` and twice its larger neighbour.
static double spike(const std::vector<double> &steps, double floor) {
    double worst = -1e9;
    for (size_t k = 0; k < steps.size(); ++k) {
        const double prev = k ? steps[k - 1] : 0, next = k + 1 < steps.size() ? steps[k + 1] : 0;
        worst = std::max(worst, steps[k] - std::max(floor, 2 * std::max(prev, next)));
    }
    return worst;
}
static Result measure(const std::vector<Frame> &f, const Sim &end, bool pickUp, bool pressing) {
    Result r;
    size_t last = f.size() - 1;
    if (!pickUp) for (size_t i = 0; i < f.size(); ++i) if (f[i].seated) { last = i; break; }
    const Frame &from = f.front(), &to = f[last];
    const double ax = from.cx(), ay = from.cy(), bx = to.cx(), by = to.cy();
    const double len = std::max(1e-9, std::hypot(bx - ax, by - ay));
    r.distance = len;
    std::vector<double> yaw(f.size());
    yaw[0] = from.yaw;
    for (size_t i = 1; i < f.size(); ++i) yaw[i] = yaw[i - 1] + wrapDeg(f[i].yaw - f[i - 1].yaw);
    const double yawWay = std::abs(yaw[last] - yaw[0]), tiltWay = std::abs(to.tilt - from.tilt);
    const double eSpan = std::max(1.0, double(std::abs(to.e - from.e)));
    std::vector<double> centres, corners, turns;
    for (size_t i = 1; i <= last; ++i) {
        const Frame &a = f[i - 1], &b = f[i];
        centres.push_back(centreStep(a, b)); corners.push_back(cornerStep(a, b));
        turns.push_back(std::max(std::abs(yaw[i] - yaw[i - 1]), std::abs(b.tilt - a.tilt)));
        r.centre = std::max(r.centre, centres.back());
        r.corner = std::max(r.corner, corners.back());
        if (a.seated != b.seated && !pickUp) r.swap = std::max({r.swap, corners.back(), meshStep(a.mesh, b.mesh)});
        const double along = ((b.cx() - ax) * (bx - ax) + (b.cy() - ay) * (by - ay)) / len;
        r.past = std::max({r.past, along - len, -along});
        if (!pressing) {
            const double share = std::abs(b.e - a.e) / eSpan;
            r.turnExcess = std::max(r.turnExcess, std::abs(yaw[i] - yaw[i - 1]) - (yawWay * share + 0.2));
            r.turnExcess = std::max(r.turnExcess, std::abs(b.tilt - a.tilt) - (tiltWay * share + 0.2));
        }
    }
    r.spikeCentre = spike(centres, 1.0); r.spikeCorner = spike(corners, 1.0); r.spikeTurn = spike(turns, 1.0);
    if (!pickUp) r.arrive = meshStep(end.arrival().mesh, end.seatedPiece().mesh, &r.sameMesh);
    return r;
}

// How many dots may change as a piece seats, land beyond its motion, or cover the lid's clips. These are for hard edges; with the
// smooth ones the dots along every edge change too: run-case-putback.sh gives that look its own numbers.
#ifndef SWAP_DOTS
#define SWAP_DOTS 40
#define LAND_DOTS 40
#define CLIP_DOTS 0
#endif
int main(int argc, char **argv) {
    textures();
    std::vector<Drive> drives;
    for (int item : {1, 0}) {
        const std::string piece = item ? "card" : "manual";
        auto add = [&](std::string name, std::function<void(Sim &)> inHand, int caseZoom = 4096, bool autom = false) {
            Drive d; d.name = piece + " " + name; d.item = item; d.inHand = inHand; d.caseZoom = caseZoom; d.automatic = autom;
            drives.push_back(d);
        };
        add("ordinary", nullptr);
        add("zoom in", [](Sim &s) { hold(s, 36, 0, 1); });
        add("zoom out", [](Sim &s) { hold(s, 20, 0, -1); });
        add("turn a little", [](Sim &s) { hold(s, 12, 1, 0); });
        add("turn a quarter", [](Sim &s) { hold(s, 52, -1, 0); });
        add("turn half way", [](Sim &s) { while (std::abs(s.held.yaw) < 15600) hold(s, 1, 1, 0); });
        add("zoom in, then turn", [](Sim &s) { hold(s, 36, 0, 1); hold(s, 40, 1, 0); });
        add("turn, then zoom in", [](Sim &s) { hold(s, 40, 1, 0); hold(s, 36, 0, 1); });
        add("turn and zoom together", [](Sim &s) { hold(s, 60, -1, 1); });
        add("zoom out and turn together", [](Sim &s) { hold(s, 45, 1, -1); });
        add("left spinning on its own", [](Sim &s) { for (int i = 0; i < 150; ++i) { s.input(0, false, 0); s.tick(); } }, 4096, true);
        add("case zoomed out first", nullptr, 3072);
        add("case zoomed in first, card zoomed in", [](Sim &s) { hold(s, 36, 0, 1); }, 6144);
        add("case zoomed out first, zoom in and turn", [](Sim &s) { hold(s, 36, 0, 1); hold(s, 30, 1, 0); }, 3072);
        {   // B while R and Right are still held: gameCaseBack drops both.
            Drive d; d.name = piece + " put back while still turning and zooming"; d.item = item;
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                s.take(); s.settleDown();
                for (int i = 0; i < 30; ++i) { s.input(1, i == 0, 1); s.tick(); }
                f.push_back(s.capture()); s.back();
                for (int i = 0; i < 200; ++i) { s.input(1, false, 1); s.tick(); f.push_back(s.capture()); if (f.back().seated && f[f.size() - 2].seated) break; }
            };
            drives.push_back(d);
        }
        {   // B before the piece is fully out.
            Drive d; d.name = piece + " put back half way out"; d.item = item;
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                s.take(); for (int i = 0; i < 4; ++i) { s.input(0, false, 1); s.tick(); }
                f.push_back(s.capture()); s.back();
                for (int i = 0; i < 200; ++i) { s.tick(); f.push_back(s.capture()); if (f.back().seated && f[f.size() - 2].seated) break; }
            };
            drives.push_back(d);
        }
        {   // A again while it is going back: it reverses, then B again.
            Drive d; d.name = piece + " taken again on its way back"; d.item = item;
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                s.take(); s.settleDown(); hold(s, 36, 0, 1); hold(s, 30, 1, 0); s.settleDown();
                f.push_back(s.capture()); s.back();
                for (int i = 0; i < 5; ++i) { s.tick(); f.push_back(s.capture()); }
                s.take();
                for (int i = 0; i < 6; ++i) { s.tick(); f.push_back(s.capture()); }
                s.back();
                for (int i = 0; i < 200; ++i) { s.tick(); f.push_back(s.capture()); if (f.back().seated && f[f.size() - 2].seated) break; }
            };
            drives.push_back(d);
        }
        {   // Turned right round, put back, taken again and turned on while it
            // comes back out: the facing crosses half a turn mid-flight.
            Drive d; d.name = piece + " taken again and turned on the way out"; d.item = item; d.pressing = true;
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                s.take(); s.settleDown();
                while (s.held.yaw < 15000) hold(s, 1, -1, 0);
                f.push_back(s.capture()); s.back();
                for (int i = 0; i < 6; ++i) { s.tick(); f.push_back(s.capture()); }
                s.take();
                for (int i = 0; i < 24; ++i) { s.input(-1, i == 0, 0); s.tick(); f.push_back(s.capture()); }
                s.input(0, false, 0); s.back();
                for (int i = 0; i < 200; ++i) { s.tick(); f.push_back(s.capture()); if (f.back().seated && f[f.size() - 2].seated) break; }
            };
            drives.push_back(d);
        }
        {   // Zoom and turn, put back, pick up again: measured from the second A.
            Drive d; d.name = piece + " picked up again after a zoomed put-back"; d.item = item; d.pickUpWindow = true;
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                s.take(); s.settleDown(); hold(s, 36, 0, 1); hold(s, 30, 1, 0); s.settleDown();
                s.back(); s.settleDown();
                f.push_back(s.capture()); s.take();
                for (int i = 0; i < 200 && s.interior.extraction != 4096; ++i) { s.tick(); f.push_back(s.capture()); }
            };
            drives.push_back(d);
        }
        {   Drive d; d.name = piece + " ordinary pick-up"; d.item = item; d.pickUpWindow = true;
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                f.push_back(s.capture()); s.take();
                for (int i = 0; i < 200 && s.interior.extraction != 4096; ++i) { s.tick(); f.push_back(s.capture()); }
            };
            drives.push_back(d);
        }
    }

    if (argc == 4 && !strcmp(argv[1], "--frames")) {
        for (auto &d : drives) if (d.name == argv[3]) {
            if (d.custom) { fprintf(stderr, "\"%s\" is scripted; --frames replays the simple drives only\n", argv[3]); return 2; }
            Sim s = openedCase(d);
            int n = 0;
            auto shoot = [&] { char name[64]; snprintf(name, sizeof name, "/%03d.ppm", n++); paint(s); writePPM(argv[2] + std::string(name), compose()); };
            s.take(); s.settleDown(); if (d.inHand) d.inHand(s); s.settleDown();
            for (int i = 0; i < 4; ++i) shoot();
            s.back();
            for (int i = 0; i < 40; ++i) { s.tick(); shoot(); }
            printf("wrote %d frames of \"%s\" to %s\n", n, argv[3], argv[2]);
            return 0;
        }
        fprintf(stderr, "no drive named \"%s\"\n", argv[3]);
        return 2;
    }

    // Ordinary references: the same piece, the same case zoom, nothing done to it.
    auto reference = [&](int item, int caseZoom, bool pickUp) {
        Drive d; d.item = item; d.caseZoom = caseZoom;
        if (pickUp) {
            d.custom = [](Sim &s, std::vector<Frame> &f) {
                f.push_back(s.capture()); s.take();
                for (int i = 0; i < 200 && s.interior.extraction != 4096; ++i) { s.tick(); f.push_back(s.capture()); }
            };
        }
        Sim end; auto f = run(d, &end);
        return measure(f, end, pickUp, false);
    };

    int failures = 0;
    double worstSwap = 0, worstCorner = 0;
    printf("GEOMETRY\n%-50s %5s %6s %6s %6s %5s %5s %6s %6s  %s\n", "drive (px, deg)", "swap", "arrive", "centre", "bound", "past", "turn", "spike", "corner", "");
    for (auto &d : drives) {
        Sim end; const auto f = run(d, &end);
        const Result r = measure(f, end, d.pickUpWindow, d.pressing);
        const Result ref = reference(d.item, d.caseZoom, d.pickUpWindow);
        const double bound = ref.centre * std::max(1.0, r.distance / std::max(1e-9, ref.distance)) * 1.2;
        const double spikes = std::max({r.spikeCentre, r.spikeCorner, r.spikeTurn});
        std::string why;
        if (r.swap > 1.0) why += " swap";
        if (!d.pickUpWindow && (r.arrive > 0.05 || !r.sameMesh)) why += " arrive";
        if (spikes > 0) why += " spike";
        if (r.centre > bound) why += " centre";
        if (r.past > 1.0) why += " past";
        if (r.turnExcess > 0) why += " turn";
        if (!why.empty()) ++failures;
        worstSwap = std::max(worstSwap, r.swap); worstCorner = std::max(worstCorner, r.corner);
        printf("%-50s %5.2f %6.2f %6.2f %6.2f %5.2f %5.2f %6.2f %6.2f  %s\n", d.name.c_str(), r.swap,
               d.pickUpWindow ? 0.0 : r.arrive, r.centre, bound, r.past, std::max(0.0, r.turnExcess),
               std::max(0.0, spikes), r.corner, why.empty() ? "ok" : ("FAIL:" + why).c_str());
    }

    // The placement itself, at every extraction value.
    double sweepCentre = 0, sweepTurn = 0;
    int sweepAt = -1; std::string sweepWhat;
    for (int item : {1, 0}) for (int caseZoom : {3072, 4096, 6144}) for (int zoom : {3072, 4096, 5000, 6144})
    for (int yaw : {0, 700, -5000, 9000, 16000, -16384}) {
        Drive d; d.item = item; d.caseZoom = caseZoom;
        Sim s = openedCase(d); s.take(); s.settleDown();
        s.held.yaw = yaw; s.held.zoom = zoom;
        Frame prev = s.placedAt(0);
        for (int e = 1; e <= 4096; ++e) {
            const Frame f = s.placedAt(e);
            const double c = centreStep(prev, f), t = std::max(std::abs(wrapDeg(f.yaw - prev.yaw)), std::abs(f.tilt - prev.tilt));
            if (c > sweepCentre) { sweepCentre = c; sweepAt = e; sweepWhat = std::string(item ? "card" : "manual") + " zoom " + std::to_string(zoom) + " yaw " + std::to_string(yaw) + " case " + std::to_string(caseZoom); }
            sweepTurn = std::max(sweepTurn, t);
            prev = f;
        }
    }
    const bool sweepOk = sweepCentre <= 0.25 && sweepTurn <= 0.1;
    printf("\nsweep   largest centre step between neighbouring extraction values %.3f px (%s, at %d), facing %.3f deg  %s\n",
           sweepCentre, sweepWhat.c_str(), sweepAt, sweepTurn, sweepOk ? "ok" : "FAIL");
    if (!sweepOk) ++failures;

    // Both seats, at every hinge angle and case zoom: the piece the tray draws
    // is the piece in hand at extraction 0, texel for texel.
    double seatWorst = 0; int seatAt = -1; std::string seatWhat; bool seatsOk = true;
    for (int item : {1, 0}) for (int caseZoom : {3072, 4096, 6144}) for (int hinge = 0; hinge <= 4096; hinge += 32) {
        Drive d; d.item = item; d.caseZoom = caseZoom;
        Sim s = openedCase(d);
        s.interior.hinge = hinge;
        for (int zoom : {3072, 4096, 6144}) {
            s.held.yaw = 5000; s.held.zoom = zoom;
            bool same = false;
            const double miss = meshStep(s.placedAt(0).mesh, s.seatedPiece().mesh, &same);
            if (miss > 0.05 || !same) seatsOk = false;
            if (miss > seatWorst || !same) { seatWorst = std::max(seatWorst, miss); seatAt = hinge; seatWhat = std::string(item ? "card" : "manual") + (same ? "" : ", different mesh"); }
        }
    }
    printf("seats   worst miss between the piece in hand at extraction 0 and the piece the tray draws: %.3f px (%s, hinge %d)  %s\n",
           seatWorst, seatWhat.c_str(), seatAt, seatsOk ? "ok" : "FAIL");
    if (!seatsOk) ++failures;

    // ------------------------------------------------------------ pictures
    printf("\nPICTURES (pixels changed by more than 8 of 255; worst change)\n");
    // Isolated swap: in flight at extraction 0 against seated. (The halo is
    // off in both: it is never on while a piece is in flight - Settle - and it
    // is drawn under the piece in hand, over the piece seated.)
    printf("%-44s %13s  %s\n", "swap: in flight at 0 vs seated", "px / worst", "");
    for (int item : {0, 1}) for (int caseZoom : {3072, 4096, 6144}) for (int inspected : {0, 1}) {
        Drive d; d.item = item; d.caseZoom = caseZoom;
        Sim s = openedCase(d); s.take(); s.settleDown();
        if (inspected) { hold(s, 36, 0, 1); hold(s, 30, 1, 0); s.settleDown(); }
        s.back(); s.settleDown();
        paintAt(s, 0, true, 4096, 0); const RGB a = compose();
        paintAt(s, 0, false, 4096, 0); const RGB b = compose();
        const Change c = change(a, b);
        const bool ok = c.count <= SWAP_DOTS;
        if (!ok) ++failures;
        char name[96]; snprintf(name, sizeof name, "%s, case %.2fx%s", item ? "card" : "manual", caseZoom / 4096.0, inspected ? ", after zoom+turn" : "");
        printf("  %-42s %6d / %3d  %s\n", name, c.count, c.worst, ok ? "ok" : "FAIL");
    }
    // Real liftings and landings, painted frame by frame as the product
    // paints them. For every frame, how much of the clips and of the halo is
    // actually on screen is read back from the pixels: the frame against the
    // same frame with that layer absent and fully present (a least-squares
    // ratio over the pixels the layer changes). A fade moves it a little each
    // frame; a pop moves it all the way at once.
    printf("%-44s %8s %8s %8s %6s %6s %6s %6s %6s\n", "lifting and landing (px changed; steps)", "before", "landing", "motion", "extra", "clips", "halo", "clip@", "halo@");
    // NAN when the layer makes no difference this frame (the piece in flight
    // is not over the clips, say): nothing to measure, and no step counted.
    auto presence = [](const RGB &pic, const RGB &none, const RGB &full) {
        double num = 0, den = 0;
        for (int i = 0; i < Pixels; ++i) {
            if (channelDiff(none, full, i) <= 8) continue;
            for (int c = 0; c < 3; ++c) {
                const double d = full[i * 3 + c] - none[i * 3 + c];
                num += (pic[i * 3 + c] - none[i * 3 + c]) * d; den += d * d;
            }
        }
        return den > 0 ? num / den : NAN;
    };
    for (int item : {0, 1}) for (int caseZoom : {3072, 4096, 6144}) for (int inspected : {0, 1}) {
        Drive d; d.item = item; d.caseZoom = caseZoom;
        Sim s = openedCase(d);
        std::vector<RGB> frames; std::vector<int> es; std::vector<double> clipW, haloW;
        auto shoot = [&] {
            const int e = s.interior.extraction;
            paint(s); frames.push_back(compose()); es.push_back(e);
            const RGB &pic = frames.back();
            double cw = 1;
            if (item == 0 && e) {
                paintAt(s, e, true, 0, s.settle.halo); const RGB none = compose();
                paintAt(s, e, true, 4096, s.settle.halo); const RGB full = compose();
                cw = presence(pic, none, full);
            }
            clipW.push_back(cw);
            paintAt(s, e, e > 0, s.settle.clips, 0); const RGB none = compose();
            paintAt(s, e, e > 0, s.settle.clips, 4096); const RGB full = compose();
            haloW.push_back(presence(pic, none, full));
        };
        // Lift it, turn and zoom it if this case asks, put it back.
        shoot(); s.take();
        for (int i = 0; i < 30; ++i) { s.tick(); shoot(); }
        if (inspected) {
            for (int i = 0; i < 36; ++i) { s.input(0, i == 0, 1); s.tick(); shoot(); }
            for (int i = 0; i < 30; ++i) { s.input(1, i == 0, 0); s.tick(); shoot(); }
            s.input(0, false, 0);
        }
        s.back();
        const size_t putBack = frames.size();
        for (int i = 0; i < 40; ++i) { s.tick(); shoot(); }
        size_t landing = 0;
        for (size_t i = putBack; i < es.size(); ++i) if (!es[i]) { landing = i; break; }
        const Change before = change(frames[landing - 2], frames[landing - 1]), land = change(frames[landing - 1], frames[landing]);
        // The same last step with the piece kept in hand, at the landing
        // frame's presences: what the motion itself changes. The rest is the
        // swap from hand to seat.
        paintAt(s, 0, true, 4096, 4096 / GameCaseItem::Settle::HaloFrames);
        const Change motion = change(frames[landing - 1], compose());
        const int extra = land.count - motion.count;
        // On the landing frame itself the clips must already be all but fully
        // back, and the halo only just starting.
        const double clipLand = std::isnan(clipW[landing - 1]) ? 0 : std::abs(clipW[landing] - clipW[landing - 1]);
        const double haloLand = std::isnan(haloW[landing]) || std::isnan(haloW[landing - 1]) ? 0 : std::abs(haloW[landing] - haloW[landing - 1]);
        double clipStep = 0, haloStep = 0;
        for (size_t k = 1; k < frames.size(); ++k) {
            if (!std::isnan(clipW[k]) && !std::isnan(clipW[k - 1])) clipStep = std::max(clipStep, std::abs(clipW[k] - clipW[k - 1]));
            if (!std::isnan(haloW[k]) && !std::isnan(haloW[k - 1])) haloStep = std::max(haloStep, std::abs(haloW[k] - haloW[k - 1]));
        }
        const bool ok = extra <= LAND_DOTS && clipStep <= 0.4 && haloStep <= 0.35 && clipLand <= 0.02 && haloLand <= 0.1;
        if (!ok) ++failures;
        char name[96]; snprintf(name, sizeof name, "%s, case %.2fx%s", item ? "card" : "manual", caseZoom / 4096.0, inspected ? ", after zoom+turn" : "");
        printf("  %-42s %8d %8d %8d %6d %6.2f %6.2f %6.2f %6.2f  %s\n", name, before.count, land.count, motion.count, extra, clipStep, haloStep, clipLand, haloLand, ok ? "ok" : "FAIL");
    }
    // The clips stand whole over the seated manual: none of their pixels is
    // the booklet's (a seat a unit higher pushed its pages through them).
    int clipsCut = 0;
    for (int caseZoom : {3072, 4096, 6144}) {
        Drive d; d.item = 0; d.caseZoom = caseZoom;
        Sim s = openedCase(d);
        const auto t = s.tray();
        static uint16_t cpx[Pixels]; static uint8_t cal[Pixels];
        memset(cal, 0, sizeof cal); scene.count = 0; scene.pose = t.pose; GameCaseItem::openTray(scene, trig, t.hinge);
        scene.manualClip(-39); scene.manualClip(28); scene.draw(cpx, cal);
        paintAt(s, 0, false, 4096, 0); const RGB seated = compose();
        // The tray exactly as drawInterior draws it, without the manual.
        memset(al, 0, sizeof al); scene.count = 0; scene.overflowed = false; scene.pose = t.pose; GameCaseItem::openTray(scene, trig, t.hinge);
        scene.caseShadow(px, al); scene.casePanel(false, outside, plastic, nullptr); scene.casePanel(true, outside, plastic, nullptr);
        scene.caseHinge(); scene.trayHardware();
        GameCaseItem::drawSeated(scene, trig, t, false, true, cover, backCover, label, false);
        scene.draw(px, al);
        const RGB bare = compose();
        for (int i = 0; i < Pixels; ++i) if (cal[i] && channelDiff(seated, bare, i) > 8) ++clipsCut;
    }
    printf("clips   pixels of the lid's clips covered by the seated manual: %d  %s\n", clipsCut, clipsCut > CLIP_DOTS ? "FAIL" : "ok");
    if (clipsCut > CLIP_DOTS) ++failures;
    // Room: every clip fits the patch at every case zoom.
    int roomWorst = 0; bool roomOk = true;
    for (int caseZoom = 3072; caseZoom <= 6144; caseZoom += 128) {
        Drive d; d.item = 0; d.caseZoom = caseZoom;
        Sim s = openedCase(d);
        const auto t = s.tray();
        for (int y : {-39, 28}) {
            scene.count = 0; scene.pose = t.pose; GameCaseItem::openTray(scene, trig, t.hinge); scene.manualClip(y);
            int x0 = Width, y0 = Height, x1 = -1, y1 = -1;
            for (int f = 0; f < scene.count; ++f) for (const auto &q : scene.faces[f].p) {
                x0 = std::min(x0, q.x >> 8); x1 = std::max(x1, (q.x >> 8) + 1); y0 = std::min(y0, q.y >> 8); y1 = std::max(y1, (q.y >> 8) + 1);
            }
            x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(Width - 1, x1); y1 = std::min(Height - 1, y1);
            const int area = x1 < x0 || y1 < y0 ? 0 : (x1 - x0 + 1) * (y1 - y0 + 1);
            roomWorst = std::max(roomWorst, area);
            if (area > GameCaseItem::ClipPatch::Capacity) roomOk = false;
        }
    }
    printf("room    largest clip on screen %d px, patch holds %d  %s\n", roomWorst, GameCaseItem::ClipPatch::Capacity, roomOk ? "ok" : "FAIL");
    if (!roomOk) ++failures;

    printf("\nworst teleport (swap) over all drives %.2f px; largest corner step %.2f px\n", worstSwap, worstCorner);
    printf("%s: %d failing (of %zu drives, sweep, seats, 12 swaps, 12 landings, room)\n", failures ? "FAIL" : "PASS", failures, drives.size());
    return failures ? 1 : 0;
}
