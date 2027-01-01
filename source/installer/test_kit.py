#!/usr/bin/env python3
"""test_kit.py <official TWiLight Menu++, unpacked> <built _nds folder>: puts Porchlight on made-up cards (folders) and takes it off, cut off at every single write.
The built folder may be an ordinary build, whose other people's files are taken out of a copy of it first, or a release build that never held them. Everything happens in a new temporary folder that goes away with it."""
import json, os, shutil, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import card as C, kit as K, make_kit as M
REAL = dict(K.PAUSED); K.PAUSED = {n: 4096 for n in REAL}                # small ones, but for the one check of their lengths
official, built = Path(sys.argv[1]), Path(sys.argv[2]); KEEP = tempfile.TemporaryDirectory(prefix='porchlight-'); T = Path(KEEP.name); said = []; say = said.append; n = 0
def ok(c, text):
    global n
    if not c: sys.exit('FAIL: ' + text)
    n += 1; print('ok  ', text)
def tree(d): return {p.relative_to(d).as_posix(): K.sum_of(p) for p in sorted(Path(d).rglob('*')) if p.is_file()}
def fails(f, *words):
    try: f()
    except C.Fail as e: return all(w in str(e) for w in words) or print('   said:', e)
    return False
def fresh(name, like=None):
    d = T / name
    if like: shutil.copytree(like, d, copy_function=os.link)              # links: quick, and every change of ours is a new file
    else: d.mkdir()
    return d
# --- the kit, from a build with the other people's files taken out
src = T / 'built'; shutil.copytree(built, src); have = {x: (official / x).read_bytes() for x in M.SOURCES}; before = {}
for to in (M.TITLE, M.T + 'dsimenu.srldr', M.T + 'settings.srldr', M.T + 'manual.srldr', '_nds/nds-bootstrap-nightly.nds'):
    p = src / to[5:]; d = p.read_bytes(); before[to] = d; p.write_bytes(M.without(d, to, have))
for x in ('library.pack', 'library-credits.md'): (src / 'TWiLightMenu/gameinfo').mkdir(exist_ok=True); (src / 'TWiLightMenu/gameinfo' / x).write_bytes(b'facts ' + x.encode())
boot = K.at(built.parent, K.BOOT)
if boot: shutil.copy(boot, T / K.BOOT)                                    # a build with the new start
M.make(src, official, T / 'kit', '1.0'); k1 = T / 'kit'
for to, d in before.items():
    f = next(x for x in json.loads((k1 / 'kit.json').read_text())['files'] if x['to'] == to); a = K.with_files((k1 / 'files' / f['from']).read_bytes(), {})
ok(True, 'a kit is made; no program in it carries a file on the list of other people\'s files')
# --- plain card
plain = fresh('plain'); shutil.copytree(official, plain, dirs_exist_ok=True)
mine = {'roms/nds/Game One.nds': b'game', 'roms/nds/saves/Game One.sav': b'save', '_nds/TWiLightMenu/settings.ini': b'[SRLOADER]\nTHEME = 0\nBOOTSTRAP_FILE = 0\n', 'DCIM/100/HNI_0001.JPG': b'photo'}
for x, d in mine.items(): (plain / x).parent.mkdir(parents=True, exist_ok=True); (plain / x).write_bytes(d)
start = tree(plain); r = K.look(plain, k1); ok(r['state'] == 'twilight' and not r['problems'] and r['needed'] > 1e6, 'a card with TWiLight Menu++ is ready; needs %.0f MB' % (r['needed'] / 1e6))
one = fresh('one', plain); K.install(one, k1, say); r = K.look(one, k1); ok(r['state'] == 'ours' and r['version'] == '1.0' and r['needed'] == 0 and not r['problems'] + r['notes'], 'put on')
for name in ('guest.hgi', 'homehop.bin', 'pieces.bin'):
    ok((one / M.HOME / name).read_bytes() == (src / M.HOME[5:] / name).read_bytes(), 'Home installed intact: ' + name)
for to, old in before.items():
    d = (one / to).read_bytes(); a, b = K.files_in(d), K.files_in(old); extra = set(a) - set(b)
    diff = [x for x in b if x in a and d[slice(*a[x])] != old[slice(*b[x])]]
    want = {x.split('@')[0] for x in M.add(to, have, b)}                   # name@place: the room in a file of ours that is filled
    if M.clean(old, to, have): ok(set(b) <= set(a) and extra | set(diff) <= want <= set(a), '%s: %d files inside, ours as built and every official one added' % (to, len(a)))
    else: ok(set(b) <= set(a) and extra <= {'keys/1.bin', 'keys/2.bin'} and diff in ([], ['apfix.pck'], ['ESRB.ini']), '%s: %d files inside, as in the ordinary build%s' % (to, len(a), ' but for the older ' + diff[0] if diff else ''))
ok((one / '_nds/nds-bootstrap-release.nds').read_bytes() == (one / '_nds/nds-bootstrap-nightly.nds').read_bytes(), 'our loader starts whichever the Settings say')
ok(all((one / x).read_bytes() == d for x, d in mine.items()), 'games, saves, photos and settings are untouched')
was = tree(one); K.install(one, k1, say); ok(tree(one) == was, 'put on twice: nothing changes')
ok(K.undo(one, say) == [] and tree(one) == start, 'taken off: every file on the card is as before, none added'); ok(fails(lambda: K.undo(one, say), 'not on this card'), 'taken off twice: says so')
# --- a card that was never started
S = K.SETTINGS; never = fresh('never', plain); (never / S).unlink(); clean = tree(never); K.install(never, k1, say)
ok((never / S).read_bytes() == K.FIRST, 'never started: the first questions are answered'); K.undo(never, say); ok(tree(never) == clean, 'never started, taken off: no settings are left behind')
K.install(never, k1, say); C.write(never, S, K.FIRST + b'THEME = 0\n'); K.undo(never, say); ok((never / S).read_bytes() == K.FIRST + b'THEME = 0\n', 'settings changed since then stay when it is taken off')
# --- the start's own files
if boot:
    X = M.T + 'extras/'; a = fresh('start', plain); K.install(a, k1, say); ok((a / X / 'boot-title.nds').read_bytes() == (official / K.BOOT).read_bytes() and (a / K.BOOT).read_bytes() == boot.read_bytes() and (a / X / 'start.bin').stat().st_size == 8192, 'the new start is there, the official one beside it')
    used = bytearray((a / X / 'start.bin').read_bytes()); used[4096 + 9] = 2; used[4096 + 13] = 253; C.write(a, X + 'start.bin', bytes(used)); r = K.look(a, k1); ok(r['state'] == 'ours' and r['needed'] == 0 and not r['notes'], 'the mark that the menu writes at each start is no change')
    x = fresh('start-off', a); ok(K.undo(x, say) == [] and tree(x) == start, 'started since, taken off: as before, the mark goes too')
    y = fresh('start-new', plain); K.install(y, k1, say); K.install(a, k1, say); ok(tree(a) == tree(y), 'started since, put on again: a new mark'); ok(K.undo(a, say) == [] and tree(a) == start, 'and taken off')
    a = fresh('start-kept', plain); C.write(a, X + 'start.bin', b'somebody else'); w1 = tree(a); K.install(a, k1, say); C.write(a, X + 'start.bin', bytes(used)); K.install(a, k1, say); ok(K.undo(a, say) == [] and tree(a) == w1, 'a file of that name from before us comes back')
# --- the loader's work files
import tarfile; g = fresh('work', plain); C.write(g, K.PHOTOS, b'an old, short one'); C.write(g, K.CACHE + '/abcd-1234.bin', b'x'); w0 = tree(g); K.install(g, k1, say)
ok(all((one2 := g / n).stat().st_size == s for n, s in K.WORK.items() if n != K.PHOTOS) and (g / K.PHOTOS).read_bytes() == b'an old, short one', 'the work files are there; one that was there before is not touched')
C.write(g, '_nds/pagefile.sys', b'\1' * K.WORK['_nds/pagefile.sys']); ok(K.look(g, k1)['state'] == 'ours' and K.undo(g, say) == [] and tree(g) == w0, 'taken off after playing: ours go, what was there stays')
g = fresh('photos', plain); K.install(g, k1, say); names = tarfile.open(g / K.PHOTOS, ignore_zeros=True).getnames(); d = bytearray((g / K.PHOTOS).read_bytes()); d[0x200] = 66; C.write(g, K.PHOTOS, bytes(d)); left = K.undo(g, say)
ok(len(names) == 50 and len(left) == 1 and 'pictures' in left[0] and (g / K.PHOTOS).read_bytes() == bytes(d), 'the box for pictures opens as 50 of them; with a picture in it, it stays')
# --- the places for paused games
g = fresh('places', plain); K.PAUSED = dict(REAL); K.install(g, k1, say); K.PAUSED = {n: 4096 for n in REAL}; H = K.HOME
ok(len(REAL) == 14 and all((g / n).stat().st_size == s and not any((g / n).read_bytes()) for n, s in REAL.items()) and K.look(g, k1)['needed'] == 0, 'seven empty places for paused games, %.0f MB with their pages' % (sum(REAL.values()) / 1e6))
for x in REAL: C.write(g, x, b'played' * 9)
for x in ('rset3.bin', 'over3.bin', 'warm.bin', 'places.no'): C.write(g, H + x, b'x')
w1 = tree(g); K.install(g, k1, say); ok(tree(g) == w1, 'put on again: a paused game stays'); (g / (H + 'wait7.bin')).unlink(); K.install(g, k1, say); ok((g / (H + 'wait7.bin')).stat().st_size == 4096 and {**tree(g), H + 'wait7.bin': 0} == {**w1, H + 'wait7.bin': 0}, 'one that is missing is made, the others stay')
C.write(g, H + 'mine.txt', b'somebody else'); ok(K.undo(g, say) == [] and tree(g) == {**start, H + 'mine.txt': K.sha(b'somebody else')}, 'taken off: what menu and loader wrote there goes, another file stays')
du = shutil.disk_usage; K.PAUSED = dict(REAL); edge = sum(REAL.values()) + K.SPARE
for free, made in ((edge, 0), (edge + 1, 14)):
    g = fresh('tight%d' % made, plain); now = []; shutil.disk_usage = lambda p: du(p)._replace(free=free if now and now[-1].startswith('Putting Porchlight') else 1 << 32); K.install(g, k1, now.append); shutil.disk_usage = du
    ok(K.look(g, k1)['state'] == 'ours' and sum((g / x).exists() for x in REAL) == made, 'room for them and nothing more: put on, %d of the 14 files made' % made); shutil.rmtree(g)
K.PAUSED = {x: 4096 for x in REAL}
# Same names, different owners: the receipt, not just the filename, decides.
g = fresh('other-places', plain)
for x in ('wait1.bin', 'page2.bin', 'Warm.Bin', 'start.bin', 'wait8.bin'): C.write(g, H + x, b'already here')
original = tree(g)
K.install(g, k1, say); K.install(g, k1, say); C.write(g, H + 'over2.bin', b'new')
ok(K.undo(g, say) == [] and tree(g) == original, 'files in place before Setup survive repeat install and removal')
g = fresh('old-places', plain); K.install(g, k1, say)
l = K.read_list(g); l.pop('places'); K.write_list(g, l)
C.write(g, H + 'wait2.bin', b'old paused game'); K.install(g, k1, say); K.undo(g, say)
ok((g / H / 'wait2.bin').read_bytes() == b'old paused game', 'a receipt without pause history keeps existing files')
g = fresh('bad-places', plain); K.install(g, k1, say)
l = K.read_list(g); l['places'] = ['roms/nds/saves/Game One.sav']; K.write_list(g, l); original = tree(g)
ok(fails(lambda: K.undo(g, say)) and tree(g) == original, 'only exact paused-game names are accepted in a receipt')
# --- a file of ours that went bad on the card is not somebody's own
d = (T / 'kit'); whole_ones = [x for x in list(official.rglob('*.nds')) + list(official.rglob('*.srldr')) if K.broken(x, {})]; ok(not whole_ones, 'every program of the official download counts as whole')
menu = M.T + 'dsimenu.srldr'; b = fresh('bad', plain); K.install(b, k1, say); good = (b / menu).read_bytes(); hgi = '_nds/nds-bootstrap/home/guest.hgi'; other = (official / (M.T + 'settings.srldr')).read_bytes()
for what, d in (('cut short', good[:5000000 if len(good) > 5000000 else len(good) // 2]), ('three bytes', b'cut'), ('empty', b''), ('one wrong byte', good[:-9000] + bytes([good[-9000] ^ 1]) + good[-8999:])):
    for again in (True, False):
        x = fresh('bad-%s-%d' % (what.replace(' ', ''), again), b); C.write(x, menu, d)
        if again: K.install(x, k1, say); assert (x / menu).read_bytes() == good
        if K.undo(x, say) or tree(x) != start: sys.exit('FAIL: a menu that is %s, put on again %s' % (what, again))
x = fresh('bad-hgi', b); C.write(x, hgi, b'\0' * (b / hgi).stat().st_size); K.install(x, k1, say); ok(K.undo(x, say) == [] and tree(x) == start, 'our menu cut short, empty, or with a wrong byte, and a bad Home: taken off gives the official files, with and without putting on again')
x = fresh('other', b); C.write(x, menu, other); K.install(x, k1, say); ok(K.undo(x, say) == [] and (x / menu).read_bytes() == other, 'another whole menu that somebody put there comes back')
# --- cards that are not ready
e = fresh('empty'); r = K.look(e, k1); ok(r['state'] == 'empty' and 'no TWiLight Menu++ yet' in r['problems'][0] and fails(lambda: K.install(e, k1, say), 'v27.25.1') and tree(e) == {}, 'an empty card: says what is needed first, writes nothing')
K.install(e, k1, say, official); ok(K.look(e, k1)['state'] == 'ours', 'an empty card with the official folder given: both are put on'); K.undo(e, say); dirs = lambda d: {p.relative_to(d).as_posix() for p in Path(d).rglob('*') if p.is_dir()}; ok(tree(e) == tree(official) and dirs(e) == dirs(official), 'taken off again: the official one is left, its empty folders too')
o = fresh('old', plain); C.write(o, M.T + 'dsimenu.srldr', b'an older menu'); was = tree(o); ok(fails(lambda: K.install(o, k1, say), 'not TWiLight Menu++ v27.25.1', 'games, saves') and tree(o) == was, 'another version: says so, writes nothing')
bad = T / 'badkit'; shutil.copytree(k1, bad); (bad / 'files/guest.hgi').write_bytes(b'half'); ok(fails(lambda: K.install(o, bad, say)) and fails(lambda: K.install(fresh('bk', plain), bad, say), 'download'), 'a damaged download: says so')
real = shutil.disk_usage
class Small:                                                               # a card with this much room left
    def __init__(s, free): s.free, s.total, s.used = free, 1 << 30, 0
f = fresh('full', plain); was = tree(f); C.shutil.disk_usage = lambda p: Small(20 << 20); r = K.look(f, k1); ok('not enough room' in ' '.join(r['problems']) and fails(lambda: K.install(f, k1, say), 'not enough room', 'Nothing was changed') and tree(f) == was, 'a full card: says how much is missing, writes nothing'); C.shutil.disk_usage = real
# --- the launcher relies on needed to decide whether to offer a repair
receipt = fresh('receipt', plain); K.install(receipt, k1, say)
l = K.read_list(receipt); l['state'] = 'half'; K.write_list(receipt, l)
r = K.look(receipt, k1)
ok(r['state'] == 'half' and r['needed'] > 0, 'all files in place without a final receipt still needs repair')
K.install(receipt, k1, say); r = K.look(receipt, k1)
ok(r['state'] == 'ours' and r['needed'] == 0, 'receipt repaired and a second run has no work')
defaults = fresh('owned', plain); C.write(defaults, S, K.FIRST); original = tree(defaults)
K.install(defaults, k1, say); K.undo(defaults, say)
ok(tree(defaults) == original, 'existing default settings belong to the card')
legacy = fresh('legacy', plain); C.write(legacy, S, K.FIRST); K.install(legacy, k1, say)
l = K.read_list(legacy); l.pop('created_settings'); K.write_list(legacy, l)
K.install(legacy, k1, say); K.undo(legacy, say)
ok(tree(legacy) == original, 'a legacy receipt with no settings history keeps the file')
first = fresh('first', plain); (first / S).unlink(); beforeFirst = tree(first)
K.install(first, k1, say); K.install(first, k1, say); K.undo(first, say)
ok(tree(first) == beforeFirst, 'a repeat install remembers creating untouched defaults')
# --- pulled out at every single step
class Pulled(Exception): pass
place, unlink, rename, steps = C._place, Path.unlink, Path.rename, [0, 0]
def tick():
    steps[0] += 1
    if steps[0] == steps[1]: raise Pulled
def cut(at): steps[:] = [0, at]; C._place = lambda *a: (tick(), place(*a))[1]; Path.unlink = lambda p, **o: (tick() if p.exists() else 0, unlink(p, **o))[1]; Path.rename = lambda p, to: (tick(), rename(p, to))[1]
def whole(): C._place, Path.unlink, Path.rename = place, unlink, rename
def run(what, name, like, *after):
    """what() cut off before its 1st, 2nd ... change; after each cut every way on must end where it should."""
    at = 0
    while True:
        at += 1; d = fresh('%s-%d' % (name, at), like); cut(at)
        try: what(d); whole(); done = True
        except Pulled: whole(); done = False
        s = K.look(d, k1)['state']
        for i, (go, want) in enumerate(after):
            x = fresh('%s-%d-%d' % (name, at, i), d)
            if K.read_list(x) is None and go is K.undo: assert tree(x).keys() - {C.PART} == start.keys(), (name, at)
            else: go(x, say) if go is K.undo else go(x, k1, say)
            t = tree(x); t.pop(C.PART, None)
            if t != want: sys.exit('FAIL: %s cut at change %d, then %s: %s' % (name, at, go.__name__, sorted(set(t.items()) ^ set(want.items()))[:4]))
            shutil.rmtree(x)                                               # only what this test made, inside its own new folder
        shutil.rmtree(d)
        if done: return at - 1
done1 = fresh('done1', plain); K.install(done1, k1, say); end = tree(done1)
m = run(lambda d: K.install(d, k1, say), 'on', plain, (K.install, end), (K.undo, start)); ok(m > 12, 'putting on, pulled out at each of %d changes: run again ends right, taking off gives the old card' % m)
m = run(lambda d: K.undo(d, say), 'off', done1, (K.install, end), (K.undo, start)); ok(m > 12, 'taking off, pulled out at each of %d changes: both ways end right' % m)
# --- newer Porchlight, official update in between, tampering
new = T / 'built2'; shutil.copytree(src, new); (new / 'TWiLightMenu/gameinfo/library.pack').write_bytes(b'newer facts'); M.make(new, official, T / 'kit2', '1.1')
u = fresh('up', done1); K.install(u, T / 'kit2', say); r = K.look(u, T / 'kit2'); ok(r['state'] == 'ours' and r['version'] == '1.1', 'a newer Porchlight over an older one'); K.undo(u, say); ok(tree(u) == start, 'taken off: the card from before the first one')
v = fresh('upd', done1); newer = K.with_files((official / M.T / 'dsimenu.srldr').read_bytes(), {'new.txt': b'a newer official menu'}); C.write(v, M.T + 'dsimenu.srldr', newer); r = K.look(v, k1); ok(r['state'] == 'half' and r['notes'], 'an official update over it is noticed'); left = K.undo(v, say); ok(len(left) == 1 and (v / M.T / 'dsimenu.srldr').read_bytes() == newer and K.read_list(v) is None, 'taking off leaves the newer official file alone and says so')
w = fresh('sly', done1); l = json.loads((w / K.LIST).read_text()); l['files']['_nds/../roms/nds/Game One.nds'] = {'is': K.sha(b'game'), 'was': None}; C.write(w, K.LIST, json.dumps(l).encode()); ok(fails(lambda: K.undo(w, say)) and (w / 'roms/nds/Game One.nds').exists(), 'a list that points outside its folder is refused')
C.write(w, K.LIST, b'{'); ok('damaged' in K.look(w, k1)['problems'][0] and fails(lambda: K.install(w, k1, say), 'damaged'), 'a damaged list: says what to do')
# --- a DSi that updated itself: the signed list on the card says to what
import struct, zlib
U = K.UPDATE; NEWS = M.T + 'gameinfo/news.bin'; GONE = M.T + 'gameinfo/library-credits.md'
def listed(kit, number, out):
    """update/version.lst of a kit, as tools/make_update.py writes it, without a signature: Setup does not look at that"""
    k = K.read_kit(kit); made = K.finished(plain, k, official); rows = b''.join(struct.pack('<60sI32sIIBBH', b'/' + x.encode(), len(d), bytes.fromhex(K.sha(d)), 0, 0, i + 1, 0, 0) for i, (x, d) in enumerate(made.items()) if x != K.BOOT and not any(y.get('take') or y.get('changes') for y in k['files'] if y['to'] == x))
    l = struct.pack('<8s4I', b'PORCHLS1', len(rows) // 108, 1, 0, 0) + bytes(96) + rows
    out.write_bytes((struct.pack('<8s5IB3x16s48s32s', b'PORCHUP1', 1, number, 2, len(l), 0, 1, k['version'].encode(), b'official', __import__('hashlib').sha256(l).digest())).ljust(1024, b'\0') + l); return out
def mark(moving, seq=1, whole=True):
    r = (b'PLMARK1\0' + struct.pack('<I4B', seq, 2, 1, 0, moving)).ljust(2044, b'\1'); return (r + struct.pack('<I', zlib.crc32(r) ^ (not whole))).ljust(16384, b'\0')
def stops(f, *words):
    try: f()
    except SystemExit as e: return all(w in str(e) for w in words)
    return False
l1 = listed(k1, 5, T / 'one.lst'); M.add_list(k1, l1); ok(stops(lambda: M.add_list(k1, l1), 'already') and stops(lambda: M.add_list(T / 'kit2', l1), 'another version'), 'a kit gets its own signed list, once, and no other')
j = json.loads((T / 'kit2/kit.json').read_text()); j['files'] = [f for f in j['files'] if f['to'] != GONE]; (T / 'kit2/files/news.bin').write_bytes(b'a file the first one did not have'); x = K.sha(b'a file the first one did not have')
j['files'].insert(3, {'to': NEWS, 'from': 'news.bin', 'sum': x, 'made': x}); (T / 'kit2/kit.json').write_text(json.dumps(j)); M.add_list(T / 'kit2', listed(T / 'kit2', 6, T / 'two.lst')); k2 = T / 'kit2'
first = fresh('wifi0', plain); K.install(first, k1, say); r = K.look(first, k1); ok(r['state'] == 'ours' and r['needed'] == 0 and (first / K.LISTED).read_bytes() == l1.read_bytes(), 'Setup puts the signed list on the card')
wifi = fresh('wifi', first); before = {p.relative_to(first).as_posix(): p.read_bytes() for p in first.rglob('*') if p.is_file() and p.stat().st_size < 1 << 26}; two = K.finished(wifi, K.read_kit(k2), official)
for i, (x, d) in enumerate((x, d) for x, d in two.items() if x != K.BOOT and not x.startswith(M.T + 'extras/')): C.write(wifi, U + 'old/%02d.OLD' % i, before.get(x, b'')); C.write(wifi, x, d)
C.write(wifi, GONE, K.NONE); C.write(wifi, U + 'in/03.NEW', b'cut off')
for x in ('news.txt', 'wifi.bin', 'whatsnew.bin'): C.write(wifi, U + x, b'x')
C.write(wifi, U + 'mark.bin', mark(0, 7) + mark(1, 6)); here = tree(wifi)
r = K.look(wifi, k2); ok(r['state'] == 'ours' and r['version'] == '1.1' and not r['notes'] + r['problems'], 'updated by itself: whole, and called by its new name')
r = K.look(wifi, k1); ok(r['state'] == 'ours' and any('newer Porchlight: 1.1' in x for x in r['notes']), 'an older Setup says that the card has a newer one'); ok(tree(wifi) == here, 'looking changes nothing')
x = fresh('wifi-off', wifi); ok(K.undo(x, say) == [] and tree(x) == start and dirs(x) == dirs(plain), 'updated by itself, taken off: the card from before the first one, no folder left')
x = fresh('wifi-old', wifi); K.install(x, k1, say); ok(all(K.sum_of(K.at(x, a)) == b for a, b in tree(first).items() if a != K.LIST) and not (x / NEWS).exists() and K.look(x, k1)['state'] == 'ours', 'an older Setup over it: every file is that one\'s'); ok(K.undo(x, say) == [] and tree(x) == start, 'and taken off')
x = fresh('wifi-same', wifi); K.install(x, k2, say); r = K.look(x, k2); ok(r['state'] == 'ours' and r['needed'] == 0 and not (x / GONE).exists(), 'the same one over it'); ok(K.undo(x, say) == [] and tree(x) == start, 'and taken off')
x = fresh('wifi-hand', wifi); C.write(x, menu, other); r = K.look(x, k2); ok(r['state'] == 'half' and r['notes'], 'a file that somebody changed since is still seen'); left = K.undo(x, say); ok(len(left) == 1 and 'dsimenu' in left[0] and {**tree(x), menu: 0} == {**start, menu: 0}, 'and stays when it is taken off')
x = fresh('wifi-torn', wifi); C.write(x, K.LISTED, (x / K.LISTED).read_bytes()[:-7]); ok(K.look(x, k2)['state'] == 'half', 'a damaged list is not believed')
for name, m, stop in (('wifi-cut', mark(0, 7) + mark(1, 8), True), ('wifi-cut2', mark(1, 7) + mark(0, 8, False), True), ('wifi-cut3', mark(1, 7) + mark(0, 8), False)):
    x = fresh(name, wifi); C.write(x, U + 'mark.bin', m); was = tree(x)
    if stop: ok(fails(lambda: K.undo(x, say), 'start it once') and tree(x) == was, 'cut off in the change-over: nothing is taken off before the DSi has started once'); K.install(x, k2, say); ok(K.look(x, k2)['state'] == 'ours', 'but Setup can put it on again')
    else: ok(K.undo(x, say) == [] and tree(x) == start, 'the newer of the two marks counts')
# the power went in the middle of the change-over: the list is the old one's again, other files are still the new one's. Setup puts the old one on, and the official files it kept stay the official ones
for who, kit_ in (('wifi-half1', k1), ('wifi-half2', k2)):
    x = fresh(who, wifi); C.write(x, K.LISTED, l1.read_bytes()); C.write(x, U + 'mark.bin', mark(1, 9) + mark(0, 8)); kept = {a: b for a, b in tree(x).items() if a.startswith(K.KEPT)}; K.install(x, kit_, say)
    ok({a: b for a, b in tree(x).items() if a.startswith(K.KEPT)} == kept and K.look(x, kit_)['state'] == 'ours', 'cut off half-way, then Setup: the kept official files stay what they were')
    C.write(x, U + 'mark.bin', mark(0, 9) + mark(0, 10)); ok(K.undo(x, say) == [] and {**tree(x), NEWS: 0} == {**start, NEWS: 0}, 'and it comes off cleanly after the next start')
m = run(lambda d: K.undo(d, say), 'wifi-pulled', wifi, (K.undo, start)); ok(m > 20, 'taking it off, pulled out at each of %d changes: ends right' % m)
# --- Porchlight and the TWiLight Menu++ from before on one card: the DSi has exchanged their files (porchSides.h), and the other one is live
PAIRS = {**{x: K.KEPT + x for x in (M.TITLE, M.T + 'dsimenu.srldr', M.T + 'settings.srldr', M.T + 'manual.srldr', '_nds/nds-bootstrap-release.nds')}, K.SETTINGS: K.THEIRS}
def sides(live, moving, seq):
    b = struct.pack('<8sI8B', b'PLSIDES1', seq, live, live, moving, 0, len(PAIRS), 0, 0, 0).ljust(428, b'\0') + b''.join(struct.pack('<BB64s70s', x != K.SETTINGS, 0, b'/' + x.encode(), b'/' + o.encode()) for x, o in PAIRS.items())
    b = b.ljust(3068, b'\0'); return b + struct.pack('<I', zlib.crc32(b))
theirs = b'[SRLOADER]\nTHEME = 3\n'
def switched(name, like, **put):
    d = fresh(name, like); C.write(d, K.THEIRS, theirs); C.write(d, K.SETTINGS, (d / K.SETTINGS).read_bytes() + b'GAME_SFX = 2\n')
    for x, o in PAIRS.items(): a, b = (d / x).read_bytes(), (d / o).read_bytes(); C.write(d, x, b); C.write(d, o, a)
    C.write(d, K.SIDES, sides(0, 0, 4).ljust(8192, b'\0') + sides(1, 0, 5).ljust(8192, b'\0')); C.write(d, K.ENTRY, b'the start program'); return d
def same(d, want, *but): return {a: b for a, b in tree(d).items() if a not in but} == {a: b for a, b in want.items() if a not in but}
OWN = (K.SETTINGS, K.THEIRS, K.SIDES, K.ENTRY, K.LIST); off = {**start, K.SETTINGS: K.sha(theirs)}
base = fresh('two-base', plain); K.install(base, k1, say); end = tree(base); two = switched('two', base); here = tree(two); r = K.look(two, k1); ok(r['state'] == 'ours' and not r['problems'] and any('switched to TWiLight' in x for x in r['notes']), 'switched to the other menu: still ours, and it is said'); ok(tree(two) == here, 'looking changes nothing')
x = fresh('two-on', two); K.install(x, k1, say); ok(same(x, end, *OWN) and b'GAME_SFX' in (x / K.SETTINGS).read_bytes() and (x / K.THEIRS).read_bytes() == theirs and K.look(x, k1)['state'] == 'ours' and not K.look(x, k1)['notes'], 'Setup over it: Porchlight is live, each menu keeps its settings')
ok(K.undo(x, say) == [] and tree(x) == off, 'and taken off'); x = fresh('two-off', two); ok(K.undo(x, say) == [] and tree(x) == off, 'taken off while the other menu is live: that one stays, with its own settings')
m = run(lambda d: K.undo(d, say), 'two-pulled', two, (K.undo, off)); ok(m > 20, 'pulled out at each of %d changes: ends right' % m)
x = fresh('two-moving', two); C.write(x, K.SIDES, sides(1, 1, 6).ljust(16384, b'\0')); was = tree(x); ok(K.look(x, k1)['problems'] and fails(lambda: K.install(x, k1, say), 'turn it on once') and fails(lambda: K.undo(x, say), 'turn it on once') and tree(x) == was, 'cut off half-way: nothing is touched before the DSi has started once')
newer = bytearray((official / M.TITLE).read_bytes()); newer[-1] ^= 1; x = fresh('two-newer', two); C.write(x, M.TITLE, bytes(newer)); ok(K.undo(x, say) == [] and tree(x) == {**off, M.TITLE: K.sha(bytes(newer))}, 'the other menu brought up to date while it was live: that is the one that stays')
x = fresh('two-lost', two); (x / M.T / 'manual.srldr').unlink(); K.install(x, k1, say); ok(same(x, end, *OWN, K.KEPT + M.T + 'manual.srldr') and K.look(x, k1)['state'] == 'ours', 'a file of the other menu deleted while it was live: Porchlight is whole again'); ok(fails(lambda: K.undo(x, say), 'kept copy', 'manual'), 'and taking it off says which one is missing')
x = fresh('two-empty', two); C.write(x, M.T + 'manual.srldr', b''); K.install(x, k1, say, official); ok(same(x, end, *OWN) and K.undo(x, say) == [] and tree(x) == off, 'with the official folder given, the missing one comes from there')
# a card that never had the nightly loader: the DSi gave the other menu its own loader under that name too
NIGHT = '_nds/nds-bootstrap-nightly.nds'; assert K.read_list(base)['files'][NIGHT]['was'] is None and NIGHT not in PAIRS; PAIRS[NIGHT] = K.KEPT + NIGHT
more = fresh('two-night-base', base); C.write(more, K.KEPT + NIGHT, (base / K.KEPT / '_nds/nds-bootstrap-release.nds').read_bytes()); x = fresh('two-night-home', more); C.write(x, K.KEPT + '_nds/nightly.new', b'half')
ok(K.undo(x, say) == [] and tree(x) == start, 'the nightly name made for the other menu: gone when Porchlight is taken off')
night = switched('two-night', more); ok(K.look(night, k1)['state'] == 'ours' and not K.look(night, k1)['problems'], 'the other menu live, its loader under both names'); x = fresh('two-night-on', night); K.install(x, k1, say)
ok(same(x, end, *OWN, K.KEPT + NIGHT) and K.look(x, k1)['state'] == 'ours', 'Setup over that: Porchlight under all its names'); x = fresh('two-night-off', night); ok(K.undo(x, say) == [] and tree(x) == off, 'taken off while that menu is live: no nightly stays')
print('PASS %d checks' % n)
