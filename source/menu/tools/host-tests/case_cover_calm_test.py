#!/usr/bin/env python3
"""While a case sways, every dot of its cover shows the place of the picture that belongs there (caseBody.h, walk).

A row of the cover is laid in stretches, and only their ends are worked out exactly. Compiles the REAL drawing and lets the REAL sway
(caseMove.h) run for twenty seconds, at rest, smaller, turned, and lying on its side or aslant as a piece in the hand may; every picture is drawn twice: as it is, and with each dot worked out for
itself. The cover is narrow stripes, across and down: a dot taken a whole texel beside its place is 16 of 31 levels off. No dot inside the
cover may be more than MOST off. (A stretch whose end was held to the face was pressed together, in the rows whose edge had just reached another
dot: that band ran down the right side with the sway, and the owner saw it as a wobble of the picture for a split second.)
Breaks that must each be caught: see CONTROLS."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess
import sys
import tempfile
from pathlib import Path

S = Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source"
MOST = 6
EXACT = ("P.knot = 6;", "P.knot = 0;")
CONTROLS = (("the end of a stretch is held to the face", "Texel b = texel<true>(p, uint32_t(zz), uu, vv);", "Texel b = texel(p, uint32_t(zz), uu, vv);"),
            ("only across, not down: a piece on its side", "P.vRuns = fabsf(vX) * 8 > fabsf(uX);", "P.vRuns = false;"),
            ("so is its beginning", "bool alone = beside(first.u, first.v);", "bool alone = false;"),
            ("a stretch twice as long as its bend allows", "(P.quick ? 2.4f : .25f)", "(P.quick ? 9.6f : 1.f)"))
MAIN = r'''
#include <cstdio>
#include "caseStage.h"
#include "caseMove.h"
using namespace CaseBody;
static constexpr int W = 256, H = 192, Row = CaseStage::Row, Tall = CaseStage::Rows;
static uint16_t stage[W * H], wall[W * H], cover[128 * 128 * 2 + 16 * 128];
static uint32_t strength[StageUnder::Kept::Room / 4 + 1]; static int16_t solidLeft[Tall], solidRight[Tall];
static StageCompose::Covered covered; static StageUnder::Kept kept;
static void picture(const Pose &p, FILE *f) {
    for (auto &c : stage) c = 0x801F;
    kept.valid = false; kept.strength = strength; for (int y = 0; y < Tall; ++y) { covered.x0[y] = -CaseStage::Column; covered.x1[y] = W - CaseStage::Column; }
    CaseStage::To t{stage + Row * W + CaseStage::Column, nullptr, wall + Row * W + CaseStage::Column, nullptr, covered, kept, StageShadow::law(0, 0, StageShadow::Behind), solidLeft, solidRight};
    CaseStage::closed(t, p, Art{cover, cover + 128 * 128, cover + 128 * 128 * 2, nullptr, 0, nullptr}); fwrite(stage, 1, sizeof stage, f);
    // which dots lie wholly inside the cover: the outline of its paper, one dot in from the edge
    static uint8_t inside[W * H]; memset(inside, 0, sizeof inside); const View w{rotation(p), p}; P2 o[Outline], q[Outline]; outlineAt(o, 1.9f, 3.0f, 2.6f);
    for (int i = 0; i < Outline; ++i) q[i] = w.at({o[i].x, o[i].y, -7.f}); if (shape(q, Outline)) for (int y = rows->y0; y < rows->y1; ++y) row(y, [&](int, int) {}, [&](int a, int b) { for (int x = a + 1; x < b - 1; ++x) inside[y * W + x] = y > rows->y0 + 1 && y < rows->y1 - 2; }); fwrite(inside, 1, sizeof inside, f);
}
int main(int, char **v) {
    FILE *f = fopen(v[1], "wb"); const int across = atoi(v[2]);
    for (auto &c : wall) c = 0x83E0;
    for (int i = 0; i < 128 * 128 * 2; ++i) { const int at = across ? i & 127 : (i >> 7) & 127, l = at & 2 ? 25 : 5; cover[i] = rgb(l, l, l); }
    for (int kind = 0; kind < 5; ++kind) { CaseMove::Body b; for (int t = 0; t < 1200; ++t) { b.tick({}, true, false, false, false); if (t % 3) continue; Pose p = b.pose({}); p.scale = kind == 1 ? .8f : 1; if (kind == 2) p.yaw += 25 * Deg; if (kind > 2) { p.scale = .8f; p.roll += (kind == 3 ? 90 : 35) * Deg; } picture(p, f); } }
    fclose(f);
}
'''


def run(work, name, text):
    d = work / name
    d.mkdir()
    for h in S.glob("*.h"):   # a header is looked for beside the one that asks for it: all of them lie together
        (d / h.name).write_bytes(h.read_bytes())
    (d / "caseBody.h").write_text(text)
    (d / "main.cpp").write_text(MAIN)
    r = subprocess.run(["c++", "-std=c++17", "-O2", "-w", "-DSTAGE_ROOM_FIXED", f"-I{d}", f"-I{S}", f"-I{S.parent / 'include'}", f"-I{Path(__file__).resolve().parent}", "-o", str(d / "t"), str(d / "main.cpp")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_cover_calm_test: FAIL ({name} does not build)\n{r.stderr[:3000]}")
    shots = []
    for across in "10":
        r = subprocess.run([str(d / "t"), str(d / "shots"), across], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f"case_cover_calm_test: FAIL ({name}: exit {r.returncode})")
        shots.append((d / "shots").read_bytes())
    return shots


def off(shots, exact):
    """The worst dot inside the cover, how many pictures have one over MOST, and how many such dots."""
    worst = pictures = dots = 0
    size = 256 * 192
    for a, b in zip(shots, exact):
        for at in range(0, len(a), size * 3):
            pa, pb, inside = a[at:at + size * 2], b[at:at + size * 2], a[at + size * 2:at + size * 3]
            if pa == pb:
                continue
            wrong = 0
            qa, qb = memoryview(pa).cast("H"), memoryview(pb).cast("H")
            for i in range(20 * 256, 172 * 256):
                if qa[i] != qb[i] and inside[i]:
                    d = abs((qa[i] >> 5 & 31) - (qb[i] >> 5 & 31))
                    worst = max(worst, d)
                    wrong += d > MOST
            pictures += wrong > 0
            dots += wrong
    return worst, pictures, dots


def main():
    text = (S / "caseBody.h").read_text()
    for old in [EXACT[0]] + [c[1] for c in CONTROLS]:
        if text.count(old) != 1:
            raise SystemExit(f"case_cover_calm_test: FAIL (caseBody.h no longer has: {old})")
    bad = False
    with tempfile.TemporaryDirectory() as t:
        work = Path(t)
        exact = run(work, "exact", text.replace(*EXACT))
        worst, pictures, dots = off(run(work, "real", text), exact)
        total = sum(len(e) for e in exact) // (256 * 192 * 3)
        print(f"  {total} pictures of the sway: worst dot {worst} levels off, {pictures} pictures with one over {MOST}")
        bad = worst > MOST or total != 4000
        for i, (what, old, new) in enumerate(CONTROLS):
            worst, pictures, dots = off(run(work, f"control{i}", text.replace(old, new)), exact)
            caught = worst > MOST
            print(f"control: {what} -> {'caught' if caught else 'NOT CAUGHT'} (worst {worst}, {pictures} pictures, {dots} dots)")
            bad |= not caught
    print("case_cover_calm_test:", "FAIL" if bad else "PASS")
    return bad


if __name__ == "__main__":
    sys.exit(main())
