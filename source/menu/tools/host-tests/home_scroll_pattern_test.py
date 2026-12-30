#!/usr/bin/env python3
"""The scroll pattern of a hardware Home visit (universal/home_guest/include/hgScrollPattern.h), on the host.

Compiles home_scroll_pattern_test.c against the header and runs it: a model of the screen hardware's two
tiled layers, the front one added onto the other, one capture; every place of a layer must be read back
exactly and a capture that is not the pattern must be refused (see the .c file for the cases).

Negative controls: five mutated copies of the header (the grid check gone, a ring that repeats a pair, the
two layers' colour bits overlapping, the low three bits with the wrong sign, the row read from the wrong
neighbour) must each fail the same test.
Needs a host C compiler only. About a minute and a half.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / 'universal' / 'home_guest' / 'include' / 'hgScrollPattern.h'
TEST = Path(__file__).resolve().parent / 'home_scroll_pattern_test.c'

MUTANTS = [
    ('the grid check gone',
     '\t\t\tif (hgSpRead(cap[sy * 256 + sx], layer) != hgSpValue(ring, (x + sx) & 511u, (y + sy) & 511u))\n\t\t\t\treturn 0;',
     '\t\t\tif (0)\n\t\t\t\treturn 0;'),
    ('a ring that repeats a pair', '\t\t\tring[n++] = (uint8_t)j;', '\t\t\tring[n++] = (uint8_t)(j & 3u);'),
    ('the layers\' colour bits overlap', '(((v >> 5) & 3u) << 7))', '(((v >> 5) & 3u) << 5))'),
    ('the low three bits with the wrong sign', 'const unsigned x = (tx * 8u - cx) & 511u,', 'const unsigned x = (tx * 8u + cx) & 511u,'),
    ('the row read from the wrong neighbour', 'ring[(i + 1) & 63u] == (below & 7u)', 'ring[(i + 1) & 63u] == (right & 7u)'),
]


def fail(msg):
    print('FAIL home_scroll_pattern_test: ' + msg)
    sys.exit(1)


def build_and_run(tmp, include, tag):
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang') or shutil.which('gcc')
    if not cc:
        fail('no host C compiler')
    exe = tmp / ('pattern_' + tag)
    flags = ['-std=c11', '-O2', '-Wall', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    r = subprocess.run([cc] + flags + ['-I%s' % include, str(TEST), '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=600)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    with tempfile.TemporaryDirectory(prefix='hg-scroll.') as tmp:
        tmp = Path(tmp)
        rc, out = build_and_run(tmp, HEADER.parent, 'real')
        if rc != 0:
            fail('the real pattern failed:\n' + out)
        print(out.strip())
        src = HEADER.read_text()
        caught = 0
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from hgScrollPattern.h; update the control' % name)
            d = tmp / ('m%d' % caught)
            d.mkdir()
            (d / 'hgScrollPattern.h').write_text(src.replace(old, new))
            rc, out = build_and_run(tmp, d, str(caught))
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:120] if out.strip() else 'exit %d' % rc))
            caught += 1
    print('PASS home_scroll_pattern_test: every place read back exactly; %d of %d negative controls caught' % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
