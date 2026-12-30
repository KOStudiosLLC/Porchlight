#!/usr/bin/env python3
"""A program without art comes in plain paper, and that stands until its drawn box runs over it.

Found on Home's row: the paper was gone again after a dozen refreshes (its box, not drawn yet, was taken for a file that cannot be
read), and its icon's block stood before and after it: four things one after the other in two seconds. The REAL gameCase.cpp on
the host, built as Home and as the menu (case_step_back_test's harness): one step to a program without art, a pass at every 1st to
3rd refresh, asked what stands for it as fileBrowse's navObjectAnnounce and updateBoxArt do.
  block    its icon's block is asked for, or not: never when it is soon known that it has no clip; and then not before 40 refreshes
  paper    its case is there from its coming to the end without a gap, once: in paper, and then with its drawn box
  given    its box is given up half drawn: it stays in its paper
  again    after a visit in paper the row goes on and comes back, its box not drawn yet, and this time it is known late: as below
  held     it is the held game's own tile, without its picture (Home): no paper comes there, so the block stands from the first pass on
  late     it is known late: the block stands, no paper comes any more, the box takes the block's place
  folder   no step to a side: a folder was opened. Its scene leaves the stage held, and the listing gives the stage's area up: the paper comes
           all the same, after the case has taken the area back (without that nothing ever came: neither paper nor box)
  start    the menu has only just started on it: the stage has no ground yet, and gets it only later. The block stands from the first pass on and
           stays until the box is drawn (paper was promised here, and the upper screen stayed empty)
Home has the box ready when it had the room to read ahead: every walk there is made with and without (ALONE).
Controls: each of the seven lines taken out.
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
sb.csp.DRAWN = {a: b.replace('if (!hostDrawn(s)', 'if (!hostDrawn(s) || (left[s] >= 10 && std::getenv("GIVEN_UP"))', 1) if a.startswith("Draw draw(") and "GIVEN_UP" not in b else b for a, b in sb.csp.DRAWN.items()}
sb.MAIN = r'''
#ifdef HOME_GUEST
static bool hostHeld = false; bool homeMenuPausedSelection() { return hostHeld && CURPOS == 6; }
bool homeMenuHeldBox() { return false; }   // the held game has its picture
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }
#endif
// SD NITRO EACH KNOWN AGAIN: AGAIN: the visit that counts is the second one, the first was in paper; 2: the held game; 3: a folder was opened; 4: the menu has only just started; a pass at every so many refreshes; so many refreshes after the step it is known that it has no clip
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]), known = std::atoi(argv[4]); const bool again = argv[5][0] == '1', starts = argv[5][0] == '4', folder = argv[5][0] == '3' || starts;
#ifdef HOME_GUEST
    hostHeld = argv[5][0] == '2';
#endif
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i == 6 ? "####" : "ABCE", 5); isValid[i] = true; for (int k = 0; k < 16; ++k) bnriconTile[i].palette[k] = u16(k * (i + 3) * 71 & 0x7fff); for (int k = 0; k < 512; ++k) bnriconTile[i].icon[k] = u8(k * (i + 1)); }
    aheadRefused = std::getenv("ALONE");
    ms().gamePreview = true; ms().cursorPosition[0] = 5; gameCaseFromFile(); boxArtLoaded = true;
    int block = 0, first = -1, last = -1, there = 0, paper = 0, passes = 0;
    const auto asks = [&](int t) {
        if (!gamePreviewSuppressCover() && t >= 9 && !(gameCaseComesWithStep() && t < 40) && !gameCaseSlidesIn()) { gameCaseFromFile() || gameCaseDrawn(); boxArtLoaded = true; }
    };
    bool inPaper = !again;
    if (again) for (int t = 0; t < 240; ++t) {
        ++vblankCount;
        if (t == 0 || t == 120) { ms().cursorPosition[0] = t ? 5 : 6; gameCaseLeaveNow(); gameCaseLeave(true, t ? -1 : 1); boxArtLoaded = false; if (t) GameCaseDrawn::left[6] = 0; }
        if (t % each) continue;
        if (!boxArtLoaded) { if (t < 120) gameCaseBare(); asks(t % 120); }
        gameCaseTick();
        inPaper |= t < 120 && wanted && casePlain() && current.id[0] == '~';
    }
    if (!inPaper) std::printf("first visit not in paper ");
    for (int t = 0; t < 700; ++t) {
        ++vblankCount;
        if (t == 90) { ms().cursorPosition[0] = 6; gameCaseLeaveNow(); gameCaseLeave(true, folder ? 0 : 1); boxArtLoaded = false; hostClip = true; if (folder && !starts) ThemeTextures::_caseStageHeld = true, ThemeTextures::areaTaken = false; if (starts) tex().backdropReady = false; }
        if (t == 110) tex().backdropReady = true;
        if (folder && t > 90 && ThemeTextures::areaTaken) ThemeTextures::_caseStageHeld = false;   // (this stage opens for nobody: taken back, it is begun anew)
        if (t == 90 + known) hostClip = false;
        if (t % each) continue;
        if (t >= 90 && !boxArtLoaded) {
            if (!gameCaseBare() && !gameCaseDrawnReady()) { if (!block) block = t - 90; }
            asks(t - 90);
        }
        gameCaseTick();
        if (t < 91) continue;
        const bool on = wanted && current.id[0] == '~' && (scale > 0 || comes != Comes::No);
        if (first >= 0) ++passes;
        if (on) { if (first < 0) first = t - 90, ++passes; ++there; last = t; paper += casePlain(); }
    }
    std::printf("block %d paper %d gap %d end %s plain %d scale %d first %d\n", block, int(paper > 0), passes - there, current.id[0] ? current.id : "-", int(casePlain()), int(scale), first);
}
'''
GUARD = "        if (casePlain() && GameCaseDrawn::is(current.id) && !GameCaseDrawn::ready(CURPOS)) return;"
ASKED = "    if (gamePreviewSuppressCover()) return soon;\n"
LATE = " || (!soon && strcmp(bareKey, id))"
CLAIM = next(l for l in sb.csp.SOURCE.splitlines(True) if l.lstrip().startswith("tex().stageClaim();") and "a folder was opened" in l)
START = "upGround = tex().gameCaseBackdropReady();"
HELD = "    if (homePictured() || (unseen && homeMenuPausedSelection())) return false;   // no paper comes there (nextComes)\n"
BEFORE = "    if (!wanted && bareVb != selectedVb) bareKey[0] = 0;   // that was for another step\n"


def walk(exe, sd, each, known, given=False, again=False, alone=False):
    r = subprocess.run([str(exe), str(sd), str(sb.pts.NITRO), str(each), str(known), str(int(again))], capture_output=True, text=True, env={n: "1" for n, on in (("GIVEN_UP", given), ("ALONE", alone)) if on})
    return r.stdout.strip() if not r.returncode else f"exit {r.returncode} {r.stderr[:600]}"


def right(said, known, given=False, again=False):
    if again in (2, 4):
        return said.startswith(("block 1 ", "block 2 ", "block 3 ")) and " paper 0 gap 0 end ~00000006 plain 0 scale 4096 " in said
    if known >= 40 and not (again == 3 and said.startswith("block 0 paper 0 ")):
        return said.startswith("block 4") and " paper 0 gap 0 end ~00000006 plain 0 scale 4096 " in said
    if again == 1 or again == 3 and not given:   # (3: its box is begun while the clip is looked for, and may be whole by then)
        said = said.replace("block 0 paper 0 ", "block 0 paper 1 ")   # the menu may still have the box in memory: it comes in finished
    return said.startswith(f"block 0 paper 1 gap 0 end ~00000006 plain {int(given)} scale 4096 ")


def main():
    good = True
    with tempfile.TemporaryDirectory(prefix="case-program-paper.") as d:
        work = pathlib.Path(d)
        sd = work / "sd"
        sb.pts.write_assets(sd)
        source = sb.csp.SOURCE
        for name, home in (("home", True), ("menu", False)):
            exe = sb.build(work, name, home, source)
            for each in (1, 2, 3):
                for known, given, again in ((0, 0, 0), (12, 0, 0), (30, 0, 0), (70, 0, 0), (12, 1, 0), (12, 0, 1), (40, 0, 1), (70, 0, 1), *[(k, 0, 2) for k in (0, 12, 70) if home], (0, 0, 3), (12, 0, 3), (30, 0, 3), (70, 0, 3), (12, 1, 3), (0, 0, 4), (12, 0, 4), (30, 0, 4), (70, 0, 4)):
                    for alone in ((False, True) if home else (False,)):
                        said = walk(exe, sd, each, known, given, again, alone)
                        ok = right(said, known, given, again)
                        print(f"  {name}{', nothing read ahead' if alone else ''}, a pass every {each}, known after {known}{', given up' if given else ''}{('', ', the second visit', ', the held game', ', a folder opened', ', the menu just started')[again]}: {said}{'' if ok else '   FAIL'}")
                        good = good and ok
        for name, line, known, again in (("guard", GUARD, 12, 0), ("asked", ASKED, 12, 0), ("late", LATE, 70, 0), ("before", BEFORE, 70, 1), ("held", HELD, 12, 2), ("claim", CLAIM, 12, 3), ("start", START, 12, 4)):
            if source.count(line) != 1:
                print(f"control {name}: the line is not there"); good = False; continue
            said = [walk(sb.build(work, name, True, source.replace(line, "upGround = true;" if name == "start" else "")), sd, 1, known, False, again, True)]
            caught = not right(said[0], known, False, again)
            print(f"control {name}: {'caught' if caught else 'NOT CAUGHT'} ({said[0]})")
            good = good and caught
    print(f"case_program_paper_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
