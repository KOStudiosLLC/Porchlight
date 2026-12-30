"""Measure screen deltas by fixed game time, not by matching the next image.
From build/claude: python3 -B src/tools/screen_delta.py runs/library-u5/009/active ...
For each screen: different frames, best shifted match (trial earlier = positive),
new hashes, first..last index, median different pixels and affected lines.
The offset search is diagnostic only. Never use it to grant a pass.
"""
import csv
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def hashes(d):
    with (d / 'capture/frames.tsv').open() as f:
        return [(r['top'],r['bottom']) for r in csv.DictReader(f, delimiter='\t')]


def pixels(d, h):
    return np.asarray(Image.open(d / 'capture/screens' / (h + '.png')).convert('RGB'))


def measure(d):
    r = json.loads((d / 'result.json').read_text())
    c, t = d/'control', d/'trial'
    a, b = hashes(c), hashes(t)
    start = r['resume_frame'] or r['back'] + 12
    k = r['shift']
    frames = range(start, min(len(a)+k, len(b)))
    print(d.parent.name+'/'+d.name, r['code'], len(frames), 'shift', k, end=' ')
    for s in range(2):
        diff = [i for i in frames if a[i-k][s]!=b[i][s]]
        if not diff:
            print('same',end=' | ')
            continue
        known = {x[s] for x in a}
        new = sum(b[i][s] not in known for i in diff)
        best, _, off = min((sum(i-k+j>=len(a) or a[i-k+j][s]!=b[i][s] for i in frames),abs(j),j) for j in range(-8,9))
        sizes = []
        for i in diff[::max(1,len(diff)//12)]:
            mask = np.any(pixels(c,a[i-k][s])!=pixels(t,b[i][s]),axis=2)
            sizes.append((mask.sum(),mask.any(axis=1).sum()))
        print('%d %d@%+d new%d +%d..%d %dpx/%dL' % (len(diff),best,off,new,diff[0]-start,diff[-1]-start,*np.median(sizes,axis=0)),end=' | ')
    print()


if __name__ == '__main__':
    for arg in sys.argv[1:]:
        measure(Path(arg))
