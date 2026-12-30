#!/usr/bin/env python3
"""Rebuilds the product's fxvocab-P.bin from sounds.py (numpy only) and compares it with a given file.
  rebuild_P.py OUT.bin [FILE-TO-COMPARE]
The pick "P" took seven sounds from directions A and B; their order is banks.json's "P" entry."""
import sys, json, hashlib, pathlib
here = pathlib.Path(__file__).resolve().parent
out, ref = sys.argv[1], (sys.argv[2] if len(sys.argv) > 2 else None)
sys.argv = ['sounds']; sys.path.insert(0, str(here))
import sounds
order = json.load(open(here / 'banks.json'))['P']['order']
data = sounds.bank([sounds.pcm16(sounds.sound(n)) for n in order])
open(out, 'wb').write(data)
print('wrote', out, len(data), 'bytes, sha256', hashlib.sha256(data).hexdigest())
if ref:
    r = open(ref, 'rb').read()
    if data == r: print('IDENTICAL to', ref)
    else:
        n = sum(a != b for a, b in zip(data, r)); print('DIFFERENT from %s: sizes %d and %d, %d bytes differ' % (ref, len(data), len(r), n)); sys.exit(1)
