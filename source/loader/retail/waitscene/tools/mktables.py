#!/usr/bin/env python3
"""mktables.py > source/tables.h : everything of the wait's scene that is worked out once and for all.

The beads are drawn here, ray by ray (a short tube seen from any side), as the settled model draws them (lanes/T/scene.py,
22 Dec 2026). A pixel's colour is a line in the bead's own colour, c * M + B, whatever the light does; so all pixels there
are can be sorted into 15 shades, and one icon colour is one palette row: shade 1 to 15, 0 is a hole. Needs numpy."""
import math, sys
import numpy as np
def bead(px, tilt, roll, ss=6):
    n = px * ss; r = np.linspace(-1.12, 1.12, n * 2 + 1)[1::2]; u, v = np.meshgrid(r, r); R, r1, h = .98, .44, .78
    c, s = math.cos(roll), math.sin(roll); a, b = u * c + v * s, -u * s + v * c
    ct, st = math.cos(tilt), math.sin(tilt); best = np.full(u.shape, 1e9); nrm = np.zeros(u.shape + (3,)); hole = np.zeros(u.shape, bool)
    O = np.stack([a, b * ct + 9 * st, b * st * -1 + 9 * ct], -1); D = np.array([0, -st, -ct])
    def put(t, N, ok, inner=False):
        nonlocal best
        m = ok & (t < best); best = np.where(m, t, best); nrm[m] = N[m]; hole[m] = inner
    for rad, sg in ((R, 1), (r1, -1)):
        A = D[0] ** 2 + D[1] ** 2
        if A > 1e-6:
            B = 2 * (O[..., 0] * D[0] + O[..., 1] * D[1]); C = O[..., 0] ** 2 + O[..., 1] ** 2 - rad * rad; q = B * B - 4 * A * C; rt = np.sqrt(np.maximum(q, 0))
            for k in (-1, 1):
                t = (-B + k * rt) / (2 * A); X = O + t[..., None] * D; N = np.stack([X[..., 0] / rad * sg, X[..., 1] / rad * sg, X[..., 2] * 0], -1)
                put(t, N, (q > 0) & (abs(X[..., 2]) < h) & ((N * D).sum(-1) < 0), sg < 0)
    if abs(D[2]) > 1e-6:
        for z in (h, -h):
            t = (z - O[..., 2]) / D[2]; X = O + t[..., None] * D; q = X[..., 0] ** 2 + X[..., 1] ** 2; N = np.zeros(X.shape); N[..., 2] = np.sign(z)
            put(t, N, (q < R * R) & (q > r1 * r1) & (z * D[2] < 0))
    N = nrm; back = np.stack([N[..., 0], N[..., 1] * ct - N[..., 2] * st, N[..., 1] * st + N[..., 2] * ct], -1)
    L = np.stack([back[..., 0] * c - back[..., 1] * s, back[..., 0] * s + back[..., 1] * c, back[..., 2]], -1); li = np.array([-.45, -.62, .65]); li /= np.linalg.norm(li)
    df = np.clip((L * li).sum(-1), 0, 1); half = li + np.array([0, 0, 1]); half /= np.linalg.norm(half); sp = np.clip((L * half).sum(-1), 0, 1) ** 24
    lum = np.where(hole, .42 + .25 * df, .66 + .52 * df); hit = best < 1e8
    f = lambda z: z.reshape(px, ss, px, ss).mean((1, 3)); al = f(hit * 1.); q = np.maximum(al, 1e-6)
    return al > .5, f(lum * hit) / q, f(sp * hit * ~hole) / q
LOOSE = [bead(9, t, r) for t, r in [(0, 0), (.45, .6), (.8, 2.2), (1.1, -.5), (1.35, .3), (1.5, 1.3), (.6, -1.9), (1.2, 2.8)]]
FLY = [bead(8, i * math.pi / 8, .5) for i in range(8)] + [bead(8, .12, 0, 8)]
SEAT_L = np.array([[.70, 1.10, 1.12, 1.02, .70], [1.10, 1.16, 1.04, 1.0, .88], [1.12, 1.04, .50, .94, .84], [1.02, 1.0, .94, .92, .80], [.70, .88, .84, .80, .64]])
SEAT_G = np.array([[0, 0, 0, 0, 0], [0, .55, .1, 0, 0], [0, .1, 0, 0, 0], [0] * 5, [0] * 5], float)
MELT = np.array([[1.0, 1.05, 1.05, 1.03, .97], [1.05, 1.07, 1.03, 1.0, .97], [1.05, 1.03, .93, 1.0, .96], [1.03, 1.0, 1.0, .99, .95], [.97, .97, .96, .95, .93]])
# a pixel as (M red, M green, M blue, B): what tint() of the model does to a colour is a line in it
def line(L, g):
    if L < 1: m = L ** .9 * .92 + np.array([.80, .78, .88]) * (1 - L) * .25; b = 14 * (1 - L)
    else: m = np.full(3, 1 - (L - 1) * 1.4); b = 255 * (L - 1) * 1.4
    return np.append(m, b + g * 215)
dark = lambda p, k: p * k
white = lambda p, k: np.append(p[:3] * (1 - k), p[3] * (1 - k) + 255 * k)
def lines(sp): al, l, g = sp; return [[line(l[y, x], g[y, x]) if al[y, x] else None for x in range(l.shape[1])] for y in range(l.shape[0])]
seat = [[line(SEAT_L[y, x], SEAT_G[y, x]) for x in range(5)] for y in range(5)]; flat = [[np.array([MELT[y, x]] * 3 + [5.]) for x in range(5)] for y in range(5)]
DARKS = (.97, .89); FLASH = (.55, .45, .35, .25, .15); IRON = 8
def iron(k): return [[white(seat[y][x] * (1 - k) + flat[y][x] * k, .5 * math.sin(math.pi * k)) for x in range(5)] for y in range(5)]
pics = dict(loose=[[[None if p is None else dark(p, d) for p in r] for r in lines(b)] for d in DARKS for b in LOOSE], fly=[lines(b) for b in FLY],
            flash=[[[white(p, w) for p in r] for r in seat] for w in FLASH], iron=[iron(i / IRON) for i in range(IRON + 1)])
# how far two pixels are apart to the eye: over colours of all kinds
REF = np.array([(r, g, b) for r in (20, 130, 245) for g in (20, 130, 245) for b in (20, 130, 245)], float)
see = lambda P: np.clip(P[:, None, :3] * REF[None] + P[:, None, 3:], 0, 255).reshape(len(P), -1)
weigh = dict(loose=2., fly=3., flash=1., iron=1.5); pts, wts = [], []
for k, L in pics.items():
    for i, p in enumerate(L):
        for r in p:
            for v in r:
                if v is not None: pts.append(v); wts.append((6. if k == 'iron' and i in (0, IRON) else weigh[k]) / len(L))
pts, wts = np.array(pts), np.array(wts); eye = see(pts); best = None
for seed in range(40):
    rg = np.random.default_rng(seed); C = pts[rg.choice(len(pts), 15, False, wts / wts.sum())]
    for _ in range(60):
        d = ((eye[:, None] - see(C)[None]) ** 2).sum(-1); a = d.argmin(1)
        C = np.array([np.average(pts[a == j], 0, wts[a == j]) if (a == j).any() else pts[(d.min(1) * wts).argmax()] for j in range(15)])
    e = (((eye[:, None] - see(C)[None]) ** 2).sum(-1).min(1) * wts).sum() / wts.sum() / REF.size
    if best is None or e < best[0]: best = (e, C)
C = best[1]; C = C[np.argsort(see(C).sum(1))]; shade = lambda p: 0 if p is None else int(((see(p[None])[0] - see(C)) ** 2).sum(1).argmin()) + 1
sys.stderr.write('15 shades, off by %.1f of 255 on average\n' % math.sqrt(best[0]))
o = []; w = o.append
w('/* Made by tools/mktables.py: do not edit. */')
w('/* beads that lie: each row its first pixel, its length, its shades; 0 is what one sees through the hole */')
w('/* a shade of a colour c (0..255 a channel): (c * m[channel] >> 8) + b */\nstatic const s16 shadeLine[15][4] = {%s};' % ', '.join('{%s}' % ', '.join(str(int(round(v * (256 if i < 3 else 1)))) for i, v in enumerate(p)) for p in C))
# beads the program draws itself: each row its first pixel, its length, its shades (0: seen through the bead's hole)
def rows(p):
    out = []
    for r in p:
        on = [i for i, v in enumerate(r) if v is not None]
        if not on: out += [0, 0]; continue
        out += [on[0], on[-1] + 1 - on[0]] + [shade(v) for v in r[on[0]:on[-1] + 1]]
    return out
def runs(name, L, n):
    data, at = [], []
    for p in L: at.append(len(data)); data += rows(p)
    w('static const u16 %sAt[%d] = {%s};' % (name, len(L), ', '.join(map(str, at)))); w('static const u8 %sRows[%d] = {%s};' % (name, len(data), ','.join(map(str, data))))
    return max(sum(v is not None for r in p for v in r) for p in L)
w('/* most pixels in a bead that lies: %d */' % runs('loose', pics['loose'], 9))
# the same and those that fly, for beads that move: a row is two words, a byte a pixel, 0 where nothing is; the ninth pixel in the last byte's upper half
def words(name, L, n):
    out = []
    for p in L:
        for r in p:
            v = [0 if a is None else shade(a) for a in r] + [0] * (9 - len(r)); assert max(v) < 16
            out.append('{0x%08x, 0x%08x}' % (sum(a << 8 * i for i, a in enumerate(v[:4])), sum(a << 8 * i for i, a in enumerate(v[4:8])) | v[8] << 28))
    w('#define %s_SIZE %d\nstatic const u32 %sWords[%d][2] = {%s};' % (name.upper(), n, name, len(out), ', '.join(out)))
words('fly', pics['fly'], 8); words('loose', pics['loose'], 9)
w('static const u8 ironSeat[%d][25] = {%s};   /* a bead on its peg, from bead (0) to melted flat (%d), with the iron\'s shine between */' % (IRON + 1, ', '.join('{%s}' % ','.join(str(shade(v)) for r in p for v in r) for p in pics['iron']), IRON))
w('#define IRON_STEPS %d' % IRON)
def tile(p):
    t = [0] * 8
    for y, r in enumerate(p):
        for x, v in enumerate(r): t[y] |= (v if isinstance(v, int) else shade(v)) << 4 * x
    return t
sh = lambda rx, ry: [[int(((x - 3.5) / rx) ** 2 + ((y - 3.5) / ry) ** 2 < 1) for x in range(8)] for y in range(8)]
tiles = [tile(p) for p in pics['fly']] + [tile(p) for p in pics['flash']] + [tile(sh(3, 2.4)), tile(sh(2.2, 1.8))]
w('/* the same as sprites: %d in flight, right over its peg, %d just landed, two shadows */' % (len(FLY) - 1, len(FLASH)))
w('#define TILE_OVER %d\n#define TILE_LANDED %d\n#define TILE_SHADOW %d' % (len(FLY) - 1, len(FLY), len(FLY) + len(FLASH)))
w('static const u32 spriteTiles[%d][8] __attribute__((section(".once"))) = {%s};' % (len(tiles), ',\n'.join('{%s}' % ','.join('0x%08x' % v for v in t) for t in tiles)))
FL = 26; q = np.arange(FL + 1) / FL; e = 1 - (1 - q) ** 1.7; i8 = lambda a: ', '.join(str(int(round(v * 256))) for v in a)
w('/* a flight: %d frames; how far along its bend, of 256 */\n#define FLIGHT %d' % (FL, FL))
w('static const u16 flyAlong[%d] = {%s};' % (FL + 1, i8(q * .55 + q * q * (3 - 2 * q) * .45)))
w('/* falling onto the heap from above the screen: what is left of the way, of 256; then two bounces, in 1/16 pixels */\n#define FALL 16\n#define BOUNCE 18')
w('static const u16 fallLeft[17] = {%s};\nstatic const u8 bounceUp[19] = {%s};' % (i8(1 - (np.arange(17) / 16) ** 2), ', '.join(str(int(round(abs(math.sin(b / 9 * math.pi)) * 5 * max(0, 1 - b / 18) * 16))) for b in range(19))))
w('/* the heap is a mound: a bead lies deeper by so much to stay near the edge, by |x - 128| / 8 */\nstatic const u8 mound[17] = {%s};' % ', '.join(str(int(round(26 * (i / 16) ** 2.2))) for i in range(17)))
# the leap: scale and height by the frame after the last bead landed (14..42)
def leap(d):
    if d <= 14: return 1., 0.
    if d <= 20: q = (d - 14) / 6; return 1 - .07 * math.sin(math.pi * q / 2), 3 * q
    q = min((d - 20) / 22, 1); return .93 + .16 * min(q * 2.4, 1) + 7 * max(q - .30, 0) ** 2.2, 3 - 12 * math.sin(min(q * 1.6, 1) * math.pi) * (q < .7)
L = [leap(d) for d in range(14, 43)]
w('/* the picture crouches and leaps: 256 / its size, and how far down it is in 1/16 pixels, from frame 14 to 42 after the last bead */')
w('static const u16 leapStep[29] = {%s};\nstatic const s16 leapDown[29] = {%s};' % (', '.join(str(int(round(256 / a))) for a, _ in L), ', '.join(str(int(round(b * 16))) for _, b in L)))
print('\n'.join(o))
