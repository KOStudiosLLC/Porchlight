// The folder, the plaque and Home's waiting game straight on the stage (objectUnder.h, OBJECT_UNDER 1): after every picture of every movement,
// and of random ones, the stage must be what the same picture makes on a bare one: nothing left over, nothing left out.
// Walks go one, two or three refreshes a picture: Home paints every second or third, and a leaving folder shrinks by half
// from one picture to the next. (A shadow that followed with every second picture only stood bare round it there.)
// object_under_test [WALKS]
#undef OBJECT_UNDER
#define OBJECT_UNDER 1
#ifndef STAGE_BANDS_ON
#define STAGE_BANDS_ON 1
#endif
#define NAV_HELD_CARD 1
#include "render_model.h"
#include <cstdio>
#include <random>
#include <vector>
struct Event { int tick; const char *what; };
static long pictures, straight, wrong;
static void check(ObjScene &sc, int walk, int t) {
    ++pictures; if (!sc.straight) return;
    static u16 bare[256 * 152]; memcpy(bare, backdrop[0], sizeof bare); static ObjectUnder::Kept k; k.begin({0, 0, W, H}); const Rect &b = sc.groundLayer.body;
    ++straight; ObjectUnder::draw({bare, backdrop[0], nullptr}, frame, alpha, {b.x0, b.y0, b.x1, b.y1}, sc.groundLayer.law, sc.groundLayer.solid, k);
    for (int i = 0; i < 256 * 152; ++i) if (bare[i] != screen.field[0][20 * 256 + i]) { if (wrong++ < 5) printf("FAIL walk %d picture %d dot %d,%d: %04x, should be %04x\n", walk, t, i % 256, i / 256, screen.field[0][20 * 256 + i], bare[i]); }
}
static void act(ObjScene &sc, const char *c, int &id) {
    if (!strcmp(c, "folder")) sc.st->select(Kind::Folder, ++id, sourceFor(Kind::Folder), false); else if (!strcmp(c, "app")) sc.st->select(Kind::App, ++id, sourceFor(Kind::App), false);
    else if (!strcmp(c, "none")) sc.st->select(Kind::None, 0, Source{}, false); else if (!strcmp(c, "attach")) attach3(*sc.st); else if (!strcmp(c, "enter")) sc.st->commit(Action::Enter, sc.st->current().id);
    else if (!strcmp(c, "back")) sc.st->commit(Action::Back, 0); else if (!strcmp(c, "release")) sc.st->release(); else if (!strcmp(c, "look")) sc.st->look.press(sc.st->lookCanAct(), Look::HoldTicks);
}
static void walk(int n, const std::vector<Event> &script, int end) {
    resetCase(); composeFields = 1; memcpy(screen.field[0] + 20 * 256, backdrop[0], 256 * 152 * 2); ObjScene sc; int id = 0;
    const int step = 1 + n % 3; for (int t = 0; t <= end; ++t) { for (const Event &e : script) if (e.tick == t) act(sc, e.what, id); if (t % step == 0) { sc.tick(step); check(sc, n, t); } }
}
// A white card whose lower edge leans gently: its thin dots stand on the shadow, all of them. The bare backdrop under them was a
// pale line in it, 17 dots long. While it fades, nothing of the shadow may be seen through it.
static void edges() {
    constexpr int RestLift = HeldLift;
    static u16 px[W * H], back[256 * H], got[256 * H]; static u8 al[W * H]; static ObjectUnder::Kept k; const StageShadow::Law law = StageShadow::law(StageShadow::heightOf(Max, Max, RestLift, RestLift), Max, StageShadow::Behind);
    for (int i = 0; i < 256 * H; ++i) back[i] = 0xFBDE; const Rect b{40, 30, 150, 101};
    for (int fades = 0; fades < 2; ++fades) for (int lean : {-1, 0, 1}) {
        memset(al, 0, sizeof al); for (int y = 30; y < 101; ++y) for (int x = 40; x < 150; ++x) { const int thin = 1 + (lean ? (lean > 0 ? x - 40 : 149 - x) / 6 : 30); al[y * W + x] = u8((y < 100 ? 31 : std::min(31, thin)) >> fades); px[y * W + x] = 0xFFFF; }
        memcpy(got, back, sizeof got); k.begin({0, 0, W, H}); ObjectUnder::draw({got, back, nullptr}, px, al, {b.x0, b.y0, b.x1, b.y1}, law, fades ? 0 : 31, k);
        // Beside the edge's row, further out, stands the shadow alone; a dot of the edge that is hardly there looks like it.
        if (!fades && lean) for (int i = 8; i < 40; ++i) { const int x = lean > 0 ? 40 + i : 149 - i, a = al[100 * W + x], under = got[101 * 256 + 32 + x] & 31, dot = got[100 * 256 + 32 + x] & 31, most = under + (31 - under) * a / 31 + 3; if (dot > most) { if (wrong++ < 5) printf("FAIL edges: dot %d of the edge, %d of 31 there, is %d and its shadow %d\n", i, a, dot, under); } }
        if (fades) for (int y = 34; y < 96; ++y) for (int x = 44; x < 146; ++x) if (got[y * 256 + 32 + x] != got[60 * 256 + 32 + 90]) { if (wrong++ < 5) printf("FAIL edges: fading, its shadow shows through at %d,%d\n", x, y); }
    }
    // Two pieces with an opening between them, four rows high, where the outline steps out: the wall in the opening is in shadow.
    memset(al, 0, sizeof al); for (int y = 30; y < 100; ++y) for (int x = 40; x < 150; ++x) if (y < 60 ? x < 100 : y >= 64 || x < 100 || x >= 141) { al[y * W + x] = 31; px[y * W + x] = 0xFFFF; }
    memcpy(got, back, sizeof got); k.begin({0, 0, W, H}); ObjectUnder::draw({got, back, nullptr}, px, al, {40, 30, 150, 100}, law, 31, k);
    for (int y = 60; y < 64; ++y) for (int x = 102; x < 139; ++x) if (got[y * 256 + 32 + x] == back[0]) { if (wrong++ < 5) printf("FAIL edges: no shadow in the opening at %d,%d\n", x, y); }
}
int main(int argc, char **argv) {
    makeArt();
    const int walks = argc > 1 ? atoi(argv[1]) : 40; int n = 0;
    for (n = 0; n < 3; ++n) {   // each of these at every pace
    walk(n, {{0, "folder"}, {1, "attach"}, {80, "enter"}, {200, "none"}}, 260); walk(n, {{0, "folder"}, {1, "attach"}, {80, "back"}, {92, "release"}}, 180); walk(n, {{0, "folder"}, {1, "attach"}, {80, "back"}, {200, "release"}}, 260);
    walk(n, {{0, "folder"}, {40, "folder"}, {60, "folder"}, {80, "folder"}, {84, "folder"}}, 200); walk(n, {{0, "app"}, {90, "folder"}, {150, "app"}, {200, "back"}, {210, "release"}}, 300); walk(n, {{0, "folder"}, {1, "attach"}, {80, "look"}, {120, "none"}}, 180);
    // Home opens on the waiting game, a step off it and back, quickly too, and to a folder; it leaves for good.
    walk(n, {{0, "app"}, {120, "app"}, {200, "folder"}, {300, "none"}}, 380); walk(n, {{0, "app"}, {40, "app"}, {46, "folder"}, {52, "app"}, {58, "folder"}, {120, "look"}}, 240);
    walk(n, {{0, "app"}, {60, "folder"}, {61, "attach"}, {100, "folder"}, {104, "folder"}, {180, "folder"}}, 300);
    }
    const char *all[] = {"folder", "app", "app", "none", "attach", "enter", "back", "release", "look"};
    for (int s = 0; s < walks; ++s) { std::mt19937 r(static_cast<unsigned>(s)); std::vector<Event> e{{0, "folder"}}; for (int t = 2; t < 240; t += 1 + int(r() % 40)) e.push_back({t, all[r() % 9]}); if (s & 1) e[0].what = "app"; walk(n++, e, 260); }
    edges();
    if (straight < pictures / 3) { ++wrong; printf("FAIL: only %ld of %ld pictures straight\n", straight, pictures); }
    printf("%s object_under_test: %ld pictures, %ld straight on the stage\n", wrong ? "FAIL" : "PASS", pictures, straight); return wrong != 0;
}
