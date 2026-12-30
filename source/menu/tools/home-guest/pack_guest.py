#!/usr/bin/env python3
"""Pack a linked guest ELF into the .hgi file the Home loader reads.

    pack_guest.py <guest.elf> <out.hgi> [--objcopy PATH]

The image is the flat binary objcopy makes of the ELF's loadable sections
(ds9_guest.ld lays it out: 64-byte header at 0x02800000, code, read-only data,
then the load copy of initialised data). This step checks the header against
homeGuestAbi.h section 2 (the guest tree copy), fills the file up to whole sectors, and
writes imageSum (the quick sum there) and imageCrc32 (zlib CRC-32 of the image with that
field zero). Any mismatch exits 1 and names it; no file is left behind on failure.
"""
import os
import struct
import subprocess
import sys
import tempfile
import zlib


def fail(msg):
    print('pack_guest: FAIL ' + msg, file=sys.stderr)
    sys.exit(1)


# The ABI constants come from the guest tree's copy of homeGuestAbi.h, so an
# ABI bump never needs this script edited (and never silently packs the old one).
ABI_H = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'universal', 'home_guest',
                     'include', 'homeGuestAbi.h')


def abi_const(name):
    import re
    text = open(ABI_H).read()
    m = re.search(r'#define\s+%s\s+(0x[0-9A-Fa-f]+|\d+)u?\b' % name, text)
    if not m:
        fail('%s not found in %s' % (name, ABI_H))
    return int(m.group(1), 0)


GUEST_MAGIC = abi_const('HGA_GUEST_MAGIC')
ABI_MAJOR, ABI_MINOR = abi_const('HGA_ABI_MAJOR'), abi_const('HGA_ABI_MINOR')
GUEST_F_HARDWARE, GUEST_F_ARENA_RW = 1 << 3, 1 << 1     # HGA_GUEST_F_HARDWARE, HGA_GUEST_F_ARENA_RW
GUEST_F_LID_SLEEP = 1 << 4                              # HGA_GUEST_F_LID_SLEEP
GUEST_BASE = abi_const('HGA_GUEST_BASE')
GUEST_MAX_BYTES = abi_const('HGA_GUEST_MAX_BYTES')
# In a hardware session the loader puts the prepared theme (warm.bin) at the first page behind the image, up to the
# supervisor's own place (home_supervisor.h HSG_ADDRESS). Where it does not fit it is left out without a word, and Home
# decodes and reads for ten pictures more at every start. So the image leaves room for the largest theme known:
# eighteen themes, packed and measured; and some for the next one.
WARM_ALIGN, WARM_END, WARM_ROOM = abi_const('HGA_WARM_ALIGN'), 0x02A02000, 320 << 10
LENT_HI_BASE, LENT_HI_END = abi_const('HGA_LENT_HI_BASE'), abi_const('HGA_LENT_HI_END')
SDK5_DTCM, LOW_HEAP = 0x02FE0000, 512 << 10       # sv_window.h, sv_main.c (HSV_DTCM_SDK5)
HEADER = struct.Struct('<IHHIIIIIIIIII16x')   # 64 bytes (ABI 2.2: heapBudgetBytes, firstFrame, 4 reserved)
BYTES_OFFSET, CRC_OFFSET, SUM_OFFSET = 12, 16, 52
SECTOR = 512


def quick_sum(img):
    s = 0
    for (word,) in struct.iter_unpack('<I', img[HEADER.size:]):
        s = (word + (s >> 1 | s << 31)) & 0xFFFFFFFF
    return s or 1                                       # HGA_IMAGE_SUM


def elf_entry(path):
    with open(path, 'rb') as f:
        head = f.read(0x34)
    if head[:4] != b'\x7fELF' or head[4] != 1 or head[5] != 1:
        fail('%s is not a 32-bit little-endian ELF' % path)
    return struct.unpack_from('<I', head, 0x18)[0]


def check_header(img, entry_sym):
    if len(img) < HEADER.size:
        fail('image is %d bytes, smaller than the 64-byte header' % len(img))
    (magic, major, minor, hdr_bytes, img_bytes, crc, entry, irq_entry,
     lent_hi_bytes, min_heap, flags, heap_budget, first_frame) = HEADER.unpack_from(img, 0)
    problems = []
    if magic != GUEST_MAGIC:
        problems.append('magic 0x%08X is not HGI1' % magic)
    # The image says the minor version it needs: 4 (starts under a 2.4 supervisor too) up to the header's.
    if major != ABI_MAJOR or not 4 <= minor <= ABI_MINOR:
        problems.append('ABI %d.%d is not %d.4 to %d.%d' % (major, minor, ABI_MAJOR, ABI_MAJOR, ABI_MINOR))
    if hdr_bytes != 64:
        problems.append('headerBytes %d is not 64' % hdr_bytes)
    if img_bytes != len(img):
        problems.append('imageBytes %d is not the file size %d' % (img_bytes, len(img)))
    if img_bytes % 4:
        problems.append('imageBytes %d is not a multiple of 4' % img_bytes)
    if img_bytes > GUEST_MAX_BYTES:
        problems.append('imageBytes %d is over the %d-byte ceiling' % (img_bytes, GUEST_MAX_BYTES))
    if crc != 0:
        problems.append('imageCrc32 is already set (0x%08X)' % crc)
    end = GUEST_BASE + img_bytes
    for name, addr in (('entry', entry), ('irqEntry', irq_entry)):
        if not (GUEST_BASE + 64 <= (addr & ~1) < end):
            problems.append('%s 0x%08X is outside the image' % (name, addr))
    if entry != entry_sym:
        problems.append('header entry 0x%08X is not the ELF entry 0x%08X' % (entry, entry_sym))
    if not (0 < lent_hi_bytes <= LENT_HI_END - LENT_HI_BASE):
        problems.append('lentHiBytes %d does not fit lent_hi' % lent_hi_bytes)
    if flags & ~0x3FF:
        problems.append('flags 0x%X has bits this ABI does not define' % flags)
    if flags & 0x80 and (minor < 9 or not flags & GUEST_F_HARDWARE):        # the page at once (section 6f)
        problems.append('flag 0x80 needs minor 9 and a hardware session')
    if flags & GUEST_F_LID_SLEEP and not flags & GUEST_F_HARDWARE:
        problems.append('the lid flag is for a hardware session image only')
    if flags & GUEST_F_HARDWARE:        # a hardware session (2.5, section 6c)
        room = WARM_END - ((end + WARM_ALIGN - 1) & ~(WARM_ALIGN - 1))
        if room < WARM_ROOM:
            problems.append('the image leaves %d KB for the prepared theme, %d KB are needed' % (room >> 10, WARM_ROOM >> 10))
        if minor < 5:
            problems.append('a hardware session image must say minor 5, not %d' % minor)
        if flags & GUEST_F_ARENA_RW:
            problems.append('a hardware session image must not ask for a writable arena')
        if first_frame:
            problems.append('a hardware session image has no first frame')
        # Made ready before the game, kept for the taps in it: one window for both (loader, sv_window.h). The high range up
        # to where the SDK 5 games have their DTCM, and the 512 KB low heap; with more the loader takes the 1.5 MB one there.
        if struct.unpack_from('<I', img, 48)[0] and lent_hi_bytes + heap_budget > SDK5_DTCM - LENT_HI_BASE + LOW_HEAP:
            problems.append('variables and heap together are %d KB over the window that a kept Home has in every game'
                            % ((lent_hi_bytes + heap_budget - (SDK5_DTCM - LENT_HI_BASE + LOW_HEAP) + 1023) >> 10))
    if heap_budget and min_heap > heap_budget:
        problems.append('minHeapBytes %d is over heapBudgetBytes %d' % (min_heap, heap_budget))
    if first_frame and (first_frame & 31 or first_frame < 64 or first_frame + 256 * 192 * 2 > img_bytes):
        problems.append('firstFrame 0x%X is not a 32-byte aligned frame inside the image' % first_frame)
    # Interface 2.6: the first reserved word is 'keep', the offset of the image's HomeGuestKeep (0: never
    # kept). Before 2.6 it is reserved like the other three.
    keep = struct.unpack_from('<I', img, 48)[0]
    said_minor = struct.unpack_from('<H', img, 6)[0]
    image_sum, heap_first, pen7 = struct.unpack_from('<3I', img, SUM_OFFSET)           # 2.8; the last: the ARM7's routine for the pen
    if pen7 and (not pen7 & 1 or not GUEST_BASE + 64 <= pen7 - 1 < GUEST_BASE + img_bytes):
        problems.append('pen7 0x%X is not a Thumb address inside the image' % pen7)
    if pen7 == 0 and said_minor >= 9:
        problems.append('pen7 is not set')
    if image_sum or (keep and said_minor < 6):
        problems.append('reserved words are not zero')
    elif heap_first & 0xFFF or heap_first > heap_budget:
        problems.append('heapFirstBytes 0x%X is not whole pages within the budget' % heap_first)
    elif keep:
        if keep & 3 or keep < 64 or keep + 200 > img_bytes:
            problems.append('keep 0x%X is not a 4-byte aligned block inside the image' % keep)
        else:
            k_magic, go_on, aside, rows, main_on_top = struct.unpack_from('<4IH', img, keep)
            engines = struct.unpack_from('<H', img, keep + 20 + 12)[0], struct.unpack_from('<H', img, keep + 20 + 88 + 12)[0]
            if k_magic != 0x314B4748:
                problems.append('the keep block has no HGK1 word')
            elif go_on and not (GUEST_BASE + 64 <= (go_on & ~1) < end):
                problems.append('goOn 0x%08X is outside the image' % go_on)
            elif main_on_top > 1 or engines != (1 - main_on_top, main_on_top):
                problems.append('the photo plans\' engines %r do not follow mainOnTop %d' % (engines, main_on_top))
    if problems:
        fail('; '.join(problems))
    return dict(imageBytes=img_bytes, entry=entry, irqEntry=irq_entry, lentHiBytes=lent_hi_bytes,
                minHeapBytes=min_heap, flags=flags, heapBudgetBytes=heap_budget, firstFrame=first_frame)


def find_objcopy():
    # PATH first (make puts devkitARM on it), then $DEVKITARM, then the standard install.
    import shutil
    found = shutil.which('arm-none-eabi-objcopy')
    if found:
        return found
    for root in (os.environ.get('DEVKITARM'), '/opt/devkitpro/devkitARM'):
        if root and os.path.isfile(os.path.join(root, 'bin', 'arm-none-eabi-objcopy')):
            return os.path.join(root, 'bin', 'arm-none-eabi-objcopy')
    fail('arm-none-eabi-objcopy not found (PATH, $DEVKITARM, /opt/devkitpro/devkitARM); pass --objcopy PATH')


def main(argv):
    args = [a for a in argv[1:] if not a.startswith('--')]
    objcopy = None
    if '--objcopy' in argv:
        objcopy = argv[argv.index('--objcopy') + 1]
        args = [a for a in args if a != objcopy]
    objcopy = objcopy or find_objcopy()
    if len(args) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    elf, out = args
    if not os.path.isfile(elf):
        fail('no ELF at %s' % elf)
    with tempfile.TemporaryDirectory() as tmp:
        raw = os.path.join(tmp, 'image.bin')
        r = subprocess.run([objcopy, '-O', 'binary', elf, raw], capture_output=True, text=True)
        if r.returncode != 0:
            fail('objcopy failed: %s' % (r.stderr or r.stdout).strip())
        img = bytearray(open(raw, 'rb').read())
    info = check_header(img, elf_entry(elf))
    img += bytes(-len(img) % SECTOR)
    info['imageBytes'] = len(img)
    struct.pack_into('<I', img, BYTES_OFFSET, len(img))
    struct.pack_into('<I', img, SUM_OFFSET, quick_sum(img))
    crc = zlib.crc32(bytes(img)) & 0xFFFFFFFF
    struct.pack_into('<I', img, CRC_OFFSET, crc)
    tmp_out = out + '.tmp'
    with open(tmp_out, 'wb') as f:
        f.write(img)
    os.replace(tmp_out, out)
    print('pack_guest: %s  %d bytes  crc32 0x%08X  entry 0x%08X  irq 0x%08X  lentHi %d  minHeap %d  flags 0x%X  '
          'heapBudget %d  firstFrame 0x%X'
          % (out, info['imageBytes'], crc, info['entry'], info['irqEntry'], info['lentHiBytes'],
             info['minHeapBytes'], info['flags'], info['heapBudgetBytes'], info['firstFrame']))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
