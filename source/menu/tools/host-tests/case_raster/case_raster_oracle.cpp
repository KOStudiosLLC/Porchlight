// Case rasteriser oracle: renders the REAL game-case rasteriser
// (romsel_dsimenutheme/arm9/source/gameCaseRaster.h and
// gameCaseInteriorRaster.h, included unmodified) at the poses the case really
// takes, and compares what it draws with exact perspective computed in double
// precision.
//
// Built by case_raster_oracle.py. Two copies of the rasteriser can be linked
// into one binary: RASTER_A (always, "after" = the tree under test) and
// optionally RASTER_B ("before", e.g. an earlier commit), each in its own
// namespace, so every pose is rendered by both and compared pixel for pixel.
//
// What it measures, per pose feed:
//   texel error   for every textured pixel left on screen, |u - u*| and
//                 |v - v*| in texels, where (u, v) is what the span actually
//                 used (GC_SAMPLE hook) and (u*, v*) is exact perspective at
//                 the pixel centre for the same triangle; also the same error
//                 as a screen displacement in pixels.
//   line bend     a grid texture (1-texel black lines every 16 texels) is
//                 drawn on every textured face; each line's rendered centre
//                 is measured from the image, column by column (or row by
//                 row), against the exact projected line. "bend" is the
//                 largest distance in pixels; "residual" is the largest
//                 distance from the best straight line through the
//                 measurements, which needs no oracle at all.
//   barcode       texel error restricted to the barcode on the back cover.
//   presence      how evenly each source texel is represented along a row
//                 (from the blend shares, GC_BLEND): a cut line is a texel
//                 that is (nearly) skipped.
//   identity      coverage (alpha) and every untextured pixel compared
//                 between the two rasterisers.
//   work          the GC_COST counters, for the cycle model.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "nds_trig_host.h"
#include "gameCaseCost.h"

#define GameCaseRaster GameCaseRasterA
#define GameCaseInteriorRaster GameCaseInteriorRasterA
#define GameCaseItem GameCaseItemA
#include RASTER_A
#include ITEM_A
#undef GameCaseRaster
#undef GameCaseInteriorRaster
#undef GameCaseItem
#ifdef RASTER_B
#define GameCaseRaster GameCaseRasterB
#define GameCaseInteriorRaster GameCaseInteriorRasterB
#define GameCaseItem GameCaseItemB
#include RASTER_B
#include ITEM_B
#undef GameCaseRaster
#undef GameCaseInteriorRaster
#undef GameCaseItem
#endif
#include "gameCaseAutoMotion.h"
#include "gameCaseInterior.h"

namespace {
constexpr int W = GameCaseRasterA::Width, H = GameCaseRasterA::Height, N = W * H;
constexpr int FacePixels = 128 * 128;
constexpr int CoverPixels = FacePixels * 2 + 16 * 128;
constexpr int RestLift = GameCaseRasterA::RestLift;
inline uint16_t rgb(int r, int g, int b) { return uint16_t(0x8000 | r | g << 5 | b << 10); }

// ------------------------------------------------------------------ art
struct Art {
    std::string id; unsigned flags = 0;
    std::vector<uint16_t> cover;                 // front, back, spine (ROM layout)
    std::vector<uint16_t> inside;                // manual back, manual front, label
    bool hasInside = false; unsigned insideFlags = 0;
};
bool readFile(const std::string &path, std::vector<uint8_t> &out) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    out.resize(size_t(n)); const bool ok = fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f); return ok;
}
bool loadArt(const std::string &coverPath, const std::string &insidePath, Art &a) {
    std::vector<uint8_t> d;
    if (!readFile(coverPath, d) || d.size() < 32 + CoverPixels * 2 || memcmp(d.data(), "TWCB", 4)) return false;
    a.flags = d[5]; a.id.assign((const char *)d.data() + 8, 4);
    a.cover.resize(CoverPixels); memcpy(a.cover.data(), d.data() + 32, CoverPixels * 2);
    a.inside.assign(3 * FacePixels, rgb(24, 24, 24));
    if (!insidePath.empty() && readFile(insidePath, d) && d.size() >= 32 + 3 * FacePixels * 2 && !memcmp(d.data(), "TWBI", 4)) {
        memcpy(a.inside.data(), d.data() + 32, 3 * FacePixels * 2); a.hasInside = true; a.insideFlags = d[5];
    }
    return true;
}
// Black lines 4 texels wide every 16 texels on white, away from the moulded
// ring. Texel centres sit at integer u, so texels 6..9 are a line centred on
// u = 7.5. Four texels, not one: a pixel's two taps must see the whole line
// at every density the measurement accepts (up to 2.5 texels per pixel), or a
// thin line lands in one pixel and its measured centre snaps to that pixel.
constexpr int GridStep = 16, LineTexels = 4;
constexpr double GridFirst = 7.5;
std::vector<uint16_t> gridTexture(int w, int h) {
    std::vector<uint16_t> t(size_t(w) * h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const bool line = (x % GridStep >= 6 && x % GridStep < 6 + LineTexels) || (y % GridStep >= 6 && y % GridStep < 6 + LineTexels);
        t[size_t(y) * w + x] = line ? rgb(0, 0, 0) : rgb(31, 31, 31);
    }
    return t;
}

// ------------------------------------------------------------------ scenes
// Glue reproduced from gameCase.cpp (drawExterior / drawInterior without the
// selection halo, launch or caches). The rasteriser itself is never copied.
struct Textures {
    const uint16_t *front, *back, *spine;     // spine may be null (flags & 4)
    const uint16_t *manualBack, *manualFront, *label, *plastic;
    bool manual = false, originalLabel = false;
};
struct InteriorState {
    int hinge = 0, extraction = 0, which = 1, itemYaw = 0, itemZoom = 4096, scale = 4096;
    GameCaseInterior::Origin origin;
};
template <class T>
void drawExterior(typename T::Scene &scene, const typename T::Pose &pose, const Textures &t, uint16_t *frame, uint8_t *alpha) {
    memset(alpha, 0, N);
    if (pose.scale <= 0) return;
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = pose;
    scene.hingeSin = 0; scene.hingeCos = 4096; scene.shift = 0;
    scene.caseShadow(frame, alpha);
    scene.casePanel(false, t.back, nullptr, t.spine);
    scene.casePanel(true, t.front, nullptr, t.spine);
    scene.draw(frame, alpha);
}
// gameCase.cpp drawInterior after lane/case-putback-fix (38f0855ca): the tray,
// the seated pieces and the piece in hand come from gameCaseItem.h
// (openCase/openTray/drawSeated/place/drawHeld), exactly as the product calls
// them - never a copy of the placement. The halo and the lid clips' patch,
// drawn over the finished picture, are not part of what is rasterised here.
struct HostTrig { int sin(int a) const { return sinLerp(a); } int cos(int a) const { return cosLerp(a); } };
template <class T>
void drawInterior(typename T::Scene &scene, const typename T::Pose &base, const InteriorState &st, const Textures &t,
                  uint16_t *frame, uint8_t *alpha) {
    const HostTrig trig;
    const int h = st.hinge, e = st.extraction;
    const int alignYaw = st.origin.yawAt(h), caseTilt = st.origin.tiltAt(h);
    const auto tray = T::openCase(trig, base, h, alignYaw, caseTilt, st.origin.captured ? st.origin.lift : base.lift);
    const uint16_t *manual = t.manual ? t.manualBack : nullptr;
    scene.count = 0; scene.overflowed = false; scene.offsetY = 0; scene.pose = tray.pose;
    T::openTray(scene, trig, h);
    const int which = st.which;
    memset(alpha, 0, N);
    scene.caseShadow(frame, alpha);
    scene.casePanel(false, t.back, t.plastic, t.spine);
    scene.casePanel(true, t.front, t.plastic, t.spine);
    scene.caseHinge(); scene.trayHardware();
    T::drawSeated(scene, trig, tray, manual && !(which == 0 && e), !(which == 1 && e), manual, t.manualFront, t.label,
                  !t.originalLabel);
    scene.draw(frame, alpha);
    if (e) {
        typename T::Held held; held.yaw = st.itemYaw; held.zoom = st.itemZoom;
        const auto at = T::place(trig, tray, which, e, held);
        scene.count = 0;
        T::drawHeld(scene, at, which, manual, manual ? t.manualFront : nullptr, t.label, !t.originalLabel);
        scene.draw(frame, alpha);
    }
}

// ------------------------------------------------------------------ poses
struct Frame {
    std::string feed;        // which pose feed
    int index = 0;           // frame number inside the feed
    int yaw = 0, tilt = 0, lift = RestLift, scale = 4096;   // exterior pose
    bool interior = false; InteriorState st;
    std::string sheet;       // non-empty: dump images under this name
};
// gameCase.cpp's automatic presentation loop, one tick per frame.
struct AutoFeed {
    int scale = 0, velocity = 0, yaw = -2000, zoom = 4096; unsigned motionAge = 0, flags;
    explicit AutoFeed(unsigned f) : flags(f) {}
    void tick() {
        velocity += (4096 - scale) * 5 / 32 - velocity * 5 / 8;
        scale = std::clamp(scale + velocity, 0, 4352);
        if (std::abs(4096 - scale) < 16 && std::abs(velocity) < 8) { scale = 4096; velocity = 0; }
        zoom += std::abs(4096 - zoom) < 8 ? 4096 - zoom : (4096 - zoom) / 8;
        ++motionAge;
        int targetYaw = -2000;
        if (flags & 2) {
            const int phase = int(motionAge % GameCaseAutoMotion::Period);
            targetYaw = GameCaseAutoMotion::targetYaw(phase, sinLerp(GameCaseAutoMotion::waveAngle(phase)));
        } else targetYaw += sinLerp(int(motionAge) * 48) / 12;
        const int delta = ((targetYaw - yaw + 16384) & 32767) - 16384;
        yaw += delta / 4; yaw &= 32767;
    }
    int tilt() const { return -420 + sinLerp(int(motionAge) * 36) / 56; }
    int lift() const { return RestLift + sinLerp(int(motionAge) * 36) / 8; }
};
int angleUnits(double degrees) { return int(std::lround(degrees * 32768.0 / 360.0)); }

// ------------------------------------------------------------------ oracle
// Exact perspective for one triangle: u*q, v*q and q (q = 1/w, the depth the
// rasteriser already carries per vertex) are affine in screen space; u = (u*q)/q.
struct Projective {
    double ua, ub, uc, va, vb, vc, qa, qb, qc; bool ok = false;
    void fit(const GameCaseCost::Tri &t) {
        double X[3], Y[3], U[3], V[3], Q[3];
        for (int i = 0; i < 3; ++i) {
            X[i] = t.x[i] / 256.0; Y[i] = t.y[i] / 256.0; Q[i] = t.depth[i];
            U[i] = t.u[i] / 65536.0 * Q[i]; V[i] = t.v[i] / 65536.0 * Q[i];
        }
        fit(X, Y, U, V, Q);
    }
    void fit(const double *X, const double *Y, const double *U, const double *V, const double *Q) {
        const double det = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
        ok = std::fabs(det) > 1e-9 && Q[0] > 0 && Q[1] > 0 && Q[2] > 0;
        if (!ok) return;
        auto plane = [&](const double *F, double &a, double &b, double &c) {
            a = ((F[1] - F[0]) * (Y[2] - Y[0]) - (F[2] - F[0]) * (Y[1] - Y[0])) / det;
            b = ((X[1] - X[0]) * (F[2] - F[0]) - (X[2] - X[0]) * (F[1] - F[0])) / det;
            c = F[0] - a * X[0] - b * Y[0];
        };
        plane(U, ua, ub, uc); plane(V, va, vb, vc); plane(Q, qa, qb, qc);
    }
    double q(double X, double Y) const { return qa * X + qb * Y + qc; }
    double u(double X, double Y) const { return (ua * X + ub * Y + uc) / q(X, Y); }
    double v(double X, double Y) const { return (va * X + vb * Y + vc) / q(X, Y); }
    // Jacobian of (u, v) with respect to screen (X, Y)
    void jac(double X, double Y, double &uX, double &uY, double &vX, double &vY) const {
        const double Q = q(X, Y), U = u(X, Y), V = v(X, Y);
        uX = (ua - U * qa) / Q; uY = (ub - U * qb) / Q; vX = (va - V * qa) / Q; vY = (vb - V * qb) / Q;
    }
};

// ------------------------------------------------------------------ statistics
struct Hist {   // |error| histogram, 1/2048 texel (or pixel) bins
    static constexpr int Bins = 1 << 15; std::vector<long long> h = std::vector<long long>(Bins, 0);
    long long n = 0; double max = 0, sum = 0;
    void add(double e) { e = std::fabs(e); ++n; sum += e; max = std::max(max, e); h[std::min(Bins - 1, int(e * 2048))]++; }
    double pct(double p) const {
        if (!n) return 0; long long want = (long long)std::ceil(p * n), acc = 0;
        for (int i = 0; i < Bins; ++i) { acc += h[i]; if (acc >= want) return (i + 1) / 2048.0; }
        return max;
    }
    double mean() const { return n ? sum / n : 0; }
};
struct Worst { double value = -1; std::string where; };
struct FeedStats {
    Hist du, dv, dpx, barU, barV, barPx, bend, residual, presence;
    Hist presU, presV, presPx;   // presentation: the face at <= 1.6 texels per pixel
    Hist sliverPx;               // displacement on slivers, > 8 texels per pixel (reported, not gated)
    Hist presBend;               // line bend where the line is drawn at <= 1.6 texels per pixel
    Hist bendVsExact;            // line position minus the same line measured on the exact picture
    Hist presBendVsExact;        // ... where the line is drawn at <= 1.6 texels per pixel
    Hist colour;                 // |render - exact picture| in 5-bit levels, blended pixels
    Hist presColour;             // ... where the face is drawn at <= 1.6 texels per pixel
    double oracleCheck = 0;      // oracle from rounded vertices vs pure 3D double projection, in px
    Worst worstUV, worstBend, worstColour, worstPx;
    long long frames = 0, texturedPixels = 0, outsidePixels = 0;
    long long alphaDiffPixels = 0, solidDiffPixels = 0, framesAlphaDiff = 0, framesSolidDiff = 0;
    long long faintCuts = 0, cuts = 0, presenceTexels = 0;
    long long faintLow = 0, texelsLow = 0;   // rows drawn at <= 1.3 texels per pixel
    long long localFaint = 0, localCuts = 0, localTexels = 0;   // same, with each pixel's exact footprint
    double counters[GameCaseCost::CounterCount] = {};
};

// The barcode's white box on the back cover of the staged covers (texel box,
// inclusive; the same place on all three: bars at u 82..117, v 99..119).
constexpr int BarU0 = 80, BarU1 = 121, BarV0 = 97, BarV1 = 121;

struct Render {
    std::vector<uint16_t> frame = std::vector<uint16_t>(N, 0);
    std::vector<uint8_t> alpha = std::vector<uint8_t>(N, 0);
    GameCaseCost::State hooks;       // snapshot of the hook state after the frame
};

struct TraitsA {
    using Pose = GameCaseRasterA::Pose; using Scene = GameCaseInteriorRasterA::Scene; using Held = GameCaseItemA::Held;
    template <class Tr> static auto openCase(const Tr &t, const Pose &b, int h, int y, int ti, int l) { return GameCaseItemA::openCase(t, b, h, y, ti, l); }
    template <class Tr> static void openTray(Scene &s, const Tr &t, int h) { GameCaseItemA::openTray(s, t, h); }
    template <class Tr, class Tray> static void drawSeated(Scene &s, const Tr &t, const Tray &tr, bool m, bool c, const uint16_t *cv,
                                                           const uint16_t *bk, const uint16_t *l, bool f) {
        GameCaseItemA::drawSeated(s, t, tr, m, c, cv, bk, l, f);
    }
    template <class Tr, class Tray> static auto place(const Tr &t, const Tray &tr, int i, int e, const Held &h) { return GameCaseItemA::place(t, tr, i, e, h); }
    template <class P> static void drawHeld(Scene &s, const P &at, int i, const uint16_t *c, const uint16_t *b, const uint16_t *l, bool f) { GameCaseItemA::drawHeld(s, at, i, c, b, l, f); }
};
#ifdef RASTER_B
struct TraitsB {
    using Pose = GameCaseRasterB::Pose; using Scene = GameCaseInteriorRasterB::Scene; using Held = GameCaseItemB::Held;
    template <class Tr> static auto openCase(const Tr &t, const Pose &b, int h, int y, int ti, int l) { return GameCaseItemB::openCase(t, b, h, y, ti, l); }
    template <class Tr> static void openTray(Scene &s, const Tr &t, int h) { GameCaseItemB::openTray(s, t, h); }
    template <class Tr, class Tray> static void drawSeated(Scene &s, const Tr &t, const Tray &tr, bool m, bool c, const uint16_t *cv,
                                                           const uint16_t *bk, const uint16_t *l, bool f) {
        GameCaseItemB::drawSeated(s, t, tr, m, c, cv, bk, l, f);
    }
    template <class Tr, class Tray> static auto place(const Tr &t, const Tray &tr, int i, int e, const Held &h) { return GameCaseItemB::place(t, tr, i, e, h); }
    template <class P> static void drawHeld(Scene &s, const P &at, int i, const uint16_t *c, const uint16_t *b, const uint16_t *l, bool f) { GameCaseItemB::drawHeld(s, at, i, c, b, l, f); }
};
#endif
template <class T>
struct Rasteriser {
    typename T::Scene scene;
    void draw(const Frame &f, const Textures &t, Render &out) {
        std::fill(out.frame.begin(), out.frame.end(), 0);
        GameCaseCost::beginFrame(out.frame.data(), N);
        typename T::Pose pose{sinLerp(f.yaw), cosLerp(f.yaw), sinLerp(f.tilt), cosLerp(f.tilt), f.scale, f.lift, 4096};
        if (f.interior) drawInterior<T>(scene, pose, f.st, t, out.frame.data(), out.alpha.data());
        else drawExterior<T>(scene, pose, t, out.frame.data(), out.alpha.data());
        out.hooks = GameCaseCost::state();
    }
};

// The picture exact perspective would draw through the SAME filter: every
// blended pixel re-shaded from the exact (u*, v*) at its centre, with the
// triangle's own 2x2 area blend (per-triangle weights and lane arithmetic as
// in triangle()/blendRun(), which this comparison never changes). Comparing
// a render with this isolates the texture mapping from the filter.
void blendWeights(const GameCaseCost::Tri &t, unsigned char w[64]) {
    const int64_t bx = int64_t(t.x[1]) - t.x[0], by = int64_t(t.y[1]) - t.y[0];
    const int64_t cx = int64_t(t.x[2]) - t.x[0], cy = int64_t(t.y[2]) - t.y[0];
    const int64_t area = bx * cy - by * cx;
    if (!area) { memset(w, 0, 64); return; }
    const int64_t bu = int64_t(t.u[1]) - t.u[0], cu = int64_t(t.u[2]) - t.u[0];
    const int64_t bv = int64_t(t.v[1]) - t.v[0], cv = int64_t(t.v[2]) - t.v[0];
    const int64_t ux = (bu * cy - cu * by) * 256 / area, uy = (bx * cu - cx * bu) * 256 / area;
    const int64_t vx = (bv * cy - cv * by) * 256 / area, vy = (bx * cv - cx * bv) * 256 / area;
    const int64_t footU = (ux < 0 ? -ux : ux) + (uy < 0 ? -uy : uy), footV = (vx < 0 ? -vx : vx) + (vy < 0 ? -vy : vy);
    const int64_t scaleU = footU ? std::min<int64_t>(int64_t(1) << 20, (int64_t(32) << 20) / footU) : (int64_t(1) << 20);
    const int64_t scaleV = footV ? std::min<int64_t>(int64_t(1) << 20, (int64_t(32) << 20) / footV) : (int64_t(1) << 20);
    for (int i = 0; i < 32; ++i) {
        const int64_t centre = int64_t(i) * 2048 + 1024 - 32768;
        w[i] = (unsigned char)std::clamp<int64_t>(16 + (centre * scaleU >> 20), 0, 32);
        w[32 + i] = (unsigned char)std::clamp<int64_t>(16 + (centre * scaleV >> 20), 0, 32);
    }
}
uint16_t blendAt(const GameCaseCost::Tri &t, const unsigned char *w, int u, int v) {
    constexpr uint32_t lanes = 0x03E07C1F;
    const uint16_t *texel = t.texture + (v >> 16) * t.tw + (u >> 16);
    const int shareU = w[unsigned(u) << 16 >> 27], shareV = w[32 + (unsigned(v) << 16 >> 27)];
    const int lowRight = shareU * shareV >> 5, lowLeft = shareV - lowRight;
    const int topRight = shareU - lowRight, topLeft = 32 - shareU - lowLeft;
    auto lane = [&](uint16_t c) { return (c | uint32_t(c) << 16) & lanes; };
    const uint32_t blended = ((lane(texel[0]) * unsigned(topLeft) + lane(texel[1]) * unsigned(topRight)
                             + lane(texel[t.tw]) * unsigned(lowLeft) + lane(texel[t.tw + 1]) * unsigned(lowRight)) >> 5) & lanes;
    const unsigned factor = unsigned(t.shade) * (32 - t.shine) >> 5;
    const uint32_t lit = ((blended * factor + lanes * unsigned(t.shine)) >> 5) & lanes;
    return uint16_t(0x8000u | lit | (lit >> 16));
}
// Fills `ideal` (a copy of r's frame) and marks which pixels it re-shaded.
void idealRender(const Render &r, std::vector<uint16_t> &ideal, std::vector<uint8_t> &exact) {
    const auto &hk = r.hooks;
    ideal = r.frame; exact.assign(N, 0);
    std::vector<Projective> proj(hk.tris.size());
    std::vector<std::array<unsigned char, 64>> weights(hk.tris.size());
    for (size_t i = 0; i < hk.tris.size(); ++i) { proj[i].fit(hk.tris[i]); if (hk.tris[i].texture) blendWeights(hk.tris[i], weights[i].data()); }
    for (int i = 0; i < N; ++i) {
        const int ti = hk.sampleTri[size_t(i)];
        if (ti < 0 || hk.shareU[size_t(i)] < 0 || !proj[size_t(ti)].ok) continue;
        const auto &t = hk.tris[size_t(ti)];
        if (t.shade < 0) continue;
        const double X = i % W + 0.5, Y = i / W + 0.5;
        const double us = proj[size_t(ti)].u(X, Y), vs = proj[size_t(ti)].v(X, Y);
        if (!(us >= 1 && us < t.tw - 1 && vs >= 1 && vs < t.th - 1)) continue;   // exact ring: not comparable
        ideal[size_t(i)] = blendAt(t, weights[size_t(ti)].data(), int(std::floor(us * 65536)), int(std::floor(vs * 65536)));
        exact[size_t(i)] = 1;
    }
}
// Colour distance to the exact picture, in 5-bit levels, over pixels both
// rasterisers blended.
void measureColour(const Render &r, const std::vector<uint16_t> &ideal, const std::vector<uint8_t> &exact, Hist &h,
                   Hist &pres, Worst *worst = nullptr, const Frame *f = nullptr, const Render *shape = nullptr) {
    const auto &sh = shape ? shape->hooks : r.hooks;
    std::vector<Projective> proj(sh.tris.size());
    for (size_t i = 0; i < sh.tris.size(); ++i) proj[i].fit(sh.tris[i]);
    for (int i = 0; i < N; ++i) {
        if (!exact[size_t(i)] || r.hooks.sampleTri[size_t(i)] < 0 || r.hooks.shareU[size_t(i)] < 0) continue;
        const uint16_t a = r.frame[size_t(i)], b = ideal[size_t(i)];
        int d = 0; for (int k = 0; k < 3; ++k) d = std::max(d, std::abs(int((a >> (5 * k)) & 31) - int((b >> (5 * k)) & 31)));
        h.add(d);
        const int si = sh.sampleTri[size_t(i)];
        if (si >= 0 && proj[size_t(si)].ok) {
            double uX, uY, vX, vY; proj[size_t(si)].jac(i % W + 0.5, i / W + 0.5, uX, uY, vX, vY);
            if (std::max(std::fabs(uX) + std::fabs(uY), std::fabs(vX) + std::fabs(vY)) <= 1.6) pres.add(d);
        }
        if (worst && d > worst->value) {
            const auto &hk = r.hooks; const int ti = hk.sampleTri[size_t(i)];
            Projective p; p.fit(hk.tris[size_t(ti)]);
            const double X = i % W + 0.5, Y = i / W + 0.5;
            char w[240]; snprintf(w, sizeof w, "%s#%d px(%d,%d) d=%d u=%.4f u*=%.4f v=%.4f v*=%.4f shares %d,%d tw=%d", f->feed.c_str(), f->index,
                                   i % W, i / W, d, hk.sampleU[size_t(i)] / 65536.0, p.u(X, Y), hk.sampleV[size_t(i)] / 65536.0, p.v(X, Y),
                                   hk.shareU[size_t(i)], hk.shareV[size_t(i)], hk.tris[size_t(ti)].tw);
            *worst = {double(d), w};
        }
    }
}
// Texel error of every sample left on screen.
void measureSamples(const Render &r, const Frame &f, const Textures &t, FeedStats &s) {
    const auto &hk = r.hooks;
    std::vector<Projective> proj(hk.tris.size());
    for (size_t i = 0; i < hk.tris.size(); ++i) proj[i].fit(hk.tris[i]);
    for (int i = 0; i < N; ++i) {
        const int ti = hk.sampleTri[size_t(i)];
        if (ti < 0 || !r.alpha[size_t(i)]) continue;
        const auto &tri = hk.tris[size_t(ti)]; const Projective &p = proj[size_t(ti)];
        if (!p.ok) continue;
        const int x = i % W, y = i / W;
        const double X = x + 0.5, Y = y + 0.5;
        const double u = hk.sampleU[size_t(i)] / 65536.0, v = hk.sampleV[size_t(i)] / 65536.0;
        const double eu = u - p.u(X, Y), ev = v - p.v(X, Y);
        // A pixel drawn in the moulded-edge colour where exact perspective
        // also puts the ring is right whatever coordinate got it there (on a
        // sliver the rasteriser's own edge rounding covers pixels whose
        // centres lie outside the triangle, where the plane runs far off
        // the texture); only the ring's boundary is a mapping question.
        const bool ring = hk.shareU[size_t(i)] < 0;
        const double us = p.u(X, Y), vs = p.v(X, Y);
        if (ring && !(us >= 1 && us < tri.tw - 1 && vs >= 1 && vs < tri.th - 1)) continue;
        // Coverage is not what this measures (and is bit-identical between
        // the two rasterisers): on a sliver - more than 8 texels to the pixel
        // - a pixel whose centre the edge walk's own rounding placed outside
        // its triangle, where the plane runs dozens of texels off the art, is
        // counted, not measured. Every other pixel is measured, including
        // those just outside ordinary faces.
        double sX, sY, sU, sV; p.jac(X, Y, sX, sY, sU, sV);
        if (std::max(std::fabs(sX) + std::fabs(sY), std::fabs(sU) + std::fabs(sV)) > 8) {
            double outside = 0;
            for (int k = 0; k < 3; ++k) {
                const double ax = tri.x[k] / 256.0, ay = tri.y[k] / 256.0;
                const double bx = tri.x[(k + 1) % 3] / 256.0, by = tri.y[(k + 1) % 3] / 256.0;
                const double len = std::hypot(bx - ax, by - ay);
                if (len < 1e-9) continue;
                // the triangles the case draws are counter-clockwise on screen
                const double dist = ((bx - ax) * (Y - ay) - (by - ay) * (X - ax)) / len;
                outside = std::max(outside, -dist);
            }
            if (outside > 1.0 / 256) { ++s.outsidePixels; continue; }
        }
        double uX, uY, vX, vY; p.jac(X, Y, uX, uY, vX, vY);
        const double det = uX * vY - uY * vX;
        s.du.add(eu); s.dv.add(ev); ++s.texturedPixels;
        const bool presentation = std::max(std::fabs(uX) + std::fabs(uY), std::fabs(vX) + std::fabs(vY)) <= 1.6;
        if (presentation) { s.presU.add(eu); s.presV.add(ev); }
        const bool sliver = std::max(std::fabs(uX) + std::fabs(uY), std::fabs(vX) + std::fabs(vY)) > 8;
        if (std::fabs(det) > 1e-9) {
            const double dX = (vY * eu - uY * ev) / det, dY = (-vX * eu + uX * ev) / det, d = std::hypot(dX, dY);
            if (sliver) { s.sliverPx.add(d); }
            else s.dpx.add(d);
            if (presentation) s.presPx.add(d);
            if (!sliver && d > s.worstPx.value) {
                char w[240]; snprintf(w, sizeof w, "%s#%d px(%d,%d) moved %.3f px: u=%.3f u*=%.3f v=%.3f v*=%.3f tw=%d, %.1f texels/px",
                                       f.feed.c_str(), f.index, x, y, d, u, p.u(X, Y), v, p.v(X, Y), tri.tw,
                                       std::max(std::fabs(uX) + std::fabs(uY), std::fabs(vX) + std::fabs(vY)));
                s.worstPx = {d, w};
            }
        }
        const double e = std::max(std::fabs(eu), std::fabs(ev));
        if (e > s.worstUV.value) {
            char w[200]; snprintf(w, sizeof w, "%s#%d px(%d,%d) u=%.3f u*=%.3f v=%.3f v*=%.3f tw=%d", f.feed.c_str(), f.index, x, y,
                                   u, p.u(X, Y), v, p.v(X, Y), tri.tw);
            s.worstUV = {e, w};
        }
        if (tri.texture == t.back && tri.tw == 128 && us >= BarU0 && us <= BarU1 && vs >= BarV0 && vs <= BarV1) {
            // the barcode as the owner reads it: the back cover turned towards him
            if (presentation) { s.barU.add(eu); s.barV.add(ev); }
            if (std::fabs(det) > 1e-9) s.barPx.add(std::hypot((vY * eu - uY * ev) / det, (-vX * eu + uX * ev) / det));
        }
    }
}

// Presence: along each screen row of each textured triangle, the total blend
// weight each source texel column receives, compared with its neighbours.
// The share the area blend would give with THIS pixel's exact footprint
// (|du/dx| + |du/dy| from the exact mapping) instead of its triangle's.
int localShare(const Projective &p, int x, int y, int u) {
    double uX, uY, vX, vY; p.jac(x + 0.5, y + 0.5, uX, uY, vX, vY);
    const double foot = std::fabs(uX) + std::fabs(uY);
    const double f = ((unsigned(u) << 16 >> 27) + 0.5) / 32.0;       // the table's own 5-bit bins
    return int(std::clamp(std::floor(16 + (f - 0.5) * 32 / std::max(foot, 1.0 / 32)), 0.0, 32.0));
}
void measurePresence(const Render &r, FeedStats &s, bool local = false) {
    const auto &hk = r.hooks;
    std::vector<Projective> proj(local ? hk.tris.size() : 0);
    for (size_t i = 0; i < proj.size(); ++i) proj[i].fit(hk.tris[i]);
    std::vector<double> weight(256);
    for (int y = 0; y < H; ++y) {
        // group consecutive pixels of the same triangle
        int x = 0;
        while (x < W) {
            const int i = y * W + x, ti = hk.sampleTri[size_t(i)];
            if (ti < 0 || hk.shareU[size_t(i)] < 0) { ++x; continue; }
            int x1 = x;
            std::fill(weight.begin(), weight.end(), 0.0);
            int lo = 1 << 30, hi = -1;
            while (x1 < W && hk.sampleTri[size_t(y * W + x1)] == ti && hk.shareU[size_t(y * W + x1)] >= 0) {
                const int j = y * W + x1, tu = hk.sampleU[size_t(j)] >> 16;
                const double sh = (local && proj[size_t(ti)].ok ? localShare(proj[size_t(ti)], x1, y, hk.sampleU[size_t(j)])
                                                                : hk.shareU[size_t(j)]) / 32.0;
                if (tu >= 0 && tu + 1 < 256) { weight[size_t(tu)] += 1 - sh; weight[size_t(tu + 1)] += sh; lo = std::min(lo, tu); hi = std::max(hi, tu + 1); }
                ++x1;
            }
            // Only where a 2-tap filter can represent every texel: the cut
            // lines the area blend removed were a <=1.5 texel/pixel defect.
            // Further minified, any two taps skip texels by construction.
            const int n = x1 - x;
            const double step = n > 1 ? std::fabs(hk.sampleU[size_t(y * W + x1 - 1)] - hk.sampleU[size_t(y * W + x)]) / 65536.0 / (n - 1) : 99;
            if (n < 12 || step > 1.5) { x = x1; continue; }
            // interior texels only, a 7-texel neighbourhood for the local level
            for (int u = lo + 3; u <= hi - 3; ++u) {
                double level = 0; for (int k = -3; k <= 3; ++k) level += weight[size_t(u + k)];
                level /= 7; if (level <= 0) continue;
                const double ratio = weight[size_t(u)] / level;
                s.presence.add(1 - ratio); ++s.presenceTexels;
                if (ratio < 0.5) ++s.cuts; else if (ratio < 0.8) ++s.faintCuts;
                if (step <= 1.3) { ++s.texelsLow; if (ratio < 0.8) ++s.faintLow; }
            }
            x = x1;
        }
    }
}

// Line bend on a grid-textured render.
void measureLines(const Render &r, const Frame &f, const std::vector<const uint16_t *> &gridTex, FeedStats &s,
                  const Render &shape, const std::vector<uint16_t> &ideal) {
    // `shape` supplies the triangles and coverage (the same for both
    // rasterisers: geometry is untouched); `r` supplies the pixels measured.
    const auto &hk = shape.hooks;
    auto isGrid = [&](const uint16_t *p) { for (auto g : gridTex) if (g == p) return true; return false; };
    // interior (non-ring) textured pixels, by triangle
    // art pixels of this face, as the rasteriser itself classed them: blended
    // (GC_BLEND reported shares), not the moulded ring
    auto inside = [&](int x, int y, int ti0, int ti1) {
        if (x < 0 || y < 0 || x >= W || y >= H) return false;
        const int i = y * W + x, ti = hk.sampleTri[size_t(i)];
        if (ti != ti0 && ti != ti1) return false;
        return hk.shareU[size_t(i)] >= 0 && r.hooks.shareU[size_t(i)] >= 0;
    };
    // darkness against the window's own white, so shaded faces measure alike
    auto green = [&](const std::vector<uint16_t> &img, int x, int y) { return int((img[size_t(y * W + x)] >> 5) & 31); };
    for (size_t ti = 0; ti + 1 < hk.tris.size(); ++ti) {
        const auto &t0 = hk.tris[ti], &t1 = hk.tris[ti + 1];
        // Scene::draw emits a face as two consecutive triangles sharing p0.
        if (!isGrid(t0.texture) || t1.texture != t0.texture || t0.x[0] != t1.x[0] || t0.y[0] != t1.y[0]) continue;
        Projective p; p.fit(t0); if (!p.ok) continue;
        const int ti0 = int(ti), ti1 = int(ti + 1);
        int minX = W, maxX = -1, minY = H, maxY = -1;
        for (int k = 0; k < 3; ++k) for (const auto *t : {&t0, &t1}) {
            minX = std::min(minX, t->x[k] >> 8); maxX = std::max(maxX, t->x[k] >> 8);
            minY = std::min(minY, t->y[k] >> 8); maxY = std::max(maxY, t->y[k] >> 8);
        }
        minX = std::max(0, minX); maxX = std::min(W - 1, maxX); minY = std::max(0, minY); maxY = std::min(H - 1, maxY);
        const int tw = t0.tw, th = t0.th;
        // horizontal texture lines v = V: rendered y centre per column
        for (double V = GridFirst; V < th - 4; V += GridStep) {
            std::vector<double> xs, ys;
            for (int x = minX; x <= maxX; ++x) {
                const double X = x + 0.5;
                const double A = p.va - V * p.qa, B = p.vb - V * p.qb, C = p.vc - V * p.qc;
                if (std::fabs(B) < 1e-12) continue;
                const double Ys = -(A * X + C) / B;
                const double uS = p.u(X, Ys);
                if (uS < 3 || uS > tw - 4) continue;
                double uX, uY, vX, vY; p.jac(X, Ys, uX, uY, vX, vY);
                const double step = std::fabs(vY);            // texels per pixel down the column
                if (step > 2.5 || step < 1e-3) continue;
                // window: the whole line plus 2.5 px, clear of the next lines
                const double half = LineTexels / 2.0 / step + 2.5;
                if (GridStep / step - LineTexels / 2.0 / step < half + 0.5) continue;
                bool clear = true;   // no vertical line crossing the window
                for (double U = GridFirst; U < tw; U += GridStep)
                    if (std::fabs(uS - U) < LineTexels / 2.0 + 1.0 + 2 * std::fabs(uY) * half) clear = false;
                if (!clear) continue;
                const int y0 = int(std::ceil(Ys - half - 0.5)), y1 = int(std::floor(Ys + half - 0.5));
                bool ok = true; int white = 0, whiteI = 0;
                for (int y = y0; y <= y1 && ok; ++y) {
                    if (!inside(x, y, ti0, ti1)) { ok = false; break; }
                    white = std::max(white, green(r.frame, x, y)); whiteI = std::max(whiteI, green(ideal, x, y));
                }
                if (!ok) continue;
                double sw = 0, sy = 0, swI = 0, syI = 0;
                for (int y = y0; y <= y1; ++y) {
                    const double d = white - green(r.frame, x, y), dI = whiteI - green(ideal, x, y);
                    sw += d; sy += d * (y + 0.5); swI += dI; syI += dI * (y + 0.5);
                }
                if (sw < 8 || swI < 8) continue;
                const double c = sy / sw, bend = c - Ys;
                s.bendVsExact.add(c - syI / swI);
                if (step <= 1.6) s.presBendVsExact.add(c - syI / swI);
                s.bend.add(bend); xs.push_back(X); ys.push_back(c);
                if (step <= 1.6) s.presBend.add(bend);
                if (std::fabs(bend) > s.worstBend.value) {
                    char w[200]; snprintf(w, sizeof w, "%s#%d horizontal v=%.1f at x=%d: measured y=%.3f exact y=%.3f", f.feed.c_str(), f.index, V, x, c, Ys);
                    s.worstBend = {std::fabs(bend), w};
                }
            }
            if (xs.size() >= 8) {   // straightness without the oracle
                double mx = 0, my = 0; for (size_t k = 0; k < xs.size(); ++k) { mx += xs[k]; my += ys[k]; }
                mx /= xs.size(); my /= xs.size();
                double sxx = 0, sxy = 0; for (size_t k = 0; k < xs.size(); ++k) { sxx += (xs[k] - mx) * (xs[k] - mx); sxy += (xs[k] - mx) * (ys[k] - my); }
                const double b = sxx > 0 ? sxy / sxx : 0;
                for (size_t k = 0; k < xs.size(); ++k) s.residual.add(ys[k] - (my + b * (xs[k] - mx)));
            }
        }
        // vertical texture lines u = U: rendered x centre per row
        for (double U = GridFirst; U < tw - 4; U += GridStep) {
            std::vector<double> xs, ys;
            for (int y = minY; y <= maxY; ++y) {
                const double Y = y + 0.5;
                const double A = p.ua - U * p.qa, B = p.ub - U * p.qb, C = p.uc - U * p.qc;
                if (std::fabs(A) < 1e-12) continue;
                const double Xs = -(B * Y + C) / A;
                const double vS = p.v(Xs, Y);
                if (vS < 3 || vS > th - 4) continue;
                double uX, uY, vX, vY; p.jac(Xs, Y, uX, uY, vX, vY);
                const double step = std::fabs(uX);            // texels per pixel along the row
                if (step > 2.5 || step < 1e-3) continue;
                const double half = LineTexels / 2.0 / step + 2.5;
                if (GridStep / step - LineTexels / 2.0 / step < half + 0.5) continue;
                bool clear = true;
                for (double V = GridFirst; V < th; V += GridStep)
                    if (std::fabs(vS - V) < LineTexels / 2.0 + 1.0 + 2 * std::fabs(vX) * half) clear = false;
                if (!clear) continue;
                const int x0 = int(std::ceil(Xs - half - 0.5)), x1 = int(std::floor(Xs + half - 0.5));
                bool ok = true; int white = 0, whiteI = 0;
                for (int x = x0; x <= x1 && ok; ++x) {
                    if (!inside(x, y, ti0, ti1)) { ok = false; break; }
                    white = std::max(white, green(r.frame, x, y)); whiteI = std::max(whiteI, green(ideal, x, y));
                }
                if (!ok) continue;
                double sw = 0, sx = 0, swI = 0, sxI = 0;
                for (int x = x0; x <= x1; ++x) {
                    const double d = white - green(r.frame, x, y), dI = whiteI - green(ideal, x, y);
                    sw += d; sx += d * (x + 0.5); swI += dI; sxI += dI * (x + 0.5);
                }
                if (sw < 8 || swI < 8) continue;
                const double c = sx / sw, bend = c - Xs;
                s.bendVsExact.add(c - sxI / swI);
                if (step <= 1.6) s.presBendVsExact.add(c - sxI / swI);
                s.bend.add(bend); xs.push_back(Y); ys.push_back(c);
                if (step <= 1.6) s.presBend.add(bend);
                if (std::fabs(bend) > s.worstBend.value) {
                    char w[200]; snprintf(w, sizeof w, "%s#%d vertical u=%.1f at y=%d: measured x=%.3f exact x=%.3f", f.feed.c_str(), f.index, U, y, c, Xs);
                    s.worstBend = {std::fabs(bend), w};
                }
            }
            if (xs.size() >= 8) {
                double mx = 0, my = 0; for (size_t k = 0; k < xs.size(); ++k) { mx += xs[k]; my += ys[k]; }
                mx /= xs.size(); my /= xs.size();
                double sxx = 0, sxy = 0; for (size_t k = 0; k < xs.size(); ++k) { sxx += (xs[k] - mx) * (xs[k] - mx); sxy += (xs[k] - mx) * (ys[k] - my); }
                const double b = sxx > 0 ? sxy / sxx : 0;
                for (size_t k = 0; k < xs.size(); ++k) s.residual.add(ys[k] - (my + b * (xs[k] - mx)));
            }
        }
    }
}

// The oracle takes each triangle's vertices as the rasteriser received them
// (x, y rounded to 1/256 px, depth to an integer). Check that against the front
// cover projected from object space in pure double precision - the corners
// casePanel builds for the closed lid, the pose's own sin/cos, surfacePoint's
// camera - so the reference itself is shown to be exact to the reported digits.
double oracleSelfCheck(const Render &r, const Frame &f, const Textures &t) {
    if (f.interior) return 0;
    const double sy = sinLerp(f.yaw) / 4096.0, cy = cosLerp(f.yaw) / 4096.0;
    const double st = sinLerp(f.tilt) / 4096.0, ct = cosLerp(f.tilt) / 4096.0, sc = f.scale / 4096.0;
    const double corner[4][5] = {{-62, -55, -7, 0, 0}, {62, -55, -7, 127, 0}, {62, 55, -7, 127, 127}, {-62, 55, -7, 0, 127}};
    double X[4], Y[4], Q[4], U[4], V[4];
    for (int i = 0; i < 4; ++i) {
        const double x = corner[i][0], y = corner[i][1], z = corner[i][2];
        const double rx = x * cy + z * sy, rz = -x * sy + z * cy;
        const double ry = y * ct - rz * st, depth = y * st + rz * ct, camera = 1024 + depth;
        X[i] = 96 + rx * sc * 1024 / camera; Y[i] = 80 + (ry - f.lift / 256.0) * sc * 1024 / camera;
        Q[i] = 1 / camera; U[i] = corner[i][3] * Q[i]; V[i] = corner[i][4] * Q[i];
    }
    Projective exact; exact.fit(X, Y, U, V, Q);
    if (!exact.ok) return 0;
    const auto &hk = r.hooks; double worst = 0;
    std::vector<Projective> proj(hk.tris.size());
    for (size_t i = 0; i < hk.tris.size(); ++i) proj[i].fit(hk.tris[i]);
    for (int i = 0; i < N; ++i) {
        const int ti = hk.sampleTri[size_t(i)];
        if (ti < 0 || hk.tris[size_t(ti)].texture != t.front || !proj[size_t(ti)].ok) continue;
        const double X0 = i % W + 0.5, Y0 = i / W + 0.5;
        // as a screen displacement: the texel error it implies can only be
        // as large as the vertex rounding times the local texel density
        const double eu = proj[size_t(ti)].u(X0, Y0) - exact.u(X0, Y0), ev = proj[size_t(ti)].v(X0, Y0) - exact.v(X0, Y0);
        double uX, uY, vX, vY; exact.jac(X0, Y0, uX, uY, vX, vY);
        const double det = uX * vY - uY * vX;
        if (std::fabs(det) < 1e-9) continue;
        worst = std::max(worst, std::hypot((vY * eu - uY * ev) / det, (-vX * eu + uX * ev) / det));
    }
    return worst;
}
// Screen box of the barcode (exact mapping), for the image sheet's crop.
bool barcodeBox(const Render &r, const Textures &t, int box[4]) {
    const auto &hk = r.hooks; box[0] = W; box[1] = H; box[2] = -1; box[3] = -1;
    std::vector<Projective> proj(hk.tris.size());
    for (size_t i = 0; i < hk.tris.size(); ++i) proj[i].fit(hk.tris[i]);
    for (int i = 0; i < N; ++i) {
        const int ti = hk.sampleTri[size_t(i)];
        if (ti < 0 || hk.tris[size_t(ti)].texture != t.back || !proj[size_t(ti)].ok) continue;
        const int x = i % W, y = i / W;
        const double us = proj[size_t(ti)].u(x + 0.5, y + 0.5), vs = proj[size_t(ti)].v(x + 0.5, y + 0.5);
        if (us < BarU0 || us > BarU1 || vs < BarV0 || vs > BarV1) continue;
        box[0] = std::min(box[0], x); box[1] = std::min(box[1], y); box[2] = std::max(box[2], x); box[3] = std::max(box[3], y);
    }
    return box[2] >= box[0] && box[3] >= box[1];
}
void writePPM(const std::string &path, const Render &r) {
    FILE *o = fopen(path.c_str(), "wb"); if (!o) return;
    fprintf(o, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < N; ++i) {
        const uint16_t c = r.frame[size_t(i)]; const int a = std::min<int>(31, r.alpha[size_t(i)]);
        unsigned char px[3];
        for (int k = 0; k < 3; ++k) {
            const int ch = ((c >> (5 * k)) & 31) * 255 / 31, bg = k == 2 ? 132 : 120;
            px[k] = (unsigned char)((ch * a + bg * (31 - a)) / 31);
        }
        fwrite(px, 1, 3, o);
    }
    fclose(o);
}

void addCounters(const Render &r, FeedStats &s) {
    for (int c = 0; c < GameCaseCost::CounterCount; ++c) s.counters[c] += double(r.hooks.counter[c]);
}
void compareIdentity(const Render &a, const Render &b, FeedStats &s) {
    long long ad = 0, sd = 0;
    for (int i = 0; i < N; ++i) {
        if (a.alpha[size_t(i)] != b.alpha[size_t(i)]) ++ad;
        // untextured on both sides: solid faces, the moulded ring and the shadow
        const bool at = a.hooks.sampleTri[size_t(i)] >= 0 && a.hooks.shareU[size_t(i)] >= 0;
        const bool bt = b.hooks.sampleTri[size_t(i)] >= 0 && b.hooks.shareU[size_t(i)] >= 0;
        if (!at && !bt && a.alpha[size_t(i)] && a.frame[size_t(i)] != b.frame[size_t(i)]) ++sd;
    }
    s.alphaDiffPixels += ad; s.solidDiffPixels += sd; s.framesAlphaDiff += ad > 0; s.framesSolidDiff += sd > 0;
}

std::string json(const char *name, const Hist &h) {
    char b[256]; snprintf(b, sizeof b, "\"%s\": {\"n\": %lld, \"max\": %.5f, \"p99\": %.5f, \"p999\": %.5f, \"mean\": %.5f}",
                          name, h.n, h.max, h.pct(0.99), h.pct(0.999), h.mean());
    return b;
}
std::string escape(const std::string &s) { std::string o; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o; }
} // namespace

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: %s <out-dir> <art-dir> <inside-dir> [fallback-label] [--quick]\n", argv[0]); return 2; }
    const std::string out = argv[1], artDir = argv[2], insideDir = argv[3];
    const std::string fallbackPath = argc > 4 ? argv[4] : "";
    bool quick = false; for (int i = 1; i < argc; ++i) if (!strcmp(argv[i], "--quick")) quick = true;

    // ---- art
    std::vector<Art> arts;
    for (const char *id : {"AMCE", "ASPE", "YKWE"}) {
        Art a; if (loadArt(artDir + "/" + id + ".bin", insideDir + "/" + id + ".bin", a)) arts.push_back(std::move(a));
    }
    if (arts.empty()) { fprintf(stderr, "no cover art found in %s\n", artDir.c_str()); return 2; }
    std::vector<uint16_t> fallback(FacePixels, rgb(20, 20, 20));
    { std::vector<uint8_t> d; if (!fallbackPath.empty() && readFile(fallbackPath, d) && d.size() >= FacePixels * 2) memcpy(fallback.data(), d.data(), FacePixels * 2); }
    std::vector<uint16_t> plastic(FacePixels); GameCaseInteriorRasterA::casePlastic(plastic.data());
    const auto gFront = gridTexture(128, 128), gBack = gridTexture(128, 128), gSpine = gridTexture(16, 128);
    const auto gManualB = gridTexture(128, 128), gManualF = gridTexture(128, 128), gLabel = gridTexture(128, 128);
    const std::vector<const uint16_t *> gridList = {gFront.data(), gBack.data(), gSpine.data(), gManualB.data(), gManualF.data(), gLabel.data()};

    // ---- pose feeds
    std::vector<Frame> frames;
    auto add = [&](Frame f) { frames.push_back(f); };
    {   // 1. automatic presentation: the whole 540-frame period, after the entrance
        AutoFeed a(7); for (int i = 0; i < 150; ++i) a.tick();
        const int count = quick ? 540 / 6 : 540;
        for (int i = 0; i < GameCaseAutoMotion::Period; ++i) {
            a.tick();
            if (quick && i % 6) continue;
            Frame f; f.feed = "auto"; f.index = i; f.yaw = a.yaw; f.tilt = a.tilt(); f.lift = a.lift(); f.scale = a.scale * a.zoom / 4096;
            add(f);
        }
        (void)count;
    }
    {   // 2. manual spin: every degree, the manual tilt, rest scale
        for (int d = 0; d < 360; d += quick ? 6 : 1) {
            Frame f; f.feed = "spin"; f.index = d; f.yaw = angleUnits(d); f.tilt = -420; f.lift = RestLift; f.scale = 4096; add(f);
        }
    }
    {   // 3. zoomed out / in (Details zoom range 3072..6144)
        for (int zoom : {3072, 6144}) for (int d = 0; d < 360; d += quick ? 12 : 3) {
            Frame f; f.feed = zoom == 6144 ? "zoom-in" : "zoom-out"; f.index = d; f.yaw = angleUnits(d); f.tilt = -420; f.lift = RestLift;
            f.scale = 4096 * zoom / 4096; add(f);
        }
    }
    {   // 4. entrance: the scale spring from nothing, at the rest yaw
        AutoFeed a(7);
        for (int i = 0; i < 40; ++i) {
            a.tick(); if (a.scale <= 0) continue;
            Frame f; f.feed = "entrance"; f.index = i; f.yaw = a.yaw; f.tilt = a.tilt(); f.lift = a.lift(); f.scale = a.scale * a.zoom / 4096; add(f);
        }
    }
    {   // 5. Details: opening the case, the open tray, and each item turned in the hand
        GameCaseInterior::Origin o; o.capture(-2000, -420, RestLift, 4096, false, 0);
        for (int h = 0; h <= 4096; h += quick ? 1024 : 256) {
            Frame f; f.feed = "open"; f.index = h; f.interior = true; f.st.origin = o; f.st.hinge = h; f.st.extraction = 0;
            f.yaw = -2000; f.tilt = -420; f.lift = RestLift; f.scale = 4096; add(f);
        }
        for (int which : {0, 1}) for (int zoom : {3072, 4096, 6144}) for (int d : {0, 90, 200, 300}) for (int e = 256; e < 4096; e += quick ? 1024 : 256) {
            Frame f; f.feed = which ? "takeout-card" : "takeout-manual"; f.index = e + 4096 * (d + 360 * zoom); f.interior = true; f.st.origin = o;
            f.st.hinge = 4096; f.st.extraction = e; f.st.which = which; f.st.itemYaw = angleUnits(d); f.st.itemZoom = zoom;
            f.yaw = -2000; f.tilt = -420; f.lift = RestLift; f.scale = 4096; add(f);
        }
        for (int which : {0, 1}) for (int zoom : {3072, 4096, 6144}) for (int d = 0; d < 360; d += quick ? 30 : 10) {
            Frame f; f.feed = which ? "item-card" : "item-manual"; f.index = d + zoom; f.interior = true; f.st.origin = o;
            f.st.hinge = 4096; f.st.extraction = 4096; f.st.which = which; f.st.itemYaw = angleUnits(d); f.st.itemZoom = zoom;
            f.yaw = -2000; f.tilt = -420; f.lift = RestLift; f.scale = 4096; add(f);
        }
    }
    // Pages of the image sheet: a named pose per row.
    auto mark = [&](const char *feed, int index, const char *name) {
        for (auto &f : frames) if (f.feed == feed && f.index == index) { f.sheet = name; return; }
        fprintf(stderr, "sheet pose %s#%d not in the feed\n", feed, index);
    };
    mark("spin", 0, "01-front-square");
    mark("spin", quick ? 18 : 22, "02-front-22deg-rest");
    mark("spin", quick ? 42 : 45, "03-front-45deg");
    mark("spin", 66, "04-front-66deg");
    mark("spin", quick ? 84 : 80, "05-front-80deg-edge");
    mark("spin", quick ? 156 : 158, "06-back-22deg-rest");
    mark("spin", quick ? 132 : 135, "07-back-45deg");
    mark("zoom-in", quick ? 36 : 33, "08-zoomed-in-33deg");
    mark("open", 4096, "09-details-open-tray");
    mark("item-manual", (quick ? 30 : 40) + 4096, "10-manual-in-hand");
    mark("item-card", (quick ? 330 : 320) + 6144, "11-card-zoomed");
    mark("spin", quick ? 216 : 212, "12-back-32deg");

    std::vector<std::string> feedNames;
    for (auto &f : frames) if (std::find(feedNames.begin(), feedNames.end(), f.feed) == feedNames.end()) feedNames.push_back(f.feed);
    std::vector<FeedStats> statsA(feedNames.size()), statsB(feedNames.size());
    auto feedIndex = [&](const std::string &n) { return size_t(std::find(feedNames.begin(), feedNames.end(), n) - feedNames.begin()); };

    static Rasteriser<TraitsA> rasterA;
#ifdef RASTER_B
    static Rasteriser<TraitsB> rasterB;
    const bool haveB = true;
#else
    const bool haveB = false;
#endif
    Render ra, rb, ga, gb;
    size_t done = 0;
    // per-frame work, for the cycle model (first cover only)
    FILE *work = fopen((out + "/work.csv").c_str(), "w");
    if (work) {
        fprintf(work, "raster,feed,index,yaw,tilt,scale");
        for (int c = 0; c < GameCaseCost::CounterCount; ++c) fprintf(work, ",%s", GameCaseCost::counterName(c));
        fprintf(work, "\n");
    }
    auto logWork = [&](const char *side, const Frame &f, const Render &r) {
        if (!work) return;
        fprintf(work, "%s,%s,%d,%d,%d,%d", side, f.feed.c_str(), f.index, f.yaw, f.tilt, f.scale);
        for (int c = 0; c < GameCaseCost::CounterCount; ++c) fprintf(work, ",%lld", r.hooks.counter[c]);
        fprintf(work, "\n");
    };
    for (const Art &art : arts) {
        Textures real{};
        real.front = art.cover.data();
        real.back = (art.flags & 2) ? art.cover.data() + FacePixels : nullptr;
        real.spine = (art.flags & 4) ? art.cover.data() + 2 * FacePixels : nullptr;
        real.manual = art.hasInside && (art.insideFlags & 1);
        real.manualBack = art.inside.data(); real.manualFront = art.inside.data() + FacePixels;
        real.originalLabel = art.hasInside && (art.insideFlags & 2);
        real.label = real.originalLabel ? art.inside.data() + 2 * FacePixels : fallback.data();
        real.plastic = plastic.data();
        Textures grid = real;
        grid.front = gFront.data(); grid.back = gBack.data(); grid.spine = gSpine.data();
        grid.manualBack = gManualB.data(); grid.manualFront = gManualF.data(); grid.label = gLabel.data();
        grid.manual = true;
        for (const Frame &f : frames) {
            const size_t fi = feedIndex(f.feed);
            // real art: texel error, barcode, presence, identity, work
            rasterA.draw(f, real, ra);
            measureSamples(ra, f, real, statsA[fi]); measurePresence(ra, statsA[fi]); addCounters(ra, statsA[fi]);
            {   // what a per-pixel footprint would give, for the report
                FeedStats tmp; measurePresence(ra, tmp, true);
                statsA[fi].localFaint += tmp.faintCuts; statsA[fi].localCuts += tmp.cuts; statsA[fi].localTexels += tmp.presenceTexels;
            }
            ++statsA[fi].frames;
            statsA[fi].oracleCheck = std::max(statsA[fi].oracleCheck, oracleSelfCheck(ra, f, real));
            if (&art == &arts.front()) logWork("A", f, ra);
#ifdef RASTER_B
            rasterB.draw(f, real, rb);
            measureSamples(rb, f, real, statsB[fi]); measurePresence(rb, statsB[fi]); addCounters(rb, statsB[fi]);
            if (&art == &arts.front()) logWork("B", f, rb);
            ++statsB[fi].frames;
            compareIdentity(ra, rb, statsA[fi]);
#endif
            // grid: line bend (the art only needs one cover set for this)
            {   // colour distance to the exact picture, real art
                std::vector<uint16_t> ideal; std::vector<uint8_t> exact;
                idealRender(ra, ideal, exact);
                measureColour(ra, ideal, exact, statsA[fi].colour, statsA[fi].presColour, &statsA[fi].worstColour, &f, &ra);
#ifdef RASTER_B
                measureColour(rb, ideal, exact, statsB[fi].colour, statsB[fi].presColour, nullptr, &f, &ra);
#endif
            }
            if (&art == &arts.front()) {
                rasterA.draw(f, grid, ga);
                std::vector<uint16_t> ideal; std::vector<uint8_t> exact;
                idealRender(ga, ideal, exact);
                measureLines(ga, f, gridList, statsA[fi], ga, ideal);
                if (!f.sheet.empty()) { Render gi = ga; gi.frame = ideal; writePPM(out + "/" + f.sheet + "-grid-exact.ppm", gi); }
#ifdef RASTER_B
                rasterB.draw(f, grid, gb); measureLines(gb, f, gridList, statsB[fi], ga, ideal);
#endif
            }
            if (!f.sheet.empty()) {
                const std::string base = out + "/" + f.sheet + "-" + art.id;
                writePPM(base + "-art-A.ppm", ra);
                int box[4];
                if (barcodeBox(ra, real, box)) {
                    FILE *bf = fopen((base + "-barcode.txt").c_str(), "w");
                    if (bf) { fprintf(bf, "%d %d %d %d\n", box[0], box[1], box[2], box[3]); fclose(bf); }
                }
                if (&art == &arts.front()) writePPM(out + "/" + f.sheet + "-grid-A.ppm", ga);
#ifdef RASTER_B
                writePPM(base + "-art-B.ppm", rb);
                if (&art == &arts.front()) writePPM(out + "/" + f.sheet + "-grid-B.ppm", gb);
#endif
            }
            ++done;
        }
    }
    if (work) fclose(work);
    // ---- report
    FILE *j = fopen((out + "/metrics.json").c_str(), "w");
    if (!j) { fprintf(stderr, "cannot write %s/metrics.json\n", out.c_str()); return 2; }
    fprintf(j, "{\n  \"frames_rendered\": %zu,\n  \"covers\": [", done);
    for (size_t i = 0; i < arts.size(); ++i) fprintf(j, "%s\"%s\"", i ? ", " : "", arts[i].id.c_str());
    fprintf(j, "],\n  \"feeds\": {\n");
    for (size_t k = 0; k < feedNames.size(); ++k) {
        fprintf(j, "    \"%s\": {\n", feedNames[k].c_str());
        for (int side = 0; side < (haveB ? 2 : 1); ++side) {
            const FeedStats &s = side ? statsB[k] : statsA[k];
            fprintf(j, "      \"%s\": {\"frames\": %lld, \"textured_pixels\": %lld,\n        %s,\n        %s,\n        %s,\n",
                    side ? "B" : "A", s.frames, s.texturedPixels, json("du", s.du).c_str(), json("dv", s.dv).c_str(), json("dpx", s.dpx).c_str());
            fprintf(j, "        %s,\n        %s,\n        %s,\n        %s,\n        %s,\n        %s,\n",
                    json("barcode_du", s.barU).c_str(), json("barcode_dv", s.barV).c_str(), json("barcode_px", s.barPx).c_str(), json("bend", s.bend).c_str(),
                    json("residual", s.residual).c_str(), json("presence_dev", s.presence).c_str());
            fprintf(j, "        %s,\n        %s,\n        %s,\n", json("presentation_du", s.presU).c_str(), json("presentation_dv", s.presV).c_str(),
                    json("presentation_dpx", s.presPx).c_str());
            fprintf(j, "        %s,\n        %s,\n        %s,\n        %s,\n        %s,\n", json("presentation_bend", s.presBend).c_str(),
                    json("bend_vs_exact", s.bendVsExact).c_str(), json("presentation_bend_vs_exact", s.presBendVsExact).c_str(),
                    json("colour_vs_exact", s.colour).c_str(), json("presentation_colour_vs_exact", s.presColour).c_str());
            fprintf(j, "        %s,\n", json("sliver_dpx", s.sliverPx).c_str());
            fprintf(j, "        \"oracle_selfcheck_px\": %.6f,\n", s.oracleCheck);
            fprintf(j, "        \"pixels_outside_their_triangle\": %lld,\n", s.outsidePixels);
            fprintf(j, "        \"presence_texels\": %lld, \"cuts\": %lld, \"faint_cuts\": %lld,\n", s.presenceTexels, s.cuts, s.faintCuts);
            fprintf(j, "        \"local_footprint_texels\": %lld, \"local_footprint_cuts\": %lld, \"local_footprint_faint\": %lld,\n",
                    s.localTexels, s.localCuts, s.localFaint);
            fprintf(j, "        \"presence_texels_upto_1_3\": %lld, \"faint_cuts_upto_1_3\": %lld,\n", s.texelsLow, s.faintLow);
            fprintf(j, "        \"worst_uv\": \"%s\",\n        \"worst_px\": \"%s\",\n        \"worst_bend\": \"%s\",\n        \"worst_colour\": \"%s\",\n",
                    escape(s.worstUV.where).c_str(), escape(s.worstPx.where).c_str(), escape(s.worstBend.where).c_str(), escape(s.worstColour.where).c_str());
            if (!side && haveB) fprintf(j, "        \"alpha_diff_pixels\": %lld, \"alpha_diff_frames\": %lld, \"solid_diff_pixels\": %lld, \"solid_diff_frames\": %lld,\n",
                                         s.alphaDiffPixels, s.framesAlphaDiff, s.solidDiffPixels, s.framesSolidDiff);
            fprintf(j, "        \"counters_per_frame\": {");
            for (int c = 0; c < GameCaseCost::CounterCount; ++c)
                fprintf(j, "%s\"%s\": %.2f", c ? ", " : "", GameCaseCost::counterName(c), s.frames ? s.counters[c] / double(s.frames) : 0.0);
            fprintf(j, "}}%s\n", side + 1 < (haveB ? 2 : 1) ? "," : "");
        }
        fprintf(j, "    }%s\n", k + 1 < feedNames.size() ? "," : "");
    }
    fprintf(j, "  }\n}\n");
    fclose(j);
    printf("%zu frames rendered; metrics in %s/metrics.json\n", done, out.c_str());
    return 0;
}
