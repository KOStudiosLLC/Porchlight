#!/usr/bin/env python3
"""make_update.py <kit> <official, unpacked> <number> <news.txt> <new folder> [whatsnew.txt] [--key PUBLIC FOLDER]      makes  porchlight-<version>.update, version.lst (for Setup and the card) and latest
Signed with the TEST key, which no release may know; with --key: a release. Its first 960 bytes go to FOLDER/head.bin; once their signature lies beside it (head.sig, 64 bytes, by yubikey.py sign or openssl), the same call makes the files. Stops if one byte that is not ours would go into the update. core/porchPack.h says what the files are."""
import hashlib, json, struct, sys
from pathlib import Path
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
H = Path(__file__).resolve().parent; R = H / 'installer'; sys.path[:0] = [str(H), str(R), str(H.parent / 'build')]; sys.dont_write_bytecode = True
import kit as K, make_kit as M, whatsnew
from model import programs, recipe, h16, bank_parts
CHUNK = 65536; OURS, FILL, ONLY, OFF = 0, 1, 2, 16
SEED = hashlib.sha256(b'Porchlight TEST key. Everybody may know it. Never in a release.').digest()
def test_key(): return Ed25519PrivateKey.from_private_bytes(SEED)
def test_public(): return test_key().public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)
# place in mark.bin -> file, for ever: only ever add at the end. 0 is version.lst
PLACES = ['_nds/TWiLightMenu/update/version.lst', '_nds/TWiLightMenu/dsimenu.srldr', '_nds/nds-bootstrap/home/guest.hgi', '_nds/nds-bootstrap-nightly.nds', '_nds/nds-bootstrap-release.nds', '_nds/TWiLightMenu/settings.srldr',
          '_nds/TWiLightMenu/manual.srldr', '_nds/TWiLightMenu/gameinfo/library.pack', '_nds/TWiLightMenu/gameinfo/library-credits.md', '_nds/TWiLightMenu/updates.srldr', '_nds/TWiLightMenu/gameinfo/versions.bin', '_nds/nds-bootstrap/home/homehop.bin',
          '_nds/nds-bootstrap/home/pieces.bin', '_nds/TWiLightMenu/main.srldr', '_nds/TWiLightMenu/gameinfo/groups.bin']
STARTER = 2         # the BOOT.NDS it needs at least: porchSwitch.h kVersion
assert len(PLACES) <= 31, 'a mark holds 31 files (porchSwitch.h kFiles)'
KIND = lambda p: 1 if p.endswith(('.srldr', '.nds')) else 2 if p.endswith('.hgi') else 0
def origin(f, n, have):
    """(official program, place in it, or None when Setup makes the piece) of a piece that is not ours."""
    name, _, k = n.partition('#'); key = name if name in f['add'] else next(x for x in f['add'] if n.startswith(x + '+'))
    program, inner, *some = f['add'][key]; d = have[program]
    if not inner: a, b = 0, len(d)
    elif inner[0] == '@': a, l = map(int, inner[1:].split('+')); b = a + l
    else: a, b = K.files_in(d)[inner]
    if k: x, y = bank_parts(d[a:b])[dict(some[0])[int(k)]]; a, b = a + x, a + y
    return program, a, b
def text(s, size):
    b = s.encode(); assert 0 <= len(b) < size, (size, s); return b.ljust(size, b'\0')
# An update never replaces BOOT.NDS, and BOOT.NDS hands its scene (lamp, string, moth) over to the menu under these two words: PORCH_WORD (porchPlace.h) and TOUCH_WORD (porchTouch.h) of the first public
# BOOT.NDS. A menu with others cuts the lamp to white in the middle ("DSi Porchlight intro", 25 Dec). They stay as they are for as long as that BOOT.NDS is out there.
SCENE = (b'PRC4', b'TUG1')
def scene(menu): return [w.decode() for w in SCENE if not any(menu[i:i + 4] == w for i in places(menu, w))]
def places(d, w):
    i = d.find(w)
    while i >= 0:
        if i % 4 == 0: yield i
        i = d.find(w, i + 1)
FOLDERS = {p.rsplit('/', 1)[0] for p in PLACES}
def whats_new(path, version): return whatsnew.look(whatsnew.check(path, version)) if path else b''      # what comes with a look, behind the data
def make(kit, official, number, news, out, key, test=1, history=None):
    if any(f['to'] == PLACES[0] for f in json.loads((Path(kit) / 'kit.json').read_text('utf-8'))['files']): sys.exit('make_update: this kit has its signed list already')
    k, have, made = programs(kit, official); officials = list(have); k['version'] = k['version'].removeprefix('desk only, ')      # REL's mark for a kit that never goes out; what is made here is signed with the test key anyway
    other = scene(made[PLACES[1]])
    if other and not test: sys.exit('make_update: this menu does not take over the scene of the BOOT.NDS that people have: %s not in it' % ', '.join(other))
    late = [f['to'] for f in k['files'] if f['to'] in PLACES[15:] and (Path(official) / f['to']).exists()]
    if late: sys.exit('make_update: an official file that the first release did not replace: nobody would have a copy of it: ' + ', '.join(late))
    if other: print('make_update: only for trials, the menu does not take over the scene of BOOT.NDS: %s not in it' % ', '.join(other))
    # what the menu that people have needs: it reads 300 places of the Manual to push its last writes onto the card (settle()), and makes no folder for a new file
    if len(made[PLACES[6]]) < 300 * 65536: sys.exit('make_update: the Manual is shorter than 300 pieces of 64 KB, no menu could hand this update over: %d bytes' % len(made[PLACES[6]]))
    strange = [f['to'] for f in k['files'] if f['to'] != K.BOOT and not f.get('take') and not f.get('changes') and f['to'].rsplit('/', 1)[0] not in FOLDERS]
    if strange: sys.exit('make_update: in a folder the first release does not have, it would need Porchlight Setup: ' + ', '.join(strange))
    if not test and PLACES[10] not in made: sys.exit('make_update: a release has the news of every version, and this kit has none: ' + PLACES[10])
    rows = []; files = []; data = bytearray(); at = {}; owned = {}
    for f in k['files']:
        if f.get('take') or f.get('changes') or f['to'] == K.BOOT: continue
        d = made[f['to']]; first = len(rows); own = []
        for n, a, b, whose in recipe(f, d):
            src = None
            if whose == 'card':
                p, x, y = origin(f, n, have); src = (officials.index(p), x) if have[p][x:y] == d[a:b] else None
            for c in range(a, b, CHUNK):
                x = d[c:min(c + CHUNK, b)]; s = h16(x)
                if whose == 'card': rows.append((s, len(x) | (OFF + src[0] if src else ONLY) << 24, src[1] + c - a if src else 0)); continue
                own.append(x)
                if len(set(x)) == 1 and len(x) >= 16: rows.append((s, len(x) | FILL << 24, x[0])); continue
                if s not in at: at[s] = len(data); data += x
                rows.append((s, len(x) | OURS << 24, at[s]))
        assert sum(r[1] & 0xffffff for r in rows[first:]) == len(d); owned[f['to']] = b''.join(own)
        files.append(struct.pack('<60sI32sIIBBH', text('/' + f['to'], 60), len(d), hashlib.sha256(d).digest(), first, len(rows) - first, PLACES.index(f['to']), KIND(f['to']), 0))
    for to, x in owned.items():
        if (M.add(to, have) and M.theirs(x, to, have)) or M.keys_in(x, have): sys.exit('make_update: bytes that are not ours would go into the update: ' + to)
    if M.keys_in(bytes(data), have): sys.exit("make_update: Nintendo's tables for game cards would go into the update")
    l = struct.pack('<8s4I', b'PORCHLS1', len(files), len(officials), len(rows), 0) + b''.join(struct.pack('<60sI32s', text('/' + n, 60), len(have[n]), hashlib.sha256(have[n]).digest()) for n in officials)
    l += b''.join(files) + b''.join(struct.pack('<16sII', *r) for r in rows)
    say = [x for x in Path(news).read_text('utf-8').splitlines() if x.strip()]; assert len(say) <= 3, 'three sentences at most'; assert all(len(x) <= 36 for x in say), 'a line of news has room for 216 dots, 36 letters: ' + max(say, key=len); say += [''] * (3 - len(say))
    h = struct.pack('<8s5IB3x16s48s32s', b'PORCHUP1', 1, number, STARTER, len(l), len(data), test, text(k['version'], 16), text(k['official']['name'], 48), hashlib.sha256(l).digest()) + b''.join(text(x, 128) for x in say)
    new = whats_new(history, k['version']); h += struct.pack('<I32s', len(new), hashlib.sha256(new).digest() if new else b'')
    h = h.ljust(960, b'\0'); h += key.sign(h); assert len(h) == 1024
    out = Path(out); out.mkdir(parents=True)
    for n, x in (('porchlight-%s.update' % k['version'], h + l + bytes(data) + new), ('version.lst', h + l), ('latest', h)): (out / n).write_bytes(x)
    print('%s: number %d, %d files, %d rows, list %d bytes, data %.2f MB; %d pieces only from a version that has them' % (k['version'], number, len(files), len(rows), len(l), len(data) / 1e6, sum(r[1] >> 24 == ONLY for r in rows)))
class Released:
    """A release: the head is signed by a YubiKey, in somebody's own Terminal window (yubikey.py sign). So this runs twice: the first time it leaves the head, the second time it finds the signature."""
    def __init__(self, public, folder):
        from cryptography.hazmat.primitives.serialization import load_pem_public_key
        self.key, self.folder = load_pem_public_key(Path(public).read_bytes()), Path(folder)
    def sign(self, head):
        from cryptography.exceptions import InvalidSignature
        p, s = self.folder / 'head.bin', self.folder / 'head.sig'
        if s.is_file():
            try: self.key.verify(s.read_bytes(), head); return s.read_bytes()
            except InvalidSignature: pass
        self.folder.mkdir(parents=True, exist_ok=True); p.write_bytes(head); sys.exit('make_update: to be signed now: %s' % p)
if __name__ == '__main__':
    a = sys.argv[1:]; own = None
    if len(a) > 3 and a[-3] == '--key': own = Released(a[-2], a[-1]); a = a[:-3]
    if len(a) not in (5, 6): sys.exit(__doc__)
    make(a[0], a[1], int(a[2]), a[3], a[4], own or test_key(), test=0 if own else 1, history=a[5] if len(a) > 5 else None)
