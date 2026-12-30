#!/usr/bin/env python3
"""Keep a packed menu's table of names and places within one 32 KB piece of the card.

  menu-names-whole.py <dsimenu.srldr>

ndstool puts the two tables (the names of the files in the menu and where each lies, 9 KB) right behind the program, wherever that ends. The menu
asks them for every picture of its own that it reads. Where they lie across the end of a card's cluster, each question goes back and forth
between two clusters, and the way to each is followed through the card's own table again. In the emulator, card 8500, the first picture of a
start then came at refresh 190 instead of 183 and at 199 instead of 186 (25 Dec 2026): a change of the program's length alone decided it.

If they do, everything from the names on moves up to the next 32 KB, and what says where it lies is put right: the header's words, each
file's two, the header's own sums. Otherwise the file stays as it is. Every file in it is compared before anything is written.
"""
import hashlib
import struct
import sys
from pathlib import Path

PIECE = 32 * 1024
NAMES, PLACES = 0x40, 0x48                       # offset and size of each, in the header
WHERE = (0x40, 0x48, 0x50, 0x58, 0x68, 0x80, 0x1C0, 0x1D0, 0x210)      # header words that say where something lies or ends


def die(text):
    sys.exit("menu-names-whole: " + text)


def crc16(data):
    c = 0xFFFF
    for x in data:
        c ^= x
        for _ in range(8):
            c = c >> 1 ^ (0xA001 if c & 1 else 0)
    return c


def tables(d):
    names, n, places, m = struct.unpack_from("<4I", d, NAMES)
    if not (0x4000 <= names and names + n <= places and places + m <= len(d) and m % 8 == 0 and m):
        die("no menu: its names lie at 0x%X, its places at 0x%X" % (names, places))
    return names, places, m


def files(d):
    _, places, m = tables(d)
    return [d[a:b] for a, b in struct.iter_unpack("<2I", d[places:places + m])]


def whole(d):
    """The same menu with its tables in one piece, and by how much they moved."""
    names, places, m = tables(d)
    end = places + m
    if names // PIECE == (end - 1) // PIECE:
        return d, 0
    if end - names > PIECE:
        die("the tables are longer than one piece: %d bytes" % (end - names))
    if struct.unpack_from("<H", d, 0x15E)[0] != crc16(d[:0x15E]):
        die("the header's sum is wrong before anything was done")
    by = -names % PIECE
    out = bytearray(d)
    for at in range(places, end, 8):
        a, b = struct.unpack_from("<2I", d, at)
        if a < end:
            die("a file lies before the tables")
        struct.pack_into("<2I", out, at, a + by, b + by)
    for at in WHERE:
        v = struct.unpack_from("<I", d, at)[0]
        if v >= names:
            struct.pack_into("<I", out, at, v + by)
    struct.pack_into("<H", out, 0x15E, crc16(out[:0x15E]))
    if d[0xFEC:0x1000] == hashlib.sha1(d[:0xE00]).digest():        # ndstool's second sum over the header, where it wrote one
        out[0xFEC:0x1000] = hashlib.sha1(out[:0xE00]).digest()
    out = bytes(out[:names]) + b"\xff" * by + bytes(out[names:])
    if files(out) != files(d):
        die("a file is not the same any more")
    return out, by


def main():
    if len(sys.argv) != 2:
        die("usage: menu-names-whole.py <dsimenu.srldr>")
    path = Path(sys.argv[1])
    d = path.read_bytes()
    out, by = whole(d)
    if by:
        path.write_bytes(out)
    print("menu-names-whole: names at 0x%X, %s" % (tables(out)[0], "moved up by %d bytes" % by if by else "in one piece already"))


if __name__ == "__main__":
    main()
