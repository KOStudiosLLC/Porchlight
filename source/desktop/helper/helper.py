#!/usr/bin/env python3
"""Box art and previews for the games you added to your card.

    helper.py [CARD]            says what is missing, and asks before it fetches, records or removes anything
    helper.py CARD --look       only looks; writes nothing
    helper.py CARD --tidy       also offers to remove what this program once made for games that are gone
    helper.py CARD --only WORDS only the games whose file name has these words in it
    helper.py CARD --again      asks once more about games you said no to, or that no box art was found for

CARD is the card's top folder, the one with "_nds" in it; without it the cards in this computer are offered. Everything works without this program: the menu draws a box
for a game that has none. It never changes a game, and never a file that it did not make itself or that was changed since: those
are yours. What it made is listed in _nds/TWiLightMenu/helper/made.json.
Box art needs the internet and is fetched only after you say yes. Previews are recorded on this computer from your own game file."""
import argparse, hashlib, importlib.util, json, os, re, shutil, subprocess, sys, tempfile, time
from pathlib import Path
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / 'library')]
import card as disk, identity, library, pack
from card import Fail
MENU = '_nds/TWiLightMenu'
ART = 'art'                                     # the part that fetches box art: a version without the file does not offer it
KEEP = {'%s%s' % (MENU, x) for x in ('', '/caseart', '/coverart', '/preview', '/gamesfx', '/gameinfo', '/helper')} | {'%s/%s/%s' % (MENU, k, c) for k in ('preview', 'gamesfx') for c in '_0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ'}

class Stop(Exception): pass

def bucket(name): return name[0].upper() if re.match('[A-Za-z0-9]', name) else '_'      # gamePreviewBucket()
def stem(file): return file.rsplit('.', 1)[0]
def many(n, one, more=None): return '%d %s' % (n, one if n == 1 else more or one + 's')
def size_of(n): return '%.1f MB' % (n / 1e6) if n >= 1e5 else '%d KB' % -(-n // 1000)

def choose(question, **ways):
    """ways: keep='Keep it' ...; the first letter answers. An empty answer asks again: nothing happens by accident."""
    while True:
        print('%s  %s' % (question, '  '.join('[%s] %s' % (k[0], v) for k, v in ways.items())), flush=True)
        try: said = input('> ').strip().lower()
        except EOFError: raise Stop() from None
        for k in ways:
            if said in (k[0], k): return k
def yes(question): return choose(question, yes='Yes', no='No') == 'yes'

class Made:
    """The files this program made on the card. A file that is not listed, or no longer the same, belongs to the person."""
    def __init__(self, menu):
        self.menu, self.card, self.at = menu, menu.parent.parent, menu / 'helper/made.json'; self.files, self.no_preview, self.no_art = {}, set(), set()
        if not self.at.exists(): return
        try: d = json.loads(self.at.read_text('utf-8')); self.files = {k: tuple(v) for k, v in d['files'].items()}; self.no_preview, self.no_art = set(d['no_preview']), set(d['no_art'])
        except (ValueError, KeyError, TypeError, AttributeError): raise Fail('%s cannot be read. Move it away to start a new list; the files it named then count as yours.' % self.at) from None
        for k, v in self.files.items():
            try: disk.inside(k)
            except Fail: raise Fail('%s names a file outside the menu folder' % self.at) from None
            if len(v) != 3: raise Fail('%s cannot be read. Move it away to start a new list; the files it named then count as yours.' % self.at)
    def _write(self, name, data): disk.write(self.card, '%s/%s' % (MENU, name), data)
    def save(self): self._write('helper/made.json', json.dumps(dict(files=self.files, no_preview=sorted(self.no_preview), no_art=sorted(self.no_art)), indent=0, ensure_ascii=False, sort_keys=True).encode('utf-8'))
    def ours(self, name):
        p = self.menu / name; want = self.files.get(name)
        return bool(want) and p.is_file() and p.stat().st_size == want[1] and hashlib.sha256(p.read_bytes()).hexdigest() == want[0]
    def put(self, name, data, owner):
        """False: a file of the person's is there, and stays; or a card cannot hold such a name."""
        try: disk.inside(name)
        except Fail: return False
        if (self.menu / name).exists() and not self.ours(name): return False
        self.files[name] = (hashlib.sha256(data).hexdigest(), len(data), owner); self.save(); self._write(name, data); return True
    def drop(self, name):
        """Removes one file of ours; a folder of its own goes too when nothing else is in it."""
        if self.ours(name): disk.drop(self.card, '%s/%s' % (MENU, name), KEEP)
        del self.files[name]; self.save()

class Game:
    """One file on the card, and what the menu finds for it (navGameIdentity.cpp, gamePreview.cpp, navBeside.h)."""
    def __init__(self, card, row, word):
        self.file, self.path, self.damaged, self.word = row['file'], card / row['path'], bool(row.get('damaged')), word
        self.stem = stem(self.file); self.dsi_only = row.get('unit') == 3; self.id = row.get('id', '')
        self.apart = apart = '%s-%04X' % (self.id, row.get('header_crc', 0))
        self.sum = '~%04X-%d' % (row.get('header_crc', 0), row['size'])                 # homebrew has no ID: known again by this
        self.key = {'own': self.id, 'copy': apart, 'other': apart}.get(word)             # what its own things are kept under
        self.finds = {'own': [self.id], 'copy': [apart, self.id], 'other': [apart]}.get(word, [])   # and what it is given
        self.owner = self.key or self.sum; self.uses = set(self.finds) or {self.sum}
    def beside(self, ending): return self.path.with_name(self.stem + ending).exists()
    def box(self, menu):
        if any((menu / 'caseart' / (k + '.bin')).exists() for k in self.finds): return 'case'
        return 'cover' if self.beside('.menu.png') or any((menu / 'boxart' / (n + '.png')).exists() for n in [self.file] + self.finds) else ''
    def preview(self, menu):
        return self.beside('.menu.pv') or any((menu / 'preview' / bucket(n) / n / f).exists() for n in [self.stem] + self.finds for f in ('clip.pv', '0.bin', '0.png'))

def title_of(menu, facts, i):
    """The game's name as the menu knows it: its own details file, else the facts file."""
    p = menu / 'gameinfo' / (i + '.ini')
    if p.exists():
        m = re.search(r'^\s*TITLE\s*=[ \t]*(.*?)\s*$', p.read_text('utf-8', 'replace'), re.M)
        if m and m[1]: return m[1]
    return (pack.find(facts, pack.id_key(i)) or {}).get('TITLE', '') if facts else ''

def read(card, menu, made):
    """(games, text of a new copies.txt). A line in a copies.txt that is not ours goes before the rule, as in the menu."""
    rows = library.read_card(card, disk.files(card, library.ENDINGS)); p = menu / 'gameinfo/library.pack'; facts = p.read_bytes() if p.exists() else b''
    if facts[:8] != b'TWFACTS1': facts = b''
    said = {}; name = 'gameinfo/copies.txt'; p = menu / name
    for l in p.read_text('utf-8', 'replace').splitlines() if p.exists() and not made.ours(name) else ():
        m = re.match(r'([A-Z0-9]{4}) ([0-9A-Fa-f]{4}) (own|copy|other)\b', l)
        if m: said[m[1], int(m[2], 16)] = m[3]
    titles = {}
    for r in rows:
        if identity.usable(r.get('id', '')) and not r['homebrew']: titles.setdefault(r['id'], set()).add(r['title'])
    for i, own in titles.items():                                          # no word on this ID: the one title among its files that is a known game's
        known = [t for t in own if facts and t and pack.find(facts, pack.title_key(t), True)]
        titles[i] = title_of(menu, facts, i) or (known[0] if len(known) == 1 else '')
    word = identity.judge(rows, titles)
    fresh = library.copies_text(rows, word)
    return [Game(card, r, said.get((r['id'], r['header_crc']), word[r['path']]) if r['path'] in word else None) for r in rows], fresh

def names(games, all_=False):
    show = sorted((g.stem for g in games), key=str.lower); short = show if all_ else show[:8]
    return ''.join('\n    ' + n for n in short) + ('\n    and %d more' % (len(show) - len(short)) if len(show) > len(short) else '')

def passed(menu, g, e):
    if not menu.is_dir(): raise Fail('the card is gone. Put it in again and start once more; what was done stays done.') from None
    print('    %s is passed over: %s' % (g.stem, e.strerror or e))

def follow(menu, made, games):
    """What we made for homebrew has the file's name. The file has another name now: its things go along."""
    now = {}
    for g in games:
        if not g.key: now.setdefault(g.owner, []).append(g)
    stems = {g.stem.lower() for g in games}; moved = 0
    for name, (_, _, owner) in sorted(made.files.items()):
        old = Path(name).parent.name if name.startswith('preview/') else stem(Path(name).name)
        if owner not in now or old.lower() in stems or not made.ours(name): continue
        g = now[owner][0]; new = name_for(name.split('/')[0], g.stem, Path(name).name)
        try:
            if made.put(new, (menu / name).read_bytes(), owner): made.drop(name); moved += name.startswith('preview/')
        except OSError as e: passed(menu, g, e)
    if moved: print('%s followed its new file name.' % many(moved, 'preview'))

def name_for(kind, name, file='clip.pv'): return 'preview/%s/%s/%s' % (bucket(name), name, file) if kind == 'preview' else 'gamesfx/%s/%s.wav' % (bucket(name), name)

def tidy(menu, made, games, ask):
    here = set().union(*(g.uses for g in games)) if games else set()
    if not here: return
    old = sorted(n for n, v in made.files.items() if v[2] not in here and v[2] != 'card' and (made.ours(n) if ask else (menu / n).exists()))
    if not old: return ask and print('Nothing is left over from games that are gone.')
    print('%s from games no longer on the card, %s.%s' % (many(len(old), 'file is left', 'files are left'), size_of(sum(made.files[n][1] for n in old)), '' if ask else ' They do no harm; --tidy removes them.'))
    if ask:
        print(''.join('    %s\n' % n for n in old), end='')
        if yes('Remove them? Only files this program made are on the list.'):
            for n in old: made.drop(n)
            print('Removed.')

def box_art(menu, made, games, site, wait):
    todo = {}
    for g in games: todo.setdefault(g.id, g)
    print('\nBox art: %s could get a real box from art.gametdb.com. The site is told which games they are. The pictures are other\npeople\'s work: for your own card, not for passing on. One picture is asked for at a time, with %g seconds between them.' % (many(len(todo), 'game'), wait))
    if not yes('Fetch it?'): return
    try: import art
    except ImportError: raise Fail('box art needs Pillow: python3 -m pip install Pillow') from None
    got = 0
    for i, g in sorted(todo.items(), key=lambda x: x[1].stem.lower()):
        try: files = art.files(i, faces) if (faces := art.faces(art.fetch(i, site or art.SITE, wait))) else {}
        except art.Refused as e: print('  The site does not answer as it should (%s). Stopped; the rest can be fetched another day.' % e); break
        except ValueError as e: print('  %s: the picture found is no box (%s)' % (g.stem, e)); files = {}
        if not files: made.no_art.add(i); made.save(); print('  %s: none found, it stays as it is' % g.stem); continue
        for n, data in sorted(files.items(), reverse=True): made.put(n, data, i)          # the case last: it is what the menu looks for
        got += 1; print('  %s: %s' % (g.stem, ', '.join(sorted(faces))))
    print('Box art added for %s.' % many(got, 'game'))

class Studio:
    """Recordings wait in a folder on this computer until somebody has looked at them, so none is made twice."""
    def __init__(self, folder, maker, more): self.folder, self.maker, self.more = folder, maker, more
    def at(self, g, seed, anyway): return self.folder / ('%s-%d%s' % (hashlib.sha256(('%s %s' % (g.owner, g.file)).encode('utf-8')).hexdigest()[:16], seed, 'a' if anyway else ''))
    def ready(self, g, seed, anyway=False): return bool(self.noted(g, seed, anyway))
    def noted(self, g, seed, anyway):
        """(code, words) of what is recorded; None when nothing is, or when the disk was full before the note was whole."""
        try: code, words = json.loads((self.at(g, seed, anyway) / 'done.json').read_text('utf-8')); return code, words
        except (OSError, ValueError, TypeError): return None
    def record(self, g, seed, anyway):
        """(code, words): the maker's own exit code. 0: look.png, clip.pv and sound.wav lie in at(), and "doubtful" is said of a likely poor one. 0 or 2: the
        title as a standing picture too, title.bin and title.png, when the maker found one."""
        to = self.at(g, seed, anyway); done = to / 'done.json'
        if noted := self.noted(g, seed, anyway): return noted
        to.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='porchlight-recording-', dir=self.folder) as t:
            code, said, wrong = self.run([sys.executable, *(['--make-preview'] if getattr(sys, 'frozen', False) else [str(self.maker)]), str(g.path), t, '--seed', str(seed), '--sheet', str(to / 'look.png'), '--still', str(Path(t) / 'title')] + ['--anyway'] * anyway + self.more, t)
            words = 'doubtful' if code == 0 and 'doubtful' in said.split('\n') else (wrong.strip() or said.strip() or 'no word').splitlines()[-1]
            if code == 0:
                clips, sounds = list(Path(t).glob('preview/*/*/clip.pv')), [p for p in Path(t).glob('gamesfx/*/*.wav') if p.name[:2] != '._']
                if len(clips) != 1 or len(sounds) != 1 or clips[0].read_bytes()[:4] != b'TWPV' or not (to / 'look.png').is_file(): self.forget(g, seed, anyway); return 1, 'the recording is incomplete'
                os.replace(clips[0], to / 'clip.pv'); os.replace(sounds[0], to / 'sound.wav')
            elif code != 2: self.forget(g, seed, anyway); return 1, words   # the next run tries again
            for n in ('0.png', '0.bin'):
                if (Path(t) / 'title' / n).is_file(): os.replace(Path(t) / 'title' / n, to / ('title' + n[1:]))
        done.write_text(json.dumps([code, words]), 'utf-8'); return code, words
    def run(self, command, folder):
        """(code, what it said, what it complained about). What it keeps meanwhile lies in the folder, so nothing is left when it is stopped."""
        p = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding='utf-8', errors='replace', env=dict(os.environ, PYTHONUTF8='1', PYTHONIOENCODING='utf-8', TMPDIR=folder, TEMP=folder, TMP=folder))
        try: said, wrong = p.communicate(); return p.returncode, said, wrong
        except BaseException:
            try: p.wait(5)                                                 # Ctrl+C reaches it as well, and it closes its files by itself
            except subprocess.TimeoutExpired: p.kill(); p.wait()
            raise
    def clear(self):
        """What a run left that was cut off: the window closed, the computer off."""
        for p in self.folder.glob('porchlight-recording-*') if self.folder.is_dir() else ():
            if time.time() - p.stat().st_mtime > 86400: shutil.rmtree(p, ignore_errors=True)
    def forget(self, g, seed, anyway):
        to = self.at(g, seed, anyway)
        try:
            for n in ('done.json', 'clip.pv', 'sound.wav', 'look.png', 'title.bin', 'title.png'): (to / n).unlink(missing_ok=True)
            if to.exists(): to.rmdir()
        except OSError: pass                                               # a picture that is still open elsewhere: without done.json the rest counts for nothing
    def settled(self, g, seed):
        for n in range(1, seed + 1): self.forget(g, n, False); self.forget(g, n, True)
    def turned_down(self, g, seed, poor):
        """Another one is wanted: only the word of it stays, so that a later run does not offer this one again."""
        self.forget(g, seed, True); self.forget(g, seed, False); to = self.at(g, seed, False); to.mkdir(exist_ok=True); (to / 'done.json').write_text(json.dumps([-1, poor]), 'utf-8')
    def first(self, g):
        """(the seed to go on with, how many before it had too little in them)"""
        seed, plain = 1, 0
        while (d := self.noted(g, seed, False)) and d[0] == -1: seed += 1; plain += d[1]
        return seed, plain

def show(picture, viewer):
    print('    picture: %s' % picture)
    if viewer == 'none': return
    try:
        if viewer: subprocess.run([viewer, str(picture)])
        elif sys.platform == 'darwin': subprocess.run(['open', str(picture)])
        elif os.name == 'nt': os.startfile(picture)
        else: subprocess.run(['xdg-open', str(picture)])
    except OSError: print('    No program here could show it. Please open that file yourself.')

def how_many(n):
    print('How many now? Type a number, or press Enter for all %d. The others can wait for another day.' % n, flush=True)
    while True:
        try: said = input('> ').strip()
        except EOFError: raise Stop() from None
        if not said or said.isdigit() and int(said): return min(n, int(said or n))
        print('A number, please, or just Enter for all.', flush=True)

def previews(menu, made, games, studio, viewer):
    todo = [(g, seed, False, plain) for g in sorted(games, key=lambda g: g.stem.lower()) for seed, plain in [studio.first(g)]]; kept = 0; studio.clear()
    seen = [t for t in todo if studio.ready(t[0], t[1])]; new = [t for t in todo if t not in seen]
    if seen: print('\nPreviews: %s from last time. Nothing is on the card yet.' % many(len(seen), 'recording is waiting', 'recordings are waiting')); kept += look_through(menu, made, seen, studio, viewer)
    if new:
        print('\nPreviews: %s none. This computer can play each game by itself, without a window, and pick ten seconds with sound.\nThat takes about ten minutes a game. Leave the computer on and this window open. Afterwards you see every one and\nchoose what to keep. Nothing goes on the card before that. Ctrl+C stops; finished recordings are kept for next time.' % many(len(new), 'game has', 'games have'))
        if yes('Record them?'): kept += look_through(menu, made, new[:how_many(len(new))] if len(new) > 3 else new, studio, viewer)
        elif not seen: return
    print('\n%s added.' % many(kept, 'preview'))

def look_through(menu, made, todo, studio, viewer):
    """Records what is not recorded yet, then shows each and asks. Gives how many went on the card."""
    kept = 0
    while todo:
        ready = []; again = []
        for n, (g, seed, anyway, plain) in enumerate(todo, 1):
            if not studio.ready(g, seed, anyway): print('  Recording %d of %d: %s' % (n, len(todo), g.stem), flush=True)
            ready.append((g, seed, anyway, plain) + tuple(studio.record(g, seed, anyway)))
            if ready[-1][4] not in (0, 2): print('    It could not be recorded: %s' % ready[-1][5], flush=True)   # said at once: a run left alone may stop before the end
        for g, seed, anyway, plain, code, words in ready:
            at = studio.at(g, seed, anyway); name = g.key or g.stem; poor = code == 2 or anyway or words == 'doubtful'
            print('\n' + g.stem)
            if code not in (0, 2): print('    It could not be recorded.'); continue
            title = dict(title='Title picture only') if poor and (at / 'title.bin').is_file() and (at / 'title.png').is_file() else {}
            if code == 0:
                show(at / 'look.png', viewer)
                if words == 'doubtful': print('    This may not be a good one. Look closely.')
                ask = 'Keep this one? It should show the game being played, not menus.'; ways = dict(keep='Keep', **title, again='Try again', none='No preview', later='Ask me later', quit='Stop')
            else:
                print('    Not enough happened for a good preview.'); plain += 1
                ask = 'What now?'; ways = dict(again='Try again', **title, **({'show': 'Show it anyway'} if plain >= 2 else {}), none='No preview', later='Ask me later', quit='Stop')
            while (said := choose(ask, **ways)) == 'title':
                show(at / 'title.png', viewer)
                if yes('Use this picture? It stands still and has no sound.'): break
            if said == 'quit': raise Stop()
            if said == 'later': continue
            try:
                if said == 'title' and made.put(name_for('preview', name, '0.bin'), (at / 'title.bin').read_bytes(), g.owner): kept += 1; print('    On the card.')
                if said == 'keep':
                    theirs = [n for n in (name_for('gamesfx', x) for x in [g.stem] + g.finds) if (menu / n).exists() and not made.ours(n)]   # the menu would play that one
                    sound = not theirs and made.put(name_for('gamesfx', name), (at / 'sound.wav').read_bytes(), g.owner)
                    if made.put(name_for('preview', name), (at / 'clip.pv').read_bytes(), g.owner): kept += 1; print('    On the card%s.' % ('' if sound else '; the sound that was there stays'))
            except OSError as e: passed(menu, g, e); continue
            if said == 'none': made.no_preview.add(g.owner); made.save()
            if said == 'show': again.append((g, seed, True, plain))
            elif said == 'again': studio.turned_down(g, seed, anyway or code == 2); again.append((g, seed + 1, False, plain))
            else: studio.settled(g, seed)
        todo = again
        if todo: print()
    return kept

def options(words=None):
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument('card', nargs='?', default='')
    a.add_argument('--look', action='store_true'); a.add_argument('--tidy', action='store_true'); a.add_argument('--again', action='store_true'); a.add_argument('--only', default='')
    a.add_argument('--maker', type=Path, help='dsclip.py, when it is not in the folder "maker" beside this program'); a.add_argument('--recorder', type=Path, help="the maker's recorder, when it is not beside it")
    a.add_argument('--work', type=Path, default=Path.home() / '.ds-menu-helper', help='where recordings wait on this computer'); a.add_argument('--viewer', default='', help='a program that shows a picture; "none" only prints where it is')
    a.add_argument('--art-site', help=argparse.SUPPRESS); a.add_argument('--art-wait', type=float, default=4, help=argparse.SUPPRESS); return a.parse_args(words)

def fronts(card, games):
    """The box fronts the menu shows at once (covers.py). Nothing here is worth stopping for: without them the menu makes its own, one by one."""
    import covers; live = sys.stdout.isatty(); told = []
    def tell(n, of):
        if n == 0 and of > 20: told.append(1); print('\nGetting %s ready for the menu. This takes a minute or two.' % many(of, 'box', 'boxes'), flush=True)
        elif live and told and n % 5 == 0: print('\r  %d of %d' % (n, of), end='', flush=True)
    try: n = covers.update(card, games, tell)
    except (Fail, OSError) as e:
        if not Path(card).is_dir(): raise
        print('\nThe box fronts could not be prepared (%s). The menu makes them by itself.' % e); return
    if live and told: print('\r' + ' ' * 20 + '\r', end='')
    if n: print('%s will show at once in the menu.' % many(n, 'box', 'boxes'))

def cartridges(menu, made, games, o):
    """The labels of cartridges, from pictures beside the games (labels.py)."""
    ends = ('.label.png', '.label.jpg', '.label.jpeg')
    if not any(g.key and g.beside(e) for g in games for e in ends): return
    parts = [n for n, m in (('numpy', 'numpy'), ('Pillow', 'PIL')) if not importlib.util.find_spec(m)]
    if parts: print('\nCartridge labels: to make them from your pictures, Python needs %s, free of charge. Type this in a terminal, then start again:\n    %s -m pip install numpy Pillow' % (many(len(parts), 'more part', 'more parts'), 'py' if os.name == 'nt' else 'python3')); return
    import labels; labels.update(menu, made, games, o.viewer, o.work, sys.modules[__name__])
def pick():
    """The card somebody means, out of those in this computer."""
    while True:
        found = disk.cards()
        for n, c in enumerate(found, 1): print('  [%d] %s%s' % (n, c, ', with the menu' if c.ours else ''))
        print('Which card? Its number, or drag its folder in here and press Enter.' if found else 'No card found. Put it in and press Enter, or drag its folder in here. "q" stops.', flush=True)
        try: said = input('> ').strip()
        except EOFError: raise Stop() from None
        if said.lower() in ('q', 'quit'): raise Stop()
        if said.isdigit() and 1 <= int(said) <= len(found): return found[int(said) - 1].at
        if said and not said.isdigit():
            try: return disk.top(said)
            except Fail as e: print(e)

ENDED = ''      # what is said after "Stopped."
def look_after(o):
    """Everything about the games on one card."""
    global ENDED; ENDED = ' What you kept is on the card.'
    o.card = disk.top(str(o.card)); menu = o.card / MENU
    if not menu.is_dir(): raise Fail('%s has no menu on it yet: the folder "%s" is missing.' % (o.card, MENU))
    made = Made(menu); games, copies = read(o.card, menu, made); picked = [g for g in games if o.only.lower() in g.file.lower()]
    whole = [g for g in picked if not g.damaged]; broken = [g for g in picked if g.damaged]
    box = {g: g.box(menu) for g in whole}; bare = [g for g in whole if not box[g]]; cover = [g for g in whole if box[g] == 'cover' and g.word == 'own']
    silent = [g for g in whole if not g.preview(menu)]
    print('%s on the card%s.' % (many(len(games), 'game or program', 'games and programs') if games else 'No games', ', %d looked at' % len(picked) if o.only else ''))
    if not games: print('  Copy games to it as you like, in folders or not, and start this again.'); return
    if broken: print('  %s incomplete or no game at all; copy again from where you had it:%s' % (many(len(broken), 'file is', 'files are'), names(broken, True)))
    print('  %s no box art; the menu draws a box for them.%s' % (many(len(bare), 'has', 'have'), names(bare, o.look)))
    if cover: print('  %s only the front, without back and spine.%s' % (many(len(cover), 'has', 'have'), names(cover, o.look)))
    print('  %s no preview.%s' % (many(len(silent), 'has', 'have'), names(silent, o.look)))
    if o.look: return
    if o.again: made.no_preview -= {g.owner for g in picked}; made.no_art -= {g.id for g in picked}; made.save()
    follow(menu, made, games)
    old = menu / 'gameinfo/copies.txt'
    if 'gameinfo/copies.txt' in made.files or not old.exists():
        if (not old.exists() or old.read_text('utf-8', 'replace') != copies) and made.put('gameinfo/copies.txt', copies.encode('utf-8'), 'card'): print('Noted for the menu which files are changed copies of a game.')
    tidy(menu, made, games, o.tidy)
    want = [g for g in bare + cover if g.word == 'own' and g.id not in made.no_art]
    if want and importlib.util.find_spec(ART): box_art(menu, made, want, o.art_site, o.art_wait)
    fronts(o.card, games)
    cartridges(menu, made, whole, o)
    want = [g for g in whole if not g.preview(menu) and not g.dsi_only and g.owner not in made.no_preview]
    maker = o.maker or next((p for p in (HERE / 'maker/dsclip.py', HERE / 'dsclip.py') if p.exists()), None)
    parts = [] if o.maker or getattr(sys, 'frozen', False) else [n for n, m in (('numpy', 'numpy'), ('Pillow', 'PIL'), ('lz4', 'lz4')) if not importlib.util.find_spec(m)]
    if want and maker is None: print('\nPreviews: the preview maker is not here (the folder "maker" beside this program), so none can be recorded.')
    elif want and parts: print('\nPreviews: %s none. To record some, Python needs %s, free of charge. Type this in a terminal, then start again:\n    %s -m pip install %s' % (many(len(want), 'game has', 'games have'), many(len(parts), 'more part', 'more parts'), 'py -3' if os.name == 'nt' else 'python3', ' '.join(parts)))
    elif want:
        ENDED = ' What you kept is on the card; recordings nobody looked at yet are used next time.'
        previews(menu, made, list({g.owner: g for g in want}.values()), Studio(o.work, maker, ['--recorder', str(o.recorder)] if o.recorder else []), o.viewer)
    if any(g.key for g in whole):
        parts = [n for n, m in (('numpy', 'numpy'), ('Pillow', 'PIL')) if not importlib.util.find_spec(m)]
        if parts: print('\nManuals: Setup can put a manual into a game\'s box. For that Python needs %s, free of charge. Type this in a terminal, then start again:\n    %s -m pip install numpy Pillow pypdfium2' % (many(len(parts), 'more part', 'more parts'), 'py' if os.name == 'nt' else 'python3'))
        elif yes('\nManuals: put a manual into the box of one of your games?'): import manuals; manuals.ask(menu, made, games, o.viewer, o.work, sys.modules[__name__])
    print('\nDone. Eject the card before you take it out.')

def run(what):
    for s in (sys.stdin, sys.stdout, sys.stderr):                          # a window that lacks a title's letters; a pipe on Windows would take ä for something else
        if s: s.reconfigure(errors='replace', **({} if s.isatty() else {'encoding': 'utf-8'}))
    try: what()
    except (Stop, KeyboardInterrupt): sys.exit('\nStopped.' + ENDED)
    except (Fail, OSError) as e: sys.exit('\nThis did not work: %s' % e)

def main():
    o = options(); o.card = o.card or pick(); look_after(o)
if __name__ == '__main__': run(main)
