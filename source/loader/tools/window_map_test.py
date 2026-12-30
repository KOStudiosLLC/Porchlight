#!/usr/bin/env python3
"""The guest's write window, its MPU map and the card cache at a Home entry
(ABI 2.2), on the host: builds tools/window_map_test.c against the supervisor's
own sv_window.h and sv_cache.h and runs it; then ten mutated copies of those
headers, each of which must fail (negative controls):

  window/map: no read-only carve-out over the top 16 KiB; the carve-out below
  the 4 MiB block it cuts (lower priority); a 4 MiB lent_lo block (it would open
  nds-bootstrap's block); the DTCM check gone; no region for the BIOS
  exception page (the fault catcher would recurse); main RAM read-write;
  cache: a move that copies no bytes; a move into a slot the session writes; a
  move over a hotter sector; the window not emptied.

Needs a host C compiler only. Exit 0 = the real code held and every mutant failed.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'retail' / 'homesupervisor' / 'source'
INC = ROOT / 'retail' / 'common' / 'include'
TEST = Path(__file__).resolve().parent / 'window_map_test.c'

MUTANTS = [
    ('sv_window.h', 'no carve-out over the top 16 KiB',
     "        t[7] = SV_RGN(0x03000000u - (1u << w->topLog2), w->topLog2);   /* the top block (16 KiB or more): read-only, above hi2 */",
     "        t[7] = 0u;"),
    ('sv_window.h', 'the carve-out below the 4 MiB block (lower priority)',
     "        t[6] = w->hi2Log2 ? SV_RGN(SV_WIN_HI2_BASE, w->hi2Log2) : 0u;   /* more of them, 1, 2 or 4 MiB */\n"
     "        t[7] = SV_RGN(0x03000000u - (1u << w->topLog2), w->topLog2);   /* the top block (16 KiB or more): read-only, above hi2 */",
     "        t[7] = w->hi2Log2 ? SV_RGN(SV_WIN_HI2_BASE, w->hi2Log2) : 0u;\n"
     "        t[6] = SV_RGN(0x03000000u - (1u << w->topLog2), w->topLog2);"),
    ('sv_window.h', 'a 4 MiB lent_lo block (opens nds-bootstrap\'s block)',
     "static const uint32_t loLog2s[3] = { 16u, 20u, 21u };", "static const uint32_t loLog2s[3] = { 16u, 20u, 22u };"),
    ('sv_window.h', 'the DTCM check gone',
     "svOverlaps(dtcm, dtcm + 0x4000u, HGA_LENT_HI_BASE, hiEnd)) { why = SV_WHY_DTCM; continue; }",
     "false) { why = SV_WHY_DTCM; continue; }"),
    ('sv_window.h', 'no region for the BIOS exception page',
     "        t[3] = SV_RGN(SV_BIOS_PAGE, 12);                       /* the BIOS exception page: read-write, uncached */",
     "        t[3] = 0u;"),
    ('sv_window.h', 'main RAM read-write',
     "const uint32_t main = (g->flags & HGA_GUEST_F_ARENA_RW) ? 1u : 5u;", "const uint32_t main = 1u;"),
    ('sv_window.h', 'a hole of any length bridged',
     "            if (r.start > a && r.start - a <= SV_HOLE_MAX_BYTES && n < SV_MAX_HOLES && !(m && slots[m - 1].end > a)) {",
     "            if (r.start > a && r.start - a <= 0x10000u && n < SV_MAX_HOLES && !(m && slots[m - 1].end > a)) {"),
    ('sv_window.h', 'the bridged hole not reported',
     "                holes[n].start = a;                     /* where a needed span begins */\n                holes[n++].end = r.start;\n",
     "                (void)holes;\n"),
    ('sv_cache.h', 'a move that copies no bytes', "        copy(addr[cold], addr[hot], block);\n", "        (void)copy;\n"),
    ('sv_cache.h', 'a move into a slot the session writes',
     "            if (writable(ctx, SV_ALIAS_02(addr[i]), block)) continue;\n", "            (void)writable;\n"),
    ('sv_cache.h', 'a move over a hotter sector',
     "if (cold < 0 || (desc[cold] != SV_SLOT_EMPTY && cnt[cold] >= cnt[hot]))", "if (cold < 0)"),
    ('sv_cache.h', 'the window not emptied', "        desc[i] = SV_SLOT_EMPTY;\n        cnt[i] = 0;\n    }\n    return emptied;",
     "        (void)cnt;\n    }\n    return emptied;"),
]


def fail(msg):
    print('FAIL window_map_test: ' + msg)
    sys.exit(1)


def build_and_run(tmp, srcdir, tag):
    cc = os.environ.get('CC') or shutil.which('cc') or shutil.which('clang') or shutil.which('gcc')
    if not cc:
        fail('no host C compiler')
    exe = tmp / ('wm_' + tag)
    flags = ['-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
             '-fsanitize=address,undefined', '-fno-sanitize-recover=all']
    r = subprocess.run([cc] + flags + ['-I%s' % srcdir, '-I%s' % INC, str(TEST), '-o', str(exe)],
                       capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=600)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    with tempfile.TemporaryDirectory(prefix='wm.') as tmp:
        tmp = Path(tmp)
        rc, out = build_and_run(tmp, SRC, 'real')
        if rc != 0:
            fail('the supervisor code failed:\n' + out)
        print(out.strip())
        caught = 0
        for k, (fname, name, old, new) in enumerate(MUTANTS):
            text = (SRC / fname).read_text()
            if text.count(old) != 1:
                fail('mutant "%s": its anchor is not in %s exactly once; update the control' % (name, fname))
            d = tmp / ('m%d' % k)
            d.mkdir()
            for f in ('sv_window.h', 'sv_cache.h'):
                (d / f).write_text((SRC / f).read_text())
            (d / fname).write_text(text.replace(old, new))
            rc, out = build_and_run(tmp, d, str(k))
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            first = next((l for l in out.splitlines() if l.startswith('FAIL')), out.strip().splitlines()[0] if out.strip() else '')
            print('negative control caught: %s (%s)' % (name, first[:140]))
            caught += 1
    print('PASS window_map_test: the window, the map and the entry pass hold; %d of %d negative controls caught'
          % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
