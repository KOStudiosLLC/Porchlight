"""A memory card on this computer, the same on Mac, Windows and Linux: which cards there are, and writing to one so that a file is
there whole or not at all. Standard library only, Python 3.9 or newer.

    cards() -> [Card]       the cards that are in, the likely ones first
    top(text) -> Path       what somebody typed or dropped on the window; raises Fail when it is no card's top folder
    write(card, name, data) puts one file on the card, whole or not at all; name is 'folder/file' below the card's top
    copy(card, name, source) the same from a file, without holding it in memory; gives its sha256
    drop(card, name)        takes one file away, and the folders that are empty then"""
import hashlib, os, re, shutil, string, subprocess, sys
from pathlib import Path
PART = '_nds/TWiLightMenu/part.tmp'          # beside everything we write, so that putting it in place is one step
ROOM = 1 << 20                                # left free on the card
SYSTEM = {'system volume information', '$recycle.bin', 'found.000', 'lost.dir', 'nintendo dsi', 'nintendo 3ds', 'private', 'dcim', 'android',
          'title', 'ticket', 'sys', 'shared1', 'shared2', 'import', 'progress', 'photo', 'tmp', 'hiya'}    # top folders of consoles, cameras and computers: no games of a person's in them
class Fail(Exception): pass                  # its text is for the person at the computer

class Card:
    def __init__(self, at, name, ours, size, free): self.at, self.name, self.ours, self.size, self.free = at, name, ours, size, free
    def __str__(self): return '%s (%s, %.0f GB)' % (self.name, self.at, self.size / 1e9)

def places():
    """[(folder, its name)]: whatever could be a card. Only places that can be taken out: never a computer's own disk."""
    if os.name == 'nt':
        import ctypes; k = ctypes.windll.kernel32; k.SetErrorMode(1)       # 1: no window that asks for a card in an empty reader
        for i, c in enumerate(string.ascii_uppercase):
            at = c + ':\\'
            if not k.GetLogicalDrives() >> i & 1 or k.GetDriveTypeW(at) != 2: continue        # 2: can be taken out
            b = ctypes.create_unicode_buffer(261)
            if k.GetVolumeInformationW(at, b, 261, None, None, None, None, 0): yield Path(at), b.value or c + ':'
    elif sys.platform == 'darwin':
        for p in sorted(Path('/Volumes').iterdir()):
            if not p.is_symlink() and os.path.ismount(p): yield p, p.name
    else:
        who = os.environ.get('SUDO_USER') or os.environ.get('USER') or ''
        for up in (Path('/run/media') / who, Path('/media') / who, Path('/media'), Path('/mnt')):
            try: inside = sorted(up.iterdir()) if up.is_dir() else []
            except OSError: continue
            for p in inside:
                if os.path.ismount(p): yield p, p.name

def has(folder, name):
    """The entry of this name, however its letters are written: a card does not tell them apart, a Linux folder does."""
    p = folder / name
    if p.exists(): return p
    try: return next((x for x in folder.iterdir() if x.name.lower() == name.lower()), None)
    except OSError: return None

def system(at):
    """How the card is formatted: 'fat32', 'exfat', 'ntfs' ... in small letters; '' when this computer does not say."""
    try:
        if os.name == 'nt':
            import ctypes; b = ctypes.create_unicode_buffer(64); root = os.path.splitdrive(os.path.abspath(at))[0] + '\\'
            return b.value.lower() if ctypes.windll.kernel32.GetVolumeInformationW(root, None, 0, None, None, None, b, 64) else ''
        if sys.platform == 'darwin':
            out = subprocess.run(['/sbin/mount'], capture_output=True, text=True, errors='replace').stdout.splitlines(); here = os.path.realpath(at)
            while not os.path.ismount(here): here = os.path.dirname(here)
            kind = next((l.rsplit(' (', 1)[1].split(',')[0].rstrip(')') for l in out if l.rsplit(' (', 1)[0].endswith(' on ' + here)), '')
            return {'msdos': 'fat32'}.get(kind, kind)                          # a Mac says msdos for FAT16 too, which a console reads as well
        best = ('', '')
        for l in Path('/proc/mounts').read_text(errors='replace').splitlines():
            _, on, kind = l.split(' ')[:3]; on = re.sub(r'\\([0-7]{3})', lambda m: chr(int(m[1], 8)), on); here = os.path.realpath(at)
            if (here + '/').startswith(on.rstrip('/') + '/') and len(on) >= len(best[0]): best = (on, kind)
        return {'vfat': 'fat32', 'msdos': 'fat32', 'fuseblk': '', 'ntfs3': 'ntfs'}.get(best[1], best[1])
    except (OSError, ValueError, IndexError): return ''

def about(at, name=None):
    d = shutil.disk_usage(at); n = has(at, '_nds'); return Card(at, name or at.name or str(at), bool(n and has(n, 'TWiLightMenu')), d.total, d.free)
def cards():
    out = []; seen = set()
    for at, name in () if os.environ.get('PORCHLIGHT_NO_CARDS') else places():       # for tests: nobody's real card is offered then
        try: c = about(at, name); key = os.stat(at).st_dev
        except OSError: continue
        if key in seen or c.size > 2.2e12 or not os.access(at, os.W_OK): continue             # no card is larger; and one that cannot be written to is none for us
        seen.add(key); out.append((not c.ours, not has(at, '_nds') and not has(at, 'roms'), c.size, str(at), c))
    return [x[-1] for x in sorted(out, key=lambda x: x[:-1])]

def top(text):
    text = text.strip().strip('"\'').strip()
    if sys.platform != 'win32': text = text.replace('\\ ', ' ')             # a folder dropped on a terminal window
    if os.name == 'nt' and len(text) in (1, 2) and text[:1].isalpha() and text[1:] in ('', ':'): text = text[0] + ':\\'     # "E:" alone is not the top of E
    p = Path(text).expanduser()
    if not text or not p.is_dir(): raise Fail('There is no folder "%s".' % text)
    p = p.resolve() if os.name != 'nt' else Path(os.path.abspath(p))
    if p == Path.home() or (p == Path(p.anchor) and os.name != 'nt'): raise Fail('"%s" is this computer\'s own disk, not a card.' % p)
    if os.name == 'nt' and os.path.splitdrive(p)[0].upper() == os.environ.get('SystemDrive', 'C:').upper() and p == Path(p.anchor): raise Fail('"%s" is this computer\'s own disk, not a card.' % p)
    for q in (p, *p.parents):                                              # somebody pointed at "roms" or "_nds": the card is above it
        if q.name.lower() in ('_nds', 'roms') and has(q.parent, q.name): return q.parent
    return p

def inside(name):
    """name as parts below the card. A list on a card is somebody's file: it may not lead out of it."""
    parts = name.split('/')
    if not name or '\\' in name or ':' in name or any(p in ('', '.', '..') or p != p.rstrip('. ') for p in parts): raise Fail('"%s" is not a file on the card' % name)
    return parts
def _open(card, need):
    part = card / PART; part.parent.mkdir(parents=True, exist_ok=True)
    if shutil.disk_usage(card).free < need + ROOM: raise Fail('The card is full: %.1f MB more are needed.' % ((need + ROOM - shutil.disk_usage(card).free) / 1e6))
    return part
def _place(card, name, part):
    to = card.joinpath(*inside(name)); new = []; p = to.parent
    while p != card and not p.exists(): new.append(p); p = p.parent
    to.parent.mkdir(parents=True, exist_ok=True); os.replace(part, to)
    if sys.platform == 'darwin':                                           # a Mac puts a hidden "._name" beside each file and folder it makes on a card
        for q in [to, part, *new]: q.with_name('._' + q.name).unlink(missing_ok=True)
    elif os.name != 'nt':
        try: d = os.open(to.parent, os.O_RDONLY)
        except OSError: return
        try: os.fsync(d)
        except OSError: pass
        finally: os.close(d)
def write(card, name, data):
    inside(name); part = _open(card, len(data))
    with part.open('wb') as f: f.write(data); f.flush(); os.fsync(f.fileno())
    _place(card, name, part)
def copy(card, name, source):
    inside(name); part = _open(card, Path(source).stat().st_size); h = hashlib.sha256()
    with open(source, 'rb') as s, part.open('wb') as f:
        for b in iter(lambda: s.read(1 << 20), b''): f.write(b); h.update(b)
        f.flush(); os.fsync(f.fileno())
    _place(card, name, part); return h.hexdigest()
def drop(card, name, keep=()):
    """keep: folders that stay even when they are empty ('_nds')."""
    p = card.joinpath(*inside(name)); p.unlink(missing_ok=True); p.with_name('._' + p.name).unlink(missing_ok=True); q = p.parent
    while q != card and q.relative_to(card).as_posix() not in keep:
        try: left = [x for x in q.iterdir()]
        except OSError: return
        if any(not x.name.startswith('._') and x.name != '.DS_Store' for x in left): return
        for x in left: x.unlink()
        q.rmdir(); q.with_name('._' + q.name).unlink(missing_ok=True); q = q.parent

def files(card, endings):
    """Every file with one of these endings where a person keeps games: anywhere but in the menu's own, hidden and system folders."""
    todo = [Path(card)]
    while todo:
        d = todo.pop()
        try: names = sorted(os.scandir(d), key=lambda e: e.name)
        except OSError: continue                                           # a folder that cannot be read is passed over, as in the menu
        for e in names:
            low = e.name.lower()
            if low.startswith('.'): continue
            try: folder = e.is_dir(follow_symlinks=False)
            except OSError: continue
            if folder:
                if d == Path(card) and (low == '_nds' or low in SYSTEM): continue
                todo.append(Path(e.path))
            elif low.endswith(endings) and not (d == Path(card) and low in ('boot.nds', 'ntrboot.nds')): yield Path(e.path)     # those two at the top start the menu
