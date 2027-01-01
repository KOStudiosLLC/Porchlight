#!/usr/bin/env python3
"""model.py <old kit> <new kit> <official, unpacked>     (desk only; a model of what the DSi has to do)
Makes an update out of the NEW kit alone, then puts the new files together from nothing but that update and the OLD finished files of a card.
Shows what has to be fetched, and stops if one byte differs from what Setup would have made, or if the update holds bytes that are not ours."""
import hashlib, struct, sys
from pathlib import Path
R = Path(__file__).resolve().parent / 'installer'; sys.path.insert(0, str(R)); sys.dont_write_bytecode = True
import kit as K, make_kit as M
CHUNK = 65536
h16 = lambda b: hashlib.sha256(b).digest()[:16]
def programs(kitdir, official):
    k = K.read_kit(kitdir); have = {n: (Path(official) / n).read_bytes() for n in k['official']['programs']}
    for n, s in k['official']['programs'].items(): assert K.sha(have[n]) == s, n
    out = {}
    for f in k['files']:
        if f.get('take'): out[f['to']] = have[f['take']]; continue
        d = (Path(kitdir) / 'files' / f['from']).read_bytes(); more = {}
        for path, (p, inner, *some) in (f.get('add') or {}).items():
            x = K.piece(have[p], inner)
            if path.endswith('/rename.nftr'): x = K.rename_font(x)
            more[path] = K.mixed(d, path, x, some[0]) if some else x
        if more: d = K.with_files(d, K.filled(d, more))
        assert K.sha(d) == f['made'], f['to']; out[f['to']] = d
    return k, have, out
def regions(d):
    """{name: (from, to)}: the files a program carries, and its own parts under names of their own."""
    r = dict(K.files_in(d)); num = lambda at: struct.unpack_from('<I', d, at)[0]
    for n, a, s in (('*arm9', 0x20, 0x2c), ('*arm7', 0x30, 0x3c), ('*arm9i', 0x1c0, 0x1cc), ('*arm7i', 0x1d0, 0x1dc)):
        if n[-1] == 'i' and not d[0x12] & 2: continue
        if num(s): r[n] = (num(a), num(a) + num(s))
    return r
def is_program(d): return len(d) > 0x200 and struct.unpack_from('<H', d, 0x15e)[0] == K.crc16(d[:0x15e])
def bank_parts(d):
    n = struct.unpack_from('<H', d)[0]; at = struct.unpack_from('<%dI' % n, d, 12); return [(a, a + 8 + struct.unpack_from('<I', d, a)[0]) for a in at]
def sub(d, name):
    """(from, to) of "inner", "inner#k" (sound k of a bank) or "inner@place+length" (counted from its end) in a program."""
    inner, _, k = name.partition('#')
    if k: a, b = regions(d)[inner]; x, y = bank_parts(d[a:b])[int(k)]; return a + x, a + y
    inner, _, p = name.partition('@')
    a, b = regions(d)[inner]
    if p: place, n = map(int, p.split('+')); return b - place, b - place + n
    return a, b
def recipe(f, d):
    """The finished file as a row of (name, from, to, whose). whose: 'card' = not ours, only ever from the card."""
    if not is_program(d): return [('*whole', 0, len(d), 'ours')]
    r = regions(d); add = f.get('add') or {}; cuts = []
    for n, (a, b) in r.items():
        if a == b: continue
        mine = add.get(n); holes = [x for x in add if x.startswith(n + '@')]
        if mine and len(mine) > 2:
            theirs = {i for i, _ in mine[2]}; at = a
            for i, (x, y) in enumerate(bank_parts(d[a:b])):
                if i in theirs:
                    if a + x > at: cuts.append((n + '%%head%d' % at, at, a + x, 'ours'))
                    cuts.append(('%s#%d' % (n, i), a + x, a + y, 'card')); at = a + y
            if b > at: cuts.append((n + '%%tail', at, b, 'ours'))
        elif mine: cuts.append((n, a, b, 'card'))
        elif holes:
            at = a
            for h in sorted(holes, key=lambda x: -int(x.split('@')[1])):
                place = int(h.split('@')[1]); size = 4168; x = b - place
                if x > at: cuts.append((n + '%%%d' % at, at, x, 'ours'))
                cuts.append(('%s@%d+%d' % (n, place, size), x, x + size, 'card')); at = x + size
            if b > at: cuts.append((n + '%%end', at, b, 'ours'))
        else: cuts.append((n, a, b, 'ours'))
    cuts.sort(key=lambda c: (c[1], c[2])); out = []; at = 0
    for c in cuts:
        if c[1] < at: raise SystemExit('parts lie over each other: %s' % c[0])
        if c[1] > at: out.append(('*gap', at, c[1], 'ours'))
        out.append(c); at = c[2]
    if at < len(d): out.append(('*gap', at, len(d), 'ours'))
    return out
def from_live(live, n, want):
    try: x, y = sub(live, n)
    except (KeyError, IndexError, ValueError): return None
    return live[x:y] if h16(live[x:y]) == h16(want) else None
def official_piece(f, n, have, want):
    """The same piece out of the official program it came from (setup/kept/ on the card)."""
    name, _, k = n.partition('#'); key = name if name in f['add'] else next((x for x in f['add'] if n.startswith(x + '+')), None)
    program, inner, *some = f['add'][key]; x = K.piece(have[program], inner)
    if name.endswith('/rename.nftr'): x = K.rename_font(x)
    if k: x = K.samples(x)[dict(some[0])[int(k)]]
    return x if h16(x) == h16(want) else None
def main():
    old, new, official = sys.argv[1:4]
    ko, _, was = programs(old, official); kn, have, want = programs(new, official)
    if ko['official']['programs'] != {n: s for n, s in kn['official']['programs'].items() if n in ko['official']['programs']}: raise SystemExit('another official version: Setup on a computer')
    total = whole = rows = 0; blobs = []; done = {}
    for f in kn['files']:
        to = f['to']; d = want[to]; live = was.get(to)
        if live is None: print('  new file', to)
        if live == d: print('%-46s %9d  same' % (to, len(d))); continue
        if f.get('take'): print('%-46s from the official file on the card' % to); continue
        if K.sha(d) in done: print('%-46s %9d  the same file as %s: copied on the card' % (to, len(d), done[K.sha(d)])); continue
        if to == K.BOOT or f.get('changes'): print('%-46s never this way' % to); continue
        done[K.sha(d)] = to; kept = []
        r = recipe(f, d); lr = regions(live) if live and is_program(live) else {'*whole': (0, len(live))} if live else {}
        out = bytearray(); fetch = 0; blob = b''; fromcard = 0
        for n, a, b, whose in r:
            if whose == 'card':
                got = from_live(live, n, d[a:b])
                if got is None:                                           # the old version did not have it: the person's own official file, kept on the card by Setup
                    got = official_piece(f, n, have, d[a:b]); kept.append(n)
                if got is None: raise SystemExit('%s: "%s" is nowhere on this card: Setup on a computer' % (to, n))
                out += got; fromcard += b - a; rows += 1; continue
            l = lr.get(n)
            for c in range(a, b, CHUNK):
                e = min(c + CHUNK, b); rows += 1
                if set(d[c:e]) == {255}: out += b'\xff' * (e - c); continue
                if l and l[0] + (e - a) <= l[1] and h16(live[l[0] + c - a:l[0] + e - a]) == h16(d[c:e]): out += live[l[0] + c - a:l[0] + e - a]
                else: out += d[c:e]; fetch += e - c; blob += d[c:e]
        assert hashlib.sha256(out).hexdigest() == f['made'], to
        ours = sum(b - a for _, a, b, w in r if w == 'ours'); whole += ours; total += fetch; blobs.append((to, b''.join(d[a:b] for _, a, b, w in r if w == 'ours')))
        print('%-46s %9d  put together right; not ours, from the card %8d; ours %8d; to fetch %8d' % (to, len(d), fromcard, ours, fetch) + ('; from the kept official files: ' + ', '.join(kept) if kept else ''))
    for to, x in blobs:
        left = M.theirs(x, to, have) if M.add(to, have) else []
        if left or M.keys_in(x, have): raise SystemExit('the update holds bytes that are not ours: %s %s' % (to, left[:5]))
    print('to fetch %.2f MB (every byte of ours in the changed files: %.2f MB), %d rows; nothing in it that is not ours' % (total / 1e6, whole / 1e6, rows))
if __name__ == "__main__": main()
