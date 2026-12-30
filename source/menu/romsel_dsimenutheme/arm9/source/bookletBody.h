#pragma once
#include "gameCaseInteriorRaster.h"

// The manual as a thing: a stapled booklet. Two paper covers, the pages between them as thick as there are pages, the fold on the
// left with its two staples. The front cover has been opened before: it stands off the pages at its open side, most at the lower
// corner. In the case it is the flat piece the lid's picture shows; `body` lets it be itself on the way into the hand.
// Front to the viewer is -z, as in Scene::booklet().
namespace BookletBody {
using namespace GameCaseInteriorRaster;
struct Look { int pages = 0, body = 4096, sinRoll = 0, cosRoll = 4096; };   // pages 0: not known; body, the turn in the hand's own plane: Q12
constexpr int One = 256;                                    // finer than the scene's units: paper is thinner than one
struct At { int x, y, z; };
// How it lies in a hand that nobody turns: its open side a little nearer, seen a little from above, not quite straight. 32768 a turn.
constexpr int LieYaw = 2185, LieTilt = -1274, LieRoll = 273;
constexpr int Half = 52 * One, Tall = 51 * One, Strips = 6, Rows = 1;
constexpr int Fold[Strips + 1] = {-Half, -49 * One, -45 * One, 6 * One, 30 * One, 43 * One, Half};
constexpr int Row[Rows + 1] = {-Tall, Tall};
constexpr int Bow[Strips + 1] = {0, 130, 160, 190, 280, 470, 760};                      // how far the cover stands off the pages, Q8 units
constexpr int Low[Rows + 1] = {110, 300};                                         // of that, by rows, Q8
constexpr int Tone[Strips] = {27, 29, 31, 31, 31, 31};      // of 32. Round the fold it takes less light; the page itself is one sheet of one white
inline int thick(int pages) { return std::clamp(280 + (pages ? pages : 44) * 20, 700, 1900); }   // all its sheets, Q8 units

#if NAV_SHARED_CAMERA                                         // (the fallback: one camera for everything, Pose has none)
inline constexpr StageCamera::Camera cameraOf(const Pose &) { return StageCamera::profile(StageCamera::Kind::Case); }
#else
inline const StageCamera::Camera &cameraOf(const Pose &p) { return p.camera; }
#endif
struct Frame {                                               // where a point of it is on the screen
    Pose p; const Look &l; int shift = 0, offsetY = 0, offsetZ = 0;
    At rolled(const At &a) const { return {int((int64_t(a.x) * l.cosRoll - int64_t(a.y) * l.sinRoll) >> 12), int((int64_t(a.x) * l.sinRoll + int64_t(a.y) * l.cosRoll) >> 12), a.z}; }
    Point put(const At &from, int u = 0, int t = 0) const {
        const At v = rolled(from); const int64_t X = v.x + shift * One, Y = v.y + offsetY * One, Z = v.z + offsetZ * One;
        const int64_t rx = (X * p.cosYaw + Z * p.sinYaw) / One, rz = (-X * p.sinYaw + Z * p.cosYaw) / One;
        int64_t vy = Y * p.cosTilt / One + (-rz * p.sinTilt >> 12) - int64_t(p.lift) * 16, vz = Y * p.sinTilt / One + (rz * p.cosTilt >> 12);
        const auto &c = cameraOf(p); StageCamera::view(vy, vz, c); const Divisor by(int64_t(c.distance) * 4096 + vz);
        return {c.axisXQ8 + int(by(rx * p.scale * c.projectionScale)), c.eyeRowQ8 + int(by(vy * p.scale * c.projectionScale)), u << 16, t << 16, int(by(int64_t(1) << 36))};
    }
};
inline Frame frameOf(const Scene &s, const Look &l) { return {s.pose, l, s.shift + s.hingeGap(), s.offsetY, s.offsetZ}; }
// The pages' first face and last, and how far the front cover stands in front of the first. Flat in the case it is as it always lay
// there: just under the clips, clear of the tray's rim, its two ends a little up.
constexpr int FlatTop = -One, FlatFoot = One, FlatBow[Strips + 1] = {0, 384, 440, 256, 256, 256, 512};
inline int mixed(int flat, int as, const Look &l) { return flat + int(int64_t(as - flat) * l.body / 4096); }
inline int faceAt(const Look &l, bool back) { const int half = thick(l.pages) / 2; return back ? mixed(FlatFoot, half - One, l) : mixed(FlatTop, -half - One, l); }
inline int bowAt(const Look &l, int i, int j) { return mixed(FlatBow[i], Bow[i] * Low[j] >> 8, l); }
// A corner of its front cover (back: of its back one): right, low as the front is read.
inline At corner(const Look &l, bool right, bool low, bool back = false) {
    return {right ? Half : -Half, low ? Tall : -Tall, back ? faceAt(l, true) : faceAt(l, false) - bowAt(l, right ? Strips : 0, low ? Rows : 0)};
}
struct Builder : Frame {
    Scene &s; StageTurnLight::Met met; int flat[2];          // flat: the light on the front and on the back
    Point seen(const At &a) const { bool have; auto &o = corners.at(a.x, a.y, a.z, have); if (!have) o.p = put(a); return o.p; }   // put(), each corner once
    // Corners clockwise from the top left as it is seen; u0..u1 across, t0..t1 down. side: whose light a picture takes, 0 the front's, 1 the back's.
    void quad(const At (&v)[4], const uint16_t *art, uint16_t solid, int shade, int side = 0, int u0 = 0, int u1 = 0, int t0 = 0, int t1 = 0) const {
        Face f{}; f.texture = art; f.solid = solid; f.tw = f.th = 128; f.shade = art ? std::clamp((shade * flat[side] + 2048) >> 12, 8, 32) : shade;
        const int U[4] = {u0, u1, u1, u0}, T[4] = {t0, t0, t1, t1};
        for (int i = 0; i < 4; ++i) { f.p[i] = seen(v[i]); f.p[i].u = U[i] << 16; f.p[i].v = T[i] << 16; f.depth -= f.p[i].depth; }
        s.addFace(f);
    }
};
GAME_CASE_ARM inline void draw(Scene &s, const uint16_t *front, const uint16_t *back, const Look &l) {
    corners.clear(); Builder b{frameOf(s, l), s, StageTurnLight::meet(s.pose), {4096, 4096}}; b.flat[0] = StageTurnLight::taken(b.met, 0, 0, -4096); b.flat[1] = StageTurnLight::taken(b.met, 0, 0, 4096);
    const uint16_t white = rgb(28, 28, 27), paper = rgb(26, 26, 24), line = rgb(16, 16, 15), some = rgb(22, 22, 21);
    const auto part = [&](int whole) { return int(int64_t(whole) * l.body / 4096); };
    const int top = faceAt(l, false), foot = faceAt(l, true);                  // the pages' first and last face
    int z[Strips + 1][Rows + 1]; for (int i = 0; i <= Strips; ++i) for (int j = 0; j <= Rows; ++j) z[i][j] = top - bowAt(l, i, j);
    // A picture's outermost dots are drawn as moulded plastic (stageBands.h printRow): this is paper, and stays inside of them.
    constexpr int First = 2, Last = 125, Trim = 2;                      // Trim: the back is cut that much closer; a scan's white margin beside a colour came and went as flecks
    const auto u = [](int x) { return First + int(int64_t(x + Half) * (Last - First) / (2 * Half)); }; const auto t = [](int y) { return First + int(int64_t(y + Tall) * (Last - First) / (2 * Tall)); };
    for (int i = 0; i < Strips; ++i) for (int j = 0; j < Rows; ++j) {
        const int x0 = Fold[i], x1 = Fold[i + 1]; b.quad({{x0, Row[j], z[i][j]}, {x1, Row[j], z[i + 1][j]}, {x1, Row[j + 1], z[i + 1][j + 1]}, {x0, Row[j + 1], z[i][j + 1]}}, front, white, Tone[i], 0, u(x0), u(x1), t(Row[j]), t(Row[j + 1]));
    }
    b.quad({{Half, -Tall, foot}, {-Half, -Tall, foot}, {-Half, Tall, foot}, {Half, Tall, foot}}, back, white, 31, 1, First + Trim, Last - Trim, First, Last);
    const int out = part(One), f0 = top, b0 = foot, m0 = f0 + (b0 - f0) / 4, m1 = b0 - (b0 - f0) / 4, Z[4] = {b0, m1, m0, f0}, X[4] = {-Half, -Half - out, -Half - out, -Half};
    // Above, below and at the open side: the sheets, from the front cover to the back one. A line finer than a dot would come and go
    // along the edge: where there is room for them one line between the sheets is drawn, else all is one tone. Faces that meet have the
    // same corners there, or their edge would count as an outline (Scene::edges).
    constexpr int Lines = 5 * 256 / 2, Least = 224;                       // in 1/256 dots; thinner than the least it would break into dashes
    const auto wide = [&](const At &from, const At &to, const At &off) {      // how wide a strip along from..to is seen, `off` being across it
        const Point p = b.seen(from), q = b.seen(to), o = b.seen(off); const int64_t dx = q.x - p.x, dy = q.y - p.y, ex = o.x - p.x, ey = o.y - p.y;
        const int64_t ax = std::abs(dx), ay = std::abs(dy); return int(std::abs(dx * ey - dy * ex) / std::max<int64_t>(1, std::max(ax, ay) + std::min(ax, ay) * 3 / 8)); };
    const int d = foot - top, cut[4] = {top, top + d * 2 / 5, top + d * 3 / 5, foot}; const uint16_t ink[3] = {paper, line, paper};
    for (const bool low : {false, true}) {
        const int y = low ? Tall : -Tall, j = low ? Rows : 0, seen = wide({-Half, y, top}, {Half, y, top}, {-Half, y, foot}); if (seen < Least) continue;
        const auto strip = [&](int x0, int x1, int a0, int a1, int c, uint16_t tone) {                     // from a (nearer the front) to c
            if (low) b.quad({{x0, y, a0}, {x1, y, a1}, {x1, y, c}, {x0, y, c}}, nullptr, tone, 32); else b.quad({{x0, y, c}, {x1, y, c}, {x1, y, a1}, {x0, y, a0}}, nullptr, tone, 32); };
        for (int i = 0; i < Strips; ++i) {
            if (seen < Lines) { strip(Fold[i], Fold[i + 1], z[i][j], z[i + 1][j], foot, some); continue; }
            for (int k = 0; k < 3; ++k) strip(Fold[i], Fold[i + 1], k ? cut[k] : z[i][j], k ? cut[k] : z[i + 1][j], cut[k + 1], ink[k]);
        }
        if (low) b.quad({{X[1], y, Z[1]}, {X[2], y, Z[2]}, {X[3], y, Z[3]}, {X[0], y, Z[0]}}, nullptr, some, 30); else b.quad({{X[0], y, Z[0]}, {X[3], y, Z[3]}, {X[2], y, Z[2]}, {X[1], y, Z[1]}}, nullptr, some, 30);   // the fold's end
    }
    {
        const bool lines = wide({Half, -Tall, top}, {Half, Tall, top}, {Half, -Tall, foot}) >= Lines;
        const auto strip = [&](int a0, int a1, int c, uint16_t tone) { b.quad({{Half, -Tall, a0}, {Half, -Tall, c}, {Half, Tall, c}, {Half, Tall, a1}}, nullptr, tone, 32); };
        strip(z[Strips][0], z[Strips][Rows], top, line);                  // the dark under the cover
        if (!lines) strip(top, top, foot, paper); else for (int k = 0; k < 3; ++k) strip(cut[k], cut[k], cut[k + 1], ink[k]);
    }
    // The fold: the covers' own paper goes round it and carries their first column. Three faces make it round, the light lies along
    // the middle one; seen narrow it is one face, from the cover's edge to where the fold ends, and finer than a dot it is none.
    const auto fold = [&](int from, int to, bool behind, int shade) { const int c = behind ? Last - Trim - 1 : First + 1;
        b.quad({{X[from], -Tall, Z[from]}, {X[to], -Tall, Z[to]}, {X[to], Tall, Z[to]}, {X[from], Tall, Z[from]}}, behind ? back : front, white, shade, 0, c, c, First, Last); };
    const auto over = [&](int i) { return b.seen({X[i], 0, Z[i]}).x; };
    const bool facing = b.seen({Half, 0, top}).x > over(3); int far_ = facing ? 3 : 0, most = 0;
    for (int i = 0; i < 4; ++i) if (const int by = facing ? over(3) - over(i) : over(i) - over(0); by > most) { most = by; far_ = i; }
    if (most >= Lines) for (int i = 0; i < 3; ++i) fold(i, i + 1, i == 0, i == 0 ? 17 : i == 1 ? 25 : 21);
    else if (most >= Least) { if (facing) fold(far_, 3, false, 23); else fold(0, far_, true, 21); }
    if (l.body > 1024 && most >= Lines) for (const int y : {-28, 19}) {                                                      // the staples lie in the fold, a hair outside it
        const int x = -Half - out - 30; b.quad({{x, y * One, m1}, {x, y * One, m0}, {x, (y + 9) * One, m0}, {x, (y + 9) * One, m1}}, nullptr, rgb(15, 15, 16), 32); }
}
}
