#!/usr/bin/env python3
"""Sphere-trace the solid, shade it with the 2D art's own band rule, and
quantise to pixel art with a 1 px navy keyline and a coverage alpha.

The runtime blits what comes out of here; the DS compositor
(ThemeTextures::drawObjectRect) already blends a 5-bit alpha against the real
theme backdrop, so the silhouette's anti-aliasing costs nothing extra and the
art never has to guess what it is standing on.
"""
import math
import numpy as np

import arrow3d as A

SS_DEFAULT = 8
KEYLINE_PX = 1.0
# One supersample at ss=8 subtends about 0.083 object units at the object's
# distance, so 0.03 is a third of a sample: the silhouette carries a systematic
# outward bias under 0.05 px, identical in every frame, which is what matters -
# a bias that is the same everywhere cannot shimmer between frames.
EPS = 0.03
MAX_STEPS = 320
unresolved = 0


# ------------------------------------------------------------------ marching
def march(origin, direction, steps=MAX_STEPS, eps=EPS):
    """origin (3,), direction (...,3) unnormalised.  Returns (hit, point).

    The solid lives entirely inside |z| <= HALF (it is a flat medial set
    dilated by a ball of that radius), so the search is clipped to that slab as
    well as to the bounding sphere.  That is what keeps a ray grazing the inside
    of the bend's counter from creeping for eighty units and running out of
    steps - the failure that speckled the first render's tunnel wall.
    """
    global unresolved
    n = np.linalg.norm(direction, axis=-1, keepdims=True)
    d = direction / n
    centre = np.array(A.to_object(12.3, 9.6, 0.0))
    radius = 40.0
    oc = origin - centre
    b = np.sum(d * oc, axis=-1)
    c = float(np.dot(oc, oc)) - radius * radius
    disc = b * b - c
    live = disc > 0.0
    sq = np.sqrt(np.maximum(disc, 0.0))
    t = np.maximum(-b - sq, 0.0)
    tmax = -b + sq
    # the z slab, in object units
    zh = A.HALF * A.GRID_SCALE
    dz = d[..., 2]
    oz = origin[2]
    with np.errstate(divide='ignore', invalid='ignore'):
        ta = (-zh - oz) / dz
        tb = (zh - oz) / dz
    lo = np.where(np.abs(dz) > 1e-9, np.minimum(ta, tb), -np.inf)
    hi = np.where(np.abs(dz) > 1e-9, np.maximum(ta, tb), np.inf)
    flat = np.abs(dz) <= 1e-9
    live &= flat | (abs(oz) <= zh) | True
    t = np.maximum(t, np.where(np.isfinite(lo), lo, t))
    tmax = np.minimum(tmax, np.where(np.isfinite(hi), hi, tmax))
    live &= tmax > t
    t = np.where(live, t, 0.0)
    hit = np.zeros(t.shape, dtype=bool)
    for _ in range(steps):
        if not live.any():
            break
        idx = np.nonzero(live)
        p = origin + d[idx] * t[idx][..., None]
        dist = A.sdf_object(p)
        t[idx] += np.maximum(dist, eps * 0.5)
        done = dist < eps
        hit[idx] |= done
        stillLive = (~done) & (t[idx] < tmax[idx])
        live[idx] = stillLive
    unresolved = int(live.sum())
    p = origin + d * t[..., None]
    return hit, p


def normals(points):
    h = 0.01
    out = np.empty(points.shape, dtype=np.float64)
    for k in range(3):
        o = np.zeros(3)
        o[k] = h
        out[..., k] = A.sdf_object(points + o) - A.sdf_object(points - o)
    n = np.linalg.norm(out, axis=-1, keepdims=True)
    n[n == 0] = 1.0
    return out / n


# --------------------------------------------------------- screen-space ring
def _chamfer(mask, steps):
    """Depth inside `mask` in sample units, saturating at `steps`, using
    alternating 4- and 8-connected erosions (an octagon, ~3% off Euclidean)."""
    depth = np.zeros(mask.shape, dtype=np.float32)
    cur = mask.copy()
    for i in range(steps):
        p = np.zeros_like(cur)
        p[1:-1, 1:-1] = (cur[1:-1, 1:-1] & cur[:-2, 1:-1] & cur[2:, 1:-1]
                         & cur[1:-1, :-2] & cur[1:-1, 2:])
        if i % 2 == 1:
            p[1:-1, 1:-1] &= (cur[:-2, :-2] & cur[:-2, 2:] & cur[2:, :-2] & cur[2:, 2:])
        cur = p
        depth += cur
    return depth


def signed_screen_distance(hit, steps):
    inner = _chamfer(hit, steps)
    outer = _chamfer(~hit, steps)
    return inner - outer


# ------------------------------------------------------------------- render
class Frame:
    __slots__ = ('index', 'alpha', 'x0', 'y0', 'w', 'h')

    def __init__(self, index, alpha, x0, y0):
        self.index, self.alpha = index, alpha
        self.x0, self.y0 = x0, y0
        self.h, self.w = index.shape


PAL_BANDS = 5
IDX_TRANSPARENT = 0
IDX_BAND0 = 1                     # .. IDX_BAND0 + PAL_BANDS - 1
IDX_OUT_DARK = 6
IDX_OUT_LIGHT = 7
IDX_MID0 = 8                      # band midtones, 4 of them


def palette(midtones=True):
    pal = [(0, 0, 0)]
    pal += list(A.BANDS)
    pal.append(A.OUTLINE_DARK)
    pal.append(A.OUTLINE_LIGHT)
    if midtones:
        for k in range(PAL_BANDS - 1):
            a, b = A.BANDS[k], A.BANDS[k + 1]
            pal.append(tuple(int(round((a[c] + b[c]) / 2.0)) for c in range(3)))
    return pal


def bbox_for(cam, margin=3):
    """Project the solid's own extent - the mark's outline at both extreme
    z - and take the screen rectangle it needs."""
    pts = []
    for piece in A.BOUNDARY:
        if piece[0] == 'seg':
            for t in np.linspace(0, 1, 24):
                pts.append((piece[1][0] * (1 - t) + piece[2][0] * t,
                            piece[1][1] * (1 - t) + piece[2][1] * t))
        else:
            c, R, a0, a1 = piece[1], piece[2], piece[3], piece[4]
            for a in np.linspace(a0, a1, 48):
                pts.append((c[0] + R * math.cos(a), c[1] + R * math.sin(a)))
    xs, ys = [], []
    for gx, gy in pts:
        for gz in (-A.HALF, 0.0, A.HALF):
            X, Y, Z = A.to_object(gx, gy, gz)
            sx, sy = cam.project(X, Y, Z)
            xs.append(sx)
            ys.append(sy)
    return (int(math.floor(min(xs))) - margin, int(math.floor(min(ys))) - margin,
            int(math.ceil(max(xs))) + margin, int(math.ceil(max(ys))) + margin)


def render(cam, rect, ss=SS_DEFAULT, midtones=True, keyline=KEYLINE_PX,
           nbands=PAL_BANDS, midwin=0.85):
    x0, y0, x1, y1 = rect
    w, h = x1 - x0, y1 - y0
    xs = (x0 + (np.arange(w * ss) + 0.5) / ss).astype(np.float64)
    ys = (y0 + (np.arange(h * ss) + 0.5) / ss).astype(np.float64)
    SX, SY = np.meshgrid(xs, ys)
    origin, dirs = cam.rays(SX, SY)
    origin = origin.reshape(3)
    hit, pts = march(origin, dirs)

    bandf = np.zeros(hit.shape, dtype=np.float32)
    if hit.any():
        n = normals(pts[hit])
        L = cam.light_object(A.WORLD_LIGHT)
        ndotl = n @ L
        bandf[hit] = np.clip(0.16 + 0.92 * ndotl, 0.0, 1.0) * nbands

    # coverage and the band, resolved per output pixel
    hb = hit.reshape(h, ss, w, ss)
    cov = hb.mean(axis=(1, 3))
    bb = bandf.reshape(h, ss, w, ss)
    tot = hb.sum(axis=(1, 3))
    mean_band = np.where(tot > 0, bb.sum(axis=(1, 3)) / np.maximum(tot, 1), 0.0)

    # the keyline: the outermost ring, measured in screen space
    sd = signed_screen_distance(hit, int(math.ceil(2.5 * ss)))
    sd_px = sd.reshape(h, ss, w, ss).mean(axis=(1, 3)) / ss

    index = np.zeros((h, w), dtype=np.uint8)
    alpha = np.zeros((h, w), dtype=np.uint8)
    body = cov > 0.0
    lit = mean_band >= 3.0
    ring = body & (sd_px < keyline)
    index[body] = IDX_BAND0 + np.clip(np.floor(mean_band[body]), 0, nbands - 1).astype(np.uint8)
    if midtones:
        frac = mean_band - np.floor(mean_band)
        k = np.clip(np.floor(mean_band), 0, nbands - 1).astype(np.int32)
        soft = body & (~ring) & (frac > midwin) & (k < nbands - 1)
        index[soft] = (IDX_MID0 + k[soft]).astype(np.uint8)
        soft2 = body & (~ring) & (frac < 1.0 - midwin) & (k > 0)
        index[soft2] = (IDX_MID0 + k[soft2] - 1).astype(np.uint8)
    index[ring] = np.where(lit[ring], IDX_OUT_LIGHT, IDX_OUT_DARK)
    alpha[body] = np.clip(np.round(cov[body] * 31.0), 1, 31).astype(np.uint8)
    return Frame(index, alpha, x0, y0)


# --------------------------------------------------------------- output help
def to_rgba(frame, pal):
    h, w = frame.index.shape
    out = np.zeros((h, w, 4), dtype=np.uint8)
    for i, c in enumerate(pal):
        m = (frame.index == i) & (frame.alpha > 0)
        if not m.any():
            continue
        out[m, 0] = c[0] * 255 // 31
        out[m, 1] = c[1] * 255 // 31
        out[m, 2] = c[2] * 255 // 31
    out[..., 3] = (frame.alpha.astype(np.uint16) * 255 // 31).astype(np.uint8)
    return out
