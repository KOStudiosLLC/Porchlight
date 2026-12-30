#!/usr/bin/env python3
"""Does every surface of the folder read as what it is?

The owner, 2026-09-22, on stills of the Back charge: "can I like see through
that top left corner of that card?" and "is the folder having some kind of like
connected flap that connects the ... back and the front slabs together ... like
accordion ... the gray part underneath ... If that was supposed to be something
... make it more visually obvious ... If it's not intentional, then you need to
fix it". Both were shading, not geometry:

  - the card's top edge was painted in the FOLDER's lit-edge colour (m.top), and
    the depth that made it one pixel at the rest camera projected to 2-4 px
    whenever the folder leaned back, so a white card wore a grey band and its
    corner read as a hole;
  - the back leaf's inside, seen through the open side of the V, was painted at
    full brightness between two dark edges, so it read as a grey gusset.

This drives the REAL header (navObjectMotion.h is included, not modelled) and
checks:

  shadows   ONE light for the whole object (from the right, a little above and
            in front - the owner's pick, 2026-09-22), and real cast shadows: the
            front leaf and every card cast onto the back leaf, and each card onto
            the cards behind it (never onto the ones in front). The leftmost
            card's shadow shows BESIDE it (the owner: "I don't see a shadow behind
            the leftmost card"), paper takes a lighter shadow than the leaf, and
            through every motion each shadow stays attached to its caster - it
            never pops or lags a frame behind.
  paper     every sheet's top edge is painted in the PAPER's tone, not the
            folder's, and is never taller than about one pixel where it was
            deepened, through select, idle, the Back crouch/charge/hop and Enter
  budget    with 0, 1, 2 or 3 papers, through every transition, the faces never
            overflow the batch and the shadow outlines stay within their sets
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace NavObject;
static int hsin(int a) { return int(std::lround(std::sin((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static int hcos(int a) { return int(std::lround(std::cos((a & 32767) * 6.283185307179586 / 32768.0) * 4096)); }
static const Trig trig{hsin, hcos};
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

static uint8_t icons[3][512]; static uint16_t pals[3][16];
static Source folder() { Source s; s.childCount = 0; return s; }
static void attachN(State &st, int count) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = count; smp.empty = count == 0; smp.unknown = false;
    for (int i = 0; i < count; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    bool done = false;
    for (Slot *slot : {&st.staging(), &st.current()}) if (!done && slot->kind == Kind::Folder) done = st.attachChildren(slot->id, slot->generation, smp);
    if (!done) { std::printf("FAIL: no folder slot to attach children to\n"); std::exit(1); }
}
static std::vector<uint16_t> pixels(GameCaseRaster::Pixels); static std::vector<uint8_t> alpha(GameCaseRaster::Pixels);
static Batch batch;
static void attach3(State &st) { attachN(st, 3); }

struct PaperStats { int frames = 0, edges = 0, wrongTone = 0, tallest = 0, tallestTick = -1, rims = 0, wrongRim = 0, overflows = 0, mostFaces = 0; };
static void inspect(const State &st, int tick, PaperStats &ps) {
    paint(st, batch, trig, pixels.data(), alpha.data(), Rect{0, 0, Width, Height});
    ++ps.frames; if (batch.overflowed) ++ps.overflows; ps.mostFaces = std::max(ps.mostFaces, batch.count);
    const Materials &m = st.current().m;
    for (int f = 0; f < batch.count; ++f) {
        const Face &fc = batch.faces[f];
        for (int i = 0; i < Source::MaxChildren; ++i) {
            if (fc.depth == LayerStep + 16 * i + 4) {          // sheet i's top edge
                ++ps.edges;
                if (fc.solid != GameCaseRaster::light(m.paper, SheetEdgeShade, 0)) ++ps.wrongTone;
                const int h = std::max(std::abs(fc.p[3].y - fc.p[0].y), std::abs(fc.p[2].y - fc.p[1].y));
                if (h > ps.tallest) { ps.tallest = h; ps.tallestTick = tick; }
            }
        }
    }
}

int main() {
    for (int i = 0; i < 3; ++i) { memset(icons[i], 0x11 * (i + 1), 512); for (int k = 0; k < 16; ++k) pals[i][k] = uint16_t(0x8000 | (k * 2 + i)); }

    // ------------------------------------------------------------------ one light, real shadows
    CHECK(StageLight::X < 0 && StageLight::Z > 0, "the light must come from the right and the front (travel -x, +z): the materials are lit from there");
    CHECK(std::abs(StageLight::Y) <= std::abs(StageLight::X), "the light is too steep (y %d vs x %d): the cards' shadows fall behind the front leaf instead of beside them", StageLight::Y, StageLight::X);
    { const int64_t len2 = int64_t(StageLight::X) * StageLight::X + int64_t(StageLight::Y) * StageLight::Y + int64_t(StageLight::Z) * StageLight::Z;
      CHECK(std::abs(len2 - int64_t(4096) * 4096) < 4096 * 16, "StageLight is not a Q12 unit vector (length^2 %lld)", (long long)len2); }
    CHECK(PaperUmbraShade > UmbraShade && PaperPenumbraShade > PenumbraShade, "paper must take a lighter shadow than the leaf, or the art goes muddy");
    CHECK(PenumbraShade > UmbraShade && UmbraShade > 0 && PenumbraShade < 32, "penumbra must sit between lit and umbra");
    // 2026-12-17: the papers take no cast shadow (two flat tones with a hard edge cut
    // through the pictures; the owner: "how off it looks with the shadows there").
    CHECK(!PaperShadows && PaperUmbraShade == 32 && PaperPenumbraShade == 32, "the papers must take no cast shadow: a hard-edged tone across a picture reads as a fault");
    CHECK(!NAV_FOLDER_SHEET_CONTACT, "the old contact rims are back on top of the real shadows (they double up)");
    {
        State st; st.select(Kind::Folder, 1, folder(), false); attach3(st);
        for (int t = 0; t < 120; ++t) st.tick(1);
        paint(st, batch, trig, pixels.data(), alpha.data(), Rect{0, 0, Width, Height});
        const ShadowSet &back = batch.sets[0];
        CHECK(back.count == 8, "the back leaf should receive 8 outlines at rest (front leaf + 3 cards, umbra and penumbra each), got %d", back.count);
        CHECK(batch.sets[1].count <= 6 && batch.sets[2].count <= 4 && batch.sets[3].count <= 2, "a card received a shadow from a card behind it (sets %d/%d/%d)", batch.sets[1].count, batch.sets[2].count, batch.sets[3].count);
        // each card's umbra on the back leaf reaches out past the card's own left edge
        for (int i = 0; i < 3; ++i) {
            const ShadowPoly &um = back.poly[2 + 2 * i + 1];
            int cardX0 = INT32_MAX;
            for (int f = 0; f < batch.count; ++f) if (batch.faces[f].depth == LayerStep + 16 * i + 2) for (int k = 0; k < batch.faces[f].n; ++k) cardX0 = std::min(cardX0, batch.faces[f].p[k].x);
            if (cardX0 == INT32_MAX) continue;                           // card not drawn at this pose
            CHECK(um.x0 < cardX0 - 256, "card %d's shadow on the back leaf does not show beside it (shadow from x %.1f, card from x %.1f)", i, um.x0 / 256.0, cardX0 / 256.0);
        }
    }
    // Shadows stay attached through every motion: frame to frame, each card's
    // shadow on the back leaf moves with its card (within 3 px of the card's own
    // move), never popping or lagging.
    {
        State st; st.select(Kind::Folder, 1, folder(), false); attach3(st);
        int prevS = INT32_MIN, prevC = INT32_MIN, worst = 0, worstT = -1, frames = 0, worstIdle = 0, worstIdleT = -1;
        auto sample = [&](int t) {
            paint(st, batch, trig, pixels.data(), alpha.data(), Rect{0, 0, Width, Height});
            if (batch.sets[0].count < 4) { prevS = INT32_MIN; return; }
            const ShadowPoly &um = batch.sets[0].poly[3];                // card 0's umbra (never clipped: the whole card casts)
            // the paper's TOP-LEFT corner (its first vertex): it does not move when the
            // lip clips the sheet's foot, so it tracks the sheet itself
            int cardX0 = INT32_MAX; for (int f = 0; f < batch.count; ++f) if (batch.faces[f].depth == LayerStep + 2) cardX0 = batch.faces[f].p[0].x;
            if (cardX0 == INT32_MAX) { prevS = INT32_MIN; return; }
            if (prevS != INT32_MIN) { const int d = std::abs((um.x0 - prevS) - (cardX0 - prevC)); if (d > worst) { worst = d; worstT = t; } if (t >= 80 && t < 200 && d > worstIdle) { worstIdle = d; worstIdleT = t; } ++frames; }
            prevS = um.x0; prevC = cardX0;
        };
        int t = 0;
        for (; t < 200; ++t) { st.tick(1); sample(t); }                 // arrive, idle, pops
        st.commit(Action::Back, 0);
        for (int k = 0; k < 40; ++k, ++t) { st.tick(1); sample(t); }    // crouch, charge
        st.select(Kind::Folder, 2, folder(), false); attach3(st);
        for (int k = 0; k < 120; ++k, ++t) { st.tick(1); sample(t); }   // hop, next arrives
        st.commit(Action::Enter, st.current().id);
        for (int k = 0; k < 60; ++k, ++t) { st.tick(1); sample(t); }    // Enter
        std::printf("shadows: %d frames tracked, worst detachment %.2f px (tick %d), at rest/idle %.2f px (tick %d)\n", frames, worst / 256.0, worstT, worstIdle / 256.0, worstIdleT);
        CHECK(frames > 200, "too few frames tracked to judge the shadows' motion (%d)", frames);
        // At rest and through the idle life (sway, bob, pops) a shadow must sit
        // still against its card: any frame-to-frame slip there is a pop.
        CHECK(worstIdle <= 384, "at rest a card's shadow slipped %.2f px against its card in one frame (tick %d): it jitters", worstIdle / 256.0, worstIdleT);
        // In the authored transitions the geometry itself moves fast - Back's hop
        // claps the flap shut and each card swings back toward the leaf, so its
        // shadow closes in on it - but never by a jump no motion explains.
        CHECK(worst <= 8 * 256, "a card's shadow moved %.2f px away from its card in one frame (tick %d): it popped", worst / 256.0, worstT);
    }

    // ------------------------------------------------------------------ paper edges and rims, through the real transitions
    PaperStats ps;
    for (int papers = 3; papers >= 0; --papers) {
        State st; st.select(Kind::Folder, 1, folder(), false); attachN(st, papers);
        int t = 0;
        for (; t < 150; ++t) { st.tick(1); inspect(st, t, ps); }                      // arrive, settle, idle
        st.commit(Action::Back, 0);
        for (int k = 0; k < 40; ++k, ++t) { st.tick(1); inspect(st, t, ps); }         // crouch, charge
        st.select(Kind::Folder, 2, folder(), false); attachN(st, papers);
        for (int k = 0; k < 90; ++k, ++t) { st.tick(1); inspect(st, t, ps); }         // hop away, next folder arrives
        st.commit(Action::Enter, st.current().id);
        for (int k = 0; k < 60; ++k, ++t) { st.tick(1); inspect(st, t, ps); }         // Enter swings open
    }
    std::printf("paper: %d frames, %d sheet edges, tallest %.2f px (tick %d)\n", ps.frames, ps.edges, ps.tallest / 256.0, ps.tallestTick);
    // The chosen 14-degree camera makes most thin caps edge-on or back-facing:
    // 72 survive culling in this complete 1360-frame motion drive (Today: >300).
    // Keep both views covered and prove below that absent caps, wrong material,
    // and an uncapped grey band cannot pass merely because fewer caps are visible.
    CHECK(ps.frames == 1360, "incomplete paper motion drive (%d frames)", ps.frames);
    CHECK(ps.edges > (NAV_SHARED_CAMERA ? 300 : 60), "too few sheet edges were drawn to judge (%d)", ps.edges);
    CHECK(ps.wrongTone == 0, "%d sheet edges were not in the paper's own tone (the folder's grey on a white card reads as a hole)", ps.wrongTone);
    CHECK(ps.tallest <= 320, "a sheet's top edge stood %.2f px tall at tick %d: a band, not an edge", ps.tallest / 256.0, ps.tallestTick);

    std::printf("budget: at most %d of %d faces in a frame, %d overflows\n", ps.mostFaces, MaxFaces, ps.overflows);
    CHECK(ps.overflows == 0, "the face batch overflowed in %d frames: a folder would lose faces", ps.overflows);
    CHECK(ps.mostFaces <= MaxFaces - 8, "only %d faces of headroom left in the busiest frame", MaxFaces - ps.mostFaces);

    int mostSet = 0; for (const ShadowSet &ss : batch.sets) mostSet = std::max(mostSet, ss.count);
    CHECK(mostSet <= 8, "a shadow set overflowed (%d outlines)", mostSet);

    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""
def run_program(td, shared, source=None):
    cpp = td / "t.cpp"; cpp.write_text(PROGRAM)
    includes = []
    if source is not None:
        mutated = td / "mutant"; mutated.mkdir(exist_ok=True)
        (mutated / "navObjectMotion.h").write_text(source)
        includes = ["-I", str(mutated)]
    exe = td / "t"
    flags = ["-DNAV_SHARED_CAMERA=1"] if shared else []
    cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w", *flags,
                         *includes, "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"),
                         "-o", str(exe), str(cpp)], capture_output=True, text=True)
    if cc.returncode:
        print((cc.stdout + cc.stderr)[:4000]); sys.exit("FAIL: test program did not compile")
    return subprocess.run([str(exe)], capture_output=True, text=True)

with tempfile.TemporaryDirectory() as scratch:
    td = pathlib.Path(scratch)
    for shared in (False, True):
        r = run_program(td, shared)
        print("camera:", "Today" if shared else "chosen")
        print(r.stdout + r.stderr, end="")
        if r.returncode:sys.exit(r.returncode)
    original = (ARM9 / "source/navObjectMotion.h").read_text()
    edge = "b.order = LayerStep + 16 * i + 4; faceS(b, pose, edge, 4, nullptr, GameCaseRaster::light(m.paper, SheetEdgeShade, 0));"
    cap = "if (h > 256) deep = std::max(SheetThick * Sub, int(int64_t(total) * 256 / h) - SheetThick * Sub);"
    for name, shared, old, new, expected in (
        ("missing selected caps", False, edge, "b.order = LayerStep + 16 * i + 4;", "too few sheet edges"),
        ("wrong selected material", False, edge, edge.replace("GameCaseRaster::light(m.paper, SheetEdgeShade, 0)", "m.top"), "sheet edges were not in the paper"),
        ("uncapped thickness", True, cap, "(void)h; (void)total;", "a band, not an edge"),
    ):
        assert original.count(old) == 1, (name, "stale mutation")
        r = run_program(td, shared, original.replace(old, new))
        assert r.returncode and expected in r.stdout, (name, "not caught", r.stdout, r.stderr)
        print("PASS negative control:", name)
    print("PASS folder surfaces: complete motion in chosen and shared cameras; all three negative controls caught")
