#!/usr/bin/env python3
"""Where the row lies: the menu's own navPlace.h. The words over the title (no device name such as "sd:" reaches the screen) and what the bar's
first place says of the way out. 3 controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; text = (R / 'romsel_dsimenutheme/arm9/source/navPlace.h').read_text()
TOP, IN, INSIDE = '0', '1', '2'
CASES = {'sd:/': ('SD card', TOP), 'fat:/': ('SD card', TOP), 'sd:': ('SD card', TOP), 'sd:/Games/': ('SD card/Games', INSIDE), 'sd:/Games/Puzzle/': ('SD card/Games/Puzzle', INSIDE),
         'fat:/Games': ('SD card/Games', INSIDE), 'sd:/roms/': ('Game systems', TOP), 'sd:/roms/gba/': ('Game systems/gba', INSIDE), 'sd:/roms/nds/': ('Folders', TOP), 'fat:/roms/nds': ('Folders', TOP),
         'sd:/roms/nds/Mario & Kirby/': ('Folders/Mario & Kirby', IN), 'sd:/roms/nds/Mario & Kirby/Classics': ('Folders/Mario & Kirby/Classics', INSIDE), 'sd:/A: B/': ('SD card/A: B', INSIDE),
         'sd:/roms/ndsware/': ('Game systems/ndsware', INSIDE), 'sd:/romsets/nds/': ('SD card/romsets/nds', INSIDE)}
def said(code):
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'navPlace.h').write_text(code); c = Path(d) / 't.cpp'
        c.write_text('#include <iostream>\n#include "navPlace.h"\nint main(int n, char **a) { for (int i = 1; i < n; ++i) std::cout << NavPlace::name(a[i]) << "\\t" << int(NavPlace::kind(a[i])) << "\\t" << NavPlace::name(a[i], true) << "\\n"; }\n')
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Werror', '-o', d + '/t', str(c)], check=True)
        return dict(zip(CASES, (tuple(l.split('\t')) for l in subprocess.run([d + '/t', *CASES], capture_output=True, text=True, check=True).stdout.splitlines())))
want = {k: (*v, 'Games' if v[0] == 'Folders' else v[0]) for k, v in CASES.items()}
got = said(text); assert got == want, {k: v for k, v in got.items() if v != want[k]}
print('PASS places:', len(CASES))
for name, old, new in (('the last colon counts', "folder.find(':')", "folder.rfind(':')"), ('a name that only begins like the games folder', " && (folder.size() == at + n || folder[at + n] == '/')", ''),
                       ('a folder in a folder says Folders', " && p.rest.find('/', 1) == std::string::npos", '')):
    assert text.count(old) == 1, name; assert said(text.replace(old, new)) != want, 'NOT caught: ' + name
    print('PASS caught:', name)
