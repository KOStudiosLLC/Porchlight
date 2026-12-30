#!/usr/bin/env python3
"""Home: a program's own box takes the place of what stands while only its front has been read. Its back still comes.

The question "Close?" is asked over a program's tile and taken back: the held game's picture, or its box, stays until the
program's own is there (Swap). That is taken out of the memory as soon as its front is read (GameCaseDrawn::frontAlone), and
nobody read the back any more: it stayed plain for as long as the program was selected. The REAL gameCase.cpp on the host,
built as Home (case_step_back_test's harness), over the picture and over the box, a pass at every 1st to 3rd refresh:
  later    the back is read once the box stands
  between  it was finished after the box was taken and before it stood: what was taken has no back all the same
  lost     its reading was given up in between, for memory: it is read again
Controls: without the line; and with the question asked only when the box stands.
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
STUB = (sb.pts.KIT / "stubs/gameCaseHost.h").read_text()
line = lambda start: next(l for l in STUB.splitlines() if l.startswith(start))
# Tile 6: its front is read after 10 steps, its back after 30. Orange, and the back green.
sb.csp.DRAWN = {
    line("const char *keyFor("): 'static int left = 0;\nconst char *keyFor(int s) { return s == 6 ? "~00000006" : ""; }',
    line("bool ready("): 'bool ready(int s) { return s == 6 && left >= 10; }',
    line("const u16 *inHand("): 'const u16 *inHand(const char *key) { static u16 px[TexturePixels]; if (!is(key) || left < 10) return nullptr;\n'
        '    for (size_t i = 0; i < TexturePixels; ++i) px[i] = i >= FacePixels && i < 2 * FacePixels && left >= 30 ? 0x83E0 : 0x821F; return px; }',
    line("void taken("): 'void taken() { if (left >= 30) left = 0; }',
    line("bool frontAlone("): 'bool frontAlone(const char *key) { return is(key) && left >= 10 && left < 30; }',
    line("void goesOn("): 'void goesOn(int) { ++left; }',
    line("Draw draw("): 'Draw draw(int s, int) { if (s != 6) return Draw::No; if (left < 10) ++left; return left < 10 ? Draw::On : Draw::There; }',
}
sb.MAIN = r'''
bool homeMenuPausedSelection() { return false; }
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }
// SD NITRO EACH PICTURE BETWEEN: a pass at every so many refreshes; the held game's picture stands, or its box; what the back does between (0 nothing, 1 finished, 2 lost)
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]), between = std::atoi(argv[5]); const bool picture = argv[4][0] == '1';
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i == 6 ? "####" : "ABCE", 5); isValid[i] = true; }
    aheadRefused = true; ms().cursorPosition[0] = 5; if (!picture) { gameCaseFromFile(); boxArtLoaded = true; }
    bool done = false, gone = false, other = false; int stood = -1, first = 0;
    const auto greens = [] { int n = 0; for (size_t i = 0; i < FacePixels; ++i) n += current.pixels[FacePixels + i] == 0x83E0; return n; };
    for (int t = 0; t < 700; ++t) {
        ++vblankCount;
        if (t == 200) { ms().cursorPosition[0] = 6; GameCaseDrawn::left = 12; hostPicture = picture; gameCaseHeldMakesWay(); boxArtLoaded = false; }
        if (t > 200 && t % each == 0 && !boxArtLoaded) { gameCaseDrawn(); boxArtLoaded = true; }
        if (t % each == 0) gameCaseTick();
        const bool stands = current.id[0] == '~';
        if (!done && (swaps == Swap::Whole || stands)) { done = true; if (between) GameCaseDrawn::left = between == 1 ? 30 : 0; }   // (the picture gives way in the same pass)
        if (stands) { if (stood < 0) { stood = t - 200; first = greens(); hostPicture = false; } } else if (stood >= 0) gone = true;
    }
    const int green = greens();
    for (size_t i = 0; i < FacePixels; ++i) other |= current.pixels[i] != 0x821F;
    std::printf("stood %d %s gone %d scale %d front %s back %s\n", int(stood >= 0), first ? "whole" : "without a back", int(gone), int(scale), other ? "WRONG" : "right", green == int(FacePixels) ? "right" : green ? "PART" : "PLAIN");
}
'''
NOTED = "if (swapHalf) strcpy(frontOnly, current.id); }"
RIGHT = "stood 1 without a back gone 0 scale 4096 front right back right"


def walks(exe, sd):
    for each in (1, 2, 3):
        for picture in (1, 0):
            for between in (0, 1, 2):
                r = subprocess.run([str(exe), str(sd), str(sb.pts.NITRO), str(each), str(picture), str(between)], capture_output=True, text=True)
                yield f"a pass every {each}, over the held game's {'picture' if picture else 'box'}, the back {('later', 'between', 'lost')[between]}", r.stdout.strip() if not r.returncode else f"exit {r.returncode} {r.stderr[:600]}"


def main():
    good = True; source = sb.csp.SOURCE
    with tempfile.TemporaryDirectory(prefix="case-half-swap.") as d:
        work = pathlib.Path(d); sd = work / "sd"; sb.pts.write_assets(sd)
        for what, said in walks(sb.build(work, "home", True, source), sd):
            print(f"  {what}: {said}{'' if said == RIGHT else '   FAIL'}"); good = good and said == RIGHT
        for name, new in (("without", "}"), ("asked", "handed(current.id); }")):
            if source.count(NOTED) != 1:
                print(f"control {name}: the line is not there"); good = False; continue
            wrong = [what for what, said in walks(sb.build(work, name, True, source.replace(NOTED, new)), sd) if said != RIGHT]
            print(f"control {name}: {'caught' if wrong else 'NOT CAUGHT'} ({len(wrong)} of 18)"); good = good and bool(wrong)
    print(f"case_half_swap_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
