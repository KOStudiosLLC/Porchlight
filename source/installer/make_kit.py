#!/usr/bin/env python3
"""make_kit.py <built _nds folder> <official TWiLight Menu++, unpacked> <new kit folder> <version>
make_kit.py --check <kit folder> <official TWiLight Menu++, unpacked>     may this kit go out? Ends with an error if not.
The kit for kit.py. The built programs lack the files that are not ours; ADD says where each comes from. THE ONE PLACE that names the official version."""
import os, json, shutil, struct, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); import kit
OFFICIAL = 'TWiLight Menu++ v27.25.1'
HOW = 'It is the file "TWiLightMenu-DSi.7z" on the page github.com/DS-Homebrew/TWiLightMenu/releases, version v27.25.1; unpack it and copy what is in it to the top of the card.'
T, B = '_nds/TWiLightMenu/', '_nds/nds-bootstrap-release.nds'
FONT, UNLAUNCH = T + 'extras/fonts/Default/small.nftr', T + 'unlaunch/patch.bin'
TITLE = T + 'main.srldr'
SOURCES = (TITLE, T + 'dsimenu.srldr', T + 'settings.srldr', B, FONT, UNLAUNCH)       # the official files that pieces are taken from
def official_files(d, *starts): return [n for n in kit.files_in(d) if n.startswith(starts)]
KEY2, KEY2_HEAD = 'b0810ab205c562b3d2d607e7f5df9d50c65e44dcde0337fa041774329e32b5ea', bytes.fromhex('59aa568e')                                             # sha256 of the second table
def keys(have, found={}):
    """Where the cards' two tables lie in the official Settings: '@from+length'."""
    d = have[T + 'settings.srldr']; k = kit.sha(d)
    if k not in found:
        n = 0x1048; one = d.find(kit.piece(have[B], 'encr_data.bin')); two = next((i for i in range(0, len(d) - n, 4) if d[i:i + 4] == KEY2_HEAD and kit.sha(d[i:i + n]) == KEY2), -1)
        if one < 0 or two < 0: sys.exit('make_kit: the tables for cards are not where they were in the official Settings')
        found[k] = ('@%d+%d' % (one, n), '@%d+%d' % (two, n))
    return found[k]
def add(to, have, ours=None):
    """{name in our program: [official program, name in it]}. ours: the files our program has itself; None: everything that may never be in it"""
    menu, sett, load = T + 'dsimenu.srldr', T + 'settings.srldr', B
    if to == TITLE:
        # Keep the title's new recovery messages. Setup supplies the companion assets
        # from the same official release it already requires, on the user's computer.
        omit = {'dldi/CycloEvo.dldi', 'dldi/ez5n.dldi', 'dldi/gmtf.dldi', 'dldi/pico.dldi',
                'dldi/r4tf.dldi', 'dldi/ttio.dldi', 'graphics/logo_twlmenuppZelda.png', 'sound/zelda.wav'}
        r = {n: [TITLE, n] for n in kit.files_in(have[TITLE]) if not n.startswith('languages/') and n not in omit}
        r['unlaunch-patch.bin'] = [UNLAUNCH, '']
        r.update({n: item for n, item in add(sett, have).items() if n.startswith('keys/')})
        return r
    if to == menu:
        r = {n: [menu, n] for n in official_files(have[menu], 'graphics/font/', 'themes/dsi/', 'themes/3ds/', 'themes/hbLauncher/', 'themes/saturn/', 'graphics/ESRB/', 'ESRB.ini', 'graphics/gbaborder.png', 'sound/defaultbg.wav') if not n.endswith('theme.ini')}
        r['graphics/font/rename.nftr'] = [FONT, '']; r['unlaunch-patch.bin'] = [UNLAUNCH, '']
        r['sound/defaultfx.bin'] = [menu, 'sound/defaultfx.bin', [[2, 2]]]                    # the start of a game; silent in our build
        r['sound/saturnfx.bin'] = [menu, 'sound/saturnfx.bin', [[i, i] for i in range(7)]]; return r
    if to in (sett, T + 'manual.srldr'): return {**({'dldi/ak2.dldi': [sett, 'dldi/ak2.dldi'], **{'keys/%d.bin' % (i + 1): [sett, at] for i, at in enumerate(keys(have))}} if to == sett else {}), **{'graphics/font/%s.nftr' % x: [sett, 'graphics/font/%s.nftr' % x] for x in (('small', 'large') if to == sett else ('small',))}}
    if to.endswith('.nds'):
        r = {n: [load, n] for n in official_files(have[load], 'fonts/', 'encr_data.bin', 'NTR-001.lut', 'apfix.pck', 'dstwo.dldi', 'esrbOnlineNotice.lz77')}
        if ours is None or 'homekeeper.bin' in ours: one, two = keys(have); r.update({'keys/2.bin': [sett, two], 'homekeeper.bin@8336': [sett, one], 'homekeeper.bin@4168': [sett, two]})      # real cards; from the version after 0.1
        return r
    return {}
def packed(d, less):
    """The program written anew without these files: their bytes are gone too, not only their names."""
    have = kit.files_in(d); keep = {n: d[a:b] for n, (a, b) in have.items() if n not in less}; cut = min(a for a, b in have.values())
    out = bytearray(d[:cut]); num = lambda at: struct.unpack_from('<I', d, at)[0]
    for at in (0x20, 0x30, 0x40, 0x48, 0x68):                                       # programs, lists of files, the picture: all lie before the files
        if num(at) >= cut: sys.exit('make_kit: something lies behind the files of this program: %x' % at)
    if d[0x12] & 2:
        for at, size in ((0x1c0, 0x1cc), (0x1d0, 0x1dc)):                           # its two DSi parts lie behind them: they move in front
            if num(size) and num(at) >= cut: out += b'\xff' * (-len(out) % 512); struct.pack_into('<I', out, at, len(out)); out += d[num(at):num(at) + num(size)]
        if any(num(at) for at in (0x1e0, 0x1e8, 0x1f0, 0x1f8, 0x220, 0x228)): sys.exit('make_kit: this program has sums or locked parts')
    struct.pack_into('<H', out, 0x15e, kit.crc16(out[:0x15e])); out = bytearray(kit.with_files(bytes(out), keep, have))
    struct.pack_into('<I', out, 0x80, len(out)); struct.pack_into('<H', out, 0x15e, kit.crc16(out[:0x15e])); return bytes(out)
def theirs(d, to, have):
    """Names of the official pieces whose bytes are anywhere in this program."""
    r = []
    for n, (p, inner, *_) in add(to, have).items():
        x = kit.piece(have[p], inner); parts = kit.samples(x) if n.startswith('sound/') and n.endswith('fx.bin') else [x]
        if n == 'sound/defaultfx.bin': parts = [parts[2]]
        for x in parts:
            mid = x[len(x) // 3:][:256]
            if len(x) >= 256 and len(set(mid)) > 8 and mid in d: r.append(n); break
    return r
def clean(d, to, have): return not (set(add(to, have)) - {'sound/defaultfx.bin'}) & set(kit.files_in(d)) and not theirs(d, to, have)
def without(d, to, have):
    """An ordinary build of ours with the other people's files taken out, for tests. The release build does not hold them in the first place."""
    a = set(add(to, have)); fx = 'sound/defaultfx.bin'
    if clean(d, to, have): return d
    for n, (p, inner, *_) in add(to, have).items():
        if n.startswith('keys/'): x = kit.piece(have[p], inner); d = d.replace(x, bytes(len(x)))      # an ordinary build holds them in its program
    if fx not in a: return packed(d, a)
    s = kit.samples(kit.piece(d, fx)); s[2] = s[3]; return kit.with_files(packed(d, a), {fx: kit.bank(s)})
STOPPED = {'2719affa539421cf1d0295c69a1e5d656281a3aae31c930b05a196e1defc5b10': 'the first kit of 24 December 2026 (out-0.1): its loader still holds 13 files that are not ours'}      # sha256 of a program that must never go out: why
STOPPED['bc218a56619e561cc567c318bc53da6833e6a042f8501a64dd5b6a68e42eae68'] = 'this old BOOT.NDS can hang when applying or reverting an update'
HOME = '_nds/nds-bootstrap/home/'
HOME_FILES = ('guest.hgi', 'homehop.bin', 'pieces.bin')

def check_home(files):
    """The loader needs the swap program. The cached pages must belong to this Home image."""
    for name in HOME_FILES:
        if name not in files or not files[name].is_file():
            sys.exit('make_kit: missing ' + HOME + name)
    if files['homehop.bin'].stat().st_size != 0x8000:
        sys.exit('make_kit: homehop.bin must be 32768 bytes')
    guest = files['guest.hgi'].read_bytes()
    pages = files['pieces.bin'].read_bytes()
    if (len(guest) < 20 or guest[:4] != b'HGI1' or not 32 <= len(pages) <= 0x40000
            or pages[:8] != b'HGPC\x01\x00\x00\x00' or pages[8:12] != guest[16:20]
            or int.from_bytes(pages[16:20], 'little') != len(pages)):
        sys.exit('make_kit: pieces.bin is incomplete or does not match guest.hgi')

def keys_in(d, have):
    """Any piece of the cards' two tables, wherever it lies: 64 bytes every half kilobyte are looked for."""
    return [i + 1 for i, at in enumerate(keys(have)) for x in [kit.piece(have[T + 'settings.srldr'], at)] if any(x[a:a + 64] in d for a in range(0, len(x) - 64, 512))]
DESK = os.environ.get('DESK') == '1'      # a kit for trials in the emulator: its menu may know the test key, nothing else is let through; it says so in kit.json, and --check refuses it always
TEST_KEY = bytes.fromhex('fdc5e645fc59d596b1e0a8faec53dc682bf14827d9ec1a38f9953af7e32137b0')
def test_key_in(d):
    """The update test key's public half (everybody can sign with that key), or an update signed with it. A program that knows it would take updates from anybody."""
    return TEST_KEY in d or d[:8] == b'PORCHUP1' and len(d) > 28 and d[28] != 0
def tools_in(d):
    """How often a tool for developers, a product of its own, is named in these bytes. None may be in a release."""
    d = d.lower(); return sum(d.count(x) for x in (b'dev' + b'link', b'dev' + b' link', b'dev' + b'-link', b'dev' + b'_link'))
def check_history(data, version):
    """Read the same table as PorchPack::History, including the per-entry digest."""
    import datetime, hashlib
    def bad(why):
        sys.exit('make_kit: versions.bin ' + why)
    if len(data) < 16: bad('has no header')
    magic, count, pos, size = struct.unpack_from('<4sIII', data)
    if magic != b'PVH1' or not 1 <= count <= 512 or size != len(data) or pos != 16 + 32 * count:
        bad('has a damaged table')
    seen = set()
    prev = 99991231
    for i in range(count):
        name, date, at, n, digest = struct.unpack_from('<16sIII4s', data, 16 + 32 * i)
        try:
            label = name.rstrip(b'\0').decode('utf-8')
            day = datetime.date(date // 10000, date // 100 % 100, date % 100)
            body = data[at:at + n]
            text = body.decode('utf-8')
        except ValueError:
            bad('has an invalid date or text')
        if not label or name[-1] or '\0' in label or label in seen or date > prev:
            bad('has an invalid version list')
        if i == 0 and label != version: bad('does not match the kit version')
        if at != pos or not 1 <= n <= 4095 or len(body) != n or hashlib.sha256(body).digest()[:4] != digest:
            bad('has a damaged entry')
        head = f'# {label} {day.isoformat()}\n'
        if not text.startswith(head) or not text[len(head):].strip() or not text.endswith('\n'):
            bad('has an invalid heading or empty description')
        pos += n
        prev = date
        seen.add(label)
    if pos != size: bad('has extra data')

def same_list(folder, files):
    """The signed list in a kit names exactly the kit's own files, or the DSi would take its own Porchlight for a changed one."""
    f = next((f for f in files if f['to'] == kit.LISTED), None)
    if f is None: sys.exit('make_kit: no signed list (%s): a DSi with this kit could never update itself' % kit.LISTED)
    d = (Path(folder) / 'files' / f['from']).read_bytes(); v = kit.own_version(d)
    if v is None: sys.exit('make_kit: %s is damaged' % kit.LISTED)
    want = {x['to']: x['made'] for x in files if not x.get('take') and not x.get('changes') and x['to'] not in (kit.BOOT, kit.LISTED)}
    if {n: s for n, (_, s) in v[2].items()} != want: sys.exit('make_kit: the signed list is another version\'s: ' + ', '.join(sorted(n for n in {*want, *v[2]} if want.get(n) != v[2].get(n, (0, None))[1])))
    return d, v
def add_list(folder, signed):
    """A finished kit gets its signed list (tools/make_update.py makes that from the kit itself). It is the kit's first file."""
    folder = Path(folder); k = json.loads((folder / 'kit.json').read_text('utf-8')); d = Path(signed).read_bytes()
    if any(f['to'] == kit.LISTED for f in k['files']): sys.exit('make_kit: this kit has its list already')
    files = [{'to': kit.LISTED, 'from': 'version.lst', 'sum': kit.sha(d), 'made': kit.sha(d)}, *k['files']]; (folder / 'files/version.lst').write_bytes(d); _, v = same_list(folder, files)
    if v[0] != k['version'].removeprefix('desk only, '): sys.exit('make_kit: the signed list is for %s, the kit is %s' % (v[0], k['version']))
    (folder / 'kit.json').write_text(json.dumps({**k, 'files': files}, indent=1), 'utf-8')
def check(folder, official):
    """A finished kit: whole, none of the stopped ones, no bytes of other people's files in it, and nothing of the developers' tool."""
    folder = Path(folder); have = {n: (Path(official) / n).read_bytes() for n in SOURCES}
    if not (folder / 'kit.json').is_file(): sys.exit('make_kit: %s is no kit, or one that was stopped' % folder)
    manifest = json.loads((folder / 'kit.json').read_text('utf-8'))
    if manifest.get('desk') is not None: sys.exit('make_kit: made with DESK=1, for trials at the desk: this kit never goes out')
    named = ['%s (%d)' % (p.relative_to(folder), tools_in(p.read_bytes())) for p in sorted(folder.rglob('*')) if p.is_file() and tools_in(p.read_bytes())]
    if named: sys.exit("make_kit: the developers' tool is still named in: " + ', '.join(named))
    open_ = [p.relative_to(folder).as_posix() for p in sorted(folder.rglob('*')) if p.is_file() and test_key_in(p.read_bytes())]
    if open_: sys.exit('make_kit: the test key for updates, which everybody has, is known to: ' + ', '.join(open_))
    locked = [p.relative_to(folder).as_posix() for p in sorted(folder.rglob('*')) if p.is_file() and keys_in(p.read_bytes(), have)]
    if locked: sys.exit("make_kit: Nintendo's tables for game cards are still in: " + ', '.join(locked))
    files = manifest['files']
    names = [f['to'].casefold() for f in files]
    if len(set(names)) != len(names): sys.exit('make_kit: repeated destination')
    check_home({f['to'][len(HOME):]: folder / 'files' / f['from'] for f in files
                if f['to'].startswith(HOME) and f.get('from') and not f.get('take')})
    by_name = {f['to']: f for f in files}
    if T + 'updates.srldr' in by_name and same_list(folder, files)[0][28]: sys.exit('make_kit: the signed list is signed with the test key')
    for required in (TITLE, kit.BOOT, T + 'extras/start.bin', T + 'dsimenu.srldr',
                     B, '_nds/nds-bootstrap-nightly.nds', T + 'settings.srldr', T + 'manual.srldr',
                     T + 'gameinfo/versions.bin', T + 'gameinfo/groups.bin'):
        entry = by_name.get(required, {})
        if not entry.get('from') or entry.get('take'):
            sys.exit('make_kit: missing required component ' + required)
    backup = T + 'extras/boot-title.nds'
    if by_name.get(backup, {}).get('take') != kit.BOOT:
        sys.exit('make_kit: missing original startup program ' + backup)
    if not by_name[T + 'extras/start.bin'].get('changes') or files[-1]['to'] != kit.BOOT:
        sys.exit('make_kit: keep the startup marker writable and install BOOT.NDS last')
    for f in files:
        if '/caseinside/' in '/' + f['to'].lower(): sys.exit('make_kit: %s is a picture of a real card label, other people\'s work' % f['to'])
        if f.get('take'): continue
        payload = folder / 'files' / f['from']
        if not payload.is_file(): sys.exit('make_kit: missing file ' + f['from'])
        d = payload.read_bytes(); s = kit.sha(d)
        if s in STOPPED: sys.exit('make_kit: %s must not go out: %s' % (f['from'], STOPPED[s]))
        if s != f['sum']: sys.exit('make_kit: %s is not the file this kit was made with' % f['from'])
        if f['to'] == T + 'gameinfo/groups.bin': check_groups(d)
        if f['to'] == T + 'gameinfo/versions.bin': check_history(d, manifest.get('version'))
        if f['to'] == TITLE:
            if f.get('add') != add(TITLE, have): sys.exit('make_kit: incomplete title file list')
            check_title(d)
        a = add(f['to'], have); still = theirs(d, f['to'], have) if a else []
        if still: sys.exit('make_kit: %s still holds the bytes of %d files that are not ours: %s' % (f['from'], len(still), ', '.join(still[:5])))
    # Rehearse Setup in memory. An intact file can still have a broken recipe.
    try:
        info = kit.read_kit(folder)
        ready = kit.finished(Path(official), info, None)
        for f in files:
            if kit.sha(ready[f['to']]) != f['made']:
                sys.exit('make_kit: damaged result for ' + f['to'])
    except (kit.Fail, KeyError, ValueError, TypeError) as e:
        sys.exit('make_kit: cannot assemble the installed files: ' + str(e))

def check_groups(data):
    # Only the title/series table reproduced from the public catalog can ship.
    if data[:12] != b'TWGROUP1' + bytes(4) or kit.sha(data) != '7b1444af0320dae9fbc92f58d89b6c7874915e0ad640fb59657d92a0336e5b77':
        sys.exit('make_kit: groups.bin is not the public title table')

def check_title(d):
    names = set(kit.files_in(d))
    if 'languages/en/language.ini' not in names or any(not n.startswith('languages/') for n in names):
        sys.exit('make_kit: supply the public title build with only its language files')
    en = kit.piece(d, 'languages/en/language.ini')
    if not all(s in en for s in (b'RESET_CARD_FULL=', b'RESET_CHECK_CARD=')):
        sys.exit('make_kit: title is missing its card recovery messages')

def make(built, official, out, version):
    title = Path(built) / TITLE[5:]
    if not title.is_file(): sys.exit('make_kit: missing startup component ' + TITLE)
    check_title(title.read_bytes())
    check_home({name: Path(built) / HOME[5:] / name for name in HOME_FILES})
    out = Path(out); (out / 'files').mkdir(parents=True); have = {n: (Path(official) / n).read_bytes() for n in SOURCES}; files = []
    # the loader goes on under both names, so that it is ours whichever the Settings say; the menu goes last, so a card pulled out half way still starts the old one
    for to, src in ((B, '_nds/nds-bootstrap-nightly.nds'), ('_nds/nds-bootstrap-nightly.nds',) * 2, *[((HOME + name),) * 2 for name in HOME_FILES], (T + 'gameinfo/library.pack',) * 2, (T + 'gameinfo/groups.bin',) * 2, (T + 'gameinfo/library-credits.md',) * 2, *([(T + 'gameinfo/versions.bin',) * 2] if (Path(built) / 'TWiLightMenu/gameinfo/versions.bin').is_file() else []), *([(T + 'updates.srldr',) * 2] if (Path(built) / 'TWiLightMenu/updates.srldr').is_file() else []), (T + 'manual.srldr',) * 2, (T + 'settings.srldr',) * 2, (TITLE,) * 2, (T + 'dsimenu.srldr',) * 2):
        if to == T + 'gameinfo/groups.bin': check_groups((Path(built) / src[5:]).read_bytes())
        d = (Path(built) / src[5:]).read_bytes(); name = Path(src).name; inside = kit.files_in(d) if to.endswith(('.nds', '.srldr', '.NDS')) else {}; a = add(to, have, inside)
        both = [n for n in a if n in inside and n != 'sound/defaultfx.bin']
        if both: sys.exit('make_kit: %s still carries %d files that are not ours: %s' % (src, len(both), ', '.join(both[:5])))
        still = theirs(d, to, have) if a else []
        if still: sys.exit('make_kit: %s still holds the bytes of %d files that are not ours: %s' % (src, len(still), ', '.join(still[:5])))
        if keys_in(d, have): sys.exit("make_kit: Nintendo's tables for game cards are still in " + src)
        if test_key_in(d) and not DESK: sys.exit('make_kit: the test key for updates, which everybody has, is known to ' + src)
        (out / 'files' / name).write_bytes(d); more = {}
        for n, (p, i, *some) in a.items(): more[n] = kit.mixed(d, n, kit.piece(have[p], i), some[0]) if some else kit.piece(have[p], i)
        if 'graphics/font/rename.nftr' in more: more['graphics/font/rename.nftr'] = kit.rename_font(more['graphics/font/rename.nftr'])
        files.append({'to': to, 'from': name, 'sum': kit.sha(d), 'made': kit.sha(kit.with_files(d, kit.filled(d, more)) if more else d), **({'add': a} if a else {})})
    boot = kit.at(Path(built).parent, kit.BOOT)
    if boot:                                                      # the new start: the menu without the title program first. Its own old one goes beside it, the mark is empty; BOOT.NDS itself goes last
        d = boot.read_bytes(); mark = bytes(4096) + b'TWLSTART' + bytes([1, 1, 0, 0, 254, 254, 255, 255]); mark += bytes(8192 - len(mark)); have[kit.BOOT] = (Path(official) / kit.BOOT).read_bytes()
        if keys_in(d, have): sys.exit("make_kit: Nintendo's tables for game cards are still in " + kit.BOOT)
        if d == have[kit.BOOT]: sys.exit('make_kit: BOOT.NDS is the official one, not ours')
        for name, x in (('start.bin', mark), (kit.BOOT, d)): (out / 'files' / name).write_bytes(x)
        files.insert(-1, {'to': T + 'extras/boot-title.nds', 'take': kit.BOOT, 'made': kit.sha(have[kit.BOOT])})
        files += [{'to': T + 'extras/start.bin', 'from': 'start.bin', 'sum': kit.sha(mark), 'made': kit.sha(mark), 'changes': True}, {'to': kit.BOOT, 'from': kit.BOOT, 'sum': kit.sha(d), 'made': kit.sha(d)}]
    (out / 'kit.json').write_text(json.dumps({**({'desk': True} if DESK else {}), 'version': 'desk only, ' + version if DESK else version, 'official': {'name': OFFICIAL, 'how': HOW, 'programs': {n: kit.sha(d) for n, d in have.items()}}, 'files': files}, indent=1), 'utf-8')
if __name__ == '__main__':
    if len(sys.argv) == 4 and sys.argv[1] == '--check': check(*sys.argv[2:]); print('this kit may go out:', sys.argv[2]); sys.exit()
    if len(sys.argv) == 4 and sys.argv[1] == '--list': add_list(*sys.argv[2:]); print('the kit has its signed list:', sys.argv[2]); sys.exit()
    if len(sys.argv) != 5: sys.exit(__doc__)
    make(*sys.argv[1:]); print('kit', sys.argv[3])
