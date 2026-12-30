#!/usr/bin/env python3
"""whatsnew.py <history.txt> <version> <versions.bin>     the news of every version (core/porchNews.h says how they are written), checked, as the file that comes with an update and lies on the card.
From the same text check() gives make_update.py what goes with a look: the newest versions, whole ones, together 8 KB at most."""
import datetime, hashlib, struct, sys
from pathlib import Path
LOOK, VERSIONS, PIECE, ONE = 8192, 512, 150, 4095          # bytes with a look; versions in the table; signs in a piece; bytes of one version
def check(path, version):
    """[(name, date as 20261212, its text)], the newest first"""
    bad = lambda n, why: sys.exit('whatsnew: %s, line %d: %s' % (Path(path).name, n, why)); out = []; L = Path(path).read_text('utf-8').replace('\r\n', '\n').strip('\n').split('\n')
    for n, l in enumerate(L, 1):
        if not l.strip(): bad(n, 'is empty')
        if l != l.strip() or any(ord(c) < 32 or 126 < ord(c) < 160 for c in l): bad(n, 'a blank at an end, or a sign that is no letter')
        if l[0] == '#':
            w = l.split(' ')
            if len(w) != 3 or w[0] != '#' or not 0 < len(w[1].encode()) < 16: bad(n, 'not "# version 2026-12-12"')
            try: d = datetime.date.fromisoformat(w[2]); assert w[2] == d.isoformat()
            except (ValueError, AssertionError): bad(n, 'no date: ' + w[2])
            d = d.year * 10000 + d.month * 100 + d.day
            if any(w[1] == o[0] for o in out): bad(n, w[1] + ' is there twice')
            if out and len(out[-1][2]) < 2: bad(n, 'nothing is said about the version before it')
            if out and d > out[-1][1]: bad(n, 'older versions come later, this one has a later date')
            out.append((w[1], d, [l]))
        elif l[0] == '@': bad(n, 'other languages are for later')
        elif not out: bad(n, 'news before the first version')
        elif len(l) > PIECE: bad(n, '%d signs, %d is the most' % (len(l), PIECE))
        else: out[-1][2].append(l)
    if len(out[-1][2]) < 2: bad(len(L), 'nothing is said about it')
    if out[0][0] != version: bad(1, 'the newest is %s, this version is %s' % (out[0][0], version))
    out = [(a, d, ('\n'.join(t) + '\n').encode()) for a, d, t in out]
    if len(out) > VERSIONS or max(len(t) for _, _, t in out) > ONE: sys.exit('whatsnew: more than %d versions, or one of more than %d bytes' % (VERSIONS, ONE))
    return out
def look(all_):
    o = b''
    for _, _, t in all_:
        if len(o) + len(t) > LOOK: break
        o += t
    return o
def history(all_):
    at = 16 + 32 * len(all_); table = b''; text = b''
    for a, d, t in all_: table += struct.pack('<16s4I', a.encode(), d, at + len(text), len(t), int.from_bytes(hashlib.sha256(t).digest()[:4], 'little')); text += t
    return struct.pack('<4sIII', b'PVH1', len(all_), at, at + len(text)) + table + text
if __name__ == '__main__':
    if len(sys.argv) != 4: sys.exit(__doc__)
    a = check(sys.argv[1], sys.argv[2]); b = history(a); Path(sys.argv[3]).write_bytes(b); print('%d versions, %d bytes; with a look %d versions, %d bytes' % (len(a), len(b), look(a).count(b'\n# ') + 1, len(look(a))))
