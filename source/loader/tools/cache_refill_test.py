#!/usr/bin/env python3
"""The card cache's refill after a Home session (sv_main.c cacheRefill, sv_cache.h
svCacheRefill), on the host.

At entry the window's hottest card blocks move out and every slot the guest may
write is emptied; after the guest, before the game's first instruction, the
refill puts each slot back to the block it held at entry: moved blocks copied
back, the others read again by ce7, the hottest first, and a read may fail or
stop the refill part way (ce7 refused, stopped answering, the time limit). This
builds tools/cache_refill_test.c against the supervisor's own sv_cache.h: 20,000
random caches (16-615 slots, a quarter empty, random counters, many ties, random
windows, 0-39 moves, the supervisor's own slots kept empty in half), the real
move and empty, a guest that writes its whole window, then the refill with no
failures, with failures, and with a stop: no descriptor ever names data its slot
does not hold, counters as specified, reads hottest first and none after a stop,
every slot that needed its block accounted for once, and a complete refill gives
the tables exactly as at entry with no more reads than the blocks no slot kept.
Negative controls: five mutants of svCacheRefill must fail.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'retail' / 'homesupervisor' / 'source'
TEST = Path(__file__).resolve().parent / 'cache_refill_test.c'
FN = 'svCacheRefill'
MUTANTS = [
    ('the copies dropped (every moved block read again instead)',
     '            copy(addr[i], addr[j], block);\n            desc[i] = desc0[i];\n            c++;\n            break;',
     '            break;'),
    ('reads in slot order, not the hottest first',
     '            if (hot < 0 || cnt0[i] > cnt0[hot]) hot = (int)i;',
     '            if (hot < 0) hot = (int)i;'),
    ('a failed read keeps its descriptor',
     '        } else {\n            desc[i] = SV_SLOT_EMPTY;\n            cnt[i] = 0;\n        }',
     '        } else if (desc[i] != SV_SLOT_TRIED) {\n            desc[i] = SV_SLOT_EMPTY;\n            cnt[i] = 0;\n        } else {\n            desc[i] = desc0[i];\n            cnt[i] = cnt0[i];\n        }'),
    ('reads go on after a stop',
     '                desc[i] = SV_SLOT_TRIED;\n                s++;\n            }\n            break;',
     '                desc[i] = SV_SLOT_TRIED;\n                s++;\n                break;\n            }\n            continue;'),
    ('a slot empty at entry loses its counter',
     '            desc[i] = SV_SLOT_EMPTY;\n            cnt[i] = cnt0[i];',
     '            desc[i] = SV_SLOT_EMPTY;\n            cnt[i] = 0;'),
]
# svCacheUnfilledOut / svCacheUnfilledBack (ce9's never-filled slots)
MUTANTS_UNFILLED = [
    ('svCacheUnfilledOut', 'the lowest descriptor-0 slot taken out too (offset 0 never refilled)',
     '        if (i == lowest) continue;\n        if (desc[i] == 0u)',
     '        if (desc[i] == 0u)'),
    ('svCacheUnfilledOut', 'a slot holding descriptor 0 now used as a copy source for the lowest',
     '        if (desc[i] == 0u) desc[i] = SV_SLOT_EMPTY;      /* not the lowest\'s own bytes: never a copy source */',
     '        if (desc[i] == 0u && desc0[i] == 0u) desc[i] = SV_SLOT_EMPTY;'),
]


def scoped(src, fn, old, new):
    m = re.search(r'static inline \w+ %s\(' % fn, src)
    a = m.start() if m else -1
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
    with tempfile.TemporaryDirectory(prefix='cacherefill.') as tmp:
        tmp = Path(tmp)
        rc, out = run(tmp, src, 'real')
        if rc != 0:
            print('FAIL cache_refill_test: the refill breaks its rules:\n' + out)
            sys.exit(1)
        print(out.strip().splitlines()[-1])
        for k, (fn, name, old, new) in enumerate([(FN,) + m for m in MUTANTS] + MUTANTS_UNFILLED
                                                  + [('svCacheUnfilledBack', 'descriptor 0 not given back',
                                                      '        desc[i] = 0u;\n        desc0[i] = 0u;',
                                                      '        desc0[i] = 0u;')]):
            mutant = scoped(src, fn, old, new)
            if mutant is None:
                print('FAIL cache_refill_test: mutant "%s": anchor gone from %s' % (name, fn))
                sys.exit(1)
            rc, out = run(tmp, mutant, 'm%d' % k)
            if rc is None or rc == 0:
                print('FAIL cache_refill_test: negative control not caught: %s (%s)' % (name, out[-300:]))
                sys.exit(1)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:110]))
    n = len(MUTANTS) + len(MUTANTS_UNFILLED) + 1
    print('PASS cache_refill_test: no descriptor names data its slot lacks, hottest first, nothing after a stop, '
          'a complete refill exactly as at entry, never-filled slots entries only; %d of %d negative controls caught'
          % (n, n))


if __name__ == '__main__':
    main()
