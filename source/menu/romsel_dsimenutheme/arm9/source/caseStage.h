#pragma once
// The new case (caseBody.h, caseOpen.h) on the menu's stage: first what lies behind it with its shadow, in the engine's one
// pass (stageUnder.h), then the body straight over it.
#include "caseSwitch.h"
#include "caseInside.h"
#include "stageBands.h"
#include "gameCaseItem.h"
namespace CaseStage {
constexpr int Row = StageCompose::StageRow, Column = StageCompose::StageColumn, Screen = StageCompose::ScreenWidth, Rows = StageShadow::Height;
static_assert(Screen == CaseBody::SW && Row + Rows <= CaseBody::SH);
// All in the stage's own columns; `first` and the others point at column Column of row Row, as ThemeTextures::CaseStage gives them.
struct To {
    uint16_t *first, *second; const uint16_t *back0, *back1; StageCompose::Covered &covered; StageUnder::Kept &kept; StageShadow::Law law;
    int16_t *solidLeft, *solidRight;                          // the arena's columns, a pair a row
    int wrote[4] = {};                                        // rows and columns to be sent, in the arena's terms; columns may lie outside it
};
inline To *now = nullptr;
inline CaseBody::Standing standing;
inline StageShadow::Shape shapes[CaseBody::Standing::Max];
inline CaseBody::Hole papers[1]; inline const CaseBody::Hole *paper[2]; inline int paperCount = 0;   // papers: the shut case's own, kept
inline int16_t span0[Rows], span1[Rows];                      // the body, all its pieces: for the second field
inline void lay() {
    To &t = *now; int n = 0; for (int y = 0; y < Rows; ++y) { span0[y] = Screen; span1[y] = 0; t.solidLeft[y] = t.solidRight[y] = 0; }
    for (int i = 0; i < standing.count; ++i) {
        const auto &o = standing.one[i]; auto &s = shapes[n]; s.clear(); s.y0 = std::max(0, o.y0 - Row); s.y1 = std::min(Rows, o.y1 - Row); if (s.y0 >= s.y1) continue; ++n;
        for (int y = 0; y < Rows; ++y) { const bool in = y >= s.y0 && y < s.y1; s.x0[y] = in ? o.x0[y + Row] : Screen; s.x1[y] = in ? o.x1[y + Row] : 0; if (!in || s.x0[y] >= s.x1[y]) continue; span0[y] = std::min(span0[y], s.x0[y]); span1[y] = std::max(span1[y], s.x1[y]); }
    }
    for (int y = 0; y < Rows; ++y) { const int l = std::max(Column, span0[y] + 1), r = std::min(Column + StageShadow::Width, span1[y] - 1); if (l < r) { t.solidLeft[y] = int16_t(l - Column); t.solidRight[y] = int16_t(r - Column); } }
    StageUnder::Hole holes[2]; int h = 0;
    for (int i = 0; i < paperCount; ++i) { const auto &p = *paper[i]; const int y0 = std::max(0, p.y0 - Row), y1 = std::min(Rows, p.y1 - Row); if (y0 < y1) holes[h++] = {y0, y1, p.a + Row, p.b + Row}; }
    if (h == 2 && holes[1].y1 - holes[1].y0 > holes[0].y1 - holes[0].y0) std::swap(holes[0], holes[1]);
    StageUnder::Target to{t.first - Column, t.second ? t.second - Column : nullptr, t.back0 - Column, t.second ? t.back1 - Column : nullptr, Column, &t.covered};
    StageUnder::lay(to, shapes, n, t.law, holes, h, t.kept);
    t.wrote[0] = to.rowFirst; t.wrote[1] = to.rowLast; t.wrote[2] = to.colFirst - Column; t.wrote[3] = to.colEnd - Column;
}
// The rows in which the case, as it was last drawn, is what a piece in hand is held over: its edges are level enough for one line each.
inline void ground(int &y0, int &y1) { y0 = Rows; y1 = 0; for (int y = 0; y < Rows; ++y) if (span1[y] - span0[y] > Screen / 2) { y0 = std::min(y0, y); y1 = y + 1; } }
inline void begin(To &t) { now = &t; standing.count = paperCount = 0; CaseBody::top = Row; CaseBody::bottom = Row + Rows; }
inline void end(To &t) {   // the other field shows the same body; its edges take the first field's backdrop, half a step away at most
    if (t.second) for (int y = 0; y < Rows; ++y) if (span0[y] < span1[y]) memcpy(t.second - Column + y * Screen + span0[y], t.first - Column + y * Screen + span0[y], size_t(span1[y] - span0[y]) * 2);
    now = nullptr;
}
// The open case is wider than the arena's columns. What the pass laid down is written into `covered` to its full width, so that
// the next picture that knows nothing of this one clears it all. The arena's own composite must never see such rows.
inline void widen(To &t) { for (int y = 0; y < Rows; ++y) { const auto &k = t.kept; int a = k.from[y], b = k.to[y]; if (k.body0[y] < k.body1[y]) { a = std::min<int>(a, k.body0[y]); b = std::max<int>(b, k.body1[y]); } if (a < b) { t.covered.x0[y] = int16_t(a * 8 - Column); t.covered.x1[y] = int16_t(b * 8 - Column); } } }
inline void closed(To &t, const CaseBody::Pose &pose, const CaseBody::Art &art) {
    begin(t); CaseBody::below = [] { standing.add(); papers[0] = *CaseBody::hole; paper[0] = &papers[0]; paperCount = 1; lay(); };
    CaseBody::closed(t.first - Column - Row * Screen, pose, art);
    if (CaseBody::below) { CaseBody::below = nullptr; lay(); }   // nothing of it is on the picture: only the backdrop comes back
    end(t);
}
inline void open(To &t, const CaseBody::OpenPose &pose, const CaseBody::Art &art, CaseBody::OpenPlates *plates = nullptr) {
    begin(t); if (plates) plates->base.y0 = plates->base.y1 = plates->lid.y0 = plates->lid.y1 = 0;
    CaseBody::drawOpen(nullptr, &standing, pose, art, plates); paper[0] = &CaseBody::known(0)->hole; paper[1] = &CaseBody::known(2)->hole; paperCount = 2; lay();
    CaseBody::drawOpen(t.first - Column - Row * Screen, nullptr, pose, art);
    end(t);
}
// A piece leaves and lands exactly where it lies in this case: the same point of its face through both drawings, and the way
// between them given back with every step into the hand.
constexpr int FlatLid = 4369;                                 // the hinge at which today's lid would lie wholly open: 180 degrees
template <class Trig, class Scene> inline void seat(GameCaseItem::Placement &at, Scene &scene, const Trig &trig, const GameCaseItem::Tray &tray, int item, int e, const CaseBody::OpenPose &o) {
    auto rest = GameCaseItem::place(trig, tray, item, 0, GameCaseItem::Held{}); GameCaseItem::holdFrame(scene, rest);
    const auto was = GameCaseInteriorRaster::surfacePoint(scene.transform({0, 0, item ? rest.z0 : -3}, false), rest.pose, 0, 0);
    const auto f = CaseBody::framesOf(o); const CaseBody::Frame3 &in = item ? f.base : f.lid; const CaseBody::Lens K(f.w, in.o, in.x, in.z); const auto is = item ? K.at(K.flat(0, 1568), 0) : K.at(K.flat(64 * 64, 0), -448);
    const int left = 4096 - e, dx = is.x - Column * 256 - (was.x + rest.nudgeX), dy = is.y - Row * 256 - was.y;
    at.nudgeX += dx * left / 4096; at.pose.lift -= dy * left / std::max(1, at.pose.scale);
}
// The lid's two clips close over a manual that lands: `seated` is the kept picture of the lid with the manual in it.
inline void clips(uint16_t *stage, const uint16_t *under, int stride, const CaseBody::OpenKept &kept, int k32) {
    for (int i = 0; i < 2; ++i) { int r[4]; kept.clip(i, r); for (int y = std::max(r[0], kept.y0[1]); y < std::min(r[1], kept.y1[1]); ++y) for (int x = std::max<int>(r[2], kept.x0[1][y]); x < std::min<int>(r[3], kept.x1[1][y]); ++x) {
        uint16_t &d = stage[y * Screen + x]; if (d == under[(y - Row) * stride + x]) continue;
        const uint32_t M = 0x03E07C1F, a = (d | uint32_t(d) << 16) & M, c = kept.px[1][(y - kept.y0[1]) * CaseBody::OpenKept::W + x - kept.left[1]], b = (c | c << 16) & M, m = ((a * uint32_t(32 - k32) + b * uint32_t(k32)) >> 5) & M; d = uint16_t(0x8000 | m | m >> 16); } }
}
// The manual near its bed reaches past the arena's first column, where the drawing of a piece in hand ends: these few columns
// are laid down here, from its own picture. `p`: the corners of its front on the screen, Q8 (top left, bottom left, top right).
constexpr int Beyond = 16;                                    // columns looked after, left of the arena
inline bool edge(uint16_t *stage, const uint16_t *under, int stride, const uint16_t *face, const GameCaseRaster::Point (&p)[3], int &y0, int &y1) {
    y0 = Rows; y1 = -1; const int top = p[0].y, tall = std::max(1, int(p[1].y - p[0].y));
    for (int y = 0; y < Rows; ++y) {
        uint16_t *d = stage + (y + Row) * Screen; const uint16_t *u = under + y * stride; bool any = false; const int yy = y * 256 + 128, v = int(int64_t(yy - top) * 128 * 256 / tall);
        const bool in = yy >= top && yy < top + tall; const int left = p[0].x + int(int64_t(p[1].x - p[0].x) * (yy - top) / tall) + Column * 256, wide = std::max<int>(1, p[2].x - p[0].x);
        for (int x = Column - Beyond; x < Column; ++x) {
            uint32_t c = u[x]; const int part = in ? std::clamp(x * 256 + 256 - left, 0, 256) >> 3 : 0;
            if (part) { const int at = std::clamp(int(int64_t(std::max(0, x * 256 + 128 - left)) * 128 / wide), 0, 127); const uint32_t M = 0x03E07C1F; const uint16_t f = CaseInside::shaded(face[std::clamp(v >> 8, 0, 127) * 128 + at], 31); const uint32_t a = (c | c << 16) & M, b = (f | uint32_t(f) << 16) & M, m = (a * uint32_t(32 - part) + b * uint32_t(part)) >> 5 & M; c = 0x8000 | m | m >> 16; }
            if (d[x] != uint16_t(c)) { d[x] = uint16_t(c); any = true; }
        }
        if (any) { y0 = std::min(y0, y); y1 = y; }
    }
    return y1 >= y0;
}
// The menu's pose: angles by their sines, lift in 1/256 dots, the size with the zoom in it.
inline CaseBody::Pose poseOf(const GameCaseRaster::Pose &p) {
    CaseBody::Pose q; q.yaw = atan2f(float(p.sinYaw), float(p.cosYaw)); q.tilt = atan2f(float(p.sinTilt), float(p.cosTilt)); q.scale = p.scale / 4096.f; q.y = -p.lift / 256.f * q.scale; q.presence = p.presence / 4096.f; return q;
}
}
