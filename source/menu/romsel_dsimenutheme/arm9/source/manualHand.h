#pragma once
#include "gameCaseItem.h"
#include "manualFlight.h"
#include "stageCompose.h"

// Where the booklet in the hand is on the screen at any point of its way to the page (manualFlight.h): the pose GameCaseItem::place()
// gives a piece that is wholly in the hand, its turn unwound the short way, its tilt with it, its size grown to the page's.
namespace ManualHand {
using ManualFlight::Quad;
struct At { ManualFlight::Quad cover, far; bool back; };       // the side that is seen, and the other; back: it is the back cover
template <class Trig>
inline ManualFlight::Quad side(const Trig &trig, int yaw, int tilt, int roll, const BookletBody::Look &as, int scale, bool back) {
    using namespace GameCaseInteriorRaster;
    Pose pose{trig.sin(yaw & 32767), trig.cos(yaw & 32767), trig.sin(tilt & 32767), trig.cos(tilt & 32767), scale, GameCaseRaster::RestLift};
#if !NAV_SHARED_CAMERA
    pose.camera = StageCamera::profile(StageCamera::Kind::Manual);
#endif
    ManualFlight::Quad q; BookletBody::Look look = as; look.sinRoll = trig.sin(roll & 32767); look.cosRoll = trig.cos(roll & 32767); const BookletBody::Frame f{pose, look};
    for (int i = 0; i < 4; ++i) {
        const Point p = f.put(BookletBody::corner(look, (i == 1 || i == 2) != back, i > 1, back));   // from the back its left is the spine's other side
        q.x[i] = p.x / 256.f + StageCompose::StageColumn; q.y[i] = p.y / 256.f + StageCompose::StageRow;
    }
    return q;
}
template <class Trig>
inline At at(const Trig &trig, int yaw, int zoom, float way, const ManualFlight::Quad &end, int pages = 0) {
    yaw = ((yaw + BookletBody::LieYaw + 16384) & 32767) - 16384; const BookletBody::Look sheet{pages, 0}, thing{pages, int(4096 * (1 - way))};   // it is a sheet once it is a page
    const int hand = 4096 * 120 / 100 * zoom / 4096;
    const ManualFlight::Quad flat = side(trig, 0, 0, 0, sheet, hand, false);
    const float grow = (end.y[2] - end.y[1]) / (flat.y[2] - flat.y[1]);
    const int scale = int(hand * (1 + (grow - 1) * way)), turn = int(yaw * (1 - way)), tilt = int(BookletBody::LieTilt * (1 - way)), roll = int(BookletBody::LieRoll * (1 - way));
    const ManualFlight::Quad last = side(trig, 0, 0, 0, sheet, int(hand * grow), false);
    At a; const ManualFlight::Quad front = side(trig, turn, tilt, roll, thing, scale, false), back = side(trig, turn, tilt, roll, thing, scale, true);
    a.back = (front.x[1] - front.x[0]) * (front.y[3] - front.y[0]) - (front.y[1] - front.y[0]) * (front.x[3] - front.x[0]) < 0;
    a.cover = a.back ? back : front; a.far = a.back ? front : back;
    // What the page's place differs by comes in the same measure as it comes nearer: where its middle is, and how wide it is, which
    // turns with it. Upper and lower side each on its own: the camera looks down on the hand a little.
    for (const bool low : {false, true}) {
        const int i0 = low ? 3 : 0, i1 = low ? 2 : 1;
        const float cx = (end.x[i0] + end.x[i1] - last.x[i0] - last.x[i1]) / 2 * way, wide = (end.x[i1] - end.x[i0] - last.x[i1] + last.x[i0]) / 2 * way * trig.cos(turn & 32767) / 4096;
        for (Quad *const q : {&a.cover, &a.far}) for (const int i : {i0, i1}) {
            const bool right = (i == i1) != (q == &a.cover ? a.back : !a.back);                  // of the page, not of what is seen
            q->x[i] += cx + (right ? wide : -wide); q->y[i] += (end.y[i] - last.y[i]) * way;
        }
    }
    return a;
}
}
