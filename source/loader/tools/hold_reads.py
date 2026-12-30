"""Attribute sectors to *actual* suspension, not the interval from Power to B.
Read-only. For model 3 paired cases. E.g. python3 -B src/tools/hold_reads.py
runs/library-u5/026/load. Only full frames with zero native samples are
excluded. The two partial edge frames are combined; inspect raw logs if the
menu reads in an edge frame. This is timing evidence, never a pass criterion.
"""
import csv
import json
import re
import sys
from collections import Counter
from pathlib import Path


def reads(d):
    with (d/'capture/emulator.log').open(errors='replace') as f:
        for line in f:
            m = re.match(r'\[f=(\d+) .\] SD R (\d+) (\d+)', line)
            if m:
                frame, sector, n = map(int, m.groups())
                for i in range(n):
                    yield frame, sector+i


def compare(d):
    r = json.loads((d/'result.json').read_text())
    tap, shift = r['tap'], r.get('shift')
    if not shift:
        raise ValueError('no shift')
    with (d/'trial/capture/audio-native.tsv').open() as f:
        zeros = [int(row['frame']) for row in csv.DictReader(f, delimiter='\t') if row['n']=='0' and int(row['frame']) >= tap]
    if not zeros or zeros[-1]-zeros[0]+1 != len(zeros) or abs(len(zeros)-shift)>1:
        raise ValueError('no contiguous sample-clock hold')
    lo, hi = zeros[0], zeros[-1]+1
    end = min(r['frames'][0], r['frames'][1]-shift)
    c = [(i,s) for i,s in reads(d/'control') if tap <= i < end]
    trial = [(i,s) for i,s in reads(d/'trial') if tap <= i < end+shift]
    t = [(i if i<lo else i-shift,s) for i,s in trial if not lo<=i<hi]
    a,b = Counter(s for _,s in c), Counter(s for _,s in t)
    return (lo-tap, sum(i<lo for i,_ in trial), len(trial)-len(t), len(c), len(t),
            sum((b-a).values()),sum((a-b).values()), 'exact' if c==t else
            'timing' if [s for _,s in c]==[s for _,s in t] else 'sequence')


if __name__ == '__main__':
    print('case firstZero+ beforeZero duringZero twin trial extra missing comparison')
    for arg in sys.argv[1:]:
        try:
            print(arg, *compare(Path(arg)))
        except ValueError as exc:
            print(arg, 'unscored:', exc)
