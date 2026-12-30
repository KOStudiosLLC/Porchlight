#!/usr/bin/env python3
"""kazakh_letters.py [--check] : the sixteen letters Kazakh has beyond Russian, in the menu's own two fonts (extras/fonts/Default/{small,large}.nftr).

Each is one of the font's own letters with the stroke or the tail that makes it another one, so they stand among the others as if they had always been there.
The menu finds a letter by halving (FontGraphic::getCharIndex), so the pictures have to stay in the order of the characters: the new ones go in between, and every
number behind them moves up. Run on a font that has them it changes nothing; --check says whether both have them and are in order."""
import struct, sys
from pathlib import Path
FONTS = Path(__file__).resolve().parents[2] / '7zfile/_nds/TWiLightMenu/extras/fonts/Default'

# letter: (the font's own letter it starts from, its width, {row: the row anew}); '.' clear, 1 2 3 the ink's strength
SMALL = {
    'Ғ': ('Г', 8, {6: '.32222......', 7: '23333221....'}),
    'ғ': ('г', 7, {8: '.31111......', 9: '233331......'}),
    'Қ': ('К', 9, {10: '.31..131....', 11: '.31...232...', 12: '.......32...', 13: '.......11...'}),
    'қ': ('к', 8, {11: '.3..132.....', 12: '......31....', 13: '......1.....'}),
    'Ң': ('Н', 10, {11: '.31...132...', 12: '.......32...', 13: '.......11...'}),
    'ң': ('н', 8, {11: '.3...231....', 12: '......31....', 13: '......1.....'}),
    'Ү': ('Y', 8, {}),
    'Ұ': ('Y', 8, {8: '.2333332....', 9: '..1321......'}),
    'Һ': ('h', 9, {2: '.11.........', 3: '.31.........', 4: '.31.........', 5: '.31.111.....', 6: '.3233332....', 7: '.332..132...', 8: '.31....31...', 9: '.31....31...', 10: '.31....31...', 11: '.31....31...'}),
    'һ': ('h', 8, {}),
    'Ә': ('О', 10, {2: '...1221.....', 3: '..332233....', 4: '.12...131...', 5: '.......32...', 6: '.1111111320.'.replace('0', '.'), 7: '.3333333330.'.replace('0', '.'), 8: '.32.....31..', 9: '.23....131..', 10: '..321.133...', 11: '...13332....'}),
    'ә': ('е', 8, {5: '..2321......', 6: '.231132.....', 7: '......31....', 8: '.3333333....', 9: '.31...31....', 10: '.232.132....', 11: '..23331.....'}),
    'Ө': ('О', 10, {6: '.321111132..', 7: '.333333333..'}),
    'ө': ('о', 8, {8: '1333333.....'}),
}
SMALL['ү'] = ('v', 7, {5: '21...21.....', 6: '13..131.....', 7: '.31.22......', 8: '.22.31......', 9: '.1323.......', 10: '..331.......', 11: '..23........', 12: '..22........', 13: '..22........', 14: '..11........'})
SMALL['ұ'] = ('v', 7, {**SMALL['ү'][2], 11: '.12321......', 12: '.12321......', 13: '..22........', 14: '..11........'})
LARGE = {
    'Ғ': ('Г', 9, {8: '1331111.......', 9: '3333333.......'}),
    'ғ': ('г', 8, {9: '1321111.......', 10: '233332........'}),
    'Қ': ('К', 11, {12: '.23...1321....', 13: '.23....2332...', 14: '.........32...', 15: '.........21...'}),
    'қ': ('к', 9, {12: '.31..321......', 13: '.31..1332.....', 14: '.......31.....', 15: '.......1......'}),
    'Ң': ('Н', 11, {13: '.23....1332...', 14: '.........32...', 15: '.........21...'}),
    'ң': ('н', 9, {13: '.31...332.....', 14: '.......31.....', 15: '.......1......'}),
    'Ү': ('Y', 9, {}),
    'Ұ': ('Y', 9, {10: '.23333332.....', 11: '..111311......'}),
    'Һ': ('h', 10, {3: '.23...........', 4: '.23...........', 5: '.23...........', 6: '.23..11.......', 7: '.23233332.....', 8: '.2331..132....', 9: '.231....23....', 10: '.23.....23....', 11: '.23.....23....', 12: '.23.....23....', 13: '.23.....23....'}),
    'һ': ('h', 9, {}),
    'Ә': ('О', 11, {2: '....111.......', 3: '..1333331.....', 4: '..331..133....', 5: '..1.....132...', 6: '.........23...', 7: '.1111111131...', 8: '.3333333331...', 9: '.32.....131...', 10: '.231....132...', 11: '..32....23....', 12: '..2331.332....', 13: '...123331.....'}),
    'ә': ('е', 8, {6: '..23331.......', 7: '.231.132......', 8: '......32......', 9: '.1111113......', 10: '.3333333......', 11: '.32...131.....'.replace('131.', '13..'), 12: '.232.132......', 13: '..23331.......'}),
    'Ө': ('О', 11, {7: '.321111131....'.replace('1131.', '1113.'), 8: '13333333331...'}),
    'ө': ('о', 9, {9: '13211123......', 10: '13333333......'}),
}
LARGE['ү'] = ('v', 8, {6: '23....13......', 7: '131...22......', 8: '.32..131......', 9: '.23..32.......', 10: '.131.31.......', 11: '..3223........', 12: '..1331........', 13: '...32.........', 14: '...32.........', 15: '...32.........', 16: '...21.........'})
LARGE['ұ'] = ('v', 8, {**LARGE['ү'][2], 13: '.123321.......', 14: '.112311.......', 15: '...32.........', 16: '...21.........'})


class Font:
    def __init__(self, path):
        self.path = path; d = self.data = path.read_bytes(); self.head = d[:0x10]; at = struct.unpack_from('<H', d, 0xC)[0]
        self.maps = []
        while at < len(d):
            kind, size = struct.unpack_from('<4sI', d, at)
            body = d[at + 8:at + size]
            if kind == b'FNIF': self.info = body
            elif kind == b'PLGC':
                self.cell = body[:8]; self.w, self.h, self.size = struct.unpack_from('<BBH', body); self.bits = body[6]; n = (size - 16) // self.size
                self.tiles = [body[8 + i * self.size:8 + (i + 1) * self.size] for i in range(n)]
            elif kind == b'HDWC':
                a, b, more = struct.unpack_from('<HHI', body); assert a == 0 and b == n - 1 and not more
                self.widths = [body[8 + 3 * i:11 + 3 * i] for i in range(n)]; self.tail = body[8 + 3 * n + -(3 * n) % 4:]   # some bytes nobody reads
            elif kind == b'PAMC':
                a, b, t, zero, _ = struct.unpack_from('<HHHHI', body); rest = body[12:]
                if t == 0: self.maps.append((a, b, t, {a + i: struct.unpack_from('<H', rest)[0] + i for i in range(b - a + 1)}))
                elif t == 1: self.maps.append((a, b, t, {a + i: struct.unpack_from('<H', rest, 2 * i)[0] for i in range(b - a + 1)}))
                else: self.maps.append((a, b, t, dict(struct.unpack_from('<HH', rest, 2 + 4 * i) for i in range(struct.unpack_from('<H', rest)[0]))))
            else: raise SystemExit(f'{path}: unknown part {kind}')
            at += size
        assert self.bits == 2
        self.of = [None] * n
        for *_, m in self.maps:
            for c, t in m.items():
                if t != 0xFFFF: self.of[t] = c

    def dots(self, tile):
        v = int.from_bytes(self.tiles[tile], 'big'); top = self.size * 8 - 2
        return [[v >> top - 2 * (y * self.w + x) & 3 for x in range(self.w)] for y in range(self.h)]

    def packed(self, rows):
        v = 0
        for r in rows:
            for x in r: v = v << 2 | x
        return (v << self.size * 8 - 2 * self.w * self.h).to_bytes(self.size, 'big')

    def ordered(self): return None not in self.of and all(a < b for a, b in zip(self.of, self.of[1:]))

    def add(self, letters):
        place = {c: i for i, c in enumerate(self.of)}; new = {}
        for c, (base, width, rows) in letters.items():
            g = self.dots(place[ord(base)])
            for y, r in rows.items():
                assert len(r) == self.w, (self.path.name, c, y, len(r))
                g[y] = [0 if x == '.' else int(x) for x in r]
            assert not any(any(r[width:]) for r in g), (self.path.name, c, 'wider than its width')
            new[ord(c)] = (self.packed(g), bytes((0, width, width)))
        everyone = sorted([(c, self.tiles[i], self.widths[i]) for i, c in enumerate(self.of)] + [(c, *v) for c, v in new.items()])
        at = {c: i for i, (c, *_) in enumerate(everyone)}
        self.tiles = [t for _, t, _ in everyone]; self.widths = [w for *_, w in everyone]
        assert sum(m[2] == 2 for m in self.maps) == 1
        self.maps = [(a, b, t, {c: at[c] if g != 0xFFFF else g for c, g in (sorted([*m.items(), *((c, 0) for c in new)]) if t == 2 else m.items())}) for a, b, t, m in self.maps]
        self.of = [c for c, *_ in everyone]

    def bytes(self):
        def part(kind, body):
            body += b'\0' * (-len(body) % 4); return struct.pack('<4sI', kind, len(body) + 8) + body
        glyphs = part(b'PLGC', self.cell + b''.join(self.tiles)); widths = part(b'HDWC', struct.pack('<HHI', 0, len(self.widths) - 1, 0) + b''.join(self.widths) + bytes(-3 * len(self.widths) % 4) + self.tail)
        at = 0x10 + 8 + len(self.info); info = self.info[:8] + struct.pack('<III', at + 8, at + len(glyphs) + 8, at + len(glyphs) + len(widths) + 8) + self.info[20:]
        out = part(b'FNIF', info) + glyphs + widths; at = 0x10 + len(out)
        for i, (a, b, t, m) in enumerate(self.maps):
            rest = struct.pack('<H', m[a]) if t == 0 else struct.pack(f'<{len(m)}H', *m.values()) if t == 1 else struct.pack('<H', len(m)) + b''.join(struct.pack('<HH', *p) for p in m.items())
            size = 20 + len(rest) + -len(rest) % 4; last = i == len(self.maps) - 1
            out += part(b'PAMC', struct.pack('<HHHHI', a, b, t, 0, 0 if last else at + size + 8) + rest); at += size
        return self.head[:8] + struct.pack('<I', 0x10 + len(out)) + self.head[12:] + out


def main():
    bad = 0
    for name, letters in (('small', SMALL), ('large', LARGE)):
        f = Font(FONTS / f'{name}.nftr'); assert f.bytes() == f.data, f'{name}: read and written again it is another file'
        missing = [c for c in letters if ord(c) not in f.of]
        if '--check' in sys.argv:
            if missing or not f.ordered(): bad = 1; print(f'{name}: ' + ('missing ' + ' '.join(missing) if missing else 'not in the order of the characters'))
        elif missing:
            assert len(missing) == len(letters); f.add(letters); assert f.ordered(); f.path.write_bytes(f.bytes()); print(f'{name}: {len(letters)} letters, {len(f.of)} in all, {len(f.bytes())} bytes')
        else: print(f'{name}: has them')
    return bad

if __name__ == '__main__': sys.exit(main())
