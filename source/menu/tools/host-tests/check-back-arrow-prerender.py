#!/usr/bin/env python3
"""Hold the runtime's own trace against the design lane's stored sequence.

Reads what nav_back_arrow_prerender_test wrote (it drove the PRODUCT'S springs
and paint path) and checks three things:

  1. THE PICTURES ARE THEIRS.  Every stored frame, blitted by the product's own
     blit into a clean arena, is the design lane's frame - the same pixels in the
     same place, byte for byte.  Nothing in this lane retouched the art.
  2. THE SEQUENCE IS THEIRS.  For each of the drives the design lane animated,
     the sequence of pictures the runtime shows is the sequence THEIR OWN MODEL
     (round4/src/clips4.py, imported and run here) produces for the same events -
     frame for frame, position for position.  The 75-station build holds each of
     their idle stations for two phase steps, so their station k maps to k // 2;
     that is the lead's memory decision and the only difference allowed.
  3. THE SPRINGS STILL AGREE WITH THE STORED POSES.  On every tick where the
     mapping is index-driven, the pose the product's own springs are at is the
     pose the shown frame was rendered at, exactly.  Where it cannot be exact -
     the idle, which is quantised to stations on purpose - the deviation is
     printed rather than waved at.

Host only. Reads the design packet; writes nothing outside --out.
"""
import argparse
import os
import struct
import sys

# The design lane's packets are frozen evidence and nothing here may write into
# them. Importing their modules would ordinarily leave __pycache__/*.pyc beside
# their sources the first time it runs on a machine that has not run their own
# build - harmless, but still a write into evidence. Set before any import of
# theirs, so it covers the sys.path.insert further down as well.
sys.dont_write_bytecode = True

import numpy as np

W, H = 192, 152
STRIPS = ('idle', 'arrive', 'leave', 'commit', 'gone', 'home', 'grow')
ROUND5 = ('grow',)                 # the strips that come from the round-5 folder
PALETTE = [(0, 0, 0), (5, 8, 17), (9, 13, 22), (12, 18, 26),
           (16, 22, 28), (20, 26, 30), (1, 2, 7), (3, 5, 12)]


def rgb555(c):
    return 0 if c == (0, 0, 0) else 0x8000 | c[0] | (c[1] << 5) | (c[2] << 10)


def load_npz(frames_dir, grow_dir, hold):
    import json
    out = {}
    for n in STRIPS:
        d = np.load(os.path.join(grow_dir if n in ROUND5 else frames_dir, n + '.npz'))
        idx, rect = d['index'], [int(v) for v in d['rect']]
        poses = json.loads(str(d['poses']))
        if n == 'idle':
            idx, poses = idx[::hold], poses[::hold]
        out[n] = dict(index=idx, rect=rect, poses=poses)
    return out


def check_pixels(dump, data):
    pal = np.array([rgb555(c) for c in PALETTE], dtype=np.uint16)
    with open(dump, 'rb') as f:
        assert f.read(8) == b'NBAFDMP1', 'not a frame dump'
        nstrips = struct.unpack('<I', f.read(4))[0]
        assert nstrips == len(STRIPS), nstrips
        heads = [struct.unpack('<4i', f.read(16)) for _ in range(nstrips)]
        bad = 0
        total = 0
        for s, name in enumerate(STRIPS):
            cx, cy, first, count = heads[s]
            d = data[name]
            assert (cx, cy) == (d['rect'][0], d['rect'][1]), (name, cx, cy, d['rect'])
            assert count == d['index'].shape[0], (name, count, d['index'].shape)
            for i in range(count):
                box = struct.unpack('<4i', f.read(16))
                px = np.frombuffer(f.read(W * H * 2), dtype='<u2').reshape(H, W)
                al = np.frombuffer(f.read(W * H), dtype=np.uint8).reshape(H, W)
                idx = d['index'][i]
                want_px = np.zeros((H, W), np.uint16)
                want_al = np.zeros((H, W), np.uint8)
                h, w = idx.shape
                want_px[cy:cy + h, cx:cx + w] = pal[idx]
                want_al[cy:cy + h, cx:cx + w] = np.where(idx > 0, 31, 0)
                ys, xs = np.nonzero(idx)
                want_box = ((cx + int(xs.min()), cy + int(ys.min()), cx + int(xs.max()) + 1, cy + int(ys.max()) + 1)
                            if len(xs) else (W, H, 0, 0))
                total += 1
                if not np.array_equal(px, want_px) or not np.array_equal(al, want_al):
                    print('  FAIL pixels %s[%d]: %d of %d pixels differ'
                          % (name, i, int((px != want_px).sum() + (al != want_al).sum()), W * H))
                    bad += 1
                elif len(xs) and tuple(box) != want_box:
                    print('  FAIL position %s[%d]: blit reported %r, the art is at %r' % (name, i, box, want_box))
                    bad += 1
    print('%s art: %d stored pictures, each blitted by the product\'s own blit into a clean arena and compared '
          'with the design lane\'s own frame at the design lane\'s own position - %d differ'
          % ('PASS' if not bad else 'FAIL', total, bad))
    return bad


def read_trace(path):
    rows = []
    with open(path) as f:
        head = f.readline().rstrip('\n').split('\t')
        for line in f:
            v = line.rstrip('\n').split('\t')
            rows.append({k: (v[i] if k == 'event' else int(v[i])) for i, k in enumerate(head)})
    return rows


def check_sequence(name, rows, expect, hold):
    """`expect` is the design lane's own timeline: a list of (strip, index) or None."""
    mine = [(STRIPS[r['strip']], r['frame']) for r in rows if r['painted'] and r['strip'] >= 0]
    theirs = [(s, i // hold if s == 'idle' else i) for f in expect if f for s, i in [f]]
    if mine == theirs:
        print('  PASS %-15s %d pictures, frame for frame and place for place' % (name, len(mine)))
        return 0
    n = min(len(mine), len(theirs))
    first = next((k for k in range(n) if mine[k] != theirs[k]), n)
    print('  FAIL %-15s mine %d pictures, theirs %d; first difference at %d: mine %r theirs %r'
          % (name, len(mine), len(theirs), first, mine[first:first + 4], theirs[first:first + 4]))
    return 1


def check_poses(name, rows, navmodel, report):
    """The product's springs against the poses the shown frame was rendered at.

    The design lane built every event strip with the idle phase frozen at 0 (the
    arrow stands still while it arrives, leaves or travels), so for those the two
    must agree EXACTLY: same presence, same turn, same travel in, same pose out.
    The idle is quantised to stations on purpose, so there the gap is the
    quantisation and is printed."""
    worst = {}
    for r in rows:
        if not r['painted'] or r['strip'] < 0:
            continue
        s = STRIPS[r['strip']]
        life = r['backLife'] if s == 'idle' else 0
        want = navmodel.pose_for(-2400, r['presence'], r['turn'], r['travel'], life)
        for field, key in (('yaw', 'stYaw'), ('tilt', 'stTilt'), ('scale', 'stScale'),
                           ('lift', 'stLift'), ('ground', 'stGround'), ('presence', 'stPresence')):
            d = abs(want[field] - r[key])
            if d > worst.get((s, field), -1):
                worst[(s, field)] = d
    # `home` is APPROXIMATE BY THE DESIGN LANE'S OWN RULE: a commit taken back
    # enters the stored strip at the frame whose travel is nearest the spring's
    # and then advances one a tick, so the stored strip (made from a settled
    # travel) and the live spring go their own ways from there. That residual is
    # theirs, not this lane's - the sequence check above already proved the
    # pictures are the ones their model picks - so it is measured, not judged.
    exact = [(k, v) for k, v in sorted(worst.items()) if k[0] not in ('idle', 'home') and v]
    soft = [(k, v) for k, v in sorted(worst.items()) if k[0] in ('idle', 'home') and v]
    report.append((name, exact, soft))
    return exact


def check_press_ticks(name, rows, navmodel):
    """A press landing INSIDE the arrival: every tick, the pose the shown picture
    was rendered at against the pose the springs are at right then.

    On every tick the part-grown grid answers, the two must be EXACTLY equal -
    that is the whole point of storing the arrival's own sizes crossed with the
    commit's own travel steps, rather than something in between. Where the grid
    hands back to the full-presence `commit` strip the arrow is 96% grown or
    more and the rounding is the stored station's; it is printed, never waved
    at."""
    worst_grow, worst_after, after_ticks = 0, 0, 0
    for r in rows:
        if not r['painted'] or r['strip'] < 0:
            continue
        s = STRIPS[r['strip']]
        if s in ('idle',):
            continue
        life = 0
        want = navmodel.pose_for(-2400, r['presence'], r['turn'], r['travel'], life)
        d = max(abs(want[f] - r[k]) for f, k in (('yaw', 'stYaw'), ('tilt', 'stTilt'), ('scale', 'stScale'),
                                                 ('lift', 'stLift'), ('ground', 'stGround'), ('presence', 'stPresence')))
        if s == 'grow':
            worst_grow = max(worst_grow, d)
        elif s == 'commit' and d:
            worst_after = max(worst_after, d)
            after_ticks += 1
    ok = worst_grow == 0
    print('  %s %-12s every part-grown tick exact%s; the hand-over back to the stored travel rounds on '
          '%d tick(s), worst %d of 4096 of presence'
          % ('PASS' if ok else 'FAIL', name, '' if ok else ' - NO, worst %d' % worst_grow, after_ticks, worst_after))
    return 0 if ok else 1


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.normpath(os.path.join(here, '..', '..'))
    design = os.path.normpath(os.path.join(root, '..', 'ds', 'top-nongame-20260916',
                                           'back-arrow-3d-prerender-20260919', 'round4'))
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True, help='where nav_back_arrow_prerender_test wrote its trace')
    ap.add_argument('--design', default=design)
    ap.add_argument('--grow', default=os.path.normpath(os.path.join(design, '..', 'round5-press-during-arrival')))
    ap.add_argument('--hold', type=int, default=2, help='design-lane stations per stored station')
    a = ap.parse_args()

    data = load_npz(os.path.join(a.design, 'frames'), os.path.join(a.grow, 'frames'), a.hold)
    fails = check_pixels(os.path.join(a.out, 'frames.dump'), data)

    sys.path.insert(0, os.path.join(a.design, 'src'))
    import clips4                                        # the design lane's own player
    import navmodel                                      # and their port of these springs
    clips4.STRIPS = clips4.Strips()

    # Their own state machine, driven by their own clip scripts. build_timeline()
    # is not used: it doubles `dash` for the video and starts `idle` one phase
    # step earlier than its own rest branch does, both presentation choices.
    # timeline() IS the mapping, and it is what a runtime has to reproduce.
    print('sequence, against the design lane\'s own model run here:')
    report = []
    for name in ('idle', 'arrive', 'dash', 'interrupted', 'dash-worstphase'):
        rows = read_trace(os.path.join(a.out, 'trace-%s.tsv' % name))
        if name == 'idle':
            theirs = clips4.timeline({}, 600, 'rest')
        else:
            events, total, start = clips4.CLIPS[name]
            theirs = clips4.timeline(events, total, start)
        fails += check_sequence(name, rows, theirs, a.hold)
        check_poses(name, rows, navmodel, report)
    # No design-lane counterpart: the arrow is dropped mid-arrival.
    rows = read_trace(os.path.join(a.out, 'trace-scroll-past.tsv'))
    seq = [(STRIPS[r['strip']], r['frame']) for r in rows if r['painted'] and r['strip'] >= 0]
    print('  NOTE scroll-past     no design-lane clip covers it; the runtime shows %r' % (seq,))

    # No design-lane counterpart either: the press lands inside the arrival.
    print('a press landing inside the arrival, against the springs (the part-grown grid):')
    for name in ('press-at-3', 'press-at-7', 'press-at-12'):
        fails += check_press_ticks(name, read_trace(os.path.join(a.out, 'trace-%s.tsv' % name)), navmodel)

    print('the product\'s springs, put through the design lane\'s own pose_for, against the pose each shown')
    print('frame was rendered at (yaw and turn in 1/32768 of a turn, scale and ground Q12, lift Q8 screen px):')
    for name, exact, soft in report:
        if exact:
            print('  FAIL %-15s a strip the mapping drives by index is off: %s'
                  % (name, ', '.join('%s %s %d' % (k[0], k[1], v) for k, v in exact)))
            fails += 1
        else:
            print('  PASS %-15s every index-driven tick exact%s' %
                  (name, ('; quantised/approximate strips worst ' +
                          ', '.join('%s %s %d' % (k[0], k[1], v) for k, v in soft)) if soft else ''))

    print('OVERALL: %s' % ('PASS' if not fails else 'FAIL (%d)' % fails))
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
