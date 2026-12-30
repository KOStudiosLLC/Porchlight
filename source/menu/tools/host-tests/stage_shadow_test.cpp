// Does every object's shadow belong to it (stageShadow.h)?
//
// Owner, 24 December 2026, on the shadows of stageGround.h: they feel off, "too exact", "fake"; and on the second of
// three looks: yes, that one, everywhere. A shadow follows its object's shape and turn, is dark and tight where the
// object is near and wider, softer and lighter as it lifts, and comes and goes with it. This overrules "a shadow stays
// on the floor" (22 September), which stage_ground_test.cpp still holds for the old shadows behind NAV_SOFT_SHADOW 0.
//
// The menu's own code draws every frame here (render_model.h).
//   law     higher is never darker, never sharper, never nearer; gone with its object
//   under   the shadow never touches a solid dot of the body, never makes a dot more open than it was
//   ends    it fades out before the arena does: no cut edge
//   rows    given a row at a time (Falling), the shadow is the one cast() lays, dot for dot, and its columns hold it
//   known   the columns handed on with the picture (Damage::covered) hold every dot that is there
//   gaps    between the ends of the swinging lid and the tray the shadow goes on: no bright line between them and it (not
//           judged with a piece in hand over it, whose own shadow is laid by its corners, a dot or two inside its edge)
//   menu    a piece in hand as the menu draws it (stageBands.h), straight onto the stage with the shadow of its own outline: no
//           bright line between it and that shadow, out, turned and back again
//   steps   from frame to frame it changes no faster than its object does: its darkest dot by 3 of 31 and one more for each
//           dot the object moves, its amount by a fifth, as much more as the object itself grows or shrinks, and a fifth more for
//           each dot it moves (an object rests 5 dots up, and what shows of its shadow is as wide as it is high)
//   still   while an object only breathes, a dot that changes does not change straight back (the grain stands still)
//   touch   landing or crouching, an object's shadow never goes out: its darkest dots keep half their strength
//   lifts   the same box higher up has a wider, lighter shadow that lies further out
//   ends    (the outermost nodes of the net are empty, so in the last four dots it goes down to 2 of 31 or less)
#define STAGE_BANDS_ON 1       // for `menu`: a piece in hand straight onto the stage; everything else here goes through the arena
#include "render_model.h"
#include <cstdio>
#include <functional>
#include <vector>
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)
// The mean of the 48 darkest dots of a picture (Q0): one dot more or less at an object's edge says nothing.
static bool ink(int i) { return alpha[i] && alpha[i] < 31 && frame[i] == StageShadow::Black; }
static const u8 *solidOnly(const u8 *a) { alignas(4) static u8 s[W * H]; for (int i = 0; i < W * H; ++i) s[i] = a[i] >= 31 ? 31 : 0; return s; }
struct Seen { long dots = 0, sum = 0, body = 0; int peak = 0, border = 0, box[4] = {W, 0, H, 0}; double out = 0; };
static Seen look() {
    Seen s; int many[32] = {}; int x0 = W, x1 = 0, y0 = H, y1 = 0, bx0 = W, bx1 = 0, by0 = H, by1 = 0;
    for (int y = 0; y < H; ++y) for (int x = 0, l = W, r = 0; x < W; ++x) {
        if (!x) for (int k = 0; k < W; ++k) if (alpha[y * W + k] && !ink(y * W + k)) { l = std::min(l, k); r = k; }
        const int i = y * W + x; if (!alpha[i]) continue;
        if (ink(i)) {
            ++s.dots; s.sum += alpha[i]; if (x < l || x > r) ++many[alpha[i]];   // (in a gap of the open case it opens and closes with the gap: rule `gaps`)
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            if (!x || !y || x == W - 1 || y == H - 1) s.border = std::max<int>(s.border, alpha[i]);
        } else { ++s.body; bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); by0 = std::min(by0, y); by1 = std::max(by1, y); }
    }
    int left = 48, got = 0; for (int v = 31; v && left; --v) { const int n = std::min(left, many[v]); got += n * v; left -= n; }
    s.peak = (got + 24) / 48; s.out = (bx0 - x0) + (y1 - by1); s.box[0] = bx0; s.box[1] = bx1; s.box[2] = by0; s.box[3] = by1; return s;
}
struct Watch {
    const char *name; int quietFrom, quietTo;                  // the frames in which it only breathes
    Seen last; bool any = false; int worstPeak = 0, peakAt = 0, worstGone = 0, goneAt = 0, border = 0, borderAt = 0; long back = 0, changed = 0;
    std::vector<uint16_t> p1, p2;
    int rest = 0, least = 99, leastAt = 0;                     // its darkest dots standing, and the least of them after that while the object is all there
    void frameDone(int t) {
        const Seen s = look();
        if (any && last.dots > 400 && s.dots > 400) {
            int moved = 0; for (int k = 0; k < 4; ++k) moved = std::max(moved, std::abs(s.box[k] - last.box[k]));
            const int grown = int(std::abs(s.body - last.body) * 100 / std::max(s.body, last.body));
            if (const int d = std::abs(s.peak - last.peak) - moved; d > worstPeak) { worstPeak = d; peakAt = t; }
            if (const int d = int(std::abs(s.sum - last.sum) * 100 / std::max(s.sum, last.sum)) - grown - 20 * moved; d > worstGone) { worstGone = d; goneAt = t; }
        }
        if (s.border > border) { border = s.border; borderAt = t; }
        std::vector<uint16_t> now(W * H); for (int i = 0; i < W * H; ++i) now[i] = ink(i) ? alpha[i] : 0;
        if (t > quietFrom + 1 && t <= quietTo) for (int i = 0; i < W * H; ++i) if (now[i] != p1[i]) { ++changed; back += now[i] == p2[i]; }
        p2 = std::move(p1); p1 = std::move(now); last = s; any = true;
    }
    void touching(int t, bool whole) { if (!whole) return; if (t == quietTo) rest = last.peak; if (t > quietTo && last.peak < least) { least = last.peak; leastAt = t; } }
    void judge() const {
        CHECK(!rest || least == 99 || least * 2 >= rest, "touch: %s's shadow all but goes out at tick %d: its darkest dots fall from %d to %d of 31", name, leastAt, rest, least);
        std::printf("  %-34s beyond its object's own: darkest dot %d (tick %d), amount %d%% (tick %d); at the arena's edge %d, there and back %ld of %ld\n", name, worstPeak, peakAt, worstGone, goneAt, border, back, changed);
        CHECK(border <= 2, "ends: %s's shadow is cut by the arena's edge at strength %d (tick %d)", name, border, borderAt);
        CHECK(worstPeak <= 3, "steps: %s's shadow changes its darkest dot by %d of 31 more than its object moves at tick %d", name, worstPeak, peakAt);
        CHECK(worstGone <= 20, "steps: %d%% of %s's shadow comes or goes with nothing moving at tick %d", worstGone, name, goneAt);
        CHECK(back * 20 <= changed + 400, "still: %s: %ld of %ld changed dots change straight back while it only breathes", name, back, changed);
    }
};
static void known(const char *name, int t) {
    static int said = 0; const auto &o = StageShadow::Outline; int out = 0;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (alpha[y * W + x] && (y < o.y0 || y >= o.y1 || x < o.x0[y] || x >= o.x1[y])) ++out;
    if (out && said++ < 5) CHECK(false, "known: %s, tick %d: %d dots lie outside the columns handed on with the picture", name, t, out);
}
static void gapsClosed(const char *name, int t) {
    static int said = 0; int bare = 0;
    for (int x = 1; x < W - 1; ++x) for (int y = 1; y < H - 4; ++y) if (alpha[(y - 1) * W + x] >= 31 && !alpha[y * W + x]) {   // open, right under the body: how far down to the shadow?
        int d = y; while (d < H - 1 && d < y + 4 && !alpha[d * W + x]) ++d;
        if (ink(d * W + x) && alpha[d * W + x] > 6) bare += d - y;
    }
    if (bare > 8 && said++ < 5) CHECK(false, "gaps: %s, tick %d: %d bright dots between the body and its own shadow", name, t, bare);
}
static void runCase(const char *name, CaseSim c, int end, int quiet0, int quiet1, bool closed, const std::function<void(CaseSim &, int)> &drive) {
    resetCase(); trayCache.invalidate(); Watch w{}; w.name = name; w.quietFrom = quiet0; w.quietTo = quiet1;
    for (int t = 0; t <= end; ++t) { drive(c, t); c.tick(); caseFrame(c); w.frameDone(t); if (!c.interior.extraction) gapsClosed(name, t); if (closed) known(name, t); }
    w.judge();
}
// The menu's own way: what lies between the piece and its shadow. `apart`: its shadow two rows further down, which must be noticed.
static void onStage(const char *name, CaseSim c, int item, bool apart) {
    static u16 fp[GameCaseRaster::Pixels]; static u8 fa[GameCaseRaster::Pixels]; static u16 seen[W * H];
    resetCase(); trayCache.invalidate(); bandsDirect = true; const int fields = composeFields; composeFields = 1; int pictures = 0, worst = 0, at = 0; long shade = 0;
    const auto light = [](u16 p) { return (p & 31) + (p >> 5 & 31) + (p >> 10 & 31); };
    for (int t = 0; t <= 330; ++t) {
        if (t == 2) c.take(); if (t == 50) { c.choose(item); c.take(); } if (t >= 110 && t < 170) c.input(1, t == 110, 0); else if (t >= 170) c.input(0, false, 0); if (t == 220) c.back(); if (t == 290) c.back();
        c.tick(); caseFrame(c); if (!arenaIsUnder || !c.interior.extraction) continue;      // (what goes through the arena says so)
        ++pictures; std::memset(fa, 0, sizeof fa); renderScene.draw(fp, fa);
        const u16 *const stage = screen.field[0] + 20 * 256 + StageCompose::StageColumn, *const under = trayCache.pixels;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { const int i = y * W + x; const bool from = !apart || (y >= 2 && !fa[i - 2 * W]); seen[i] = fa[i] || !apart ? stage[y * 256 + x] : from ? stage[(y - 2) * 256 + x] : under[i]; }
        int bare = 0;
        for (int x = 1; x < W - 1; ++x) for (int y = 1; y < H - 4; ++y) if (fa[(y - 1) * W + x] >= 31 && !fa[y * W + x]) {
            int d = y; while (d < y + 4 && !fa[d * W + x] && seen[d * W + x] == under[d * W + x]) ++d;      // as if nothing were there (brighter: the piece's own edge)
            if (d < y + 4 && !fa[d * W + x] && light(seen[d * W + x]) < light(under[d * W + x])) { bare += d - y; shade += light(under[d * W + x]) - light(seen[d * W + x]); }
        }
        if (bare > worst) { worst = bare; at = t; }
    }
    bandsDirect = false; composeFields = fields;
    std::printf("  %-34s %d pictures straight onto the stage, at most %d bright dots under it (tick %d)%s\n", name, pictures, worst, at, apart ? ", its shadow put two rows down" : "");
    CHECK(pictures > 100 && shade > 1000, "menu: %s: only %d pictures were drawn the menu's way, or without a shadow (%ld)", name, pictures, shade);
    if (apart) CHECK(worst > 8, "menu: %s: a shadow two rows too low is not noticed", name); else CHECK(worst <= 8, "menu: %s, tick %d: %d bright dots between the piece and its own shadow", name, at, worst);
}
struct Event { int tick; const char *cmd; };
static void runObject(const char *name, Kind kind, std::vector<Event> script, int end, int quiet0, int quiet1) {
    resetCase(); ObjScene sc; Watch w{}; w.name = name; w.quietFrom = quiet0; w.quietTo = quiet1;
    for (int t = 0; t <= end; ++t) {
        for (const Event &e : script) if (e.tick == t) {
            if (!strcmp(e.cmd, "select")) sc.st->select(kind, 1, sourceFor(kind), false);
            else if (!strcmp(e.cmd, "games")) attach3(*sc.st);
            else if (!strcmp(e.cmd, "enter")) sc.st->commit(Action::Enter, sc.st->current().id);
            else if (!strcmp(e.cmd, "back")) sc.st->commit(Action::Back, 0);
            else if (!strcmp(e.cmd, "lift")) sc.st->carryBeat(CarryEvent::Lift, 10);
            else if (!strcmp(e.cmd, "place")) sc.st->carryBeat(CarryEvent::Place, 10);
        }
        sc.tick(); w.frameDone(t); w.touching(t, sc.st->presence >= 4096);
    }
    w.judge();
}
int main() { bandsDirect = false;
    makeArt();
    std::printf("law\n");
    for (const auto &k : {StageShadow::Behind, StageShadow::OnCase}) {
        CHECK(StageShadow::law(0, 4096, k).strength == 0, "law: a piece still in its place has a shadow");
        auto was = StageShadow::law(StageShadow::Touch, 4096, k);     // from the touch on
        for (int h = StageShadow::Touch + 64; h <= StageShadow::Highest; h += 64) {
            const auto l = StageShadow::law(h, 4096, k);
            CHECK(l.strength <= was.strength, "law: at height %.2f it is darker than lower down", h / 256.0);
            CHECK(l.near >= was.near && l.wide >= was.wide && l.near <= l.wide, "law: at height %.2f it is sharper than lower down", h / 256.0);
            CHECK(l.nearX < was.nearX && l.nearY > was.nearY && l.wideX <= was.wideX && l.wideY >= was.wideY, "law: at height %.2f it does not fall further to the side the light leaves", h / 256.0);
            was = l;
        }
        CHECK(StageShadow::law(StageShadow::Highest, 4096, k).strength * 5 < StageShadow::law(StageShadow::Rest, 4096, k).strength * 4, "law: at its highest it has lost less than a fifth of its darkness");
        CHECK(StageShadow::law(StageShadow::Rest, 0, k).strength == 0, "law: an object that is not there has a shadow");
        CHECK(StageShadow::law(StageShadow::Rest, 2048, k).strength < StageShadow::law(StageShadow::Rest, 4096, k).strength, "law: half gone, its shadow is as dark as ever");
    }
    std::printf("under the body\n");
    for (int n = 0; n < 400; ++n) {                            // boxes at every slant, with soft edges, near and far, some over the arena's edge
        static u16 fp[W * H]; static u8 fa[W * H]; uint32_t r = uint32_t(n) * 2654435761u; const int cx = 40 + int(r % 120), cy = 30 + int(r / 128 % 90), a = 14 + int(r >> 14 & 31), b = 10 + int(r >> 19 & 31), sl = int(r >> 24 & 31) - 16;
        memset(alpha, 0, W * H); StageGround::Rect body; body.x0 = W; body.y0 = H; body.x1 = body.y1 = 0;
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const int u = 32 * (x - cx) - sl * (y - cy), v = 32 * (y - cy) + sl * (x - cx), d = std::min(32 * a - std::abs(u), 32 * b - std::abs(v));
            if (d <= 0) continue;
            const int i = y * W + x; alpha[i] = u8(std::min(31, d)); frame[i] = u16(0x8000 | ((x * 7 + y * 13 + n) & 0x7FFF)); body.x0 = std::min(body.x0, x); body.y0 = std::min(body.y0, y); body.x1 = std::max(body.x1, x + 1); body.y1 = std::max(body.y1, y + 1);
        }
        memcpy(fp, frame, sizeof fp); memcpy(fa, alpha, sizeof fa);
        StageShadow::behind(body, StageShadow::law(int(r >> 3 & 7935), 4096, StageShadow::Behind), frame, alpha);
        int solid = 0, open = 0, full = 0;
        for (int i = 0; i < W * H; ++i) { if (fa[i] >= 31) solid += alpha[i] != fa[i] || frame[i] != fp[i]; else { open += alpha[i] < fa[i]; full += !fa[i] && alpha[i] > 30; } }
        CHECK(!solid && !open && !full, "under: box %d: %d solid dots changed, %d dots more open than before, %d dots of pure shadow without any light", n, solid, open, full);
        known("box", n);
        // The same box still see-through, as an object arrives: its inside stays one even veil.
        for (int i = 0; i < W * H; ++i) { alpha[i] = u8(fa[i] * 17 / 31); frame[i] = fp[i]; }
        StageShadow::behind(body, StageShadow::law(int(r >> 3 & 7935), 4096, StageShadow::Behind), frame, alpha); long veil = 0;
        for (int y = 1; y < H - 1; ++y) for (int x = 1; x < W - 1; ++x) if (const int i = y * W + x; fa[i] >= 31 && fa[i - 1] > 1 && fa[i + 1] > 1) veil += alpha[i] != 17;
        CHECK(!veil, "under: box %d, half gone: its shadow shows through %ld dots of it", n, veil);
        // The solid part of the same box, its shadow laid at once and row by row.
        StageGround::Rect hard; hard.x0 = W; hard.y0 = H; hard.x1 = hard.y1 = 0;
        for (int i = 0; i < W * H; ++i) { alpha[i] = fa[i] >= 31 ? 31 : 0; if (alpha[i]) { hard.x0 = std::min(hard.x0, i % W); hard.x1 = std::max(hard.x1, i % W + 1); hard.y0 = std::min(hard.y0, i / W); hard.y1 = std::max(hard.y1, i / W + 1); } }
        const auto l = StageShadow::law(int(r >> 3 & 7935), 4096, StageShadow::Behind);
        StageShadow::behind(hard, l, frame, alpha); static StageShadow::Shape at; at = StageShadow::Outline; StageShadow::outlineOf(solidOnly(fa), hard, StageShadow::Outline);
        StageShadow::Falling<false> f; long wrong = 0, bare = 0; static u8 got[W * H]; memset(got, 0, sizeof got);
        if (f.begin(StageShadow::Outline, l)) for (int y = f.top(); y < f.bottom(); ++y) { uint32_t row[W / 4] = {}; if (f.open(y, row)) memcpy(got + y * W, row, W); }
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) if (const int i = y * W + x; fa[i] < 31) wrong += got[i] != alpha[i];
            const bool there = y >= at.y0 && y < at.y1 && at.x0[y] < at.x1[y];
            if (there) wrong += at.x0[y] < StageShadow::Outline.x0[y] || at.x1[y] > StageShadow::Outline.x1[y];   // (row by row they go in whole words)
        }
        CHECK(!wrong, "rows: box %d: %ld dots or columns differ between the shadow laid at once and row by row", n, wrong);
        for (int y = 1; y < H - 1; ++y) for (int x = 1; x < W - 1; ++x) if (const int i = y * W + x; fa[i] && fa[i] < 31 && !got[i]) {   // a soft dot with nothing under it between shadowed ones
            int beside = 0; for (const int k : {i - 1, i + 1, i - W, i + W}) beside += !fa[k] && got[k] > 6;
            bare += beside > 0; }
        CHECK(!bare, "rows: box %d: %ld soft dots of its edge have no shadow under them", n, bare);
    }
    std::printf("every frame\n");
    CaseSim fresh, here = fresh; here.scale = 4096; CaseSim det = here; det.details = true; det.interior.setAvailable(3);
    runCase("case arrives and turns by itself", fresh, 420, 0, 0, true, [](CaseSim &, int) {});
    runCase("case leaves", here, 40, 0, 0, true, [](CaseSim &s, int t) { if (t == 8) s.wanted = false; });
    runCase("case turned and zoomed", det, 330, 0, 0, true, [](CaseSim &s, int t) {
        if (t < 80) s.input(t < 78 ? 1 : 0, t == 0, 0); else if (t < 110) s.input(0, false, 1); else if (t < 190) s.input(0, false, -1); else if (t < 300) s.input(t < 298 ? -1 : 0, t == 190, 0); else s.input(0, false, 0); });
    runCase("case opens, card out, back, shut", det, 420, 100, 139, false, [](CaseSim &s, int t) {
        if (t == 20) s.take(); if (t == 80) { s.choose(1); s.take(); } if (t >= 140 && t < 200) s.input(1, t == 140, 0); else if (t >= 200) s.input(0, false, 0); if (t == 250) s.back(); if (t == 330) s.back(); });
    runCase("manual out, turned, back", det, 330, 0, 0, false, [](CaseSim &s, int t) {
        if (t == 2) s.take(); if (t == 50) { s.choose(0); s.take(); } if (t >= 110 && t < 170) s.input(1, t == 110, 0); else if (t >= 170) s.input(0, false, 0); if (t == 220) s.back(); if (t == 290) s.back(); });
    for (const bool apart : {false, true}) { onStage("manual, the menu's way", det, 0, apart); onStage("card, the menu's way", det, 1, apart); }
    runObject("folder stands, carried, set down", Kind::Folder, {{0, "select"}, {1, "games"}, {150, "lift"}, {230, "place"}}, 320, 62, 134);
    runObject("folder enters", Kind::Folder, {{0, "select"}, {1, "games"}, {60, "enter"}}, 150, 0, 0);
    runObject("folder back", Kind::Folder, {{0, "select"}, {1, "games"}, {60, "back"}}, 76, 40, 59);
    runObject("plaque stands, carried, set down", Kind::App, {{0, "select"}, {150, "lift"}, {230, "place"}}, 320, 70, 149);
    runObject("empty folder stands", Kind::Folder, {{0, "select"}}, 149, 62, 134);
    std::printf("lifts\n");
    { Seen at[2];
      for (int k = 0; k < 2; ++k) {
          memset(alpha, 0, W * H); StageGround::Rect body; body.x0 = 70; body.x1 = 130; body.y0 = 40; body.y1 = 100;
          for (int y = body.y0; y < body.y1; ++y) for (int x = body.x0; x < body.x1; ++x) { alpha[y * W + x] = 31; frame[y * W + x] = 0xFFFF; }
          StageShadow::behind(body, StageShadow::law(k ? 20 * 256 : StageShadow::Rest, 4096, StageShadow::Behind), frame, alpha); at[k] = look();
      }
      std::printf("  at rest: %.0f dots out, darkest %d; 15 higher: %.0f out, darkest %d\n", at[0].out, at[0].peak, at[1].out, at[1].peak);
      CHECK(at[1].out >= at[0].out * 1.3 && at[1].peak < at[0].peak, "lifts: higher up, the shadow is not wider and lighter"); }
    std::printf(failures ? "stage_shadow_test: %d FAILED\n" : "stage_shadow_test: all checks pass\n", failures);
    return failures ? 1 : 0;
}
