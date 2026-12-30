// The case rasteriser compiled for the ARM9 exactly as the ROM compiles it
// (devkitARM, -O2 -march=armv5te -mtune=arm946e-s), wrapped in one entry
// point that armsim.py executes instruction by instruction. The glue is
// gameCase.cpp's drawExterior/drawInterior - the case's ground shadow and the
// piece in hand's (caseGround, stageGround.h), the opening case turned and
// tilted through GameCaseInterior::Origin (the tilt eases in), the seated
// pieces and the piece in hand; the rasteriser and the ground are the tree's
// own. (Not modelled: the open tray's cache, the selection halo and the lid's
// clips over a manual in flight.)
#include <cstdlib>
#if defined(__arm__)
#include <cxxabi.h>
#endif
#include "nds_trig_host.h"
#include "gameCaseInteriorRaster.h"
#include "gameCaseItem.h"
#include "stageGround.h"
using namespace GameCaseRaster;

struct Job {
    int yaw, tilt, lift, scale;                   // exterior pose (sinLerp units, Q8 lift, Q12 scale)
    int interior, hinge, extraction, which, itemYaw, itemZoom;
    const uint16_t *front, *back, *spine, *manualBack, *manualFront, *label, *plastic;
    uint16_t *frame; uint8_t *alpha;
    int phase;                                    // out: 1 while the raster proper runs
};
static GameCaseInteriorRaster::Scene scene;
volatile int rasterPhase;                          // armsim watches writes here

// gameCase.cpp caseGround: the case's ground shadow on its floor line, which
// the player's zoom (caseZoomNow) brings toward the viewer.
static void caseGround(const Job &j, int zoom, int restScale, int restLift) {
    int corners[16][3]; scene.caseCorners(corners);
    scene.groundShadow(j.frame, j.alpha, corners, 16,
                       StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, zoom, GameCaseInteriorRaster::CaseCamera),
                       restScale, restLift);
}
static void exterior(const Job &j, const Pose &pose) {
    memset(j.alpha, 0, Pixels);   // as gameCase.cpp does
    if (pose.scale <= 0) return;
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = pose;
    scene.hingeSin = 0; scene.hingeCos = 4096; scene.shift = 0; scene.offsetZ = 0;
    // The entrance has settled (presence 4096), so the pose's scale is the
    // player's zoom: drawExterior's caseGround(scene, zoom, RestLift).
    rasterPhase = 1; caseGround(j, pose.scale, pose.scale, RestLift); rasterPhase = 0;
    scene.casePanel(false, j.back, nullptr, j.spine);
    scene.casePanel(true, j.front, nullptr, j.spine);
    rasterPhase = 2; scene.draw(j.frame, j.alpha); rasterPhase = 0;
}
// gameCase.cpp drawInterior: the tray and the piece in hand come from
// gameCaseItem.h, as the product calls them.
struct DriverTrig { int sin(int a) const { return sinLerp(a); } int cos(int a) const { return cosLerp(a); } };
static void interior(const Job &j, const Pose &base) {
    const DriverTrig trig;
    const int h = j.hinge, e = j.extraction;
    // caseOrigin, captured at the resting pose (yaw -2000, tilt -420, the rest
    // lift, 1x): the opening case turns and tilts through the product's own
    // Origin::yawAt/tiltAt, so its tilt eases in as the product's does.
    GameCaseInterior::Origin origin; origin.capture(-2000, -420, RestLift, 4096, false, 0);
    const auto tray = GameCaseItem::openCase(trig, base, h, origin.yawAt(h), origin.tiltAt(h), origin.lift);
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = tray.pose;
    GameCaseItem::openTray(scene, trig, h);
    memset(j.alpha, 0, Pixels);   // as gameCase.cpp does
    rasterPhase = 1; caseGround(j, origin.zoom, tray.pose.scale, tray.pose.lift); rasterPhase = 0;
    scene.casePanel(false, j.back, j.plastic, j.spine);
    scene.casePanel(true, j.front, j.plastic, j.spine);
    scene.caseHinge(); scene.trayHardware();
    // The seated pieces as gameCase.cpp seats them since lane/case-putback-fix
    // 38f0855ca: drawSeated() (the manual is the piece in hand at extraction 0).
    GameCaseItem::drawSeated(scene, trig, tray, !(j.which == 0 && e), !(j.which == 1 && e),
                             j.manualBack, j.manualFront, j.label, false);
    rasterPhase = 2; scene.draw(j.frame, j.alpha); rasterPhase = 0;
    if (e) {
        GameCaseItem::Held held; held.yaw = j.itemYaw; held.zoom = j.itemZoom;
        const auto at = GameCaseItem::place(trig, tray, j.which, e, held);
        scene.count = 0;
        // The piece in hand's own ground shadow, under the case's (drawInterior).
        rasterPhase = 1;
        int corners[8][3]; GameCaseItem::groundPoints(scene, at, j.which, corners);
        scene.groundShadow(j.frame, j.alpha, corners, 8,
                           StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, origin.zoom * held.zoom / 4096, GameCaseInteriorRaster::CaseCamera),
                           at.pose.scale * 4096 / std::max(1, held.zoom), RestLift, at.nudgeX, true);
        rasterPhase = 0;
        GameCaseItem::drawHeld(scene, at, j.which, j.manualBack, j.manualFront, j.label, false);
        rasterPhase = 2; scene.draw(j.frame, j.alpha); rasterPhase = 0;
    }
}
extern "C" __attribute__((used)) void makePlastic(uint16_t *p) { GameCaseInteriorRaster::casePlastic(p); }
extern "C" __attribute__((used)) void caseFrame(Job *j) {
    const Pose pose{sinLerp(j->yaw), cosLerp(j->yaw), sinLerp(j->tilt), cosLerp(j->tilt), j->scale, j->lift, 4096};
    if (j->interior) interior(*j, pose); else exterior(*j, pose);
}
#if defined(__arm__)
// The bare ARM image has no C library: the ROM links newlib's memset; these
// are plain C, so every instruction the simulator meets is ARM.
// no-tree-loop-distribute-patterns: GCC would otherwise turn these loops
// into calls to themselves. Only the stubs carry it; the raster is compiled
// exactly as the ROM compiles it.
#define STUB __attribute__((optimize("no-tree-loop-distribute-patterns"), noinline))
extern "C" STUB void *memset(void *d, int c, unsigned n) {
    unsigned char *p = (unsigned char *)d;
    while (n && (unsigned(uintptr_t(p)) & 3)) { *p++ = (unsigned char)c; --n; }
    unsigned w = (unsigned char)c; w |= w << 8; w |= w << 16;
    unsigned *q = (unsigned *)p;
    for (; n >= 16; n -= 16) { q[0] = w; q[1] = w; q[2] = w; q[3] = w; q += 4; }
    p = (unsigned char *)q;
    while (n--) *p++ = (unsigned char)c;
    return d;
}
extern "C" STUB void *memcpy(void *d, const void *s, unsigned n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    while (n--) *p++ = *q++;
    return d;
}
extern "C" STUB void *memmove(void *d, const void *s, unsigned n) {
    unsigned char *p = (unsigned char *)d; const unsigned char *q = (const unsigned char *)s;
    if (p < q) while (n--) *p++ = *q++;
    else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
extern "C" char *strchr(const char *s, int c) {
    for (;; ++s) { if (*s == (char)c) return (char *)s; if (!*s) return nullptr; }
}
// One thread, no exceptions: a guard is a flag.
namespace __cxxabiv1 { extern "C" int __cxa_guard_acquire(__guard *g) { return !*(char *)g; }
                       extern "C" void __cxa_guard_release(__guard *g) { *(char *)g = 1; } }
extern "C" void _start() { for (;;) {} }
#endif
