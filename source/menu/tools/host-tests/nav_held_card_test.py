#!/usr/bin/env python3
"""The framed picture of a paused game above the row (navHeldCard.h, pausedPrint.h, Kind::Held in navObjectMotion.h).

Drives the REAL NavObject::State and PausedPrint::Slide and checks:

  landing   out of a game the card is the bare picture where the stroke leaves it, and its white grows without a step
            back; out of the quick swap it is whole from the first refresh and stays so
  strip     neighbours pass as one strip: no card that is seen vanishes or jumps (three presses in nine refreshes: 128 dots at most), whatever is pressed at whatever
            moment; the last one pressed stands on its place in the end; a step back turns the strip round where it is,
            and it sets off softly
  folder    entering a folder whose first entry is the held game: the folder stays the stage's object until its own
            opening has played, as with any other game, and only then does the card arrive (the owner's 2026-12-21
            report: the picture covered the opening folder)
  quick     a step away and back at every distance of 1..90 ticks, and long random walks over folder, Back, plaque,
            card and nothing, with Enter and Back at any moment: whatever is wanted last stands there alone in the end
  sanitised address and undefined behaviour, all of it

Three mutants must fail: the stage's hold on an entered folder dropped, a strip with room for two cards, and one that
sets off with a jolt.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"
PROGRAM = r"""
#define NAV_HELD_CARD 1
#include "render_model.h"
#include "pausedPrint.h"
#include <cstdio>
#include <memory>
#include <vector>
using namespace NavObject;
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { if (++failures < 12) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); } } } while (0)
static uint32_t seed = 1; static uint32_t rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static bool stands(const State &s, Kind k, uint32_t id) {
    return s.current().kind == k && s.current().id == id && s.staging().kind == Kind::None && s.presence > Max * 15 / 16;
}
int main() {
    makeArt();
    Source none;
    for (const bool whole : {false, true}) { // its white
        auto s = std::make_unique<State>(); s->landHeld(9); s->held.land(whole); int was = s->held.frame;
        CHECK(was == (whole ? HeldMotion::Whole : 0) && s->presence == Max, "landing: it begins with a white edge of %d", was);
        for (int t = 0; t < 40; ++t) { s->tick(1); CHECK(s->held.frame >= was && s->held.frame - was <= 8, "landing: from %d to %d in one tick", was, s->held.frame); was = s->held.frame; }
        CHECK(was == HeldMotion::Whole && s->held.settled(), "landing: its edge ends at %d", was);
    }
    for (int walk = 0; walk < 600; ++walk) { // the strip: up to five neighbours, a press every 3 to 30 refreshes, to either side, sideways or up and down
        seed = 104729u * (walk + 1); PausedPrint::Slide s; const bool down = walk % 5 == 4; int at = 20, idle = 0, seen[41], ago[41]; std::fill(ago, ago + 41, 0);
        const int far = down ? PausedPrint::Down : PausedPrint::Across, room = down ? 150 : 192; uint32_t up = at;
        for (int f = 0, next = 0; f < 400; ++f) {
            if (f >= next && f < 300) {
                const int side = walk < 5 ? 1 : rnd() % 4 ? 1 - 2 * (walk & 1) : rnd() & 1 ? 1 : -1;
                if (at + side > 1 && at + side < 40) { at += side; s.change(up, at, side, down); up = at; }
                next = f + 3 + rnd() % (walk & 2 ? 6 : 28);
            }
            s.advance(1); idle = s.active() ? 0 : idle + 1; if (!s.active()) { std::fill(ago, ago + 41, 0); continue; }
            int here[41]; bool is[41] = {}; for (const auto &c : s.card) if (c.id) { is[c.id] = true; here[c.id] = down ? s.top(c) : s.left(c); CHECK((down ? s.left(c) : s.top(c)) == 0, "strip: a card leaves the line"); }
            for (int i = 0; i < 41; ++i) {
                if (ago[i] && std::abs(seen[i]) < room - 70) { CHECK(is[i], "strip: walk %d, refresh %d: card %d vanishes at %d", walk, f, i, seen[i]); if (is[i]) CHECK(std::abs(here[i] - seen[i]) <= 128, "strip: card %d jumps by %d", i, here[i] - seen[i]); }
                ago[i] = is[i]; if (is[i]) seen[i] = here[i];
            }
        }
        CHECK(idle > 40 && s.now == up, "strip: walk %d does not come to rest", walk);
        s.change(up, 50, 1, down); int n = 0, last = far, turn = 0; for (; s.active() && n < 90; ++n) { s.advance(1); for (const auto &c : s.card) if (c.id == 50) { const int v = down ? s.top(c) : s.left(c); if (!n) CHECK(last - v <= 16, "strip: it sets off with a jolt of %d dots", last - v); CHECK(v <= last && v >= 0, "strip: a swing"); last = v; } if (n == 5) turn = last; }
        CHECK(!last && n < 26 && turn, "strip: one step takes %d refreshes and ends at %d", n, last);
        s.change(50, 51, 1, down); s.advance(5); int before[2] = {}, after[2] = {}; for (const auto &c : s.card) if (c.id >= 50) before[c.id - 50] = down ? s.top(c) : s.left(c);
        s.change(51, 50, -1, down); for (const auto &c : s.card) if (c.id >= 50) after[c.id - 50] = down ? s.top(c) : s.left(c);
        CHECK(before[0] == after[0] && before[1] == after[1], "strip: a step back moves the cards at once"); s.advance(90);
        for (const auto &c : s.card) if (c.id == 50) CHECK(!(down ? s.top(c) : s.left(c)), "strip: the step back ends elsewhere");
    }
    { // the folder that holds the held game first
        auto card = std::make_unique<State>(), other = std::make_unique<State>();
        int swapCard = -1, swapOther = -1;
        for (State *s : {card.get(), other.get()}) {
            s->select(Kind::Folder, 5, sourceFor(Kind::Folder), false);
            for (int t = 0; t < 200; ++t) s->tick(1);
            CHECK(stands(*s, Kind::Folder, 5), "the folder never arrived");
            s->commit(Action::Enter, 5);
            for (int t = 0; t < 4; ++t) s->tick(1);           // the listing is read meanwhile
#ifdef MUTANT_HOLD
            s->holdSpent = true; s->current().committed = false;
#endif
            if (s == card.get()) s->select(Kind::Held, 9, none, false); else s->select(Kind::App, 77, sourceFor(Kind::App), false);
            int flap = 0;
            for (int t = 0; t < 400; ++t) {
                s->tick(1);
                if (s->current().kind == Kind::Folder) { if (s->presence > Max * 9 / 10) flap = std::max(flap, s->flap); }
                else { int &at = s == card.get() ? swapCard : swapOther; if (at < 0) at = t; }
            }
            CHECK(flap > Max * 9 / 10, "the folder began to leave at %d of %d open", flap, Max);
        }
        CHECK(stands(*card, Kind::Held, 9), "the card never came after the folder");
        CHECK(swapCard >= swapOther - 16, "the card came at tick %d, any other game at %d", swapCard, swapOther);
    }
    for (int gap = 1; gap <= 90; ++gap) for (int to = 0; to < 3; ++to) { // away and back
        auto s = std::make_unique<State>(); s->landHeld(9);
        for (int t = 0; t < 60; ++t) s->tick(1);
        s->held.dir = gap & 1 ? 1 : -1;
        if (to == 0) s->release(); else s->select(to == 1 ? Kind::Folder : Kind::App, 5, sourceFor(to == 1 ? Kind::Folder : Kind::App), false);
        for (int t = 0; t < gap; ++t) s->tick(1);
        s->held.dir = -s->held.dir; s->select(Kind::Held, 9, none, false);
        for (int t = 0; t < 90; ++t) s->tick(1);
        CHECK(stands(*s, Kind::Held, 9) && s->held.settled(), "away for %d ticks (to %d): the card does not stand there again", gap, to);
    }
    for (int walk = 0; walk < 400; ++walk) {
        seed = 7919u * (walk + 1); auto s = std::make_unique<State>(); if (walk & 1) s->landHeld(9);
        Kind k = Kind::Held; uint32_t id = 9;
        for (int step = 0; step < 24; ++step) {
            switch (rnd() % 7) {
                case 0: case 1: k = Kind::Held; id = 9; s->held.dir = rnd() & 1 ? 1 : -1; s->select(k, id, none, false); break;
                case 2: k = Kind::Folder; id = 5 + rnd() % 3; s->select(k, id, sourceFor(k), false); break;
                case 3: k = Kind::App; id = 20 + rnd() % 3; s->select(k, id, sourceFor(k), false); break;
                case 4: k = Kind::None; id = 0; s->select(k, id, none, false); break;
                case 5: s->commit(Action::Back, 0); break;
                case 6: s->commit(Action::Enter, s->current().id); break;
            }
            const int n = rnd() % 40; for (int t = 0; t < n; ++t) s->tick(1);
        }
        k = Kind::Held; id = 9; s->select(k, id, none, false);
        for (int t = 0; t < 400; ++t) s->tick(1);
        CHECK(stands(*s, k, id), "walk %d ends without the card (kind %d, presence %d)", walk, int(s->current().kind), s->presence);
    }
    std::printf(failures ? "%d failures\n" : "ok\n", failures);
    return failures != 0;
}
"""
def build(d, *flags):
    exe = pathlib.Path(d) / ("held%d" % len(flags) + "".join(f for f in flags if f.startswith("-D")).replace("-D", "_"))
    src = pathlib.Path(d) / "held.cpp"; src.write_text(PROGRAM)
    subprocess.run(["clang++", "-std=c++17", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-w", *flags,
                    "-I", str(HERE), "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"), str(src), "-o", str(exe)], check=True)
    return subprocess.run([str(exe)], capture_output=True, text=True)
with tempfile.TemporaryDirectory() as d:
    r = build(d); print(r.stdout + r.stderr[-2000:], end="")
    if r.returncode: sys.exit("nav_held_card_test: FAIL")
    if build(d, "-DMUTANT_HOLD").returncode == 0: sys.exit("nav_held_card_test: FAIL: the mutant passes")
    strip = (ARM9 / "source" / "pausedPrint.h").read_text()
    for name, a, b in [("two", "constexpr int Cards = 4;", "constexpr int Cards = 2;"), ("jolt", "const int most = soft + std::abs(vel) / 4;", "const int most = 1 << 20;")]:
        if strip.count(a) != 1: sys.exit("nav_held_card_test: FAIL: the strip has changed in the source: " + name)
        (pathlib.Path(d) / name).mkdir(); (pathlib.Path(d) / name / "pausedPrint.h").write_text(strip.replace(a, b))
        if "strip:" not in build(d, "-I", str(pathlib.Path(d) / name)).stdout: sys.exit("nav_held_card_test: FAIL: this strip passes: " + name)
print("nav_held_card_test: PASS")
