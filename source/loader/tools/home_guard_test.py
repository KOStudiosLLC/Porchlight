#!/usr/bin/env python3
"""Home's image checked and mended at the tap (retail/common/include/home_guard.h), on the host: builds and runs
tools/home_guard_test.c, then mutated copies of the header, each of which must fail (negative controls)."""
import subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
H = ROOT / 'retail/common/include/home_guard.h'; T = Path(__file__).resolve().parent / 'home_guard_test.c'
MUTANTS = [
    ('the order of the words does not count', 'return ((s << 1) | (s >> 31)) + w;', 'return s + w;'),
    ('a second block of a row is let through', 'if (rows & (1u << row)) return HSG_DAMAGED;', '(void)rows;'),
    ('the rebuilt block is not summed', 'if (s != g->sum[b]) return HSG_DAMAGED;', ''),
    ('one word too many', 'if (n == HSG_MAX_WORDS) return HSG_DAMAGED;', ''),
    ('a hit sum counts as a hit image', 'if (n == had) continue;', '(void)had;'),
    ('the sum does not go on from the block before', '? g->sum[b - 1u] : 0', '? 0u * g->sum[b - 1u] : 0'),
    ("the game's word is not kept", 'out[n].game = now;', 'out[n].game = 0;'),
    ("the image's own CRC word is counted", 'if (i + k != 4u) c ^= w;', 'c ^= w;'),
    ('the last short block is read too far', 'return left < HSG_BLOCK_WORDS ? left : HSG_BLOCK_WORDS;', '(void)left; return HSG_BLOCK_WORDS;'),
]
def go(d, n):
    r = subprocess.run(['cc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-I', str(d), str(T), '-o', str(d / n)], capture_output=True, text=True)
    if r.returncode: sys.exit('FAIL home_guard_test: %s does not compile: %s' % (n, r.stderr[:600]))
    r = subprocess.run([str(d / n)], capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr).strip().splitlines()
with tempfile.TemporaryDirectory() as t:
    t = Path(t); text = H.read_text()
    (t / 'home_guard.h').write_text(text)
    rc, out = go(t, 'real')
    if rc: sys.exit('\n'.join(out[:20]))
    for k, (name, old, new) in enumerate(MUTANTS):
        if text.count(old) != 1: sys.exit('FAIL home_guard_test: control "%s": its anchor is not in the header exactly once' % name)
        d = t / ('m%d' % k); d.mkdir(); (d / 'home_guard.h').write_text(text.replace(old, new))
        rc, out = go(d, 'm')
        if not rc: sys.exit('FAIL home_guard_test: negative control not caught: ' + name)
        print('negative control caught: %s (%s)' % (name, out[0][:110]))
print('PASS home_guard_test: %d of %d negative controls caught' % (len(MUTANTS), len(MUTANTS)))
