#!/usr/bin/env python3
"""tools/menu-names-whole.py: a menu's table of names and places lies in one 32 KB piece of the card, and nothing else about the menu changes."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import hashlib, runpy, struct
from pathlib import Path
T = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'menu-names-whole.py')); whole, files, crc16, tables = (T[k] for k in ('whole', 'files', 'crc16', 'tables'))
def sums(d):
    """Both sums over the header, as ndstool writes them."""
    struct.pack_into('<H', d, 0x15E, crc16(d[:0x15E])); d[0xFEC:0x1000] = hashlib.sha1(d[:0xE00]).digest(); return bytes(d)
def menu(names, count=355, longnames=0x182B):
    """A header, a program up to `names`, the tables, the title picture, the files, then the DSi's two parts, as ndstool lays them."""
    up = lambda v: (v + 511) & ~511
    places = up(names + longnames); title = up(places + 8 * count); at = up(title + 0x840); body = bytearray(); where = []
    for i in range(count):
        one = bytes((i * 7 + k) & 255 for k in range(100 + i * 13)); body += bytes(up(len(body)) - len(body)); where.append((at + len(body), at + len(body) + len(one))); body += one
    end = at + len(body); nine = up(end); seven = nine + 512; size = seven + 512
    d = bytearray(size); d[0x4000:names] = bytes((k * 31) & 255 for k in range(names - 0x4000)); d[names:names + longnames] = bytes([0x4E]) * longnames
    for i, w in enumerate(where): struct.pack_into('<2I', d, places + 8 * i, *w)
    d[title:title + 0x840] = b'T' * 0x840; d[at:end] = body; d[nine:nine + 12] = b'nine nine 99'; d[seven:seven + 12] = b'seven seven7'
    struct.pack_into('<4I', d, 0x20, 0x4000, 0x2004800, 0x2004000, names - 0x4000); struct.pack_into('<4I', d, 0x40, names, longnames, places, 8 * count)
    for o, v in ((0x68, title), (0x80, end), (0x1C0, nine), (0x1D0, seven), (0x210, size)): struct.pack_into('<I', d, o, v)
    return sums(d)
def right(a, b, by):
    n, p, m = tables(b); w = lambda d, o: struct.unpack_from('<I', d, o)[0]; A = tables(a)[0]
    assert n >> 15 == (p + m - 1) >> 15, 'still in two pieces'
    assert files(a) == files(b) and a[0x4000:A] == b[0x4000:A], 'the program or a file has changed'
    assert struct.unpack_from('<H', b, 0x15E)[0] == crc16(b[:0x15E]), "the header's sum"
    assert b[0xFEC:0x1000] == hashlib.sha1(b[:0xE00]).digest(), "the header's second sum"
    assert w(b, 0x210) == len(b) and w(b, 0x20) == w(a, 0x20) and w(b, 0x2C) == w(a, 0x2C) and by % 512 == 0
    for o, n in ((0x68, 0x840), (0x1C0, 12), (0x1D0, 12)): assert a[w(a, o):w(a, o) + n] == b[w(b, o):w(b, o) + n], 'header word %X' % o
for names in (0x21F600, 0x23E600, 0x227E00, 0x226000):        # the two seen, one with nearly all of it behind the line, one with the last bytes
    a = menu(names); b, by = whole(a); assert by, hex(names); right(a, b, by); c, again = whole(b); assert c == b and not again
a = bytearray(menu(0x21F600)); a[0xFEC:0x1000] = bytes(20); assert whole(bytes(a))[0][0xFEC:0x1000] == bytes(20)      # a packer that writes no second sum: none is made up
for names in (0x233000, 0x220000, 0x225800): a = menu(names); assert whole(a) == (a, 0), hex(names)
caught = 0
for name, spoil in (('no menu', lambda d: d.__setitem__(slice(0x40, 0x44), bytes(4))), ('a wrong sum', lambda d: d.__setitem__(0x15E, d[0x15E] ^ 1)), ('tables longer than a piece', None)):
    d = bytearray(menu(0x21F600)) if spoil else menu(0x21F600, longnames=0x8000)
    if spoil: spoil(d)
    try: whole(bytes(d))
    except SystemExit as e: caught += 1; print('  refused:', name, '-', e)
assert caught == 3
# and the test sees a word that is left behind
a = menu(0x21F600); b, by = whole(a)
for o in (0x68, 0x1C0, 0x1D0, 0x210):
    d = bytearray(b); d[o:o + 4] = a[o:o + 4]; sums(d)
    try: right(a, bytes(d), by)
    except AssertionError: continue
    raise SystemExit('FAIL: header word %X left behind is not noticed' % o)
print('PASS: the names and places lie in one piece, everything else as it was; what is no menu is refused')
