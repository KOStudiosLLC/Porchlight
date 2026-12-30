"""Where the ARM9 of a trial and of its no-tap twin part after the resume.
From build/claude: python3 -B src/tools/trace9cmp.py runs/<trace run>/<case> [frames after the resume, default 120]
Needs a run made on the trace rig (trace_pair.py). Reads the T9 lines: I = interrupt entry (pending & enabled,
pc), W = display register write (address, value, pc), T = timer read. A trial event's time minus the hold
(whole frames x 560190 cycles) equals the twin's when the game's ARM9 timeline is undisturbed. Prints, per game
frame after the resume: events in each, how many line up, the spread of time offsets, and the first events
that are missing, extra or changed. Diagnostic only, never a pass criterion.
"""
import json
import re
import sys
from collections import Counter, defaultdict
from difflib import SequenceMatcher
from pathlib import Path

FR = 560190
LINE = re.compile(r'\[f=(\d+) .\] T9 (\w) (\d+) (\d+) ([0-9A-F]+) ([0-9A-F]+) ([0-9A-F]+)')


def events(p, lo, hi, kinds):
    out = []
    with (p / 'capture/emulator.log').open(errors='replace') as f:
        for line in f:
            m = LINE.match(line)
            if m and lo <= int(m[1]) < hi and m[2] in kinds:
                out.append((int(m[1]), m[2], int(m[3]), int(m[4]), m[5], m[6], m[7]))
    return out


def main(case, span=120, kinds='IW'):
    d = Path(case)
    r = json.loads((d / 'result.json').read_text())
    R, D, t, b = r['resume_frame'], r['hold_frames'] or r.get('shift'), r['tap'], r['back']
    if R is None:
        R = b + 6
    print(case, 'tap', t, 'B', b, 'resume frame', R, 'hold', D, 'frames')
    for label, lo, hi, shift in (('before the hold', t - 3, t + 3, 0), ('after the resume', R - 2, R + span, D)):
        tr = events(d / 'trial', lo, hi, kinds)
        tw = events(d / 'control', lo - shift, hi - shift, kinds)
        key = lambda e: (e[1], e[4]) if e[1] != 'W' else (e[1], e[4], e[5])
        sm = SequenceMatcher(None, [key(e) for e in tr], [key(e) for e in tw], autojunk=False)
        per = defaultdict(lambda: dict(n=0, deltas=Counter(), pc=0, line=0))
        ia, ic = set(), set()
        first_off = []
        for blk in sm.get_matching_blocks():
            for k in range(blk.size):
                x, y = tr[blk.a + k], tw[blk.b + k]
                ia.add(blk.a + k)
                ic.add(blk.b + k)
                dl = x[2] - y[2] - shift * FR
                g = per[x[0] - shift]
                g['n'] += 1
                g['deltas'][dl] += 1
                g['pc'] += x[6] != y[6]
                g['line'] += x[3] != y[3]
                if (dl or x[6] != y[6]) and len(first_off) < 12:
                    first_off.append((x[0] - shift, x[1], 'line %d/%d' % (x[3], y[3]), x[4], x[5], 'pc %s/%s' % (x[6], y[6]), 'delta %+d' % dl))
        only_t = [e for i, e in enumerate(tr) if i not in ia]
        only_c = [e for i, e in enumerate(tw) if i not in ic]
        print('== %s: trial %d events, twin %d, lined up %d, only in trial %d, only in twin %d' % (
            label, len(tr), len(tw), len(ia), len(only_t), len(only_c)))
        last = None
        for f in sorted(per):
            g = per[f]
            ds = sorted(g['deltas'].items(), key=lambda kv: -kv[1])
            lo_d, hi_d = min(g['deltas']), max(g['deltas'])
            sig = (lo_d, hi_d, g['pc'] > 0, g['line'] > 0)
            if sig != last:
                print('  twin frame %d: %d events, time offset %+d..%+d cycles (most common %+d x%d), other pc %d, other line %d' % (
                    f, g['n'], lo_d, hi_d, ds[0][0], ds[0][1], g['pc'], g['line']))
                last = sig
        if first_off:
            print('  first events off:')
            for e in first_off:
                print('    ', *e)
        for name, lst, sh in (('only in trial', only_t, shift), ('only in twin', only_c, 0)):
            if lst:
                print('  %s (twin frame, kind, line, a, b, pc):' % name)
                for e in lst[:10]:
                    print('    ', e[0] - sh, e[1], e[3], e[4], e[5], e[6])


if __name__ == '__main__':
    a = sys.argv[1:]
    main(a[0], int(a[1]) if len(a) > 1 else 120, a[2] if len(a) > 2 else 'IW')
