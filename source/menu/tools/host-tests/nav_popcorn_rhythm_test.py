#!/usr/bin/env python3
"""The folder papers' idle life keeps the owner's rhythm.

The owner, 2026-09-22, over two rounds. First: the pops are "popcorn eagerly
waiting, almost begging the user to play with them", but "it can't be overly
aggressive/constant jumping, it's gotta feel cozy and natural". Then, on the
console, of a first cut that jumped 8-11 px, straight up, one card at a time,
every 2.5-5.5 s: "just jump straight up in a very unnatural way", "a bit too
high", "they always all jump the same height which feels off", "only one card
at a time", and the intro "is just too slow".

This drives the REAL NavObject::State (the header is included, not modelled)
through a minute of hovering a three-item folder, then an Enter, then a
deselect, and holds those words to numbers:

  quick intro  every paper has landed and settled within 0.75 s
  eager        the first hop within 1-6 s of settling
  not too high no hop above 7.5 px (2100 lift); most at or under 4 px
  not the same heights spread by at least 1.5 px across the minute
  not straight every hop drifts sideways and leans (roll) while in the air
  not alone    some hop overlaps another paper's (a chain or a bump)...
  not constant ...but chained hops stay the minority, and never more than
               three papers are up at once
  cozy         after 30 s of hovering, primary moments are >= 2.8 s apart
  settled      between moments the papers' OWN springs are at rest: seated,
               square, in their slots (the owner saw the cards "shaking
               constantly... while not popcorn jumping" - a drift spring that
               never settled kept every paper oscillating by 1/16 unit). The
               folder itself keeps the family's slow idle sway, which moves the
               papers with it as one body; that is not what this checks.
  in place     no paper leaves its seat inside an open folder, and nothing new
               starts once the folder is no longer the selection
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace NavObject;
static uint8_t icons[3][512]; static uint16_t pals[3][16];
static Source folder() { Source s; s.childCount = 0; return s; }   // material defaults: motion only, nothing painted
static void attach3(State &st) {
    NavFolderContents::Sample smp; smp.ready = true; smp.count = 3; smp.empty = false; smp.unknown = false;
    for (int i = 0; i < 3; ++i) { smp.children[i].kind = NavFolderContents::Kind::File; smp.children[i].hasIcon = true;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32); }
    bool done = false;
    for (Slot *slot : {&st.staging(), &st.current()}) if (!done && slot->kind == Kind::Folder) done = st.attachChildren(slot->id, slot->generation, smp);
    if (!done) { std::printf("FAIL: no folder slot to attach children to\n"); std::exit(1); }
}
struct Pop { int start, sheet, peak; };
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); ++failures; } } while (0)

int main() {
    for (int i = 0; i < 3; ++i) { memset(icons[i], 0x11 * (i + 1), 512); for (int k = 0; k < 16; ++k) pals[i][k] = uint16_t(0x8000 | (k * 2 + i)); }
    // ---------------------------------------------------------- a minute of hovering
    State st; st.select(Kind::Folder, 1, folder(), false); attach3(st);
    const int T = 3600; std::vector<std::array<int, 9>> rec(T);   // lift, shift, spin per sheet
    std::vector<uint32_t> key(T);
    for (int t = 0; t < T; ++t) { st.tick(1); key[t] = st.paintKey(); for (int i = 0; i < 3; ++i) { rec[t][i] = st.current().sheetLift[i]; rec[t][3 + i] = st.current().sheetShift[i]; rec[t][6 + i] = st.current().sheetSpin[i]; } }
    int rest[3]; for (int i = 0; i < 3; ++i) rest[i] = Max + PaperPeek[2][i];
    int settled = -1;
    for (int t = 20; t < T && settled < 0; ++t) {
        bool calm = true;
        for (int k = t; k < t + 20 && k < T && calm; ++k) for (int i = 0; i < 3; ++i) if (std::abs(rec[k][i] - rest[i]) > 20) calm = false;
        if (calm) settled = t;
    }
    CHECK(settled >= 0 && settled <= 45, "the intro settled at %.2f s (want <= 0.75 s: \"too slow\")", settled / 60.0);
    struct Hop { int start, sheet, peak, drift, lean; };
    std::vector<Hop> hops;
    for (int i = 0; i < 3; ++i) {
        bool up = false; Hop h{};
        for (int t = std::max(settled, 0); t < T; ++t) {
            const int d = rec[t][i] - rest[i];
            if (!up && d > 150) { up = true; h = {t, i, d, 0, 0}; }
            else if (up) {
                h.peak = std::max(h.peak, d); h.drift = std::max(h.drift, std::abs(rec[t][3 + i])); h.lean = std::max(h.lean, std::abs(rec[t][6 + i]));
                if (d <= 20) { hops.push_back(h); up = false; }
            }
        }
    }
    std::sort(hops.begin(), hops.end(), [](const Hop &a, const Hop &b) { return a.start < b.start; });
    // hops the size of a sympathy bump (under ~1.2 px) are not moments of their own
    std::vector<Hop> real; for (auto &h : hops) if (h.peak > 330) real.push_back(h);
    int chained = 0, maxUp = 0;
    for (size_t k = 1; k < real.size(); ++k) if (real[k].start - real[k - 1].start < 30) ++chained;
    for (int t = std::max(settled, 0); t < T; ++t) { int up = 0; for (int i = 0; i < 3; ++i) if (rec[t][i] - rest[i] > 150) ++up; maxUp = std::max(maxUp, up); }
    std::vector<int> px; for (auto &h : real) px.push_back(h.peak);
    std::sort(px.begin(), px.end());
    std::printf("  intro settled at %.2f s; %zu hops in 60 s (%d chained); at most %d up at once\n", settled / 60.0, real.size(), chained, maxUp);
    std::printf("  heights px:"); for (auto &h : real) std::printf(" %.1f", h.peak / 280.0); std::printf("\n");
    CHECK(real.size() >= 6, "only %zu hops in a minute (the papers should feel alive)", real.size());
    if (!real.empty()) {
        const double first = (real[0].start - settled) / 60.0;
        CHECK(first >= 1.0 && first <= 6.0, "first hop %.2f s after settling (want 1-6 s)", first);
        CHECK(px.back() <= 2100, "a hop rose %.1f px (want <= 7.5 px: \"a bit too high\")", px.back() / 280.0);
        CHECK(px[px.size() / 2] <= 1120, "the median hop is %.1f px (want most at or under 4 px)", px[px.size() / 2] / 280.0);
        CHECK(px.back() - px.front() >= 420, "heights span only %.1f px (want >= 1.5 px: \"always all jump the same height\")", (px.back() - px.front()) / 280.0);
    }
    for (auto &h : real) {
        CHECK(h.drift >= 6, "the hop at %.1f s went straight up (sideways drift %d/16 unit)", h.start / 60.0, h.drift);
        CHECK(h.lean >= 60, "the hop at %.1f s did not lean (roll %d)", h.start / 60.0, h.lean);
    }
    CHECK(chained >= 1, "no hop ever overlapped another paper's (\"only one card at a time\")");
    CHECK(chained * 5 <= int(real.size()) * 2, "%d of %zu hops were chained (chains must stay the minority)", chained, real.size());
    CHECK(maxUp <= 3, "%d papers up at once", maxUp);
    // still between moments: a frame whose papers are all at rest (seated, square,
    // in their slots) and whose neighbours are too must not change the paint key
    int restFrames = 0, keyMoves = 0;
    for (int t = std::max(settled, 1) + 3; t < T - 3; ++t) {
        bool atRest = true;
        for (int k = t - 3; k <= t + 3 && atRest; ++k) for (int i = 0; i < 3; ++i)
            if (rec[k][i] != rest[i] || rec[k][3 + i] != 0 || rec[k][6 + i] != 0) atRest = false;
        if (!atRest) continue;
        ++restFrames; if (key[t] != key[t - 1]) ++keyMoves;
    }
    (void)keyMoves;   // the paint key follows the family's idle sway; the papers' own state is what must settle
    std::printf("  frames with every paper exactly at rest: %d of the minute\n", restFrames);
    CHECK(restFrames > 1200, "only %d frames with the papers at rest in a minute (a spring that never settles?)", restFrames);
    // primary moments after 30 s: >= 2.8 s apart
    int lastMoment = -1;
    for (auto &h : real) {
        if (lastMoment >= 0 && h.start - lastMoment >= 30 && lastMoment > 30 * 60) CHECK(h.start - lastMoment >= 168, "moments %.2f s apart after 30 s (want >= 2.8 s: settling in)", (h.start - lastMoment) / 60.0);
        if (lastMoment < 0 || h.start - lastMoment >= 30) lastMoment = h.start;
    }

    // ---------------------------------------------------------- Enter: seated, still
    State en; en.select(Kind::Folder, 1, folder(), false); attach3(en);
    for (int t = 0; t < 240; ++t) en.tick(1);
    en.commit(Action::Enter, en.current().id);
    int offSeat = 0;
    for (int t = 0; t < 900; ++t) { en.tick(1); if (t > 60) for (int i = 0; i < 3; ++i) if (std::abs(en.current().sheetLift[i] - Max) > 60) ++offSeat; }
    CHECK(offSeat == 0, "%d paper-frames off the seat inside an open folder (want 0: no pops once opened)", offSeat);

    // ---------------------------------------------------------- deselect: nothing new starts
    State de; de.select(Kind::Folder, 1, folder(), false); attach3(de);
    for (int t = 0; t < 300; ++t) de.tick(1);
    de.release();
    int started = 0; int prev[3]; for (int i = 0; i < 3; ++i) prev[i] = de.current().sheetLift[i];
    for (int t = 0; t < 600; ++t) { de.tick(1); for (int i = 0; i < 3; ++i) { const int v = de.current().sheetLift[i]; if (t > 20 && v > prev[i] + 150) ++started; prev[i] = v; } }
    CHECK(started == 0, "a paper was launched %d time(s) after the folder stopped being the selection", started);

    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM.replace("#include <vector>", "#include <vector>\n#include <array>"))
    exe = pathlib.Path(td) / "t"
    cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w",
                         "-I", str(ARM9 / "source"), "-I", str(ARM9 / "include"), "-o", str(exe), str(cpp)],
                        capture_output=True, text=True)
    if cc.returncode:
        print((cc.stdout + cc.stderr)[:4000]); sys.exit("FAIL: test program did not compile")
    r = subprocess.run([str(exe)], capture_output=True, text=True)
    print(r.stdout + r.stderr, end="")
    sys.exit(r.returncode)
