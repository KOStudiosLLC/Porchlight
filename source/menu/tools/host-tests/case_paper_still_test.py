#!/usr/bin/env python3
"""On the row, a case in plain paper stands quite still until its cover is there.

A cover picture is decoded on a thread that runs only while the menu waits for the next refresh (coverLoad.h). A case that
sways is drawn anew in every pass and takes that time: a game without an artwork file got its cover a second and a half later
than over an empty stage. The REAL gameCase.cpp on the host, built as Home and as the menu (case_step_back_test's harness):
one step to a game without an artwork file, a pass at every 1st to 3rd refresh, its cover looked for during 160 refreshes.
The third way: there is none, and its box is drawn from icon and title, a bite a pass, during 170 refreshes more.
  waits    from 60 refreshes after the step until the cover is handed over, not one new picture of it
  sways    when it is known that no cover comes, it begins to move
  cover    a cover that is handed over runs over the paper and stands at the end
  slides   in Home the search for a cover waits while the case slides in (gameCaseSlidesIn: it read whole folders in one pass, and
           the paper stood still half-way in): only then, it ends by itself, also when nothing draws the case any more
Controls: without the line the waiting case is drawn anew all the time; without its word for the drawn box, while that is drawn.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("sb", HERE / "case_step_back_test.py")
sb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sb)
LINE = "        if (paperWaits()) body.still = 0;\n"
DRAWN = "awaited[0] || !boxArtLoaded"
ENDS = " && vblankCount - steppedVb < 60"
sb.MAIN = r'''
#ifdef HOME_GUEST
bool homeMenuPausedSelection() { return false; }
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }
#endif
// SD NITRO EACH COVER: a pass at every so many refreshes; 1: a cover is handed over at the end of the search, 0: there is none, 2: nor one, and its box is drawn
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]), cover = std::atoi(argv[4]);
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i & 1 ? "ABCE" : "NONE", 5); isValid[i] = true; for (int k = 0; k < 16; ++k) bnriconTile[i].palette[k] = u16(k * (i + 3) * 71 & 0x7fff); for (int k = 0; k < 512; ++k) bnriconTile[i].icon[k] = u8(k * 7); }
    ms().cursorPosition[0] = 5; gameCaseFromFile(); boxArtLoaded = true;
    static u16 front[128 * 128]; for (u16 &v : front) v = 0x801f;
    CaseBody::Pose was{}; int waits = 0, sways = 0, slides = 0, late = 0;
    for (int t = 0; t < 700; ++t) {
        ++vblankCount;
        if (t == 90) { ms().cursorPosition[0] = 6; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; }
        if (t == 99 && gameCaseFromFile()) std::printf("a file\n");
        if (t == 250) { if (cover == 1 && !gameCaseFront(front, nullptr, 128, 128)) std::printf("refused\n"); boxArtLoaded = true; if (cover == 2) { GameCaseDrawn::left[6] = 30 - 170 / each; gameCaseDrawn(); if (!awaited[0]) std::printf("no box\n"); } }
        slides += gameCaseSlidesIn(); late += t > 90 + 40 && gameCaseSlidesIn();
        if (t % each) continue;
        gameCaseTick();
        const bool moved = std::memcmp(&was, &bodyDrawn, sizeof was); was = bodyDrawn;
        if (t >= 150 && t < (cover == 2 ? 410 : 250)) waits += moved;
        if (t >= 450) sways += moved;
    }
    std::printf("waits %d sways %d end %s plain %d scale %d", waits, int(sways > 40), current.id, int(casePlain()), int(scale));
    ms().cursorPosition[0] = 7; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; int stuck = 0;   // one step more, and nothing draws it from half-way on
    for (int t = 0; t < 200; ++t) { ++vblankCount; if (t < 14 && t % each == 0) gameCaseTick(); if (t > 70) stuck += gameCaseSlidesIn(); }
    std::printf(" slides %d late %d stuck %d\n", int(slides > 3 && slides < 30), late, stuck);
}
'''


def walks(exe, sd):
    out = []
    for each in (1, 2, 3):
        for cover in (0, 1, 2):
            r = subprocess.run([str(exe), str(sd), str(sb.pts.NITRO), str(each), str(cover)], capture_output=True, text=True)
            out.append((each, cover, r.stdout.strip() if not r.returncode else f"exit {r.returncode} {r.stderr[:600]}"))
    return out


def main():
    good = True
    with tempfile.TemporaryDirectory(prefix="case-paper-still.") as d:
        work = pathlib.Path(d)
        sd = work / "sd"
        sb.pts.write_assets(sd)
        assert sb.csp.SOURCE.count(LINE) == 1
        for name, home in (("home", True), ("menu", False)):
            for each, cover, said in walks(sb.build(work, name, home, sb.csp.SOURCE), sd):
                right = said == f"waits 0 sways 1 end {'~00000006' if cover == 2 else 'NONE'} plain {int(not cover)} scale 4096 slides {int(home)} late 0 stuck 0"
                print(f"  {name}, a pass every {each}, {('no cover', 'a cover', 'a box is drawn')[cover]}: {said}{'' if right else '   FAIL'}")
                good = good and right
        assert sb.csp.SOURCE.count(DRAWN) == 1 and sb.csp.SOURCE.count(ENDS) == 1
        for name, what, ways in (("was", (LINE, ""), (0, 1, 2)), ("box", (DRAWN, "!boxArtLoaded"), (2,))):
            said = [s for _, c, s in walks(sb.build(work, name, True, sb.csp.SOURCE.replace(*what)), sd) if c in ways]
            caught = all(not s.startswith("waits 0 ") for s in said)
            print(f"control {name}: {'caught' if caught else 'NOT CAUGHT'} ({said[0]})")
            good = good and caught
        said = [s for _, _, s in walks(sb.build(work, "ends", True, sb.csp.SOURCE.replace(ENDS, "")), sd)]
        caught = any(not s.endswith("stuck 0") for s in said)
        print(f"control ends: {'caught' if caught else 'NOT CAUGHT'} ({next((s for s in said if not s.endswith('stuck 0')), said[0])})")
        good = good and caught
        browse = (sb.pts.SRC / "fileBrowse.cpp").read_text()
        own = browse[browse.index("\nvoid updateBoxArt(void) {"):]
        first = -1 < own.find("\tif (gameCaseSlidesIn()) return;\n") < own.index("\tcoverJobStep(plan);")
        print(f"fileBrowse.cpp asks before it looks for a cover: {'yes' if first else 'NO'}")
        good = good and first
    print(f"case_paper_still_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
