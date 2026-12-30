#pragma once
// The piece the player takes out of the open case - the manual or the Game
// Card - from the moment it leaves its seat until it is seated again, and how
// the tray around it settles. Pure state and arithmetic: no I/O, no
// allocation, no platform calls. gameCase.cpp and the host proofs in
// tools/host-tests drive exactly this code.
#include "gameCaseHandling.h"
#include "gameCaseInterior.h"
#include "gameCaseInteriorRaster.h"
#include "bookletBody.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace GameCaseItem {
using GameCaseRaster::Pose;
using GameCaseInteriorRaster::Scene;

// Every function below takes `trig`: anything with sin(int) and cos(int)
// returning Q12 values of the platform's 32768-per-turn angles. It is a
// template parameter, not a struct of function pointers, so the DS build calls
// sinLerp directly (and GCC's -mthumb build does not see two different
// `int (*)(int)` types on either side of an ARM-mode function).

// How the open tray is drawn this frame. The pieces sit in it.
struct Tray {
    Pose pose;     // scale, lift and presence, and the sines of the two angles
    int yaw = 0;   // the angle behind pose.sinYaw/cosYaw
    int tilt = 0;  // the angle behind pose.sinTilt/cosTilt
    int hinge = 0; // 0 closed .. 4096 open
};

// The opened case's pose at this hinge angle: `base` is the closed case's
// pose (its scale and presence carry over), yaw/tilt/lift are where the open
// tray is being turned to.
constexpr int LidRiseQ8 = 4 * 256;
template <class Trig>
inline Tray openCase(const Trig &trig, const Pose &base, int hinge, int yaw, int tilt, int lift) {
    Tray tray;
    tray.pose = base; tray.pose.scale = base.scale * (4096 - hinge * 5 / 16) / 4096;
    tray.pose.sinYaw = trig.sin(yaw); tray.pose.cosYaw = trig.cos(yaw);
    tray.pose.sinTilt = trig.sin(tilt); tray.pose.cosTilt = trig.cos(tilt);
    // The case lifts a little while the lid swings - most with the lid square
    // to the viewer, none closed or open - so its lowest corner keeps the
    // family's clear rows above its own shadow on every frame of the swing
    // (with the eased tilt, GameCaseInterior::Origin::tiltAt). LidRiseQ8 is the
    // peak, in object units Q8: about 3 px at the opening case's size.
    tray.pose.lift = lift + int(int64_t(trig.sin(hinge * 4)) * LidRiseQ8 / 4096);
    tray.yaw = yaw; tray.tilt = tilt; tray.hinge = hinge;
    return tray;
}

// The tray's own frame: the lid's hinge angle and the slide that parts the
// two halves. Everything seated in the tray is drawn in this frame.
template <class Trig>
inline void openTray(Scene &scene, const Trig &trig, int hinge) {
    scene.hingeSin = trig.sin(hinge * 15 / 4); scene.hingeCos = trig.cos(hinge * 15 / 4);
    scene.shift = hinge * 64 / 4096; scene.offsetY = scene.offsetZ = 0;
}
// Where the card rests in that frame: its cradle row and its seated front and
// back (it sits thinner in the cradle than in the hand).
constexpr int CardSeatY = 24, CardSeatFront = -5, CardSeatBack = -1;
inline void seatCard(Scene &scene, const uint16_t *label, bool fallback) {
    scene.offsetY = CardSeatY; scene.cartridge(label, fallback, CardSeatFront, CardSeatBack); scene.offsetY = 0;
}

// What the player has done to the piece in hand.
struct Held {
    int yaw = 0, zoom = 4096;
    // A fresh pick-up: the piece is still seated, so nothing on screen moves.
    // It comes out square-on at 1x, not at whatever the last inspection left.
    void pickUp() { *this = Held{}; }
};
// The piece in hand, one display frame in the player's hands. gameCaseTick
// calls this and nothing else to move it; which piece, and so which feel
// (GameCaseHandling::Objects), is read from `interior` here, not chosen by the
// caller.
inline void handFrame(GameCaseHandling::Hands &hands, Held &held, const GameCaseInterior::Motion &interior, bool automatic) {
    const auto moved = hands.apply(GameCaseHandling::piece(interior.selected), held.yaw, held.zoom);
    if (automatic && !moved.turned) held.yaw += 60; // the idle turntable, not handling
    // Fold the facing back into one turn only when the piece is fully in
    // hand. place() blends it with the seat by the extraction; folding it
    // mid-flight would flip the blended angle by a whole turn times that
    // share, i.e. jump.
    if (interior.extraction == 4096) held.yaw = ((held.yaw + 16384) & 32767) - 16384;
}

// Everything needed to draw the piece at one point of its way out or back.
struct Placement {
    Pose pose;
    int shift = 0, offsetY = 0, offsetZ = 0; // object units, in the scene frame
    int hingeSin = 0, hingeCos = 4096;       // the scene frame the piece is drawn in
    int z0 = -3, z1 = 3;                     // the card's front and back
    int nudgeX = 0;                          // Q8 screen pixels, after projection
    BookletBody::Look look{0, 0, 0, 4096};   // the manual: how much of a booklet it is by now, and its turn in the hand's own plane
};

// A point or offset in object units, Q12, before (object) or after (camera)
// a pose's turn and tilt - exactly the rotation surfacePoint() applies.
struct Q12 { int64_t x, y, z; };
inline Q12 toCamera(const Pose &p, Q12 v) {
    const int64_t rx = (v.x * p.cosYaw + v.z * p.sinYaw) >> 12;
    const int64_t rz = (-v.x * p.sinYaw + v.z * p.cosYaw) >> 12;
    return {rx, (v.y * p.cosTilt - rz * p.sinTilt) >> 12, (v.y * p.sinTilt + rz * p.cosTilt) >> 12};
}
inline Q12 toObject(const Pose &p, Q12 c) {
    const int64_t y = (c.y * p.cosTilt + c.z * p.sinTilt) >> 12;
    const int64_t rz = (-c.y * p.sinTilt + c.z * p.cosTilt) >> 12;
    return {(c.x * p.cosYaw - rz * p.sinYaw) >> 12, y, (c.x * p.sinYaw + rz * p.cosYaw) >> 12};
}
inline int wholeUnits(int64_t q12) { return int((q12 >= 0 ? q12 + 2048 : q12 - 2048) / 4096); }

// Where the piece's own centre sits when seated, in the tray frame (before
// the tray's turn and tilt). The card rests on the base: tray slide, hinge
// gap, its cradle row and the middle of its seated thickness. The manual
// rests on the lid, which the hinge turns about x=-64: its centre is where
// Scene::transform(lid) puts the lid point (0,0,0), with the same whole-unit
// rounding the lid itself is drawn with. That height keeps the booklet's
// cover clear of the lid's clips (it sits under their straps) and off the
// lid's floor.
template <class Trig>
inline Q12 seatCentre(const Trig &trig, const Tray &tray, int item) {
    const int hs = trig.sin(tray.hinge * 15 / 4), hc = trig.cos(tray.hinge * 15 / 4);
    const int gap = 4 * (4096 - hc) / 8192, slide = tray.hinge * 64 / 4096;
    if (item == 1) return {int64_t(slide + gap) * 4096, int64_t(CardSeatY) * 4096,
                           int64_t(CardSeatFront + CardSeatBack) * 2048};
    const int x = 0 + 64, z = 0;
    return {int64_t(-64 + (x * hc + z * hs) / 4096 + slide - gap) * 4096, 0,
            int64_t((-x * hs + z * hc) / 4096) * 4096};
}
// Which way the piece faces when seated. The lid holds the manual face-down
// in its own frame, i.e. turned half a revolution from the way the hand holds
// it.
inline int seatYaw(const Tray &tray, int item) {
    const int yaw = tray.yaw + (item == 0 ? tray.hinge * 15 / 4 - 16384 : 0);
    return ((yaw + 16384) & 32767) - 16384;
}

// item: 0 the manual, 1 the Game Card. extraction: 0 seated .. 4096 in hand.
//
// One continuous motion between two poses of the same rigid piece: seated,
// exactly as the tray draws it (the tray's scale - which carries the case's
// own zoom - its lift, turn, tilt and recess), and in hand (centred, facing
// the viewer, turned and zoomed by the player). Size, turn, tilt and hover
// are all blended by the extraction, so whatever the player did in hand
// unwinds while the piece travels and is gone exactly when it is seated.
// The centre travels straight across the screen in the case's frame, not in
// the piece's own turned frame, so a turned piece does not swing aside.
template <class Trig>
inline Placement place(const Trig &trig, const Tray &tray, int item, int extraction, const Held &held) {
    const bool isManual = item == 0;
    const int t = std::clamp(extraction, 0, 4096);
    Placement at;
    at.pose = tray.pose;
    const int grow = isManual ? 120 : 240;
    const int seatScale = tray.pose.scale;
    const int handScale = 4096 * grow / 100 * tray.pose.presence / 4096 * held.zoom / 4096;
    at.pose.scale = seatScale + int(int64_t(handScale - seatScale) * t / 4096);
    const int seat = seatYaw(tray, item);
    const int turn = seat + int(int64_t(held.yaw + (isManual ? BookletBody::LieYaw : 0) - seat) * t / 4096);
    at.pose.sinYaw = trig.sin(turn); at.pose.cosYaw = trig.cos(turn);
    const int tilt = tray.tilt + ((isManual ? BookletBody::LieTilt : -300) - tray.tilt) * t / 4096;
    at.pose.sinTilt = trig.sin(tilt); at.pose.cosTilt = trig.cos(tilt);
    // The hover grows with the size, and a card held near rose out of the stage: its top was cut off with room left below it. Nearer than
    // usual it hovers less, down to half. (The manual and the case are higher than the stage by then; they stay in its middle.)
    const int hover = isManual || held.zoom <= 4096 ? GameCaseRaster::RestLift : GameCaseRaster::RestLift * (8192 - held.zoom) / 4096;
    at.pose.lift = tray.pose.lift + (hover - tray.pose.lift) * t / 4096 + trig.sin(t * 4) / 2;
    if (isManual) { const int roll = BookletBody::LieRoll * t / 4096; at.look.body = t; at.look.sinRoll = trig.sin(roll); at.look.cosRoll = trig.cos(roll); }
    else { const int half = t < 2048 ? 2 : 3; at.z0 = -half; at.z1 = half; }
    // The centre, in camera space: from the seat to the middle of the view
    // along a straight screen line (scaled against the size actually drawn).
    const Q12 slot = toCamera(tray.pose, seatCentre(trig, tray, item));
    const int64_t num = int64_t(4096 - t) * seatScale, den = int64_t(4096) * std::max(1, at.pose.scale);
    const Q12 centre{slot.x * num / den, slot.y * num / den, slot.z * num / den};
    // In the piece's own frame: whole units through the scene, and the
    // fraction left over as a screen nudge (x) and hover (y), so it never steps.
    const Q12 local = toObject(at.pose, centre);
    at.shift = wholeUnits(local.x); at.offsetY = wholeUnits(local.y); at.offsetZ = wholeUnits(local.z);
    const Q12 placed = toCamera(at.pose, {int64_t(at.shift) * 4096, int64_t(at.offsetY) * 4096, int64_t(at.offsetZ) * 4096});
    const int64_t camera = int64_t(GameCaseRaster::CameraDistance) * 4096 + centre.z;
    at.nudgeX = int((centre.x - placed.x) * at.pose.scale * GameCaseRaster::ProjectionScale / std::max<int64_t>(1, camera));
    at.pose.lift -= int((centre.y - placed.y) / 16);
    return at;
}

// Put the scene into the piece's frame. Drawing and measuring both use this.
inline void holdFrame(Scene &scene, const Placement &at) {
    scene.pose = at.pose; scene.hingeSin = at.hingeSin; scene.hingeCos = at.hingeCos;
    scene.shift = at.shift; scene.offsetY = at.offsetY; scene.offsetZ = at.offsetZ;
}
// The points the piece in hand casts its ground shadow from (stageGround.h):
// its outline's box in the frame it is drawn in, through the same holdFrame()
// the drawing uses, so the shadow is the piece's own.
inline void groundPoints(Scene &scene, const Placement &at, int item, int (&out)[8][3]) {
    holdFrame(scene, at);
    for (int i = 0; i < 8; ++i) {
        const bool back = i & 4; const int sx = i & 1 ? 1 : -1, sy = i & 2 ? 1 : -1;
        const GameCaseInteriorRaster::Vertex v = item == 1 ? GameCaseInteriorRaster::Vertex{sx * 17, sy * 18, back ? at.z1 : at.z0}
                                                           : GameCaseInteriorRaster::Vertex{sx * 52, sy * 51, back ? 2 : -3};
        const auto w = scene.transform(v, false); out[i][0] = w.x; out[i][1] = w.y; out[i][2] = w.z;
    }
}
// How far the piece is above the open case (Q8 dots, for its shadow on it):
// nothing in its seat, and nearer the viewer with every step out and every
// step of the player's zoom.
constexpr int HandHeight = 11 * 256;
inline int heightOver(int extraction, int zoom) { return int(int64_t(HandHeight) * extraction / 4096) + std::clamp((zoom - 4096) / 4, -512, 768) * extraction / 4096; }
// How much further off the picture beyond the open case is: the case's own depth, taken on as the piece leaves its bed.
constexpr int CaseDeep = 4 * 256;
inline StageShadow::Law beyondCase(int extraction, int zoom, int presence) { return StageShadow::law(heightOver(extraction, zoom) + int(int64_t(CaseDeep) * extraction / 4096), presence, StageShadow::Behind); }
inline void drawHeld(Scene &scene, const Placement &at, int item,
                     const uint16_t *cover, const uint16_t *back, const uint16_t *label, bool fallback) {
    holdFrame(scene, at);
    const int first = scene.count;
    if (item == 0) BookletBody::draw(scene, cover, back, at.look);
    else scene.cartridge(label, fallback, at.z0, at.z1);
    if (at.nudgeX) for (int f = first; f < scene.count; ++f) for (auto &point : scene.faces[f].p) point.x += at.nudgeX;
}

// The pieces resting in the tray, added to the tray's scene. The manual is
// drawn exactly as the piece in hand is drawn at extraction 0 - the same
// mesh, the same placement - so landing and lifting change nothing at its
// seat. (The lid used to hold a separate, mirrored mesh of it whose pages
// bowed the other way: the cover shifted about a pixel on landing.) The card
// seated is already the card in hand at extraction 0, point for point. The
// scene is left in the tray's frame.
template <class Trig>
inline void drawSeated(Scene &scene, const Trig &trig, const Tray &tray, bool manual, bool card,
                       const uint16_t *cover, const uint16_t *back, const uint16_t *label, bool fallback) {
    if (manual) {
        drawHeld(scene, place(trig, tray, 0, 0, Held{}), 0, cover, back, nullptr, false);
        scene.pose = tray.pose; openTray(scene, trig, tray.hinge);
    }
    if (card) seatCard(scene, label, fallback);
}

// The selection halo's outline around the seat of `item`. `scene` must be in
// the tray's frame.
inline void haloOutline(const Scene &scene, const Pose &trayPose, int item, GameCaseRaster::Point (&points)[4]) {
    const bool lid = item == 0;
    const int w = lid ? 54 : 19, ht = lid ? 53 : 20, z = lid ? 5 : -6, cy = lid ? 0 : CardSeatY;
    const GameCaseInteriorRaster::Vertex corners[] = {{-w, cy - ht, z}, {w, cy - ht, z}, {w, cy + ht, z}, {-w, cy + ht, z}};
    for (int i = 0; i < 4; ++i)
        points[i] = GameCaseInteriorRaster::surfacePoint(scene.transform(corners[i], lid), trayPose, 0, 0);
}

// How the tray settles around a piece that lands or leaves. Both are
// presences, Q12: 4096 = drawn exactly as the tray draws it at rest.
struct Settle {
    // The lid's two clips over a manual in flight. They come back over it
    // across the last stretch of a put-back (extraction below ClipReach: the
    // last five frames or so) and leave across the first ClipFrames frames of
    // a pick-up - the spring leaves the seat far faster than it arrives, so
    // the way out is timed, not measured by extraction.
    int clips = 4096;
    // The selection halo. Fades in over HaloFrames once a piece has landed
    // (or the case has opened), and out over the same as one lifts.
    int halo = 0;
    static constexpr int ClipReach = 512, ClipFrames = 5, HaloFrames = 8;
    static int toward(int value, int target, int step) {
        return value < target ? std::min(target, value + step) : std::max(target, value - step);
    }
    // One display frame.
    void tick(const GameCaseInterior::Motion &interior) {
        const int e = interior.extraction;
        const int clipTarget = interior.selected == 0 ? std::clamp((ClipReach - e) * 4096 / ClipReach, 0, 4096) : 4096;
        clips = toward(clips, clipTarget, 4096 / ClipFrames);
        const bool haloOn = interior.hinge > 3800 && !e && interior.selectable(interior.selected);
        halo = toward(halo, haloOn ? 4096 : 0, 4096 / HaloFrames);
    }
    // What a presence shows: eased, so the first and last frame of a fade
    // change the picture least.
    static int shown(int presence) { return int(int64_t(presence) * presence / 4096 * (3 * 4096 - 2 * presence) / 4096); }
};

// The lid's two clips hold the seated manual down. A manual in flight is
// drawn over the whole tray, clips included, so on its own it would cover
// them the moment it lifts and uncover them the moment it lands. keep() runs
// before the manual in flight is drawn: it keeps the tray's own picture under
// each clip and finds the clip's pixels. restore() runs after: it blends those
// pixels back toward the tray's picture by the clips' presence (Settle).
// Nothing else on screen is touched.
struct ClipPatch {
    // Pixels per clip. One clip is under 30 x 20 on screen even with the case
    // zoomed to 1.5x (case_putback_test checks); a larger one is left alone.
    static constexpr int Capacity = 1024;
    struct Region {
        int x0 = 0, y0 = 0, w = 0, h = 0;
        uint16_t pixels[Capacity]; uint8_t alpha[Capacity], mask[Capacity];
    };
    Region regions[2];
    int count = 0;
    // `scene` is left in the tray's frame with no faces.
    template <class Trig>
    void keep(Scene &scene, const Trig &trig, const Tray &tray, uint16_t *pixels, uint8_t *alpha) {
        using GameCaseRaster::Width; using GameCaseRaster::Height;
        count = 0;
        for (int y : {-39, 28}) {
            scene.count = 0; scene.overflowed = false; scene.pose = tray.pose; openTray(scene, trig, tray.hinge);
            scene.manualClip(y);
            int x0 = Width, y0 = Height, x1 = -1, y1 = -1;
            for (int f = 0; f < scene.count; ++f) for (const auto &q : scene.faces[f].p) {
                x0 = std::min(x0, q.x >> 8); x1 = std::max(x1, (q.x >> 8) + 1);
                y0 = std::min(y0, q.y >> 8); y1 = std::max(y1, (q.y >> 8) + 1);
            }
            x0 = std::max(0, x0); y0 = std::max(0, y0); x1 = std::min(Width - 1, x1); y1 = std::min(Height - 1, y1);
            if (x1 < x0 || y1 < y0 || (x1 - x0 + 1) * (y1 - y0 + 1) > Capacity) continue;
            Region &r = regions[count++];
            r.x0 = x0; r.y0 = y0; r.w = x1 - x0 + 1; r.h = y1 - y0 + 1;
            for (int row = 0; row < r.h; ++row) {
                const int at = (y0 + row) * Width + x0;
                memcpy(r.pixels + row * r.w, pixels + at, r.w * sizeof(uint16_t));
                memcpy(r.alpha + row * r.w, alpha + at, r.w);
                memset(alpha + at, 0, r.w);
            }
            // The clip alone marks its own pixels; then the picture goes back.
            scene.draw(pixels, alpha);
            for (int row = 0; row < r.h; ++row) {
                const int at = (y0 + row) * Width + x0;
                for (int x = 0; x < r.w; ++x) r.mask[row * r.w + x] = alpha[at + x] != 0;
                memcpy(pixels + at, r.pixels + row * r.w, r.w * sizeof(uint16_t));
                memcpy(alpha + at, r.alpha + row * r.w, r.w);
            }
        }
        scene.count = 0;
    }
    void restore(uint16_t *pixels, uint8_t *alpha, int presence) const {
        using GameCaseRaster::Width;
        if (presence <= 0) return;
        for (int k = 0; k < count; ++k) {
            const Region &r = regions[k];
            for (int row = 0; row < r.h; ++row) for (int x = 0; x < r.w; ++x) {
                const int i = row * r.w + x;
                if (!r.mask[i]) continue;
                const int at = (r.y0 + row) * Width + r.x0 + x;
                const uint16_t a = alpha[at] ? pixels[at] : r.pixels[i], b = r.pixels[i];
                // Rounded, so that almost all the way is all the way: truncating
                // left the clips one colour step short until the landing frame.
                auto lerp = [&](int from, int to) { const int d = (to - from) * presence; return from + (d >= 0 ? d + 2048 : d - 2048) / 4096; };
                auto mix = [&](int shift) { return lerp(a >> shift & 31, b >> shift & 31) << shift; };
                pixels[at] = uint16_t(0x8000 | mix(0) | mix(5) | mix(10));
                alpha[at] = uint8_t(lerp(alpha[at], r.alpha[i]));
            }
        }
    }
};
}
