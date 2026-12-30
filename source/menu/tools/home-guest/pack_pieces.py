#!/usr/bin/env python3
"""pack_pieces.py GUEST.hgi COLD_DIR OUT.bin : _nds/nds-bootstrap/home/pieces.bin, the copy in memory of what Home opens only after a key.

It comes beside guest.hgi and from the same build: COLD_DIR holds that link's page files (tools/cold-pages/pack-cold-pages.py).
The format is homeGuestAbi.h 2a2; coldPages.cpp (pieceOpen) reads it, the loader only copies it. Without the file, or with one of
another build, Home reads the same pages from the card. The order is the order in which they come after a game's start."""
import struct, sys
from pathlib import Path

ORDER = [('choice', b'chce'), ('scene', b'scen'), ('settings', b'sett'), ('folder', b'fold'), ('dsi', b'dsi '), ('cheats', b'chea'), ('today', b'toda')]
MAGIC, VERSION, ROOM = 0x43504748, 1, 0x40000


def words(data):
    return sum(struct.unpack('<%dI' % (len(data) // 4), data)) & 0xFFFFFFFF


def pack(guest, pages):
    """pages: {page name: its file, 32 bytes of head and the bytes}. -> (the file, [(name, bytes)], [left out])"""
    crc = struct.unpack_from('<I', guest, 16)[0]
    if guest[:4] != b'HGA1' and not crc:
        raise ValueError('the guest image has no CRC: is it the packed .hgi?')
    if not crc:
        raise ValueError('the guest image has no CRC')
    have = [(tag, name, pages[name][32:]) for name, tag in ORDER if len(pages.get(name, b'')) > 32]
    taken, left, at = [], [], 32 + 16 * len(have)
    for tag, name, body in have:
        if len(body) % 4:
            raise ValueError('%s: %d bytes are no whole words' % (name, len(body)))
        start = (at + 31) & ~31
        if start + len(body) > ROOM:
            left.append(name)
            continue
        taken.append((tag, name, start, body)); at = start + len(body)
    if not taken:
        raise ValueError('no page to pack')
    out = bytearray(at); table = b''.join(struct.pack('<4sIII', tag, start, len(body), words(body)) for tag, _, start, body in taken)
    for _, _, start, body in taken:
        out[start:start + len(body)] = body
    out[32:32 + len(table)] = table
    out[:32] = struct.pack('<8I', MAGIC, VERSION, crc, len(taken), len(out), words(table), 0, 0)
    return bytes(out), [(name, len(body)) for _, name, _, body in taken], left


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__.splitlines()[0])
    guest, cold, out = map(Path, sys.argv[1:])
    data, taken, left = pack(guest.read_bytes(), {p.stem: p.read_bytes() for p in cold.glob('*.bin')})
    out.write_bytes(data)
    print('pieces: %d bytes of %d, %s' % (len(data), ROOM, ', '.join('%s %d' % t for t in taken)))
    if left:
        print('pieces: NO ROOM for %s: they come from the card' % ', '.join(left))


if __name__ == '__main__':
    main()
