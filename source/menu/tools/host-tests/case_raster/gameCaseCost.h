#pragma once
// Host-only instrumentation for the case rasteriser (tools/host-tests only).
//
// gameCaseRaster.h includes this file when GAME_CASE_COST is defined; the ROM
// never defines it, so every hook below expands to nothing on the console.
// The hooks do three jobs for case_raster_oracle.cpp:
//   - count the rasteriser's work (GC_COST), for the cycle model;
//   - remember which primitive is being drawn (GC_TRI) and, for every
//     textured pixel that is finally written, the exact (u, v) the span used
//     (GC_SAMPLE), so the oracle can compare them with exact perspective;
//   - forget a pixel's sample when anything else overwrites it (GC_WRITE on
//     the frame), so only what is on screen at the end of the frame counts.
#include <cstdint>
#include <cstring>
#include <vector>

namespace GameCaseCost {

enum Counter {
    TriCalls, Scanlines, Spans,
    TexPixels, TexDepthFail, TexEdge, TexBlend,
    SolidPixels, SolidDepthFail, SolidDrawn,
    ShadowRowPixels, ShadowColPrefix, ShadowColPixels, ShadowEdgeSetup,
    MemsetBytes, AlphaRunBytes,
    TexSpans,         // textured spans (per-span texture setup)
    Knots,            // exact perspective evaluations (one reciprocal each)
    SubSpans,         // blend-loop entries (runs between knots)
    TexTriangles,     // textured triangle setups
    CounterCount
};
inline const char *counterName(int c) {
    static const char *n[] = {"TriCalls","Scanlines","Spans","TexPixels","TexDepthFail",
        "TexEdge","TexBlend","SolidPixels","SolidDepthFail","SolidDrawn",
        "ShadowRowPixels","ShadowColPrefix","ShadowColPixels","ShadowEdgeSetup",
        "MemsetBytes","AlphaRunBytes","TexSpans","Knots","SubSpans","TexTriangles"};
    return n[c];
}

struct Tri {
    int x[3], y[3], u[3], v[3], depth[3];
    const uint16_t *texture; int tw, th;
    int shade = -1, shine = 0;       // -1: the hook site did not report it
};
struct State {
    long long counter[CounterCount] = {};
    // The frame being watched: pixel writes into it clear that pixel's sample.
    const uint16_t *frame = nullptr;
    std::vector<Tri> tris;               // this frame's primitives, in draw order
    std::vector<int> sampleTri;          // per pixel: index into tris, -1 = none
    std::vector<int> sampleU, sampleV;   // per pixel: Q16 texel coordinates used
    std::vector<int> shareU, shareV;     // per pixel: 5-bit blend share of the next texel, -1 = none
    long long samplesOutsideFrame = 0;
};
inline State &state() { static State s; return s; }

inline void beginFrame(const uint16_t *frame, int pixels) {
    State &s = state();
    memset(s.counter, 0, sizeof(s.counter));
    s.frame = frame;
    s.tris.clear();
    s.sampleTri.assign(size_t(pixels), -1);
    s.sampleU.assign(size_t(pixels), 0);
    s.sampleV.assign(size_t(pixels), 0);
    s.shareU.assign(size_t(pixels), -1);
    s.shareV.assign(size_t(pixels), -1);
    s.samplesOutsideFrame = 0;
}
template <class P>
inline void triangle(const P &a, const P &b, const P &c, const uint16_t *texture, int tw, int th,
                     int shade = -1, int shine = 0) {
    State &s = state();
    Tri t{};
    const P *p[3] = {&a, &b, &c};
    for (int i = 0; i < 3; ++i) {
        t.x[i] = p[i]->x; t.y[i] = p[i]->y; t.u[i] = p[i]->u; t.v[i] = p[i]->v; t.depth[i] = p[i]->depth;
    }
    t.texture = texture; t.tw = tw; t.th = th; t.shade = shade; t.shine = shine;
    s.tris.push_back(t);
}
inline long pixelIndex(const void *p) {
    // Address arithmetic, not pointer subtraction: the hooks also see the
    // depth buffer and the coverage bytes, which are different arrays.
    State &s = state();
    if (!s.frame) return -1;
    const uintptr_t a = uintptr_t(p), base = uintptr_t(s.frame);
    if (a < base || a >= base + 2 * s.sampleTri.size() || ((a - base) & 1)) return -1;
    return long((a - base) / 2);
}
inline void write(const void *p) {
    const long i = pixelIndex(p);
    if (i >= 0) { State &s = state(); s.sampleTri[size_t(i)] = -1; s.shareU[size_t(i)] = s.shareV[size_t(i)] = -1; }
}
inline void blend(const void *px, int su, int sv) {
    const long i = pixelIndex(px);
    if (i >= 0) { State &s = state(); s.shareU[size_t(i)] = su; s.shareV[size_t(i)] = sv; }
}
inline void sample(const void *px, int u, int v) {
    State &s = state();
    const long i = pixelIndex(px);
    if (i < 0) { ++s.samplesOutsideFrame; return; }
    s.sampleTri[size_t(i)] = int(s.tris.size()) - 1;
    s.sampleU[size_t(i)] = u; s.sampleV[size_t(i)] = v;
}
} // namespace GameCaseCost

#define GC_COST(c, n)                    (GameCaseCost::state().counter[GameCaseCost::c] += (n))
#define GC_READ(p, bytes)                ((void)0)
#define GC_WRITE(p, bytes)               GameCaseCost::write((const void *)(p))
#define GC_REGION(p, bytes, dsBase, name) ((void)0)
#define GC_TRI(...)                      GameCaseCost::triangle(__VA_ARGS__)
#define GC_SAMPLE(px, u, v)              GameCaseCost::sample((const void *)(px), (u), (v))
#define GC_BLEND(px, su, sv)             GameCaseCost::blend((const void *)(px), (su), (sv))
