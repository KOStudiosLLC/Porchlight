#!/usr/bin/env python3
"""Runs dsclip.py against fake_recorder.py and reads the files back. Needs no game and no emulator. Exits with an error naming the step."""
import sys, os, struct, subprocess, tempfile, wave
from pathlib import Path
import numpy as np, lz4.block
here = Path(__file__).resolve().parent; t = Path(tempfile.mkdtemp(prefix='dsclip-test-')); g = t / 'A Game (USA).nds'; g.write_bytes(b'x' * 1024)
r = t / 'recorder'; r.write_text('#!/bin/sh\nexec "%s" "%s" "$@"\n' % (sys.executable, here / 'fake_recorder.py')); os.chmod(r, 0o755)
def need(ok, what): print(('ok    ' if ok else 'FAIL  ') + what); ok or sys.exit('test failed: ' + what)
def make(out, *more, **env): return subprocess.run([sys.executable, str(here / 'dsclip.py'), str(g), str(t / out), '--minutes', '3', '--recorder', str(r), *more], capture_output=True, text=True, env={**os.environ, **env})
p = make('one', '--still', str(t / 'still')); need(p.returncode == 0, 'a clip is made ' + p.stderr[-300:])
b = (t / 'one/preview/A/A Game (USA)/clip.pv').read_bytes(); need(b[:16] == b'TWPV' + struct.pack('<BBHHHBBH', 1, 20, 200, 256, 192, 8, 6, 0), 'header')
off = struct.unpack_from('<200I', b, 528); size = [struct.unpack_from('<I', b, o)[0] + 4 for o in off]; need(off[-1] + size[-1] == len(b), 'file ends with the last picture')
need(max(size) <= 32768 and max(size[:10]) <= 24576 and sum(size) / 200 <= 26624, 'size limits')
P = [np.frombuffer(lz4.block.decompress(b[o + 4:o + s], uncompressed_size=49152), np.uint8) for o, s in zip(off, size)]
need(all(len(np.unique(q)) > 8 for q in P), 'no blank picture and no list'); need((P[2] == P[15]).all() and not (P[30] == P[40]).all(), 'title first, then movement')
need('4 scenes of play' in p.stdout, 'START, the list of languages, then steering: found by itself: ' + p.stdout.split('\n')[1])
q = np.frombuffer((t / 'still/0.bin').read_bytes(), '<u2'); need(len(q) == 49152 and (q >> 15).all() and (t / 'still/0.png').is_file() and len(np.unique(q)) > 8, 'the title as a standing picture, as the menu reads it')
w = wave.open(str(t / 'one/gamesfx/A/A Game (USA).wav')); need((w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()) == (1, 2, 16000, 160360), 'sound format')
make('two'); need((t / 'two/preview/A/A Game (USA)/clip.pv').read_bytes() == b, 'the same game gives the same clip')
p = make('menus', '--still', str(t / 'still2'), DSCLIP_FAKE='menus'); need((t / 'still2/0.bin').is_file(), 'the title is there also when the clip is refused'); need(p.returncode == 2 and 'too little' in p.stderr and not (t / 'menus').exists(), 'a clip of menus is refused, nothing written (code %d) %s' % (p.returncode, p.stderr[-200:]))
p = make('menus', '--anyway', DSCLIP_FAKE='menus'); need(p.returncode == 0 and (t / 'menus/preview/A/A Game (USA)/clip.pv').is_file(), '--anyway writes it (code %d) %s' % (p.returncode, p.stderr[-200:]))
g.unlink(); p = make('three'); need(p.returncode == 1 and 'no such game file' in p.stderr and not (t / 'three').exists(), 'a missing game is reported, nothing written')
print('all passed; test files in', t)
