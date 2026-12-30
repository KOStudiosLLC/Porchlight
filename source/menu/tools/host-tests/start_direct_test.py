#!/usr/bin/env python3
"""When boot.nds may open the menu itself: start_direct_test.cpp with the address checker, and the numbers it takes from twlmenusettings.h."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
T = Path(__file__).resolve().parent; R = T.parents[1]; I = R / 'romsel_dsimenutheme/arm9/include'
h = (R / 'universal/include/common/twlmenusettings.h').read_text(); s = (I / 'start_direct.h').read_text()
val = lambda t, n: {'false': 0, 'true': 1}.get(v := re.search(r'\b%s = (-?\w+)' % n, t)[1], v)
for mine, theirs in dict(START_LAUNCH_DSIWARE='EDSiWareLaunch', START_DSIWARE_UNLAUNCH='EDSiWareUnlaunch', START_SAVES_WITH_GAMES='EGamesFolder', START_REGION_UNKNOWN='ERegionDefault').items():
    if int(val(s, mine)) != int(val(h, theirs)): sys.exit('%s is not %s' % (mine, theirs))
# The menu asks boot.nds's question before it hands the first start back (startMark.cpp): of the same files, each for the same answer.
def looks(path, name):
    body = (R / path).read_text().split(name + '(void) {', 1)[1].split('\n}\n', 1)[0].replace('MENU,', '"sd:" HOME_CLOSE_MENU_FILE,')
    return [(m[1], re.findall(r'"sd:[^"]*"(?: HOME_CLOSE_MENU_FILE)?', m[2])) for m in re.finditer(r'(?:\b[fs]\.|const int(?:32_t)? )(settingsBytes|hiya|loaderIni|biosCopies|gameAgain|length) = ([^;]*);', body) if 'sd:' in m[2]]
ours, boots = looks('romsel_dsimenutheme/arm9/source/startMark.cpp', 'startWhyByFiles'), looks('booter/arm9/source/startDirect.cpp', 'byFiles')
if len(ours) != 6 or ours != boots: sys.exit('the menu and boot.nds look at other files:\n%s\n%s' % (ours, boots))
both = [[re.search(r'\b%s = ([^;]*);' % n, (R / p).read_text())[1] for n in ('cardIn', 'lidClosed')] for p in ('romsel_dsimenutheme/arm9/source/startMark.cpp', 'booter/arm9/source/startDirect.cpp')]
if both[0] != both[1]: sys.exit('the menu and boot.nds see the slot or the lid differently: %s' % both)
for p in ('romsel_dsimenutheme/arm9/source/startMark.cpp', 'booter/arm9/source/startDirect.cpp'):
    if 'saveAway = startSaveAway(' not in (R / p).read_text(): sys.exit('%s does not look for a save beside its program' % p)
d = Path(tempfile.mkdtemp()); cxx = 'c++'
subprocess.run([cxx, '-std=c++17', '-g', '-O1', '-Wall', '-Wextra', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', str(I), str(T / 'start_direct_test.cpp'), '-o', str(d / 't')], check=True)
c = d / 'c.c'; c.write_text('#include "start_direct.h"\nint main(void) { return startWhyText(0)[0] != \'d\'; }\n')
subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Wno-unused-function', '-I', str(I), str(c), '-o', str(d / 'c')], check=True); subprocess.run([str(d / 'c')], check=True)
r = subprocess.run([str(d / 't')] + sys.argv[1:]); sys.exit(r.returncode)
