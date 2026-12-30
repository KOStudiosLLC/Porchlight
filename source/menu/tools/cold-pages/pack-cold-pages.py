#!/usr/bin/env python3
"""Write the menu's cold pages (romsel_dsimenutheme/arm9/source/coldPages.h)
out of a linked ARM9 ELF: one NitroFS file per page.

  pack-cold-pages.py <arm9.elf> <out-dir>
  pack-cold-pages.py --verify-nds <romsel_dsimenutheme.nds> <arm9.elf> [<nitro dir>]

The second form is the cut's check: every page of the ELF must be in the
.nds's NitroFS (default directory "cold") with exactly the bytes this tool
would write. A missing or stale page there would only show at run time, as a
screen that refuses to open.

Every page, the range between the linker symbols __coldpage_<page>_start and
__coldpage_<page>_end inside the output section .cold.pages, becomes
<out-dir>/<page>.bin: a 32-byte header, then the page's bytes exactly as
linked. The header (little-endian) is
"COLDPG1\\0", u32 address, u32 size, u32 Adler-32 of the bytes, u32 link
fingerprint (the linker symbol __cold_fingerprint), u32 0, u32 0. The loader
(coldPages.cpp) refuses a file whose address, size or fingerprint differ from
its own link, or whose bytes fail the sum.

It exits non-zero, naming the page and the reason, when: the ELF is not an ARM
ELF32; .cold.pages is allocated (ndstool would pack it into the resident
binary); a page's symbols are missing, reversed or outside .cold.pages; the
gates (.cold.gate) are not in the loadable image. An empty page is skipped
(the loader counts it as ready).
Standard library only. Writes only <out-dir>; stale .bin files there go.
"""
import struct
import sys
import zlib
from pathlib import Path

SHT_SYMTAB, SHT_NOBITS, SHF_ALLOC = 2, 8, 0x2


def die(msg):
    print(f'pack-cold-pages: {msg}', file=sys.stderr)
    sys.exit(1)


def read_elf(path):
    d = Path(path).read_bytes()
    if d[:4] != b'\x7fELF' or d[4] != 1 or d[5] != 1:
        die(f'{path}: not a little-endian ELF32 file')
    (_, machine, _, _, _, shoff, _, _, _, _, shentsize, shnum, shstrndx) = struct.unpack_from('<HHIIIIIHHHHHH', d, 16)
    if machine != 40:
        die(f'{path}: not an ARM ELF (machine {machine})')
    raw = [struct.unpack_from('<IIIIIIIIII', d, shoff + i * shentsize) for i in range(shnum)]
    strtab_off = raw[shstrndx][4]

    def name(off, base):
        return d[base + off:d.index(b'\0', base + off)].decode('latin-1')
    secs = [dict(name=name(r[0], strtab_off), type=r[1], flags=r[2], addr=r[3], offset=r[4], size=r[5], link=r[6])
            for r in raw]
    syms = {}
    for s in secs:
        if s['type'] != SHT_SYMTAB:
            continue
        strbase = secs[s['link']]['offset']
        for i in range(s['size'] // 16):
            st_name, st_value, _, _, _, _ = struct.unpack_from('<IIIBBH', d, s['offset'] + i * 16)
            if st_name:
                syms[name(st_name, strbase)] = st_value
    return d, secs, syms


def page_files(elf):
    """{page: (bytes of its NitroFS file, address, adler32)} for every non-empty page."""
    d, secs, syms = read_elf(elf)
    for g in (s for s in secs if s['name'] == '.cold.gate'):
        if not (g['flags'] & SHF_ALLOC) or g['type'] == SHT_NOBITS:
            die('.cold.gate is not in the loadable image: gates must be resident')
        if '__main_end' in syms and g['addr'] + g['size'] > syms['__main_end']:   # (Home has another script)
            die('.cold.gate lies behind .main, in memory that is the heap in DS mode')
    sec = next((s for s in secs if s['name'] == '.cold.pages'), None)
    # pages that share one address have a section each: .cold.<page>
    own = {s['name'][len('.cold.'):]: s for s in secs if s['name'].startswith('.cold.') and s['name'] not in ('.cold.pages', '.cold.gate')}
    for section in secs:
        if section['name'] == '.closed.pages':
            own['whole'] = section
    names = sorted(k[len('__coldpage_'):-len('_start')] for k in syms if k.startswith('__coldpage_') and k.endswith('_start'))
    if sec is None:
        if names:
            die(f'{elf}: page symbols but no .cold.pages section (arm9/cold_pages_*.ld not used?)')
        return {}
    if any(s['flags'] & SHF_ALLOC for s in (sec, *own.values())):
        die('.cold.pages is allocated, so ndstool would pack it into the resident ARM9 binary. Declare it (INFO) in arm9/cold_pages_*.ld.')
    if '__cold_fingerprint' not in syms:
        die(f'{elf}: .cold.pages without the linker symbol __cold_fingerprint (arm9/cold_pages_*.ld not used?)')
    files = {}
    for page in names:
        lo, hi = syms.get(f'__coldpage_{page}_start'), syms.get(f'__coldpage_{page}_end')
        if hi is None:
            die(f'page {page}: __coldpage_{page}_end is missing')
        home = own.get(page, sec)
        if not (home['addr'] <= lo <= hi <= home['addr'] + home['size']):
            die(f'page {page}: 0x{lo:08X}-0x{hi:08X} is not inside {home["name"]}')
        if lo % 4:
            die(f'page {page} at 0x{lo:08X} is not word-aligned')
        if lo == hi:
            continue
        body = d[home['offset'] + lo - home['addr']:home['offset'] + hi - home['addr']]
        total = zlib.adler32(body) & 0xFFFFFFFF
        head = b'COLDPG1\0' + struct.pack('<IIIIII', lo, len(body), total, syms['__cold_fingerprint'] & 0xFFFFFFFF, 0, 0)
        files[page] = (head + body, lo, total)
    return files


def nitro_file(nds, path):
    """The bytes of NitroFS file `path` ("dir/name") in a .nds, or None."""
    d = Path(nds).read_bytes()
    fnt, fnt_size, fat, fat_size = struct.unpack_from('<IIII', d, 0x40)
    parts = path.split('/')
    dir_id = 0xF000
    for depth, want in enumerate(parts):
        sub_off, first_id, _ = struct.unpack_from('<IHH', d, fnt + (dir_id & 0xFFF) * 8)
        pos, fid, found = fnt + sub_off, first_id, None
        while True:
            t = d[pos]
            pos += 1
            if t == 0:
                break
            name = d[pos:pos + (t & 0x7F)].decode('latin-1')
            pos += t & 0x7F
            if t & 0x80:
                sub = struct.unpack_from('<H', d, pos)[0]
                pos += 2
                if name == want and depth < len(parts) - 1:
                    found = ('dir', sub)
                    break
            else:
                if name == want and depth == len(parts) - 1:
                    found = ('file', fid)
                    break
                fid += 1
        if not found:
            return None
        if found[0] == 'dir':
            dir_id = found[1]
        else:
            start, end = struct.unpack_from('<II', d, fat + found[1] * 8)
            return d[start:end]
    return None


def verify_nds(nds, elf, where):
    files = page_files(elf)
    for page, (want, lo, total) in files.items():
        got = nitro_file(nds, f'{where}/{page}.bin')
        if got is None:
            die(f'{nds}: NitroFS has no {where}/{page}.bin, but the ELF has page {page}: that screen would refuse to open')
        if got != want:
            die(f'{nds}: NitroFS {where}/{page}.bin is not the page this ELF linked (stale or from another build)')
        print(f'cold page {page}: in {Path(nds).name} as {where}/{page}.bin, {len(want) - 32} bytes, adler32 0x{total:08X}, matches the ELF')
    if not files:
        print('cold pages: none in this link')


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == '--verify-nds':
        if len(sys.argv) not in (4, 5):
            die('usage: pack-cold-pages.py --verify-nds <nds> <arm9.elf> [<nitro dir>]')
        verify_nds(sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) == 5 else 'cold')
        return
    if len(sys.argv) != 3:
        die('usage: pack-cold-pages.py <arm9.elf> <out-dir>')
    elf, out = sys.argv[1], Path(sys.argv[2])
    files = page_files(elf)
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob('*.bin'):
        old.unlink()
    for page, (data, lo, total) in files.items():
        (out / f'{page}.bin').write_bytes(data)
        print(f'cold page {page}: {len(data) - 32} bytes at 0x{lo:08X}, adler32 0x{total:08X} -> {out / (page + ".bin")}')
    if not files:
        print('cold pages: none in this link')


if __name__ == '__main__':
    main()
