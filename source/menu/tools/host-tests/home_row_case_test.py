#!/usr/bin/env python3
"""Home's row: the next game's case is there at once, in its own plain paper, and comes from the side.

Home has no free picture layer; it reads the covers beside the selected one ahead where its heap has the room. Until CASE_ASIDE the case that was left shrank away and the stage
stood empty until the next cover had been read: half a second at a console's speed. The REAL gameCase.cpp on the host, built as
Home (case_power_tap's harness, case_strange_paper's row), one picture at every 1st to 4th refresh, one to three steps, both ways:
  comes    the selected game's case is on the stage 12 refreshes after the last step at the latest, and never gone again
  paper    a case in plain paper has the icon of the selected game
  end      at rest it is that game's own case, whole, in its place
  busy     the same when the row's cover was asked for before a pass could bring the case (there 13 refreshes after that step: LAST and a bit)
  runs     an arrow held down: once the row runs no case is drawn, so that no pass is long; the selected one comes when it stands, let go or not
  held     the held game's tile asks for nothing: its picture comes its own way. Without a picture its box comes as any other's does, never an icon in between
Control: CASE_ASIDE=0, the way it was, comes later than that.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import multiprocessing.pool
import multiprocessing
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("csp", HERE / "case_strange_paper_test.py")
csp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(csp)
pts = csp.pts
LAST = 12
MAIN = "#if CASE_PAPER\n" + csp.MAIN[:csp.MAIN.index("// strange SD")] + "#endif\n@OPENS@" + r'''
static int hostHeld = -1;
bool homeMenuPausedSelection() { return CURPOS == hostHeld; }
static bool hostBox = false;
bool homeMenuHeldBox() { return hostBox; }   // the held game has no picture of its own, its box stands for it
void homeEndingAheadDrop() {}
static int runsFrom = 0, runsTo = 0, now = 0;   // the arrow is held and repeats
bool navInputRuns() { return now >= runsFrom && now < runsTo; }
// row SD NITRO EACH HELD BUSY tick:side... ; EACH: a pass at every so many refreshes; HELD: the row that is the held game's, or -1; BUSY: no pass for so long after the last step
int main(int argc, char **argv) {
    sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]); hostHeld = std::atoi(argv[4]); const int busy = std::atoi(argv[5]);
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i & 1 ? "ABCE" : "CRDE", 5); isValid[i] = true; for (int k = 0; k < 16; ++k) bnriconTile[i].palette[k] = u16(k * (i + 3) * 71 & 0x7fff); for (int k = 0; k < 512; ++k) bnriconTile[i].icon[k] = u8(k * (i + 1) + 17); }
    int press[8], side[8], n = 0, last = 0, rest = -1; bool before = false;
    for (int a = 6; a < argc && n < 8; ++a, ++n) { std::sscanf(argv[a], "%d:%d", &press[n], &side[n]); last = press[n]; }
    if (const char *e = std::getenv("RUNS")) std::sscanf(e, "%d:%d", &runsFrom, &runsTo);
    hostBox = std::getenv("BOX");
    int shutFrom = 0, shutTo = 0; if (const char *e = std::getenv("SHUT")) std::sscanf(e, "%d:%d", &shutFrom, &shutTo);   // somebody else has the stage
    ms().cursorPosition[0] = 4; gameCaseFromFile(); boxArtLoaded = true;
    for (int t = 0; t < last + 90; ++t) {
        ++vblankCount; now = t;
        for (int i = 0; i < n; ++i) if (press[i] == t) { ms().cursorPosition[0] += side[i]; gameCaseLeaveNow(); gameCaseLeave(true, side[i]); boxArtLoaded = false; rest = t + 9; }
        if (t >= rest && rest >= 0 && (CURPOS != hostHeld || hostBox)) { gameCaseFromFile(); boxArtLoaded = true; rest = -1; }
        ThemeTextures::locked = t >= shutFrom && t < shutTo;
        if (shutTo && t == shutTo) { gameCaseFromFile(); boxArtLoaded = true; }
        if (t % each || (t > last && t < last + busy)) continue;
        gameCaseTick();
#if CASE_ASIDE
        const bool placed = !aside.on || (!aside.leaves && std::abs(aside.place()) < 1024);
#else
        const bool placed = true;
#endif
#if CASE_ASIDE
        if (ThemeTextures::locked && aside.on) std::printf("slides %d\n", t);   // what is left of its way, the next one would take up
#endif
        if (t > runsFrom + 6 && t < runsTo) std::printf("run %d %d\n", t, int(scale > 0));
        const bool here = wanted && scale > 3600 && placed && !strcmp(current.id, gameTid[CURPOS]);
        if (t < press[0]) before = here;
        if (t == press[0]) std::printf("before %d\n", int(before));
        if (t >= last) std::printf("stage %d %d\n", t - last, int(here));
#if CASE_PAPER
        if (wanted && casePlain() && current.id[0] && !next.id[0] && !ownPaper()) std::printf("strange %d\n", t);
#endif
    }
#if CASE_ASIDE
    const bool still = !aside.on && !aside.place();
#else
    const bool still = true;
#endif
    std::printf("busy %d\n", int(wanted || scale || current.id[0] || next.id[0]));   // then the stage is never free for the held game's picture
    std::printf("end %s %u %d %d\n", current.id[0] ? current.id : "-", unsigned(current.flags), scale, int(still));
}
'''
MALLOC = "#pragma once\n#include <cstdlib>\ninline void *memalign(size_t to, size_t bytes) { void *p = nullptr; return posix_memalign(&p, to < sizeof(void *) ? sizeof(void *) : to, bytes) ? nullptr : p; }\n"


# The harness has no stage of the case's own (every picture goes through the arena); here it has one, for that is what goes aside.
STAGE = {
    "bool bodyStageOpen(CaseStage &, bool, bool = false) { return false; }":
        "u16 hostStage[256 * 192] = {}, hostBack[256 * 192] = {};\n    bool bodyStageOpen(CaseStage &s, bool, bool = false);",
    "static inline bool _caseStageHeld = false;": "static inline bool _caseStageHeld = true;",
}
OPENS = """
u16 *colorTable = nullptr;
static StageCompose::Covered hostCovered;
bool ThemeTextures::bodyStageOpen(CaseStage &s, bool, bool) { s = {hostStage + 20 * 256 + 32, nullptr, hostBack + 20 * 256 + 32, nullptr, nullptr, &hostCovered, true, 1}; return true; }
"""


def build(work, name, *defines):
    """case_strange_paper's build, as Home: a stage, no start by card, and the console's memalign for homeRoom.h."""
    real, host = subprocess.run, pts.KIT / "stubs/gameCaseHost.h"

    def run(command, **how):
        if command[0] == "c++":
            d = work / name
            (d / "malloc.h").write_text(MALLOC)
            text = (d / "gameCaseHost.h").read_text().splitlines(True)
            (d / "gameCaseHost.h").write_text("".join(l for l in text if "launchCard" not in l and "LaunchCard" not in l))
            stage = d / "graphics/ThemeTextures.h"
            text = stage.read_text()
            for old, new in STAGE.items():
                assert text.count(old) == 1, old
                text = text.replace(old, new)
            stage.write_text(text)
            command = command[:1] + ["-DHOME_GUEST=1", *defines] + command[1:] + ["-fno-sanitize=shift,signed-integer-overflow", "-fwrapv"]   # (caseBody shifts negative numbers, and a face seen from its edge counts on sums that wrap)
        return real(command, **how)
    assert "launchCardHand" in host.read_text()
    subprocess.run = run
    try:
        csp.MAIN2 = main = MAIN.replace("@OPENS@", OPENS)   # (as its second main: with a card for stat())
        return csp.build(work, name, csp.SOURCE, main)
    finally:
        subprocess.run = real


def walk(job):
    exe, sd, each, held, busy, steps, *box = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), str(each), str(held), str(busy), *steps], capture_output=True, text=True, env={"BOX": "1"} if box else None)
    if r.returncode:
        raise RuntimeError(f"walk {steps}: exit {r.returncode}\n{r.stderr[:2000]}")   # (not SystemExit: it would end the worker, and the pool would wait for ever)
    lines = [l.split() for l in r.stdout.splitlines()]
    if ["before", "1"] not in lines:
        raise RuntimeError(f"walk {steps}: no case stood there before the first step")
    here = [(int(l[1]), l[2] == "1") for l in lines if l[0] == "stage"]
    first = next((t for t, on in here if on), 999)
    return steps, each, first, all(on for t, on in here if t >= first), sum(l[0] == "strange" for l in lines), lines[-1][1:]


def main():
    walks = [["90:1"], ["90:-1"]] + [["90:1", f"{90 + d}:{s}"] for d in (1, 3, 6, 9, 14, 20) for s in (1, -1)] + [["90:-1", f"{90 + d}:-1", f"{90 + 2 * d}:1"] for d in (2, 5, 8)]
    with tempfile.TemporaryDirectory(prefix="home-row-case.") as d, multiprocessing.Pool(4) as pool:
        work = pathlib.Path(d)
        sd = work / "sd"
        pts.write_assets(sd)
        exe = build(work, "home")
        good = True
        done = pool.map(walk, [(exe, sd, each, -1, 0, w) for each in (1, 3) for w in walks] + [(exe, sd, 1, -1, 13, w) for w in walks[:2]])
        for steps, each, first, stays, strange, end in done:
            at = 4 + sum(int(s.split(":")[1]) for s in steps)
            own = ["ABCE" if at & 1 else "CRDE", end[1], "4096", "1"]
            if first > (LAST if done.index((steps, each, first, stays, strange, end)) < len(done) - 2 else 13 + LAST) or not stays or strange or end != own or int(end[1]) & 8 or not int(end[1]) & 1:
                good = False
                print(f"  FAIL: steps {' '.join(steps)}, a pass every {each}: there after {first}, stays {stays}, in strange paper {strange}, at the end {' '.join(end)}")
        print(f"  {len(done)} walks: the next case is there after {max(d[2] for d in done)} refreshes at most (one picture a refresh: {max(d[2] for d in done if d[1] == 1)})")
        held = pool.map(walk, [(exe, sd, each, 5, 0, ["90:1"]) for each in (1, 3)])
        if any(h[2] != 999 or h[5][0] != "-" for h in held):
            good = False
            print(f"  FAIL: the row brought a case for the held game's tile: {held}")
        boxed = pool.map(walk, [(exe, sd, each, 5, 0, w, True) for each in (1, 3) for w in (["90:1"], ["90:-1", "110:1", "130:1"])])
        if any(b[2] > LAST or not b[3] or b[4] or b[5] != ["ABCE", b[5][1], "4096", "1"] for b in boxed):
            good = False
            print(f"  FAIL: the held game without a picture: its box does not come as the row's others do: {boxed}")
        ran = []
        for each in (1, 2, 3):
            for more in (0, 60):        # let go as the last tile comes, and held on at the row's end
                r = subprocess.run([str(exe), str(sd), str(pts.NITRO), str(each), "-1", "0", "90:-1", "108:-1", "114:-1"], capture_output=True, text=True, env={"RUNS": f"108:{116 + more}"})
                lines = [l.split() for l in r.stdout.splitlines()]
                drawn = [int(l[1]) for l in lines if l[0] == "run" and l[2] == "1" and int(l[1]) < 116]
                first = next((int(l[1]) for l in lines if l[0] == "stage" and l[2] == "1"), 999)
                ran.append(first)
                if r.returncode or first > (LAST + 12 if more else LAST + 2) or lines[-1][1:] != ["ABCE", lines[-1][2], "4096", "1"]:
                    good = False
                    print(f"  FAIL: the arrow held, a pass every {each}, held on for {more}: exit {r.returncode}, a case drawn at {drawn[:4]}, there after {first}, at the end {' '.join(lines[-1])}")
        print(f"  the arrow held: the selected case stands {min(ran)} to {max(ran)} refreshes after its last tile")
        def shut(which):   # one step away from the held game and back, at every distance: is the stage given back to its picture?
            jobs = [(each, back) for each in (1, 2, 3) for back in range(1, 70)]
            with multiprocessing.pool.ThreadPool(4) as threads: out = threads.map(lambda j: subprocess.run([str(which), str(sd), str(pts.NITRO), str(j[0]), "4", "0", "10:1", f"{10 + j[1]}:-1"], capture_output=True, text=True), jobs)
            return [j for j, r in zip(jobs, out) if r.returncode or "busy 1" in r.stdout]
        kept = shut(exe)
        print(f"  one step away from the held game and back, 207 distances: {len(kept)} where its picture never comes {kept[:3] if kept else ''}")
        good = good and not kept
        slid = []
        for each in (1, 2, 3):
            for cut in range(92, 112):      # a clip or a locked stage takes the stage somewhere on the way
                r = subprocess.run([str(exe), str(sd), str(pts.NITRO), str(each), "-1", "0", "90:-1"], capture_output=True, text=True, env={"SHUT": f"{cut}:{cut + 14}"})
                lines = [l.split() for l in r.stdout.splitlines()]
                if r.returncode or any(l[0] == "slides" for l in lines) or lines[-1][1:] != ["ABCE", lines[-1][2], "4096", "1"]:
                    slid.append((each, cut, r.returncode, " ".join(lines[-1])))
        print(f"  the stage taken on the way, 60 moments: {len(slid)} where its way is kept for the next case, or that is not right at the end {slid[:2] if slid else ''}")
        good = good and not slid
        was = build(work, "was", "-DCASE_ASIDE=0")
        late = min(w[2] for w in pool.map(walk, [(was, sd, each, -1, 0, ["90:1"]) for each in (1, 3)]))
        print(f"control: as it was -> {'caught' if late > LAST else 'NOT CAUGHT'} (there after {late} at the earliest)")
        good = good and late > LAST
    print(f"home_row_case_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
