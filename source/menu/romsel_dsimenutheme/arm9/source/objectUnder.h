#pragma once
// AN OBJECT WHOSE SHADOW GOES STRAIGHT ONTO THE STAGE. The object (the folder, the plaque, Home's waiting game) is painted into the arena as
// always, but alone: backdrop and shadow are laid on the stage itself (stageUnder.h), and the object over them. The
// shadow is then no longer written into the arena, read back and mixed, and nothing is done for dots that stay as they are.
// The same law, curves and grain as StageShadow::behind(), so a picture painted the other way can follow or go before.
#include "stageUnder.h"
// The switch is OBJECT_UNDER (objectUnderSwitch.h).

#if OBJECT_UNDER
namespace ObjectUnder {
using StageGround::Rect;
constexpr int Left = StageCompose::StageColumn, Height = StageShadow::Height, Across = StageShadow::Width, Wide = StageUnder::Width;
struct Stage { uint16_t *first; const uint16_t *back, *colours; };   // column 0 of the stage's first row, on the screen and in the backdrop
struct Kept {
    uint32_t nodes[StageUnder::Nodes][StageUnder::Words]; StageUnder::Kept under; StageCompose::Covered covered;
    // The stage holds a picture made the other way (or nothing of ours): all it can have touched is `r`, of the arena.
    void begin(const Rect &r) {
        under.light = &nodes[0][0]; under.valid = false;
        for (int y = 0; y < Height; ++y) { const bool in = y >= r.y0 && y < r.y1 && r.x0 < r.x1; covered.x0[y] = int16_t(in ? r.x0 : Across); covered.x1[y] = int16_t(in ? r.x1 : 0); }
    }
    // What the stage holds of the object and its shadow, in the arena's columns.
    Rect touched() const {
        Rect r; r.x0 = Across; r.x1 = 0; r.y0 = Height; r.y1 = 0;
        for (int y = 0; y < Height; ++y) if (covered.x0[y] < covered.x1[y]) { r.x0 = std::min<int>(r.x0, covered.x0[y]); r.x1 = std::max<int>(r.x1, covered.x1[y]); r.y0 = std::min(r.y0, y); r.y1 = y + 1; }
        return r;
    }
};
// For a scene that knows whole dots and shadow only: the edge is one or the other. To be asked before the shadow lies
// under it, for then the edge has the shadow's black in it.
inline void firm(uint8_t *alpha, const Rect &body) {
    for (int y = body.y0; y < body.y1; ++y) for (uint8_t *a = alpha + y * Across + body.x0, *const end = a + (body.x1 - body.x0); a < end; ++a) *a = *a < 16 ? 0 : 31;
}
// The object lies alone in the arena, inside `body`. `solid`: what a dot of its inside has just now, so that a thinner one is its edge; 0: it fades, and only its outermost dot is. Returns what is to be sent: rows of the stage, columns of the screen.
GAME_CASE_ARM __attribute__((noinline)) inline Rect draw(const Stage &stage, const uint16_t *pixels, const uint8_t *alpha, const Rect &body, const StageShadow::Law &law, int solid, Kept &kept) {
    StageShadow::Shape &s = StageShadow::Outline; StageShadow::outlineOf(alpha, body, s); const int y0 = s.y0, y1 = s.y1;
    const bool hollow = StageShadow::gaps(alpha, s);
    int16_t in[Height], out[Height];                           // the object without its edge: there the stage gets the bare backdrop under it. None: a row that is all edge, or has gaps
    for (int y = y0; y < y1; ++y) {
        in[y] = out[y] = 0; if (s.x0[y] >= s.x1[y]) continue;
        s.x0[y] = int16_t(s.x0[y] + Left); s.x1[y] = int16_t(s.x1[y] + Left);
        if (!(hollow && StageShadow::net.hollow[y])) {
            // The edge is its outermost dot; with `solid`, all up to the first solid one: where it leans gently that is a long
            // row of thin dots, and with the bare backdrop under them they stood as a pale line in the shadow.
            const uint8_t *const al = alpha + y * Across - Left; int l = s.x0[y], r = s.x1[y];
            do ++l; while (l < r && al[l - 1] < solid && al[l] < solid);
            do --r; while (r > l && al[r] < solid && al[r - 1] < solid);
            if (l < r) { in[y] = int16_t(l); out[y] = int16_t(r); }
        }
    }
    if (hollow) std::memset(StageShadow::net.hollow + y0, 0, size_t(y1 - y0));
    StageUnder::Target to{stage.first, nullptr, stage.back, nullptr, Left, &kept.covered}; to.clip0 = Left; to.clip1 = Left + Across;
    const StageUnder::Hole hole{y0, y1, in, out};
    StageUnder::lay(to, &s, 1, law, &hole, y0 < y1 ? 1 : 0, kept.under);
    for (int y = y0; y < y1; ++y) {
        const int a = s.x0[y], b = s.x1[y]; if (a >= b) continue;
        uint16_t *const d = stage.first + y * Wide; const uint16_t *const back = stage.back + y * Wide, *const src = pixels + y * Across - Left; const uint8_t *const al = alpha + y * Across - Left;
        // Its edges can be soft and have the shadow under them; the rest has the bare backdrop under it, or an
        // object that is still see-through would show pieces of its shadow. Where it leaves a gap, the gap has shadow.
        const int l = in[y], r = out[y];
        if (l >= r) { StageCompose::composePixels(d, nullptr, d, nullptr, src, al, a, b, stage.colours); continue; }
        StageCompose::composePixels(d, nullptr, d, nullptr, src, al, a, l, stage.colours);
        StageCompose::composeRow(d, nullptr, back, nullptr, src, al, l, r, stage.colours);
        StageCompose::composePixels(d, nullptr, d, nullptr, src, al, r, b, stage.colours);
    }
    Rect r; r.x0 = to.colFirst; r.x1 = to.colEnd; r.y0 = to.rowFirst; r.y1 = to.rowLast + 1; return r;
}
}
#endif
