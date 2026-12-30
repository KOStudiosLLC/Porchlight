"""player.py: plays an unknown DS game by itself and finds its way from the title into the game.

It knows nothing about any game. What it does:
  - every different-looking screen becomes a "place" with a saved state, so it can go back and try something else;
  - at a place it measures what each button and the pen really do: the same moment is run once without and once with the input, and the
    two results are compared. A direction that keeps moving the picture for as long as it is held means play; one short change means a menu;
  - on a screen that stands still it tries A, START, the drawn buttons (with the pen), the cursor, and what works in this game is tried first;
  - when nothing new appears any more it goes back to the place that promises most;
  - where the game can be steered it plays: it keeps to what moves the picture and turns away when that stops (a wall)."""
import numpy as np
W, H, STEP = 256, 192, 3                     # one picture every three DS frames
KEY = dict(zip('A B SELECT START RIGHT LEFT UP DOWN R L X Y'.split(), (1 << i for i in range(12))))
DIRS = ('RIGHT', 'UP', 'LEFT', 'DOWN'); BACK = dict(RIGHT='LEFT', LEFT='RIGHT', UP='DOWN', DOWN='UP')
SLOTS = 60; SCRATCH = 60                     # places kept; the slots above are for measuring

def grey(v): return (v & 31) * .3 + (v >> 5 & 31) * .59 + (v >> 10 & 31) * .11
def ink(p):                                   # the layout of a page: which of its 8x8 squares have edges in them
    g = grey(p.astype(int)); e = np.zeros((H, W), bool); e[:, 1:] |= np.abs(g[:, 1:] - g[:, :-1]) > 5; e[1:] |= np.abs(g[1:] - g[:-1]) > 5
    return e.reshape(24, 8, 32, 8).sum((1, 3)) >= 6
def other(a, b):                              # 0 the same layout, 1 nothing in common
    u = (a | b).sum(); return 1 - (a & b).sum() / u if u >= 20 else 0.
def boxes(p):
    """Things on a picture that look like buttons or words: (x, y, w, h), from the joined 8x8 squares that have edges in them."""
    q = ink(p); seen = np.zeros_like(q); out = []
    for y0, x0 in zip(*np.nonzero(q)):
        if seen[y0, x0]: continue
        st = [(y0, x0)]; seen[y0, x0] = True; c = []
        while st:
            y, x = st.pop(); c.append((y, x))
            for b, a in ((y, x + 1), (y, x - 1), (y + 1, x), (y - 1, x)):
                if 0 <= b < 24 and 0 <= a < 32 and q[b, a] and not seen[b, a]: seen[b, a] = True; st.append((b, a))
        c = np.array(c); y1, x1 = c.min(0); y2, x2 = c.max(0) + 1
        if len(c) >= 2: out.append((x1 * 8, y1 * 8, (x2 - x1) * 8, (y2 - y1) * 8))
    return out

def drawn(look):                              # the squares that are not the screen's commonest colour
    v = look @ (1, 32, 1024); return np.stack([(np.abs(l - l.reshape(-1, 3)[np.argmax(np.bincount(k.ravel(), minlength=32768)[k.ravel()])]).max(-1) > 2) for l, k in zip(look, v)])
def colours(look):                            # how much of each of 64 rough colours, both screens
    q = look >> 3; return np.bincount((q @ (1, 4, 16)).ravel() + np.repeat([0, 64], 768), minlength=128) / 768

class Place:
    def __init__(s, look, n, depth): s.look = look; s.slot = None; s.n = n; s.depth = depth; s.visits = 0; s.done = {}; s.steer = None; s.idle = 0.; s.plays = 0; s.fun = 0.; s.starts = 0; s.spots = None; s.probed = False; s.mask = None; s.eff = {}; s.touch = False; s.exits = False; s.ways = []; s.small = 0; s.tries = 0; s.outs = 0; s.looked = 0; s.restless = [False, False]; s.on = (0, 1); s.leaves = 0; s.cold = 1.; s.back = False; s.pushed = 0; s.dragged = False; s.points = 99; s.drags = []

class Player:
    def __init__(s, c, rng, log=None):
        s.c = c; s.rng = rng; s.places = []; s.kind = {}; s.seen = set(); s.log = log if log is not None else []; s.sessions = []; s.steered = []; s.depth = 0; s.pauses = 0; s.pushes = 0
    # --- measuring -----------------------------------------------------------------------------------------------------------------
    def steps(s, r, ks=(0, 1)):                                    # for each picture: the share of the screens (the busier one) that differs from the picture before
        a = np.stack([s.c.small[i][list(ks)] for i in range(max(0, r[0] - 1), r[-1] + 1)]).astype(int)
        return (np.abs(a[1:] - a[:-1]).max(-1) > 1).mean((2, 3)).max(1) if len(a) > 1 else np.zeros(1)
    def differ(s, i, j):                                # share of all pixels that differ between two pictures (both screens)
        return max(float((s.c.picture(i, k) != s.c.picture(j, k)).mean()) for k in (0, 1))
    def changed(s, i, j, mask):                         # as differ, without the places that move by themselves
        return max(float(((s.c.picture(i, k) != s.c.picture(j, k)) & ~mask[k]).mean()) for k in (0, 1)) if mask is not None else s.differ(i, j)
    def note(s, i):                                     # has exactly this pair of pictures been seen before?
        k = tuple(x[2] for x in s.c.pics[i]); new = k not in s.seen; s.seen.add(k); return new
    def place(s, i):
        """The known place that picture i shows, or a new one."""
        look = s.c.small[i].astype(int); best = None; page = [ink(s.c.picture(i, k)) for k in (0, 1)]; mine = drawn(look); col = colours(look)
        for p in s.places:
            diff = np.abs(look - p.look).max(-1) > 3; d = diff.sum() / max(30, (diff | mine | p.drawn).sum())
            if d >= .22 and p.steer and p.steer > .4 and np.abs(col - p.colours).sum() < .35: d = .2            # in play the view changes all the time: same colours, same place
            if d < .22 and not (p.steer and p.steer > .4 and np.abs(col - p.colours).sum() < .35) and any(other(p.page[k], page[k]) > .6 for k in (0, 1) if not p.restless[k]): d = .5      # another page below the same title
            if d >= .22 and any(p.restless) and np.abs(col - p.colours).sum() < .12: d = .21                         # credits rolling by
            if d < .22 and (best is None or d < best[0]): best = (d, p)
        if best: return best[1], False
        p = Place(look, len(s.places), s.depth); p.drawn = mine; p.colours = col; p.page = page; s.places.append(p); return p, True
    def store(s, p):
        used = {q.slot: q for q in s.places if q.slot is not None}
        if len(used) < SLOTS: p.slot = next(k for k in range(SLOTS) if k not in used)
        else: q = min(used.values(), key=s.promise); p.slot, q.slot = q.slot, None
        s.c.slot('save', p.slot)
    def measure(s, p):
        """What do the directions and the pen do here? Each is compared with doing nothing from the same moment."""
        c = s.c; c.slot('save', SCRATCH); runs = {}
        for name, keys, pen in [(d, KEY[d], None) for d in DIRS] + [('pen1', 0, (206, 120)), ('pen2', 0, (52, 72))]:
            c.slot('load', SCRATCH); runs[name] = c.run(30, keys, pen)
        c.slot('load', SCRATCH); more = c.run(75); c.slot('load', SCRATCH); runs['idle'] = more[:10]; idle = s.steps(runs['idle'][1:]); p.idle = float(idle.mean()); eff = {}; p.mask = s.moving(more); p.restless = [p.restless[k] or other(ink(c.picture(more[0], k)), ink(c.picture(more[-1], k))) > .3 for k in (0, 1)]
        base = s.thin(runs['idle']); on = set(); was = colours(s.c.small[runs['idle'][-1]].astype(int))
        for name, r in runs.items():
            if name == 'idle': continue
            R = s.thin(r); D = R != base; share = D.mean((2, 3)); k = int(share[-1].argmax()); on |= {q for q in (0, 1) if share[-3:, q].mean() > .003 and (R[2:, q] != R[1:-1, q]).any((1, 2)).mean() > .5}; D = D[:, k]                  # what the input changed, picture by picture
            R = R[:, k]; B = base[:, k]; more = (R[2:] != R[1:-1]) & (B[2:] == B[1:-1])           # moves where nothing moves without the input
            going = np.mean(((D[2:] != D[1:-1]) | more).mean((1, 2)) > .0004); eff[name] = float(going * min(1, share[-3:, k].mean() / .012) ** .5)
            if name[:3] == 'pen' and (np.abs(colours(c.small[r[-1]].astype(int)) - was).sum() > .4 or s.paused(runs['idle'][-1], r[-1])): eff[name] = 0.        # a touch that leaves the page does not steer
        k = [eff[d] for d in DIRS]; p.eff = eff; p.on = tuple(sorted(on)) or (0, 1); p.steer = float(max(sorted(k)[-2] if max(k) > 0 else 0, .8 * max(k), .8 * max(eff['pen1'], eff['pen2']) if min(eff['pen1'], eff['pen2']) > .03 else 0))
        p.touch = max(eff['pen1'], eff['pen2']) > 1.5 * max(k) and max(eff['pen1'], eff['pen2']) > .05
    def thin(s, r): return np.stack([np.stack([s.c.picture(i, k)[1::3, 1::3] for k in (0, 1)]) for i in r])
    def shown(s):                                       # is there a picture, or is it black, white or fading?
        l = s.c.small[-1].astype(int) @ (.3, .59, .11); g = s.c.small[-min(8, len(s.c.small))].astype(int) @ (.3, .59, .11)
        return max(l[0].std(), l[1].std()) > 1.2 and l.max() >= 6 and abs(l.mean() - g.mean()) < .5
    def paused(s, i, j):                                # picture j is picture i, only darker: START was the pause button
        a, b = s.c.small[i].astype(float), s.c.small[j].astype(float)
        for k in (0, 1):
            x, y = a[k].ravel(), b[k].ravel()
            if x.std() < 1.5 or y.std() < .3: continue
            q = float((x * y).sum() / (x * x).sum()); return .2 < q < .88 and np.corrcoef(x, y)[0, 1] > .96 and abs(y - q * x).mean() < 1.3
        return False
    def exits(s, p):
        """A page that takes many small inputs (a keyboard, a list of choices) and does not end: puts in one thing, then looks from that same
        moment for the point or button that leads away from the page."""
        c = s.c; p.exits = True; c.run(6, KEY['A']); c.run(18); pts = [(x, y) for x, y, v in (p.spots or [])]; q = pts[len(pts) // 2] if pts else (100, 90)
        c.run(9, 0, q); c.run(21)
        if s.place(len(c.pics) - 1)[0] is not p: return True
        c.slot('save', SCRATCH); old_at = len(c.pics) - 1; old = c.small[-1].astype(int); mine = drawn(old); out = []; grid = [(x, 186) for x in (240, 212, 176, 128, 80, 44, 16)] + [(x, y) for y in range(176, 0, -32) for x in range(240, 0, -32)] + [(x, y) for x, y in s.found(len(c.pics) - 1)]
        for w in ['START', 'A', 'SELECT', 'R'] + grid:
            c.slot('load', SCRATCH)
            if isinstance(w, str): c.run(6, KEY[w])
            else: c.run(9, 0, w)
            c.run(36); new = c.small[-1].astype(int); diff = np.abs(new - old).max(-1) > 3; d = diff.sum() / max(30, (diff | mine | drawn(new)).sum())
            if d >= .22 and not s.paused(old_at, len(c.pics) - 1): out.append((d, w))
        s.log.append((len(c.pics), 'P%d EXITS %s' % (p.n, ' '.join(str(w).replace(' ', '') for d, w in out[:12])))); p.ways = [w for d, w in out]; c.slot('load', SCRATCH); c.run(3); s.store(p); return bool(out)
    def found(s, i): return [(int(min(250, x + w / 2)), int(min(188, y + h / 2))) for x, y, w, h in boxes(s.c.picture(i, 1)) if w <= 96 and h <= 48][:30]
    def moving(s, r):                                   # the pixels that change by themselves
        m = np.zeros((2, H, W), bool); a = [s.c.picture(r[0], k) for k in (0, 1)]
        for i in r[1:]:
            for k in (0, 1):
                if s.c.pics[i][k] is not s.c.pics[i - 1][k]: m[k] |= s.c.picture(i, k) != a[k]
        return m
    def probe(s, p):
        """Nothing obvious helped: touches the whole lower screen point by point, each time from the same moment, and keeps the points that do something."""
        c = s.c; p.probed = True; c.slot('save', SCRATCH); base = c.run(36); found = []; pic = c.picture(base[0], 1)
        small = [(int(min(250, x + w / 2)), int(min(188, y + h / 2))) for x, y, w, h in boxes(pic) if w <= 160 and h <= 64][:24]
        for x, y in small + [(x, y) for y in range(16, 192, 32) for x in range(16, 256, 32)] + [(x, y) for y in range(32, 192, 32) for x in range(64, 224, 64)] + [(x, y) for y in (187, 5) for x in (16, 48, 128, 208, 240)]:
            q = pic[max(0, y - 12):y + 12, max(0, x - 12):x + 12]
            if (q == q[0, 0]).all() and (pic == q[0, 0]).mean() > .3: continue
            c.slot('load', SCRATCH); r = c.run(9, 0, (x, y)); r = c.run(27); d = s.changed(base[-1], r[-1], p.mask)
            if d > .002: found.append((x, y, .6 + min(.9, d * 2)))
        c.slot('load', SCRATCH); c.run(3)
        if found: p.spots = sorted(found, key=lambda t: -t[2])[:30]
        p.points = len(found); s.log.append((len(c.pics), 'P%d PROBE %d points work' % (p.n, len(found)))); return found
    def pull(s, p):
        """Touching did not help either: drags the things on the lower screen to the right, up, down and left, each time from the same moment."""
        c = s.c; p.dragged = True; c.slot('save', SCRATCH); base = c.run(78); works = [(x, y) for x, y, v in (p.spots or []) if p.points <= 30]; out = []
        pts = [q for q in s.found(len(c.pics) - 1) + [(x, y) for y in (48, 96, 144) for x in (24, 80, 128)] if all(abs(q[0] - x) + abs(q[1] - y) > 28 for x, y in works)]; pts = [q for n, q in enumerate(pts) if all(abs(q[0] - x) + abs(q[1] - y) > 20 for x, y in pts[:n])][:14]
        for x, y in pts or [(48, 48), (48, 96), (48, 144), (128, 96)]:
            for a, b in ((240 - x, 0), (0, -70), (0, 70), (-100, 0)):
                u, v = min(250, max(4, x + a)), min(188, max(4, y + b))
                if abs(u - x) + abs(v - y) < 40: continue
                c.slot('load', SCRATCH)
                for t in np.linspace(0, 1, 14): r = c.run(3, 0, (int(x + (u - x) * t), int(y + (v - y) * t)))
                r = c.run(36); d = s.changed(base[-1], r[-1], p.mask)
                if d > .02: out.append((d, 'drag %d %d %d %d' % (x, y, u, v)))
        c.slot('load', SCRATCH); c.run(3); p.drags = [(w, min(2., .8 + 2 * d)) for d, w in sorted(out, reverse=True)[:12]]
        s.log.append((len(c.pics), 'P%d PULL %s' % (p.n, ' '.join(w.replace(' ', ',') for w, _ in p.drags[:6]))))
    # --- choosing --------------------------------------------------------------------------------------------------------------------
    def promise(s, p):
        deep = 1.35 ** min(p.depth, 20); fresh = 1 / (1 + .5 * p.starts + .12 * p.visits); steer = 0 if p.steer is None else p.steer * (min(1, p.fun / p.plays / .2) ** 2 if p.plays else 1)
        return p.cold * deep * fresh * (1 + 2 * p.outs) / (1 + .25 * p.tries) * (1 + 3 * steer)
    def options(s, p, i):
        """What can be tried on this screen: (name, kind, how likely it helps)."""
        o = [('A', 'A', 1.0), ('START', 'START', .85 if s.pauses < 2 else .06), ('DOWN A', 'cursor', .35), ('RIGHT A', 'cursor', .3), ('UP A', 'cursor', .3), ('LEFT A', 'cursor', .2), ('mash', 'mash', .5), ('B', 'B', .08), ('X', 'X', .06), ('Y', 'Y', .06), ('wait', 'wait', .25 + 2 * min(.3, p.idle)), ('done', 'done', .12), ('R', 'R', .05), ('SELECT', 'SELECT', .04)]
        if p.spots is None:
            b = [(x, y, w, h) for x, y, w, h in boxes(s.c.picture(i, 1)) if w < 250 or h < 120]; p.spots = []
            for x, y, w, h in b:
                v = .45 + .25 * ((x + w / 2) > 150 and (y + h / 2) > 130) + .15 * (w >= 40 and 12 <= h <= 48) - .25 * (w * h < 400)
                p.spots.append((int(min(250, x + w / 2)), int(min(188, y + h / 2)), v))
            p.spots = sorted(p.spots, key=lambda t: -t[2])[:24] + [(128, 96, .5), (228, 176, .35), (28, 176, .15)]
        if p.points == 0: o += [('long wait', 'wait', 1.5)]                                       # nothing works here: a story that runs by itself
        if p.back: o = [(a, b, v * (4 if b == 'cursor' else 1)) for a, b, v in o]                 # the plain answer leads back: try the other answers
        if any(p.restless) and p.tries >= 2: o += [('B', 'B', .6), ('START', 'START', .6)]             # credits: out of here
        for w in p.ways: o.append((w, w, 2.) if isinstance(w, str) else ('tap %d %d' % w, 'exit', 2.))
        o += [(w, 'drag', v) for w, v in p.drags]
        if p.probed or p.tries > 5: o += [('drag %d %d %d %d' % (x, y, 244, y), 'drag', .3 * v) for x, y, v in p.spots[:10]] + [('drag 128 150 128 40', 'drag', .15)]
        return o + [('tap %d %d' % (x, y), 'tap', v) for x, y, v in p.spots]
    def score(s, p, name, kind, v):
        n, g = s.kind.get(kind, (0, 0)); general = (g + 1.2) / (n + 2)                       # how often this kind of input did something in this game
        t, w = p.done.get(name, (0, 0)); here = .6 if not t else w / t * .96 ** t if w / t > .2 else .6 * .15 ** t          # what did nothing is left for later
        return v * general * here * s.rng.uniform(.7, 1.3)
    def act(s, name):
        """Does one thing and lets the screen settle. Returns the new pictures."""
        c = s.c; first = len(c.pics); w = name.split()
        if name == 'wait': c.run(300)
        elif name == 'long wait':
            for _ in range(8):
                c.run(150)
                if s.place(len(c.pics) - 1)[0] is not s.here: break
        elif name == 'done': c.run(6, KEY['A']); c.run(18); s.pauses < 2 and c.run(6, KEY['START']); c.run(24); c.run(6, KEY['A']); c.run(24)           # a letter, then "finished": name screens
        elif name == 'mash':
            for _ in range(8): c.run(6, KEY['A']); c.run(12)
        elif w[0] == 'tap': c.run(9, 0, (int(w[1]), int(w[2])))
        elif w[0] == 'drag':
            a, b = np.array(w[1:3], int), np.array(w[3:], int)
            for u in np.linspace(0, 1, 14): c.run(3, 0, tuple(int(v) for v in a + (b - a) * u))
        elif len(w) == 2: c.run(6, KEY[w[0]]); c.run(12); c.run(6, KEY[w[1]])
        else: c.run(6, KEY[w[0]])
        s.settle(); return range(first, len(c.pics))
    def settle(s):
        """Waits out a change of screen: fades, black, loading pictures; up to six seconds."""
        c = s.c; calm = 0
        for k in range(12):
            d = s.steps(c.run(30)); l = c.small[-1].astype(int) @ (.3, .59, .11); g = c.small[-10].astype(int) @ (.3, .59, .11); fading = abs(l.mean() - g.mean()) > .4 and d.mean() > .1
            empty = max(l[0].std(), l[1].std()) < 1.2 or l.max() < 6; calm = calm + 1 if d.mean() < .02 else 0
            if k and not empty and not fading and (calm or k >= 2): break
    def explore(s, p):
        """One try at a place that is not (yet) play. Returns the place it leads to."""
        c = s.c
        if p.small >= 5 and not p.exits: s.exits(p); p, _ = s.place(len(c.pics) - 1)
        elif not p.probed and p.idle < .3 and all(k in p.done and p.done[k][1] < .3 * p.done[k][0] + .01 for k in ('A', 'START')): s.probe(p)
        if p.probed and not p.dragged and p.tries >= (4 if p.points <= 6 else 9) and not p.outs and p.idle < .3: s.pull(p)
        i = len(c.pics) - 1; opts = s.options(p, i); a = p.done.get('A', (0, 0))
        if a[0] >= 2 and a[1] / a[0] > .35: opts.append(('mash', 'A', 1.1))                     # talk: A keeps bringing new text
        s.here = p; name, kind, v = max(opts, key=lambda o: s.score(p, *o)); busy = p.mask is not None and p.mask.mean() > .003; busy and c.slot('save', SCRATCH); s.act(name); j = len(c.pics) - 1
        if name == 'START' and s.paused(i, j): s.pauses += 1; s.act('START'); s.log.append((i, 'P%d START pauses' % p.n)); j = len(c.pics) - 1
        known = len(s.places)
        if name == 'START' and p.depth >= 3 and s.pauses < 9 and s.place(j)[0] is not p:                  # does a second START bring the same picture back? then it opens a pause menu
            c.slot('save', SCRATCH + 1); s.act('START')
            if s.place(len(c.pics) - 1)[0] is p and s.changed(i, len(c.pics) - 1, p.mask) < .25: s.pauses += 1; j = len(c.pics) - 1; s.log.append((i, 'P%d START pauses' % p.n))
            else: c.slot('load', SCRATCH + 1); c.run(3); j = len(c.pics) - 1
        q, new = s.place(j); new = q.n >= known; fine = s.note(j); ch = s.changed(i, j, p.mask)
        if q is p and fine and ch > .002 and busy and p.done.get(name, (0, 0))[0] < 4:            # things move here by themselves: was it really the input?
            c.slot('save', SCRATCH + 1); c.slot('load', SCRATCH); b = c.run((j - i) * STEP); fine = s.changed(b[-1], j, p.mask) > .004; c.slot('load', SCRATCH + 1); c.run(3)
        worth = 1. if new else .45 if q is p and fine and ch > .002 else .3 if q is not p and q.slot is None else 0.     # a known way to a known place is worth nothing: it can be loaded
        if q is p and p.slot is not None and (worth == .45 and s.rng.random() < .4 or name in ('wait', 'mash', 'long wait') and s.shown()): c.slot('save', p.slot)                # the same screen, further on
        p.tries += 1; p.outs += new; p.small += worth == .45 and (kind in ('tap', 'cursor', 'drag') or name == 'A') and name not in ('mash',)
        t, w = p.done.get(name, (0, 0)); p.done[name] = (t + 1, w + worth); n, g = s.kind.get(kind, (0, 0)); s.kind[kind] = (n + 1, g + (worth > .1))
        s.log.append((i, 'P%d %s -> P%d%s %.2f' % (p.n, name, q.n, '*' if new else '', worth)))
        p.leaves += q is not p
        if worth == 0 and q is not p and q.depth < p.depth and p.slot is not None and p.tries <= 14 and p.outs == 0:
            p.back = True; c.slot('load', p.slot); c.run(3); s.log.append((len(c.pics), 'P%d again' % p.n)); s.depth = p.depth; return p, False, .4
        if q is not p: s.depth = q.depth = max(q.depth, p.depth + 1) if new else q.depth
        return q, new, worth
    def push(s, p):
        """Presses on without looking back: talk, story scenes and tutorials need only that. Up to a minute and a half; ends where the game can be steered."""
        c = s.c; first = len(c.pics); s.pushes += 1; low = p.depth
        for k in range(14):
            for _ in range(6): c.run(6, KEY['A']); c.run(15)
            if k % 3 == 1: c.run(9, 0, (128, 96)); c.run(21)
            if k % 4 == 3: d = s.rng.choice(DIRS); c.run(45, KEY[d]); c.run(6, KEY['A'])
            if k % 5 == 4: c.run(180)
            s.settle(); q, new = s.place(len(c.pics) - 1)
            if new: q.depth = low = low + 1
            elif q.depth < p.depth - 2: break                                                        # back at the title: that was no way on
            if q.slot is None and s.shown(): s.store(q)
            if q.steer is None or q.steer <= .4 and k % 4 == 3:
                if s.shown(): q.looked += 1; s.measure(q)
            if q.steer and q.steer > .4 and (not q.plays or q.fun / q.plays > .15): break
        s.log.append((first, 'P%d PUSH -> P%d%s steer %.2f' % (p.n, q.n, '*' if new else '', q.steer or 0))); return q, new
    def play(s, p, tries=10):
        """Steers the game for a while. Keeps to what moves the picture, turns when it stops."""
        c = s.c; first = len(c.pics); rng = s.rng; eff = p.eff; pen = p.touch; way = max(DIRS, key=lambda d: eff[d] * rng.uniform(.5, 1)); press = [None, 'A', 'B', 'Y', 'X', 'R', 'L']; good = {k: .3 for k in press}; dead = 0; fun = []
        good['B'] = good['A'] = good['Y'] = .5; spots = p.spots or []
        for k in range(tries):
            a = len(c.pics); b = press[rng.choice(7, p=np.array([good[x] for x in press]) / sum(good[x] for x in press))]
            if pen and rng.random() < .85:
                m = rng.random(); b = 'pen'
                if m < .35:                                                                     # hold the pen: things follow it
                    x, y = rng.integers((20, 20), (236, 172)); c.run(48, 0, (int(x), int(y))); c.run(6)
                elif m < .7:
                    q, z = rng.integers((20, 20), (236, 172), (2, 2))
                    for t in np.linspace(0, 1, 12): c.run(3, 0, tuple(int(v) for v in q + (z - q) * t))
                    c.run(12)
                else:                                                                           # tap where something moves
                    d = np.abs(c.small[-1][1].astype(int) - c.small[-4][1].astype(int)).max(-1); ys, xs = np.nonzero(d > 1)
                    for _ in range(3):
                        if len(ys) and rng.random() < .7: n = rng.integers(len(ys)); x, y = xs[n] * 8 + 4, ys[n] * 8 + 4
                        else: x, y = rng.integers((16, 16), (240, 176))
                        c.run(6, 0, (int(x), int(y))); c.run(12)
            elif b is None: c.run(54, KEY[way])
            else:
                for _ in range(3): c.run(9, KEY[way] | KEY[b]); c.run(9, KEY[way])
            d = s.steps(range(a, len(c.pics)), p.on); live = float(np.minimum(d, .5).mean()); fun.append(live); good[b] = .6 * good.get(b, .3) + .4 * min(1, live * 5 + .05)
            if live < .03: dead += 1; way = rng.choice([x for x in DIRS if x != way])
            elif rng.random() < .2: way = rng.choice([x for x in DIRS if x != BACK[way]])
            if dead >= 3: break
        f = float(np.mean(fun)); p.plays += 1; p.fun += f; s.steered.append((first, len(c.pics), p.steer, f)); s.log.append((first, 'P%d PLAY %s steer %.2f fun %.2f' % (p.n, 'pen' if pen else 'keys', p.steer, f)))
        return f
    # --- the whole run ----------------------------------------------------------------------------------------------------------------
    def watch(s, limit=4500):
        """The opening: only looks, until nothing has happened for eight seconds."""
        c = s.c; still = 0; first = len(c.pics)
        while (len(c.pics) - first) * STEP < limit:
            d = s.steps(c.run(60)); still = still + 1 if d.max() < .01 and c.small[-1].std() > 1 else 0
            if still >= 8: break
    def enough(s):                                      # plenty of lively play from several moments: no need to go on
        g = [(a, b) for a, b, v, f in s.steered if f >= .18]; return len(g) >= 12 and sum(b - a for a, b in g) >= 2600
    def go(s, frames):
        c = s.c; end = len(c.pics) + frames // STEP; s.watch(); s.opening = len(c.pics); p, new = s.place(len(c.pics) - 1); stale = 0; mark = s.opening
        while len(c.pics) < end and not s.enough():
            p.visits += 1
            good = [b for a, b, v, f in s.steered if f >= .16]; dry = max([mark, *good])
            if len(c.pics) - dry > 5000:                                                          # four minutes without play: this way is probably wrong (a set-up page, a shop, a contest)
                mark = len(c.pics); s.log.append((mark, 'OTHER WAY'))
                for x in s.places:
                    x.cold *= .1 if x.depth >= 3 else 1
                    if x.depth < 3: x.done = {k: (n + 2, 0) for k, (n, w) in x.done.items()}; x.tries = min(x.tries, 3); x.starts = 0      # the ways already taken count as tried
                stale = 9
            if not s.shown(): s.settle()
            q, _ = s.place(len(c.pics) - 1); p = q; ok = s.shown()
            if p.slot is None and ok: s.store(p)
            if ok and (p.steer is None or p.steer <= .4 and p.tries >= (3, 7, 14, 25, 40, 10 ** 9)[min(5, p.looked - 1)]): p.looked += 1; s.measure(p); s.log.append((len(c.pics), 'P%d steer %.2f idle %.2f %s' % (p.n, p.steer, p.idle, ' '.join('%s%.2f' % (k[:2] + k[-1], v) for k, v in p.eff.items()))))
            if p.steer and p.steer > .4 and ok and s.rng.random() < .85 / (1 + .7 * (p.leaves if p.plays else 0)) * max(.12, min(1, ((p.fun + .2) / (1 + p.plays) / .19) ** 3)):
                f = s.play(p); q, new = s.place(len(c.pics) - 1)
                if new: q.depth = p.depth + 1
                stale = 0 if new or f > .1 else stale + 1
            else:
                q, new, worth = s.explore(p); stale = 0 if new else stale + (worth < .4)
            p = q; s.depth = p.depth
            if stale >= 3 and p.depth >= 2 and s.shown() and s.rng.random() < .55 / (1 + 1.5 * p.pushed): p.pushed += 1; p, new = s.push(p); s.depth = p.depth; stale = 0 if new else 9
            if stale >= 5 or (stale >= 2 and s.rng.random() < .25):                              # nothing new: go back to the most promising place
                k = [x for x in s.places if x.slot is not None]
                if k: v = np.array([s.promise(x) for x in k]) ** 2; p = k[s.rng.choice(len(k), p=v / v.sum())]; p.starts += 1; c.slot('load', p.slot); s.depth = p.depth; s.log.append((len(c.pics), 'BACK to P%d' % p.n)); c.run(3); stale = 0
