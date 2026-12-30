"""chooser.py: picks the title and the liveliest different scenes out of everything player.py saw.

A scene is 45 pictures of one screen. Each gets a kind:
  play   the game was being steered, and the picture moves smoothly
  film   it moves smoothly by itself: an opening, a demonstration, a story scene
  page   menus, text pages, titles: hardly moves, or only jumps from page to page. Never used unless asked for.
Rules learnt from cutting some hundreds of these clips by hand: real play first; different places, not one place four times; no walls, no empty
sky, no pages; the title about a second; start bright, because the menu blends the first pictures over its wallpaper; never black or blank."""
import numpy as np
T = 45; TITLE = 20
def writing(p):
    """Share of a half-size picture's squares that hold writing or line drawing: two to five colours, many edges."""
    b = p.reshape(12, 8, 16, 8).swapaxes(1, 2).reshape(192, 8, 8); e = (b[:, :, 1:] != b[:, :, :-1]).sum((1, 2)) + (b[:, 1:] != b[:, :-1]).sum((1, 2))
    return float(np.mean([14 <= n and 1 < len(np.unique(q)) <= 5 for n, q in zip(e, b)]))
def rows(p):
    """How evenly spaced the lines of a half-size picture are: near 1 for a list of languages or a menu, low for a title."""
    g = (p & 31) * .3 + (p >> 5 & 31) * .59 + (p >> 10 & 31) * .11; e = np.minimum((np.abs(np.diff(g[:, 16:112], axis=1)) > 4).sum(1).astype(float), 40)
    if e.sum() < 40: return 0.
    e -= np.convolve(np.pad(e, 15, mode='edge'), np.ones(31) / 31, 'valid'); v = (e * e).mean(); return max(float((e[:-l] * e[l:]).mean() / v) for l in range(7, 20))
def light(S): return S @ (.3, .59, .11)

class Film:
    """Measurements of all small pictures S (n, 2 screens, 24, 32, 3; 0 to 31)."""
    def __init__(s, S, breaks, steered, opening, picture):
        s.S = S; s.picture = picture; s.memo = {}; n = s.n = len(S); s.opening = opening; L = light(S); s.mean = L.reshape(n, 2, -1).mean(2); s.std = L.reshape(n, 2, -1).std(2)
        s.step = np.zeros((n, 2)); s.step[1:] = (np.abs(S[1:].astype(np.int16) - S[:-1]).max(-1) > 1).reshape(n - 1, 2, -1).mean(2)
        s.joined = np.ones(n, bool)
        for b in breaks:
            if b: s.joined[max(0, b - 1):b + 2] = False
        s.steer = np.zeros(n)                                                            # 0 not steered, to 1 really played: steering has to move much
        for a, b, v, fun in steered: s.steer[int(a):int(b)] = min(1, max(0, (fun - .05) / .12)) * (v > .4)
        q = (S @ (1, 32, 1024)).reshape(n, 2, -1); s.flat = np.zeros((n, 2)); s.kinds = np.zeros((n, 2)); last = {}
        for i in range(n):
            for k in (0, 1):
                if i and s.step[i, k] == 0 and i - 1 in last: s.flat[i, k], s.kinds[i, k] = s.flat[i - 1, k], s.kinds[i - 1, k]; continue
                c = np.sort(np.unique(q[i, k], return_counts=True)[1])[::-1]; s.flat[i, k] = c[0] / 768; s.kinds[i, k] = c.cumsum().searchsorted(.6 * 768) + 1      # share of the commonest colour; colours that fill 60 %
            last[i] = 1; last.pop(i - 1, None)
        s.every = S[::15].astype(np.int16); s.bad = (s.std < 1.2) | (s.mean < 1.5) | (s.mean > 29.5)
    def words(s, i, k):                                                                   # writing that stands still during the scene
        if (i, k) not in s.memo:
            m = [i, i + T // 2, i + T - 1]; still = (np.abs(s.S[i:i + T:6, k].astype(int) - s.S[i, k]).max(-1).max(0) <= 2).mean(); s.memo[i, k] = np.mean([writing(s.picture(j, k)) for j in m]) * (.4 + .6 * still) + .6 * max(0, np.max([rows(s.picture(j, k)) for j in m]) - .4)
        return s.memo[i, k]
    def seen(s, i, k): return float((np.abs(s.every[:, k] - s.S[i, k]).mean((1, 2, 3)) < 2.2).mean())                  # how much of the whole run looks like this
    def scene(s, i, k):
        """(value, kind) of the scene that starts at picture i on screen k, or None"""
        w = slice(i, i + T)
        if s.bad[w, k].any() or s.std[w, k].min() < .45 * np.median(s.std[w, k]) or not s.joined[i + 1:i + T].all(): return None
        d = s.step[i + 1:i + T, k]; tot = d.sum(); top = np.sort(d)[::-1]; jumps = top[:3].sum() / max(tot, 1e-6); alive = (d > .004).mean(); move = np.minimum(d, .35).mean()
        run = still = 0
        for v in d: run = run + 1 if v < .004 else 0; still = max(still, run)
        cuts = int((d > .85).sum()); flat = s.flat[w, k].mean(); kinds = s.kinds[w, k].mean(); steer = s.steer[w].mean(); a, b = s.S[i, k].astype(int), s.S[i + T - 1, k].astype(int); goes = (np.abs(a - b).max(-1) > 2).mean()
        rich = min(1, kinds / 25) * (1 - max(0, flat - .35)) * min(1, s.std[w, k].mean() / 5); lum = s.mean[w, k].mean(); bright = min(1, lum / 8)
        smooth = alive > .55 and jumps < .45 and still < 15
        kind = 'play' if steer > .4 and alive > .35 and jumps < .55 and still < 22 else 'film' if smooth and move > .03 else 'page'
        value = (move * 2.2 + goes * .5 + alive * .25) * (.25 + rich) * (.5 + .5 * bright) * (1 - min(cuts, 4) * .12) * (1 - .6 * jumps) * (1 - min(still, 40) / 60) / (1 + 14 * s.seen(i + T // 2, k))
        if kind == 'play': value *= .3 + 2 * steer ** 2
        if kinds < 6 or flat > .72: value *= .35
        return value, kind

def title(f):
    """In the opening: a colourful picture that stays. Not a page of text, not a maker's sign on black or white."""
    best = None; end = min(f.n, f.opening + 1500)
    for k in (0, 1):
        i = 0
        while i < end:
            j = i + 1; a = f.S[i, k].astype(int)
            while j < end and np.abs(f.S[j, k] - a).mean() < 2.5: j += 1
            if j - i >= 40 and not f.bad[i:j, k].any():
                m = (i + j) // 2; q = f.S[m, k].astype(int); co = q @ (1, 32, 1024); ink = co != np.bincount(co.ravel()).argmax(); vivid = min(1, (q.max(-1) - q.min(-1))[ink].mean() / 10) if ink.any() else 0; flat = f.flat[m, k]; kinds = min(1, f.kinds[m, k] / 20); p = f.picture(m, k)
                if flat < .62 or vivid > .3 and flat < .85:
                    v = min(j - i, 900) ** .6 * (1.25 - flat) * (.3 + vivid) * (.3 + kinds) * (2 if k == 0 else 1) * min(1, f.mean[m, k] / 6) * (.6 if i > f.opening + 200 else 1)
                    v *= (1 - min(.9, 2.2 * max(0, rows(p) - .35))) * (1 - min(.85, 4 * max(0, writing(p) - .22)))
                    if best is None or v > best[0]: best = (v, min(max(i, m - TITLE // 2), j - TITLE), k)
            i = j
    return best and best[1:]

def sure(f, shots):
    """How likely the clip is any good, 0 to 100: from how lively its two middling scenes are. Set by eye on sixty runs of known games: below SURE it was bad
    three times in eight, above it once in twelve."""
    v = sorted(r[0] if r else 0. for r in (f.scene(i, k) for i, k, n, kind in shots if n == T)); m = (v[1] + v[2]) / 2; return round(100 * m / (m + .45))
SURE = 55
def choose(f, anyway=False, want=4):
    """[(first picture, screen, pictures, kind)], 200 pictures in all, or None; and what was found, as words."""
    C = [];
    for k in (0, 1):
        for i in range(0, f.n - T, 6):
            r = f.scene(i, k)
            if r and (r[0] > .05 or anyway): C.append((r[0], i, k, r[1]))
    t = title(f)
    if t:                                                                                       # the title on one screen: the other one is no scene of play, at most a film
        a = f.S[t[0], t[1]].astype(int); up = np.array([np.abs(f.S[i, t[1]] - a).mean() < 2.5 for i in range(0, f.n, 6)])
        C = [(v * (.5 if up[(i + T // 2) // 6] else 1), i, k, 'film' if kind == 'play' and up[(i + T // 2) // 6] else kind) for v, i, k, kind in C]
    C.sort(reverse=True); C = sorted([(v * (1 - min(.85, 3.5 * max(0, f.words(i, k) - .1))), i, k, kind) for v, i, k, kind in C[:500]], reverse=True); got = []; mid = lambda i, k: f.S[i + T // 2, k].astype(int)
    def fill(kinds, limit, floor, needs=(5., 3.2, 2.)):
        for need in needs + (0., -1.) * ('page' in kinds):
            for v, i, k, kind in C:
                if len(got) >= limit or v < floor: break
                if kind in kinds and all(abs(i - g[0]) >= T + 5 and np.abs(mid(i, k) - mid(g[0], g[1])).mean() > need for g in got) and (t is None or need <= 0 or np.abs(mid(i, k) - f.S[t[0], k].astype(int)).mean() > (6 if k == t[1] else 3)): got.append((i, k, T, kind))
    fill(('play',), want, .16); play = len(got); fill(('film',), want, .12); moving = len(got)
    if len(got) < want: fill(('play', 'film'), want, .2, (1.,))                                # another moment of a good place is better than a menu
    if len(got) < want: fill(('play', 'film'), want, .07)
    say = '%d scenes of play, %d of film' % (play, moving - play)
    if anyway and len(got) < want: fill(('play', 'film', 'page'), want, -1.)
    if len(got) < want: return None, say
    got.sort(); shots = [(t[0], t[1], TITLE, 'title')] + got if t else got
    if not t:                                                                                   # no title found: one more short scene
        ok = lambda i, k: 0 <= i < f.n - TITLE and f.joined[i + 1:i + TITLE].all() and not f.bad[i:i + TITLE, k].any() and all(i + TITLE <= a or i >= a + n for a, _, n, _ in got)
        x = next(((i, k) for v, i, k, kind in C if (kind != 'page' or anyway) and ok(i, k)), None)
        if x is None: return None, say + ', no title'
        shots = sorted(got + [(x[0], x[1], TITLE, 'short')])
    B = [f.mean[i:i + 12, k].mean() for i, k, n, _ in shots]                                    # the loop may start at any scene: first the title, unless it is dark
    if B[0] < 7:
        z = [j for j in range(1, len(shots)) if B[j] >= 7] or [int(np.argmax(B))]; shots = shots[z[0]:] + shots[:z[0]]
    return shots, say + ', %d %% sure' % sure(f, shots)
