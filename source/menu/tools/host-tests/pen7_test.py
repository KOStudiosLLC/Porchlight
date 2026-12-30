#!/usr/bin/env python3
"""The pen's reader for the second processor (universal/home_guest/runtime/hgPen7.c as shipped) before a chip with both faces (pen7_test.cpp): what comes back with the register's number means nothing. Three controls."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; H = R / 'universal/home_guest'; body = (H / 'runtime/hgPen7.c').read_text(); test = (Path(__file__).parent / 'pen7_test.cpp').read_text()
abi = next(p for p in H.rglob('homeGuestAbi.h')).read_text()
def once(t, a, b): assert t.count(a) == 1, (t.count(a), a); return t.replace(a, b)
def run(t):
    t = once(once(t, '#include "hgVoice7.h"\n', ''), 'hgVoice7(); ', '');        # the launch voice's: voice7_test.py
    t = once(t, '(*(volatile uint16_t *)(a))', 'Reg{a}'); t = once(t, '(*(volatile uint32_t *)HGA_PEN7)', 'word'); t = once(t, '#include "homeGuestAbi.h"\n', ''.join(l + '\n' for l in abi.splitlines() if re.match(r'#define\s+HGA_PEN_', l)))
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 't.cpp').write_text(once(test, '@ROUTINE@', t)); subprocess.run(['c++', '-std=c++17', '-O1', '-w', '-fsanitize=undefined', str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
q = run(body); print(q.stdout.strip()[-1500:])
if q.returncode: sys.exit('pen7_test: FAIL')
for a, b, what in (('const uint32_t dead = one(CHIP | HOLD, r) & DEAD;', 'const uint32_t dead = one(CHIP | HOLD, r);', "the number's own byte counts"),
                   ('three != first && (three == 3 || first == 1) ? 2 : 0', '(three == 3 || first == 1) ? 2 : 0', 'the older face with 3 or 1 left'),
                   ('if (faces) reg(PAGE_WRITE, page & 0xFFu);', '', 'the page is not put back')):
    if not run(once(body, a, b)).returncode: sys.exit('the control passed: ' + what)
    print('control (%s) fails, as it must' % what)
print('pen7_test: all right')
