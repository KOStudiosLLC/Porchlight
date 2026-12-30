#!/usr/bin/env python3
"""Recent after going from game to game: what was played last stands first (homePlaces.h homePlacesSince, startedByHome.h withVisits), and both ends that carry it:
the menu takes it at its start, a start writes from where it counts. Copies with one rule broken must fail. No ARM compiler or emulator."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, pathlib, shutil, subprocess, sys, tempfile
root = pathlib.Path(__file__).resolve().parents[2]; C = 'universal/include/common/'
broken = {
    'nothing older is taken again': (C + 'homePlaces.h', 'h.turn > before && ', ''),
    'the count begins at what is left': (C + 'homePlaces.h', '(its || h.state == HOP_WAITS) && h.turn > top) top = h.turn;', 'h.turn > top) top = h.turn + 9;'),
    'one that could not come was not played': (C + 'homePlaces.h', ' && !h.refused && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0 && fread', ' && fseek(f, HOP_AT_PATHS * 512, SEEK_SET) == 0 && fread'),
    'the last one first': (C + 'startedByHome.h', 'return a.at > b.at;', 'return a.at < b.at;'),
    'one without a place lies before the next start': (C + 'startedByHome.h', 'later = std::min(later, its->at);', ''),
    'the same game in other letters': (C + 'startedByHome.h', 'return !strcasecmp(o.game.path.c_str(), s.path.c_str());', 'return o.game.path == s.path;'),
}
def run(change=None):
    with tempfile.TemporaryDirectory(prefix='played-order-') as t:
        t = pathlib.Path(t); shutil.copytree(root / C, t / C)
        if change:
            f = t / change[0]; text = f.read_text()
            if text.count(change[1]) != 1: sys.exit('FAIL: this rule is no longer found: ' + change[1])
            f.write_text(text.replace(change[1], change[2]))
        subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++17', '-Wall', '-Wextra', '-Wno-unused-function', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
            '-I', t / 'universal/include', '-I', root / 'universal/include', pathlib.Path(__file__).with_suffix('.cpp'), '-o', t / 'test'], check=True)
        return subprocess.run([t / 'test'], cwd=t, capture_output=True, text=True, timeout=60)
r = run()
if r.returncode: sys.exit('FAIL: ' + (r.stderr or r.stdout))
print(r.stdout.strip())
for name, change in broken.items():
    r = run(change)
    if r.returncode == 0 or 'ssertion' not in r.stderr: sys.exit('FAIL: not caught: ' + name)
    print('caught:', name)
A = root / 'romsel_dsimenutheme/arm9/source'
switch, main, card = ((A / n).read_text() for n in ('homeSwitch.cpp', 'main.cpp', 'quickSwapCard.h'))
for what, there in {
    'the menu takes it before anything else': 'static void catchUp() {\n\tplayedByHops();\n' in switch and '\tcatchUp();\n\tplaceThatRuns();\n' in switch,
    'and says up to where, in the same write': 0 < switch.find('"PLAYED_BEFORE", bs().playedBefore = playedTo') < switch.find('ini.SaveIniFile(BOOTSTRAP_INI);', switch.find('static void catchUp')),
    'every start of the menu says from where': 'bs().playedBefore = homePlaceStarts(' in main and '"PLAYED_BEFORE", bs().playedBefore)' in main,
    'a closed game leaves its note': 'playedNote(id);\n    g.place = 0; return true;' in card,
}.items():
    if not there: sys.exit('FAIL: ' + what)
print('PASS: %d broken rules caught' % len(broken))
