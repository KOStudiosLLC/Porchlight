#!/usr/bin/env python3
"""Guest Home heap (universal/home_guest/runtime/hgHeap.c), on the host.

Compiles the heap core with home_guest_heap_test.c under ASan and UBSan and
runs it: regions lowest first, a jump only with room for dlmalloc's correction,
refusals whole and counted, no block across two regions, trims only inside the
current region, writtenTop (the report's bound on the heap bytes written,
ABI 2.1) covers every served block and a trim never lowers it, overlapping
boot blocks give no heap, 2000 random layouts.

The budget (ABI 2.2): the regions cut to header.heapBudgetBytes, requests past
it refused and counted, nothing past its end.

The plan question (hgHeapPlanFits, stage 1b): its answer is what doing the requests gives.

Negative controls: nine mutated copies of hgHeap.c (no correction slack, no
ascending sort, no overlap check, a partial serve at a region's end, writtenTop
not tracked, a trim that lowers writtenTop, the budget ignored = a heap over
budget) must each fail the same test.
Needs a host C compiler only.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HEAP = ROOT / 'universal' / 'home_guest' / 'runtime' / 'hgHeap.c'
TEST = Path(__file__).resolve().parent / 'home_guest_heap_test.c'
INC = [ROOT / 'universal' / 'home_guest' / 'include', ROOT / 'universal' / 'home_guest' / 'runtime']

MUTANTS = [
    ('no correction slack', 'n->end - n->brk >= need + HG_HEAP_JUMP_SLACK', 'n->end - n->brk >= need'),
    ('no ascending sort', 'while (j > 0 && s_reg[j - 1].base > base)', 'while (0)'),
    ('no overlap check', 'if (s_reg[i].base < s_reg[i - 1].end) {', 'if (0) {'),
    ('partial serve at a region end', 'if (s_curStarted && r->end - r->brk >= need) {',
     'if (s_curStarted && r->end - r->brk >= need / 2) {'),
    ('writtenTop not tracked', 's_top = s_reg[s_cur].brk;', '(void)0;'),
    ('a trim lowers writtenTop', '\t\tr->brk -= dec;\n', '\t\tr->brk -= dec;\n\t\ts_top = r->brk;\n'),
    ('the budget ignored (heap over budget)', '\tif (budget && s_total > budget) {', '\tif (0) {'),
    ('a plan no piece holds is accepted', '\t\tif (i >= s_count)\n\t\t\treturn 0;', '\t\tif (0)\n\t\t\treturn 0;'),
    ('a plan that forgets the jump correction', 's_reg[i].end - at >= need + HG_HEAP_JUMP_SLACK', 's_reg[i].end - at >= need'),
]


def fail(msg):
    print('FAIL home_guest_heap_test: ' + msg)
    sys.exit(1)


def build_and_run(tmp, heap_src, tag):
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang') or shutil.which('gcc')
    if not cc:
        fail('no host C compiler')
    exe = tmp / ('heap_' + tag)
    flags = ['-std=c11', '-O1', '-g', '-Wall', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
             '-DHG_HEAP_HOST_TEST=1', '-DHG_MENU_TWL_HEADER_MBK=0']
    r = subprocess.run([cc] + flags + ['-I%s' % i for i in INC] + [str(heap_src), str(TEST), '-o', str(exe)],
                       capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=300)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    with tempfile.TemporaryDirectory(prefix='hg-heap.') as tmp:
        tmp = Path(tmp)
        rc, out = build_and_run(tmp, HEAP, 'real')
        if rc != 0:
            fail('the real heap core failed:\n' + out)
        print(out.strip())
        src = HEAP.read_text()
        caught = 0
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from hgHeap.c; update the control' % name)
            m = tmp / ('hgHeap_%d.c' % caught)
            m.write_text(src.replace(old, new))
            rc, out = build_and_run(tmp, m, str(caught))
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:120] if out.strip() else 'exit %d' % rc))
            caught += 1
    print('PASS home_guest_heap_test: heap core rules hold under ASan/UBSan; %d of %d negative controls caught'
          % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
