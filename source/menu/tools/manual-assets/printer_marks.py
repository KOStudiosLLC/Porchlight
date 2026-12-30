"""Where the printer's corner marks say a booklet's pages end. The marks are double: the inner line is the page, the outer the bleed.
A sheet is two pages, folded in its middle. Used by build_case_interior.py; by itself it prints what it finds: printer_marks.py PDF..."""
import subprocess, sys, tempfile; from pathlib import Path
import numpy as np; from PIL import Image
Image.MAX_IMAGE_PIXELS = None; DPI = 300; NEAR = 3
def runs(a):                                       # a: ink, rows = along the edge we look from; per column the first run of ink from the edge: (column, start, length)
    d = a.argmax(0); has = a.any(0); out = []
    for x in np.flatnonzero(has):
        y = d[x]; col = a[y:, x]; n = int((~col).argmax()) if not col.all() else len(col); out.append((x, y, n))
    return out
def side(ink, every=False):                                     # thin lines that begin at the same distance from this edge: white outside them, and white on both sides for 0.1 inch; what they run into does not matter
    n = int(.1 * DPI); d = ink.argmax(0); m = []; w = ink.shape[1]
    for x in np.flatnonzero(ink.any(0)):
        y = d[x]
        if y + n > ink.shape[0] or not ink[y:y + n, x].all(): continue
        if m and x - m[-1][-1][0] == 1 and abs(m[-1][-1][1] - y) <= NEAR: m[-1].append((x, y))
        else: m.append([(x, y)])
    g = []
    for q in m:
        a, b, y = q[0][0], q[-1][0], min(v[1] for v in q)
        if len(q) <= 5 and a > 9 and b < w - 10 and ink[y + 2:y + n - 2, a - 9:a - 3].mean() < .02 and ink[y + 2:y + n - 2, b + 4:b + 10].mean() < .02: g.append(((a + b) / 2, y))
    if every: return [x for x, _ in g]
    best = []; at = 0
    for _, y in g:
        v = [x for x, u in g if abs(u - y) <= NEAR]
        if len(v) > len(best) or (len(v) == len(best) and y < at): best, at = v, y
    return best
def pair(a, b): return sorted((p + q) / 2 for p in a for q in b if abs(p - q) <= NEAR)
def inner(v, size):                                # the nearest line on both sides of the middle of all of them
    if len(v) < 2: return None
    c = (v[0] + v[-1]) / 2; lo = [q for q in v if q < c - size * .1]; hi = [q for q in v if q > c + size * .1]
    return (max(lo), min(hi)) if lo and hi else None
def marks(grey):
    ink = np.asarray(grey) < 150; h, w = ink.shape
    x = inner(pair(side(ink), side(ink[::-1])), w); y = inner(pair(side(ink.T), side(ink.T[::-1])), h)
    return (x[0], y[0], x[1], y[1]) if x and y else None
def known(grey, size):                             # the page's size is known from the other sheets: lines that lie just so far apart, the most of them, on whichever side they are seen
    ink = np.asarray(grey) < 150; at = []
    for a, n in ((ink, size[0]), (ink.T, size[1])):
        votes = []
        v = side(a, True) + side(a[::-1], True); votes += [(x + y - n) / 2 for x in v for y in v if abs(y - x - n) <= 2.5]
        if not votes: return None
        best = max(votes, key=lambda x: (sum(abs(x - y) <= 2.5 for y in votes))); near = [y for y in votes if abs(best - y) <= 2.5]
        if any(sum(abs(x - y) <= 2.5 for y in votes) >= len(near) for x in votes if abs(x - best) > 5): return None        # two answers: none
        at.append(sum(near) / len(near))
    return (at[0], at[1], at[0] + size[0], at[1] + size[1])
def sheets(pics):                                  # every sheet of one booklet: its page, all of one size; None where nothing says so
    M = [marks(p) for p in pics]; S = [(m[2] - m[0], m[3] - m[1]) for m in M if m]
    if len(S) < max(2, len(M) // 4): return [None] * len(M), None
    size = tuple(float(np.median([q[i] for q in S])) for i in (0, 1)); out = []
    for m, p in zip(M, pics):
        if m and all(abs(m[i + 2] - m[i] - size[i]) <= 3 for i in (0, 1)): x, y = (m[0] + m[2] - size[0]) / 2, (m[1] + m[3] - size[1]) / 2; out.append((x, y, x + size[0], y + size[1]))
        else: out.append(known(p, size))
    return out, size
if __name__ == '__main__':
    for pdf in sys.argv[1:]:
        with tempfile.TemporaryDirectory() as t:
            subprocess.run(['pdftoppm', '-r', str(DPI), '-gray', pdf, t + '/s'], check=True, stderr=subprocess.DEVNULL); P = sorted(Path(t).glob('s-*')); print(Path(pdf).name, len(P), 'sheets')
            pics = [Image.open(p).copy() for p in P]; M, size = sheets(pics); k = 72 / DPI
            print('page size', size and '%.2f x %.2f points, %.1f x %.1f mm' % (size[0] * k, size[1] * k, size[0] / DPI * 25.4, size[1] / DPI * 25.4), ' found on', sum(m is not None for m in M), 'of', len(M))
            print(' '.join('%d:%s' % (i + 1, 'none' if not m else '%.1f,%.1f' % (m[0] * k, m[1] * k)) for i, m in enumerate(M)))
