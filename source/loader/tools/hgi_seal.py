#!/usr/bin/env python3
"""Seal a guest Home image (homeGuestAbi.h, HGI1).

  hgi_seal.py RAW OUT [--check-abi homeGuestAbi.h]
  hgi_seal.py --verify IMAGE

Pads the flat image to a multiple of 4, writes imageBytes (offset 12) and the
CRC-32 (zlib/IEEE) of the image with the CRC field (offset 16) zero. With
--check-abi it also confirms the boot-block offsets the stand-in guest's
assembly hard-codes against the header (fails loudly on any drift).
"""
import re
import struct
import sys
import zlib

MAGIC = 0x31494748


def seal(raw):
    img = bytearray(raw)
    while len(img) % 4:
        img.append(0)
    magic, major, minor, hdr = struct.unpack_from("<IHHI", img, 0)
    if magic != MAGIC or hdr != 64:
        raise SystemExit("hgi_seal: FAIL: not an HGI1 image (magic %08x, header %d)" % (magic, hdr))
    struct.pack_into("<I", img, 12, len(img))
    struct.pack_into("<I", img, 16, 0)
    struct.pack_into("<I", img, 16, zlib.crc32(bytes(img)) & 0xFFFFFFFF)
    return bytes(img)


def verify(img):
    magic, major, minor, hdr, size, crc = struct.unpack_from("<IHHIII", img, 0)
    tmp = bytearray(img)
    struct.pack_into("<I", tmp, 16, 0)
    ok = magic == MAGIC and hdr == 64 and size == len(img) and crc == (zlib.crc32(bytes(tmp)) & 0xFFFFFFFF)
    return ok, dict(magic=hex(magic), abi="%d.%d" % (major, minor), bytes=size, crc32="%08x" % crc)


def check_abi(path):
    """The stand-in's offsets must match the C layout (computed from the header text)."""
    src = open(path).read()
    body = src[src.index("typedef struct HomeGuestBoot {"):src.index("} HomeGuestBoot;")]
    sizes = {"uint32_t": 4, "uint16_t": 2, "uint8_t": 1, "char": 1, "HomeGuestRange": 8, "HomeGuestReport": 32}
    off, table = 0, {}
    for line in body.splitlines()[1:]:
        line = line.split("/*")[0].strip()
        m = re.match(r"(\w+)\s+(\w+)(?:\[(\w+)\])?;", line)
        if not m:
            continue
        t, name, count = m.groups()
        n = {"HGA_LENT_MAX": 8}.get(count, None) if count else 1
        if n is None:
            n = int(count, 0)
        table[name] = off
        off += sizes[t] * n
    want = {"session": 16, "present": 108, "keysAddress": 112, "report": 768, "fbAddress": 800}
    bad = {k: (table.get(k), v) for k, v in want.items() if table.get(k) != v}
    if bad or off != 1020:
        raise SystemExit("hgi_seal: FAIL: stand-in offsets drifted from homeGuestAbi.h: %s (size %d)" % (bad, off))


def main(argv):
    if len(argv) == 3 and argv[1] == "--verify":
        ok, info = verify(open(argv[2], "rb").read())
        print(("OK " if ok else "BAD ") + str(info))
        return 0 if ok else 1
    if len(argv) >= 3:
        if "--check-abi" in argv:
            check_abi(argv[argv.index("--check-abi") + 1])
        img = seal(open(argv[1], "rb").read())
        open(argv[2], "wb").write(img)
        ok, info = verify(img)
        print("sealed %s %s" % (argv[2], info))
        return 0 if ok else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
