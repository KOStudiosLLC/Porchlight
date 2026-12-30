#!/usr/bin/env python3
"""The card cache given back exactly (sv_cache.h svCacheRestore), on the host.

A Home session moves the window's hottest card blocks out and empties every slot
the guest may write (svCacheMove, svCacheEmpty); the game then finds 38 of
Peach's cached blocks gone and the moved ones in other slots, its card reads
take other times and its sound thread drifts (home-timer-phase lane, lockstep).
svCacheRestore puts every slot back: moved blocks copied back from where they
went, lost ones read again, ce9's tables exactly as at entry. This builds
tools/cache_restore_test.c against the supervisor's own sv_cache.h: 20,000
random caches (16-615 slots, a quarter empty, random counters and windows, 0-39
moves), the real move and empty, a guest that writes its whole window, then the
restore: every table entry and every slot's bytes as at entry. Negative
controls: three mutants of sv_cache.h must fail.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'retail' / 'homesupervisor' / 'source'
TEST = Path(__file__).resolve().parent / 'cache_restore_test.c'
MUTANTS = [
    ('a moved block not copied back (read instead: the copy step dropped)',
     '            copy(addr[i], addr[j], block);\n            desc[i] = desc0[i];\n            c++;\n            break;',
     '            break;'),
    ('the counters not restored', '        cnt[i] = cnt0[i];', '        (void)cnt0;'),
    ('reads before copies (a moved-to slot overwritten before its data is copied out)',
     '    for (uint32_t i = 0; i < n; ++i) {\n        if (desc0[i] == SV_SLOT_EMPTY || desc[i] == desc0[i]) continue;\n        for (uint32_t j = 0; j < n; ++j) {',
     '    for (uint32_t k = 0; k < n; ++k) { if (desc0[k] != SV_SLOT_EMPTY && desc[k] != desc0[k] && k > 0) { bool elsewhere = false; for (uint32_t m = 0; m < n; ++m) if (m != k && desc[m] == desc0[k]) elsewhere = true; if (!elsewhere) { read(k, desc0[k]); desc[k] = desc0[k]; r++; } } }\n    for (uint32_t i = 0; i < n; ++i) {\n        if (desc0[i] == SV_SLOT_EMPTY || desc[i] == desc0[i]) continue;\n        for (uint32_t j = 0; j < n; ++j) {'),
]


def scoped(src, fn, old, new):
    """src with OLD replaced by NEW inside function FN only (sv_cache.h has several with similar
    lines); None when OLD is not there exactly once."""
    a = src.find('static inline uint32_t %s(' % fn)
    b = src.find('\n}\n', a)
    if a < 0 or b < 0 or src[a:b].count(old) != 1:
        return None
    return src[:a] + src[a:b].replace(old, new) + src[b:]


def run(tmp, header, tag):
    d = tmp / tag
    d.mkdir()
    (d / 'sv_cache.h').write_text(header)
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang')
    exe = d / 't'
    r = subprocess.run([cc, '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-I%s' % d, str(TEST), '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=900)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    src = (SRC / 'sv_cache.h').read_text()
    with tempfile.TemporaryDirectory(prefix='cacherestore.') as tmp:
        tmp = Path(tmp)
        rc, out = run(tmp, src, 'real')
        if rc != 0:
            print('FAIL cache_restore_test: the restore does not give the cache back:\n' + out)
            sys.exit(1)
        print(out.strip().splitlines()[-1])
        for k, (name, old, new) in enumerate(MUTANTS):
            mutant = scoped(src, 'svCacheRestore', old, new)
            if mutant is None:
                print('FAIL cache_restore_test: mutant "%s": anchor gone from svCacheRestore' % name)
                sys.exit(1)
            rc, out = run(tmp, mutant, 'm%d' % k)
            if rc is None or rc == 0:
                print('FAIL cache_restore_test: negative control not caught: %s (%s)' % (name, out[-300:]))
                sys.exit(1)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:110]))
    print('PASS cache_restore_test: every slot and table entry back as at entry; %d of %d negative controls caught'
          % (len(MUTANTS), len(MUTANTS)))


if __name__ == '__main__':
    main()
