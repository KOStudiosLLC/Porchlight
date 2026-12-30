#!/usr/bin/env python3
"""Make a ten-second menu preview from your own DS game file.

  dsclip.py GAME.nds OUT_FOLDER [--minutes 16] [--seed 1] [--sheet PICTURE.png] [--still FOLDER] [--anyway]

It watches the game's opening, then plays by itself, trying buttons and the pen and keeping to what brings new pictures.
From all that it takes the title for a second and the four liveliest different scenes. Nothing is downloaded or sent, and the game file is only read.
--still puts the title as a standing picture into FOLDER, also when no clip is written: 0.bin for the menu, 0.png to look at.
Exit code 0: clip written ("doubtful" on a line of its own when it is likely a poor one). 1: something failed, with the reason. 2: too few lively scenes; no clip written (--anyway writes it)."""
import sys, argparse, platform, struct, subprocess, tempfile
from pathlib import Path
import numpy as np, lz4.block
sys.path.insert(0, str(Path(__file__).resolve().parent)); import clip, player, chooser; np.seterr(all='ignore')          # some builds of numpy warn about sums that are right
W, H, STEP = 256, 192, 3                     # one picture every three DS frames
KEY = dict(zip('A B SELECT START RIGHT LEFT UP DOWN R L X Y'.split(), (1 << i for i in range(12))))
class Fail(Exception): pass

class Console:
    def __init__(self, prog, rom):
        self.dir = tempfile.TemporaryDirectory(prefix='dsclip-'); self.buf = Path(self.dir.name) / 'pictures'
        self.p = subprocess.Popen([str(prog), str(rom), str(self.buf)], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        self.pics = []; self.small = []; self.info = []; self.at = []; self.audio = []; self.samples = 0; self.breaks = [0]; self.now = np.zeros((2, H, W), '<u2'); self.file = None; self.keep = open(Path(self.dir.name) / 'kept', 'w+b'); self.end = 0
    def read(self, n):
        b = self.p.stdout.read(n)
        if len(b) != n: raise Fail('the emulator stopped (code %s)' % self.p.wait())
        return b
    def run(self, frames, keys=0, pen=None):  # frames: a multiple of STEP; returns the numbers of the new pictures
        x, y = pen or (-1, 0); first = len(self.pics)
        try: self.p.stdin.write(b'run %x %d %d %d %d\n' % (keys, x, y, frames, STEP)); self.p.stdin.flush()
        except BrokenPipeError: raise Fail('the emulator stopped (code %s)' % self.p.wait())
        size, n = struct.unpack('<2I', self.read(8)); self.file = self.file or open(self.buf, 'rb', buffering=0); self.file.seek(0); b = self.file.read(size); o = 0
        if len(b) != size: raise Fail('the picture file is short')
        for _ in range(frames // STEP):
            pic = list(self.pics[-1]) if self.pics else [None, None]; changed = False
            for s in (0, 1):
                m = np.unpackbits(np.frombuffer(b, np.uint8, 24, o), bitorder='little').astype(bool); k = int(m.sum()); o += 24
                if k or pic[s] is None: self.now[s][m] = np.frombuffer(b, '<u2', k * W, o).reshape(k, W); o += k * W * 2; raw = self.now[s].tobytes(); z = lz4.block.compress(raw, store_size=False); self.keep.seek(self.end); self.keep.write(z); pic[s] = (self.end, len(z), hash(raw)); self.end += len(z); changed = True
            if changed: q = self.now[:, 4::8, 4::8]; self.small.append(np.stack([q & 31, q >> 5 & 31, q >> 10 & 31], -1).astype(np.int8))
            else: self.small.append(self.small[-1])
            self.pics.append(pic); self.info.append(b[o:o + 64]); o += 64
        self.audio.append(np.frombuffer(b, '<i2', n * 2, o).reshape(-1, 2).mean(1).astype(np.float32) / 32768)
        self.at += [self.samples + n * i * STEP // frames for i in range(frames // STEP)]; self.samples += n
        return range(first, len(self.pics))
    def slot(self, word, n):                  # word: save or load; after a load the pictures no longer join up
        self.p.stdin.write(b'%s %d\n' % (word.encode(), n)); self.p.stdin.flush()
        if self.read(1) != b'\1': raise Fail('the emulator could not %s its state' % word)
        if word == 'load': self.breaks.append(len(self.pics))
    def picture(self, i, s): o, n, _ = self.pics[i][s]; self.keep.seek(o); return np.frombuffer(lz4.block.decompress(self.keep.read(n), uncompressed_size=W * H * 2), '<u2').reshape(H, W)
    def stop(self):
        if self.p.poll() is None: self.p.kill()
        self.p.wait(); self.file and self.file.close(); self.file = None
    def close(self): self.stop(); self.keep.close(); self.dir.cleanup()

def trace(path, c, me):
    k = range(0, len(c.pics), 20); T = np.stack([np.stack([c.picture(i, s)[1::2, 1::2] for s in (0, 1)]) for i in k])
    np.savez_compressed(path, thumbs=T, small=np.stack(c.small), info=np.frombuffer(b''.join(c.info), np.uint8).reshape(-1, 64), breaks=c.breaks, steered=np.array(me.steered or [(0, 0, 0, 0)], float), opening=me.opening, log=np.array(['%d %s' % x for x in me.log]))

def recorder(here):                        # the one for this computer, out of those that build.sh makes
    names = {'win32': ['dsclip-record.exe'], 'darwin': ['dsclip-record-mac']}.get(sys.platform, ['dsclip-record-linux'] if platform.machine().lower() in ('x86_64', 'amd64') else [])
    return next((here / d / n for d in ('programs', '.') for n in names if (here / d / n).is_file()), None)

def picture(p):                            # 15-bit colours, red in the low bits -> a picture to look at
    from PIL import Image
    p = p.astype(int); return Image.fromarray((np.stack([p & 31, p >> 5 & 31, p >> 10 & 31], -1) * 255 // 31).astype(np.uint8))

def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument('game', type=Path); a.add_argument('out', type=Path)
    a.add_argument('--minutes', type=float, default=16); a.add_argument('--seed', type=int, default=1); a.add_argument('--sheet', type=Path); a.add_argument('--still', type=Path); a.add_argument('--recorder', type=Path)
    a.add_argument('--anyway', action='store_true', help='write the clip even if it is mostly menus')
    a.add_argument('--trace', type=Path, help='for the maker\'s own tests: small pictures and a diary of the whole run')
    a = a.parse_args(); here = Path(__file__).resolve().parent; name = a.game.name[:-4] if a.game.name.lower().endswith('.nds') else a.game.name
    prog = a.recorder or recorder(here)
    if prog is None: raise Fail('there is no recorder for this kind of computer here, see README.md')
    if not a.game.is_file(): raise Fail('no such game file: %s' % a.game)
    if a.minutes < 2: raise Fail('--minutes must be 2 or more')
    c = Console(prog, a.game)
    try:
        print('playing', flush=True); me = player.Player(c, np.random.default_rng(a.seed)); me.go(int(a.minutes * 3600)); c.stop()
        if a.trace: trace(a.trace, c, me)
        film = chooser.Film(np.stack(c.small), c.breaks, me.steered, me.opening, lambda i, s: c.picture(i, s)[1::2, 1::2]); shots, found = chooser.choose(film, a.anyway)
        if a.still and (t := chooser.title(film)): a.still.mkdir(parents=True, exist_ok=True); p = c.picture(t[0] + chooser.TITLE // 2, t[1]); (a.still / '0.bin').write_bytes((p | 0x8000).astype('<u2').tobytes()); picture(p).save(a.still / '0.png')
        if not shots: print('%s: %s: too little for a good preview; no clip written. Try --seed 2 or more --minutes, or --anyway to write it and look yourself.' % (name, found), file=sys.stderr); return 2
        x = np.concatenate(c.audio); F = [c.picture(i + k, s) for i, s, n, _ in shots for k in range(n)]; at = c.at + [c.samples]; print(found, '|', ' '.join('%s@%d' % (k, i) for i, s, n, k in shots)); doubt = chooser.sure(film, shots) < chooser.SURE
        if doubt: print('doubtful')
    finally: c.close()
    pv, wav = clip.write(a.out, name, F, [clip.cut(x, at[i], at[i + n], n * STEP) for i, s, n, _ in shots], [n * STEP for i, s, n, _ in shots])
    if a.sheet:
        from PIL import Image
        im = Image.new('RGB', (5 * W, H))
        for k in range(5): im.paste(picture(F[8 + k * 45]), (k * W, 0))
        im.save(a.sheet)
    print('%s\n%s' % (pv, wav)); return 0
if __name__ == '__main__':
    try: sys.exit(main())
    except (Fail, ValueError, OSError) as e: sys.exit('dsclip: %s' % e)
