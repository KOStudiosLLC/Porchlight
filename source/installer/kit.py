"""Porchlight on a memory card and off again. Standard library only, Python 3.9 or newer. Prints nothing and asks nothing.

    look(card, kit=None, official=None) -> dict
        state     'empty' (no TWiLight Menu++), 'twilight' (the official one), 'ours', 'half' (a run was cut off, or a file is not as we left it)
        version   the Porchlight on the card, or ''
        free, needed   bytes; needed is 0 without a kit
        problems  sentences: each one stops install()
        notes     sentences worth reading
    install(card, kit, say, official=None)   official: the unpacked official TWiLight Menu++, only needed when the card has none
    undo(card, say) -> [sentence]            what it left alone and why; the card has the official TWiLight Menu++ again
Everything that can be said in words comes as card.Fail(text). say(text) is called before each step.

On the card: _nds/TWiLightMenu/setup/made.json is the list of what we put there, setup/kept/ holds the files that were there before.
The loader's five work files are made too, where they are missing (WORK): a new card's first game starts without its long wait.
So are the places for paused games (PAUSED), where the card has plenty of room: a new card's first game can be paused. undo() removes only play files that did not predate Setup.
The list is written before anything else changes and goes last, so a card pulled out half way can go either way afterwards.
The start's mark (extras/start.bin) is written by the menu at every start: "changes" in the lists. It is ours whatever is in it.
A kit is a folder with kit.json (made by make_kit.py) and files/. Letters and skins that are not ours are not in it: they are read out
of the official programs of the version that kit.json names, and put into ours here."""
import hashlib, json, shutil, struct
from rename_font import build as rename_font
from pathlib import Path
from card import Fail, ROOM, PART, copy, drop, has, inside, write
SETUP = '_nds/TWiLightMenu/setup'; LIST = SETUP + '/made.json'; KEPT = SETUP + '/kept/'
SETTINGS = '_nds/TWiLightMenu/settings.ini'; BOOT = 'BOOT.NDS'            # the one file of ours outside _nds
# A card without settings has never been started. TWiLight Menu++ would then ask for a language and a region, though a DSi knows both ("System"),
# and show two start pictures. These five lines answer that; whoever wants the pictures switches them on in the settings,
# and the logo then goes on by itself instead of waiting for a touch.
FIRST = b'[SRLOADER]\nLANGUAGE_SET = 1\nREGION_SET = 1\nDSI_SPLASH = 0\nDSI_SPLASH_AUTO_SKIP = 1\nSHOWLOGO = 0\n'
STAY = ('_nds', '_nds/TWiLightMenu', '_nds/nds-bootstrap')

def sha(data): return hashlib.sha256(data).hexdigest()
def at(card, name):
    """The file of this name on the card, however its letters are written; None when there is none."""
    p = Path(card)
    for x in inside(name):
        p = has(p, x)
        if p is None: return None
    return p if p.is_file() else None
def sum_of(p):
    if p is None: return None
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()

# ---- a DS program's own files
def crc16(d):
    c = 0xffff
    for b in d:
        c ^= b
        for _ in range(8): c = c >> 1 ^ (0xa001 if c & 1 else 0)
    return c
def files_in(d):
    """{path: (from, to)} of the files a DS program carries."""
    fnt, _, fat, size = struct.unpack_from('<4I', d, 0x40); out = {}
    def walk(i, path):
        p, fid, _ = struct.unpack_from('<IHH', d, fnt + 8 * (i & 0xfff)); p += fnt
        while d[p]:
            n = d[p] & 0x7f; name = d[p + 1:p + 1 + n].decode('ascii'); folder = d[p] & 0x80; p += 1 + n
            if folder: walk(struct.unpack_from('<H', d, p)[0], path + name + '/'); p += 2
            else:
                if 8 * fid >= size: raise ValueError('file number')
                out[path + name] = struct.unpack_from('<II', d, fat + 8 * fid); fid += 1
    walk(0xf000, ''); return out
def with_files(d, more, less=()):
    """The program with these files added (or in place of its own of the same name): {path: bytes}. Its other bytes stay where they are. less: names to leave out."""
    if struct.unpack_from('<H', d, 0x15e)[0] != crc16(d[:0x15e]): raise ValueError('header')
    where = {n: x for n, x in files_in(d).items() if n not in less}; out = bytearray(d)
    def fill(): out.extend(b'\xff' * (-len(out) % 512))
    for name in sorted(more): fill(); where[name] = (len(out), len(out) + len(more[name])); out += more[name]
    tree = {}
    for name in where:
        t = tree; *up, last = name.split('/')
        for x in up: t = t.setdefault(x, {})
        t[last] = where[name]
    folders = [(tree, 0)]; tables = []; fat = b''; count = 0         # folders in the order of their numbers
    for i, (t, up) in enumerate(folders):                                 # the list grows while it is walked
        first = count; names = b''
        for x in sorted(t, key=lambda x: (isinstance(t[x], dict), x.lower())):
            raw = x.encode('ascii')
            if isinstance(t[x], dict): names += bytes([0x80 | len(raw)]) + raw + struct.pack('<H', 0xf000 + len(folders)); folders.append((t[x], 0xf000 + i))
            else: names += bytes([len(raw)]) + raw; fat += struct.pack('<II', *t[x]); count += 1
        tables.append((first, names + b'\0'))
    head = b''; p = 8 * len(folders)
    for i, (first, names) in enumerate(tables): head += struct.pack('<IHH', p, first, folders[i][1] if i else len(folders)); p += len(names)
    fnt = head + b''.join(x for _, x in tables)
    fill(); a = len(out); out += fnt; fill(); b = len(out); out += fat; fill()
    struct.pack_into('<4I', out, 0x40, a, len(fnt), b, len(fat))
    if out[0x12] & 2: struct.pack_into('<I', out, 0x210, len(out))
    struct.pack_into('<H', out, 0x15e, crc16(out[:0x15e])); return bytes(out)

def samples(d):
    """The sounds of a sound bank (maxmod's, sounds only)."""
    n, songs = struct.unpack_from('<HH', d); at = struct.unpack_from('<%dI' % n, d, 12)
    if songs or d[4:12] != b'*maxmod*': raise ValueError('sound bank')
    return [d[a:a + 8 + struct.unpack_from('<I', d, a)[0]] for a in at]
def bank(have):
    out = b''; first = 12 + 4 * len(have); at = []
    for x in have: at.append(first + len(out)); out += x
    return struct.pack('<HH', len(have), 0) + b'*maxmod*' + struct.pack('<%dI' % len(at), *at) + out

# ---- the kit and the official copy
def read_kit(kit):
    kit = Path(kit)
    try: k = json.loads((kit / 'kit.json').read_text('utf-8')); k['version'], k['official'], k['files']
    except (OSError, ValueError, KeyError): raise Fail('This download of Porchlight is not complete: "kit.json" is missing or damaged. Please download it again.')
    k['at'] = kit; return k
def official_program(card, name, want, folder):
    """The official program with this sum: on the card, among what we kept, or in the folder the person gave."""
    for p in (at(card, name), at(card, KEPT + name), folder and at(folder, name)):
        if p and sum_of(p) == want: return p.read_bytes()
def piece(d, inner):
    """One file out of a program; the whole file when inner is empty; "@from+length": bytes of the program itself."""
    if not inner: return d
    if inner[0] == '@': a, n = map(int, inner[1:].split('+')); return d[a:a + n]
    a, b = files_in(d)[inner]; return d[a:b]
def filled(ours, more):
    """more, with every "name@place" (bytes for the empty room in a file of ours, counted from its end) turned into that whole file."""
    out = {n: d for n, d in more.items() if '@' not in n}
    for n in sorted(set(more) - set(out)):
        name, place = n.split('@'); d = bytearray(out.get(name) or piece(ours, name)); a = len(d) - int(place); b = a + len(more[n])
        if a < 0 or b > len(d) or any(d[a:b]): raise ValueError('no empty room in ' + name)
        d[a:b] = more[n]; out[name] = bytes(d)
    return out
def mixed(ours, path, theirs, some):
    """Our program's sound bank with some of its places filled from theirs; one of theirs alone when we have none."""
    own = files_in(ours); have = dict(enumerate(samples(piece(ours, path)))) if path in own else {}; there = samples(theirs)
    have.update({a: there[b] for a, b in some}); return bank([have[i] for i in range(len(have))])
def finished(card, k, official):
    """{name on the card: bytes}, each checked against the sum the maker of the kit got. Nothing on the card changes."""
    have = {}; out = {}
    for name, want in k['official']['programs'].items():
        have[name] = official_program(card, name, want, official)
        if have[name] is None: raise Fail(another(card, k))
    for f in k['files']:
        if f.get('take'):                                                 # an official program under another name: nothing of it is in the kit
            out[f['to']] = have[f['take']]; continue
        try: d = (k['at'] / 'files' / f['from']).read_bytes()
        except OSError: d = b''
        if sha(d) != f['sum']: raise Fail('This download of Porchlight is not complete: "%s" is missing or damaged. Please download it again.' % f['from'])
        if f.get('add'):
            more = {}
            for path, (program, inner, *some) in f['add'].items():           # some: [[place in our sound bank, place in theirs] ...]
                more[path] = piece(have[program], inner)
                if path.endswith('/rename.nftr'): more[path] = rename_font(more[path])
                if some: more[path] = mixed(d, path, more[path], some[0])
            d = with_files(d, filled(d, more))
        if sha(d) != f['made']: raise Fail('A part of this download is damaged ("%s"). Nothing on the card was changed. Please download Porchlight again.' % f['to'])
        out[f['to']] = d
    return out
def another(card, k):
    o = k['official']
    if at(card, '_nds/TWiLightMenu/main.srldr') is None: return 'This card has no TWiLight Menu++ yet. Porchlight needs %s first: %s' % (o['name'], o['how'])
    return 'The TWiLight Menu++ on this card is not %s, the one this Porchlight is made for. Put that version on the card as its own guide says, then run this again. Your games, saves and settings stay. %s' % (o['name'], o['how'])

# ---- the loader's work files: it makes them itself at the first game, and the person looks at "Please wait..." for some twenty seconds
BOX = '_nds/nds-bootstrap/'; CACHE = BOX + 'patchOffsetCache'; PHOTOS = BOX + 'screenshots.tar'
WORK = {BOX + 'ramDump.bin': 0x2000000, BOX + 'apFixOverlays.bin': 0xA00000, '_nds/pagefile.sys': 0x600000, PHOTOS: 0x4BCC00, BOX + 'softResetParams.bin': 0x50}
def work_file(name, loader):
    """The same bytes as the loader makes (its conf_sd.cpp); the heads of the 50 empty pictures come out of the loader."""
    d = bytearray(WORK[name])
    if name == PHOTOS:
        h = piece(loader, 'screenshotTarHeaders.bin')
        for i in range(50): d[i * 0x18400:i * 0x18400 + 0x200] = h[0x100 + i * 0x100:0x200 + i * 0x100] + h[:0x100]
        if len(d) != WORK[name]: raise ValueError('heads of the pictures')
    if name.endswith('softResetParams.bin'): d[:4] = b'\xff' * 4
    return bytes(d)

# ---- the places for paused games (homePlacesMake.h): the menu makes them itself in its first minute, and a game started before that can not wait. Empty files of
# these lengths, each written in one go so that it lies in one piece; one that does not is made anew by the menu. Only where there is plenty of room.
HOME = BOX + 'home/'; SPARE = 32 << 20
PAUSED = {HOME + n % i: size for i in range(1, 8) for n, size in (('page%d.bin', 0x600000), ('wait%d.bin', 13568 * 512))}
PLAYED = set(PAUSED) | {HOME + '%s%d.bin' % (kind, i) for i in range(1, 8) for kind in ('rset', 'over')} | {
    HOME + name for name in ('start.bin', 'next.bin', 'visits.bin', 'waits.bin', 'warm.bin', 'places.no')}

def owned_places(card, receipt):
    # The menu can make these later even when there is too little free space today.
    # Older receipts cannot tell us who made existing files. Leave those alone.
    owned = set(receipt.get('places', ())) if receipt else set()
    return sorted(n for n in PLAYED if n in owned or at(card, n) is None)

# ---- the card
def read_list(card):
    p = at(card, LIST)
    if p is None: return None
    try:
        l = json.loads(p.read_text('utf-8')); assert l['state'] in ('half', 'done') and isinstance(l['version'], str)
        for name, f in l['files'].items(): inside(name); assert f['is'] and 'was' in f and (name.startswith('_nds/') or name == BOOT)
        assert set(l.setdefault('work', {})) <= set(WORK)
        places = l.get('places', [])
        if not isinstance(places, list) or any(not isinstance(n, str) or n not in PLAYED for n in places):
            raise ValueError('paused game files')
        return l
    except (OSError, ValueError, KeyError, AssertionError, TypeError, AttributeError): raise Fail('Porchlight\'s own list on the card ("%s") is damaged. Put the official TWiLight Menu++ on the card again, then delete the folder "%s".' % (LIST, SETUP))
def write_list(card, l): write(Path(card), LIST, json.dumps(l, indent=1, ensure_ascii=False).encode())
def ours(f): return {f['is'], f.get('before')} - {None}
def broken(p, f):
    """Is this a file of ours that went bad on the card (a cut copy, a card error), and not another one somebody put there?"""
    size = p.stat().st_size
    if size in (0, f.get('size')): return True
    if not p.name.lower().endswith(('.nds', '.srldr')): return False
    with open(p, 'rb') as h: d = h.read(0x214)
    if len(d) < 0x214 or struct.unpack_from('<H', d, 0x15e)[0] != crc16(d[:0x15e]): return True
    return size < max(struct.unpack_from('<I', d, 0x80)[0], struct.unpack_from('<I', d, 0x210)[0] if d[0x12] & 2 else 0)
def missing_official(card, official, k):
    """What the official folder has and the card has not."""
    if not official: return []
    names = [p.relative_to(official).as_posix() for p in sorted(Path(official).rglob('*')) if p.is_file() and not p.name.startswith('.')]
    if any(sum_of(at(official, n)) != s for n, s in k['official']['programs'].items()): raise Fail('The folder "%s" is not %s, unpacked. %s' % (official, k['official']['name'], k['official']['how']))
    return [n for n in names if at(card, n) is None]
def plan(card, k, official, l):
    """What a run would write: (official files still missing, {name: bytes}, {name: sum on the card now}, bytes needed)."""
    miss = missing_official(card, official, k) if at(card, '_nds/TWiLightMenu/dsimenu.srldr') is None or l is None else []
    new = finished(card, k, official); now = {n: sum_of(at(card, n)) for n in new}
    need = sum(at(official, n).stat().st_size for n in miss) + sum(size for n, size in WORK.items() if at(card, n) is None); big = 0
    moving = {f['to'] for f in k['files'] if f.get('changes')}
    for n, d in new.items():
        if now[n] == sha(d) or n in moving and now[n] and l and n in l['files']: continue
        big = max(big, len(d)); need += len(d)
        old = at(card, n) or (official and at(official, n))
        if old and not (l and n in l['files'] and at(card, KEPT + n)): need += old.stat().st_size
    # The card can have every payload byte while the final receipt write is still pending.
    # In that case Setup must offer to finish, including a retry after an interrupted removal.
    pending = l is not None and (l['state'] != 'done' or l['version'] != k['version'])
    return miss, new, now, need + (1 << 16) if need or pending else 0
# Keep this layout and the dependency list in step with porchlight/porchGames.h.
def waiting_games(card, replacement=None):
    """Count suspended games at risk. Read only the first sector of each slot."""
    if replacement is not None:
        targets = {f['to'].lower(): f['made'] for f in replacement['files']}
        previous = read_list(card)
        owned = {n.lower() for n in previous['files']} if previous else set()
        for path in ('_nds/nds-bootstrap-nightly.nds', '_nds/nds-bootstrap-release.nds',
                     '_nds/nds-bootstrap/home/homehop.bin', '_nds/nds-bootstrap/home/guest.hgi'):
            if path in targets:
                if sum_of(at(card, path)) != targets[path]: break
            elif path in owned:
                break
        else:
            return 0
    count = 0
    for i in range(1, 8):
        p = at(card, '_nds/nds-bootstrap/home/wait%d.bin' % i)
        if not p: continue
        with p.open('rb') as f:
            data = f.read(512)
        if len(data) != 512: continue
        head = struct.unpack('<128I', data)
        if head[0] == 0x35504F48 and head[3] == 1 and head[57] == 0:
            count += 1
    return count

def look(card, kit=None, official=None):
    card = Path(card); r = dict(state='empty', version='', free=shutil.disk_usage(card).free, needed=0, problems=[], notes=[]); l = None
    if at(card, '_nds/TWiLightMenu/main.srldr'): r['state'] = 'twilight'
    try: l = read_list(card)
    except Fail as e: r['state'] = 'half'; r['problems'].append(str(e)); return r
    if l:
        r['version'] = l['version']; same = all(at(card, n) if f.get('changes') else sum_of(at(card, n)) == f['is'] for n, f in l['files'].items())
        r['state'] = 'ours' if l['state'] == 'done' and same else 'half'
        if l['state'] == 'done' and not same: r['notes'].append('Some of Porchlight\'s files were changed or replaced since it was put on, for example by an update of TWiLight Menu++.')
    p = at(card, SETTINGS)
    if p:
        theme = [x.partition('=')[2].strip() for x in p.read_text('utf-8', 'replace').splitlines() if x.partition('=')[0].strip() == 'THEME']
        if theme and theme[0] not in ('0', '1', '4', '5'): r['notes'].append('The card is set to another look, where Porchlight does not show. On the DSi open Settings and set "Menu style" to "Porchlight (DSi)".')
    if kit:
        try:
            k = read_kit(kit); r['needed'] = plan(card, k, official, l)[3]
            if r['needed'] and r['free'] < r['needed'] + ROOM: r['problems'].append('There is not enough room on the card: %.0f MB more are needed.' % max(1, (r['needed'] + ROOM - r['free']) / 1e6))
        except Fail as e: r['problems'].append(str(e))
    return r

def _still(card):
    """say() that stops when the card is gone: its folder on the computer can stay behind, and would take the files instead."""
    was = card.stat().st_dev
    def check(say, text):
        try: same = card.stat().st_dev == was
        except OSError: same = False
        if not same: raise Fail('The card is gone. Put it back in and run this again; it goes on where it stopped.')
        say(text)
    return check
def _folder(card, name):
    p = card
    for x in inside(name):
        p = has(p, x) or p / x
        if not p.is_dir(): p.mkdir(); p.with_name('._' + p.name).unlink(missing_ok=True)      # a Mac's hidden companion
def install(card, kit, say, official=None):
    card = Path(card); k = read_kit(kit); still = _still(card); tell = say; say = lambda text: still(tell, text); say('Checking the card and the download'); l = read_list(card)
    miss, new, now, need = plan(card, k, official, l)
    if need and shutil.disk_usage(card).free < need + ROOM: raise Fail('There is not enough room on the card: %.0f MB more are needed. Nothing was changed.' % max(1, (need + ROOM - shutil.disk_usage(card).free) / 1e6))
    for i, n in enumerate(miss): say('Putting TWiLight Menu++ on the card (%d of %d)' % (i + 1, len(miss))); copy(card, n, at(official, n))
    if miss:
        for p in sorted(Path(official).rglob('*')):                       # its empty folders too
            if p.is_dir(): _folder(card, p.relative_to(official).as_posix())
        now = {n: sum_of(at(card, n)) for n in new}
    old = l['files'] if l else {}; files = {}; moving = {f['to'] for f in k['files'] if f.get('changes')}
    for n, d in new.items():
        f = old.get(n); mine = ours(f) if f else set()
        if f and n in moving: mine |= {now[n]}                            # whatever the menu wrote into it
        # what was there before us: what the list says, unless somebody put another file there since; a file of ours that went bad is no such file
        bad = f and now[n] is not None and now[n] not in mine | {f['was'], sha(d)} and broken(at(card, n), f) and (f['was'] is None or sum_of(at(card, KEPT + n)) == f['was'])
        was = f['was'] if f and (bad or now[n] is None or now[n] in mine | {f['was'], sha(d)}) else None if now[n] == sha(d) and not f else now[n]
        files[n] = dict({'is': sha(d), 'size': len(d), 'was': was}, **({'before': f['is']} if f and f['is'] != sha(d) else {}), **({'changes': True} if n in moving else {}))
    todo = [n for n in WORK if at(card, n) is None]; loader = new['_nds/nds-bootstrap-nightly.nds']
    extra = dict(work={**(l['work'] if l else {}), **{n: sha(work_file(n, loader)) for n in todo}}, cache=bool(l and l.get('cache')) or not card.joinpath(*inside(CACHE)).is_dir())
    # Record ownership before the first write. Older receipts cannot prove who made a
    # settings file. Preserve it in that case even if it looks like the original defaults.
    extra['created_settings'] = (at(card, SETTINGS) is None or
                                 bool(l and l.get('created_settings') is True and sum_of(at(card, SETTINGS)) == sha(FIRST)))
    extra['places'] = owned_places(card, l)
    gone = {n: f for n, f in old.items() if n not in files}               # of an older Porchlight, no longer needed
    write_list(card, dict(what='Porchlight: what it put on this card. Needed to take it off again.', version=k['version'], state='half', files={**files, **gone}, **extra))
    say('Keeping the files that are there now')
    for n, f in files.items():
        if f['was'] is None or sum_of(at(card, KEPT + n)) == f['was']: continue
        p = at(card, n)
        if sum_of(p) != f['was']: still(lambda text: None, ''); raise Fail('"%s" changed while this ran. Please run it again.' % n)
        if copy(card, KEPT + n, p) != f['was']: still(lambda text: None, ''); raise Fail('This card is not reliable: "%s" came back different the second time. It may be worn out, so copy your saves to the computer now.' % n)
    if todo: say('Making room for the games\' work files')
    for n in todo: write(card, n, work_file(n, loader))
    _folder(card, CACHE)
    if at(card, SETTINGS) is None: write(card, SETTINGS, FIRST)
    for i, (n, d) in enumerate(new.items()):
        say('Putting Porchlight on the card (%d of %d)' % (i + 1, len(new)))
        if now[n] != sha(d): write(card, n, d)
        if sum_of(at(card, n)) != sha(d): still(lambda text: None, ''); raise Fail('"%s" did not arrive whole on the card. Please run this again; if it happens twice, the card may be worn out.' % n)
    for n, f in gone.items(): _back(card, n, f)
    for n in gone: drop(card, KEPT + n, STAY)
    todo = [n for n in PAUSED if at(card, n) is None]
    if shutil.disk_usage(card).free > sum(PAUSED[n] for n in todo) + SPARE:
        for i, n in enumerate(todo): say('Making room for paused games (%d of %d)' % (i + 1, len(todo))); write(card, n, bytes(PAUSED[n]))
    for f in files.values(): f.pop('before', None)
    write_list(card, dict(what='Porchlight: what it put on this card. Needed to take it off again.', version=k['version'], state='done', files=files, **extra)); drop(card, PART, STAY)
    say('Done')

def _back(card, n, f):
    """One file as it was before us. None, or a sentence when it was left alone."""
    now = sum_of(at(card, n))
    if now == f['was']: return None
    if now is not None and not f.get('changes') and now not in ours(f) and not broken(at(card, n), f): return '"%s" was changed after Porchlight was put on, so it stays as it is.' % n
    if f['was'] is None: drop(card, n, STAY); return None
    kept = at(card, KEPT + n)
    if sum_of(kept) != f['was']: raise Fail('The kept copy of "%s" is missing or damaged. Put the official TWiLight Menu++ on the card again as its guide says; your games, saves and settings stay.' % n)
    copy(card, n, kept); return None
def undo(card, say):
    card = Path(card); still = _still(card); tell = say; say = lambda text: still(tell, text); say('Checking the card'); l = read_list(card)
    if l is None: raise Fail('Porchlight is not on this card.')
    l['state'] = 'half'
    try: write_list(card, l)
    except Fail: pass                                                     # a full card: the list as it is does as well
    left = []
    for i, (n, f) in enumerate(l['files'].items()): say('Putting the old files back (%d of %d)' % (i + 1, len(l['files']))); left.append(_back(card, n, f))
    for n, made in l['work'].items():
        p = at(card, n)
        if n == PHOTOS and p and sum_of(p) != made: left.append('"%s" stays: it holds pictures taken in games.' % n)
        elif p: drop(card, n, STAY)
    for n in l.get('places', []):
        p = at(card, n)
        if p is not None:
            still(lambda text: None, '')
            drop(card, p.relative_to(card).as_posix(), STAY)
    if l.get('created_settings') is True and sum_of(at(card, SETTINGS)) == sha(FIRST):
        drop(card, SETTINGS, STAY)
    if l.get('cache'): drop(card, CACHE + '/none', STAY)                   # only when it is empty
    for n in l['files']: drop(card, KEPT + n, STAY)
    drop(card, PART, STAY); drop(card, LIST, STAY); say('Done'); return [x for x in left if x]
