"""Stall twins: no-tap runs in which a processor loses a few cycles once or several times, set against a traced
trial and its plain no-tap twin. One emulator at a time at the lowest priority, like trace_pair.py. Not a sweep.
From build/claude (rig venv):
  python3 -B src/tools/stall_twin.py FRESH_RUN KIT SOURCE_RUN CASE SPEC [SPEC ...]
  e.g.  ... stall-f u17 t17-load-a 234/load auto 9p414
SOURCE_RUN/CASE is a pair made by trace_pair.py with the same kit. A SPEC is one result line.

  auto, 9auto, 7auto   MEASURED, the usual form. The pauses are read from the traces, one at a time: the trial's
          display writes and timer reads (ARM7: sound writes and interrupt entries) are set against a no-tap run's
          in order. At the first one where the trial is later, that many cycles become a pause at the trial's last
          interrupt entry before it (ARM7, or none there: just before the late event), the no-tap run is made
          again with the pauses so far, and the trial is set against that run. So what the game does by itself
          after a pause is never counted as a second pause. It ends when the two agree up to the first measure
          after the resume, or stops when the no-tap run is AHEAD of the trial (pauses cannot explain that).
          auto = both processors, 9auto / 7auto = one.
Verdicts (the lead's rulings of 14 Dec 20:57Z and 21:03Z and of 15 Dec 01:44Z):
  pictures re-timed            the trial is out of step with the plain twin and follows this run frame for frame;
                               this run's sound and saves equal the plain run's; no reset
  pictures and sound re-timed  the same, but this run's sound is not sample-equal to the plain run's: the trial's
                               sound equals this run's (within the tolerance) and this run's sound passes the
                               normal sound check (soundclean.py) against the plain run
  sound re-timed               pictures equal the plain twin's; the trial's sound equals this run's within the
                               tolerance (at most 1 sample in 100,000 off, by at most 2 units)
  not reproduced               anything else: the row stays a failure
  search  auto first; when its run is no proof, single given pauses in a fixed order (LADDER) until one run
          reproduces the trial. A reproducing run is a proof however it was found; the result line names it.
          Nothing is run when the trial already equals the plain twin.
  Given pauses, joined by "+":
  9p<n>   the ARM9 stands still n cycles at the interrupt entry the trial's Home pause began in
          (the last one before Home's own code runs)
  7t<n>   the ARM7 stands still n cycles at the first ARM7 interrupt entry of the trial, from the tap frame on,
          that its twin does not have at that time
  9w<n>   the ARM9 stands still n cycles at every interrupt entry of game code from the first VBlank after the
          tap frame begins to the pause interrupt.   9W<n>: n in total, spread evenly
  9v<n>, 9V<n>   as 9w and 9W, at the VBlank interrupts among them only
  9@<time>:<n>, 7@<time>:<n>   at a given time of that processor's clock
(The earlier form "CPU CYCLES" of runs stall-a to stall-d is 9p<n> for CPU 0 and 7t<n> for CPU 1.)

Needs the stall rig (stall_build.py; folder STALL_EMU, default emuxse). Prints per SPEC where the run's pictures
leave the plain twin's, whether the trial's pictures after its resume follow it, the sound three ways, the total
lost cycles per processor, and a verdict under the lead's rulings of 14 Dec 2026 (PROGRESS.md):
  pictures re-timed  the trial is out of step with the plain twin and follows this run frame for frame; this run's
                     sound and saves equal the plain twin's; no reset
  sound re-timed     the trial's pictures equal the plain twin's and its sound equals this run's within at most
                     1 sample per 100,000 off by at most 2 units
A measuring aid for the test rig only; writes only below runs/FRESH_RUN.
"""
import json
import os
import re
import shutil
import sys
from difflib import SequenceMatcher
from pathlib import Path

import numpy as np

base = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(base))
import rigx
import soundclean

FR, LN = 560190, 2130
T9I = re.compile(r'\[f=(\d+) .\] T9 I (\d+) (\d+) ([0-9A-F]+) [0-9A-F]+ ([0-9A-F]+)')
T9 = re.compile(r'\[f=(\d+) .\] T9 (\w) (\d+) (\d+) ([0-9A-F]+) ([0-9A-F]+) ([0-9A-F]+)(?: (\d+) (\d+))?')
I7 = re.compile(r'\[f=(\d+) .\] I7 (\d+) ([0-9A-F]+)')
A7 = re.compile(r'\[f=(\d+) .\] (I7|SW) (\d+) ([0-9A-F]+) ([0-9A-F]+)')
ST = re.compile(r'\[f=(\d+) .\] ST (\d) (\d+) (\d+) (\d+)')
PART = re.compile(r'([79])(?:([ptwWvV])(\d+)|@(\d+):(\d+))$')
AUTO = {'auto': (0, 1), '9auto': (0,), '7auto': (1,)}
GUEST = (0x02800000, 0x02AD0000)   # the guest image's code; the loader's card code at 027Fxxxx is game time
TOL = ({'W': 0, 'T': 0}, {'S': 0, 'I': 8})   # what measures, per processor, and by how much it may be off
NAME = ('ARM9', 'ARM7')
RUNS = 48                          # the most no-tap runs one measured SPEC may take
LADDER = ('9p400', '9p1300', '9p100', '7t400', '7t1300', '7t100')   # what "search" tries after "auto", in order
GATE = os.environ.get('STALL_GATE') == '1'   # 1: every boot waits for the Mac's idle gate (for sweeps)


def log(run, rx, lo, hi):
    out = []
    with (Path(run) / 'capture/emulator.log').open(errors='replace') as f:
        for line in f:
            m = rx.match(line)
            if m and lo <= int(m[1]) < hi:
                out.append(m.groups())
    return out


def shift_of(run):
    """The ARM9 clock's shift when this run's trace carries the clock's fraction (the stall rig from emuxse on), else 0."""
    with (Path(run) / 'capture/emulator.log').open(errors='replace') as f:
        for line in f:
            m = T9.match(line)
            if m:
                return int(m[9]) if m[9] else 0
    return 0


def read(run, cpu, lo, hi, shift=0):
    """Trace events of one processor as (time, kind, key, pc). A display write's or timer read's key carries its
    line, so a picture effect that repeats every line cannot pair with another line's. ARM9 times are in units
    of 1 / 2**shift cycles (shift 0: whole cycles, for traces without the fraction)."""
    if cpu == 0:
        if shift and shift_of(run) != shift:
            raise SystemExit('%s: its trace has no clock fraction (shift %d wanted); make it on the same rig as the trial' % (run, shift))
        return [((int(m[2]) << shift) + (int(m[7]) if shift else 0), m[1],
                 ('I', m[4]) if m[1] == 'I' else (m[1], m[4], m[5], m[3]) if m[1] == 'W' else (m[1], m[4], m[3]),
                 int(m[6], 16)) for m in log(run, T9, lo, hi)]
    return [(int(m[2]), m[1][0], (m[1], m[3]) if m[1] == 'I7' else (m[1], m[3], m[4]), 0) for m in log(run, A7, lo, hi)]


class Instants:
    """The trial's instants a pause can be put at, each found once and only when asked for."""

    def __init__(self, src, r):
        self.src, self.r, self.memo = src, r, {}
        self.t, self.R, self.D = r['tap'], r['resume_frame'], r['hold_frames'] or r.get('shift')

    def get(self, name):
        if name not in self.memo:
            self.memo[name] = getattr(self, name)()
        return self.memo[name]

    def events9(self):
        return log(self.src / 'trial', T9I, self.t - 2, self.r['back'] + 12)

    def pause(self):
        # Home's own code is interrupted too and logged: the pause began in the last interrupt entry before the
        # first one that interrupted the guest image's code. Check: the loader records the pause line a few
        # hundred cycles later, so the same line or the next.
        ev = self.get('events9')
        i = next((i for i, e in enumerate(ev) if int(e[0]) >= self.t and GUEST[0] <= int(e[4], 16) < GUEST[1]), None)
        if not i:
            raise SystemExit("%s: no interrupt of Home's code after the tap" % self.src)
        f, at, line, pend, pc = ev[i - 1]
        want = ((self.r.get('states') or {}).get('last') or {}).get('pause_line')
        ok = want is not None and (int(line) - int(want)) % 263 in (0, 262)
        return int(at), 'pause interrupt: frame %s line %s pending %s pc %s; the loader recorded line %s%s' % (
            f, line, pend, pc, want, '' if ok else '  <-- NOT THE SAME LINE OR THE NEXT')

    def press(self):
        tr, tw = log(self.src / 'trial', I7, self.t - 1, self.t + 3), log(self.src / 'control', I7, self.t - 1, self.t + 3)
        have = set((e[1], e[2]) for e in tw)
        hit = next((e for e in tr if int(e[0]) >= self.t and (e[1], e[2]) not in have), None)
        if hit is None:
            raise SystemExit('%s: no ARM7 interrupt near the tap that the twin lacks at that time; use 7@<time>:<n> or auto' % self.src)
        return int(hit[1]), 'first ARM7 interrupt the twin does not have at that time: frame %s pending %s' % (hit[0], hit[2])

    def waited(self):
        """Interrupt entries of game code on the ARM9 between the tap and the pause: (time, is a VBlank interrupt)."""
        ev, end = self.get('events9'), self.get('pause')[0]
        vb = next((int(e[1]) for e in ev if int(e[0]) >= self.t and int(e[3], 16) & 1), None)
        if vb is None:
            return []
        return [(int(e[1]), bool(int(e[3], 16) & 1)) for e in ev
                if vb < int(e[1]) < end and not GUEST[0] <= int(e[4], 16) < GUEST[1]]

    def shift(self):
        return shift_of(self.src / 'trial')

    def unit(self, cpu):
        """How many of this processor's trace units make one cycle."""
        return 1 << self.get('shift') if cpu == 0 else 1

    def trial(self, cpu):
        """The trial's game events of one processor on the no-tap clock: (time, kind, key, after the resume)."""
        u = self.unit(cpu)
        pause, hold = (self.get('pause')[0] + 1) * u - 1, self.D * FR * u
        ev = [e for e in read(self.src / 'trial', cpu, self.t - 1, self.R + 3, self.get('shift')) if cpu or not GUEST[0] <= e[3] < GUEST[1]]
        return [(e[0], e[1], e[2], False) for e in ev if e[0] <= pause] + [(e[0] - hold, e[1], e[2], True) for e in ev if e[0] >= pause + hold]

    def trial9(self):
        return self.trial(0)

    def trial7(self):
        return self.trial(1)


def first_gap(ins, cpu, run):
    """Where the trial first parts from a no-tap run on this processor: None when they agree up to and including
    the first measure after the resume, else (units the trial is late, places a pause could go, words, time).
    Times and lengths are in this processor's trace units (ins.unit)."""
    seq = ins.get('trial9' if cpu == 0 else 'trial7')
    u = ins.unit(cpu)
    tw = read(run, cpu, ins.t - 1, ins.R - ins.D + 3, ins.get('shift'))
    pause = (ins.get('pause')[0] + 1) * u - 1
    there = {}
    for blk in SequenceMatcher(None, [e[2] for e in seq], [e[2] for e in tw], autojunk=False).get_matching_blocks():
        for k in range(blk.size):
            there[blk.a + k] = tw[blk.b + k][0]
    prev = None
    for i, e in enumerate(seq):
        if i not in there or e[1] not in TOL[cpu]:
            continue
        late = e[0] - there[i]
        if abs(late) > TOL[cpu][e[1]] * u:
            what = '%s %s at %d (%s the resume)' % (NAME[cpu], '/'.join(e[2][:2]), e[0] // u, 'after' if e[3] else 'before')
            if late < 0:
                return late, [], what, e[0]
            if cpu == 0:   # the stub's longer path runs at an interrupt entry of game code, the pause interrupt last
                marks = [x[0] for x in seq if x[1] == 'I' and (prev is None or x[0] > prev) and x[0] <= min(e[0], pause)]
            else:          # Home's own interrupt entries, which the no-tap run does not have
                marks = [x[0] for j, x in enumerate(seq) if x[1] == 'I' and j not in there and (prev is None or x[0] > prev) and x[0] <= e[0]]
            places = [(marks[-1], 'at the last interrupt entry before it')] if marks else []
            places.append((max((prev or 0) + 1, e[0] - late - 1), 'just before it'))
            return late, places, what, e[0]
        prev = e[0]
        if e[3]:
            return None
    return None


def cycles(n, u):
    return '%d' % (n // u) if n % u == 0 else '%.2f' % (n / u)


def measured(ins, cpus, boot, root):
    """The pauses that make a no-tap run follow the trial's traces, found one run at a time: (pauses, words).
    A pause is kept only when the run made with it has the trial's next parting later than before, or the
    same parting with less lateness."""
    plan, run, k = [], ins.src / 'control', 0
    gap = lambda r: min([(c,) + g for c in cpus for g in [first_gap(ins, c, r)] if g], key=lambda g: g[4] * 4 // ins.unit(g[0]), default=None)
    now = gap(run)
    while now:
        c, late, places, what, when = now
        u = ins.unit(c)
        if late < 0:
            return plan, 'measured: STOPPED after %d runs, the no-tap run is %s cycles AHEAD of the trial (%s)' % (k, cycles(-late, u), what)
        for at, where in places:
            if k >= RUNS or len(plan) >= 64:
                return plan, 'measured: STOPPED after %d runs and %d pauses without agreement' % (k, len(plan))
            k += 1
            trial_plan = sorted(plan + [(c, at, late, 'u' if c == 0 and u > 1 else '')])
            trial_run = boot(root / ('measure%02d' % k), trial_plan, ins.R - ins.D + 4)
            then = gap(trial_run)
            better = (then is None or then[4] * 4 // ins.unit(then[0]) > when * 4 // u
                      or (then[0] == c and then[4] == when and abs(then[1]) < late))
            print('      run %d: %s pause of %s cycles %s (%s): %s' % (k, NAME[c], cycles(late, u), where, what, 'kept' if better else 'no use'), flush=True)
            if better:
                plan, run, now = trial_plan, trial_run, then
                break
        else:
            return plan, 'measured: STOPPED after %d runs, no pause moves the parting at %s' % (k, what)
    return plan, 'measured: the traces agree up to the first measure after the resume, after %d no-tap runs' % k


def given(spec, ins):
    """A SPEC of given pauses as a list of (cpu, time, cycles), with the words that say where each kind was put."""
    out, notes = [], []
    for part in spec.split('+'):
        m = PART.match(part)
        if not m:
            raise SystemExit('not a pause: %r' % part)
        cpu = 0 if m[1] == '9' else 1
        if m[4]:
            out.append((cpu, int(m[4]), int(m[5]), ''))
            continue
        kind, n = m[2], int(m[3])
        if kind == 'p' and cpu == 0:
            at, what = ins.get('pause')
            out.append((0, at, n, ''))
            notes.append(what)
        elif kind == 't' and cpu == 1:
            at, what = ins.get('press')
            out.append((1, at, n, ''))
            notes.append(what)
        elif kind in 'wWvV' and cpu == 0:
            ev = [e for e in ins.get('waited') if kind in 'wW' or e[1]]
            if not ev:
                raise SystemExit('%s: no waited interrupt for %r' % (ins.src, part))
            each = [n] * len(ev) if kind in 'wv' else [n // len(ev) + (i < n % len(ev)) for i in range(len(ev))]
            out += [(0, e[0], c, '') for e, c in zip(ev, each) if c]
            notes.append('%d waited %sinterrupts' % (len(ev), 'VBlank ' if kind in 'vV' else ''))
        else:
            raise SystemExit('not a pause: %r' % part)
    if len(out) > 64:
        raise SystemExit('%s: %d pauses, the rig takes 64' % (spec, len(out)))
    return sorted(out), notes


def pairs(run):
    return [rigx.pair(x) for x in rigx.frames(run)]


def after(tr, traw, cr, craw, R, D):
    """Native samples of the trial from the first whole frame after its resume against a no-tap run's at the same
    game instant: (different, compared, largest difference)."""
    ts, cs = int(tr[R + 1]['start']), int(cr[R + 1 - D]['start'])
    m = min(len(traw) - ts, len(craw) - cs)
    d = np.abs(traw[ts:ts + m].astype(np.int32) - craw[cs:cs + m].astype(np.int32))
    return int(np.any(d != 0, axis=1).sum()), int(m), int(d.max()) if m else 0


def sound_check(rows, raw, craw, t, at):
    """The normal sound check (soundclean.py's a, b and c) of a paused no-tap run against the plain twin. The two
    share one clock, so nothing is cut out; `at` is the frame where the hold sits in no-tap time."""
    n = min(len(raw), len(craw))
    x, y = raw[:n].astype(np.int32), craw[:n].astype(np.int32)
    hp = int(rows[min(at, len(rows) - 1)]['start'])
    fail = []
    a0, a1 = max(0, hp - soundclean.SR // 2), min(n, hp + soundclean.WINDOW_AFTER)
    step = [int(np.abs(np.diff(z[a0:a1], axis=0)).max()) if a1 - a0 > 1 else 0 for z in (x, y)]
    if step[0] > soundclean.STEP_FACTOR * step[1] + soundclean.STEP_MARGIN:
        fail.append('a')
    bad = np.nonzero(np.any(x != y, axis=1))[0]
    if len(bad) and bad[0] < int(rows[max(0, t - 1)]['start']):
        fail.append('b-early')
    kb = soundclean.same(x[hp + soundclean.WINDOW_AFTER:], y[hp + soundclean.WINDOW_AFTER:])[0]
    if kb == 'differs':
        fail.append('b-late')
    w0 = hp + 5 * soundclean.SR if n - (hp + 5 * soundclean.SR) >= soundclean.SR else max(hp, n - int(1.5 * soundclean.SR))
    kc = soundclean.same(x[w0:], y[w0:])[0]
    if kc == 'differs':
        fail.append('c')
    tier = 'fail' if fail else 'identical' if not len(bad) or (kb == 'identical' and kc == 'identical') else 'shift'
    return dict(tier=tier, fail=fail, different=int(len(bad)), step_this_run=step[0], step_plain=step[1])


def within(s):
    """The lead's tolerance of 14 Dec 2026: at most 1 sample per 100,000, off by at most 2 units."""
    return s[1] > 0 and s[0] * 100000 <= s[1] and s[2] <= 2


def verdict(out, trial):
    """Require a complete matched loading pair, including sound, before giving pause credit."""
    plain = out['trial_against_plain']
    match = out['trial_against_stall_twin']
    audio = out['trial_sound_against_stall_twin']
    original = out['trial_sound_against_plain']
    last = trial.get('states', {}).get('last', {})
    if (not out['case'].endswith('/load') or not trial.get('prefix_equal')
            or not trial.get('starting_saves_equal') or trial['save_differences']
            or any(trial['resets'].values()) or not last.get('sessions')
            or last.get('supervisor', {}).get('refused')
            or out['save_differences'] or out['resets'] or not out['pauses']
            or out['pauses_logged'] != len(out['pauses'])
            or out['frames'][0] != out['frames'][1] or not plain['frames']
            or match['frames'] < plain['frames'] or match['events']
            or not out['sound']['compared'] or audio[1] != original[1] or not within(audio)):
        return 'not reproduced'
    if plain['events']:
        if out['sound']['normal_check']['tier'] not in ('identical', 'shift'):
            return 'not reproduced'
        return 'pictures and sound re-timed' if out['sound']['different'] else 'pictures re-timed'
    return 'not reproduced' if within(original) else 'sound re-timed'


def words(w):
    return 'in step %d of %d (late %d, dropped %d, other %d, first at %s)' % (
        w['frames'] - w['events'], w['frames'], w['slips'], w['skips'], w['mismatches'], w['first_event'])


def main(name, kit, source, case, *specs):
    os.nice(19)
    rigx.LEAN = True
    os.environ['EMURIG_SPU_HW'] = '3'
    os.environ['EMURIG_TRACE7'] = '1'
    rigx.use_emulator(base / os.environ.get('STALL_EMU', 'emuxse') / 'emurig-melon')
    src = base / 'runs' / source / case
    r = json.loads((src / 'result.json').read_text())
    row = rigx.PLAN['rows'][r['index'] - 1]
    if (Path(r['kit']).resolve() != (base / 'kits' / kit).resolve()
            or row['code'] != r['code'] or row['path'] != r['path']
            or case != '%03d/load' % r['index']):
        raise SystemExit('Expected a loading pair from the same kit and game')
    ins = Instants(src, r)
    t, R, D = ins.t, ins.R, ins.D
    for sp in specs:
        if sp not in AUTO and sp != 'search':
            given(sp, ins)          # a bad SPEC stops here, before any run
    C, A = pairs(src / 'control'), pairs(src / 'trial')
    crows, craw = rigx.native(src / 'control')
    arows, araw = rigx.native(src / 'trial')
    plain = rigx.walk(C, A, R, R - D)
    plain_sound = after(arows, araw, crows, craw, R, D)
    print('%s tap %d resume %d hold %d | trial against the plain twin after its resume: %s; sound %d of %d samples differ (largest %d)' % (
        (case, t, R, D, words(plain)) + plain_sound), flush=True)
    print('   ' + ins.get('pause')[1], flush=True)
    os.environ['TRACE9_FROM'] = str(t - 3)
    root = base / 'runs' / name / case
    twin_inputs = [(f, a) for f, a in row['inputs'] if f + 8 < t]
    csaves = rigx.saves(src / 'control')

    def boot(folder, plan, end):
        if shutil.disk_usage(base).free < 130 * 2**30:
            raise SystemExit('low space')
        folder.mkdir(parents=True)
        os.environ['EMURIG_STALL'] = ';'.join('%d,%d,%d%s' % tuple(p) for p in plan)
        return rigx.boot(folder / 'control', row, base / 'kits' / kit, rigx.script(twin_inputs, end), wait=GATE)[0]

    def one(spec):
        d = root / re.sub(r'[^0-9A-Za-z]', '_', spec)
        if spec in AUTO:
            print('   %s:' % spec, flush=True)
            plan, note = measured(ins, AUTO[spec], boot, d)
            notes = [note]
        else:
            plan, notes = given(spec, ins)
        for note in notes:
            print('   ' + note, flush=True)
        run = boot(d / 'full', plan, r['frames'][0])
        S = pairs(run)
        st = log(run, ST, 0, 10**9)
        m = min(len(S), len(C))
        first = next((i for i in range(m) if S[i] != C[i]), None)
        rows, raw = rigx.native(run)
        k = min(len(raw), len(craw))
        bad = int(np.any(raw[:k] != craw[:k], axis=1).sum())
        check = sound_check(rows, raw, craw, t, R - D)
        ssaves = rigx.saves(run)
        lost = [sum(p[2] / (ins.unit(c) if p[3] else 1) for p in plan if p[0] == c) for c in (0, 1)]
        out = dict(case=case, spec=spec, pauses=plan, notes=notes, lost_cycles=dict(arm9=lost[0], arm7=lost[1]),
                   pauses_logged=len(st), frames=[len(C), len(S)],
                   first_different_frame=first, different_frames=sum(S[i] != C[i] for i in range(m)),
                   stall_twin_against_plain=rigx.walk(C, S, t - 1, t - 1),
                   trial_against_stall_twin=rigx.walk(S, A, R, R - D), trial_against_plain=plain,
                   sound=dict(compared=int(k), different=bad, normal_check=check),
                   trial_sound_against_stall_twin=after(arows, araw, rows, raw, R, D), trial_sound_against_plain=plain_sound,
                   save_differences=sorted(x for x in set(ssaves) | set(csaves) if ssaves.get(x) != csaves.get(x)),
                   resets=rigx.resets(run), finished=rigx.stamp())
        out['verdict'] = verdict(out, r)
        rigx.write(d / 'stall.json', out)
        print('%s %s %s: %s | lost ARM9 %g ARM7 %g cycles in %d pauses (%d logged) | this run against the plain twin: pictures differ in %d frames, '
              'first %s, sound %d of %d | trial against this run: %s; sound %d of %d (largest %d) | saves %d resets %s' % (
                  (rigx.stamp(), case, spec, out['verdict'].upper(), lost[0], lost[1], len(plan), len(st), out['different_frames'], first, bad, k,
                   words(out['trial_against_stall_twin'])) + out['trial_sound_against_stall_twin'] + (len(out['save_differences']), out['resets'])),
              flush=True)
        return out['verdict']


    for spec in specs:
        if spec != 'search':
            one(spec)
            continue
        if not plain['events'] and within(plain_sound):
            print('%s %s search: EQUAL TO THE PLAIN TWIN, nothing to search' % (rigx.stamp(), case), flush=True)
            continue
        for step in ('auto',) + LADDER:
            if step != 'auto':
                try:
                    given(step, ins)
                except SystemExit as why:
                    print('   %s: left out (%s)' % (step, why), flush=True)
                    continue
            if one(step) != 'not reproduced':
                break


if __name__ == '__main__':
    main(*sys.argv[1:])
