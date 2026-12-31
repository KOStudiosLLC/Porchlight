"""Rare faults of Setup, each on invented folders. No card, no game, no internet."""
import os, struct, sys, tempfile, time, types
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent)); sys.dont_write_bytecode = True
import helper as H, covers as C
bad = 0
def check(what, f):
    global bad
    try: ok = f(); why = ''
    except Exception as e: ok, why = False, ' (%s: %s)' % (type(e).__name__, e)
    print(('ok    ' if ok else 'FAIL  ') + what + why); bad += not ok
with tempfile.TemporaryDirectory() as t:
    t = Path(t); menu = t / 'card/_nds/TWiLightMenu'; menu.mkdir(parents=True); g = types.SimpleNamespace(owner='x', file='x.nds', stem='x', path=t / 'x.nds')
    def dots():
        m = H.Made(menu); m.put('preview/A/ABCD/clip.pv', b'TWPV1', 'ABCD'); no = m.put('preview/T/Tetris Vol./clip.pv', b'TWPV', 'x'); again = H.Made(menu)
        return no is False and set(again.files) == {'preview/A/ABCD/clip.pv'}
    check('a game file whose name ends in a dot does not spoil the list', dots)
    def others():
        work = t / 'work'; names = 'recording-of my band', 'porchlight-recording-abc'
        for n in names: (work / n).mkdir(parents=True); os.utime(work / n, (1, 1))
        H.Studio(work, None, []).clear(); return [(work / n).exists() for n in names] == [True, False]
    check("somebody's own folder recording-... in the work folder stays, what we left goes", others)
    def viewer():
        was = H.sys.platform, H.subprocess.run; H.sys.platform = 'linux'
        def none(*a, **k): raise FileNotFoundError(2, 'No such file', 'xdg-open')
        H.subprocess.run = none
        try: H.show(t / 'look.png', ''); H.show(t / 'look.png', 'gone'); return True
        finally: H.sys.platform, H.subprocess.run = was
    check('a computer without a picture viewer goes on and names the file', viewer)
    def empty():
        s = H.Studio(t / 'work2', t / 'maker.py', []); s.run = lambda *a: (1, '', 'the maker was asked'); to = s.at(g, 1, False); to.mkdir(parents=True); (to / 'done.json').write_bytes(b'')
        return s.first(g) == (1, 0) and not s.ready(g, 1) and s.record(g, 1, False) == (1, 'the maker was asked')
    check('an empty note of a recording counts as not recorded', empty)
    head = lambda n: b'\x89PNG\r\n\x1a\n' + struct.pack('>I4s', n, b'IHDR') + bytes(n + 4)
    check('a cover with a damaged header is passed over', lambda: C.png(head(5)) is None and C.png(head(20)) is None)
print('PASS rare' if not bad else '%d FAILED' % bad); sys.exit(bool(bad))
