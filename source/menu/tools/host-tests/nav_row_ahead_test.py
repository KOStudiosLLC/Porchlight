#!/usr/bin/env python3
"""A press during the glide of L or R turns the row at once: the tile it goes to is the one the waiting presses reach one by one (nav_row_ahead_test.cpp on navInput.cpp's own navInputRowAhead). Two controls have to fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; S = R / 'romsel_dsimenutheme/arm9/source'; T = (Path(__file__).parent / 'nav_row_ahead_test.cpp').read_text().replace('../../romsel_dsimenutheme/arm9/source/', str(S) + '/')
f = re.search(r'^int navInputRowAhead\(.*?^}\n', (S / 'navInput.cpp').read_text(), re.S | re.M).group(0)
h = (S / 'navInput.h').read_text(); h = h[h.index('class NavDpad {'):]; h = h[:h.index('\n};') + 4]   # the queue itself, without libnds
def run(code):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'row_ahead.inc').write_text(code); (d / 'q.h').write_text('#include <stdint.h>\n#include <initializer_list>\n' + h); (d / 't.cpp').write_text(T.replace(str(S) + '/navInput.h', 'q.h'))
        subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Wno-unused', '-Werror', '-fsanitize=undefined', str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
q = run(f); print(q.stdout.strip()[-400:])
if q.returncode: sys.exit(1)
for a, b, what in (('if (!may(next)) break;', 'may(next);', 'goes to a tile that has not been read'), ('right ? tile >= last : tile <= 0', 'false', 'past the end of the row')):
    assert f.count(a) == 1
    if not run(f.replace(a, b)).returncode: sys.exit('the control passed: ' + what)
    print('control (%s) fails, as it must' % what)
