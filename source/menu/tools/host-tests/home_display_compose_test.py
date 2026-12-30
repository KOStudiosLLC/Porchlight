#!/usr/bin/env python3
"""The Home top screen through the new compositor, pixel for pixel as before.

The Home display backend (universal/home_guest/runtime/hgVideo.c) now composes
both of the menu's engines with hgCompose.c (layers by priority, colour
effects, the software gl2d's 3D layer). The top screen - the menu's sub engine:
a 16-bit BG3 bitmap and 4/8-bit 1D sprites, all at priority 0, no colour effect
- must look exactly as the backend drew it before. This test renders the same
virtual display state with both:

  old  hgVideo.c's renderer before the compositor (before/hgVideo.c and
       before/homeGuestVideo.h: the files of commit 9600a575a, whole; or any
       other commit with --base)
  new  hgCompose.c with the current hgVideo.c's view() (how the backend now
       describes the engine to it)

on (1) 200 random menu-like top-screen states (hidden, affine, bitmap and
semi-transparent sprites among them; zero and identity BG3 matrices), and
(2) optionally a real Home session: the guest's virtual display read out of a
rig savestate (--state DIR/state.mst --elf GUEST.elf: the ELF of the guest that
made it, for the symbols).

Negative control: a copy of hgCompose.c with sprites of equal priority drawn
the other way round (the higher OAM index on top) must differ on the synthetic
states.

    home_display_compose_test.py [--base REV] [--state STATE --elf ELF]

Needs a host C compiler; --base needs git; --state needs the rig's lib (ds/emurig/lib).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import argparse
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
INC = ROOT / 'universal/home_guest/include'
RUNTIME = ROOT / 'universal/home_guest/runtime'
BEFORE = HERE / 'before'
RIG_LIB = ROOT.parent / 'ds/emurig/lib'


def git_show(rev, path):
    if not rev:
        return (BEFORE / Path(path).name).read_text()
    return subprocess.run(['git', '-C', str(ROOT), 'show', '%s:%s' % (rev, path)], check=True,
                          capture_output=True, text=True).stdout


def between(text, start, end, what):
    i = text.find(start)
    j = text.find(end, i + 1)
    if i < 0 or j < 0:
        sys.exit('home_display_compose_test: %s: markers not found (%r .. %r)' % (what, start, end))
    return text[i:j]


def build(tmp, base, compose_src, out):
    header = git_show(base, 'universal/include/common/homeGuestVideo.h')
    vv = between(header, 'typedef struct HgVirtualVideo {', '} HgVirtualVideo;', 'HgVirtualVideo') + '} HgVirtualVideo;\n'
    sizes = ''.join(m.group(0) + '\n' for m in re.finditer(r'#define HG_(BG_MAIN|BG_SUB|OBJ)_BYTES\s+\S+', header))
    (tmp / 'virtual_video.inc').write_text(vv + sizes)
    old = git_show(base, 'universal/home_guest/runtime/hgVideo.c')
    (tmp / 'old_render.inc').write_text(between(old, 'typedef struct Engine {', '// ------------------------------------'
                                                '---------------------------------------\n// The frame for the present() screen',
                                                'old renderer'))
    new = (RUNTIME / 'hgVideo.c').read_text()
    (tmp / 'new_view.inc').write_text(between(new, '// A rotation/bitmap layer whose matrix was never programmed',
                                              '// Whether the virtual engine shows its graphics', 'new view()'))
    cc = shutil.which('cc') or shutil.which('clang') or shutil.which('gcc')
    cmd = [cc, '-std=gnu11', '-O1', '-w', '-DHG_HOST_TEST', '-I', str(tmp), '-I', str(INC),
           str(HERE / 'home_display_compose_test.c'), str(compose_src), str(RUNTIME / 'hgGl2d.c'), '-o', str(out)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit('home_display_compose_test: build failed\n' + r.stdout + r.stderr)


def dump_state(state, elf, blob, vv_size):
    sys.path.insert(0, str(RIG_LIB))
    from mstate import MelonState
    nm = shutil.which('arm-none-eabi-nm') or '/opt/devkitpro/devkitARM/bin/arm-none-eabi-nm'
    syms = {}
    for line in subprocess.run([nm, str(elf)], check=True, capture_output=True, text=True).stdout.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms[parts[2]] = int(parts[0], 16)
    st = MelonState(state)
    out = bytearray()
    for name, size in (('__hg_vv', vv_size), ('__hg_palette', 2048), ('__hg_oam', 2048), ('__hg_bg_sub', 0x20000),
                       ('__hg_obj_sub', 0x8000)):
        if name not in syms:
            sys.exit('home_display_compose_test: %s has no %s' % (elf, name))
        out += st.read9(syms[name], size)
    blob.write_bytes(bytes(out))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--base')
    ap.add_argument('--state')
    ap.add_argument('--elf')
    a = ap.parse_args()
    fails = []
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        harness = tmp / 'harness'
        build(tmp, a.base, RUNTIME / 'hgCompose.c', harness)
        r = subprocess.run([str(harness), 'synthetic', '200', '0x5EED'], capture_output=True, text=True)
        same = r.stdout.count('same ')
        print('synthetic menu-like top screens: %d of 200 identical' % same)
        if r.returncode or same != 200:
            fails.append('synthetic states differ:\n' + '\n'.join(l for l in r.stdout.splitlines() if l.startswith('diff'))[:2000])
        if a.state:
            if not a.elf:
                sys.exit('--state needs --elf')
            vv = tmp / 'vv_size.c'
            vv.write_text('#include <stdint.h>\n#include <stdio.h>\ntypedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;'
                          ' typedef int16_t s16; typedef int32_t s32;\n#include "virtual_video.inc"\n'
                          'int main(void) { printf("%zu", sizeof(HgVirtualVideo)); return 0; }\n')
            cc = shutil.which('cc') or shutil.which('clang')
            subprocess.run([cc, '-I', str(tmp), str(vv), '-o', str(tmp / 'vv_size')], check=True)
            size = int(subprocess.run([str(tmp / 'vv_size')], capture_output=True, text=True).stdout)
            blob = tmp / 'state.bin'
            dump_state(Path(a.state), Path(a.elf), blob, size)
            r = subprocess.run([str(harness), 'state', str(blob)], capture_output=True, text=True)
            print('real Home state %s: %s' % (a.state, r.stdout.strip().replace(str(blob), 'top screen')))
            if r.returncode:
                fails.append('the real state differs: ' + r.stdout.strip())
        # negative control
        mutant = tmp / 'hgCompose_mutant.c'
        src = (RUNTIME / 'hgCompose.c').read_text()
        old, new = 'for (int i = 127; i >= 0; i--) {', 'for (int i = 0; i < 128; i++) {'
        if src.count(old) != 1:
            fails.append('negative control: the text to mutate is not in hgCompose.c once')
        else:
            mutant.write_text(src.replace(old, new))
            build(tmp, a.base, mutant, tmp / 'harness_mutant')
            r = subprocess.run([str(tmp / 'harness_mutant'), 'synthetic', '200', '0x5EED'], capture_output=True, text=True)
            caught = r.stdout.count('diff ')
            print('negative control (equal-priority sprites the other way round): %d of 200 states differ' % caught)
            if not caught:
                fails.append('negative control not caught')
    if fails:
        print('FAIL')
        for f in fails:
            print(' -', f)
        return 1
    print('PASS')
    return 0


if __name__ == '__main__':
    sys.exit(main())
