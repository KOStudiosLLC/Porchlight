#!/usr/bin/env python3
"""A folder whose last game was taken out stands on the upper screen, open, when the way back's tile is what is left.

An opened folder leaves the stage as soon as its games are out (navFolderLets.h, `out`). That was never put back: when the row inside
came to stand on the way back later, its last game deleted or carried off, the folder was held to be out of sight and the upper screen stayed
empty until another tile was selected.

The REAL navFolderPop.cpp on a stand-in stage (folder_pop), opened with none to four games. Then the way back's tile is selected, at every one
of the first refreshes after the folder has left the stage and long after, under this folder's name and under another:
  stands   it is there within a moment, and at rest: on the stage, with its dots
  goes     let go again it leaves nothing behind
Control: each of the two places that put `out` back, taken away, must be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ARM9 = HERE.parents[1] / "romsel_dsimenutheme/arm9"
SOURCE = (ARM9 / "source/navFolderPop.cpp").read_text()
BEGIN, WITHIN = "some = out = false;", "if (within) { out = false; f.stays(); return; }"
CASES = [(-1, 9, 0)] + [(games, tile, late) for games in range(5) for tile in (5, 9) for late in (0, 1, 2, 3, 4, 8, 30, 90)]


def build(work, name, text):
    d = work / name
    (d / "graphics").mkdir(parents=True)
    for f in [*(ARM9 / "include").glob("*.h"), *(ARM9 / "source").glob("*.h")]:
        shutil.copy(f, d / f.name)
    for f in ("navRowTile.h",):
        shutil.copy(ARM9 / "source/graphics" / f, d / "graphics" / f)
    shutil.copytree(HERE / "folder_pop/stubs", d, dirs_exist_ok=True)
    shutil.copy(HERE / "folder_pop/way_back.cpp", d / "way_back.cpp")
    (d / "navFolderPop.cpp").write_text(text)
    subprocess.run(["clang++", "-std=gnu++20", "-O1", "-g", "-w", "-DPLAIN", "-DNAV_SELECT_SHEET=1", "-DNAV_FOLDER_POP=1", "-DNAV_FOLDER_SMALL=0", "-DSTAGE_OVERHAUL=1",
                    "-I.", "-o", "t", "way_back.cpp"], cwd=d, check=True)
    return d / "t"


def bad(exe, say):
    n = 0
    for case in CASES:
        r = subprocess.run([str(exe), *map(str, case)], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit(f"nav_folder_emptied_test: FAIL ({case}: exit {r.returncode}) {r.stdout[-300:]}{r.stderr[-300:]}")
        first, stood, shows, aloft, after = map(int, r.stdout.split()[-5:])
        ok = 0 <= first < 60 and stood > 9000 and shows and not aloft and not after
        n += not ok
        if say and not ok:
            print(f"  FAIL: {case[0]} games, tile {case[1]}, {case[2]} later: seen after {first}, {stood} dots at rest, on the stage {shows}, aloft {aloft}, {after} dots left behind")
    return n


def main():
    for part in (BEGIN, WITHIN):
        if SOURCE.count(part) != 1:
            raise SystemExit(f"nav_folder_emptied_test: FAIL (navFolderPop.cpp no longer has: {part})")
    with tempfile.TemporaryDirectory(prefix="folder-emptied.") as t:
        work = pathlib.Path(t)
        wrong = bad(build(work, "real", SOURCE), True)
        print(f"  {len(CASES)} ways onto the way back's tile: {wrong} with an empty or a wrong stage")
        good = not wrong
        for name, text in (("a new one is held to be out of sight", SOURCE.replace(BEGIN, "some = false;")), ("the one that stays is", SOURCE.replace(WITHIN, "if (within) { f.stays(); return; }"))):
            found = bad(build(work, name.replace(" ", "-"), text), False)
            print(f"control: {name} -> {'caught' if found else 'NOT CAUGHT'} ({found} ways)")
            good = good and found
    print(f"nav_folder_emptied_test: {'PASS' if good else 'FAIL'}")
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
