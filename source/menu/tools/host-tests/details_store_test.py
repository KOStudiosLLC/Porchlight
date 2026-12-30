#!/usr/bin/env python3
"""The opened case's heap store: made where the tray's plastic was drawn, never a crash without it.

gameCase.cpp keeps what only an opened case needs (the contents, the tray's
plastic, the settled tray's cache, the lid clips' patch) in one heap block,
DetailsStore, made on the first painted tick that shows the case - where the
plastic was drawn when these buffers were static - or when Details opens or a
quick launch starts if it does not exist yet (memory round 2). This builds the
case harness (tools/host-tests/case_power_tap: the REAL gameCase.cpp on the
host) under AddressSanitizer and UBSan and runs every scenario:

  with the store      every scenario runs to its end; Details opens the case
                      and takes the Game Card out (the store is used)
  store refused       gameCase.cpp with the allocation replaced by nullptr, as
                      when the heap is full: every scenario still runs to its
                      end, Details never opens the case, a quick launch still
                      plays
  staging refused     the case art's staging buffer (heap while an art file is
                      open) never allocated: every scenario runs to its end
                      under ASan/UBSan, the art is never read (the cover shows)

  no press reads     the moulded inside of the new case (casetray.bin, 106 KB) is
  the inside          read a piece a tick before the lid moves: no press does that
                      work, in no scenario that opens the case
  no press draws     the case of before, still there behind the switch (CASE_BODY=0):
  plastic             its plastic (a 128 x 128 texture) is drawn once, on a tick
                      before any Details or quick-launch press, as with the
                      static buffers: no press does that work (a store made
                      only on the press put 9 ticks of it after a Details
                      press, and all of it on a quick launch's first tick).
                      The new case draws no such plastic.

and checks the source: the four buffers are not static arrays again.
Negative controls: a copy whose gameCaseTake() forgets the store check must
open the case with no store and fail (or crash); a copy that makes the store
only on the press must be caught drawing plastic after it.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("pts", HERE / "power_tap_states_test.py")
pts = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pts)
SOURCE = (pts.SRC / "gameCase.cpp").read_text()
ALLOC = "    store = new (std::nothrow) DetailsStore;\n"
STAGING = "        staging.reset(static_cast<u16 *>(aligned_alloc(32, StagingBytes)));\n"
TAKE = "if(!details||!gameCaseEnabled()||!current.id[0]||!store)return false;"
DRAW = "    GameCaseInteriorRaster::casePlastic(plastic); plasticDrawn = true;\n"
READ = "    const size_t bytes = std::min(most, TrayArtBytes - trayArtRead);\n"
AHEAD = " else if (ahead && scale==4096 && !asset && !contentsComing() && !quickLaunch) trayArtStep(4096);" if "(ahead && scale==4096" in SOURCE \
    else " else if (scale==4096 && !asset && !contentsComing() && !quickLaunch && !navRowMoves()) trayArtStep(CASE_ROW && details ? 16384 : 4096);"
ROW_STORE = "heapFreeBytes() < sizeof(DetailsStore) + 100 * 1024 || !ensureStore()"   # the row, at rest, makes it too
TICK_STORE = "    if (!store && !storeRefused) ensureStore();\n"


def plastic_ticks(out):
    """(ticks whose work drew the plastic, first tick of a Details or quick-launch press or None)."""
    drawn, press, marked = [], None, False
    for line in out.splitlines():
        if line.startswith("W plastic"):
            marked = True
        elif line.startswith("U "):
            t = int(line.split()[1])
            if marked:
                drawn.append(t)
                marked = False
            u = pts.parse_u(line)
            if press is None and (u["details"] == "1" or u["quick"].split("/")[0] == "1"):
                press = t
    return drawn, press


def inside_ticks(out):
    """(tick and bytes of every read of the inside, first tick with the lid pressed open or None)."""
    reads, lid, bytes_ = [], None, []
    for line in out.splitlines():
        if line.startswith("W inside "):
            bytes_.append(int(line.split()[2]))
        elif line.startswith("U "):
            t = int(line.split()[1])
            reads += [(t, b) for b in bytes_]
            bytes_ = []
            if lid is None and pts.parse_u(line)["interior"].split("/")[0] != "0":
                lid = t
    return reads, lid


def build(work, name, text, flags=()):
    d = work / name / "case"
    shutil.copytree(pts.KIT / "stubs", d)
    shutil.copy(pts.KIT / "harness.cpp", d / "harness.cpp")
    (d / "gameCase.cpp").write_text(text)
    exe = d / "harness"
    r = subprocess.run(["c++", "-std=c++17", "-O1", "-g", "-w", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                        "-DMENU_POWER_TAP_REPLY=1", *flags, "-I", str(d), "-I", str(pts.SRC), "-I", str(pts.INC), "-I", str(pts.UNI),
                        "-o", str(exe), str(d / "harness.cpp")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"details-store: FAIL the {name} harness does not build:\n{r.stderr[:3000]}")
    return exe


def run_all(exe, sd, scenarios):
    """(crashed scenario or None, ticks Details had the case open, ticks a quick launch played, card taken out)"""
    opened = quick = taken = 0
    for scen, _ in scenarios:
        p = subprocess.run([str(exe), str(sd), str(pts.NITRO), scen, "-"], capture_output=True, text=True)
        if p.returncode or "runtime error" in p.stderr or "AddressSanitizer" in p.stderr:
            return f"{scen} (exit {p.returncode}): {p.stderr[:1500]}", opened, quick, taken
        for line in p.stdout.splitlines():
            if not line.startswith("U "):
                continue
            u = pts.parse_u(line)
            q = u["quick"].split("/")
            view = int(u["interior"].split("/")[0])
            if u["details"] == "1" and q[0] == "0" and view != 0:
                opened += 1
                if view == 2 and int(u["interior"].split("/")[4]) == 4096:
                    taken += 1
            if q[0] == "1" and int(q[1]) > 0:
                quick += 1
    return None, opened, quick, taken


def main():
    fails = []
    for name in ("u16 contents[", "u16 plastic[", "GameCaseTrayCache::Cache trayCache;", "GameCaseItem::ClipPatch clipPatch;"):
        # Only inside DetailsStore, or the OldTray that it holds, may these be arrays or objects of their own.
        outside = SOURCE
        for holder in ("DetailsStore", "OldTray"):
            store = re.search(r"struct %s \{(.*?)\n\};" % holder, SOURCE, re.S)
            outside = outside.replace(store.group(0), "") if store else outside
        if name in outside:
            fails.append(f"gameCase.cpp has a static {name.split('[')[0].split()[-1]} again, outside DetailsStore")
    # The old tray lies in the store or comes from the heap: a pointer is all that is fixed.
    fixed = re.search(r"^\s*(?:static\s+)?OldTray\s+\w+\s*[;{=\[]", re.sub(r"struct DetailsStore \{(.*?)\n\};", "", SOURCE, flags=re.S), re.M)
    if fixed:
        fails.append("gameCase.cpp has a fixed OldTray outside DetailsStore: " + fixed.group(0).strip())
    if not re.search(r"struct DetailsStore \{", SOURCE) or ALLOC not in SOURCE or TAKE not in SOURCE:
        fails.append("gameCase.cpp no longer makes DetailsStore with new(std::nothrow) or gameCaseTake() no longer checks it")
    if fails:
        for f in fails:
            print("details-store: FAIL " + f)
        return 1
    if READ not in SOURCE or AHEAD not in SOURCE:
        print("details-store: FAIL gameCase.cpp no longer reads the inside ahead, a piece a tick")
        return 1
    if DRAW not in SOURCE or TICK_STORE not in SOURCE or ROW_STORE not in SOURCE:
        print("details-store: FAIL gameCase.cpp no longer makes the store on the tick that draws the plastic")
        return 1
    if STAGING not in SOURCE or "u16 staging[" in SOURCE:
        print("details-store: FAIL gameCase.cpp's case art staging is not the heap buffer made when an art file opens")
        return 1
    nostore = SOURCE.replace("store = new (std::nothrow) DetailsStore;", "store = nullptr;")   # asked for again once a cover's run has given its room back
    nostaging = SOURCE.replace(STAGING, "        staging.reset();\n", 1)
    forgets = nostore.replace(TAKE, "if(!details||!gameCaseEnabled()||!current.id[0])return false;", 1)
    marker = '    std::printf("W plastic\\n"); ' + DRAW.lstrip()
    marked = SOURCE.replace(DRAW, marker, 1)
    atpress = marked.replace(TICK_STORE, "", 1).replace(ROW_STORE, "true", 1)   # the store made only on the press
    reads = SOURCE.replace(READ, READ + '    std::printf("W inside %u\\n", unsigned(bytes));\n', 1)
    atlid = reads.replace(AHEAD, "", 1)          # the inside read only when the lid opens
    with tempfile.TemporaryDirectory(prefix="details-store-") as work:
        work = pathlib.Path(work)
        sd = work / "sd"
        pts.write_assets(sd)
        exes = {n: build(work, n, t) for n, t in (("store", SOURCE), ("nostore", nostore), ("forgets", forgets),
                                                  ("nostaging", nostaging), ("reads", reads), ("atlid", atlid))}
        exes.update({n: build(work, n, t, ("-DCASE_BODY=0",)) for n, t in (("marked", marked), ("atpress", atpress))})
        listing = subprocess.run([str(exes["store"]), str(sd), str(pts.NITRO), "list", "-"],
                                 capture_output=True, text=True, check=True).stdout.split("\n")
        scenarios = [(l.split()[0], int(l.split()[1])) for l in listing if l.strip()]
        starts = any(n.startswith('quick-launch') for n, _ in scenarios)   # none where every start goes by card
        crash, opened, quick, taken = run_all(exes["store"], sd, scenarios)
        if crash or not opened or not taken or (starts and not quick):
            print(f"details-store: FAIL with the store: crash={crash} opened={opened} taken={taken} quick={quick}")
            return 1
        print(f"details-store: with the store, {len(scenarios)} scenarios under ASan/UBSan: Details had the case open "
              f"{opened} ticks, a piece out {taken}, quick launch {quick} ticks")
        crash, opened, quick, _ = run_all(exes["nostore"], sd, scenarios)
        if crash or opened or (starts and not quick):
            print(f"details-store: FAIL with the store refused: crash={crash} opened={opened} quick={quick}")
            return 1
        print(f"details-store: store refused: {len(scenarios)} scenarios ran to the end, the case stayed closed, "
              f"the quick launch played ({quick} ticks)")
        crash, opened, quick, _ = run_all(exes["nostaging"], sd, scenarios)
        if crash:
            print(f"details-store: FAIL with the art's staging refused: crash={crash}")
            return 1
        print(f"details-store: art staging refused: {len(scenarios)} scenarios ran to the end under ASan/UBSan "
              f"(the art is not read, the cover shows)")
        crash, opened, _, _ = run_all(exes["forgets"], sd, scenarios)
        if not crash and not opened:
            print("details-store: FAIL negative control: a gameCaseTake() without the store check was not caught")
            return 1
        print(f"details-store: negative control (gameCaseTake() without the store check) caught: "
              f"{'crashed: ' + crash.split(':')[0] if crash else f'opened the case on {opened} ticks'}")
        late, caught, lids = [], 0, 0
        for scen, _ in scenarios:
            args = [str(sd), str(pts.NITRO), scen, "-"]
            got, lid = inside_ticks(subprocess.run([str(exes["reads"])] + args, capture_output=True, text=True, check=True).stdout)
            if lid is None:
                continue
            lids += 1
            if not got or max(t for t, _ in got) >= lid or max(b for _, b in got) > 4096:
                late.append(f"{scen}: the lid opens on tick {lid}, the inside's last piece came on tick {max([t for t, _ in got] or [-1])}, its largest was {max([b for _, b in got] or [0])} B")
            got, lid = inside_ticks(subprocess.run([str(exes["atlid"])] + args, capture_output=True, text=True, check=True).stdout)
            if any(t >= lid and b > 4096 for t, b in got):
                caught += 1
        if late or not lids:
            for l in late or ["no scenario opened the case"]:
                print("details-store: FAIL a press reads the inside: " + l)
            return 1
        if caught != lids:
            print(f"details-store: FAIL negative control: an inside read only at the lid was caught in {caught} of {lids} scenarios")
            return 1
        print(f"details-store: the inside is read before the lid moves, 4 KB a tick at most, in all {lids} scenarios that open it; read only at the lid, it is caught in each")
        before = subprocess.run([str(exes["marked"]), str(sd), str(pts.NITRO), "list", "-"], capture_output=True, text=True, check=True).stdout.split("\n")
        scenarios = [(l.split()[0], int(l.split()[1])) for l in before if l.strip()]
        late = []
        caught = 0
        for scen, _ in scenarios:
            args = [str(sd), str(pts.NITRO), scen, "-"]
            drawn, press = plastic_ticks(subprocess.run([str(exes["marked"])] + args, capture_output=True, text=True, check=True).stdout)
            if len(drawn) != 1 or (press is not None and drawn[0] >= press):
                late.append(f"{scen}: plastic drawn on ticks {drawn}, first press on tick {press}")
            drawn, press = plastic_ticks(subprocess.run([str(exes["atpress"])] + args, capture_output=True, text=True, check=True).stdout)
            if press is not None and any(t >= press for t in drawn):
                caught += 1
        if late:
            for l in late:
                print("details-store: FAIL a press draws the plastic: " + l)
            return 1
        if not caught:
            print("details-store: FAIL negative control: a store made only on the press was not caught drawing plastic after it")
            return 1
        print(f"details-store: the case of before (CASE_BODY=0): the plastic is drawn once, before any press, in all {len(scenarios)} scenarios; "
              f"a store made only on the press is caught drawing it after the press in {caught}")
    print("PASS details-store: the opened case's store is made on demand, no press draws its plastic, and without it nothing crashes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
