#!/usr/bin/env python3
"""One step away from the held game and back: the upper screen is free for its picture again.

The held game's tile shows no case but its last picture, and that comes when no case has the stage. A case that was left
before it was drawn never shrank away, so nothing took its name: the stage counted as taken, and stood empty for as long as
the held game stayed selected. In the menu a folder's picture waits for the stage in the same way. The REAL gameCase.cpp on the host, built as Home and as the menu (case_power_tap's harness,
case_strange_paper's row): a pass at every 1st to 3rd refresh, the step back 1 to 69 refreshes after the step away, and the
cover asked for 9 refreshes after a step, as the row does. At rest nothing may be left: no wish, no size, no name.
Control: without the line that takes the name, Home's stage stays taken (with the row as it was before plain paper: CASE_ASIDE 0).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import pathlib
import subprocess
import sys
import tempfile
from multiprocessing.pool import ThreadPool

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("csp", HERE / "case_strange_paper_test.py")
csp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(csp)
pts = csp.pts
CURE = "if (!details) { closeAsset(); current.id[0] = next.id[0] = 0; }"
MAIN = r'''
#ifdef HOME_GUEST
bool homeMenuPausedSelection() { return CURPOS == 4; }
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }   // single presses
#endif
// SD NITRO EACH BACK: a pass at every so many refreshes; the step back so many refreshes after the step away
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]), back = 10 + std::atoi(argv[4]);
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i & 1 ? "ABCE" : "CRDE", 5); isValid[i] = true; }
#ifndef HOME_GUEST
    gameTid[4][0] = 0;   // a tile without a case, as a folder's: its picture waits for the same stage
#endif
    ms().cursorPosition[0] = 4; int ask = -1;
    for (int t = 0; t < back + 120; ++t) {
        ++vblankCount;
        const int side = t == 10 ? 1 : t == back ? -1 : 0;
        if (side) { ms().cursorPosition[0] += side; gameCaseLeaveNow(); gameCaseLeave(true, side); boxArtLoaded = false; ask = t + 9; }
        if (t == ask && CURPOS != 4) { gameCaseFromFile(); boxArtLoaded = true; }   // the held game's tile asks for nothing
        if (t % each == 0) gameCaseTick();
    }
    std::printf("left wanted=%d scale=%d current=%s next=%s\n", int(wanted), int(scale), current.id, next.id);
}
'''
MALLOC = "#pragma once\n#include <cstdlib>\ninline void *memalign(size_t to, size_t bytes) { void *p = nullptr; return posix_memalign(&p, to < sizeof(void *) ? sizeof(void *) : to, bytes) ? nullptr : p; }\n"


def build(work, name, home, source, *defines):
    real = subprocess.run

    def run(command, **how):
        if command[0] == "c++" and home:
            d = work / name
            (d / "malloc.h").write_text(MALLOC)
            host = d / "gameCaseHost.h"
            text = "".join(l for l in host.read_text().splitlines(True) if "launchCard" not in l and "LaunchCard" not in l)
            host.write_text(text + ("" if "gamePreviewGiveRoom" in (pts.KIT / "stubs/gamePreview.h").read_text() else "\nbool gamePreviewGiveRoom() { return true; }\n"))
            command = command[:1] + ["-DHOME_GUEST=1", *defines] + command[1:] + ["-fno-sanitize=shift,signed-integer-overflow", "-fwrapv"]
        return real(command, **how)
    subprocess.run = run
    try:
        csp.MAIN2 = MAIN
        return csp.build(work, name, source, MAIN)
    finally:
        subprocess.run = real


def taken(exe, sd):
    jobs = [(each, back) for each in (1, 2, 3) for back in range(1, 70)]
    with ThreadPool(4) as pool:
        out = pool.map(lambda j: subprocess.run([str(exe), str(sd), str(pts.NITRO), *map(str, j)], capture_output=True, text=True), jobs)
    return [(j, r.returncode, r.stdout.strip() or r.stderr[:300]) for j, r in zip(jobs, out) if r.returncode or "left wanted=0 scale=0 current= next=\n" not in r.stdout]


def main():
    good = True
    with tempfile.TemporaryDirectory(prefix="case-step-back.") as d:
        work = pathlib.Path(d)
        sd = work / "sd"
        pts.write_assets(sd)
        for name, home in (("home", True), ("menu", False)):
            left = taken(build(work, name, home, csp.SOURCE), sd)
            print(f"  {name}: 207 steps away and back, {len(left)} where the stage stays taken {left[:2] if left else ''}")
            good = good and not left
        if csp.SOURCE.count(CURE) != 1:
            print("control: the line that takes the name is not there"); good = False
        else:
            left = taken(build(work, "was", True, csp.SOURCE.replace(CURE, ""), "-DCASE_ASIDE=0"), sd)
            print(f"control: without it -> {'caught' if left else 'NOT CAUGHT'} ({len(left)} of 207)")
            good = good and bool(left)
    print(f"case_step_back_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
