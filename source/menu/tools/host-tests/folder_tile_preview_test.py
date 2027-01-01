#!/usr/bin/env python3
"""The folder tile's own host proof, needing nothing outside this tree.

    python3 tools/host-tests/folder_tile_preview_test.py [<directory of generated .idx files>]

Steps 1 and 2 of run-folder-tile-b.sh, built and checked the same way:

1. The product's CIniFile, navFolderPreview.cpp and navFolderContents.cpp, built
   for the host under ASan/UBSan with folder_tile_preview_test.cpp and run: the
   tile's count and first game against a verbatim copy of the row's listing
   code (hidden games, dot-files, all five orders, dirInfo.twlm.ini, the entry
   cap), the session cache kept true by the relist, not one card access at page
   fill, the time budget, and the 3D folder's papers.
2. No product source reads the catalogue's baked folder preview.
3. The tile's card reads run only when the top-screen object is quiet: the one
   call of navFolderTilePreviewService() in fileBrowse.cpp is behind the same
   gate as the history, settings and log writers - navIdle, no transition, and
   navObjectQuietFor() - never during Back's crouch, charge or hop, an Enter,
   an arrival or a row slide (owner's bar: no stutter from a press to the end
   of any animation). With a negative control.

run-folder-tile-b.sh runs this first and stays the full proof: its later steps
need the catalogue generator in ../ds/tools and the tests/ directory, neither of
which is in an exported candidate tree. This is the part the cut's repo guards
(run-repo-guards.sh) can run against one. Output goes to folder-tile-preview/ under
$BUILDER2_FIXTURE_ROOT, or under a fresh temporary directory.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
src = root / 'romsel_dsimenutheme/arm9/source'
out = Path(os.environ.get('BUILDER2_FIXTURE_ROOT') or tempfile.mkdtemp(prefix='folder-tile-preview-')) / 'folder-tile-preview'
out.mkdir(parents=True, exist_ok=True)

inc = ['-I', str(root / 'tools/host-tests/shim'), '-I', str(src), '-I', str(root / 'romsel_dsimenutheme/arm9/include'),
       '-I', str(root / 'universal/include')]
flags = ['-std=gnu++17', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-Wall', '-Wextra',
         '-Wno-unused-parameter']

print("== 1. the tile against the row's own code ==", flush=True)
# -w on the product's CIniFile only: its BOM check compares a plain char with
# 0xEF, which clang warns about on the host alone.
subprocess.run(['c++', *flags, *inc, '-w', '-c', str(root / 'universal/source/common/inifile.cpp'), '-o',
                str(out / 'inifile.o')], check=True)
binary = out / 'folder_tile_preview_test'
subprocess.run(['c++', *flags, *inc, str(root / 'tools/host-tests/folder_tile_preview_test.cpp'),
                str(src / 'navFolderPreview.cpp'), str(src / 'navFolderContents.cpp'), str(out / 'inifile.o'),
                '-o', str(binary)], check=True)
# With a directory of real generated .idx files, each is also held to the
# console's own v1 validation (run-folder-tile-b.sh passes it through).
run = subprocess.run([str(binary), *sys.argv[1:]], capture_output=True, text=True)
sys.stdout.write(run.stdout)
sys.stdout.write(run.stderr)
if run.returncode != 0 or not re.search(r'^PASS: 0 checks failed$', run.stdout, re.M):
    print('folder_tile_preview_test: FAIL (exit %d)' % run.returncode)
    sys.exit(1)

print("\n== 2. the console never reads the catalogue's baked folder field ==")
readers = []
for f in sorted(list(src.glob('*.cpp')) + list((src / 'graphics').glob('*.cpp'))):
    for n, line in enumerate(f.read_text(errors='replace').splitlines(), 1):
        if 'NAVCAT_E_FOLDERPREVIEW' in line or 'navFolderPreviewRecord' in line:
            readers.append('%s:%d: %s' % (f.relative_to(root), n, line.strip()))
if readers:
    print('\n'.join(readers))
    print('folder_tile_preview_test: FAIL (product code reads the catalogue\'s folder preview)')
    sys.exit(1)
print('PASS: no product source reads it')

print("\n== 3. the tile reads the card only when the object is quiet ==")


def code_only(text):
    """The source with comments blanked out, line breaks kept."""
    text = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def call_args(text, at):
    """The argument text of the call whose '(' is at or after `at`."""
    start = text.index('(', at) + 1
    depth, end = 1, start
    while depth:
        depth += (text[end] == '(') - (text[end] == ')')
        end += 1
    return text[start:end - 1]


def quiet_gate_problems(browse):
    code = code_only(browse)
    problems = []
    gate = re.search(r'const bool (\w+)\s*=\s*navIdle\s*&&\s*!navTransitionActive\(\)\s*&&\s*navObjectQuietFor\((\d+)\)\s*;', code)
    if not gate:
        return ['no quiet gate (navIdle && !navTransitionActive() && navObjectQuietFor(n)) in fileBrowse.cpp']
    name = gate.group(1)
    sites = [m for m in re.finditer(r'\bnavFolderTilePreviewService\s*\(', code)
             if not re.search(r'\bvoid\s+$', code[max(0, m.start() - 16):m.start()])]
    if len(sites) != 1:
        return ['navFolderTilePreviewService() is called from %d places, not one' % len(sites)]
    budget = call_args(code, sites[0].start()).split(',', 1)[-1].strip()
    # The tile may also start once the row itself has rested half a second: its face is what the player looks at,
    # and the object above it (which the gate waits for) can turn for seconds.
    # Or beside the folder that comes back out of B by itself: no card read holds that one up. Or as soon as one stands up there.
    own = re.search(r'const bool (\w+)\s*=\s*' + re.escape(name) + r'\s*\|\|\s*\(\s*navIdle\s*&&\s*!navTransitionActive\(\)\s*&&\s*'
                    r'\(vblankCount - sfxRestVb >= (\d+)\s*\|\|\s*navObjectFolderReturns\(\)(?:\s*\|\|\s*navObjectFolderStands\(\))?\)\s*\)\s*;', code)
    held = own.group(1) if own and int(own.group(2)) >= 30 else name
    if not re.match(re.escape(held) + r'\s*&&', budget):
        problems.append('the tile reads are gated by "%s", not the quiet gate "%s"' % (budget, name))
    for needed in ('!navInputPending()', '!navCardBudgetTaken()'):
        if needed not in budget:
            problems.append('the tile reads lost %s' % needed)
    if not (gate.start() < sites[0].start() and code.count('\n', gate.start(), sites[0].start()) < 100):
        problems.append('the tile reads are not in the idle tail that computes the quiet gate')
    # The writers are held to the same gate, so the tile's window is theirs.
    for writer in (r'\bnavHistorySave\(\)', r'\bnavLogService\('):
        line = re.search(r'^.*' + writer + r'.*$', code, re.M)
        if not line or name not in line.group(0):
            problems.append('%s is not behind the quiet gate: the tile would not share the writers\' window' % writer)
    return problems


browse = (src / 'fileBrowse.cpp').read_text()
problems = quiet_gate_problems(browse)
if problems:
    print('\n'.join(problems))
    print('folder_tile_preview_test: FAIL (the tile\'s card reads are not held to the quiet gate)')
    sys.exit(1)
# Negative control: the same call gated as the other reads are (navIdle) fails.
mutant = re.sub(r'(navFolderTilePreviewService\(dirContents\[scrn\],\s*)\w+', r'\1navIdle', browse, count=1)
if mutant == browse or not quiet_gate_problems(mutant):
    print('folder_tile_preview_test: FAIL (the quiet-gate check cannot tell navIdle from the quiet gate)')
    sys.exit(1)
print('PASS: the tile\'s card reads wait for navIdle, no transition and navObjectQuietFor(), like the writers '
      '(the same call gated by navIdle alone is caught)')
print('folder_tile_preview_test: PASS')
