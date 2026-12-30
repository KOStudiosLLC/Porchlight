#!/usr/bin/env python3
"""Build the Home guest harness around one .hgi, run it in the emulator rig,
and judge the result.

    run_harness.py --hgi PATH --out DIR [--no-service] [--expect-abort --elf GUEST.elf]
                   [--frames 600] [--press-a 300] [--label NAME]

Steps: make the harness into DIR/build, write DIR/script.emu (A pressed at
--press-a for 6 frames), run ds/emurig with --out DIR/run, then read the
program's no$gba prints from DIR/run/capture/emulator.log. Every "HGH" line is
echoed; DIR/summary.json gets the result, each check, the screen checks made
from the captured pictures (entry display, no foreign frame, bottom dimmed,
pacing, resume) and the frames where the last dimmed game picture, the
guest's first picture, the lit A box, the result band and the first resumed
game picture appear (copies of those PNGs land in DIR).

Exit 0 only when the run matches the mode's expectation:
  normal          HGH RESULT PASS and every screen check PASS
  --no-service    no RESULT line, the guest's picture still on screen at the end
  --expect-abort  HGH RESULT ABORT-CAUGHT with the pc inside the guest's main()
                  (--abort-in NAME: inside that function instead)
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
EMURIG = os.path.abspath(os.path.join(HERE, '../../../../ds/emurig/emurig'))
if not os.path.exists(EMURIG):
    EMURIG = os.environ.get('EMURIG', 'emurig')
NM = '/opt/devkitpro/devkitARM/bin/arm-none-eabi-nm'

LOG_LINE = re.compile(r'^\[f=(\d+) \w\] (HGH .*)$')


def rgb(r5, g5, b5):
    """melonDS's 5-bit to 8-bit expansion (via 6 bits), as the capture shows."""
    return tuple((2 * c) * 4 + ((2 * c) >> 4) for c in (r5, g5, b5))


def dim(c, factor=6):
    """MASTER_BRIGHT down by factor/16 (the supervisor's 0x8006 is factor 6)."""
    return tuple(v - (v * factor) // 16 for v in c)


# probes (x, y) -> expected colour; must match harness.c and hgHello.cpp
GAME_BG, GAME_EDGE = rgb(0, 14, 14), rgb(31, 0, 31)
GAME = [((4, 40), GAME_BG), ((250, 100), GAME_BG), ((128, 1), GAME_EDGE), ((128, 190), GAME_EDGE), ((250, 180), GAME_BG)]
GAME_DIM = [(p, dim(c)) for p, c in GAME]
# guest hello (helloScene.cpp): the backdrop's corners; the resting card = the
# card's left edge at rest plus the B key box at full colour (the motion's last
# frames fade the layout in, so their boxes are lighter); the lit A box.
MOTION_FRAMES = 14
GUEST_BACKDROP = [((4, 4), rgb(3, 4, 10)), ((250, 10), rgb(3, 4, 10)), ((4, 180), rgb(7, 8, 16)),
                  ((250, 185), rgb(7, 8, 16))]
GUEST_CARD = [((63, 50), rgb(19, 20, 24)), ((35, 176), rgb(6, 7, 12))]
A_LIT = [((16, 176), rgb(31, 26, 4))]
BAND_PASS = [((128, 96), rgb(0, 31, 0)), ((4, 40), GAME_BG), ((250, 180), GAME_BG)]
BAND_FAIL = [((128, 96), rgb(31, 0, 0)), ((4, 40), GAME_BG), ((250, 180), GAME_BG)]
BOTTOM_BG = rgb(24, 10, 2)
BOTTOM = [((10, 10), BOTTOM_BG), ((128, 96), BOTTOM_BG), ((245, 185), BOTTOM_BG)]
BOTTOM_DIM = [(p, dim(c)) for p, c in BOTTOM]


def close(a, b, tol=6):
    return all(abs(x - y) <= tol for x, y in zip(a, b))


def matches(img, probes):
    return all(close(img.getpixel(p)[:3], c) for p, c in probes)


def flat(img):
    px = [img.getpixel((x, y))[:3] for x in (8, 128, 248) for y in (8, 96, 184)]
    return all(p == px[0] for p in px)


def classify_top(img):
    if matches(img, GUEST_BACKDROP):
        if matches(img, GUEST_CARD):
            return 'guest-a' if matches(img, A_LIT) else 'guest-card'
        return 'guest-transition'
    if matches(img, BAND_PASS):
        return 'band-pass'
    if matches(img, BAND_FAIL):
        return 'band-fail'
    if matches(img, GAME):
        return 'game'
    if matches(img, GAME_DIM):
        return 'game-dim'
    if flat(img):
        c = img.getpixel((128, 96))[:3]
        return 'black' if max(c) <= 8 else ('white' if min(c) >= 240 else 'flat')
    return 'other'


def classify_bottom(img):
    if matches(img, BOTTOM):
        return 'bottom'
    if matches(img, BOTTOM_DIM):
        return 'bottom-dim'
    return 'other'


def run(cmd, **kw):
    print('+ ' + ' '.join(cmd), flush=True)
    return subprocess.run(cmd, **kw)


def function_at(elf, pc):
    out = subprocess.run([NM, '-S', '-n', '--defined-only', elf], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        parts = line.split()
        if len(parts) != 4 or parts[2] not in ('t', 'T'):
            continue
        addr, size = int(parts[0], 16), int(parts[1], 16)
        if addr <= pc < addr + size:
            return parts[3], pc - addr
    return None, None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--hgi', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--no-service', action='store_true')
    ap.add_argument('--expect-abort', action='store_true')
    ap.add_argument('--elf', help='guest ELF for naming the abort pc (default: the .hgi path with .elf)')
    ap.add_argument('--abort-in', default='main', help='function the abort pc must be in (default main)')
    ap.add_argument('--frames', type=int, default=600)
    ap.add_argument('--press-a', type=int, default=300)
    ap.add_argument('--label', default=None)
    a = ap.parse_args()

    hgi = os.path.abspath(a.hgi)
    out = os.path.abspath(a.out)
    build, rundir = os.path.join(out, 'build'), os.path.join(out, 'run')
    os.makedirs(out, exist_ok=True)
    mode = 'expect-abort' if a.expect_abort else ('no-service' if a.no_service else 'normal')
    label = a.label or 'hgh-' + mode

    # 1. build
    mk = ['make', '-s', '-C', HERE, 'GUEST=' + hgi, 'OUT=' + build]
    if a.no_service:
        mk.append('NO_SERVICE=1')
    if run(mk).returncode != 0:
        print('run_harness: FAIL build')
        return 2
    nds = os.path.join(build, 'harness.nds')

    # 2. script + rig
    script = os.path.join(out, 'script.emu')
    with open(script, 'w') as f:
        f.write('frames %d\nat %d press A 6 as exit-a\n' % (a.frames, a.press_a))
    if os.path.exists(rundir):
        shutil.rmtree(rundir)
    r = run([EMURIG, 'run', '--nds', nds, '--sd', 'fresh:64', '--kind', 'game', '--script', script,
             '--frames', str(a.frames), '--label', label, '--out', rundir],
            stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    log = os.path.join(rundir, 'capture', 'emulator.log')
    if r.returncode != 0 or not os.path.exists(log):
        print('run_harness: FAIL rig exited %d, no log at %s' % (r.returncode, log))
        return 2

    # 3. the prints
    lines, checks, result, abort = [], {}, None, None
    with open(log, errors='replace') as f:
        for raw in f:
            m = LOG_LINE.match(raw.rstrip('\n'))
            if not m:
                continue
            frame, text = int(m.group(1)), m.group(2)
            lines.append({'frame': frame, 'text': text})
            print('[f=%06d] %s' % (frame, text))
            if text.startswith('HGH CHECK '):
                parts = text.split(' ', 4)
                checks[parts[2]] = {'verdict': parts[3], 'values': parts[4] if len(parts) > 4 else '', 'frame': frame}
            elif text.startswith('HGH RESULT '):
                result = {'text': text, 'frame': frame, 'verdict': text.split()[2]}
            elif text.startswith('HGH ABORT '):
                kv = dict(p.split('=', 1) for p in text.split()[2:] if '=' in p)
                abort = {'text': text, 'frame': frame, 'pc': int(kv.get('pc', '0'), 16), 'mode': kv.get('mode'),
                         'spsr': kv.get('spsr'), 'kind': kv.get('kind')}

    # 4. the pictures (and the per-frame picture hashes the rig records)
    from PIL import Image
    cap = os.path.join(rundir, 'capture')
    topdir, botdir = os.path.join(cap, 'frames', 'top'), os.path.join(cap, 'frames', 'bottom')
    frames = sorted(int(n[:-4]) for n in os.listdir(topdir) if n.endswith('.png'))
    kinds, bkinds, thash = {}, {}, {}
    for n in frames:
        with Image.open(os.path.join(topdir, '%06d.png' % n)) as im:
            kinds[n] = classify_top(im.convert('RGB'))
        with Image.open(os.path.join(botdir, '%06d.png' % n)) as im:
            bkinds[n] = classify_bottom(im.convert('RGB'))
    with open(os.path.join(cap, 'frames.tsv')) as f:
        head = f.readline().rstrip('\n').split('\t')
        for row in f:
            v = dict(zip(head, row.rstrip('\n').split('\t')))
            thash[int(v['frame'])] = v['top']

    def first(pred, after=-1, kd=kinds):
        return next((n for n in frames if n > after and pred(kd[n])), None)

    def timeline(kd):
        runs, prev = [], None      # [kind, first, last]
        for n in frames:
            if prev and prev[0] == kd[n] and prev[2] == n - 1:
                prev[2] = n
            else:
                prev = [kd[n], n, n]
                runs.append(prev)
        return runs

    req = next((l['frame'] for l in lines if l['text'].startswith('HGH REQUEST')), None)
    g = first(lambda k: k.startswith('guest'))
    last_guest = None
    if g is not None:
        last_guest = g
        while last_guest + 1 in kinds and kinds[last_guest + 1].startswith('guest'):
            last_guest += 1
    marks = {
        'request_frame': req,
        'entry_frame': req + 1 if req is not None else None,
        'last_dim_first': None,
        'guest_frame_first': g,
        'card_first': first(lambda k: k in ('guest-card', 'guest-a')),
        'a_lit_first': first(lambda k: k == 'guest-a'),
        'last_guest_frame': last_guest,
        'resume_first': last_guest + 1 if last_guest is not None and last_guest + 1 in kinds else None,
        'result_band_first': first(lambda k: k.startswith('band')),
        'last_frame': frames[-1] if frames else None,
        'last_frame_kind': kinds[frames[-1]] if frames else None,
    }
    if g is not None and g - 1 in kinds and kinds[g - 1] == 'game-dim':
        marks['last_dim_first'] = g - 1
    if req is not None and g is not None:
        marks['screen_latency'] = g - (req + 1)    # frames after the entry VBlank's frame

    # screen checks (independent of the program's own prints)
    screen = {}

    def put(name, ok, detail):
        screen[name] = {'verdict': 'PASS' if ok else 'FAIL', 'values': detail}

    if req is not None and g is not None:
        win = [n for n in range(req + 1, g)]
        bad = [(n, kinds[n], bkinds[n]) for n in win if kinds[n] != 'game-dim' or bkinds[n] != 'bottom-dim']
        pre = (kinds.get(req), bkinds.get(req))
        put('screen-entry-display', not bad and pre == ('game', 'bottom'),
            'request frame %d top/bottom=%s; dimmed game frames %s; bad=%s' % (req, pre, win, bad[:5]))
        end = last_guest if last_guest is not None else frames[-1]
        gb = [(n, kinds[n]) for n in range(g, end + 1) if not kinds[n].startswith('guest')]
        put('screen-no-foreign-frame', not gb, 'frames %d-%d all guest pictures; bad=%s' % (g, end, gb[:5]))
        bb = [(n, bkinds[n]) for n in range(req + 1, end + 1) if bkinds[n] != 'bottom-dim']
        put('screen-bottom-dimmed', not bb, 'bottom dimmed frames %d-%d; bad=%s' % (req + 1, end, bb[:5]))
        M = MOTION_FRAMES
        seq = [n for n in range(g, g + M + 1) if n in kinds]
        distinct = len(set(thash.get(n) for n in seq[:M])) == M
        pace_ok = len(seq) == M + 1 and all(kinds[n] == 'guest-transition' for n in seq[:M]) \
            and kinds[seq[M]] in ('guest-card', 'guest-a') and distinct
        put('screen-pacing', pace_ok, 'frames %d-%d: %d distinct motion pictures then the card: %s'
            % (g, g + M, M, [kinds.get(n) for n in seq]))
    if mode == 'normal' and marks['resume_first'] is not None:
        r = marks['resume_first']
        moving = thash.get(r) != thash.get(r + 1)
        put('screen-resume', kinds[r] == 'game' and bkinds[r] == 'bottom' and moving,
            'frame %d top=%s bottom=%s; square moves next frame=%s' % (r, kinds[r], bkinds[r], moving))

    pngs = {}
    for key, name in (('last_dim_first', 'last-dim'), ('guest_frame_first', 'guest-frame'), ('a_lit_first', 'a-lit'),
                      ('result_band_first', 'result-band'), ('resume_first', 'resume')):
        n = marks[key]
        if n is not None:
            dst = os.path.join(out, '%s-%06d.png' % (name, n))
            shutil.copyfile(os.path.join(topdir, '%06d.png' % n), dst)
            pngs[name] = dst
    if marks['last_dim_first'] is not None:
        n = marks['last_dim_first']
        dst = os.path.join(out, 'last-dim-bottom-%06d.png' % n)
        shutil.copyfile(os.path.join(botdir, '%06d.png' % n), dst)
        pngs['last-dim-bottom'] = dst
    for k, v in screen.items():
        print('[screen] %s %s %s' % (k, v['verdict'], v['values']))

    # 5. judge
    why = []
    if mode == 'normal':
        if not result or result['verdict'] != 'PASS':
            why.append('RESULT is %s, want PASS' % (result['text'] if result else 'missing'))
        why += ['%s FAIL' % k for k, v in screen.items() if v['verdict'] != 'PASS']
    elif mode == 'no-service':
        if result:
            why.append('a RESULT line appeared: %s' % result['text'])
        why += ['%s FAIL' % k for k, v in screen.items() if v['verdict'] != 'PASS'
                and k in ('screen-entry-display', 'screen-pacing')]
        if not (marks['last_frame_kind'] or '').startswith('guest'):
            why.append('last frame shows %s, want the guest frame' % marks['last_frame_kind'])
    else:
        if not result or result['verdict'] != 'ABORT-CAUGHT':
            why.append('RESULT is %s, want ABORT-CAUGHT' % (result['text'] if result else 'missing'))
        elf = os.path.abspath(a.elf) if a.elf else os.path.splitext(hgi)[0] + '.elf'
        if abort and os.path.exists(elf):
            fn, off = function_at(elf, abort['pc'])
            abort['function'], abort['offset'], abort['elf'] = fn, off, elf
            if fn != a.abort_in:
                why.append('abort pc 0x%08x is in %s, want %s' % (abort['pc'], fn, a.abort_in))
        else:
            why.append('no HGH ABORT line' if not abort else 'guest ELF not found: %s' % elf)

    summary = {
        'mode': mode, 'hgi': hgi, 'nds': nds, 'run': rundir, 'frames': a.frames, 'press_a': a.press_a,
        'expectation_met': not why, 'why_not': why,
        'result': result, 'abort': abort, 'checks': checks,
        'checks_failed': sorted(k for k, v in checks.items() if v['verdict'] != 'PASS'),
        'screen_checks': screen, 'screen': marks, 'top_timeline': timeline(kinds),
        'bottom_timeline': timeline(bkinds), 'pngs': pngs, 'lines': lines,
    }
    with open(os.path.join(out, 'summary.json'), 'w') as f:
        json.dump(summary, f, indent=1)
    print('run_harness: mode=%s %s%s' % (mode, 'OK' if not why else 'MISMATCH: ', '; '.join(why)))
    if abort:
        print('run_harness: abort pc=0x%08x in %s+0x%x (%s)' % (abort['pc'], abort.get('function'), abort.get('offset') or 0, abort.get('elf')))
    print('run_harness: screen: ' + ', '.join('%s=%s' % (k, v) for k, v in marks.items()))
    print('run_harness: summary %s' % os.path.join(out, 'summary.json'))
    return 0 if not why else 1


if __name__ == '__main__':
    sys.exit(main())
