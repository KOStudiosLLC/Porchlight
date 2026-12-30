#!/usr/bin/env python3
"""The page keys' glide (L on the first page, R on the last): wiring that keeps
every tile's picture its own while the row passes it.

The row has six picture banks, so a glide across more tiles has to load each
tile's picture as it comes into view, and must not load anything for the far
end while the starting tiles are still on screen. The frame-by-frame proof is
an emulator recording judged by the lane's glidecheck.py; this test pins the
lines that proof depends on, each with a broken-wiring control.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path

SOURCE = (Path(__file__).resolve().parents[2] / "romsel_dsimenutheme/arm9/source/fileBrowse.cpp").read_text()


def errors(b):
    target = "\t\t\taim();\n\t\t\tnavSlidePending = true;"
    read = "for (int i = first; i < first + count; i++) navEnsureSlot(dirContents, i, false);"
    banks = "for (int i = std::max(loadedFirst, firstInView(rowPx)); i <= std::min(loadedLast, lastInView(rowPx)); i++) bank[i % 6] = i;"
    checks = {
        "the far end's tiles are read before the row is given its target": read in b and target in b and b.find(read) < b.find(target),
        "what is in view is noted before the row is given its target": banks in b and target in b and b.find(banks) < b.find(target),
        "a jump does not take the step's early target": "if (responsive && jumpTo < 0) {\n\t\t\t\tconst int goal" in b,
        "each frame's tiles in view get their pictures": "const int from = firstInView(rowPx), to = lastInView(rowPx);" in b and "swiWaitForVBlank();\n\t\t\t\taim();" in b
            and "for (int i = from; i <= to; i++) bring(i);" in b,
        "the resting window is loaded whole at the end": "for (int i = restFirst; i < restFirst + restCount; i++) bring(i);" in b,
        "nothing is loaded for the far end while the start is in view": "if (jumpTo < 0 && !rowAhead && !(carryStep && responsive) && pos >= 0 && pos + PAGENUM * 40 < (int)dirContents.size()) {" in b
            and "navEnsureSlot(dirContents, CURPOS, jumpTo < 0);" in b,
        "a tile filled on demand shows its own picture": "if (picture && navSlotInWindow(i)) navIconUpdate(dirContents, i);" in b,
        "the page keys glide only where there is no further page": "moveCursor(false, dirContents[scrn], 0xFFFF, 0, true, 0);" in b
            and "moveCursor(true, dirContents[scrn], 0xFFFF, 0, true, last_used_box);" in b,
    }
    return [name for name, ok in checks.items() if not ok]


bad = errors(SOURCE)
assert not bad, "FAIL: " + ", ".join(bad)
print("PASS page-key glide: pictures follow the row, the far end is read first")
controls = [
    ("\t\t\tfor (int i = first; i < first + count; i++) navEnsureSlot(dirContents, i, false);\n", ""),
    ("if (responsive && jumpTo < 0) {\n\t\t\t\tconst int goal", "if (responsive) {\n\t\t\t\tconst int goal"),
    ("for (int i = from; i <= to; i++) bring(i);", ""),
    ("for (int i = restFirst; i < restFirst + restCount; i++) bring(i);", ""),
    ("if (jumpTo < 0 && !rowAhead && !(carryStep && responsive) && pos >= 0 && pos + PAGENUM", "if (!rowAhead && !(carryStep && responsive) && pos >= 0 && pos + PAGENUM"),
    ("if (jumpTo < 0 && !rowAhead && !(carryStep", "if (jumpTo < 0 && !(carryStep"),
    ("navEnsureSlot(dirContents, CURPOS, jumpTo < 0);", "navEnsureSlot(dirContents, CURPOS);"),
    ("if (picture && navSlotInWindow(i)) navIconUpdate(dirContents, i);", ""),
    ("moveCursor(false, dirContents[scrn], 0xFFFF, 0, true, 0);", "moveCursor(false, dirContents[scrn]);"),
]
for old, new in controls:
    assert old in SOURCE, "control anchor missing: " + old[:50]
    assert errors(SOURCE.replace(old, new)), "FAIL undetected negative control: " + old[:50]
print(f"PASS page-key glide: all {len(controls)} broken-wiring controls detected")
