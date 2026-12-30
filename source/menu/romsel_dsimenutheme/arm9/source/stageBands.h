#pragma once
// Whole faces, a few rows at a time, straight onto the stage.
//
// The arena way draws the scene into 88 KB of main memory (picture, coverage, depth), then reads it all back to lay it
// on the stage. The console spends more time waiting for that memory than drawing. Here the same faces come down the
// screen together and straight into the stage's own rows, a band of a few rows at a time; only the coverage of those
// few rows is kept beside them, for the edges. Each face is one shape with a left and a right side, not two triangles,
// so a row of it is one run and not two.
#include "gameCaseInteriorRaster.h"
#include "stageCompose.h"
#include "stageShadow.h"
#include "stageUnder.h"
#ifndef STAGE_BANDS
#define STAGE_BANDS STAGE_OVERHAUL   // 0: through the arena, as before
#endif
#ifndef STAGE_BAND_ROWS
#define STAGE_BAND_ROWS 4
#endif
namespace StageBands {
using namespace GameCaseRaster;
using GameCaseInteriorRaster::Face; using GameCaseInteriorRaster::Scene;
constexpr int Rows = STAGE_BAND_ROWS, Held = 2, All = Rows + Held;   // the row above a band and the one below it are its edges' neighbours
template <int N> struct Band { static constexpr int Stride = N; uint16_t *pixels; uint8_t *alpha; uint16_t *depth; };   // the picture's row y at y * Stride; coverage and depth as the whole arena's: y * Width

// A soft streak of light across a picture (stageTurnLight.h), a row at a time.
struct Streak { int mid, step, wide, scale; uint8_t much[33]; };
GAME_CASE_ARM inline bool startStreak(const Point (&p)[4], int centre, int lean, int half, int peak, int row, Streak &s) {
    if (centre + half + std::abs(lean) < 0 || centre - half - std::abs(lean) > 127) return false;
    auto along = [](const Point &a, const Point &b, int u, int &x, int &y) {
        const Divisor by(int64_t(a.depth) * (127 - u) + int64_t(b.depth) * u);
        x = a.x + int(by(int64_t(b.x - a.x) * b.depth * u)); y = a.y + int(by(int64_t(b.y - a.y) * b.depth * u));
    };
    int tx, ty, bx, by, ex, ey;
    along(p[0], p[1], centre + lean, tx, ty); along(p[3], p[2], centre - lean, bx, by); along(p[0], p[1], centre + lean + half, ex, ey);
    s.wide = std::abs(ex - tx); if (s.wide < 128 || by - ty < 256) return false;
    s.step = int(divide(int64_t(bx - tx) * 65536, by - ty));   // Q8 px a row, Q8 over
    s.mid = tx * 256 + int(int64_t(s.step) * (row * 256 + 128 - ty) >> 8);
    s.scale = int(divide(int64_t(32) * 65536, s.wide));
    for (int i = 0; i <= 32; ++i) { const int t = 32 - i; s.much[i] = uint8_t((t * t * (96 - 2 * t) * peak + 16384) >> 15); }
    return true;
}
GAME_CASE_ARM inline void streakRow(const Streak &s, uint16_t *row, int x0, int x1) {
    const int mid = s.mid >> 8;
    x0 = std::max(x0, (mid - s.wide + 127) >> 8); x1 = std::min(x1, (mid + s.wide + 127) >> 8);
    for (int x = x0; x < x1; ++x) {
        const uint32_t a = s.much[(std::abs(x * 256 + 128 - mid) * s.scale) >> 16]; if (!a) continue;
        const uint16_t c = row[x]; const uint32_t m = (((c | uint32_t(c) << 16) & 0x03E07C1F) * (32 - a) + 0x03E07C1Fu * a) >> 5 & 0x03E07C1F;
        row[x] = uint16_t(0x8000 | m | m >> 16);
    }
}

// A picture on a face: what its rows need beyond a plain one's.
struct Print {
    unsigned char weight[96]; const uint32_t *lanes; PerspectivePlanes plane; bool perspective;
    int affineU, affineV, ux, uy, vx, vy;                   // without perspective: Q16 texels at the first row's x = 0, and a pixel's and a row's step
    int lowU, low; unsigned uInner, vInner, factor; uint8_t mode, streaks; uint16_t edge; int tw; const uint16_t *texture;
    Streak streak[2];
};
struct Side { int x, dx, end; int8_t at, left; };          // 1/65536 px, a row's step, the row it ends at; the corner it comes from
struct Panel {
    const Point *p; Side side[2]; int y, end, top;
    int ax, ay, az, depthX, depthY; int64_t deepX, deepY;    // the depth over the face
    uint16_t solid; int8_t print; uint8_t narrow;            // narrow: its depths fit 32 bits all over
};
GAME_CASE_ARM inline bool sideTo(Side &s, const Point *p, int y, int turn) {   // the side's next stretch that reaches row y
    while (s.left > 0) {
        const Point &a = p[s.at], &b = p[(s.at + turn) & 3]; s.at = int8_t((s.at + turn) & 3); --s.left;
        const int end = (b.y + 127) >> 8;
        if (end <= y || b.y <= a.y) continue;
        const int64_t slope = edgeSlope(a, b); s.dx = edgeStep(slope); s.x = edgeAt(a, slope, y); s.end = end;
        return true;
    }
    return false;
}
struct Pictures { static constexpr int Max = 40; Print print[Max]; int count = 0; };
GAME_CASE_ARM inline bool startPanel(const Face &f, const Scene &scene, bool deep, Panel &q, Pictures &prints) {
    const Point *p = f.p; int t = 0, low = p[0].y, high = p[0].y;
    for (int i = 1; i < 4; ++i) { if (p[i].y < low) { low = p[i].y; t = i; } high = std::max(high, p[i].y); }
    q.p = p; q.y = q.top = std::max(0, (low + 127) >> 8); q.end = std::min(Height, (high + 127) >> 8);
    if (q.y >= q.end) return false;
    q.side[0].at = q.side[1].at = int8_t(t); q.side[0].left = q.side[1].left = 4;
    if (!sideTo(q.side[0], p, q.y, 3) || !sideTo(q.side[1], p, q.y, 1)) return false;
    q.print = -1; q.solid = f.texture ? 0 : light(f.solid, f.shade, 0);
    if (!deep && !f.texture) return true;
    // The face is flat: any three of its corners give its planes. The larger half's give them best.
    Point a = p[0], b = p[1], c = p[2];
    auto areaOf = [](const Point &a, const Point &b, const Point &c) { return int64_t(b.x - a.x) * (c.y - a.y) - int64_t(b.y - a.y) * (c.x - a.x); };
    int64_t area = areaOf(a, b, c); const int64_t other = areaOf(p[0], p[2], p[3]);
    if (other > area) { b = p[2]; c = p[3]; area = other; }
    if (area <= 0) return false;
    const Divisor byArea(area);
    const int64_t bx = int64_t(b.x) - a.x, by = int64_t(b.y) - a.y, cx = int64_t(c.x) - a.x, cy = int64_t(c.y) - a.y;
    q.ax = a.x; q.ay = a.y; q.az = a.depth;
    q.deepX = byArea(((int64_t(b.depth) - a.depth) * cy - (int64_t(c.depth) - a.depth) * by) * 65536);
    q.deepY = byArea((bx * (int64_t(c.depth) - a.depth) - cx * (int64_t(b.depth) - a.depth)) * 65536);
    constexpr int64_t Most = int64_t(1) << 30;
    q.narrow = q.deepX >= -Most && q.deepX <= Most && q.deepY >= -Most && q.deepY <= Most && std::abs(a.x) <= 1 << 24 && std::abs(a.y) <= 1 << 24;
    if (q.narrow) {
        q.depthX = int(q.deepX); q.depthY = int(q.deepY);
        int left = p[0].x, right = p[0].x; for (int i = 1; i < 4; ++i) { left = std::min(left, p[i].x); right = std::max(right, p[i].x); }
        const int colMin = std::max(0, ((left + 127) >> 8) - 1), colMax = std::min(Width, ((right + 127) >> 8) + 1);
        int64_t lo = INT64_MAX, hi = INT64_MIN;
        for (int corner = 0; corner < 4; ++corner) {
            const int64_t d = int64_t(a.depth) * 256 + (int64_t(q.depthX) * ((corner & 1 ? colMax : colMin) * 256 + 128 - a.x) + int64_t(q.depthY) * ((corner & 2 ? q.end - 1 : q.top) * 256 + 128 - a.y)) / 256;
            lo = std::min(lo, d); hi = std::max(hi, d);
        }
        q.narrow = lo >= 2 && hi <= 0xFFFFFF - 2;
    }
    if (!f.texture) return true;
    if (prints.count == Pictures::Max) return false;
    q.print = int8_t(prints.count); Print &r = prints.print[prints.count++];
    int narrow = 0; r.texture = f.texture; r.tw = f.tw;
    if (f.tw == 128 && Scene::narrowOn) if (const uint16_t *copy = narrowFor(f.texture)) {
        const int wide = (std::abs(p[1].x - p[0].x) + std::abs(p[2].x - p[3].x)) / 2;
        while (narrow < NarrowLevels && (wide * Scene::NarrowFrom >> 8) < (128 * 256 >> narrow)) ++narrow;
        if (narrow) r.texture = copy;
    }
    if (narrow) for (Point *e : {&a, &b, &c}) e->u = (e->u >> narrow) + (narrowColumn(narrow) << 16);
    const int64_t bu = int64_t(b.u) - a.u, cu = int64_t(c.u) - a.u, bv = int64_t(b.v) - a.v, cv = int64_t(c.v) - a.v;
    const int64_t ux = byArea((bu * cy - cu * by) * 256), uy = byArea((bx * cu - cx * bu) * 256);
    const int64_t vx = byArea((bv * cy - cv * by) * 256), vy = byArea((bx * cv - cx * bv) * 256);
    auto weights = [&](unsigned char *w, int64_t x, int64_t y) {
        const int64_t foot = (x < 0 ? -x : x) + (y < 0 ? -y : y);
        const int scale = int(foot ? std::min<int64_t>(int64_t(1) << 20, divide(int64_t(32) << 20, foot)) : int64_t(1) << 20);
        for (int i = 0; i < 32; ++i) w[i] = (unsigned char)std::clamp(16 + int((int64_t(i) * 2048 + 1024 - 32768) * scale >> 20), 0, 32);
    };
    weights(r.weight, ux, uy); weights(r.weight + 32, vx, vy);
    if constexpr (GAME_CASE_COLUMNS) shadedWeights(r.weight, unsigned(f.shade));
    r.perspective = perspectivePlanes(a, b, c, area, q.deepX, q.top, r.plane);
    if (!r.perspective) {
        r.ux = int(ux); r.uy = int(uy); r.vx = int(vx); r.vy = int(vy); const int dx = 128 - a.x, dy = q.top * 256 + 128 - a.y;
        r.affineU = int(unsigned(a.u) + unsigned((ux * dx + uy * dy) >> 8)); r.affineV = int(unsigned(a.v) + unsigned((vx * dx + vy * dy) >> 8));   // (a sliver's steps are huge)
    }
    r.lanes = nullptr; r.factor = unsigned(f.shade); r.mode = f.shade == 32 ? 0 : 1; r.edge = light(rgb(4, 4, 5), f.shade, 0);
    const int margin = r.perspective ? 256 : 0;
    r.low = 65536 + margin; r.uInner = unsigned(std::max(0, ((f.tw - 2) << 16 >> narrow) - 2 * margin)); r.vInner = unsigned(std::max(0, ((f.th - 2) << 16) - 2 * margin));
    r.lowU = narrow ? (narrowColumn(narrow) << 16) + (65536 >> narrow) + margin : r.low;
    r.streaks = 0;
    if (scene.living && f.tw == 128 && !deep) {
        const int turned = f.texture == scene.sleeveFront ? scene.pose.sinYaw : -scene.pose.sinYaw, centre = 64 + (turned + 420) * 300 / 4096;
        if (startStreak(f.p, centre, 22, 30, 8, q.top, r.streak[r.streaks])) ++r.streaks;
        if (startStreak(f.p, centre - 38, 22, 12, 4, q.top, r.streak[r.streaks])) ++r.streaks;
    }
    return true;
}
GAME_CASE_ARM inline void printRow(Panel &q, Print &r, SpanJob &job, TexSpan &ts, int y, int depth) {
    const int x0 = job.x0, x1 = job.x1;
    if (r.perspective) {
        const PerspectivePlanes &plane = r.plane;
        const int shift = plane.shift, k0 = x0 >> shift, n = ((x1 - 1) >> shift) + 1 - k0, xk = k0 << shift;
        uint32_t zk = uint32_t(depth) + uint32_t(int32_t(q.deepX)) * uint32_t(xk - x0);
        uint32_t uk = plane.u + uint32_t(plane.uY) * uint32_t(y - q.top) + uint32_t(plane.uX) * uint32_t(xk);
        uint32_t vk = plane.v + uint32_t(plane.vY) * uint32_t(y - q.top) + uint32_t(plane.vX) * uint32_t(xk);
        const uint32_t zStep = uint32_t(int32_t(q.deepX)) << shift, uStep = uint32_t(plane.uX) << shift, vStep = uint32_t(plane.vX) << shift;
        ts.base = xk; ts.shift = shift; ts.len = 1 << shift; ts.count = n;
        int u, v, u1, v1; exactTexel(knotDepth(zk), int32_t(uk), int32_t(vk), u, v);
        TexPiece *piece = ts.piece;
        for (int k = n; k; --k, ++piece) {
            zk += zStep; uk += uStep; vk += vStep;
            exactTexel(k == 1 ? knotDepth(zk) : zk, int32_t(uk), int32_t(vk), u1, v1);
            piece->u = u; piece->du = (u1 - u) >> shift; piece->v = v; piece->dv = (v1 - v) >> shift;
            u = u1; v = v1;
        }
    } else {
        ts.base = x0; ts.shift = 31; ts.len = Width; ts.count = 1;
        const unsigned down = unsigned(y - q.top), along = unsigned(x0);   // (far outside the picture these pass 32 bits and come back)
        ts.piece[0] = {int(unsigned(r.affineU) + unsigned(r.uy) * down + unsigned(r.ux) * along), r.ux, int(unsigned(r.affineV) + unsigned(r.vy) * down + unsigned(r.vx) * along), r.vx};
    }
    // The moulded ring stands at a run's two ends (gameCaseRaster.h, triangle()).
    int xa = x0;
    {
        const int j = ts.index(x0), k = x0 - ts.start(j);
        const TexPiece *p = &ts.piece[j];
        int u = p->u + p->du * k, v = p->v + p->dv * k, left = ts.len - k;
        while (xa < x1 && (unsigned(u - r.lowU) >= r.uInner || unsigned(v - r.low) >= r.vInner)) {
            ++xa;
            if (--left) { u += p->du; v += p->dv; } else { ++p; u = p->u; v = p->v; left = ts.len; }
        }
    }
    int xb = x1;
    while (xb > xa && (unsigned(ts.uAt(xb - 1) - r.lowU) >= r.uInner || unsigned(ts.vAt(xb - 1) - r.low) >= r.vInner)) --xb;
    job.xa = xa; job.xb = xb;
    job.texture = r.texture; job.weight = r.weight; job.uv = &ts; job.lanes = r.lanes; job.tw = r.tw; job.mode = r.mode; job.factor = r.factor; job.ambient = 0; job.edgeColor = r.edge;
}
// A face's rows up to (not with) `to`. True when it has no more.
template <int Stride> GAME_CASE_HOT inline bool drawPanel(Panel &q, Pictures &prints, const Band<Stride> &band, int to) {
    const int end = std::min(q.end, to); SpanJob job;
    // A row's knots: seldom more than two dozen, and those fit on the stack (464 bytes of the data memory); a face so steep that it needs more has the main memory's.
    constexpr int Few = 28; alignas(TexSpan) unsigned char few[sizeof(TexSpan) - (TexSpan::MaxPieces - Few) * sizeof(TexPiece)];
    TexSpan &ts = q.print < 0 || !prints.print[q.print].perspective || (Width >> prints.print[q.print].plane.shift) + 2 <= Few ? *reinterpret_cast<TexSpan *>(few) : spanTexture();
    job.row = 0; job.depthBuffer = nullptr; job.texture = nullptr; job.solidColor = q.solid;
    Print *const r = q.print < 0 ? nullptr : &prints.print[q.print];
    const bool deep = band.depth || r;
    for (; q.y < end; ++q.y) {
        const int y = q.y;
        if (y >= q.side[0].end && !sideTo(q.side[0], q.p, y, 3)) return true;
        if (y >= q.side[1].end && !sideTo(q.side[1], q.p, y, 1)) return true;
        int lx = q.side[0].x, rx = q.side[1].x; q.side[0].x += q.side[0].dx; q.side[1].x += q.side[1].dx;
        const int x0 = std::max(0, edgePixel(lx)), x1 = std::min(Width, edgePixel(rx));
        if (x0 < x1) {
            job.pixels = band.pixels + y * Stride; job.alpha = band.alpha + y * Width; if (band.depth) job.depthBuffer = band.depth + y * Width;
            job.x0 = job.xa = x0; job.x1 = job.xb = x1;
            const int64_t depth = !deep ? 0 : q.narrow
                ? int64_t(q.az) * 256 + (int64_t(q.depthX) * (x0 * 256 + 128 - q.ax) + int64_t(q.depthY) * (y * 256 + 128 - q.ay)) / 256
                : int64_t(q.az) * 256 + (q.deepX * (int64_t(x0) * 256 + 128 - q.ax) + q.deepY * (int64_t(y) * 256 + 128 - q.ay)) / 256;
            if (r) printRow(q, *r, job, ts, y, int(depth));
            if (!deep || q.narrow) drawSpan<int32_t>(job, int32_t(depth), deep ? q.depthX : 0);
            else drawSpan<int64_t>(job, depth, q.deepX);
            if (r) for (int i = 0; i < r->streaks; ++i) streakRow(r->streak[i], job.pixels, job.xa, job.xb);
        }
        if (r) for (int i = 0; i < r->streaks; ++i) r->streak[i].mid += r->streak[i].step;
    }
    return q.y >= q.end;
}

// The edges (stageEdges.h), each on its way down the screen.
struct Trail { StageEdges::Walker w; int16_t n, end; int8_t by; bool steep; };
struct Trails {
    static constexpr int Max = 640;
    StageShadow::Shape *ends = nullptr;   // when wanted: from where to where the body is solid on every row, before a face is drawn
    GAME_CASE_ARM void end(const Point &a, const Point &b) {   // an outline's edge: the face is on its right hand
        const bool rising = b.y < a.y; const Point &p = rising ? b : a, &q = rising ? a : b;
        const int first = std::max(0, (p.y + 127) >> 8), last = std::min(Height, (q.y + 127) >> 8); if (first >= last) return;
        const int64_t slope = edgeSlope(p, q); const int step = edgeStep(slope); int at = edgeAt(p, slope, first);
        for (int y = first; y < last; ++y, at += step) {
            const int x = std::clamp(edgePixel(at), 0, Width);
            if (rising) ends->x0[y] = std::min<int16_t>(ends->x0[y], int16_t(x)); else ends->x1[y] = std::max<int16_t>(ends->x1[y], int16_t(x));
        }
        ends->y0 = std::min(ends->y0, first); ends->y1 = std::max(ends->y1, last);
    }
    Trail trail[Max]; int16_t next[Max], live[Max]; int16_t head[Height + 1]; int count, liveCount;
    void clear() { count = liveCount = 0; memset(head, 0xFF, sizeof head); }
    GAME_CASE_ARM void add(const Point &a, const Point &b, int own, int other, const StageEdges::Plane *plane) {
        if (other == StageEdges::Outline && ends) end(a, b);
        if (count == Max) return;
        Trail &t = trail[count]; if (!StageEdges::start(a, b, own, other, plane, t.w, t.steep)) return;
        t.n = int16_t(t.w.first); t.end = int16_t(t.w.last); t.by = 1;
        if (!t.steep && t.w.slope < 0) { t.w.at += t.w.slope * (t.end - 1 - t.n); t.w.slope = -t.w.slope; const int16_t n = t.n; t.n = int16_t(t.end - 1); t.end = int16_t(n - 1); t.by = -1; }
        const int row = t.steep ? t.n : std::max(0, t.w.at >> 16);
        if (row >= Height) return;
        next[count] = head[row]; head[row] = int16_t(count++);
    }
};
template <class Id> GAME_CASE_ARM inline void enlist(Id *live, int &count, int id) {   // kept in the order they are to be laid down
    int at = count++; while (at && live[at - 1] > id) { live[at] = live[at - 1]; --at; } live[at] = Id(id);
}
template <bool Deep, class To> GAME_CASE_ARM inline void layTrails(Trails &ts, const To &to, int y0, int y1) {
    for (int y = y0; y < y1 && y < Height; ++y) for (int i = ts.head[y]; i >= 0; i = ts.next[i]) enlist(ts.live, ts.liveCount, i);
    int kept = 0;
    for (int k = 0; k < ts.liveCount; ++k) {
        const int id = ts.live[k]; Trail &t = ts.trail[id]; int n = t.n, at = t.w.at; const int slope = t.w.slope;
        if (t.steep) { const int end = std::min<int>(t.end, y1); for (; n < end; ++n, at += slope) StageEdges::step<true, Deep>(t.w, n, at, n * To::Stride, n * Width, to); }
        else for (; n != t.end && (at >> 16) < y1; n += t.by, at += slope) if ((at >> 16) >= y0) StageEdges::step<false, Deep>(t.w, n, at, n, n, to);
        t.n = int16_t(n); t.w.at = at;
        if (n != t.end) ts.live[kept++] = int16_t(id);
    }
    ts.liveCount = kept;
}

struct Work { Panel panel[Scene::Capacity]; Pictures prints; Trails trails; int16_t next[Scene::Capacity], live[Scene::Capacity], head[Height + 1]; uint64_t keys[Scene::Capacity]; };
#if STAGE_BANDS
static_assert(sizeof(Work) <= GameCaseInteriorRaster::DrawingRoom && alignof(Work) <= 32);
GAME_CASE_ARM inline Work &work() { return *reinterpret_cast<Work *>(GameCaseInteriorRaster::drawingRoom()); }   // draw() sets all of it before it reads any
#else
inline Work &work() { static Work w; return w; }
#endif

// The scene, a band after the other from its top. `on` is where it goes: open(y, x0, x1) makes a row ready, close(y,
// coverage) finishes it.
template <bool Deep, class On> GAME_CASE_ARM inline void draw(Scene &scene, On &on) {
    if (!GameCaseInteriorRaster::drawingRoom()) return;
    Work &w = work(); const int count = scene.count; if (!count) return;
    int left = Width, right = 0, top = Height, bottom = 0;
    for (int i = 0; i < count; ++i) for (const Point &p : scene.faces[i].p) {
        left = std::min(left, p.x >> 8); right = std::max(right, p.x >> 8); top = std::min(top, p.y >> 8); bottom = std::max(bottom, p.y >> 8);
    }
    left = std::max(0, left - 2) & ~3; right = std::min(Width, (right + 6) & ~3); top = std::max(0, top - 2); bottom = std::min(Height, bottom + 3);
    if (left >= right || top >= bottom) return;
    for (int i = 0; i < count; ++i) w.keys[i] = (uint64_t(int64_t(INT32_MAX) - scene.faces[i].depth) << 16) | (uint64_t(unsigned(scene.faces[i].order) & 255) << 8) | unsigned(i);
    std::sort(w.keys, w.keys + count);
    memset(w.head, 0xFF, sizeof w.head); w.prints.count = 0; int liveCount = 0;
    for (int k = 0; k < count; ++k) {
        const Face &f = scene.faces[w.keys[k] & 255]; const int low = std::min({f.p[0].y, f.p[1].y, f.p[2].y, f.p[3].y}), row = std::max(0, (low + 127) >> 8);
        if (row >= Height || !startPanel(f, scene, Deep, w.panel[k], w.prints)) continue;
        w.next[k] = w.head[row]; w.head[row] = int16_t(k);
    }
    w.trails.clear(); w.trails.ends = on.ends(); scene.edges(w.trails, Deep);
    on.begin();
    // The band's coverage on the stack: in the regular menu that is the 16 KB data memory, where a byte costs one step. In the
    // main memory the cache lost it from band to band, and every word of it then went out alone. (1.1 KB, in a way that ends
    // well above the deepest the arena's reaches from the same place. The depths, twice that, stay where they were.)
    alignas(32) uint8_t alpha[All * Width]; alignas(32) static uint16_t depth[Deep ? All * Width : 4];
    memset(alpha, 0, sizeof alpha); memset(depth, 0, sizeof depth);
    const int wide = right - left; int fresh = top;   // the first row whose faces have not been enlisted
    on.open(top, left, right);
    for (int y0 = top; y0 < bottom; y0 += Rows) {
        const intptr_t back = intptr_t(y0 - 1) * Width; const int to = std::min(Height, y0 + Rows + 1);
        const Band<On::Stride> band{on.pixels, reinterpret_cast<uint8_t *>(uintptr_t(alpha) - back), Deep ? reinterpret_cast<uint16_t *>(uintptr_t(depth) - back * 2) : nullptr};   // rows counted as on the screen
        if (y0 != top) for (int r = Held; r < All; ++r) { memset(alpha + r * Width + left, 0, size_t(wide)); if (Deep) memset(depth + r * Width + left, 0, size_t(wide) * 2); }
        for (int y = y0 + 1; y < to; ++y) on.open(y, left, right);
        for (; fresh < to; ++fresh) for (int i = w.head[fresh]; i >= 0; i = w.next[i]) enlist(w.live, liveCount, i);
        int kept = 0;
        for (int k = 0; k < liveCount; ++k) { const int id = w.live[k]; if (!drawPanel(w.panel[id], w.prints, band, to)) w.live[kept++] = int16_t(id); }
        liveCount = kept;
        const int done = std::min(bottom, y0 + Rows);
        if (StageEdges::on) layTrails<Deep>(w.trails, band, y0, done);
        for (int y = y0; y < done; ++y) on.close(y, band.alpha + y * Width);
        for (int r = 0; r < Held; ++r) {
            memcpy(alpha + r * Width + left, alpha + (r + Rows) * Width + left, size_t(wide));
            if (Deep) memcpy(depth + r * Width + left, depth + (r + Rows) * Width + left, size_t(wide) * 2);
        }
    }
}

// The piece in hand with a depth buffer, or by the order of its faces alone, as the closed case.
#ifndef STAGE_HAND_DEEP
#define STAGE_HAND_DEEP false
#endif
// Straight onto the stage, in two passes: first what is behind the body, its shadow included (stageUnder.h), then the
// faces a few rows at a time: a solid pixel is in place as soon as it is drawn, an outline's is laid over what is behind it
// by its share when its row is done.
struct Hidden { static inline int16_t x0[Height], x1[Height]; };   // each row's columns with nothing behind to be seen (begin())
#ifdef STAGE_EDGES_SWITCH
inline long beyond = 0;
#endif
struct Stage {
    static constexpr int Stride = StageCompose::ScreenWidth, Origin = StageCompose::StageColumn;
    uint16_t *pixels;             // the stage's arena corner
    uint16_t *second; const uint16_t *back0, *back1; const uint16_t *colours; StageCompose::Covered &cov;
    StageUnder::Kept &kept;                                 // its strengths are asked for under the body's edges: it must have room for them
    StageShadow::Law law{};
    const StageUnder::Ground *ground = nullptr;             // (stageUnder.h) another law beyond the case
    int16_t *solidLeft = nullptr, *solidRight = nullptr;    // when wanted: each row's fully covered columns
    int backStride = Stride; bool over = false;             // (stageUnder.h, Target)
    int rowFirst = Height, rowLast = -1, colFirst = Width, colEnd = 0;   // what is to be sent, in the arena's columns
    GAME_CASE_ARM StageShadow::Shape *ends() {
        auto &o = StageShadow::Outline; o.clear(); for (int y = 0; y < Height; ++y) { o.x0[y] = Width; o.x1[y] = 0; }
        return &o;
    }
    GAME_CASE_ARM __attribute__((noinline)) void begin() {
        auto &o = StageShadow::Outline; for (int y = o.y0; y < o.y1; ++y) if (o.x0[y] < o.x1[y]) { o.x0[y] += Origin; o.x1[y] += Origin; }   // the screen's columns
        StageUnder::Target to{pixels - Origin, second ? second - Origin : nullptr, back0 - Origin, second ? back1 - Origin : nullptr, Origin, &cov}; to.backStride = backStride; to.over = over; to.clip0 = Origin; to.clip1 = Origin + Width; to.ground = ground;
        // Where the body hides all that is behind it: inside its outline on the row above and the row below as well, and a dot in
        // from it. A flat edge lets something through for many dots inside the outline, and they need the shadow's strength.
        for (int y = o.y0; y < o.y1; ++y) {
            int x0 = 1, x1 = 0;
            if (y > o.y0 && y + 1 < o.y1) { x0 = std::max({o.x0[y - 1], o.x0[y], o.x0[y + 1]}) + 1; x1 = std::min({o.x1[y - 1], o.x1[y], o.x1[y + 1]}) - 1; }
            Hidden::x0[y] = int16_t(x0 < x1 ? x0 : 0); Hidden::x1[y] = int16_t(x0 < x1 ? x1 : 0);
        }
        const StageUnder::Hole hole{o.y0, o.y1, Hidden::x0, Hidden::x1}; StageUnder::lay(to, &o, 1, law, &hole, 1, kept);
        rowFirst = to.rowFirst; rowLast = to.rowLast; colFirst = to.colFirst - Origin; colEnd = to.colEnd - Origin;
        if (solidLeft) { memset(solidLeft, 0, Height * 2); memset(solidRight, 0, Height * 2); }
    }
    GAME_CASE_ARM void open(int y, int x0, int x1) { touchLines(pixels + y * Stride + x0, x1 - x0); }
    GAME_CASE_ARM void close(int y, const uint8_t *alpha) {
        // The body stands within [b0, b1): a dot an edge cuts has its neighbour, across that edge, inside the outline.
        const auto &o = StageShadow::Outline; int b0 = Origin + Width, b1 = 0;
        for (int q = std::max(y - 1, o.y0), e = std::min(y + 2, o.y1); q < e; ++q) if (o.x0[q] < o.x1[q]) { b0 = std::min<int>(b0, o.x0[q]); b1 = std::max<int>(b1, o.x1[q]); }
        b0 = std::max(0, b0 - Origin - 1); b1 = std::min(Width, b1 - Origin + 1);
#ifdef STAGE_EDGES_SWITCH
        { int l, r; StageCompose::rowCoverage(alpha, l, r); if (l < r && (l < b0 || r > b1)) { ++beyond; } }   // the lab: nothing of it stands beyond
#endif
        // Nothing was laid down in the whole groups of eight between its outermost edges; a dot it leaves open there (the
        // end of a bowed sheet) gets what is behind it now, as dark as beside it.
        int h0 = 0, h1 = 0; if (y >= o.y0 && y < o.y1) { h0 = ((Hidden::x0[y] + 7) & ~7) - Origin; h1 = (Hidden::x1[y] & ~7) - Origin; }
        if (h0 < h1) { if (b0 >= b1) { b0 = h0; b1 = h1; } else { b0 = std::min(b0, h0); b1 = std::max(b1, h1); } }
        if (b0 >= b1) return;
        if (solidLeft) {
            int l = b0, r = b1; while (l < r && alpha[l] != 31) ++l; while (r > l && alpha[r - 1] != 31) --r;
            solidLeft[y] = int16_t(l < r ? l : 0); solidRight[y] = int16_t(l < r ? r : 0);
        }
        uint16_t *const d = pixels + y * Stride, *const e = second ? second + y * Stride : nullptr; const uint16_t *const b = back0 + y * backStride, *const c = second ? back1 + y * backStride : nullptr;
        const uint8_t *const s = reinterpret_cast<const uint8_t *>(kept.strength) + y * Stride + Origin;
        for (int x = b0; x < b1; ++x) {
            if (!(x & 3) && !e && !colours) {                  // four solid ones are in place already
                while (x + 4 <= b1 && *reinterpret_cast<const StageCompose::CoverageWord *>(alpha + x) == 0x1F1F1F1Fu) x += 4;
                if (x >= b1) break;
            }
            const int a = alpha[x]; if (a == 31 && !e && !colours) continue;
            if (!a) {
                if (x < h0 || x >= h1) continue;
                const int by = s[h0 - 1]; d[x] = by ? StageShadow::darker(b[x], by) : b[x]; if (e) e[x] = by ? StageShadow::darker(c[x], by) : c[x];
                continue;
            }
            const uint16_t p = colours ? StageCompose::mapped(d[x], colours) : d[x]; const int dark = a != 31 ? s[x] : 0;
            if (e) e[x] = StageCompose::over(p, a, dark ? StageShadow::darker(c[x], dark) : c[x]);
            d[x] = StageCompose::over(p, a, dark ? StageShadow::darker(b[x], dark) : b[x]);
        }
    }
};
}
