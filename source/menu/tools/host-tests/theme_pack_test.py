#!/usr/bin/env python3
"""The prepared theme's pack (romsel_dsimenutheme/arm9/source/graphics/themePack.h):
every texture recorded comes back exactly, and a pack that is not exactly what
was written is never used, on the host.

The menu's theme load decodes its textures from PNG and BMP files; the normal
menu records the constructors' results into sd:/_nds/TWiLightMenu/cache/
themepack.bin and Home reads them back instead of decoding (home-stage3
STATUS). This compiles themePack.h into a harness (ASan/UBSan) that, reading each pack
both from its file and from memory (Home's copy in the arena), over 300 random
packs (0-60 textures of every shape, no palette, no texture, a path
loaded twice), checks:
  - the layout: a big texture (16 KiB or more) starts on a 4 KiB page, nothing
    overlaps, the file is exactly as long as the layout says;
  - every texture comes back byte for byte, in construction order;
  - a pack with another key is refused whole;
  - the header's content hash tells a changed texture from the same one;
  - one damaged byte: in the header or the table the pack is refused whole
    (the header's reserved bytes excepted), in a texture's bytes that texture's
    read fails and every other still comes back;
  - a pack cut short or grown by a byte is refused whole;
  - a path never recorded finds nothing; too many entries overflow the recorder.
The packed form (PackedSource, with the menu's own unpacker out of gamePreview.cpp) goes through the same rounds; one
damaged byte anywhere refuses the whole file, and unpacked it is the plain file byte for byte.
Negative controls: eight mutants of themePack.h must each be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
HEADER = ROOT / 'romsel_dsimenutheme' / 'arm9' / 'source' / 'graphics' / 'themePack.h'

MUTANTS = [
    ('the reader ignores which entries it has handed out',
     'if (!used_[i] && table_[i].path == path) {\n\t\t\t\tused_[i] = 1;\n\t\t\t\tcursor_ = i + 1 < table_.size() ? i + 1 : 0;',
     'if (table_[i].path == path) {\n\t\t\t\tused_[i] = 1;\n\t\t\t\tcursor_ = i + 1 < table_.size() ? i + 1 : 0;'),
    ("an entry's hash skips its texture bytes",
     '\tif (e.textureWords)\n\t\ts.bytes(texture, e.textureWords * 2u);', '\t(void)texture;'),
    ('a big texture not placed on a page',
     '\t\tif (bytes >= kBigBytes)\n\t\t\tat = (at + kPageBytes - 1u) & ~(kPageBytes - 1u);', ''),
    ('the pack size is not checked against the layout',
     'if (end != src.size() || end - (uint32_t)(sizeof(Header) + h_.tableBytes) != h_.payloadBytes)',
     'if (end - (uint32_t)(sizeof(Header) + h_.tableBytes) != h_.payloadBytes)'),
    ('a packed file is unpacked without its sum being right',
     'if (h_.sum != (s.value() ^ (body.value() << 1 | body.value() >> 63)))', 'if (false)'),
    ('a packed piece goes on from the wrong place',
     'at_ += (table_[now_].packed + 3u) & ~3u;', 'at_ += table_[now_].packed;'),
    ('the packer finds a match that is too far away',
     'if (at - was > 65535u || word(was) != w)', 'if (word(was) != w)'),
    ('the key is not compared',
     'if (!readHeader(src, h_) || h_.key != key)', 'if (!readHeader(src, h_))'),
]


def fail(msg):
    print('FAIL theme_pack_test: ' + msg)
    sys.exit(1)


def unpacker():
    s = (HEADER.parent.parent / 'gamePreview.cpp').read_text()
    at = s.find('bool lz4BlockDecode(')
    if at < 0:
        fail('gamePreview.cpp has no lz4BlockDecode any more')
    return ('#include <cstdint>\n#include <cstring>\ntypedef uint8_t u8; typedef uint32_t u32;\n#define tonccpy memcpy\nstatic '
            + s[at:s.index('\n}\n', at) + 3])


def run(tmp, text, tag):
    d = tmp / tag
    d.mkdir()
    (d / 'themePack.h').write_text(text)
    (d / 'lz.h').write_text(unpacker())
    cxx = os.environ.get('CXX') or shutil.which('c++') or shutil.which('clang++')
    exe = d / 't'
    r = subprocess.run([cxx, '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-I%s' % d, str(HERE / 'theme_pack_test.cpp'), '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    out = ''
    for mode in ('file', 'memory', 'packed'):   # the card's file, Home's copy in the arena, and either of them packed
        r = subprocess.run([str(exe), str(d), mode], capture_output=True, text=True, timeout=600)
        out += (r.stdout + r.stderr)[-1500:]
        if r.returncode:
            return r.returncode, out
    return 0, out


def main():
    src = HEADER.read_text()
    with tempfile.TemporaryDirectory(prefix='themepack.') as tmp:
        tmp = pathlib.Path(tmp)
        rc, out = run(tmp, src, 'real')
        if rc != 0:
            fail('the pack does not hold:\n' + out)
        print(out.strip().splitlines()[-1])
        caught = 0
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from themePack.h; update the control' % name)
        with ThreadPoolExecutor(4) as pool:
            results = list(pool.map(lambda m: run(tmp, src.replace(m[1][1], m[1][2]), 'm%d' % m[0]), enumerate(MUTANTS)))
        for (name, old, new), (rc, out) in zip(MUTANTS, results):
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            first = next((l for l in out.splitlines() if l.startswith('FAIL')), out.strip().splitlines()[-1])
            print('negative control caught: %s (%s)' % (name, first[:120]))
            caught += 1
    print('PASS theme_pack_test: every texture comes back exactly and a pack that is not what was written is never '
          'used; %d of %d negative controls caught' % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
