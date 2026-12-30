#!/usr/bin/env python3
"""gameinfo/groups.bin: in which folder of "Genre" a game stands (the layout: navGroups.h).

    groups.py OUT/groups.bin                       the public file, from names.tsv and series.tsv beside this program
    groups.py OUT/groups.bin --codes MINE.tsv      a person's own: also "folder<TAB>game code" lines. Never part of a download.

names.tsv: folder, the keys of all names of a game (NavFacts::titleKey, eight hex digits), its English name. The names and keys are
those of gameinfo/library.pack (Wikidata, CC0); the folder is our own sorting. A name without a line is in "Other games"."""
import argparse, re, struct, sys
from pathlib import Path
HERE = Path(__file__).resolve().parent
FOLDERS = ['Action & Shooters', 'Action RPGs', 'Arcade & Racing', 'Brain & Puzzle', 'Cozy & Life', 'Dungeon Crawlers', 'Kids & Movies', 'Long RPGs',
           'Mario & Kirby', 'Monsters & Cards', 'Music & Art', 'Mystery & Stories', 'Pokemon', 'Tactics & Strategy', 'Zelda & Adventure']

def fnv(data, h=2166136261):
    for b in data: h = (h ^ b) * 16777619 & 0xFFFFFFFF
    return h
def lines(path):
    for n, l in enumerate(path.read_text('utf-8').splitlines(), 1):
        if l.strip() and l[0] != '#':
            f = l.split('\t')
            if f[0] not in FOLDERS: sys.exit(f'{path.name}:{n}: no such folder: {f[0]}')
            yield n, FOLDERS.index(f[0]), f[1:]
def put(to, key, group, where):
    if to.setdefault(key, group) != group: sys.exit(f'{where}: stands in two folders')

def make(names, series, codes=None):
    parts = [{}, {}, {}]
    for n, g, f in lines(codes) if codes else ():
        if not re.fullmatch('[A-Z0-9]{3,4}', f[0]): sys.exit(f'{codes.name}:{n}: no game code: {f[0]}')
        parts[0].setdefault(int.from_bytes(f[0][:3].encode(), 'big') << 8, g)
    for n, g, f in lines(names):
        for k in f[0].split(): put(parts[1], int(k, 16), g, f'names.tsv:{n}')
    for n, g, f in lines(series):
        for s in f[0].split(';'):
            w = s.split()
            if not 1 <= len(w) <= 4 or not re.fullmatch('[a-z0-9 ]+', ' '.join(w)): sys.exit(f'series.tsv:{n}: {s!r}')
            put(parts[2], fnv(b'~' + ' '.join(w).encode()), g, f'series.tsv:{n}: {s!r}')
    rows = [sorted((k, g) for k, g in p.items() if k) for p in parts]
    body = b''.join(struct.pack('<I', k) for r in rows for k, _ in r) + bytes(g for r in rows for _, g in r)
    return b'TWGROUP1' + struct.pack('<4I', *map(len, rows), fnv(body)) + body

if __name__ == '__main__':
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('out', type=Path); a.add_argument('--codes', type=Path); o = a.parse_args()
    data = make(HERE / 'names.tsv', HERE / 'series.tsv', o.codes)
    o.out.write_bytes(data)
    c, n, s, _ = struct.unpack_from('<4I', data, 8); print(f'groups.bin: {n} names, {s} series, {c} codes, {len(data)} bytes')
