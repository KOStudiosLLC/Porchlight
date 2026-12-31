#!/usr/bin/env python3
"""The previews part of helper.py on an invented card, with a stand-in for the preview maker. No game, no internet, no emulator.
    test_previews.py <folder of invented games>"""
import hashlib, json, os, shutil, signal, subprocess, sys, tempfile, time
from pathlib import Path
for x in (sys.stdout, sys.stderr): x.reconfigure(errors='replace')
HERE = Path(__file__).resolve().parent; games = Path(sys.argv[1]); MANUALS = 1      # the last question: a manual? no
def need(ok, what, more=''): print(('ok    ' if ok else 'FAIL  ') + what, flush=True); ok or sys.exit('test failed: %s\n%s' % (what, more))
FAKE = '''import os, sys, time; from pathlib import Path
def after(x): return sys.argv[sys.argv.index(x) + 1]
g, out = Path(sys.argv[1]), Path(sys.argv[2]); seed = int(after('--seed')); n = g.name[:-4]; b = n[0].upper() if n[0].isascii() and n[0].isalnum() else '_'
open(Path(__file__).with_name('calls.txt'), 'a', encoding='utf-8').write('%s|%d|%s\\n' % (n, seed, '--anyway' in sys.argv))
if Path(__file__).with_name('slow').exists():
    import tempfile; Path(tempfile.gettempdir(), 'half').write_bytes(b'x'); Path(__file__).with_name('slow').unlink(); time.sleep(60)
if n.startswith('Rock'): sys.exit('dsclip: the emulator stopped (code 7)')
if not n.startswith('Animal'): Path(after('--still')).mkdir(); Path(after('--still'), '0.bin').write_bytes(b'TITLE' + n.encode()); Path(after('--still'), '0.png').write_bytes(b'png')
if (n.startswith('Korean') or n.startswith('Animal')) and '--anyway' not in sys.argv: print('too little', file=sys.stderr); sys.exit(2)
(out / 'preview' / b / n).mkdir(parents=True); (out / 'preview' / b / n / 'clip.pv').write_bytes(b'TWPV' + ('%s %d' % (n, seed)).encode())
(out / 'gamesfx' / b).mkdir(parents=True); (out / 'gamesfx' / b / (n + '.wav')).write_bytes(b'RIFF' + n.encode())
Path(after('--sheet')).write_bytes(b'png'); print('4 scenes'); n.startswith('GTA') and print('doubtful'); print('a path')'''
USED = ['Animal Something', 'Brand New Game (USA)', 'GTA something', 'Korean Invented', 'Rock Something (USA)', 'StarCatcher']
def tree(at): return {p.relative_to(at).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(at.rglob('*')) if p.is_file() and p.name[:2] != '._'}
with tempfile.TemporaryDirectory(prefix='previews-') as tmp:
    tmp = Path(tmp); card = tmp / 'card'; menu = card / '_nds/TWiLightMenu'; roms = card / 'My Games'; menu.mkdir(parents=True); roms.mkdir(); work = tmp / 'work'
    for n in USED: shutil.copy(games / (n + '.nds'), roms)
    maker = tmp / 'maker/dsclip.py'; maker.parent.mkdir(); maker.write_text(FAKE, 'utf-8'); calls = maker.with_name('calls.txt'); roms_were = tree(roms)
    command = [sys.executable, '-B', str(HERE / 'helper.py'), str(card), '--maker', str(maker), '--work', str(work), '--viewer', 'none']
    def run(*said):
        r = subprocess.run(command, input=''.join(x + '\n' for x in said + ('n',) * MANUALS), capture_output=True, encoding='utf-8'); need('Traceback' not in r.stderr, 'no crash', r.stderr); return r.returncode, r.stdout + r.stderr
    def called(): return calls.read_text('utf-8').splitlines() if calls.exists() else []
    def ours(): return {k for k in tree(menu) if k.startswith(('preview', 'gamesfx'))}
    c, t = run('n'); need(c == 0 and not called() and not ours() and 'about ten minutes a game' in t, 'No: nothing is recorded', t)
    c, t = run('y', '0', 'x', '1', 'q'); need(c == 1 and called() == ['Animal Something|1|False'] and t.count('A number, please') == 2 and not ours(), 'as many as somebody wants; stopped before the choice, nothing is on the card', t)
    # What was recorded is shown without recording again. A game without enough in it and without a title: no picture is offered.
    c, t = run('l', 'n'); need(len(called()) == 1 and 'waiting' in t and 'Title picture' not in t.split('What now?')[1].split('\n')[0] and not ours(), 'the next run shows it and records nothing', t)
    # All others: a good one is kept; a doubtful one gives its title; one refused gives its title after a No; one fails.
    c, t = run('l', 'y', '', 'k', 't', 'y', 't', 'n', 't', 'y', 'n'); have = ours(); names = {n.split('/')[2] for n in have if n.startswith('preview')}
    need(c == 0 and 'Done.' in t and len(called()) == 6, 'a whole round of choosing', t)
    need('This may not be a good one' in t and sorted(Path(n).name for n in have if n.startswith('preview')) == ['0.bin', '0.bin', 'clip.pv'] and len([n for n in have if n.startswith('gamesfx')]) == 1, 'a clip with sound, and two standing titles without', str(have))
    need(all((menu / n).read_bytes().startswith(b'TITLE') for n in have if n.endswith('0.bin')) and 'could not be recorded: dsclip: the emulator stopped (code 7)' in t, 'the standing picture is the title; a failure is said', t)
    brand = t.split('Brand New Game (USA)\n')[-1].split('What now?')[0].split('Keep this one?')[1].split('\n')[0]; need('Title picture' not in brand, 'a clip the maker is sure of is not questioned', brand)
    n = len(called()); c, t = run('l', 'n'); need(c == 0 and len(called()) == n and ours() == have and 'StarCatcher' not in t.split('Previews:', 1)[1], 'a second run: nothing is recorded again, No stays No', t)
    # Again and again: other seeds; after two poor ones it can be shown as it is.
    c, t = run('a', 'a', 's', 'k', 'n'); now = called()[n:]; need([x.split('|')[1:] for x in now] == [['2', 'False'], ['3', 'False'], ['3', 'True']] or [x.split('|')[1:] for x in now] == [['2', 'False'], ['2', 'True']], 'Try again plays differently; then shown anyway', t + str(now))
    need(not [p for p in work.iterdir() if p.is_dir() and len(list(p.iterdir()))], 'nothing is left in the folder on this computer', str(list(work.rglob('*'))))
    # Stopped in the middle of a recording, and closed in the middle of one.
    (roms / 'Lowercase Thing.nds').write_bytes((games / 'Untitled Thing (USA).nds').read_bytes()); before = ours(), tree(roms)
    for how in ('stopped', 'closed'):
        if os.name == 'nt': break
        maker.with_name('slow').write_bytes(b''); p = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8', start_new_session=True); p.stdin.write('y\n'); p.stdin.flush()
        end = time.time() + 20
        while not list(work.glob('porchlight-recording-*/half')) and time.time() < end: time.sleep(.02)
        need(list(work.glob('porchlight-recording-*/half')), 'what the maker keeps meanwhile lies in our folder'); os.killpg(p.pid, signal.SIGINT if how == 'stopped' else signal.SIGKILL); t = p.communicate()[0]
        need((ours(), tree(roms)) == before and (how == 'closed' or p.returncode == 1 and 'Stopped.' in t and 'Traceback' not in t and not list(work.glob('porchlight-recording-*'))), how + ' half way: the card is as it was' + (', nothing is left behind' if how == 'stopped' else ''), t)
    for p in work.glob('porchlight-recording-*'): os.utime(p, (1, 1))
    c, t = run('y', 'k'); need(c == 0 and 'On the card.' in t and not list(work.glob('porchlight-recording-*')), 'the next run records it from the start, and clears what was cut off', t)
    # Renamed homebrew: its standing title goes along. Then its files are only ours to remove.
    if any('StarCatcher' in n for n in have): (roms / 'StarCatcher.nds').rename(roms / 'Catch a Star.nds'); run('n'); need(any('Catch a Star' in n for n in ours()) and not any('StarCatcher' in n for n in ours()), 'a preview follows its renamed program')
    need(set(roms_were.values()) <= set(tree(roms).values()), 'no game was changed')
    r = subprocess.run([sys.executable, '-B', '-S', '-E', str(HERE / 'helper.py'), str(card), '--work', str(work), '--look'], capture_output=True, encoding='utf-8'); need(r.returncode == 0, '--look needs nothing but Python', r.stderr)
print('PASS previews')
