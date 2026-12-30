#!/usr/bin/env python3
"""Details opened before the game's clip is there: the case is read while the page comes up and stands when the page does.

Y pressed 1 to 24 refreshes after a step found a bare upper screen: gameCaseBehindClip() knew only a stage a clip was leaving, so the
box was looked for once the page stood (28 refreshes after the press here) and came half a second after it.

The REAL gameCase.cpp on the host (case_strange_paper_test), clips on, a step and then Details over the bare stage:
  stands   the selected game's own case, whole, is at rest when the page stands, whenever Y was pressed
  closed   B at any refresh of that: 30 later nothing of the case and no open file is left on the row
  again    Details opened again as soon as the page has gone, or on the next game: that game's own case
  row      a game without a clip, whose own case is coming in on the row or stands there in plain paper: it goes on, and stands
           with its own cover when the page does
  arrives  Y while the clip is only just coming in, or leaves again: nothing of the box is read before the page has begun, and the case stands
           with the page all the same. With the page on its way by itself it is read at once, as before
  spoiled  an artwork file of the right length that is no good inside: the plain cover comes, not a black case, and again the next time
Controls: a spoiled file nobody looks after must fail "spoiled", the function as it was must fail "stands", the box read before the page must fail "arrives", and without the case that is on its way it must fail "row".
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import multiprocessing
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("strange", HERE / "case_strange_paper_test.py")
strange = importlib.util.module_from_spec(spec)
spec.loader.exec_module(strange)
pts = strange.pts
NOW = "    const bool bare = !gamePreviewLeaving();\n"
MAIN = r'''
// early SD NITRO K CLOSE AGAIN CLIP : 3 -> 4, Details K refreshes after that; CLOSE refreshes later B (0: never), and 20 later Details again (AGAIN 1: of the same game, 2: of the next one); CLIP 0: the games have none
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int k = 20 + std::atoi(argv[3]), shut = std::atoi(argv[4]) ? k + std::atoi(argv[4]) : -1, again = std::atoi(argv[5]);
    static const char *const ids[] = {"ABCE", "ABCE", "ABCE", "ABCE", "CRDE", "ABCE", "ABCE", "ABCE", "ABCE"};
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], ids[i], 5); isValid[i] = true; }
    for (int i = 0; i < 128 * 128; ++i) cover[i] = u16(0x8000 | (i & 31) | 12 << 10);
    ms().gamePreview = true; hostClip = std::atoi(argv[6]); const int leaves = argc > 7 ? std::atoi(argv[7]) : 0; bool first = false; ms().cursorPosition[0] = 3;
    int page = -1, looked = -1, stands = 999; bool open = false;
    const auto details = [&](int t) {                                          // gameOverviewPage()
        bool comes = gameCaseStandsHere(); gameCaseSetDetails(true); if (!comes) comes = gameCaseBehindClip(!leaves);
        first = std::strcmp(attemptedId, current.id) == 0 || asset;
        if (!comes) { gameCasePausePaint(true); boxArtLoaded = false; } open = true; page = t + 28; stands = 999; };
    for (int t = 0; t < 320; ++t) {
        ++vblankCount;
        if (t == 20) { ms().cursorPosition[0] = 4; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; }
        if (leaves && t == k) hostLeaves = true;
        if (leaves && t == k + leaves) { hostLeaves = false; first = first || !gameCaseReadAhead(); }   // the end of gamePreviewExitTick(): no cover is looked for
        if (t == k) details(t);
        if (open && t == page) { gameCasePausePaint(false); looked = boxArtLoaded ? -1 : t + 10; }
        if (open && t == looked) { gameCaseFront(cover, nullptr, 128, 128); boxArtLoaded = true; }
        if (t == shut) { gameCaseSetDetails(false); gameCasePausePaint(false); open = false; }
        if (again && t == shut + 20) { if (again == 2) { ms().cursorPosition[0] = 5; gameCaseLeaveNow(); gameCaseLeave(true, 1); } details(t); }
        gameCaseTick();
        if (open && stands == 999 && scale == 4096 && current.id[0] && !casePlain() && coverRuns < 0) stands = t - page;
        if (shut > 0 && !again && t == shut + 30) std::printf("%d %d ", !!asset, current.id[0] || next.id[0] || scale);
    }
    int black = 0; for (int i = 0; i < 128 * 128; ++i) black += !(current.pixels[i] & 0x7fff);
    std::printf("%s %d %d %d", current.id[0] ? current.id : "-", stands, scale, black > 4000); if (leaves) std::printf(" %d", first);
    if (sdRoot.find("spoiled") != std::string::npos && hostClip && !again)
        std::printf(" %d", !std::strcmp(spoiledFile, "CRDE"));
    std::puts("");
}
'''


def run(job):
    exe, sd, k, shut, again, clip, *leaves = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), str(k), str(shut), str(again), str(clip), *map(str, leaves)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"case_details_early_test: FAIL ({job[2:]}: exit {r.returncode})\n{r.stderr[:2000]}")
    said = r.stdout.split()
    if leaves:
        good = said[0] == "CRDE" and int(said[1]) <= 0 and said[2:] == ["4096", "0", "0"]
    elif "spoiled" in str(sd):
        good = said[0] == "CRDE" and said[2:] == (["4096", "0", "1"] if clip and not again else ["4096", "0"])
    elif shut and not again:
        good = said[:3] + said[4:5] == ["0", "0", "-", "0"]
    else:
        good = said[0] == ("ABCE" if again == 2 else "CRDE") and int(said[1]) <= 0 and said[2:] == ["4096", "0"]
    return good, job[2:], r.stdout.strip()


def everything(work):
    text = strange.SOURCE
    if text.count(NOW) != 1:
        raise SystemExit("case_details_early_test: FAIL (gameCase.cpp no longer asks for a bare stage)")
    sd = work / "sd"
    pts.write_assets(sd)
    strange.MAIN2 = MAIN                       # the harness with a clip and a card for stat()
    way = [l for l in text.splitlines(True) if l.startswith("    if (bare && wanted && current.id[0]")]
    if len(way) != 1:
        raise SystemExit("case_details_early_test: FAIL (gameCase.cpp no longer asks for the case that is on its way)")
    held = strange.build(work, "held", text.replace(way[0], ""), MAIN)
    real, was = strange.build(work, "early", text, MAIN), strange.build(work, "was", text.replace(NOW, "    constexpr bool bare = false; if (!gamePreviewLeaving()) return false;\n"), MAIN)
    bad_sd = work / "spoiled"
    pts.write_assets(bad_sd)
    files = [f for f in bad_sd.rglob("*") if f.is_file() and f.name.upper() == "CRDE.BIN" and f.parent.name.lower() == "caseart"]
    if len(files) != 1:
        raise SystemExit("case_details_early_test: FAIL (no artwork file to spoil)")
    files[0].write_bytes(bytes(4) + files[0].read_bytes()[4:])
    # A clip or plain cover can return before the old full-read branch.
    # Force the premature read at the point shared by all three paths.
    promised = "    boxArtLoaded = promised = true;\n#if CASE_ROW"
    assert text.count(promised) == 1
    before = strange.build(work, "before", text.replace(promised, "    if (!bare && !pageMoves) loadStep();\n" + promised), MAIN)
    cover = strange.build(work, "cover", text.replace("(promised || (!asset && !strcmp(attemptedId, current.id)))", "!asset && !strcmp(attemptedId, current.id)"), MAIN)
    nobody = strange.build(work, "nobody", text.replace("else fileSpoiled(); return;", "else closeAsset(); return;"), MAIN)
    with multiprocessing.Pool() as pool:
        good = True
        jobs = [(k, 0, 0, c) for k in range(1, 41) for c in (0, 1)] + [(k, c, 1, 1) for k in (1, 10, 20) for c in range(1, 60)]
        bad = [d for d in pool.map(run, [(real, bad_sd, *j) for j in jobs]) if not d[0]]
        for _, job, said in bad[:6]:
            print(f"  FAIL: spoiled {job}: {said}")
        print(f"  spoiled: {len(jobs)} walks, {len(bad)} wrong")
        good = not bad
        bad = sum(not d[0] for d in pool.map(run, [(nobody, bad_sd, k, 0, 0, 1) for k in range(1, 25)]))
        print(f"control: nobody looks after a spoiled file -> {'caught' if bad == 24 else 'NOT CAUGHT'} ({bad} of 24 walks)")
        good = good and bad == 24
        for name, jobs in (("arrives", [(k, 0, 0, 1, n) for k in range(1, 25) for n in (1, 4, 9, 14)]), ("stands", [(k, 0, 0, 1) for k in range(1, 25)]), ("row", [(k, 0, 0, 0) for k in range(1, 61)]), ("closed", [(k, c, 0, 1) for k in (1, 10, 20) for c in range(1, 45)]),
                           ("again", [(k, c, a, 1) for k in (1, 10, 20) for c in range(1, 45) for a in (1, 2)])):
            done = pool.map(run, [(real, sd, *j) for j in jobs])
            bad = [d for d in done if not d[0]]
            for _, job, said in bad[:6]:
                print(f"  FAIL: {name} {job}: {said}")
            print(f"  {name}: {len(done)} walks, {len(bad)} wrong" + (f", at rest {min(int(d[2].split()[1]) for d in done)} to {max(int(d[2].split()[1]) for d in done)} refreshes from the page" if name in ("arrives", "stands", "row") else ""))
            good = good and not bad
        bad = sum(not d[0] for d in pool.map(run, [(before, sd, k, 0, 0, 1, 9) for k in range(1, 25)]))
        print(f"control: the box read before the page -> {'caught' if bad == 24 else 'NOT CAUGHT'} ({bad} of 24 walks)")
        good = good and bad == 24
        bad = sum(not d[0] for d in pool.map(run, [(cover, sd, k, 0, 0, 1, 1) for k in range(1, 25)]))
        print(f"control: a cover looked for although the box is promised -> {'caught' if bad == 24 else 'NOT CAUGHT'} ({bad} of 24 walks)")
        good = good and bad == 24
        bad = sum(not d[0] for d in pool.map(run, [(was, sd, k, 0, 0, 1) for k in range(1, 25)]))
        print(f"control: only a clip's stage, as it was -> {'caught' if bad == 24 else 'NOT CAUGHT'} ({bad} of 24 walks)")
        good = good and bad == 24
        bad = sum(not d[0] for d in pool.map(run, [(held, sd, k, 0, 0, 0) for k in range(1, 61)]))
        print(f"control: the case on its way is held, as it was -> {'caught' if bad else 'NOT CAUGHT'} ({bad} of 60 walks)")
        good = good and bad > 0
    print("case_details_early_test: " + ("PASS" if good else "FAIL"))
    return 0 if good else 1


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="case-details-early.") as d:
        sys.exit(everything(pathlib.Path(d)))
