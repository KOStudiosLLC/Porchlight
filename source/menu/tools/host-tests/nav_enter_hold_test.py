#!/usr/bin/env python3
"""Every folder Enter plays the same whole animation, whatever is inside.

The owner, on v59e36 (2026-09-23): opening a folder of games plays a good
entry animation, but a literally empty folder shows "no animation at all", and
a folder holding only folders (his card's roms, roms/dsi, roms/gba, roms/nds)
is "really brief", "really bad".

Cause: the entered folder stayed on the top screen only while it was the
selection or while its Enter was `committed`, and `committed` let go at ~83%
open (tick 6). After that the folder stayed only for as long as the new
folder's listing took. A folder of games read from the card took long enough
(the leaf opened, arrived and settled: the approved look); an empty folder, a
folder of folders, or any folder listed from RAM answered within a frame or two,
and the folder faded out part open with its arrival squash half gone.

This drives the REAL NavObject::State (navObjectMotion.h is included, not
modelled) through an Enter whose new listing announces its first selection L
ticks after the press, for L = 1..40, for four folders (three games, one game,
empty, three sub-folders) and three first selections (the Back tile, a folder,
nothing), and checks:

  whole     the folder is fully there from the press until its leaf has come to
            rest wide open, and only then fades - for every L and every content
  same      for every listing faster than the open, the whole top-screen motion
            (leaf, travel, presence, squash, anticipation, nod, turn) is the
            same tick for tick: it no longer depends on the listing or on what
            the folder holds
  slow      a listing slower than the open is unchanged: the folder stays while
            it is the selection and fades on the same curve the moment the new
            selection is known
  next      the new folder's first selection takes the stage right behind the
            fade (never stranded), and "nothing selected" clears the stage
  back      B during the Enter still ends it at once: while it is the selection
            (crouch and hop, as before) and after the new listing has already
            answered (it fades at once instead of finishing its open)

Negative controls (run every time): the pre-fix release point (83% open) and a
Back that does not end an Enter still in flight must each fail this test.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, shutil, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parent.parent / "romsel_dsimenutheme" / "arm9"

PROGRAM = r"""
#define NAV_TOP_BACK_ARROW 1   // the menu leaves it out; its rules are still tested here
#include "navObjectMotion.h"
#include "navFolderContents.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
using namespace NavObject;
static uint8_t icons[3][512]; static uint16_t pals[3][16];
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { if (failures < 12) { std::printf("  FAIL: " __VA_ARGS__); std::printf("\n"); } ++failures; } } while (0)

enum Content { Games3, Game1, Empty, Folders3, ContentCount };
static const char *contentName[] = {"three games", "one game", "empty", "three sub-folders"};
enum Next { NextBack, NextFolder, NextNone, NextCount };
static const char *nextName[] = {"the Back tile", "a folder", "nothing"};

static void attach(State &st, Content c) {
    NavFolderContents::Sample smp; smp.ready = true; smp.unknown = false;
    smp.count = c == Games3 || c == Folders3 ? 3 : c == Game1 ? 1 : 0; smp.empty = smp.count == 0;
    for (int i = 0; i < smp.count; ++i) {
        const bool file = c != Folders3;
        smp.children[i].kind = file ? NavFolderContents::Kind::File : NavFolderContents::Kind::Folder;
        smp.children[i].hasIcon = file;
        memcpy(smp.children[i].icon, icons[i], 512); memcpy(smp.children[i].palette, pals[i], 32);
    }
    for (Slot *slot : {&st.staging(), &st.current()}) if (slot->kind == Kind::Folder) st.attachChildren(slot->id, slot->generation, smp);
}
// The folder, selected and settled, with its contents sample landed.
static void settle(State &st, Content c) {
    Source s; st.select(Kind::Folder, 1, s, false); attach(st, c);
    for (int t = 0; t < 150; ++t) st.tick(1);
}
static void announce(State &st, Next n) {
    Source s;
    if (n == NextBack) st.select(Kind::Back, 77, s, false);
    else if (n == NextFolder) st.select(Kind::Folder, 78, s, false);
    else st.release();
}
struct Tick { int kind; uint32_t id; int flap, travel, presence, react, antic, nod, turn; };
static bool same(const Tick &a, const Tick &b) {
    return a.kind == b.kind && a.id == b.id && a.flap == b.flap && a.travel == b.travel && a.presence == b.presence
        && a.react == b.react && a.antic == b.antic && a.nod == b.nod && a.turn == b.turn;
}
static Tick snap(const State &st) {
    const Slot &o = st.current();
    return Tick{int(o.kind), o.id, st.flap, st.travel, st.presence, st.react, st.antic, st.nod, st.turn};
}
// Press A on the folder at tick 0; the new listing announces `n` at tick L.
static std::vector<Tick> enter(Content c, int L, Next n, int ticks = 90) {
    State st; settle(st, c);
    st.commit(Action::Enter, 1);
    std::vector<Tick> out;
    for (int t = 1; t <= ticks; ++t) {
        if (t == L) announce(st, n);
        st.tick(1);
        out.push_back(snap(st));
    }
    return out;
}
// The tick the leaf first rests wide open (flap == Max), 1-based.
static int restOpen(const std::vector<Tick> &tr) {
    for (size_t i = 0; i < tr.size(); ++i) if (tr[i].kind == int(Kind::Folder) && tr[i].id == 1 && tr[i].flap == Max) return int(i) + 1;
    return -1;
}
// The first tick the folder is no longer fully there, and the tick something else holds the stage.
static int fadeFrom(const std::vector<Tick> &tr) {
    for (size_t i = 0; i < tr.size(); ++i) if (!(tr[i].kind == int(Kind::Folder) && tr[i].id == 1) || tr[i].presence < Max) return int(i) + 1;
    return -1;
}
static int leftAt(const std::vector<Tick> &tr) {
    for (size_t i = 0; i < tr.size(); ++i) if (!(tr[i].kind == int(Kind::Folder) && tr[i].id == 1)) return int(i) + 1;
    return -1;
}

int main() {
    for (int i = 0; i < 3; ++i) { memset(icons[i], 0x11 * (i + 1), 512); for (int k = 0; k < 16; ++k) pals[i][k] = uint16_t(0x8000 | (k * 2 + i)); }

    // The reference: three games, a listing far slower than the open.
    const std::vector<Tick> slow = enter(Games3, 60, NextBack);
    const int open = restOpen(slow);
    std::printf("  the leaf rests wide open at tick %d (%d ms) of an Enter\n", open, open * 1000 / 60);
    CHECK(open >= 12 && open <= 24, "the leaf came to rest open at tick %d: the open itself changed", open);
    CHECK(fadeFrom(slow) == 60, "with a slow listing the folder did not stay until the new selection (faded at %d)", fadeFrom(slow));

    // ------------------------------------------------ whole, same, next
    // The papers are the folder's contents and the folder catches their landings
    // (its nod, squash and dip), so those small motions are per content by
    // design. The Enter itself - leaf, travel, presence, turn - is not.
    std::vector<Tick> ref[NextCount], fast[ContentCount][NextCount];
    for (int n = 0; n < NextCount; ++n) ref[n] = enter(Games3, 1, Next(n));
    for (int c = 0; c < ContentCount; ++c) for (int n = 0; n < NextCount; ++n) fast[c][n] = enter(Content(c), 1, Next(n));
    for (int c = 0; c < ContentCount; ++c) for (int n = 0; n < NextCount; ++n) {
        int diff = -1;
        for (size_t t = 0; t < ref[n].size() && diff < 0; ++t) {
            const Tick &a = fast[c][n][t], &b = ref[n][t];
            if (a.kind != b.kind || a.id != b.id || a.flap != b.flap || a.travel != b.travel || a.presence != b.presence || a.turn != b.turn) diff = int(t) + 1;
        }
        CHECK(diff < 0, "%s, next %s: the Enter (leaf, travel, presence, turn) differs from a folder of games at tick %d", contentName[c], nextName[n], diff);
    }
    for (int c = 0; c < ContentCount; ++c) for (int n = 0; n < NextCount; ++n) for (int L = 1; L <= 40; ++L) {
        const std::vector<Tick> tr = enter(Content(c), L, Next(n));
        const int ro = restOpen(tr), ff = fadeFrom(tr), gone = leftAt(tr);
        CHECK(ro == open, "%s, listing at tick %d, next %s: the leaf rested open at tick %d (want %d)", contentName[c], L, nextName[n], ro, open);
        CHECK(ff >= open, "%s, listing at tick %d, next %s: the folder faded at tick %d, before its leaf had opened (tick %d)", contentName[c], L, nextName[n], ff, open);
        CHECK(ff == std::max(L, open), "%s, listing at tick %d, next %s: the folder began to fade at tick %d (want %d)", contentName[c], L, nextName[n], ff, std::max(L, open));
        CHECK(gone > 0 && gone <= std::max(L, open) + 16, "%s, listing at tick %d, next %s: the folder held the stage until tick %d", contentName[c], L, nextName[n], gone);
        if (L <= open) {
            int diff = -1;
            for (size_t t = 0; t < tr.size(); ++t) if (!same(tr[t], fast[c][n][t])) { diff = int(t) + 1; break; }
            CHECK(diff < 0, "%s, listing at tick %d, next %s: the top screen differs from the fastest listing at tick %d", contentName[c], L, nextName[n], diff);
        } else {
            // slow: the fade is the same curve, from the moment the selection moved
            int bad = -1;
            for (int t = L; t < L + 12 && t <= int(tr.size()); ++t)
                if (tr[t - 1].presence != fast[c][n][open + (t - L) - 1].presence) { bad = t; break; }
            CHECK(bad < 0, "%s, listing at tick %d, next %s: the fade is not the usual curve (tick %d)", contentName[c], L, nextName[n], bad);
        }
        if (n == NextBack) CHECK(tr.back().kind == int(Kind::Back) && tr.back().presence == Max, "%s, listing at tick %d: the Back tile never took the stage", contentName[c], L);
        if (n == NextFolder) CHECK(tr.back().kind == int(Kind::Folder) && tr.back().id == 78 && tr.back().presence == Max, "%s, listing at tick %d: the new folder's first folder never took the stage", contentName[c], L);
        if (n == NextNone) CHECK(tr.back().kind == int(Kind::None) && tr.back().presence == 0, "%s, listing at tick %d: nothing selected, yet the stage was not cleared", contentName[c], L);
    }

    // ------------------------------------------------ back
    // (a) B while the folder is still the selection (before the listing): the
    // crouch-and-hop Back, which supersedes the Enter; the parent's own folder
    // (the same one) comes back, shut.
    {
        State st; settle(st, Empty); st.commit(Action::Enter, 1);
        st.tick(1); st.tick(1);
        st.commit(Action::Back, 0);
        CHECK(st.leaving && !st.current().committed, "B during an Enter, still the selection: no crouch, or the Enter still held");
        Source s; st.select(Kind::Folder, 2, s, false);
        int swap = -1; for (int t = 0; t < 120 && swap < 0; ++t) { st.tick(1); if (st.current().id == 2) swap = t; }
        CHECK(swap >= 0, "B during an Enter still swinging open left the folder stranded on stage");
    }
    // (b) B after the new listing has already answered (the folder is on its way
    // out, finishing its open): the Enter ends at once - it fades now, not after
    // the open - and B does not crouch a folder that is not the selection.
    for (int bAt = 2; bAt < 16; ++bAt) {
        State st; settle(st, Folders3); st.commit(Action::Enter, 1);
        Source s;
        for (int t = 1; t < bAt; ++t) { if (t == 1) st.select(Kind::Back, 77, s, false); st.tick(1); }
        st.commit(Action::Back, 0);
        CHECK(!st.current().committed && !st.leaving, "B at tick %d after the listing: the Enter still held (%d) or the folder crouched (%d)", bAt, st.current().committed, st.leaving);
        st.tick(1); st.tick(1);
        CHECK(st.presence < Max, "B at tick %d after the listing: the folder stayed to finish its open", bAt);
    }

    if (failures) { std::printf("FAIL: %d check(s)\n", failures); return 1; }
    std::printf("PASS\n"); return 0;
}
"""

NEGATIVE = [
    # (file, old, new, what must fail)
    ("navObjectMotion.h",
     "if (current().kind != Kind::None && (flapTarget != Max || (flap == Max && flapVel == 0))) current().committed = false;",
     "if (current().kind != Kind::None && flap >= Max - Max / 6) current().committed = false;",
     "the pre-fix release at 83% open (v59e36)"),
    ("navObjectMotion.h",
     "{ current().committed = false; returnPending = true; return; }",
     "{ returnPending = true; return; }",
     "a Back that leaves an Enter in flight holding the stage"),
]


def run_program(arm9):
    with tempfile.TemporaryDirectory() as td:
        cpp = pathlib.Path(td) / "t.cpp"; cpp.write_text(PROGRAM)
        exe = pathlib.Path(td) / "t"
        cc = subprocess.run(["c++", "-std=gnu++17", "-O2", "-fpermissive", "-w",
                             "-I", str(arm9 / "source"), "-I", str(arm9 / "include"), "-o", str(exe), str(cpp)],
                            capture_output=True, text=True)
        if cc.returncode:
            return 2, (cc.stdout + cc.stderr)[:4000]
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


def negative_controls():
    bad = 0
    for fname, old, new, what in NEGATIVE:
        with tempfile.TemporaryDirectory() as td:
            copy = pathlib.Path(td) / "arm9"
            shutil.copytree(ARM9 / "source", copy / "source", ignore=shutil.ignore_patterns("*.o", "*.d"))
            shutil.copytree(ARM9 / "include", copy / "include")
            f = copy / "source" / fname
            text = f.read_text()
            if old not in text:
                print(f"  negative control '{what}': mutation site not found in {fname}"); bad += 1; continue
            f.write_text(text.replace(old, new, 1))
            rc, out = run_program(copy)
            if rc == 0:
                print(f"  negative control '{what}': the mutated header PASSED - the test does not guard it"); bad += 1
            elif rc == 2:
                print(f"  negative control '{what}': did not compile\n{out}"); bad += 1
            else:
                first = next((l.strip() for l in out.splitlines() if "FAIL:" in l), "")
                print(f"  negative control '{what}': fails as it must ({first})")
    return bad


def main():
    rc, out = run_program(ARM9)
    print(out, end="")
    if rc == 2:
        sys.exit("FAIL: test program did not compile")
    bad = negative_controls()
    if rc or bad:
        print("FAIL" + (f": {bad} negative control(s) did not fail" if bad else ""))
        sys.exit(1)
    print(f"PASS: every folder Enter opens all the way and settles before it fades, the same tick for tick for any content and any listing time; B still ends it; {len(NEGATIVE)} negative controls fail as they must")


if __name__ == "__main__":
    main()
