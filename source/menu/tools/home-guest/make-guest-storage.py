#!/usr/bin/env python3
"""Generate the Home guest's storage files (lever L4, Stage 0a).

The guest build reads two tables from storage instead of the image. This
writes them from the SAME headers the normal build compiles, so the two can
never disagree:
  backarrow.bin  <- NavBackArrowFrames::Bytes in
                    romsel_dsimenutheme/arm9/include/navBackArrowFrames.h
  romlist.bin    <- ROMList[] in universal/include/ROMList.h, as little-endian
                    {u32 GameCode, u32 SaveMemType} pairs

Usage: make-guest-storage.py <repo-root> <out-dir> [--shared-camera]
The optional flag must accompany a NAV_SHARED_CAMERA=1 diagnostic guest build.
Prints each file's size and sha256. Exits non-zero if a table cannot be parsed
or its size disagrees with the header's own count.
"""
import hashlib
import json
import re
import struct
import subprocess
import shutil
import sys
from pathlib import Path


def fail(msg):
    print(f'make-guest-storage: {msg}', file=sys.stderr)
    sys.exit(1)


def main():
    if len(sys.argv) not in (3, 4) or (len(sys.argv) == 4 and sys.argv[3] != '--shared-camera'):
        fail('usage: make-guest-storage.py <repo-root> <out-dir> [--shared-camera]')
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)

    # The standalone program and the guest use the very same indexed paper.
    # Keep the 48 KiB screens on the card rather than in the resident image.
    folder = (out / 'settings').resolve()
    folder.mkdir(exist_ok=True)
    # The public Settings program uses the standard paper and has no background music.
    for name in ('top_bg', 'sub_bg'):
        subprocess.run(['grit', name + '.png', '-ftb', '-fh!', '-o' + str(folder / name)],
                       cwd=root / 'settings/gfx', check=True)
        for suffix, size in (('.img.bin', 256 * 192), ('.pal.bin', 240 * 2)):
            if (folder / (name + suffix)).stat().st_size != size:
                fail('wrong size for ' + name + suffix)
    for suffix in ('.img.bin', '.pal.bin'):
        shutil.copyfile(folder / ('sub_bg' + suffix), folder / ('saturn_bg' + suffix))
    for language in sorted((root / 'settings/nitrofiles/languages').glob('*/language.ini')):
        shutil.copyfile(language, folder / (language.parent.name + '.ini'))
    if not (folder / 'en.ini').is_file():
        fail('Settings translations are missing')

    # The same names and fallback literals as the standalone application,
    # bound in source order. An image of a different order refuses this file.
    lines = (root / 'universal/include/settings/language.inl').read_text().splitlines()
    schema, words = 2166136261, bytearray()
    for line in lines:
        if not line.lstrip().startswith('STRING('):
            continue
        entry = re.fullmatch(r'\s*STRING\((\w+),\s*("(?:[^"\\]|\\.)*")\)\s*(?://.*)?', line)
        if not entry:
            fail('unknown Settings literal: ' + line)
        key = entry[1].encode('ascii')
        fallback = json.loads(entry[2]).encode('utf-8')
        if len(key) >= 96 or len(fallback) >= 1024:
            fail('Settings literal too long: ' + entry[1])
        for byte in key + b'\0':
            schema = ((schema ^ byte) * 16777619) & 0xffffffff
        words.extend(struct.pack('<HH', len(key), len(fallback)) + key + fallback)
    if not words:
        fail('Settings text table is empty')
    (folder / 'words.bin').write_bytes(struct.pack('<I', schema) + words)

    arrow_name = 'navBackArrowShared.h' if len(sys.argv) == 4 else 'navBackArrowFrames.h'
    arrow_h = (root / 'romsel_dsimenutheme/arm9/include' / arrow_name).read_text()
    m = re.search(r'constexpr uint32_t Bytes_size = (\d+);', arrow_h)
    n = re.search(r'constexpr uint8_t Bytes\[(\d+)\] = \{(.*?)\};', arrow_h, re.S)
    if not m or not n:
        fail('NavBackArrowFrames::Bytes not found')
    size = int(m.group(1))
    vals = [int(x, 0) for x in re.findall(r'0x[0-9A-Fa-f]+|\d+', n.group(2))]
    if len(vals) != size or int(n.group(1)) != size:
        fail(f'arrow blob has {len(vals)} bytes, header says {size}')
    arrow = bytes(vals)

    rom_h = (root / 'universal/include/ROMList.h').read_text()
    body = re.search(r'ROMListEntry ROMList\[\] =\s*\{(.*?)\};', rom_h, re.S)
    if not body:
        fail('ROMList[] not found')
    pairs = re.findall(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*(0x[0-9A-Fa-f]+)\s*\}', body.group(1))
    if not pairs:
        fail('ROMList[] has no entries')
    romlist = b''.join(struct.pack('<II', int(a, 16), int(b, 16)) for a, b in pairs)

    helper = (root / 'romsel_dsimenutheme/data/load.bin').read_bytes()      # the boot helper, as the menu of this build has it (homeStart.cpp)
    for name, data in (('backarrow.bin', arrow), ('romlist.bin', romlist), ('load.bin', helper)):
        (out / name).write_bytes(data)
        print(f'{name} {len(data)} bytes sha256 {hashlib.sha256(data).hexdigest()}')
    print(f'romlist entries {len(pairs)}')


if __name__ == '__main__':
    main()
