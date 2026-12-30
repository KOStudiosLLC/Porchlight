#include "topBox.h"
#if NAV_BURST
#include "../gameCaseRaster.h"
#include <algorithm>
#include <cstring>

namespace {
constexpr int Side = 128;
#if TOP_BOX_SOFT
bool layerRoom(); void softWakes();
#endif
// Where the box is in the picture on the screen and in the one that is on its way there: its solid dots row by row, and
// every dot it and its shadow touch (c..., eight-dot columns).
struct Outline { s16 l[GameCaseRaster::Height], r[GameCaseRaster::Height]; int x0, x1, y0, y1, cx0, cx1, cy0, cy1; TopBoxStage stage; } outline[2];
volatile u8 shown = 0;
volatile bool stands = false, coming = false;
u32 comingWith;                    // the commit that brings it
}
__attribute__((target("arm"), optimize("O2"))) void topBoxReady(u32 with, const u8 *alpha, const TopBoxStage &stage) {
    using namespace GameCaseRaster;
    coming = false;
    if (!stage.below || (TOP_BOX_SOFT && stage.amount < 32)) { stands = false; return; }
#if TOP_BOX_SOFT
    if (!layerRoom()) { stands = false; return; }
#endif
    Outline &o = outline[shown ^ 1];
    o.x0 = o.cx0 = Width; o.y0 = o.cy0 = Height; o.x1 = o.y1 = o.cx1 = o.cy1 = 0;
    for (int y = 0; y < Height; ++y) {
        const u8 *a = alpha + y * Width;
        int l, r;
        if (stage.left) { l = stage.left[y]; r = stage.right[y]; }
        else if (y < stage.y0 || y >= stage.y1) l = r = 0;
        else {
            l = stage.x0 & ~3; r = std::min(int(Width), (stage.x1 + 3) & ~3);
            while (l < r && !*reinterpret_cast<const u32 *>(a + l)) l += 4;
            while (r > l && !*reinterpret_cast<const u32 *>(a + r - 4)) r -= 4;
        }
        if (l < r) {
            o.cx0 = std::min(o.cx0, l); o.cx1 = std::max(o.cx1, r); o.cy0 = std::min(o.cy0, y); o.cy1 = y + 1;
            if (stage.solidLeft) { l = stage.solidLeft[y]; r = stage.solidRight[y]; }
            else { while (l < r && a[l] < stage.solid) ++l; while (r > l && a[r - 1] < stage.solid) --r; }
            if (l < r) { o.x0 = std::min(o.x0, l); o.x1 = std::max(o.x1, r); o.y0 = std::min(o.y0, y); o.y1 = y + 1; }
        }
        o.l[y] = l; o.r[y] = r;
    }
    if (o.x0 >= o.x1 || o.x1 - o.x0 > Side + 12 || o.y1 - o.y0 > Side + 12) { stands = false; return; }   // brought closer than the layer holds: topBoxLift
    o.cx0 &= ~7; o.cx1 = std::min(int(Width), (o.cx1 + 7) & ~7);
    o.stage = stage; comingWith = with;
    asm volatile("" ::: "memory");
    coming = true;
#if TOP_BOX_SOFT
    softWakes();
#endif
}
void topBoxUnready() { stands = coming = false; }
static void outlineOut(u32 committed) { if (coming && s32(committed - comingWith) >= 0) { shown ^= 1; coming = false; stands = true; } }
#if defined(HOME_GUEST) && !TOP_BOX_SOFT
// Home has no layer up there for a box to leave on, but it deletes too (navBurst.h), and needs to know where the thing stands.
bool topBoxShape(TopBoxShape &s) {
    if (!stands || coming) return false;
    const Outline &o = outline[shown]; s = {o.l, o.r, o.x0, o.x1, o.y0, o.y1, o.cx0, o.cx1, o.cy0, o.cy1}; return true;
}
void topBoxVBlank(u32 committed) { outlineOut(committed); }
#else
#include "clipFade.h"
#include "topBoxMotion.h"
#include "../stageCompose.h"
#include <calico/arm/common.h>

extern volatile u32 vblankCount;

namespace {
constexpr u32 Block = 6;                                              // of 16 KB: behind 256 x 192 dots of 16 bits
}
#if TOP_BOX_SOFT
#include "topBoxSoft.h"
#else
namespace {
// The layer: 128 x 128 dots, the dot (x, y) of it, Q8, at the screen's first one, and so much of a dot further with each.
vu16 *layerDots() { return reinterpret_cast<vu16 *>(reinterpret_cast<u8 *>(BG_GFX_SUB) + Block * 0x4000); }
void layerForm() { REG_BG2CNT_SUB = BG_BMP_BASE(Block) | BG_BMP16_128x128 | BG_PRIORITY(2); }
void layerAt(int pa, int pd, int x, int y) { REG_BG2PA_SUB = pa; REG_BG2PB_SUB = 0; REG_BG2PC_SUB = 0; REG_BG2PD_SUB = pd; REG_BG2X_SUB = x; REG_BG2Y_SUB = y; }
bool layerIs() { return REG_DISPCNT_SUB & DISPLAY_BG2_ACTIVE; }
void layerOn() { REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE; }
void layerOff() { REG_DISPCNT_SUB &= ~DISPLAY_BG2_ACTIVE; }
constexpr bool layerRoom() { return true; }
void layerNew(const u16 *from) { armCopyMem32(const_cast<u16 *>(layerDots()), from, 128 * 128 * 2); }
}
#endif
namespace {
constexpr int Left = 32, Top = 20, MidX = TopBoxMotion::MidX, MidY = TopBoxMotion::MidY;   // the arena on the screen, and the dot the box shrinks into
enum : u8 { Off, Early, Held, Waits, Runs, Comes, Stands, Ends };
volatile u8 phase = Off;
u32 ticket;
struct Waiting { const u16 *picture = nullptr; int midX, midY, step; bool called = false; } waiting;   // the next one, in the caller's memory
int from, scale, velocity, step;   // step: arena dots a layer dot, Q8
int drop = -1;                     // a folder falls: how far, in sixteenths of a dot; -1: it is a box, and shrinks
int midX, midY;                    // the shrinking point in the layer's picture, Q8
volatile bool out = false, cameBack = false;
u32 outAt;
int pitch() { return std::min(32767, int(int64_t(65536) * from / step / std::max(scale, 1))); }
void show() {
    const int pa = pitch();
    layerAt(pa, pa, midX - (Left + MidX) * pa, midY - (Top + MidY) * pa - std::max(drop, 0) * 16);
}
volatile bool toClip = false; int becomesX = 0, becomesY = 0;      // it goes to the clip that waits; the screen's dot the layer's picture begins with
void off() { layerOff(); phase = Off; toClip = false; }
TopBoxWay way = TopBoxWay::Shrinks; int age = 0, start = 0, goal = 0, lineFrom = 0; bool hurry = false;   // lineFrom: written with the beam on its way down
#if CASE_BODY
// How far it has gone, of 4096, refresh by refresh: with a sheet's edge (topBoxMotion.h) or with the row of keys.
// From `start` to `goal`: 0 its place, 4096 behind the hinge or one place to the right, -4096 to the left. Sent another way, it
// goes from where it is.
using TopBoxMotion::Edge; constexpr u16 Row[] = {0, 636, 1624, 2472, 3178, 3672, 4025, 4096};
constexpr u16 Near[] = {0, 500, 1290, 2040, 2650, 3130, 3500, 3770, 3950, 4055, 4096};   // from the front: a refresh to set off, then ever slower
constexpr int FrontSteps = 10;
int steps() { return way == TopBoxWay::Hinge ? TopBoxMotion::Steps : way == TopBoxWay::Front ? FrontSteps : 7; }
int place() { return start + (goal - start) * (way == TopBoxWay::Hinge ? Edge : way == TopBoxWay::Front ? Near : Row)[age] / 4096; }
int frontX = 128 * 16, frontY = 96 * 16, frontWide = 104 * 16;
#if !TOP_BOX_SOFT
// Its cover becomes the clip's picture on that way: an edge with a little light on it goes over it, as the cover came over the clip (casePlain.h).
struct Becomes { TopBoxClip clip; s16 left[192], right[192]; } becomes;
constexpr int Lit = 24;                                               // Lit: how wide the light is
__attribute__((target("arm"), optimize("O2"))) void becomeStep() {
    vu16 *const layer = layerDots();
    const int rows = becomes.clip.bottom - becomes.clip.top, wide = Side + Lit + rows / 2, was = wide * (age - 2) / (FrontSteps - 2) - Lit, now = wide * (age - 1) / (FrontSteps - 2);
    for (int y = std::max(becomes.clip.top, becomesY); y < std::min(becomes.clip.bottom, becomesY + Side); ++y) {
        const int l = becomes.left[y], r = becomes.right[y]; if (l >= r) continue;
        const int in = y - becomes.clip.top, lean = in >> 1, step = (ClipFadeFront << 12) / (r - l), a = std::max({l, l + was - lean, becomesX}), b = std::min({r, l + now - lean, becomesX + Side});
        const u8 *const from = becomes.clip.picture + (in * 192 / rows) * 256 + (256 - ClipFadeFront) / 2; vu16 *const to = layer + (y - becomesY) * Side - becomesX;
        int at = (a - l) * step;
        for (int x = a; x < b; ++x, at += step) {
            u16 c = becomes.clip.colours[from[at >> 12]] | 0x8000;
            if (const int d = l + now - lean - x; d < Lit && age < FrontSteps) { const int k = std::min(d, Lit - d) / 2; for (int s = 0; s < 15; s += 5) { const int v = c >> s & 31; c += ((31 - v) * k >> 4) << s; } }
            to[x] = c;
        }
    }
}
#endif
int placeOf(TopBoxWay to) { return to == TopBoxWay::Left ? -4096 : 4096; }
// The box at its place(), as the case's own drawing would show it from there (caseMove.h): turned about its
// middle, further off, and leaning back when it comes over the hinge. A layer cannot show its side; it is there for 7 refreshes.
void showPlace() {
    const int at = place(), away = std::abs(at); int sx = 4096, sy = 4096, dx = 0, dy = 0; const int bow = sinLerp(away * 4) * 3 / 4096;
#if !TOP_BOX_SOFT
    if (way == TopBoxWay::Front) {
        // Its front is as wide as the clip and in the middle of the screen, and goes to its place from there.
        const int s = 4096 + int(int64_t((ClipFadeFront * 16 << 12) / frontWide - 4096) * at / 4096), pa = (65536 * 256 / step) * 16 / s;
        const int x = frontX + (128 * 16 - frontX) * at / 4096 - ((frontX - (Left + MidX) * 16) * s >> 12), y = frontY + (96 * 16 - frontY) * at / 4096 - ((frontY - (Top + MidY) * 16) * s >> 12);
        layerAt(pa, pa, midX - (x * pa >> 4), midY - ((y - lineFrom * 16) * pa >> 4));
        return;
    }
#endif
    if (way == TopBoxWay::Hinge) TopBoxMotion::hinge(away, dy, sy, sinLerp, cosLerp);
    else {
        const int side = at < 0 ? -1 : 1, size = (4096 - away / 10) * 1536 / (1536 + (260 * (away * away >> 12) >> 12));
        dx = side * 158 * away / 4096; dy = -bow; sy = size;
        sx = std::max(200, int(cosLerp(-1365 - side * 7100 * away / 4096)) * size / 3956);
    }
    const int pa = std::min(32767, (65536 * 256 / step) * 16 / sx), pd = std::min(32767, (65536 * 256 / step) * 16 / sy);
    layerAt(pa, pd, midX - (Left + MidX + dx) * pa, midY - (Top + MidY + dy - lineFrom) * pd);
}
#endif
void stepNow(int to) { step = to; }
// The case's own way out (gameCaseTick), a step a frame. False: gone.
bool next() {
    if (drop >= 0) { velocity += 62; drop += velocity; return drop < (192 - Top) * 16; }   // the folder's own law (folderPopMotion.h, leaving)
    velocity += -scale * 5 / 32 - velocity * 5 / 8;
    scale = std::max(0, scale + velocity);
    return scale >= 256;                         // no speck of it at the end
}
void run() {
#if CASE_BODY
#if !TOP_BOX_SOFT
    if (way == TopBoxWay::Front && toClip) {                // it waits there until the clip has the screen
        if (!clipFadeComes()) {                                 // which was sent away: so is this, as anything that has no place to go to
            const int s = 4096 + int(int64_t((ClipFadeFront * 16 << 12) / frontWide - 4096) * place() / 4096);
            toClip = false; way = TopBoxWay::Shrinks; from = 4096; scale = s; velocity = 0; show(); return;
        }
        if (age < FrontSteps) { ++age; showPlace(); if (age > 1) becomeStep(); }
        return;
    }
#endif
    if (way != TopBoxWay::Shrinks) { if (++age < steps()) showPlace(); else off(); return; }
#endif
    if (next()) show(); else off();
}
// The box as it is on the screen, onto the layer, and the stage without it: row by row from the top, so that a handler
// that ends with the beam already on its way down stays ahead of it (a row takes a third of a line). Where the layer
// stands comes first. Switched on while line n is drawn, it is seen from line n + 3, and its rows are counted from there and
// not from the top: with n + 1 the box lay two rows too low for one refresh. Where a clip still fades on this layer it is on
// already, and its rows go on from the next line.
int cornerX(const Outline &o) { return (o.x1 - o.x0 > Side ? (o.x0 + o.x1 - Side) / 2 : o.x0) & ~1; }
int cornerY(const Outline &o) { return o.y1 - o.y0 > Side ? (o.y0 + o.y1 - Side) / 2 : o.y0; }
#if TOP_BOX_SOFT
// In Home, too, it is taken from the screen: in the kept picture the menu may be in the middle of the next one, and the box that left had the wallpaper in its upper half.
bool caught = false;
__attribute__((target("arm"), optimize("O2"))) void catches(int x0, int y0) {
    const Outline &o = outline[shown]; softNew = nullptr;
    for (int y = 0; y < Side; ++y) {
        const int sy = y0 + y; const bool in = sy >= 0 && sy < o.y1 && o.l[sy] < o.r[sy]; const int l = in ? std::max(0, o.l[sy] - x0) : 0, r = in ? std::max(l, std::min(Side, o.r[sy] - x0)) : 0;
        u16 *const to = soft->dots + y * Side; memset(to, 0, l * 2); memset(to + r, 0, (Side - r) * 2);
        if (l >= r) continue;
        const int py = Top + sy; const uintptr_t row = topBase + (py >> 6) * 0x8000 + (py & 63) * 128;
        for (int x = Left + x0 + (l & ~1), end = Left + x0 + ((r + 1) & ~1), e; x < end; x = e) e = std::min((x | 63) + 1, end), armCopyMem32(to + x - Left - x0, reinterpret_cast<const void *>(row + (x >> 6) * 0x2000 + (x & 63) * 2), (e - x) * 2);
        if (l & 1) to[l - 1] = 0; if (r & 1) to[r] = 0;
    }
    softMeasured = false; caught = true;
}
bool softBusy() { return phase != Off || stands || coming || softLies || waiting.picture; }
#endif
__attribute__((target("arm"), optimize("O2"))) void begin() {
    [[maybe_unused]] const bool stood = layerIs();   // before the clip's fade is dropped
    if (!toClip) clipFadeDrop();                               // the clip it goes to waits, and has nothing on the layer yet
    const Outline &o = outline[shown];
    const int x0 = cornerX(o), y0 = cornerY(o);
    step = 256; midX = (MidX - x0) * 256; midY = (MidY - y0) * 256;
    from = scale = std::max(1, o.stage.scale); velocity = 0; drop = -1; if (o.stage.falls) { drop = 0; velocity = 38; }
#if CASE_BODY
    if (o.stage.object || o.stage.falls || o.stage.scale != 4096) way = TopBoxWay::Shrinks;
    const bool turns = way != TopBoxWay::Shrinks, any = turns || next(); age = start = 0; goal = placeOf(way);
    const auto shows = [&] { if (turns) { age = 1; showPlace(); } else show(); };
#else
    const bool any = next(); const auto shows = [] { show(); };
#endif
    becomesX = x0 + Left; becomesY = y0 + Top;
    layerForm();
    if (any) shows();
#if TOP_BOX_SOFT
    if (!caught) { catches(x0, y0); }
    caught = false; softReach(Top + std::max(0, o.cy0 - 6), Top + std::min(int(GameCaseRaster::Height), o.cy1 + 6), Left + std::max(0, o.cx0 - 8), Left + std::min(int(GameCaseRaster::Width), o.cx1 + 8));
    phase = any ? Runs : Off; if (any) layerOn(); else layerOff();
#else
    if (const int now = REG_VCOUNT, line = stood ? (now < 192 ? now + 1 : 0) : now < 192 ? now + 3 : now - 260; line > 0) {
#if CASE_BODY
        if (turns) { lineFrom = line; showPlace(); lineFrom = 0; } else
#endif
        {
        const int pa = pitch();
        REG_BG2Y_SUB = midY - (Top + MidY) * pa - std::max(drop, 0) * 16 + line * pa;
        }
    }
    if (any) layerOn();
    vu32 *const layer = reinterpret_cast<vu32 *>(layerDots());
    // A little wider than the box: the picture on the screen can be one step ahead of the outline while it arrives.
    const int c0 = std::max(0, o.cx0 - 8), c1 = std::min(int(GameCaseRaster::Width), o.cx1 + 8), r0 = std::max(0, o.cy0 - 6), r1 = std::min(int(GameCaseRaster::Height), o.cy1 + 6);
    const int x = c0 + Left, dots = c1 - c0;
    for (int sy = std::min(r0, y0), end = std::max(r1, y0 + Side); sy < end; ++sy) {
        if (const int y = sy - y0; any && y >= 0 && y < Side) {
            vu32 *const to = layer + y * (Side / 2);
            int l = 0, r = 0, i = 0; u32 first = ~0u, last = ~0u;   // an edge may fall inside a word: on every second dot only, one that leans gently jumped
            if (sy < o.y1 && o.l[sy] < o.r[sy]) { l = std::max(0, (o.l[sy] - x0) >> 1); r = std::min(Side / 2, (o.r[sy] - x0 + 1) >> 1);
                const int a = o.l[sy] - x0, b = o.r[sy] - x0; if (a > 0 && a & 1) first = 0xFFFF0000; if (b < Side && b & 1) last = 0x0000FFFF; }
            const vu32 *const at = reinterpret_cast<const vu32 *>(BG_GFX_SUB + (Top + sy) * 256 + Left + x0);
            for (; i < l; ++i) to[i] = 0;
            for (; i < r; ++i) to[i] = at[i];
            if (CASE_BODY && l < r) { to[l] = to[l] & first; to[r - 1] = to[r - 1] & last; }
            for (; i < Side / 2; ++i) to[i] = 0;
        }
        if (sy < r0 || sy >= r1) continue;
        u16 *const row = BG_GFX_SUB + (Top + sy) * 256 + x; const u16 *const lit = o.stage.below + sy * 256 + x;
        if (o.stage.amount >= 32) armCopyMem32(row, lit, dots * sizeof(u16));
        else StageCompose::fadeStage(row, nullptr, lit, nullptr, o.stage.theme + sy * 256 + x, o.stage.amount, dots);
    }
    phase = any ? Runs : Off;
    if (!any) layerOff();
#endif
}
}
__attribute__((target("arm"), optimize("O2"))) bool topBoxLift(const u16 *stage, const u8 *alpha, int at, u16 *waits) {
    using namespace GameCaseRaster;
    const bool behind = CASE_BODY && waits && phase == Runs; waiting.picture = nullptr;
    if (!behind) { topBoxDrop(); clipFadeDrop(); }
    if (at < 512 || !layerRoom()) return false;
    int x0 = Width, x1 = 0, y0 = Height, y1 = 0;
    for (int y = 0; y < Height; ++y) {
        const u8 *a = alpha + y * Width;
        const u32 *w = reinterpret_cast<const u32 *>(a);
        int l = 0, r = Width / 4;
        while (l < r && !w[l]) ++l;
        if (l == r) continue;
        while (!w[r - 1]) --r;
        l *= 4; r *= 4;
        while (l < r && a[l] != 31) ++l;
        while (r > l && a[r - 1] != 31) --r;
        if (l == r) continue;
        x0 = std::min(x0, l); x1 = std::max(x1, r); y0 = std::min(y0, y); y1 = y + 1;
    }
    if (x0 >= x1) return false;
    const int size = std::max({x1 - x0, y1 - y0, Side});
    const int step = (size * 256 + Side - 1) / Side;
    u16 line[Side] __attribute__((aligned(4)));
    u32 *to = behind ? reinterpret_cast<u32 *>(waits) : reinterpret_cast<u32 *>(const_cast<u16 *>(layerDots()));
    for (int y = 0; y < Side; ++y) {
        const int sy = y0 + (y * step >> 8);
        if (sy >= y1) { for (int i = 0; i < Side / 2; ++i) *to++ = 0; continue; }
        const u16 *s = stage + (Top + sy) * 256 + Left; const u8 *a = alpha + sy * Width;
        if (step == 256) for (int x = 0, sx = x0; x < Side; ++x, ++sx) line[x] = sx < x1 && a[sx] == 31 ? s[sx] | 0x8000 : 0;
        else for (int x = 0; x < Side; ++x) { const int sx = x0 + (x * step >> 8); line[x] = sx < x1 && a[sx] == 31 ? s[sx] | 0x8000 : 0; }
        for (int i = 0; i < Side / 2; ++i) *to++ = reinterpret_cast<u32 *>(line)[i];
    }
#if TOP_BOX_SOFT
    if (!behind) { softNew = nullptr; softMeasured = false; }
#endif
    if (behind) {
        waiting = {waits, (MidX - x0) * 65536 / step, (MidY - y0) * 65536 / step, step, false};
#if TOP_BOX_SOFT
        softWakes();                                   // the one that leaves may have been the last it had
#endif
        return true;
    }
    stepNow(step); midX = (MidX - x0) * 65536 / step; midY = (MidY - y0) * 65536 / step;
    from = scale = at; velocity = 0; drop = -1;
    phase = Held;
#if TOP_BOX_SOFT
    softWakes();
#endif
    return true;
}
bool topBoxShape(TopBoxShape &s) {
    if (!stands || coming || phase != Off) return false;
    const Outline &o = outline[shown]; s = {o.l, o.r, o.x0, o.x1, o.y0, o.y1, o.cx0, o.cx1, o.cy0, o.cy1}; return true;
}
#if CASE_BODY
bool topBoxTurns(TopBoxWay to);
#endif
bool topBoxEarly(bool objects, TopBoxWay to) {
    const int irq = enterCriticalSection();
#if CASE_BODY
    if (phase == Comes || phase == Stands) { topBoxTurns(to); stands = coming = false; out = true; outAt = vblankCount; leaveCriticalSection(irq); return true; }
#endif
#if TOP_BOX_SOFT
    const bool goes = soft && softRuns && stands && phase == Off && (objects || !outline[shown].stage.object); if (goes) caught = false;
#else
    const bool goes = stands && phase == Off && (objects || !outline[shown].stage.object);
#endif
    if (goes) { phase = Early; way = to; stands = coming = false; out = true; outAt = vblankCount; }
    leaveCriticalSection(irq);
    return goes;
}
bool topBoxToClip(const TopBoxClip &c) {
#if CASE_BODY && !TOP_BOX_SOFT
    if (!stands || coming || phase != Off || outline[shown].stage.object || outline[shown].stage.falls || outline[shown].stage.scale != 4096) return false;
    // A row more all round: the paper's soft edge, whose dots are no row's own (caseBody.h, row).
    becomes.clip = c; becomes.clip.top = std::max(0, c.top - 1); becomes.clip.bottom = std::min(192, c.bottom + 1);
    for (int y = becomes.clip.top; y < becomes.clip.bottom; ++y) {
        int l = 256, r = 0;
        for (int i = std::max(c.top, y - 1); i < std::min(c.bottom, y + 2); ++i) if (c.left[i] < c.right[i]) { l = std::min(l, int(c.left[i])); r = std::max(r, int(c.right[i])); }
        becomes.left[y] = l; becomes.right[y] = r;
    }
    const int irq = enterCriticalSection();
    const bool goes = stands && !coming && phase == Off;
    if (goes) { phase = Early; way = TopBoxWay::Front; toClip = true; stands = false; out = true; outAt = vblankCount; }
    leaveCriticalSection(irq);
    return goes;
#else
    return false;
#endif
}
#if TOP_BOX_SOFT
void topBoxCatch() { if (phase == Early && !caught) catches(cornerX(outline[shown]), cornerY(outline[shown])); }
bool topBoxHolds() { return phase != Off && phase != Ends; }
#endif
bool topBoxIsClip() { return phase == Runs && way == TopBoxWay::Front && toClip && age >= FrontSteps; }
bool topBoxOut() { return out; }
bool topBoxOutLong() { return out && vblankCount - outAt > 40; }
bool topBoxDue() { return phase == Early; }
void topBoxTake() { out = false; }
void topBoxBack() { const int irq = enterCriticalSection(); if (out) { off(); out = false; cameBack = true; } leaveCriticalSection(irq); }
bool topBoxCameBack() { const bool was = cameBack; cameBack = false; return was; }
void topBoxGo(u32 after, TopBoxWay to) {
    if (phase != Held) return;
#if CASE_BODY
    goal = placeOf(to);
#endif
#if TOP_BOX_SOFT
    softReach(Top, Top + GameCaseRaster::Height, Left, Left + GameCaseRaster::Width);      // wherever it stood
#endif
    way = CASE_BODY && scale == 4096 ? to : TopBoxWay::Shrinks; age = start = 0; ticket = after; phase = Waits;
}
#if CASE_BODY
void comesIn(TopBoxWay from) { way = from; start = placeOf(from); goal = age = 0; hurry = false; phase = Comes; }
TopBoxWay waitingFrom;
void topBoxCome(TopBoxWay from) {
    const int irq = enterCriticalSection();
    if (phase == Held) comesIn(from);
    else if (waiting.picture) { waitingFrom = from; waiting.called = true; asm volatile("" ::: "memory"); }
    leaveCriticalSection(irq);
}
// The one that leaves is out of sight, or as good as: the next takes the layer in this blank.
__attribute__((target("arm"), optimize("O2"))) void waitingComes() {
    clipFadeDrop();                              // the clip it takes the place of
    layerNew(waiting.picture);
    step = waiting.step; midX = waiting.midX; midY = waiting.midY; from = scale = 4096; velocity = 0; drop = -1; waiting.picture = nullptr; waiting.called = false; comesIn(waitingFrom);
}
void topBoxHurry() { hurry = true; }
void topBoxFrontIs(int x, int y, int wide) { frontX = x; frontY = y; frontWide = std::max(16, wide); }
bool topBoxComes() { return phase == Comes || phase == Stands || (waiting.picture && waiting.called); }
bool topBoxLanded() { return phase == Stands; }
void topBoxEnds(u32 with) { if (phase == Stands) { ticket = with; phase = Ends; } }
bool topBoxTurns(TopBoxWay to) {
    const int irq = enterCriticalSection(); const bool there = phase == Comes || phase == Stands; waiting.picture = nullptr; waiting.called = false;
    if (there) {
        const int at = place();
        if (way != TopBoxWay::Hinge) { if (to == TopBoxWay::Hinge) to = at > 512 ? TopBoxWay::Right : at < -512 ? TopBoxWay::Left : to; }
        else if (at > 200) to = way;                           // half-way up the hinge there is no way aside: back down
        start = at; way = to; goal = placeOf(to); age = 0; hurry = false;
        phase = Runs;
    }
    leaveCriticalSection(irq); return there;
}
#else
void topBoxCome(TopBoxWay) {}
void topBoxHurry() {}
bool topBoxComes() { return false; }
bool topBoxLanded() { return false; }
void topBoxEnds(u32) {}
bool topBoxTurns(TopBoxWay) { return false; }
#endif
void topBoxDrop() {
    const int irq = enterCriticalSection(); waiting.picture = nullptr; waiting.called = false;
    if (phase) off();
    if (out) { out = false; cameBack = true; }
    leaveCriticalSection(irq);
}
bool topBoxBusy() { return phase != Off; }
bool topBoxTakes() { return phase == Off || (CASE_BODY && phase == Runs); }
void topBoxVBlank(u32 committed) {
    outlineOut(committed);
    if (phase == Early && outAt != vblankCount) { if (!TOP_BOX_SOFT) begin(); return; }   // the last blank ended too late for it
#if CASE_BODY
    if (waiting.called && waiting.picture && (phase == Off || (phase == Runs && way != TopBoxWay::Shrinks && age >= steps() - 2))) waitingComes();
#endif
    if (phase < Waits) return;
#if CASE_BODY
    if (phase == Ends) { if (s32(committed - ticket) >= 0) off(); return; }   // the stage has it from this refresh on
    if (phase == Stands) return;
    if (phase == Comes) {
        if (!age) layerForm();
        age = std::min(steps(), age + (hurry ? 2 : 1)); showPlace(); layerOn();
        if (age == steps()) phase = Stands;
        return;
    }
#endif
    if (phase == Waits) {
        if (s32(committed - ticket) < 0) return;    // the picture below still has the box
        layerForm();
    }
    run();
    if (phase == Waits) { layerOn(); phase = Runs; }
}
#if TOP_BOX_SOFT
namespace { void softBegins() { if (phase == Early) begin(); } }
void topBoxVBlankLast() {}                                  // the thread does it, right after the handler
#else
void topBoxVBlankLast() {
    if (phase != Early || (REG_VCOUNT < 192 && REG_VCOUNT > 10)) return;   // a late handler: the next blank
    begin();
}
#endif
#endif
#endif
