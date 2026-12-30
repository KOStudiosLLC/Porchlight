#!/usr/bin/env python3
"""The download as a stranger uses it, on a folder that plays the card: test_program.py <download folder> <official TWiLight Menu++, unpacked> <invented games>
Started through its own start file (Windows, Mac, Linux). Standard library only."""
import hashlib, os, shutil, subprocess, sys, tempfile
from pathlib import Path
down, plain, games = (Path(a).resolve() for a in sys.argv[1:4])
for x in (sys.stdout, sys.stderr): x.reconfigure(errors='replace')
def need(ok, what, more=''): print(('ok    ' if ok else 'FAIL  ') + what, flush=True); ok or sys.exit('test failed: %s\n%s' % (what, more))
def tree(d): return {p.relative_to(d).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in d.rglob('*') if p.is_file() and not p.name.startswith('._') and p.name != '.DS_Store'}
START = {'win32': 'Start on Windows.bat', 'darwin': 'Start on Mac.command'}.get(sys.platform, 'start-on-linux.sh')
def start(*keys):
    r = subprocess.run((['cmd', '/c', str(down / START)] if os.name == 'nt' else [str(down / START)]), input='\n'.join(map(str, keys)) + '\n\n', capture_output=True, encoding='utf-8', errors='replace', cwd=tempfile.gettempdir(), timeout=900, env=dict(os.environ, PORCHLIGHT_NO_CARDS='1')); return r.stdout + r.stderr
terms = {p.name: p.read_bytes() for p in (down / 'licences').iterdir()}; page = terms['LICENCES.txt'].decode(); need(all(len(b) > 400 for b in terms.values()) and all(n in terms for n in __import__('re').findall('`([^`/]+[.](?:txt|md))`', page)), 'every licence named is there', sorted(terms))
with tempfile.TemporaryDirectory(prefix='a card & more ') as t:
    t = Path(t).resolve(); new, had = t / 'new card', t / 'Käthes Karte'; new.mkdir(); shutil.copytree(plain, had); shutil.copytree(games, had / 'My Games'); (had / '_nds/TWiLightMenu/settings.ini').write_text('[SRLOADER]\nTHEME = 0\nMINE = 1\n'); before = tree(had)
    s = start(had, 'p', 'n', 'q'); need('has TWiLight Menu++, without' in s and tree(had) == before, 'looking and saying no changes nothing', s)
    s = start(had, 'p', 'y', 'q'); now = tree(had); need('is on the card. Eject it' in s and all(now[n] == h for n, h in before.items() if n != 'BOOT.NDS' and not n.startswith('_nds/') or n.endswith('.ini')) and now['BOOT.NDS'] == hashlib.sha256((down / 'kit/files/BOOT.NDS').read_bytes()).hexdigest(), 'put on; games and settings untouched', s)
    s = start(had, 'p', 'q'); need('There is nothing to do' in s, 'a second time there is nothing to do', s)
    s = start(had, 'g', 'n', 'n', 'n', 'q'); need('23 games and programs' in s and 'Traceback' not in s, 'looks after games in a folder of any name', s)
    s = start(had, 't', 'y', 'q'); left = tree(had); need('is off the card' in s and {n: h for n, h in left.items() if '/helper/' not in n and '/gameinfo/' not in n} == before, 'taken off: every file as before', (s, {n for n in left.keys() ^ before.keys()}))
    s = start(new, 'p', t / 'nowhere', plain, 'y', 'q'); on = tree(new); need('is on the card. Eject it' in s and set(tree(plain)) <= set(on), 'an empty card gets both', s)
    s = start(t / 'no such card'); need('There is no folder' in s and 'Traceback' not in s, 'a card that is not there', s)
    start(had, 'p', 'y', 'q'); victim = had / '_nds/TWiLightMenu/dsimenu.srldr'; victim.write_bytes(b'cut'); s = start(had, 'p', 'y', 'q'); need('but not all of it' in s and tree(had)['_nds/TWiLightMenu/dsimenu.srldr'] == now['_nds/TWiLightMenu/dsimenu.srldr'], 'a file that broke is put right', s)
    s = start(had, 't', 'y', 'q'); need(tree(had)['_nds/TWiLightMenu/dsimenu.srldr'] == before['_nds/TWiLightMenu/dsimenu.srldr'], 'and taken off after that, the old menu is there, not the broken file', s)
print('PASS program on', sys.platform, sys.version.split()[0])
