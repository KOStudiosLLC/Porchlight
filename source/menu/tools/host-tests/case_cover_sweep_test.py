#!/usr/bin/env python3
"""A game's real cover always runs over its drawn box, and never comes from one picture to the next.

The REAL gameCase.cpp with a stage of its own (home_row_case_test's), as the menu and as Home: one step, the box stands in plain
paper, its artwork is read and the cover runs over it. Counted on the stage, picture by picture, while the box stands:
  most     dots of the box that become clearly another colour in one refresh: never more than MOST of them
  new      a new picture in every refresh, from the first to the last, whether the menu comes by in every refresh, in every third, or not
           at all for twenty (it opens Details, looks for a clip, reads the card)
  end      at the last one the stage holds, dot for dot, the box drawn with that cover
  beside   a theme's tall clock that is drawn in the stage's first rows, above the box, neither stops it nor keeps it from beginning,
           and the box that stands is not drawn anew for it, just as it stood
  light    a box that sways under such a clock is never drawn the old way (gameCaseRaster.h, without its light and its edge): not in one picture.
           The stage here has the console's rule for it: rows that wait for their refresh are nobody's to draw on
  taken    whatever stops it at any step (a hand that turns the box, a look, Details, another drawing on the stage): the box drawn
           anew has the cover as far as the screen had
  no room  with no memory for it the cover still runs, a whole picture at a time
Control: the cover put on whole, the art left behind by the screen, and a front that lies the other way on the art must each be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import multiprocessing.pool
import pathlib
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("hrc", HERE / "home_row_case_test.py")
hrc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hrc)
csp, pts = hrc.csp, hrc.pts
MOST, APART, STEP = 34, 9, 22      # of a hundred; STEP: a hand's first picture has the cover a step further
OPENS = hrc.OPENS.replace("bodyStageOpen(CaseStage &s, bool, bool) { s = {hostStage", "bodyStageOpen(CaseStage &s, bool, bool mine) { if (waits && !mine) return false; if (!_caseStageHeld) waits = true; _caseStageHeld = true; s = {hostStage") + "bool ThemeTextures::stripOpen(u16 *&a, u16 *&b) { a = hostStage + 20 * 256 + 32; b = nullptr; return true; }\n"
STAGE = {"void caseStageClose(int, int, int, int, bool) {}": "static inline int closes = 0; static inline bool waits = false, together = false; void caseStageClose(int, int, int, int, bool drop) { ++closes; waits = waits || !drop; }",
         "bool caseStageBusy(bool = false) const { return false; }": "bool caseStageBusy(bool = false) const { return waits; }", "static void deferBgSub(bool) {}": "static void deferBgSub(bool on) { together = on; }",
         "bool stripOpen(u16 *&, u16 *&) { return false; }": "bool stripOpen(u16 *&, u16 *&);"}
MAIN = OPENS + r'''
#ifdef HOME_GUEST
bool homeMenuPausedSelection() { return false; }
void homeEndingAheadDrop() {}
bool navInputRuns() { return false; }
#endif
static int apart(const u16 *a, const u16 *b, int &of) {        // dots of the box that differ clearly, of a hundred
    int n = 0; of = 0;
    for (int y = 0; y < Height; ++y) for (int x = CaseStage::span0[y]; x < CaseStage::span1[y]; ++x) { const u16 p = a[(y + 20) * 256 + x], q = b[(y + 20) * 256 + x]; ++of;
        n += std::max({std::abs((p & 31) - (q & 31)), std::abs((p >> 5 & 31) - (q >> 5 & 31)), std::abs((p >> 10 & 31) - (q >> 10 & 31))}) > 6; }
    return of ? n * 100 / of : 0;
}
static void anew(u16 *out) {                                   // the box as it is drawn from its art, where it stands
    static u16 kept[256 * 192]; memcpy(kept, tex().hostStage, sizeof kept);
    auto to = caseTo(4096, 4096, int(-bodyDrawn.y * 256), 4096); tex().bodyStageOpen(caseStage, true); to.first = caseStage.first; to.back0 = caseStage.back0; caseUnder.valid = false;
    CaseStage::closed(to, bodyDrawn, caseArt()); memcpy(out, tex().hostStage, sizeof kept); memcpy(tex().hostStage, kept, sizeof kept); caseUnder.valid = false;
}
// sweep SD NITRO EACH STOP HOW: a pass at every so many refreshes; STOP: at this step of the run HOW happens (0 nothing, 1 a hand turns it, 2 Details, 3 the stage is drawn on, 4 the menu is away, 5 somebody draws above the box; 6: from the key on, every fourth refresh, as a blinking battery does; 7: every tenth)
int main(int, char **argv) {
    hostSlots = 9; sdRoot = argv[1]; nitroRoot = argv[2]; const int each = std::atoi(argv[3]), stop = std::atoi(argv[4]), how = std::atoi(argv[5]);
    for (int i = 0; i < 9; ++i) { std::memcpy(gameTid[i], i & 1 ? "ABCE" : "CRDE", 5); isValid[i] = true; for (int k = 0; k < 16; ++k) bnriconTile[i].palette[k] = u16(k * (i + 3) * 71 & 0x7fff); for (int k = 0; k < 512; ++k) bnriconTile[i].icon[k] = u8(k * (i + 1) + 17); }
    for (int i = 0; i < 256 * 192; ++i) tex().hostBack[i] = tex().hostStage[i] = 0x8000 | 25 << 10 | 25 << 5 | 25;
    static u16 was[256 * 192], fresh[256 * 192]; ms().cursorPosition[0] = 4; gameCaseFromFile(); boxArtLoaded = true;
    int most = 0, pictures = 0, refreshes = 0, end = -1, taken = -1, of = 0; bool ran = false, stopped = false;
    bool clock = false; int busy = 0, first = 0, again = 0, old = 0;                                       // refreshes: from the first new picture to the last
    for (int t = 0; t < 400; ++t) {   // (the step so early that nothing is read ahead: the next box comes in plain paper)
        memcpy(was, tex().hostStage, sizeof was); const bool plain = casePlain() && comes == Comes::No && scale == 4096 && exteriorRasterValid, ran0 = sweepRoom || coverRuns > 0;
        ++vblankCount; if (!tex().together) tex().waits = false;
        if (clock && t % (how == 7 ? 10 : how == 6 ? 4 : 1) == 0) { tex()._caseStageHeld = false; tex()._caseTaken[0] = 0; tex()._caseTaken[1] = 5; } gameCaseCoverVBlank();   // (a theme's tall clock)
        if (t == 40) { clock = how >= 6; ms().cursorPosition[0] = 5; gameCaseLeaveNow(); gameCaseLeave(true, 1); boxArtLoaded = false; }
        if (t == 49) { gameCaseFromFile(); boxArtLoaded = true; }
        if (stop && !stopped && sweepRoom && sweeps.at == stop) {
            stopped = true;
            if (how == 4) busy = 20;                               // the menu does not come by for that long
            else if (how == 5) clock = true;
            else {
                memcpy(was, tex().hostStage, sizeof was);
                if (how == 1) hands.turn = 1; else if (how == 2) gameCaseSetDetails(true); else exteriorRasterValid = false;
                const CaseBody::Pose stood = bodyDrawn; tex().waits = false; /* the strip has gone out: the first pass that may draw */ gameCaseTick(); const CaseBody::Pose now = bodyDrawn; bodyDrawn = stood; anew(fresh); bodyDrawn = now; taken = apart(was, fresh, of); hands.turn = 0; continue;
            }
        }
        const int closes = tex().closes, draws = tex().draws; const CaseBody::Pose stood = bodyDrawn;
        if (busy) --busy; else if (t % each == 0) gameCaseTick();
        if (t > 49 && comes == Comes::No && scale == 4096 && tex().closes != closes && !memcmp(&stood, &bodyDrawn, sizeof stood)) ++again;      // drawn anew, just as it stood
        if (t > 49 && comes == Comes::No && scale == 4096 && climbs == Climb && tex().draws != draws) ++old;
        if (clock && !sweepRoom && coverRuns > 0) taken = 100;           // the refresh has lost it: from here on it would be drawn anew
        if (t <= 49 || !plain) continue;
        const int d = apart(was, tex().hostStage, of); const bool runs = sweepRoom || coverRuns > 0;
        if (ran0 || runs) { most = std::max(most, d); ran = true; if (memcmp(was, tex().hostStage, sizeof was)) { if (!pictures++) first = t; refreshes = t - first + 1; } }
        if (ran && !runs && coverRuns < 0 && end < 0) { anew(fresh); end = 0; for (int y = 0; y < Height; ++y) for (int x = CaseStage::span0[y]; x < CaseStage::span1[y]; ++x) end += fresh[(y + 20) * 256 + x] != tex().hostStage[(y + 20) * 256 + x]; }
    }
    std::printf("%d %d %d %d %d %u %s %d %d\n", most, pictures, refreshes, end, taken, unsigned(current.flags), current.id[0] ? current.id : "-", again, old);
}
'''


def build(work, name, text, home):
    """home_row_case's build, with the strip; the menu: the same without HOME_GUEST."""
    real, stage, source, make, host = subprocess.run, dict(hrc.STAGE), csp.SOURCE, csp.build, []

    def made(work, name, *rest):
        text = (pts.KIT / "stubs/gameCaseHost.h").read_text()
        for old, new in csp.DRAWN.items():
            text = text.replace(old, new)
        host.append(text)
        return make(work, name, *rest)
    csp.build = made

    def run(command, **how):
        if command[0] == "c++" and not home:                       # (home_row_case leaves out the start by card, which Home has not)
            command = [c for c in command if c != "-DHOME_GUEST=1"]
            (work / name / "gameCaseHost.h").write_text(host[-1])
        return real(command, **how)
    hrc.STAGE.update(STAGE)
    csp.SOURCE, hrc.MAIN, hrc.OPENS, opens, main_ = text, MAIN, "", hrc.OPENS, hrc.MAIN
    subprocess.run = run
    try:
        return hrc.build(work, name)
    finally:
        subprocess.run, csp.SOURCE, csp.build, hrc.MAIN, hrc.OPENS = real, source, make, main_, opens
        hrc.STAGE.clear()
        hrc.STAGE.update(stage)


def go(job):
    exe, sd, *a = job
    r = subprocess.run([str(exe), str(sd), str(pts.NITRO), *map(str, a)], capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError(f"sweep {a}: exit {r.returncode}\n{r.stderr[:2000]}")
    f = r.stdout.split()
    return a, [int(v) for v in f[:6]], f[6], int(f[7]), int(f[8])


def check(exe, sd, pool, say, smooth=True):
    bad, usual = 0, None
    for (each, stop, how), (most, pictures, refreshes, end, taken, flags), ident, again, old in pool.map(go, [(exe, sd, 1, 0, 0), (exe, sd, 3, 0, 0)] + [(exe, sd, 1, stop, how) for stop in range(2, 12) for how in (1, 2, 3, 4, 5)] + [(exe, sd, 1, 99, 6), (exe, sd, 1, 99, 7), (exe, sd, 3, 99, 7)]):
        whole = ident == "ABCE" and not flags & 8
        if stop and how < 4:
            ok = whole and 0 <= taken <= (STEP if how == 1 else APART)
        else:
            ok = whole and end == 0 and taken < 0 and (not smooth or (most <= MOST and refreshes == pictures and 10 <= pictures <= 14))
        usual = again if usual is None else usual                  # (the first one: nothing beside it)
        ok = ok and (how < 5 or again <= usual + 2) and not old
        bad += not ok
        if say and (not ok or not stop):
            print(f"  {'' if ok else 'FAIL: '}a pass every {each}, {'to its end' if not stop else f'stopped at {stop} by {how}'}: {pictures} new pictures in {refreshes} refreshes, at most {most} % in one, {end} dots wrong at the end, taken over {taken} % apart, {ident} {flags}, drawn anew as it stood: {again} times, the old way: {old}")
    check.anew = usual, again
    return bad


ROWS = next(l for l in csp.SOURCE.splitlines(True) if l.endswith("caseRowsBack();\n") and "&bodyDrawn" in l)
AFTER = csp.SOURCE[csp.SOURCE.index(ROWS) + len(ROWS):].split("#endif\n    if (interior.active()")[0]


def main():
    with tempfile.TemporaryDirectory(prefix="case-cover-sweep.") as d, multiprocessing.pool.ThreadPool(4) as pool:
        work = pathlib.Path(d)
        sd = work / "sd"
        pts.write_assets(sd)
        good, text = True, csp.SOURCE
        for home in (False, True):
            bad = check(build(work, "home" if home else "menu", text, home), sd, pool, True)
            print(f"  as {'Home' if home else 'the menu'}: {bad} of 55 wrong; drawn anew as it stood {check.anew[0]} times, {check.anew[1]} with a clock")
            good = good and not bad
        room = "sweepRoom.reset(static_cast<u16 *>(aligned_alloc(32, StagingBytes))); if (!sweepRoom) return false;"
        for name, old, new, smooth in (("no room", room, "return false;", False),):
            if text.count(old) != 1:
                raise SystemExit(f"case_cover_sweep_test: FAIL (gameCase.cpp no longer has: {old})")
            (a, v, ident, *_), = pool.map(go, [(build(work, "no-room", text.replace(old, new), False), sd, 1, 0, 0)])
            print(f"  no room for it: {v[1]} pictures in {v[2]} refreshes, at most {v[0]} % in one, {ident} {v[5]}")
            good = good and v[1] >= 10 and ident == "ABCE" and not v[5] & 8
        for name, old, new in (("put on whole", "    const int to = sweeps.at + 1; const u16", "    const int to = CasePlain::Runs; const u16"),
                               ("the art is left behind", "    if (coverRuns <= coverLaid || !casePlain()) return;", "    return;"),
                               ("the art is not as far as the screen", "coverRuns = sweeps.at; sweepRoom.reset(); }", "coverRuns = std::max(0, sweeps.at - 4); sweepRoom.reset(); }"),
                               ("a strip only every third refresh", "    if (sweeps.on && sweepAlone()", "    if (vblankCount % 3 == 0 && sweeps.on && sweepAlone()"),
                               ("a clock above the box stops it", "caseStage.covered->x0[y] < caseStage.covered->x1[y]", "true"),
                               ("the box that stands is drawn anew for the clock", ROWS, "    if (sweepRoom) caseRowsBack();\n"),
                               ("the rows go out before the box that sways", ROWS + AFTER, "    if (exteriorRasterValid && caseStraight && scale == 4096) caseRowsBack();\n    if (coverSweeps(pose)) return;\n    coverCatchesUp();\n")):
            if text.count(old) != 1:
                raise SystemExit(f"case_cover_sweep_test: FAIL (gameCase.cpp no longer has: {old.strip()})")
            found = check(build(work, name.replace(" ", "-"), text.replace(old, new), False), sd, pool, False)
            print(f"control: {name} -> {'caught' if found else 'NOT CAUGHT'} ({found} of 55; drawn anew as it stood {check.anew[0]} times, {check.anew[1]} with a clock)")
            good = good and bool(found)
    print(f"case_cover_sweep_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
