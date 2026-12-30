#!/usr/bin/env python3
"""Plain paper is laid down a tint at a time (caseBody.h, oneTint and tinted), its icon looked up as ever.

Compiles the REAL drawing, CaseStage::closed on casePlain.h's own paper, and draws every pose twice: told that the front is plain
paper, and not told. Every dot of the stage must be the same, with the film's gleam on it, turned, tilted, near and far.
Then the way it is meant to go: at the case's rest at least LEAST dots of the cover's nine thousand must have been laid down as one tint.
Breaks that must each be caught: see CONTROLS."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess
import sys
import tempfile
from pathlib import Path

S = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source"
LEAST = 5000
CONTROLS = (("the icon a texel wider than told", "IconFrom = 32, IconTo = 96", "IconFrom = 40, IconTo = 88"),
            ("two tints taken for one", "if (p.flat[v0] != p.flat[v1]) return -1;", ""),
            ("the light's half steps the wrong way round", "if ((x + p.flip) & 1) std::swap(a, b);", ""),
            ("the four shares more than the light", "if (a < 0) { (b > c ? b : c) += a; a = 0; }", ""),
            ("no light on the whole row", "tinted(out, x1 - x0, p, x0, c); lights(); return; }", "tinted(out, x1 - x0, p, x0, c); return; }"))
MAIN = r'''
#include <cstdio>
inline long laid = 0;   // dots laid down as one tint (the counting copy)
#include "caseStage.h"
#include "caseMove.h"
#include "casePlain.h"
using namespace CaseBody;
static constexpr int W = 256, H = 192, Row = CaseStage::Row, Tall = CaseStage::Rows;
static uint16_t stage[W * H], wall[W * H], shot[2][W * H], cover[128 * 128 * 2 + 16 * 128];
static uint32_t strength[StageUnder::Kept::Room / 4 + 1]; static int16_t solidLeft[Tall], solidRight[Tall];
static StageCompose::Covered covered; static StageUnder::Kept kept; static CasePlain::Paper paper;
static void picture(const Pose &p, const uint16_t *flat, uint16_t *to) {
    for (auto &c : stage) c = 0x801F;
    kept.valid = false; kept.strength = strength; for (int y = 0; y < Tall; ++y) { covered.x0[y] = -CaseStage::Column; covered.x1[y] = W - CaseStage::Column; }
    CaseStage::To t{stage + Row * W + CaseStage::Column, nullptr, wall + Row * W + CaseStage::Column, nullptr, covered, kept, StageShadow::law(0, 0, StageShadow::Behind), solidLeft, solidRight};
    CaseStage::closed(t, p, Art{cover, cover + 128 * 128, cover + 128 * 128 * 2, nullptr, 0, flat}); memcpy(to, stage, sizeof stage);
}
int main() {
    unsigned seed = 7; const auto any = [&](unsigned n) { seed = seed * 1664525u + 1013904223u; return (seed >> 12) % n; }; int bad = 0, n = 0; long rest = 0;
    for (auto &c : wall) c = 0x83E0;
    for (int kind = 0; kind < 3; ++kind) {
        for (int i = 0; i < 1024; ++i) paper.icon[i] = kind == 2 ? uint16_t(0x8000 | (i / 32 == 0 || i % 32 == 0 || i / 32 == 31 || i % 32 == 31 ? 0x1234 : any(0x8000))) : any(5) || kind ? uint16_t(0x8000 | any(0x8000)) : 0;
        CasePlain::make(paper, cover);
        const auto both = [&](const Pose &p) { picture(p, paper.bare ? paper.row : nullptr, shot[0]); picture(p, nullptr, shot[1]); ++n; int dots = 0, at = -1; for (int i = 0; i < W * H; ++i) if (shot[0][i] != shot[1][i]) { ++dots; if (at < 0) at = i; }
            if (dots && ++bad <= 8) std::fprintf(stderr, "    kind %d yaw %.0f tilt %.0f scale %.2f y %.2f: %d dots, first at %d,%d: %04x for %04x\n", kind, p.yaw / Deg, p.tilt / Deg, p.scale, p.y, dots, at % W, at / W, shot[0][at], shot[1][at]); };
        for (int turn = -60; turn <= 60; turn += 5) for (int tilt = -10; tilt <= 6; tilt += 4) for (float scale : {.4f, .75f, 1.f, 1.37f, 1.5f}) { Pose p; p.yaw = turn * Deg; p.tilt = tilt * Deg; p.scale = scale; p.presence = 1; p.y = (n % 5) * .37f; both(p); }
        // Part of a late cover lies on it, and it is on its way to nowhere: the paper knows, whoever asks.
        { static uint16_t late[128 * 128 * 2 + 16 * 128]; for (auto &c : late) c = uint16_t(0x8000 | any(0x8000)); CasePlain::run(paper, cover, late, 7, 0, 5); for (int turn = -40; turn <= 40; turn += 20) { Pose p; p.yaw = turn * Deg; both(p); } CasePlain::make(paper, cover); }
        Pose p; p.yaw = CaseMove::RestYaw * 360 / 32768.f * Deg; laid = 0; picture(p, paper.row, shot[0]); rest = laid;
    }
    std::printf("%d %d %ld\n", n, bad, rest);
}
'''


def run(work, name, text, plain=None):
    d = work / name
    d.mkdir()
    for h in S.glob("*.h"):   # a header is looked for beside the one that asks for it: all of them lie together
        (d / h.name).write_bytes(h.read_bytes())
    (d / "caseBody.h").write_text(text)
    if plain:
        (d / "casePlain.h").write_text(plain)
    (d / "main.cpp").write_text(MAIN)
    r = subprocess.run(["c++", "-std=c++17", "-O2", "-w", "-DSTAGE_ROOM_FIXED", f"-I{d}", f"-I{S}", f"-I{S.parent / 'include'}", f"-I{Path(__file__).resolve().parent}", "-o", str(d / "t"), str(d / "main.cpp")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_flat_paper_test: FAIL ({name} does not build)\n{r.stderr[:3000]}")
    r = subprocess.run([str(d / "t")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_flat_paper_test: FAIL ({name}: exit {r.returncode})\n{r.stderr[:2000]}")
    if name == "real" and r.stderr:
        print(r.stderr, end="")
    return map(int, r.stdout.split())


def main():
    text = (S / "caseBody.h").read_text()
    count = "    if (n > 0 && uintptr_t(out) & 2) { *out++ = uint16_t(a);"
    for old in [count] + [c[1] for c in CONTROLS]:
        if text.count(old) != 1:
            raise SystemExit(f"case_flat_paper_test: FAIL (caseBody.h no longer has: {old})")
    with tempfile.TemporaryDirectory(prefix="case-flat-paper.") as t:
        n, bad, _ = run(Path(t), "real", text)
        laid = list(run(Path(t), "counted", text.replace(count, "    laid += n;\n" + count)))[2]
        print(f"  {n} poses: {bad} pictures differ; {laid} dots of a case at rest laid down as one tint")
        good = not bad and laid >= LEAST
        for i, (name, old, new) in enumerate(CONTROLS):
            caught = list(run(Path(t), f"control{i}", text.replace(old, new)))[1]
            print(f"control: {name} -> {'caught' if caught else 'NOT CAUGHT'} ({caught})")
            good = good and caught
        plain, forgets = (S / "casePlain.h").read_text(), "    p.bare = false; const int done"
        if plain.count(forgets) != 1:
            raise SystemExit("case_flat_paper_test: FAIL (casePlain.h no longer clears bare)")
        caught = list(run(Path(t), "control-bare", text, plain.replace(forgets, "    const int done")))[1]
        print(f"control: a cover's part on it, and the paper does not know -> {'caught' if caught else 'NOT CAUGHT'} ({caught})")
        good = good and caught
    print(f"case_flat_paper_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
