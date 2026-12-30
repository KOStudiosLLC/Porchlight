#pragma once
// HOW A GAME THAT WAITS BEHIND HOME ENDS: the top screen from the A on the question to the moment the console may
// restart. Two scenes, one clock (60 a second), drawn with the parts the stage already has: the held game's card
// (navObjectMotion.h heldBody/heldPicture), the real cartridge, the case with its tray (gameCaseItem.h), and the card of
// every start with its movement (graphics/launchCardFace.h, launchCardMotion.h).
//
// Each thing does what that thing would do. The slot between the screens is where a started game's cartridge goes in and becomes the
// game; so a closed game's picture is sucked into it, and its cartridge comes out. Never both at once (the owner, 26 Dec 2026).
//
//   Close    the first beats are navPull.h's: the picture is pulled in, the slot swallows it and throws the cartridge out, higher than its
//            place; it hangs there while the game's own case comes in open from the side, falls into its seat, the lid shuts, and the
//            closed case comes forward and stands there
//   Switch   a Close up to the throw, for the game is closed: picture in, gulp, cartridge out. Where a Close has its case coming, the cartridge
//            flies on out past the side; then the new game's comes in from the side its tile is on, to the middle, and starts as every
//            game does from the hand: it comes to the player, stands for half a second, draws back, dives, clicks in
//   alone    a start with no game waiting any more (Home stayed after a Close): the Switch's second half. The new cartridge
//            comes in from the side to the middle, or is in the player's hand, and starts from there
//   tile     the same without a clip: its tile leaves the row (homeGuest/homeTile.h), turns on its way up and is the card, as in the menu
//   film     the same with a clip on the upper screen: the start as the menu has it (graphics/launchCard.cpp), refresh for refresh. The
//            clip shrinks into the place of the label, the light goes down over it. Until it dives it can be called back (`back`)
//
// HOW IT KEEPS PACE. Painting one of these things takes a console 30 to 150 ms, moving a painted one a few. So every
// pose is painted once, by a worker that has only the time the menu's thread leaves over (Show::work), and kept as a
// Shot; a frame of the scene is laid straight on the stage from the shots (compose): the nearest pose, moved and sized
// to where the thing is on that very frame. A pose that is not there yet costs a coarser turn, never a slower frame;
// only what the scene cannot be told without holds its clock, and that at beats where nothing moves (Show::limit).
//
// Pure: no platform calls.
#include "gameCaseItem.h"
#include "gameCartridgeLaunch.h"
#include "navObjectMotion.h"
#include "navThings.h"
#include "graphics/launchCardFace.h"
#include "graphics/launchCardMotion.h"
#include "navPullTables.h"
#include "graphics/topBoxMotion.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace NavEnding {
using GameCaseRaster::Pose; using GameCaseRaster::Width; using GameCaseRaster::Height; using GameCaseInteriorRaster::Scene;
constexpr int One = 4096, Pixels = Width * Height, FacePixels = 128 * 128;
enum class Kind { Close, Switch };
struct Art {
    const uint16_t *photo = nullptr;                                    // 256 x 192, null without one
    const uint16_t *clip = nullptr;                                     // 256 x 192, the picture of the clip that is up
    bool tile = false;                                                  // no clip: the game's tile leaves the row, and is the card
    const uint16_t *card = nullptr, *next = nullptr;                    // 128 x 128: a scan of the whole front, or
    bool cardSticker = false, nextSticker = false;                      // only what is printed on the sticker (the icon of its file)
    const uint16_t *sleeve = nullptr, *booklet = nullptr, *plastic = nullptr;   // front, back, spine; front, back; tray
    bool dark = false;                                                            // the stage is, where a card stands
    bool frontOnly = false;                                                       // of the sleeve: a cover picture was all there is
};
// The beats, frames after A.
// The new one from S::Go on: refresh `f - S::Go` of a start from the hand.
namespace S { constexpr int Come = 52, Beside = 72, Go = 80, Alone = 102, Leave = Go + LaunchCardMotion::Go - LaunchCardMotion::FlyFrom, Dive = Leave + LaunchCardMotion::Back + 1,
    Seated = Leave + LaunchCardMotion::Back + LaunchCardMotion::Dive + 1 + LaunchCardMotion::Press, End = Seated + 8; }
namespace C { constexpr int Home = 94, Swing = 98, Shut = 114, Still = 134, End = 154; }                                    // the case by its own clock, from the cartridge in its seat
// A Close, refreshes after A: the slot shuts on the picture, crouches, throws; the cartridge is at its highest, falls, lands; then the case, half as fast again as its clock.
namespace P { constexpr int Shuts = 30, Pushed = 47, Spits = 53, Top = 62, Falls = 65, Lands = 78, Shut = Lands + (C::Shut - C::Home) * 2 / 3, Still = Lands + (C::Still - C::Home + 1) * 2 / 3, End = Lands + (C::End - C::Home) * 2 / 3;
    constexpr int caseAt(int f) { return C::Home + ((std::max(f, Lands) - Lands) * 3 + 1) / 2; } }
// A Switch goes on from the throw: the old cartridge is out past the side, the new one comes when it is gone, and is in the middle after `Way`.
// Bare: with nothing to throw out the slot is down by then, and it comes at once.
namespace Chain { constexpr int Gone = P::Top + 16, Comes = P::Top + 15, Way = 16, Bare = P::Shuts + 15; }
// The sounds on the beats (homeSoundCue's numbers): the menu's own air and whoosh, and the scene's five (tools/endings).
// A cue is heard one to two frames after it is given, so each is given a frame early.
enum : unsigned { Air = 7, Whoosh = 10, Down = 14, Release, PullIn, Swallow, Spit,
    GoesIn = 21 + NavThings::SlotIn, Clicks = 21 + NavThings::SlotLatch, Seats = 21 + NavThings::GameLands, Lid = 21 + NavThings::CaseShuts };   // the menu's own
struct Cue { int frame; unsigned sound; };
constexpr Cue SwitchCues[] = {{S::Come, Whoosh}, {S::Go, Air}, {S::Dive - 1, GoesIn}, {S::Seated - 1, Clicks}};
constexpr Cue CloseCues[] = {{1, PullIn}, {P::Shuts, Swallow}, {P::Spits - 1, Spit}, {P::Lands - 1, Seats}, {P::Lands - 1, Seats}, {P::Shut - 2, Lid}};   // the seat: twice at once, as loud as it was heard
struct Cues { const Cue *first, *last; const Cue *begin() const { return first; } const Cue *end() const { return last; } };
constexpr Cues cuesOf(Kind k, bool asMenu = false) { return k == Kind::Switch ? Cues{std::begin(SwitchCues) + 2 * asMenu, std::end(SwitchCues)} : Cues{std::begin(CloseCues), std::end(CloseCues)}; }   // asMenu: it comes in without the scene's air
constexpr int TrayTilt = 1664, Seat = 101 * 256, Pressed = 105 * 256, HandZoom = 3760, HandScale = 4096 * 240 / 100 * HandZoom / 4096;

inline int ease(int f, int a, int b) { return GameCartridgeLaunch::ease(f, a, b); }
inline int out(int f, int a, int b) { const int64_t t = One - std::clamp((f - a) * One / (b - a), 0, One); return One - int(t * t / One * t / One); }
inline int in(int f, int a, int b) { const int64_t t = std::clamp((f - a) * One / (b - a), 0, One); return int(t * t / One); }
inline int mix(int a, int b, int q) { return a + int(int64_t(b - a) * q / One); }

struct Place { int x = 0, y = 0, scale = 0, yaw = 0, tilt = -300, lift = GameCaseRaster::RestLift, presence = One; };   // x, y Q8 px

inline int hinge(int f) { return f < C::Swing ? One : One - (in(f, C::Swing, C::Shut) + ease(f, C::Swing, C::Shut)) / 2; }

// One painted pose. `row`: for each row of the body its first dot, the dot after its last, and whether it has gaps.
struct Shot {
    uint16_t *dots = nullptr; uint8_t *soft = nullptr;                  // the body, 0 where it has no dot; its shadow's strength
    struct Row { uint8_t from, to, gaps, spare; } *row = nullptr;
    int x0 = 0, y0 = 0, w = 0, h = 0, sx0 = 0, sy0 = 0, sw = 0, sh = 0; // both boxes, in the arena
    int cx = 0, cy = 0; int64_t size = 1;                               // its middle (Q8) and how large it was seen
    bool wall = false;                                                  // its shadow goes with it, else it stays on the floor
    volatile uint8_t state = 0;                                         // 0 not painted, 1 ready, 2 no memory for it, 3 given back
};
struct Layer {
    const Shot *shot; int x, y;                                         // where its middle goes, arena Q8
    int ratio = One, shade = One, light = 32, last = 172;               // size, the shadow's presence, its light, the row it ends above
    int print = 0;                                                      // its dots were written again: another number, another picture
    int wide = 0;                                                       // its width's own size: it is turned away; 0: as `ratio`
    bool operator==(const Layer &o) const { return shot == o.shot && x == o.x && y == o.y && ratio == o.ratio && shade == o.shade && light == o.light && last == o.last && print == o.print && wide == o.wide; }
};
// The stage of the top screen: Home's picture of it, the backdrop behind it, and what the last frame laid there.
struct Stage {
    uint16_t *screen = nullptr; const uint16_t *back = nullptr, *rest = nullptr;   // 256 x 192; `rest` for the rows below the stage
    static constexpr int Most = 6;
    struct Box { int x0, x1, y0, y1, sx0, sx1, sy0, sy1; };             // a layer's body and its shadow, arena
    Layer was[Most]; Box box[Most]; int count = 0; bool fresh = true;
    static constexpr int Left = 32, Top = 20;
    alignas(4) uint16_t bar[Top * 256];                                 // the bar above the stage as it was; on a word, as copyRow wants it
    struct Row { int16_t from, to; } bits[192];                          // where tiles of the last frame lie
    const uint16_t *flip = nullptr;                                      // a pull on the screen below (navPull.h): 256 x 192, and row Y of the stage is its row 191 - Y
    int hx0 = 0, hx1 = 0, hy0 = 0, hy1 = 0;                              // for the next frame only: what is laid here afterwards hides all there is, so no backdrop first
    void begin() { count = 0; fresh = true; std::memcpy(bar, screen, sizeof(bar)); for (Row &r : bits) r = {256, 0}; }   // the first frame lays the whole stage down
};
struct Sent { int x0 = 256, y0 = 192, x1 = 0, y1 = 0; };

// The console's cache takes a line in on a read, not on a write: dots written one by one into a line it does not hold
// each go out to the slow memory alone. So a stretch is read once before it is painted.
inline void fetch(const uint16_t *from, const uint16_t *to) { for (const volatile uint16_t *p = from; p < to; p += 16) (void)*p; if (from < to) (void)*static_cast<const volatile uint16_t *>(to - 1); }
// One frame, row by row, and of each row only what a thing that moved covers now or covered before: the backdrop, the
// shadows (the darker of two, never their sum), the bodies in order.
// `over`: what else is drawn into a row before it goes to the screen, over dots st.bits asks for; never read back from there.
struct Over { void *with; void (*row)(void *with, uint16_t *line, int y); };
// The library's copy goes word by word here, and to the screen's memory that took a quarter of the throw.
struct alignas(4) Eight { uint32_t w[8]; } __attribute__((may_alias));
__attribute__((noinline)) GAME_CASE_ARM inline void copyRow(uint16_t *to, const uint16_t *from, int n) {      // both on the same foot of a word
    if (n <= 0) return; if (uintptr_t(to) & 2) *to++ = *from++, --n;
    for (; n >= 16; n -= 16, to += 16, from += 16) *reinterpret_cast<Eight *>(to) = *reinterpret_cast<const Eight *>(from);
    for (; n >= 2; n -= 2, to += 2, from += 2) *reinterpret_cast<uint32_t *>(to) = *reinterpret_cast<const uint32_t *>(from);
    if (n) *to = *from;
}
#ifndef ROW_MARK
#define ROW_MARK(part)         // the bench: what each part of a row costs
#endif
GAME_CASE_ARM inline Sent compose(Stage &st, const Layer *layers, int count, const Over *over = nullptr) {
    constexpr int Most = Stage::Most, L = Stage::Left; constexpr uint32_t M = 0x03E07C1F;
    struct Go { int64_t u, v, su, sv; int step, rows, down; bool plain, moved; } go[Most]; Stage::Box box[Most];
    const int n = std::min(count, Most);
    for (int i = 0; i < n; ++i) {
        const Layer &l = layers[i]; const Shot &s = *l.shot; Go &g = go[i]; Stage::Box &b = box[i];
        const int ratio = std::max(256, l.ratio), across = l.wide ? std::max(256, l.wide) : ratio; g.plain = ratio > One - 7 && ratio < One + 7 && across == ratio;
        if (g.plain) {
            const int dx = (l.x - s.cx + 128) >> 8, dy = (l.y - s.cy + 128) >> 8;
            b.x0 = s.x0 + dx; b.x1 = b.x0 + s.w; b.y0 = s.y0 + dy; b.y1 = b.y0 + s.h; b.sx0 = s.sx0 + dx; b.sx1 = b.sx0 + s.sw; g.step = g.rows = 65536;
            g.u = int64_t(-b.x0) * 65536; g.v = int64_t(-b.y0) * 65536; g.su = int64_t(-b.sx0) * 65536;
            b.sy0 = s.sy0 + dy; b.sy1 = b.sy0 + s.sh; g.sv = int64_t(-b.sy0) * 65536;
        } else {
            g.step = int(int64_t(65536) * One / across); g.rows = int(int64_t(65536) * One / ratio);
            auto at = [&](int to, int from, int mid, int size) { return (to + int(int64_t(from * 256 - mid) * size / One)) >> 8; };
            b.x0 = at(l.x, s.x0, s.cx, across); b.x1 = at(l.x, s.x0 + s.w, s.cx, across) + 1; b.y0 = at(l.y, s.y0, s.cy, ratio); b.y1 = at(l.y, s.y0 + s.h, s.cy, ratio) + 1;
            b.sx0 = at(l.x, s.sx0, s.cx, across); b.sx1 = at(l.x, s.sx0 + s.sw, s.cx, across) + 1;
            auto back = [&](int to, int from, int mid, int step) { return ((int64_t(128 - to) * step) >> 8) + int64_t(mid) * 256 - int64_t(from) * 65536; };
            g.u = back(l.x, s.x0, s.cx, g.step); g.v = back(l.y, s.y0, s.cy, g.rows); g.su = back(l.x, s.sx0, s.cx, g.step);
            b.sy0 = at(l.y, s.sy0, s.cy, ratio); b.sy1 = at(l.y, s.sy0 + s.sh, s.cy, ratio) + 1; g.sv = back(l.y, s.sy0, s.cy, g.rows);
        }
        g.down = g.rows; if (!s.wall) { b.sy0 = s.sy0; b.sy1 = s.sy0 + s.sh; g.sv = int64_t(-s.sy0) * 65536; g.down = 65536; }
        b.y1 = std::min(b.y1, l.last); b.y0 = std::max(b.y0, -Stage::Top); b.sy0 = std::max(b.sy0, -Stage::Top); b.sy1 = std::min(b.sy1, l.last); b.x0 = std::max(b.x0, -L); b.x1 = std::min(b.x1, 256 - L);
        b.sx0 = std::max(b.sx0, -L); b.sx1 = std::min(b.sx1, 256 - L);
        if (!s.soft || l.shade <= 0) b.sx1 = b.sx0;
        g.moved = true; for (int k = 0; k < st.count; ++k) if (st.was[k] == l) g.moved = false;
    }
    // What of the last frame does not stand as it stood. (Its shots may be given back by now: their boxes are enough.)
    Stage::Box gone[Most]; int left = 0;
    for (int k = 0; k < st.count; ++k) { bool stands = false; for (int i = 0; i < n; ++i) stands |= st.was[k] == layers[i]; if (!stands) gone[left++] = st.box[k]; }
    Sent sent;
    alignas(4) uint16_t line[256]; alignas(4) uint8_t dark[256];
    for (int Y = 0; Y < 192; ++Y) {
        const int y = Y - Stage::Top; int lo = st.bits[Y].from, hi = st.bits[Y].to; st.bits[Y] = {256, 0};
        auto also = [&](int a, int b) { if (a < b) { lo = std::min(lo, a + L); hi = std::max(hi, b + L); } };
        if (st.fresh && y >= 0 && y < Height) also(0, Width);
        for (int k = 0; k < left; ++k) { const Stage::Box &b = gone[k]; if (y >= b.y0 && y < b.y1) also(b.x0, b.x1); if (y >= b.sy0 && y < b.sy1) also(b.sx0, b.sx1); }
        struct Span { int a, b; const uint16_t *src; bool gaps; } span[Most];
        for (int i = 0; i < n; ++i) {
            const Go &g = go[i]; const Stage::Box &b = box[i]; const Shot &s = *layers[i].shot; span[i] = {0, 0, nullptr, true};
            if (g.moved && y >= b.sy0 && y < b.sy1) also(b.sx0, b.sx1);
            if (y < b.y0 || y >= b.y1) continue;
            const int v = int((g.v + int64_t(y) * g.rows) >> 16); if (v < 0 || v >= s.h) continue;
            const Shot::Row &r = s.row[v]; if (r.from >= r.to) continue;
            int from, to;
            if (g.plain) { from = int(-(g.u >> 16)) + r.from; to = int(-(g.u >> 16)) + r.to; }
            else { const int u = int(g.u) - g.step + 1; from = (r.from * 65536 - u) / g.step; to = (r.to * 65536 - u) / g.step; }
            from = std::max(from, b.x0); to = std::min(to, b.x1); if (from >= to) continue;
            span[i] = {from + L, to + L, s.dots + v * s.w, r.gaps != 0};
            if (g.moved) also(from, to);
        }
        lo = std::max(0, lo) & ~1; hi = std::min(256, hi + 1) & ~1;
        if (lo >= hi) continue;
        // A row with nothing on it: the backdrop straight to the screen.
        bool bare = !over; for (int i = 0; i < n && bare; ++i) bare = span[i].a >= span[i].b && (y < box[i].sy0 || y >= box[i].sy1);
        if (bare) {
            const uint16_t *const back = (y < 0 ? st.bar : y < Height ? st.back : st.rest) + Y * 256; uint16_t *const to = st.screen + Y * 256;
            const bool hides = Y >= st.hy0 && Y < st.hy1 && st.hx0 < hi && st.hx1 > lo; const int a = hides ? std::max(lo, st.hx0) : hi, b = hides ? std::min(hi, st.hx1) : hi;
            copyRow(to + lo, back + lo, a - lo); copyRow(to + b, back + b, hi - b);
            sent.x0 = std::min(sent.x0, lo); sent.x1 = std::max(sent.x1, hi); sent.y0 = std::min(sent.y0, Y); sent.y1 = Y + 1; continue;
        }
        ROW_MARK(0); fetch(line + lo, line + hi);
        // The backdrop and what is dark on it, but not where one whole body hides them.
        int hideA = hi, hideB = hi;
        for (int i = 0; i < n; ++i) if (!span[i].gaps) { const int a = (std::max(span[i].a, lo) + 1) & ~1, b = std::min(span[i].b, hi) & ~1; if (b - a > hideB - hideA) hideA = a, hideB = b; }
        const uint16_t *const back = (y < 0 ? st.bar : y < Height ? st.back : st.rest) + Y * 256;
        copyRow(line + lo, back + lo, hideA - lo);
        copyRow(line + hideB, back + hideB, hi - hideB);
        ROW_MARK(1); int da = 256, db = 0;
        int shadows = 0; for (int i = 0; i < n; ++i) shadows += y >= box[i].sy0 && y < box[i].sy1 && box[i].sx0 < box[i].sx1;
        for (int i = 0; shadows && i < n; ++i) {
            const Go &g = go[i]; const Stage::Box &b = box[i]; const Shot &s = *layers[i].shot;
            if (y < b.sy0 || y >= b.sy1) continue;
            const int a = std::max(b.sx0 + L, lo), e = std::min(b.sx1 + L, hi); if (a >= e) continue;
            if (shadows > 1 && da >= db) { std::memset(dark + (lo & ~3), 0, size_t(hi - (lo & ~3))); }
            if (shadows > 1) da = std::min(da, a), db = std::max(db, e);
            const int v = int((g.sv + int64_t(y) * g.down) >> 16); if (v < 0 || v >= s.sh) continue;
            const uint8_t *from = s.soft + v * s.sw; const int shade = layers[i].shade, step = g.step;
            const int part[2][2] = {{a, std::min(e, hideA)}, {std::max(a, hideB), e}};
            for (const auto &q : part) {
                int u = int(g.su + int64_t(q[0] - L) * step);
                if (shadows == 1) {                                     // nothing to compare with: straight into the row
                    for (int x = q[0]; x < q[1]; ++x, u += step) { const unsigned at = unsigned(u >> 16); if (at >= unsigned(s.sw)) continue; const uint32_t d = uint32_t(from[at]) * uint32_t(shade) / uint32_t(One); if (d) { const uint32_t c = line[x], m = ((c | c << 16) & M) * (32 - d) >> 5 & M; line[x] = uint16_t(0x8000 | m | m >> 16); } }
                    continue;
                }
                for (int x = q[0]; x < q[1]; ++x, u += step) { const int at = u >> 16; if (unsigned(at) >= unsigned(s.sw)) continue; const int d = from[at] * shade / One; if (d > dark[x]) dark[x] = uint8_t(d); }
            }
        }
        for (int x = da; x < db; ++x) if (x == hideA && x < hideB) x = hideB - 1; else if (const int d = dark[x]) { const uint32_t c = line[x], m = ((c | c << 16) & M) * uint32_t(32 - d) >> 5 & M; line[x] = uint16_t(0x8000 | m | m >> 16); }
        ROW_MARK(2);
        for (int i = 0; i < n; ++i) {
            const Span &p = span[i]; const int a = std::max(p.a, lo), b = std::min(p.b, hi); if (a >= b) continue;
            const Go &g = go[i]; const uint32_t light = uint32_t(layers[i].light);
            if (g.plain) {
                const uint16_t *src = p.src + (a - L + int(g.u >> 16)); const int w = b - a;
                if (!p.gaps) std::memcpy(line + a, src, size_t(w) * 2);
                else for (int x = 0; x < w; ++x) if (src[x]) line[a + x] = src[x];
            } else {
                const int step = g.step; int u = int(g.u + int64_t(a - L) * step);
                if (light >= 32 && !p.gaps) for (int x = a; x < b; ++x, u += step) line[x] = p.src[u >> 16];
                else if (light >= 32) for (int x = a; x < b; ++x, u += step) { const uint16_t c = p.src[u >> 16]; if (c) line[x] = c; }
                else for (int x = a; x < b; ++x, u += step) if (const uint32_t c = p.src[u >> 16]) { const uint32_t m = ((c | c << 16) & M) * light >> 5 & M; line[x] = uint16_t(0x8000 | m | m >> 16); }
            }
        }
        ROW_MARK(3); if (over) over->row(over->with, line, Y);
        copyRow(st.screen + Y * 256 + lo, line + lo, hi - lo);
        sent.x0 = std::min(sent.x0, lo); sent.x1 = std::max(sent.x1, hi); sent.y0 = std::min(sent.y0, Y); sent.y1 = Y + 1; ROW_MARK(6);
    }
    for (int i = 0; i < n; ++i) { st.was[i] = layers[i]; st.box[i] = box[i]; }
    st.count = n; st.fresh = false;
    st.hx1 = st.hy1 = 0; return sent;
}

#ifndef ENDING_MARK
#define ENDING_MARK(part)      // test images: what each part of a frame cost
#endif
// What only decides, once a refresh or once a pose, and touches no dots: for size.
#define SCENE_DECIDES __attribute__((cold))
// The scene: what is painted, in which order, and what stands where on each frame.
template <class Trig> struct Show {
    const Trig &trig; Scene &scene; uint16_t *px; uint8_t *al;          // the arena, the worker's alone while the scene plays
    void *(*take)(size_t); void (*give)(void *);
    Kind kind = Kind::Close; Art art; int side = 1; bool hand = false;  // hand: the new cartridge is in the player's already
    bool alone = false;                                                 // no old one: a Switch from S::Come on, from the hand from S::Go on
    bool brief = false;                                                 // a Switch without the next one: over once the old one is out (a game closed among several, quick swap)
    bool gives = true; int bare = Chain::Bare;                          // a Switch: the old game's cartridge comes out; without one the new one comes at `bare`
    bool labelComes = false;                                            // a tile's start: the card's label is still being read
    bool back = false;                                                  // called back: the clock runs the other way
    bool film() const { return alone && !hand && art.clip; }
    bool tile() const { return alone && !hand && !art.clip && art.tile; }
    bool asMenu() const { return film() || tile(); }                    // on the menu's own clock, from FilmFrom on
    static constexpr int FilmFrom = S::Go - LaunchCardMotion::FlyFrom;  // its refresh 0: the clip alone, whole
    static constexpr int Gleamed = LaunchCardMotion::Whole + 6 + int(sizeof(LaunchCardMotion::GleamAt) / sizeof(LaunchCardMotion::GleamAt[0]));   // from here on the card stands and nothing moves
    static constexpr int OldN = 6, FreshN = 5, FallN = 2, LidN = 8, ShutN = 6, YawStep = 475;
    enum { Photo, Old, Fresh = Old + OldN, Tray = Fresh + FreshN, Seated, Fall, Lid = Fall + FallN, Shut = Lid + LidN, FaceOld = Shut + ShutN, FaceNew, Cast, Stood, Live, Film, Side, SideLit, Box, Count };   // Stood: the box that stood there as the question began, of a game without a picture
    Shot shot[Count];
    volatile int now = 0; volatile bool stop = false;
    int photoScale = One;

    // ---- poses
    Pose turned(int yaw, int tilt, int scale, int lift, StageCamera::Kind camera) const {
        Pose p{trig.sin(yaw & 32767), trig.cos(yaw & 32767), trig.sin(tilt & 32767), trig.cos(tilt & 32767), scale, lift, One}; p.camera = StageCamera::profile(camera); return p;
    }
    Pose cardPose(int yaw, int scale) const { return turned(yaw, -300, scale, GameCaseRaster::RestLift, StageCamera::Kind::Card); }
    int turnOf(bool fresh) const { return (fresh ? side : kind == Kind::Switch ? -side : -1) * YawStep; }
    // The open case stands still from its arrival to the knock of its lid; only the lid moves.
    GameCaseItem::Tray tray() const { Pose base{0, One, 0, One, One, GameCaseRaster::RestLift, One}; base.camera = GameCaseInteriorRaster::CaseCamera; auto t = GameCaseItem::openCase(trig, base, One, 512, TrayTilt, GameCaseRaster::RestLift); t.pose.lift = GameCaseRaster::RestLift; t.yaw = 512; t.tilt = TrayTilt; return t; }
    int gap(int h) const { return 4 * (4096 - trig.cos(h * 15 / 4)) / 8192; }
    Pose shutPose(int q) const { Pose p = turned(mix(512, -1500, q), mix(TrayTilt, -420, q), mix(tray().pose.scale, One, q), GameCaseRaster::RestLift, StageCamera::Kind::Case); p.camera = GameCaseInteriorRaster::CaseCamera; return p; }
    int shutShift(int q) const { return mix(64 + gap(One), 0, q); }
    SCENE_DECIDES GameCaseItem::Placement fall(int e) const { const GameCaseItem::Held hand{0, HandZoom}; auto at = GameCaseItem::place(trig, tray(), 1, e, hand); at.pose.camera = StageCamera::blend(GameCaseInteriorRaster::CaseCamera, StageCamera::profile(StageCamera::Kind::Card), e); return at; }
    static constexpr int FallAt[FallN + 1] = {One, 2300, 700};
    struct Seen { int x, y; int64_t size; };
    static Seen seen(const Pose &p, int x = 0, int y = 0, int z = 0, int nudge = 0) { const auto q = GameCaseInteriorRaster::surfacePoint({x, y, z}, p, 0, 0); return {q.x + nudge, q.y, int64_t(p.scale) * p.camera.projectionScale / 64 * q.depth / 4096}; }

    // ---- painting (the worker)
    StageGround::Rect wrote;
    GAME_CASE_ARM __attribute__((noinline)) void wipe() { for (int y = std::max(0, wrote.y0); y < std::min(Height, wrote.y1); ++y) std::memset(al + y * Width + std::max(0, wrote.x0), 0, size_t(std::max(0, std::min(Width, wrote.x1) - std::max(0, wrote.x0)))); wrote = {}; }
    GAME_CASE_ARM __attribute__((noinline)) bool keepSoft(Shot &s, StageGround::Rect r) {
        wrote = r; r.x0 = std::max(0, r.x0); r.y0 = std::max(0, r.y0); r.x1 = std::min(Width, r.x1); r.y1 = std::min(Height, r.y1);
        if (!r.empty()) {
            s.sx0 = r.x0; s.sy0 = r.y0; s.sw = r.x1 - r.x0; s.sh = r.y1 - r.y0; s.soft = static_cast<uint8_t *>(take(size_t(s.sw * s.sh)));
            if (s.soft) for (int y = 0; y < s.sh; ++y) for (int x = 0; x < s.sw; ++x) { const int a = al[(r.y0 + y) * Width + r.x0 + x]; s.soft[y * s.sw + x] = uint8_t(a < 31 ? a : 0); }
        }
        wipe(); return true;
    }
    GAME_CASE_ARM __attribute__((noinline)) bool keepBody(Shot &s, StageGround::Rect r, const Seen &at) {
        r.x0 = std::max(0, r.x0); r.y0 = std::max(0, r.y0); r.x1 = std::min(Width, r.x1); r.y1 = std::min(Height, r.y1); wrote = r;
        int x0 = Width, x1 = 0, y0 = Height, y1 = 0;
        for (int y = r.y0; y < r.y1; ++y) {
            const uint8_t *a = al + y * Width; int l = r.x0, m = r.x1;
            while (l < m && a[l] != 31) ++l;
            if (l == m) continue;
            while (a[m - 1] != 31) --m;
            x0 = std::min(x0, l); x1 = std::max(x1, m); y0 = std::min(y0, y); y1 = y + 1;
        }
        if (x0 >= x1) { wipe(); return false; }
        s.x0 = x0; s.y0 = y0; s.w = x1 - x0; s.h = y1 - y0; s.cx = at.x; s.cy = at.y; s.size = std::max<int64_t>(1, at.size);
        auto *block = static_cast<uint8_t *>(take(size_t(s.w * s.h * 2 + s.h * 4)));
        if (!block) { wipe(); return false; }
        s.row = reinterpret_cast<Shot::Row *>(block); s.dots = reinterpret_cast<uint16_t *>(block + s.h * 4);
        for (int y = 0; y < s.h; ++y) {
            const uint8_t *a = al + (y0 + y) * Width + x0; const uint16_t *c = px + (y0 + y) * Width + x0; uint16_t *d = s.dots + y * s.w;
            int from = s.w, to = 0, solid = 0;
            for (int x = 0; x < s.w; ++x) if (a[x] == 31) { d[x] = uint16_t(c[x] | 0x8000); if (from > x) from = x; to = x + 1; ++solid; } else d[x] = 0;
            s.row[y] = {uint8_t(from == s.w ? 0 : from), uint8_t(to), uint8_t(solid != to - from), 0};
        }
        wipe(); return true;
    }
    StageGround::Rect drawn() { return scene.draw(px, al); }
    void frame(const Pose &p, int h, int shift) { scene.count = 0; scene.overflowed = false; scene.pose = p; scene.hingeSin = trig.sin(h * 15 / 4); scene.hingeCos = trig.cos(h * 15 / 4); scene.shift = shift; scene.offsetY = scene.offsetZ = 0; }
    // The card of every start, flat, and the shadow it has on the wall behind it. (A game of which only its icon is known has the painted one alone.)
    GAME_CASE_ARM __attribute__((noinline)) bool paintFace(Shot &s, const uint16_t *label, bool sticker) {
        constexpr int First = 4, Wide = 120, Side = LaunchCardFace::Side;
        auto *block = !label || sticker ? nullptr : static_cast<uint8_t *>(take(size_t(Wide * Side * 2 + Side * 4))); if (!block) return false;
        s.row = reinterpret_cast<Shot::Row *>(block); s.dots = reinterpret_cast<uint16_t *>(block + Side * 4);
        s.x0 = First; s.y0 = 0; s.w = Wide; s.h = Side; s.cx = s.cy = Side / 2 * 256;
        for (int y = 0; y < Side; ++y) {
            uint16_t line[Side]; LaunchCardFace::row(label, line, y, art.dark); std::memcpy(s.dots + y * Wide, line + First, Wide * 2);
            const auto e = LaunchCardFace::edge(y); s.row[y] = {uint8_t(e.left - First), uint8_t(e.right - First), 0, 0};
        }
        return true;
    }
    GAME_CASE_ARM __attribute__((noinline)) bool paintCast(Shot &s) {          // launchCard.cpp castTo: whole inside, gone in 13 dots, round at its corners
        constexpr int W = 67, H = 71, Soft = 13; constexpr uint8_t Step[4] = {32, 160, 224, 96};
        s.soft = static_cast<uint8_t *>(take(size_t(4 * W * H))); if (!s.soft) return false;
        s.sw = 2 * W; s.sh = 2 * H; s.cx = W * 256; s.cy = H * 256; s.wall = true;
        for (int y = 0; y < 2 * H; ++y) for (int x = 0; x < 2 * W; ++x) {
            const int dx = std::max({0, 13 - x, x - (2 * W - 14)}), dy = std::max({0, 13 - y, y - (2 * H - 14)}), d2 = (dx * dx + dy * dy) * 64;
            int far = 0; while ((far + 1) * (far + 1) <= d2 && far < 8 * Soft) ++far;
            s.soft[y * 2 * W + x] = uint8_t(((8 * Soft - far) * 10 * 256 / (8 * Soft) + Step[(y & 1) * 2 + (x & 1)]) >> 8);
        }
        return true;
    }
    // ---- the clip on the card
    static constexpr int FaceX0 = 4, FaceWide = 120, FaceSide = LaunchCardFace::Side;
    LaunchCardFace::Opening hole{}; uint8_t filmX[LaunchCardMotion::HoleDots];
    struct Print { int down, gleam; } printed{0, -1}; int prints = 0;   // the light's row on the label (Gone: past it), the gleam's step
    Print printAt(int t) const {
        using namespace LaunchCardMotion; const int g = t - Whole - 6;
        return {tile() ? int(Gone) : light(t, LabelEnd - hole.roof + LightRows), !back && g >= 0 && g < int(sizeof(GleamAt) / sizeof(GleamAt[0])) ? g : -1};
    }
    // A row of the card with the light where `p` has it: above it the label, below it the clip, four dots to one (launchCard.cpp cardRows, gleam).
    GAME_CASE_ARM __attribute__((noinline)) void printRow(int y, const Print &p) {
        using namespace LaunchCardMotion;
        const uint16_t *const plain = shot[FaceNew].dots + y * FaceWide - FaceX0; uint16_t *const to = shot[Live].dots + y * FaceWide - FaceX0;
        std::memcpy(to + FaceX0, plain + FaceX0, FaceWide * 2);
        const int r = y - hole.roof, left = labelLeft(y), right = labelRight(y); const bool picture = r >= 0 && y < hole.foot;
        if (picture && r >= p.down) {
            constexpr uint32_t M = 0x03E07C1F, Side1 = 0x00C01806;       // the label's side lies between two dots, as in the print
            const int sy = std::clamp(((y - FaceSide / 2) * 16 + 8 - hole.mid) * 256 / hole.wide + 96, 0, 190); const uint16_t *const a = art.clip + sy * 256, *const b = a + 256;
            for (int x = left; x < right; ++x) {
                if (r <= 1 && hole.roof == StripEnd && y < stripEnd(x)) continue;
                const int sx = filmX[x - HoleX0]; uint32_t sum = 0;
                for (const uint32_t c : {a[sx], a[sx + 1], b[sx], b[sx + 1]}) sum += (c & 0x7C1F) | (c & 0x03E0) << 16;
                sum >>= 2; if (x == HoleX0 || x == HoleX1 - 1) sum = ((sum & M) * 13 + Side1 * 3) >> 4;
                to[x] = uint16_t(0x8000 | (sum & 0x7C1F) | (sum >> 16 & 0x03E0));
            }
        }
        if (picture && p.down && p.down != Gone) if (const int g = 16 - std::abs(r - p.down) * 3; g > 0) for (int x = left; x < right; ++x) to[x] = LaunchCardFace::lit(to[x], g);
        if (p.gleam < 0 || y < 7 || y >= LabelEnd) return;
        const int lean = (y - 7) >> 1, half = (y - 7) & 1, at = GleamAt[p.gleam];
        for (int x = std::max(left, 12 - lean + at - 27); x < std::min(right, 12 - lean + at + 24); ++x) {
            const int d = (x - 12 + lean - at) * 2 + half + 54; if (d >= 0 && d < int(sizeof(Gleam)) && Gleam[d]) to[x] = LaunchCardFace::lit(plain[x], Gleam[d]);
        }
    }
    void print(int t) {
        using namespace LaunchCardMotion; const Print now = printAt(t);
        if (now.down == printed.down && now.gleam == printed.gleam) return;
        int a = FaceSide, b = 0;
        if (now.down != printed.down) a = hole.roof + std::min(now.down, printed.down) - LightRows, b = hole.roof + std::max(now.down, printed.down) + LightRows;
        if (now.gleam != printed.gleam) a = std::min(a, 7), b = std::max(b, int(LabelEnd));
        for (int y = std::max(a, 0); y < std::min(b, FaceSide); ++y) printRow(y, now);
        printed = now; ++prints;
    }
    GAME_CASE_ARM __attribute__((noinline)) bool paintLive(Shot &s) {                                           // the card with the whole clip on it
        const Shot &face = shot[FaceNew]; if (face.state != 1) return false;
        auto *block = static_cast<uint8_t *>(take(size_t(FaceWide * FaceSide * 2 + FaceSide * 4))); if (!block) return false;
        s = face; s.state = 0; s.row = reinterpret_cast<Shot::Row *>(block); s.dots = reinterpret_cast<uint16_t *>(block + FaceSide * 4);
        std::memcpy(s.row, face.row, FaceSide * 4);
        hole = LaunchCardFace::opening(face.dots - FaceX0, FaceWide);
        for (int x = 0; x < LaunchCardMotion::HoleDots; ++x) filmX[x] = uint8_t(std::clamp(((x + LaunchCardMotion::HoleX0 - FaceSide / 2) * 16 + 8) * 256 / hole.wide + 128, 0, 254));
        if (tile()) printed.down = LaunchCardMotion::Gone;
        for (int y = 0; y < FaceSide; ++y) printRow(y, printed);
        return true;
    }
    // Its side while it turns (launchCard.cpp highWall, wallTone): in one tone as the hand and the row show it, then by the light on it.
    static constexpr int SideWide = 32, SideHigh = 64;
    bool paintSide(Shot &s, bool lit) {
        static constexpr uint8_t Ends[5] = {6, 16, 19, 29, 32}, Tone[5] = {1, 0, 2, 3, 2};
        const auto rgb = [](int r, int g, int b) { return uint16_t(0x8000 | b << 10 | g << 5 | r); }; const int up = art.dark ? 5 : 0;
        const uint16_t Lit[4] = {rgb(8 + up, 9 + up, 9 + up), rgb(12 + up, 13 + up, 13 + up), rgb(4 + up, 4 + up, 5 + up), rgb(6 + up, 7 + up, 7 + up)}, plain = rgb(5 + up, 5 + up, 6 + up);
        auto *block = static_cast<uint8_t *>(take(size_t(SideWide * SideHigh * 2 + SideHigh * 4))); if (!block) return false;
        s.row = reinterpret_cast<Shot::Row *>(block); s.dots = reinterpret_cast<uint16_t *>(block + SideHigh * 4);
        s.x0 = s.y0 = 0; s.w = SideWide; s.h = SideHigh; s.cx = SideWide * 128; s.cy = SideHigh * 128;
        for (int y = 0; y < SideHigh; ++y) {
            for (int x = 0, part = 0; x < SideWide; ++x) { while (x >= Ends[part]) ++part; s.dots[y * SideWide + x] = lit ? Lit[Tone[part]] : plain; }
            s.row[y] = {0, uint8_t(y == 0 || y == SideHigh - 1 ? 0 : y == 1 || y == SideHigh - 2 ? SideWide - 2 : SideWide), 0, 0};
        }
        return true;
    }
    // The clip itself while it is larger than the card's dots can hold it sharp. Its dots are the clip's own; its rows are placed anew for each picture.
    GAME_CASE_ARM __attribute__((noinline)) bool paintFilm(Shot &s) {
        if (shot[Live].state != 1) return false;
        s.row = static_cast<Shot::Row *>(take(192 * sizeof(Shot::Row))); if (!s.row) return false;
        s.dots = const_cast<uint16_t *>(art.clip); s.x0 = s.y0 = 0; s.w = 256; s.h = 192; s.cx = 128 * 256; s.cy = 96 * 256;
        return true;
    }
    // Where it lies (launchCard.cpp clipAt): it covers what is seen of the label's picture, never more than the screen. 1/16 dot.
    struct Lies { int wide, y; };
    Lies filmLies(const LaunchCardMotion::Pose &p) const {
        const int top = std::max(0, p.y + ((hole.roof - FaceSide / 2) * p.zoom >> 6) - 16), end = std::min(192 * 16, p.y + ((hole.foot - FaceSide / 2) * p.zoom >> 6) + 16);
        return {std::min(256 * 16, std::max(100 * p.zoom >> 6, (end - top) * 4 / 3 + 8)), (top + end) / 2};
    }
    void placeFilm(int t) {                                             // of each of its rows what lies on the label's picture
        using namespace LaunchCardMotion; const LaunchCardMotion::Pose p = arrive(std::max(t, 0)); const Lies at = filmLies(p);
        for (int v = 0; v < 192; ++v) {
            const int y = (FaceSide / 2 * p.zoom + (at.y - p.y) * 64 + (v * 2 - 191) * at.wide / 8) / p.zoom; Shot::Row &r = shot[Film].row[v]; r = {0, 0, 0, 0};
            if (y < hole.roof + (hole.roof == StripEnd) || y >= hole.foot) continue;
            const auto of = [&](int x) { return uint8_t(std::clamp(128 + (x - FaceSide / 2) * p.zoom * 4 / at.wide, 0, 255)); };
            r = {of(labelLeft(y)), of(labelRight(y)), 0, 0};
        }
    }
    // The tile on its way, as launchCard.cpp highAt and wallAt have it: the card's side looks out from behind the edge that comes round.
    SCENE_DECIDES void tileLayers(int t, Layer *l, int &n) const {
        using namespace LaunchCardMotion; const Turn &w = Fly[std::clamp(t - FlyFrom, 0, Flight - 1)];
        const int x = (128 - Stage::Left) * 256 + w.x * 16, y = w.y * 16 - Stage::Top * 256, thick = std::abs(w.wall), turn = std::abs(int(w.turn));
        const int age = t - 12, away = 90 + 16 * 166 / 16, dark = std::min({One, age * One / 5, (223 * 16 - w.y) * One / (50 * 16), (1270 - w.zoom) * One / 190});
        if (t < TopBoxMotion::Steps && shot[Box].state == 1) {          // its box goes down behind the hinge meanwhile
            int down, high; TopBoxMotion::hinge(TopBoxMotion::Edge[std::max(t, 0)], down, high, [&](int a) { return trig.sin(a); }, [&](int a) { return trig.cos(a); });
            l[n++] = {&shot[Box], TopBoxMotion::MidX * 256, (TopBoxMotion::MidY + down) * 256, high, 0, 32, 172, 0, One};
        }
        if (dark > 0 && shot[Cast].state == 1) l[n++] = {&shot[Cast], x - 8 * w.zoom * away / 1024, y + 9 * w.zoom * away / 1024, w.zoom * 4, dark, 32, 172};
        const int edge = 121 * w.zoom / 2048 * turn >> 10, side = w.turn > 0 ? SideLit : Side;
        if (thick >= 4 && !labelComes && shot[side].state == 1) l[n++] = {&shot[side], x + (w.wall > 0 ? edge : -edge) * 256, y, (w.zoom - 16) * One / (8 * SideHigh), 0, 32, 172, 0, (thick + 16) * One / (8 * SideWide)};
        if (t >= FlyHigh && turn >= 32) l[n++] = {&shot[Live], x - w.wall * 16, y, w.zoom * 4, 0, 32, 172, prints, w.zoom * turn >> 8};
    }
    SCENE_DECIDES void filmLayers(int t, Layer *l, int &n) const {
        if (tile() && t < LaunchCardMotion::FlyFrom + LaunchCardMotion::Flight) { tileLayers(t, l, n); return; }
        const LaunchCardMotion::Pose p = LaunchCardMotion::arrive(std::max(t, 0)); const int x = (128 - Stage::Left) * 256, y = p.y * 16 - Stage::Top * 256;
        const int age = tile() ? One : back ? t - 4 : t - LaunchCardMotion::StageIn - LaunchCardMotion::StageSteps, away = 90 + p.lift * 166 / 16;
        const int dark = std::min({One, age * One / 5, (223 * 16 - p.y) * One / (50 * 16), (1270 - p.zoom) * One / 190});
        if (dark > 0 && shot[Cast].state == 1) l[n++] = {&shot[Cast], x - 8 * p.zoom * away / 1024, y + 9 * p.zoom * away / 1024, p.zoom * 4, dark, 32, 172};
        l[n++] = {&shot[Live], x, y, p.zoom * 4, 0, 32, 172, prints};
        if (film() && t < LaunchCardMotion::Small) { const Lies at = filmLies(p); l[n++] = {&shot[Film], x, at.y * 16 - Stage::Top * 256, at.wide, 0, 32, 172, t}; }
    }
    // (Not what leads to paint(): one(), lastUse(), orderOf(). It then counts as cold too, and its shadows are built a second time, for a case that never comes: 3 KB.)
    bool paint(int id) {
        Shot &s = shot[id];
        if (id == Cast) return paintCast(s);
        if (id == Live) return paintLive(s);
        if (id == Film) return paintFilm(s);
        if (id == Side || id == SideLit) return paintSide(s, id == SideLit);
        if (id >= FaceOld) return paintFace(s, id == FaceNew ? art.next : art.card, id == FaceNew ? art.nextSticker : art.cardSticker);
        if (id >= Old && id < Tray) {
            const bool fresh = id >= Fresh; const uint16_t *label = fresh ? art.next : art.card; const bool sticker = fresh ? art.nextSticker : art.cardSticker;
            GameCaseItem::Placement p; p.pose = cardPose((id - (fresh ? Fresh : Old)) * turnOf(fresh), HandScale);
            int corners[8][3]; scene.count = 0; scene.overflowed = false; GameCaseItem::groundPoints(scene, p, 1, corners);
            keepSoft(s, scene.groundShadow(px, al, corners, 8, StageGround::floorRow({GameCaseInteriorRaster::CardFloorQ8}, One, p.pose.camera), HandScale, GameCaseRaster::RestLift));
            scene.count = 0; GameCaseItem::drawHeld(scene, p, 1, nullptr, nullptr, label, sticker);
            return keepBody(s, drawn(), seen(p.pose));
        }
        if (id >= Fall && id < Lid) {
            const auto at = fall(FallAt[id - Fall + 1]); scene.count = 0; scene.overflowed = false;
            GameCaseItem::drawHeld(scene, at, 1, nullptr, nullptr, art.card, art.cardSticker);
            return keepBody(s, drawn(), seen(at.pose, at.shift, at.offsetY, at.offsetZ, at.nudgeX));
        }
        const uint16_t *front = art.sleeve, *back = art.sleeve && !art.frontOnly ? art.sleeve + FacePixels : nullptr, *spine = art.sleeve && !art.frontOnly ? art.sleeve + FacePixels * 2 : nullptr;
        const auto t = tray(); const Seen middle = seen(t.pose);
        auto cast = [&] {
            int corners[16][3]; scene.caseCorners(corners);
            keepSoft(s, scene.groundShadow(px, al, corners, 16, StageGround::floorRow({GameCaseInteriorRaster::CaseFloorQ8}, One, GameCaseInteriorRaster::CaseCamera), One, GameCaseRaster::RestLift));
        };
        if (id == Tray) { frame(t.pose, One, 64); scene.casePanel(false, back, art.plastic, spine); scene.caseHinge(); scene.trayHardware(false); return keepBody(s, drawn(), middle); }
        if (id == Seated) { frame(t.pose, One, 64); scene.cradle(); GameCaseItem::seatCard(scene, art.card, art.cardSticker); return keepBody(s, drawn(), middle); }
        if (id >= Lid && id < Shut) {
            const int h = hinge(C::Swing + (id - Lid) * 2); frame(t.pose, h, 64 + gap(One) - gap(h)); cast();
            scene.casePanel(true, front, art.plastic, spine); for (int y : {-39, 28}) scene.manualClip(y);
            if (art.booklet) scene.booklet(art.booklet + FacePixels, art.booklet, true);     // under the clips, its cover to the player
            return keepBody(s, drawn(), middle);
        }
        const int q = (id - Shut) * One / (ShutN - 1); const Pose p = shutPose(q); frame(p, 0, shutShift(q)); cast();
        scene.casePanel(false, back, nullptr, spine); scene.casePanel(true, front, nullptr, spine);
        return keepBody(s, drawn(), seen(p, shutShift(q)));
    }
    // The order the poses are wanted in, coarse before fine.
    int orderOf(const uint8_t *&list) const {
        static constexpr uint8_t Close[] = {FaceOld, Old, Tray, Lid, Seated, Cast, Old + 1, Old + 2, Fall + 1, Fall, Lid + 4, Lid + 2, Lid + 6, Shut, Shut + 3, Lid + 7, Shut + 5, Lid + 5, Lid + 3, Shut + 2, Shut + 4, Lid + 1, Shut + 1};   // each next one where the widest gap is: a quick yes gets no further
        static constexpr uint8_t Swap[] = {FaceOld, Cast, Old, Old + 3, Old + 5, Old + 1, Old + 4, Fresh, FaceNew, Old + 2, Fresh + 2, Fresh + 4, Fresh + 1, Fresh + 3};
        static constexpr uint8_t Out[] = {Old, FaceOld, Cast, Old + 3, Old + 5, Old + 1, Old + 4, Old + 2};
        static constexpr uint8_t Alone[] = {Fresh, FaceNew, Cast, Fresh + 2, Fresh + 1, Fresh + 4, Fresh + 3};
        if (brief) { list = Out; return int(sizeof(Out)); }
        static constexpr uint8_t OnCard[] = {FaceNew, Live, Film, Cast}, OfTile[] = {Side, SideLit, FaceNew, Live, Cast};
        if (film()) { list = OnCard; return int(sizeof(OnCard)); }
        if (tile()) { list = OfTile; return int(sizeof(OfTile)); }
        if (alone) { list = Alone; return int(sizeof(Alone)); }
        list = kind == Kind::Close ? Close : Swap; return kind == Kind::Close ? int(sizeof(Close)) : int(sizeof(Swap));
    }
    int lastUse(int id) const {
        if (id == Box) return S::Leave;
        if (kind == Kind::Switch) return id == Stood || id == Photo ? alone ? 0 : int(P::Shuts) : id == FaceOld ? int(P::Top) : id < Fresh ? int(Chain::Gone) : ends();
        return id == Stood || id == Photo ? P::Shuts : id >= FaceOld ? P::Falls : id == Old ? P::Lands : id < Fresh ? P::Falls : id < Tray ? 0 : id >= Fall && id < Lid ? P::Lands : id < Shut ? P::Shut : P::End;
    }
    // A Close: a position on the way whose moment is over before it could be painted (four refreshes) only takes the time of the next ones.
    bool tooLate(int id) const {
        if (kind != Kind::Close || id < Lid || id >= Shut + ShutN - 1) return false;
        const int c = P::caseAt(std::min(now + 4, int(P::End)));
        if (id < Shut) return c - C::Swing > 2 * (id - Lid) + 1;
        return id > Shut && ease(c, C::Shut + 2, C::Still) > (2 * (id - Shut) + 1) * One / (2 * (ShutN - 1));
    }
    bool one() {                                                        // paints the next pose; false when there is none left
        const uint8_t *list; const int n = orderOf(list);
        for (int i = 0; i < n && !stop; ++i) { Shot &s = shot[list[i]]; if (labelComes && list[i] == FaceNew) return false; if (s.state || now > lastUse(list[i]) || tooLate(list[i])) continue; const bool ok = paint(list[i]); std::atomic_signal_fence(std::memory_order_seq_cst); s.state = ok ? 1 : 2; return true; }
        return false;
    }
    void work() { while (one()) {} }
    // The held card as it stands on the stage, taken from the arena itself.
    void takePhoto(int scale, const Seen &at, int id = Photo) { photoScale = scale; Shot &s = shot[id]; StageGround::Rect r; r.x0 = r.y0 = 0; r.x1 = Width; r.y1 = Height;
        int x0 = Width, x1 = 0, y0 = Height, y1 = 0; for (int y = 0; y < Height; ++y) for (int x = 0; x < Width; ++x) if (al[y * Width + x] && al[y * Width + x] < 31) { x0 = std::min(x0, x); x1 = std::max(x1, x + 1); y0 = std::min(y0, y); y1 = y + 1; }
        if (y0 < y1) { s.sx0 = x0; s.sy0 = y0; s.sw = x1 - x0; s.sh = y1 - y0; s.soft = static_cast<uint8_t *>(take(size_t(s.sw * s.sh)));
            if (s.soft) for (int y = 0; y < s.sh; ++y) for (int x = 0; x < s.sw; ++x) { const int a = al[(y0 + y) * Width + x0 + x]; s.soft[y * s.sw + x] = uint8_t(a < 31 ? a : 0); } }
        s.state = keepBody(s, r, at) ? 1 : 2; }
    // The box that stands on the stage as the start begins: its solid dots from the picture there, row by row of the arena.
    void takeBox(const uint16_t *screen, const int16_t *left, const int16_t *right) {
        Shot &s = shot[Box]; int x0 = Width, x1 = 0, y0 = Height, y1 = 0; s.state = 2;
        for (int y = 0; y < Height; ++y) if (left[y] < right[y]) { x0 = std::min<int>(x0, left[y]); x1 = std::max<int>(x1, right[y]); y0 = std::min(y0, y); y1 = y + 1; }
        if (x0 >= x1) return;
        const int w = x1 - x0, h = y1 - y0; auto *block = static_cast<uint8_t *>(take(size_t(w * h * 2 + h * 4))); if (!block) return;
        s.row = reinterpret_cast<Shot::Row *>(block); s.dots = reinterpret_cast<uint16_t *>(block + h * 4);
        s.x0 = x0; s.y0 = y0; s.w = w; s.h = h; s.cx = TopBoxMotion::MidX * 256; s.cy = TopBoxMotion::MidY * 256;
        for (int y = 0; y < h; ++y) {
            const int l = left[y0 + y], r = right[y0 + y]; s.row[y] = {0, 0, 0, 0}; if (l >= r) continue;
            s.row[y] = {uint8_t(l - x0), uint8_t(r - x0), 0, 0};
            std::memcpy(s.dots + y * w + l - x0, screen + (y0 + y + Stage::Top) * 256 + Stage::Left + l, size_t(r - l) * 2);
        }
        s.state = 1;
    }
    void drop(Shot &s) { if (s.soft) give(s.soft); if (s.row) give(s.row); s.soft = nullptr; s.row = nullptr; s.dots = nullptr; }
    // What is behind the clock gives its memory to what is still to be painted.
    SCENE_DECIDES void tidy(int f) { for (int i = 0; i < Count; ++i) if (shot[i].state == 1 && f > lastUse(i)) { shot[i].state = 3; drop(shot[i]); } }
    void dropAll() { for (Shot &s : shot) { drop(s); s.state = 0; } }

    // ---- the scene (the menu's thread)
    // How far the clock may go with what is painted; -1: something it cannot do without found no memory.
    SCENE_DECIDES int limit() const {
        const int end = ends(); int most = end;
        auto need = [&](int id, int frame) { if (shot[id].state == 2) most = -1; else if (!shot[id].state && most >= 0) most = std::min(most, frame - 1); };
        auto wait = [&](int id, int frame) { if (!shot[id].state && most >= 0) most = std::min(most, frame - 1); };   // it can do without
        if (kind == Kind::Close) {                                       // all its waits lie where the slot swallows, which goes on meanwhile
            wait(FaceOld, P::Spits); for (int id : {int(Old), int(Tray), int(Lid), int(Seated)}) need(id, P::Spits);
            need(Shut, P::Shut); if (shot[Shut + ShutN - 1].state == 0 && most >= P::Still) most = P::Still - 1;
            return most;
        }
        if (!alone && gives) { wait(FaceOld, P::Spits); need(Old, P::Spits); }
        if (asMenu()) {
            // Before its label side comes up a tile's card is out of sight, between the screens: there it may wait for its label.
            const int from = film() ? 1 : FilmFrom + LaunchCardMotion::FlyLow;
            need(FaceNew, from); need(Live, from); if (film()) need(Film, 1); else { wait(Side, 1); wait(SideLit, 1); } wait(Cast, FilmFrom + LaunchCardMotion::Arrived); }
        else if (!brief) { need(Fresh, comes()); wait(FaceNew, goes()); }
        return most;
    }
    template <class Far> const Shot *nearest(int first, int n, Far far) const {
        const Shot *best = nullptr; int d = 1 << 30;
        for (int i = 0; i < n; ++i) if (shot[first + i].state == 1 && shot[first + i].dots) { const int m = std::abs(far(i)); if (m < d) d = m, best = &shot[first + i]; }
        return best;
    }
    static int ratioOf(const Seen &to, const Shot &s) { return int(to.size * One / s.size); }
    // A cartridge where `p` has it, seen from its place at rest. Larger than it was painted it is the start's flat card, with that one's shadow.
    void card(Layer *l, int &n, bool fresh, const Place &p, int lift = 0) const {
        const int unit = turnOf(fresh), first = fresh ? Fresh : Old, many = fresh ? FreshN : OldN, large = int(int64_t(p.scale) * One / HandScale);
        const Seen rest = seen(cardPose(0, HandScale)); const int x = rest.x + p.x, y = rest.y + p.y;
        const Shot &flat = shot[fresh ? FaceNew : FaceOld];
        if (large > Large && flat.state == 1 && std::abs(p.yaw) * 2 < YawStep) {
            const int zoom = int(int64_t(p.scale) * HandFlat / HandScale), ratio = int(int64_t(p.scale) * HandFlat * 4 / HandScale), away = 90 + lift * 166 / 16;
            const int dark = std::min({One, (223 * 16 - (y / 16 + Stage::Top * 16)) * One / (50 * 16), (1270 - zoom) * One / 190, (zoom - 700) * One / 200});
            if (dark > 0 && shot[Cast].state == 1) l[n++] = {&shot[Cast], x - 8 * zoom * away / 1024, y + 9 * zoom * away / 1024, ratio, dark, 32, 172};
            l[n++] = {&flat, x, y, ratio, 0, 32, 172};
            return;
        }
        if (const Shot *s = nearest(first, many, [&](int i) { return i * unit - p.yaw; }))
            l[n++] = {s, x, y, int(rest.size * large / s->size), std::clamp((Large - large) * (One / (Large - One)), 0, One), 32, 172};
    }
    // The same in the start's own numbers: its middle on the screen, 1/16 dot (`x` from the middle), its size of 1024.
    int restY() const { return seen(cardPose(0, HandScale)).y / 16 + Stage::Top * 16; }
    Place placed(int x, int y, int zoom, int yaw = 0) const { Place p; p.x = x * 16; p.y = (y - restY()) * 16; p.scale = zoom * HandScale / HandFlat; p.yaw = yaw; return p; }
    int bobAt(int f) const { return alone ? trig.sin((f - 50) * 400 & 32767) * 200 / One : 0; }
    // When the new one comes in from its side, when it starts, and when all is over.
    int comes() const { return alone ? int(S::Come) : gives ? int(Chain::Comes) : bare; }
    int goes() const { return alone ? int(S::Go) : comes() + Chain::Way; }
    int ends() const { return kind == Kind::Close ? int(P::End) : brief ? gives ? int(Chain::Gone) : bare : goes() + S::End - S::Go - sooner(); }
    int cueAt(const Cue &c) const { return c.frame == S::Come ? comes() : c.frame - S::Go + goes() - (c.frame > S::Leave ? sooner() : 0); }      // of SwitchCues
    // At a Switch the new one comes in with its label whole: it is read by then, and stands so much shorter. The colour out of the slot takes as much longer.
    int sooner() const { return alone ? 0 : 4; }
    // How far it is turned until then: in from a side, or square in the player's hand.
    int away() const { return alone && hand ? 0 : side * YawStep * 2; }
    // The new one starts: launchCard.cpp's course from the hand, refresh for refresh.
    void start(Layer *l, int &n, int k) const {
        using namespace LaunchCardMotion;
        if (k < Flight) {
            const Turn w = k < HandIn ? fromHand(k, 128 * 16, restY() - bobAt(S::Go) / 16, HandFlat, trig.sin(k * 4096 / HandIn * 4)) : Fly[k];
            card(l, n, true, placed(w.x, w.y, w.zoom, away() * (One - ease(k, -4, 4)) / One), 16); return;
        }
        const int q = k + S::Go + sooner() - S::Leave;
        const LaunchCardMotion::Pose p = q <= 0 ? arrive(k + FlyFrom) : q <= Back + LaunchCardMotion::Dive ? leave(q) : seat(q - Back - LaunchCardMotion::Dive - 1 - LaunchCardMotion::Press);
        card(l, n, true, placed(0, p.y, p.zoom), p.lift);
    }
    static constexpr int Over = 400;                                    // 1/16 dot: so much higher than its place it is thrown
    SCENE_DECIDES void thrown(Layer *l, int &n, int f) const { const auto &r = NavPull::Rises[f - P::Spits]; card(l, n, false, placed(0, mix(4090, restY() - Over, r.rise), mix(1024, HandFlat, r.small), r.turn * turnOf(false) / One), std::max(0, 9 - (f - P::Spits))); }
    // A Close from the throw on. The first layer from the back is the case; the cartridge is the last.
    SCENE_DECIDES int closing(int f, Layer *l) const {
        int n = 0; if (f < P::Spits) return 0;
        auto turn = [&](int q) { return q * turnOf(false) / One; };
        if (f <= P::Top) { thrown(l, n, f); return n; }
        const auto t = tray(); const Seen base = seen(t.pose); const int c = P::caseAt(f);
        if (c < C::Shut) {
            const bool lies = f >= P::Lands; const NavPull::DropAt d = lies ? NavPull::DropAt{One, One, 0, 0} : NavPull::Drops[f - P::Top - 1];
            const int x = base.x + 226 * 256 * (One - d.come) / One, y = base.y + (lies ? trig.sin(std::min(16384, (c - C::Home) * 16384 / 8)) * 300 / One : 0);
            const Shot *lid = nearest(Lid, LidN, [&](int i) { return i * 2 - std::max(0, c - C::Swing); });
            l[n++] = {&shot[Tray], x, y, One, 0, 32, 172};
            if (lies) l[n++] = {&shot[Seated], x, y, One, 0, 32, 172};
            if (lid) l[n++] = {lid, x, y, One, One, 32, 172};
            if (lies) return n;
            if (d.fall < One * 12 / 100) { card(l, n, false, placed(0, restY() - Over + d.hang + (Over - 35) * d.fall / One, HandFlat, turn(d.turn))); return n; }
            const int e = One - d.fall; const auto at = fall(e); const Seen to = seen(at.pose, at.shift, at.offsetY, at.offsetZ, at.nudgeX);
            const Shot *s = &shot[Old]; int off = std::abs(FallAt[0] - e);
            for (int i = 0; i < FallN; ++i) if (shot[Fall + i].state == 1 && std::abs(FallAt[i + 1] - e) < off) off = std::abs(FallAt[i + 1] - e), s = &shot[Fall + i];
            l[n++] = {s, to.x, to.y - 5837 * e / One * (One - d.fall * 2 / 5) / One, ratioOf(to, *s), 0, 32, 172};
            return n;
        }
        const int q = ease(c, C::Shut + 2, C::Still), hit = trig.sin(std::min(16384, (c - C::Shut) * 16384 / 9));
        const Shot *s = nearest(Shut, ShutN, [&](int i) { return i * One / (ShutN - 1) - q; }); const Seen to = seen(shutPose(q), shutShift(q));
        if (s) l[n++] = {s, to.x, to.y + hit * 2 * 256 / One, ratioOf(to, *s), One, 32, 172};
        return n;
    }
    SCENE_DECIDES int layers(int f, Layer *l) const {
        if (kind == Kind::Close) return closing(f, l);
        int n = 0; if (asMenu() && f <= S::Leave) { filmLayers(f - FilmFrom, l, n); return n; }
        if (!alone && gives) {
            if (f < P::Spits) return 0;
            if (f <= P::Top) { thrown(l, n, f); return n; }
            if (f < Chain::Gone) {                                      // out past the other side, falling as it goes
                const int q = (f - P::Top) * One / (Chain::Gone - P::Top), qq = q * q / One;
                card(l, n, false, placed(-side * Off * 16 * ((3 * qq + q) / 4) / One, restY() - Over + 720 * qq / One, HandFlat, ease(f, P::Top, P::Top + 12) * (OldN - 1) * turnOf(false) / One));
            }
        }
        if (brief) return n;
        if (f >= goes()) start(l, n, f - goes());
        else if (f >= comes()) {                                        // in from the side its tile is on, to the middle
            const int come = out(f, comes(), alone ? int(S::Beside) : goes()); Place p; p.scale = HandScale;
            p.x = side * int(int64_t(Off * 256) * (One - come) / One); p.y = -bobAt(f) * come / One; p.yaw = away() * (One - ease(f, goes() - 4, goes() + 4)) / One;
            card(l, n, true, p);
        }
        return n;
    }
    static constexpr int Off = 172;                                     // a cartridge so far from the middle is past the edge
    static constexpr int HandFlat = 590, Large = One * 9 / 8;   // the flat card as large as the painted one, of 1024; from here on it is the sharper one
    // Where the clock starts.
    int first() const { return asMenu() ? FilmFrom + 1 : !alone ? 1 : hand ? S::Go : S::Come; }
    Sent play(Stage &st, int f) {
        if (asMenu() && f <= S::Leave && shot[Live].state == 1) { print(f - FilmFrom); if (film() && f - FilmFrom < LaunchCardMotion::Small) placeFilm(f - FilmFrom); }
        Layer l[Stage::Most]; const int n = layers(f, l); Sent sent = compose(st, l, n);
        ENDING_MARK(1);
        return sent;
    }
};
}
