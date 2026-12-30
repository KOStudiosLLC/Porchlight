#!/usr/bin/env python3
"""A folder's page (pages/pageFolder.cpp): which lines are there, what they say and what each one answers; the folder never goes without a question. ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
row = (HERE.parents[1] / 'romsel_dsimenutheme/arm9/source/fileBrowse.cpp').read_text(encoding='utf-8')
hand, sheet = row.index('if (carryHidePrompt && folderTilesFor(CURPOS)) { folderPageDue = true; continue; }'), row.index('navRenameFolderMenu(name, true)')
assert hand < sheet and row.index('folderPageDue = false; showSTARTborder = true;') < row.index('pressed = held = KEY_Y; break;') < row.index('folderWants = folderTiles('), 'X and then Y on a folder: the same page as Y on it, not the old sheet'
went = row[row.index('if (navLibraryRemoveRecent(entry.fullPath)) {'):][:1500]
assert 0 < went.index('navRowInPlace(scrn, dirContents, left, ') < went.index('apChecked = ') < went.index('continue;') and 'navFxQueuePublished' not in went[:went.index('continue;')], 'Recent: the row closes the gap where it stands, and nothing known of the game that went is said of the next one'
with tempfile.TemporaryDirectory() as d:
    exe = Path(d) / 'page_folder'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-variable', '-fno-exceptions', '-fno-rtti', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', HERE / 'page_folder/test.cpp', '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=60)
