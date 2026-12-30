"""Programs with files of their own (NitroFS) and plain pictures, for the checks of include/navOwnBox.h and source/ownBox.cpp."""
import struct, zlib

def nds(tree, first=0):
    """A program holding `tree` (folder: dict, file: bytes), its table as the usual tools write it. Returns it and each file's place."""
    dirs, place, blobs = [], {}, []
    def number(t, parent, path):
        me = len(dirs); dirs.append([t, parent, path, 0])
        for n, v in t.items():
            if isinstance(v, dict): dirs[me].append(None); number(v, me, path + n + '/')
        return me
    number(tree, 0, '')
    sub = {}; ids = first
    folder = {d[2]: i for i, d in enumerate(dirs)}
    for i, d in enumerate(dirs):
        out = bytearray(); start = ids
        for n, v in d[0].items():
            b = n.encode()
            if isinstance(v, dict): out += bytes([128 | len(b)]) + b + struct.pack('<H', 0xF000 | folder[d[2] + n + '/'])
            else: out += bytes([len(b)]) + b; blobs.append((ids, d[2] + n, v)); ids += 1
        sub[i] = (bytes(out) + b'\0', start)
    table = b''; body = b''; at = 8 * len(dirs)
    for i, d in enumerate(dirs):
        table += struct.pack('<IHH', at, sub[i][1], len(dirs) if i == 0 else 0xF000 | d[1]); body += sub[i][0]; at += len(sub[i][0])
    names = table + body; fnt = 0x4000; fat = fnt + len(names) + (-len(names) % 512); data = fat + 8 * ids; data += -data % 512
    spans = [(0x200, 0x300)] * first; files = b''
    for n, path, v in blobs: place[path] = (data + len(files), len(v)); spans.append((data + len(files), data + len(files) + len(v))); files += v + bytes(-len(v) % 512)
    head = bytearray(fnt); head[0x40:0x50] = struct.pack('<IIII', fnt, len(names), fat, 8 * ids)
    rom = bytes(head) + names; rom += bytes(fat - len(rom)) + b''.join(struct.pack('<II', *s) for s in spans); rom += bytes(data - len(rom)) + files
    return rom, place

def png(w, h, dot):
    """dot(x, y) -> (r, g, b)"""
    piece = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    rows = b''.join(b'\0' + bytes(v for x in range(w) for v in dot(x, y)) for y in range(h))
    return b'\x89PNG\r\n\x1a\n' + piece(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + piece(b'IDAT', zlib.compress(rows, 6)) + piece(b'IEND', b'')
