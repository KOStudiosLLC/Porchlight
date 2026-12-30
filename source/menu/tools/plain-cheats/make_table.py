#!/usr/bin/env python3
"""make_table.py USRCHEAT.dat [OUT.bin]      nitro:/plaincheats.bin from cheats.tsv: where each plain cheat's code stands in the list of its game
make_table.py --words                        the words for the language files: PC_<key> = English

cheats.tsv, one plain cheat a line, by hand:
  code, headers   the game's number, and the number(s) its list is found by (the sum of the file's first 512 bytes). More than one only when
                  every place the code touches was compared in both files and is the same.
  key, words      the words of the language files are PC_<key>; the English ones stand in the table (43 bytes at most)
  name, number    the code in the list, by name and by its place in it (from 0, folders not counted); both must agree
  stays           what is still there when it is off again
  seen            empty: only read. Otherwise when and where it was seen AT WORK in the game. The menu offers only those.
stay-out.tsv: codes seen to do harm. A line of cheats.tsv that names one of them stops the build, whatever its number or name.
The table holds places and sums, no code. Exit 2 with the line when anything does not agree."""
import struct, sys
from hashlib import sha256
from pathlib import Path
HERE = Path(__file__).resolve().parent; ROW = struct.Struct('<16s44sIIIHH')
def stop(t): print('make_table: ' + t, file=sys.stderr); sys.exit(2)
def lines(name):
    l = [x.split('\t') for x in (HERE / name).read_text(encoding='utf-8').splitlines() if x and x[0] != '#']; return [dict(zip(l[0], x + [''] * (len(l[0]) - len(x)))) for x in l[1:]]
def lists(b):
    """{(number, sum): (start, end)}, the first of each: the one the menu takes"""
    if b[:12] != b'R4 CheatCode': stop('not a cheat file')
    at = 0x100; e = []
    while struct.unpack_from('<I', b, at + 8)[0]: e.append((b[at:at + 4].decode('latin1'), '%08X' % struct.unpack_from('<I', b, at + 4)[0], struct.unpack_from('<I', b, at + 8)[0])); at += 16
    out = {}
    for (c, s, a), end in zip(e, [x[2] for x in e[1:]] + [len(b)]): out.setdefault((c, s), (a, end))
    return out
def entries(r):
    """one list -> [(place, folder when only one of it may be on or 0, name, words of code)]"""
    word = lambda p: struct.unpack_from('<I', r, p)[0]; al = lambda p: (p + 3) & ~3; past = lambda p: al(r.index(0, r.index(0, p + 4) + 1) + 1)
    q = al(r.index(0) + 1); n = word(q) & 0x0fffffff; q += 36; seen = 0; out = []
    while seen < n:
        k, only = 1, 0
        if word(q) >> 28 & 1: only = q if word(q) >> 24 == 0x11 else 0; k = word(q) & 0xffffff; seen += 1; q = past(q)
        for _ in range(k):
            d = past(q); m = word(d); assert d + 4 + m * 4 == q + 4 + (word(q) & 0xffffff) * 4; out.append((q, only, r[q + 4:r.index(0, q + 4)].decode('latin1'), struct.unpack_from('<%dI' % m, r, d + 4))); seen += 1; q += ((word(q) & 0xffffff) + 1) * 4
    return out
def fnv(b):
    s = 2166136261
    for x in b: s = (s ^ x) * 16777619 & 0xffffffff
    return s
def table(b, rows, out):
    where = lists(b); harm = {(o['code'], o['words of code']) for o in out}; games = []; data = []; seen = {}
    for w in rows:
        for h in w['headers'].split(','):
            me = '%s %s "%s"' % (w['code'], h, w['words'])
            if (w['code'], h) not in where: stop(me + ': the cheat file has no list for it')
            a, z = where[w['code'], h]; r = b[a:z]; e = entries(r); q, only, name, words = e[int(w['number'])]
            if name != w['name']: stop(me + ': no. %s is "%s"' % (w['number'], name))
            if (w['code'], ' '.join('%08X' % x for x in words)) in harm: stop(me + ': stands in stay-out.tsv')
            key, text = w['key'].encode(), w['words'].encode()
            if not 0 < len(key) < 16 or not 0 < len(text) < 44: stop(me + ': key or words too long')
            end = q + 4 + (struct.unpack_from('<I', r, q)[0] & 0xffffff) * 4
            if seen.setdefault(w['key'], w['words']) != w['words']: stop(me + ': the key %s has other words elsewhere' % w['key'])
            if not games or games[-1][:2] != [w['code'], h]:
                if [w['code'], h] in [g[:2] for g in games]:
                    g = next(g for g in games if g[:2] == [w['code'], h])
                else: g = [w['code'], h, []]; games.append(g)
            else: g = games[-1]
            g[2].append(ROW.pack(key, text, q, only, fnv(r[q + 4:end]), len(words), bool(w['seen'])))
    body = []; index = b''
    for c, h, rs in games:
        if len(rs) > 8 or len(set(rs)) != len(rs): stop('%s %s: more than 8, or one twice' % (c, h))
        index += c.encode() + struct.pack('<IHH', int(h, 16), len(body), len(rs)); body += rs
    return b'PLCH' + struct.pack('<4H', 1, len(games), len(body), ROW.size) + index + b''.join(body), len(games), len(body)
if __name__ == '__main__':
    rows = lines('cheats.tsv')
    if sys.argv[1:] == ['--words']:
        for k, w in dict((r['key'], r['words']) for r in rows).items(): print('PC_%s = %s' % (k, w))
        sys.exit()
    if len(sys.argv) not in (2, 3): sys.exit(__doc__)
    t, n, m = table(Path(sys.argv[1]).read_bytes(), rows, lines('stay-out.tsv')); f = Path(sys.argv[2]) if len(sys.argv) > 2 else HERE.parents[1] / 'romsel_dsimenutheme/nitrofiles/plaincheats.bin'
    f.write_bytes(t); s = sum(bool(r['seen']) for r in rows); print('%s: %d bytes, %s\n%d plain cheats of %d games (%d headers), %d of them seen at work' % (f.name, len(t), sha256(t).hexdigest()[:16], len(rows), len({r['code'] for r in rows}), n, s))
