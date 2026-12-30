#!/usr/bin/env python3
"""A step along a row reads the tiles it is about to show: wiring.

The tiles of a row beyond the first screen are read in the background, and only
while nothing is held or queued and no preview has the card. A walk along the
row outran that, and every tile came into view as the unread-game picture and
changed to its own when the cursor landed on it (the owner, on the console,
17 Dec 2026). A step now reads the tile it brings into view (two on) and the
one behind it (three on) first. The frame-by-frame proof is an emulator
recording counted by the lane's unread-tiles.py (92 frames with a "?" tile
before, 0 after, Right held from the moment a folder opens); this test pins
the lines that proof depends on, each with a broken-wiring control.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path

SOURCE = (Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source/fileBrowse.cpp").read_text()
READ = "if (jumpTo < 0) for (int ahead = 2; ahead <= 3; ahead++) navEnsureSlot(dirContents, CURPOS + (right ? ahead : -ahead), false);"
OWN = "navEnsureSlot(dirContents, CURPOS, jumpTo < 0);"
EDGE = "int pos = CURPOS + (right ? 2 : -2);"
SHOW = "navIconUpdate(dirContents, pos);"


def errors(b):
    checks = {
        "a step reads the two tiles ahead of its view": READ in b,
        "they are read after the step's own tile and before the tile coming into view is shown":
            READ in b and OWN in b and EDGE in b and SHOW in b and b.find(OWN) < b.find(READ) < b.find(EDGE) < b.find(SHOW, b.find(EDGE)),
        "the tile shown at the edge is the one that was read": EDGE in b and "(right ? ahead : -ahead)" in b,
        "a tile filled on demand marks itself read, so it is read once":
            "if (i < 0 || i > 39 || navSlotReady[i]) return;" in b and "navFillSlotBody(dirContents, i);\n    navSlotReady[i] = true;" in b,
        "a tile that is not read still shows the unread-game picture, never another tile's":
            "if (navTwoPhaseActive && !navSlotReady[i]) { iconPlaceholder(dirContents[idx].isDirectory, i); return; }" in b,
    }
    return [name for name, ok in checks.items() if not ok]


bad = errors(SOURCE)
assert not bad, "FAIL: " + ", ".join(bad)
print("PASS a step reads the tiles it is about to show")
controls = [
    ("\t\t" + READ + "\n", ""),
    ("for (int ahead = 2; ahead <= 3; ahead++)", "for (int ahead = 3; ahead <= 3; ahead++)"),
    ("if (jumpTo < 0) for (int ahead", "for (int ahead"),
    ("CURPOS + (right ? ahead : -ahead)", "CURPOS + ahead"),
    ("int pos = CURPOS + (right ? 2 : -2);", "int pos = CURPOS + (right ? 4 : -4);"),
]
for old, new in controls:
    assert old in SOURCE, "control anchor missing: " + old[:50]
    assert errors(SOURCE.replace(old, new)), "FAIL undetected negative control: " + old[:50]
print(f"PASS a step reads ahead: all {len(controls)} broken-wiring controls detected")
