#!/usr/bin/env python3
"""Home's row: a cover that was running over plain paper does not run on over the held game's box.

A game's box stands in plain paper, its cover runs over it, and the row steps on to the held game: its picture is ready and
takes the stage at once. The held game's tile asks for nothing in `next`, so no tick ended that run. What put the held game's
box up by itself, without such a tick, got the old run over it: a black box, or one in the other game's cover. The REAL
gameCase.cpp on the host, built as Home (home_row_case_test's harness): left 10 to 69 refreshes after the step, a pass at every
1st to 3rd refresh, and then Details of the held game (gameCaseBehindHeld), a visit (gameCaseFromFileNow), Close and Home stays
(gameCaseStandsFrom), and asked for as on the row. Control: without the three lines each of the first three is caught.
Where Home has the room to read the covers beside the selected one ahead, none runs over paper after a rest: those walks are made too (AHEAD).
Found, and the walk written, by the second reader.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import collections
import importlib.util
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
from multiprocessing.pool import ThreadPool

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("hr", HERE / "home_row_case_test.py")
hr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hr)
CURE = re.compile(r"#if CASE_PAPER\n +coverGone\(\);   // of a case that was left while its cover ran[^\n]*\n#endif\n")
m = hr.MAIN; m = m[:m.index('// row SD NITRO')] + r'''
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]), k = std::atoi(argv[4]), way = std::atoi(argv[5]), wants = std::atoi(argv[6]);
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i & 1 ? "ABCE" : "CRDE", 5); isValid[i] = true; for (int c = 0; c < 16; ++c) bnriconTile[i].palette[c] = u16(c * (i + 3) * 71 & 0x7fff); }
    aheadRefused = !std::getenv("AHEAD");   // no room to read ahead: the cover runs
    hostHeld = 6; ms().cursorPosition[0] = 4; gameCaseFromFile(); boxArtLoaded = true;
    const auto step = [&] { ms().cursorPosition[0] += 1; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; };
    int rest = -1, cut = -9, opened = -1; const int act = 90 + k + 60;
    for (int t = 0; t < act + 200; ++t) {
        ++vblankCount; now = t;
        if (t == 90) { step(); rest = t + 9; }
        if (t == rest) { gameCaseFromFile(); boxArtLoaded = true; }
        if (t == 90 + k) { cut = coverRuns; step(); hostWants = wants; }
        if (t == act) {
            hostWants = false; const char *id = navGameKey(CURPOS, Kept::Case);
            if (way == 0) { hostPicture = true; if (!gameCaseBehindHeld()) std::printf("(refused) "); gameCaseSetDetails(true); }
            opened = t;
            if (way == 1) gameCaseFromFileNow();
            if (way == 2) { static u16 box[TexturePixels]; FILE *f = fopen("sd:/_nds/TWiLightMenu/caseart/CRDE.bin", "rb"); char h[32]; fread(h, 1, 32, f); fread(box, 2, TexturePixels, f); fclose(f); gameCaseStandsFrom(id, box, true); }
            if (way == 3) { gameCaseFromFile(); boxArtLoaded = true; }   // as a row asks: the control
        }
        if (opened >= 0 && t == opened + 12) hostPicture = false;
        if (t % each == 0) gameCaseTick();
    }
    int own = 0, other = 0, black = 0;
    for (int i = 0; i < TexturePixels; ++i) { own += current.pixels[i] == 0x9234; other += current.pixels[i] == 0xA468; black += !(current.pixels[i] & 0x7fff); }
    std::printf("%s|%s|%s\n", cut >= 0 ? "left while its cover ran" : "left before or after", !strcmp(current.id, "CRDE") ? "held game's box" : "no box", own > TexturePixels * 9 / 10 ? "its own art" : other > TexturePixels / 2 ? "THE OTHER GAME'S ART" : black > TexturePixels / 2 ? "BLACK" : "other");
}
'''
hr.MAIN = m
WAYS = ("Details of the held game", "a visit puts its box up", "Close, and Home stays", "asked for as on the row")


def wrong(exe, sd, way, ahead=False):
    jobs = [(each, k, way, wants) for each in (1, 2, 3) for k in range(10, 70) for wants in (0, 1)]
    with ThreadPool(4) as pool:
        out = pool.map(lambda j: subprocess.run([str(exe), str(sd), str(hr.pts.NITRO), *map(str, j)], capture_output=True, text=True, env={"AHEAD": "1"} if ahead else {}), jobs)
    said = collections.Counter("CRASH " + r.stderr[:200] if r.returncode else r.stdout.strip() for r in out)
    ran = sum(n for s, n in said.items() if "left while its cover ran" in s)
    return ran, {s: n for s, n in said.items() if not s.endswith("|its own art")}


def main():
    good = True
    with tempfile.TemporaryDirectory(prefix="home-row-left-run.") as d:
        work = pathlib.Path(d)
        sd = work / "sd"
        hr.pts.write_assets(sd)
        for tid, colour in (("CRDE", 0x9234), ("ABCE", 0xA468)):
            f = sd / "_nds/TWiLightMenu/caseart" / (tid + ".bin")
            f.write_bytes(f.read_bytes()[:32] + struct.pack("<H", colour) * 34816)
        exe = hr.build(work, "home", "-DNAV_HELD_CARD=1")
        for way, name in enumerate(WAYS):
            ran, bad = wrong(exe, sd, way)
            print(f"  {name}: 360 walks, {ran} left while the cover ran, {sum(bad.values())} wrong {bad or ''}")
            good = good and not bad and ran > 0
            ran, bad = wrong(exe, sd, way, True)
            print(f"    read ahead: {ran} left while the cover ran, {sum(bad.values())} wrong {bad or ''}")
            good = good and not bad
        lines = len(CURE.findall(hr.csp.SOURCE))
        hr.csp.SOURCE = CURE.sub("", hr.csp.SOURCE)
        exe = hr.build(work, "was", "-DNAV_HELD_CARD=1")
        caught = [sum(wrong(exe, sd, way)[1].values()) for way in (0, 1, 2)]
        print(f"control: without the {lines} lines -> {'caught' if lines == 3 and all(caught) else 'NOT CAUGHT'} {caught}")
        good = good and lines == 3 and all(caught)
    print(f"home_row_left_run_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
