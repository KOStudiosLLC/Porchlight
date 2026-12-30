#!/usr/bin/env python3
"""Round 4 renderer: the SAME analytic solid (round 3's arrow3d.py, imported,
never edited), resolved the way the family is drawn.

Family rules this follows (measured, STYLE-FAMILY.md):
  * HARD pixels.  Every body pixel of the case, the folder and the plaque is
    alpha 31; the only soft thing on the stage is the ground shadow.  So a pixel
    here is body when the majority of its 64 samples hit the solid, and nothing
    is ever partially transparent.
  * CLEAN tones.  The family's surfaces are flat tones with clean edges and no
    dithering.  A round solid cannot be one tone, so its lighting is posterised
    into the approved tile's own five bands; band membership is decided per
    pixel by MAJORITY over the samples, then one-pixel islands and one-pixel
    bumps on a band edge are removed.
  * The light is fixed to the OBJECT (the family pre-lights its faces: a face
    keeps its tone as the object turns), from the upper right and in front.
  * One hard navy line, one pixel, INSIDE the silhouette (the case carries its
    dark moulded rim inside its own silhouette too), in the tile's two navy tones.
"""
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
R3SRC = os.path.normpath(os.path.join(HERE, '..', '..', 'src'))
if R3SRC not in sys.path:
    sys.path.append(R3SRC)          # append, so round 4's own modules win on a name clash

import arrow3d as A                 # noqa: E402  round 3's solid and camera
import render as R3                 # noqa: E402  round 3's marcher and normals
import cfg4 as C                    # noqa: E402

_configured = None


def setup(head_scale=None, grid_offset=None):
    """Configure round 3's module-level solid.  Idempotent per argument set."""
    global _configured
    hs = C.HEAD_SCALE if head_scale is None else head_scale
    key = (hs, grid_offset)
    if _configured == key:
        return
    A.set_leg(C.LEG_END_X)
    A.KHEAD, A.KJOINT, A.DOME_D = C.KHEAD, C.KJOINT, C.DOME_D
    # the approved head polygon, optionally scaled about the middle of its own base
    base = [(x * 32.0 - 4.0, y * 32.0 - 6.0) for x, y in A._HEAD_CELL]
    bx, by = 8.0, A.AXIS_Y
    A.HEAD = [(bx + (x - bx) * hs, by + (y - by) * hs) for x, y in base]
    A._BASE_X = A.HEAD[2][0]
    A._BASE_TOP, A._BASE_BOT = A.HEAD[2][1], A.HEAD[3][1]
    planes = []
    for i in range(len(A.HEAD)):
        ax, ay = A.HEAD[i]
        cx, cy = A.HEAD[(i + 1) % len(A.HEAD)]
        ex, ey = cx - ax, cy - ay
        L = math.hypot(ex, ey)
        planes.append((-ey / L, ex / L, ax, ay))
    A._HEAD_PLANES[:] = planes
    A._DOME_C = None
    A.BOUNDARY = A._boundary()
    if grid_offset is not None:
        A.GRID_OFFSET = tuple(grid_offset)
    _configured = key


_light = None


def light_object():
    """The family light: given in the viewer's frame AT THE REST POSE, carried
    into the object's frame once, and fixed to the object from then on."""
    global _light
    if _light is None:
        rest = A.Camera(yaw_deg=C.YAW_REST, tilt_deg=C.TILT_REST)
        v = np.array(C.norm(C.LIGHT_VIEW), dtype=np.float64)
        _light = rest._to_object(v)
        _light = _light / np.linalg.norm(_light)
    return _light


def camera(yaw_deg, tilt_deg=None, lift=None, scale=None):
    return A.Camera(yaw_deg=yaw_deg, tilt_deg=C.TILT_REST if tilt_deg is None else tilt_deg,
                    lift=C.REST_LIFT if lift is None else lift,
                    scale=C.REST_SCALE if scale is None else scale, light_obj=light_object())


def sample(cam, rect, ss=C.SS):
    """-> hit (H*ss, W*ss) bool, v (H*ss, W*ss) float32 lighting value in 0..1."""
    x0, y0, x1, y1 = rect
    w, h = x1 - x0, y1 - y0
    xs = (x0 + (np.arange(w * ss) + 0.5) / ss).astype(np.float64)
    ys = (y0 + (np.arange(h * ss) + 0.5) / ss).astype(np.float64)
    SX, SY = np.meshgrid(xs, ys)
    origin, dirs = cam.rays(SX, SY)
    hit, pts = R3.march(origin.reshape(3), dirs)
    v = np.zeros(hit.shape, dtype=np.float32)
    if hit.any():
        n = R3.normals(pts[hit])
        ndotl = n @ cam.light_object(None)
        v[hit] = np.clip(0.16 + 0.92 * ndotl, 0.0, 1.0)      # the tile's own band rule
    return hit, v


# ------------------------------------------------------------------ cleanup
def _n4(a, fill):
    p = np.pad(a, 1, constant_values=fill)
    return p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]


def clean_mask(m, rounds=4):
    """Remove one-pixel bumps and pits from a hard silhouette: a pixel that
    disagrees with at least three of its four neighbours takes their value."""
    m = m.copy()
    for _ in range(rounds):
        u, d, l, r = _n4(m, False)
        same = (u == m).astype(np.int8) + (d == m) + (l == m) + (r == m)
        flip = same <= 1
        if not flip.any():
            break
        m = np.where(flip, ~m, m)
    return m


def clean_bands(band, inside, rounds=6):
    """One-pixel islands and one-pixel bumps on a band edge go to the band most
    of their inside-neighbours have.  Only `inside` pixels vote or change."""
    band = band.copy()
    for _ in range(rounds):
        nb = _n4(band, -1)
        ni = _n4(inside, False)
        same = np.zeros(band.shape, np.int8)
        cnt = np.zeros(band.shape, np.int8)
        for b, i in zip(nb, ni):
            same += ((b == band) & i)
            cnt += i
        lonely = inside & (cnt >= 3) & (same <= cnt - 3)       # at most one ally among >=3 neighbours
        lonely |= inside & (cnt == 2) & (same == 0)
        if not lonely.any():
            break
        # most common neighbour band
        best = band.copy()
        bestc = np.zeros(band.shape, np.int8)
        for k in range(C.NBANDS):
            ck = np.zeros(band.shape, np.int8)
            for b, i in zip(nb, ni):
                ck += ((b == k) & i)
            take = ck > bestc
            best = np.where(take, k, best)
            bestc = np.where(take, ck, bestc)
        band = np.where(lonely, best, band)
    return band


MIN_PATCH = 4          # a patch of one tone smaller than this is a speck or a dash, not a band


def clean_patches(band, inside, rounds=4):
    """Pixel-art hygiene for the five tones, on top of the majority vote.

    Where the lighting changes faster than a pixel (the rolled rim of the head,
    the inside of the bend) a tone can be narrower than one pixel, and a vote
    per pixel then draws it as DASHES: present on one row, absent on the next.
    A tone is therefore kept only where it holds together: every 8-connected
    patch of one tone smaller than MIN_PATCH pixels is dissolved into the tone
    most of its neighbours have.  A thin band that is continuous survives
    whole; one that has broken into dashes disappears whole.  Then a single
    pass takes off one-pixel bumps (a pixel with one ally and three neighbours
    of one other tone).  Only `inside` pixels vote or change."""
    from scipy import ndimage as ndi
    band = band.copy()
    eight = np.ones((3, 3), int)
    for _ in range(rounds):
        kill = np.zeros(band.shape, bool)
        for k in range(C.NBANDS):
            lab, n = ndi.label((band == k) & inside, structure=eight)
            if n == 0:
                continue
            sizes = ndi.sum(np.ones(band.shape), lab, index=np.arange(1, n + 1))
            small = np.nonzero(sizes < MIN_PATCH)[0] + 1
            if len(small):
                kill |= np.isin(lab, small)
        # one-pixel bumps: one ally, three neighbours that all share another tone
        nb = _n4(band, -1)
        ni = _n4(inside & ~kill, False)
        same = np.zeros(band.shape, np.int8)
        cnt = np.zeros(band.shape, np.int8)
        for b, i in zip(nb, ni):
            same += ((b == band) & i)
            cnt += i
        others = [np.where(i & (b != band), b, -1) for b, i in zip(nb, ni)]
        omax = np.maximum.reduce(others)
        omin = np.minimum.reduce([np.where(o < 0, 99, o) for o in others])
        bump = inside & ~kill & (cnt == 4) & (same == 1) & (omax == omin)
        kill |= bump
        if not kill.any():
            break
        # dissolve: a killed pixel takes the commonest tone among its surviving neighbours
        todo = kill.copy()
        for _ in range(12):
            if not todo.any():
                break
            ok = inside & ~todo
            best = np.full(band.shape, -1)
            bestc = np.zeros(band.shape, np.int8)
            nb = _n4(band, -1)
            ni = _n4(ok, False)
            for k in range(C.NBANDS):
                ck = np.zeros(band.shape, np.int8)
                for b, i in zip(nb, ni):
                    ck += ((b == k) & i)
                take = ck > bestc
                best = np.where(take, k, best)
                bestc = np.where(take, ck, bestc)
            fill = todo & (best >= 0)
            if not fill.any():
                break
            band = np.where(fill, best, band)
            todo &= ~fill
    return band


def resolve(hit, v, ss=C.SS, line=True):
    """Samples -> hard pixel-art frame.  Returns index (H,W) uint8 (0 = clear)."""
    H, W = hit.shape[0] // ss, hit.shape[1] // ss
    hb = hit.reshape(H, ss, W, ss)
    cov = hb.mean(axis=(1, 3))
    body = clean_mask(cov >= 0.5)
    bs = np.clip((v * C.NBANDS).astype(np.int32), 0, C.NBANDS - 1)
    votes = np.stack([((bs == k) & hit).reshape(H, ss, W, ss).sum(axis=(1, 3)) for k in range(C.NBANDS)], axis=-1)
    band = votes.argmax(axis=-1)
    tot = hb.sum(axis=(1, 3))
    vmean = np.where(tot > 0, (v * hit).reshape(H, ss, W, ss).sum(axis=(1, 3)) / np.maximum(tot, 1), 0.0)
    # a body pixel the cleanup added, or one with no samples: borrow from a neighbour
    orphan = body & (tot == 0)
    if orphan.any():
        for b in _n4(band, 0):
            band = np.where(orphan, np.maximum(band, b), band)
    u, d, l, r = _n4(body, False)
    ring = body & ~(u & d & l & r) if line else np.zeros_like(body)
    inner = body & ~ring
    band = clean_patches(band, inner)
    index = np.zeros((H, W), np.uint8)
    index[inner] = (C.IDX_BAND0 + band[inner]).astype(np.uint8)
    if line:
        lit = vmean >= C.LIT_CUT
        # the line's two tones change over along the ring in clean runs, not pixel by pixel
        litc = clean_bands(lit.astype(np.int64), ring, rounds=3).astype(bool) if ring.any() else lit
        index[ring] = np.where(litc[ring], C.IDX_LINE_LIGHT, C.IDX_LINE_DARK)
    return index


def bbox_for(cam, margin=3):
    return R3.bbox_for(cam, margin=margin)


def render(cam, rect=None, ss=C.SS, line=True):
    rect = bbox_for(cam) if rect is None else rect
    hit, v = sample(cam, rect, ss)
    return resolve(hit, v, ss, line), rect


def to_px(index):
    """index frame -> (rgb555 uint16, alpha uint8 0/31)."""
    pal = np.array([0] + [0x8000 | r | (g << 5) | (b << 10) for r, g, b in C.PALETTE[1:]], dtype=np.uint16)
    return pal[index], np.where(index > 0, 31, 0).astype(np.uint8)


def silhouette(cam, rect=None, ss=4):
    """Hard body mask only (no shading) - for pose sweeps."""
    rect = bbox_for(cam) if rect is None else rect
    x0, y0, x1, y1 = rect
    w, h = x1 - x0, y1 - y0
    xs = (x0 + (np.arange(w * ss) + 0.5) / ss).astype(np.float64)
    ys = (y0 + (np.arange(h * ss) + 0.5) / ss).astype(np.float64)
    SX, SY = np.meshgrid(xs, ys)
    origin, dirs = cam.rays(SX, SY)
    hit, _ = R3.march(origin.reshape(3), dirs)
    cov = hit.reshape(h, ss, w, ss).mean(axis=(1, 3))
    return clean_mask(cov >= 0.5), rect


def clean_index(index):
    """clean_patches() on a finished frame (the navy line is left alone)."""
    inner = (index >= C.IDX_BAND0) & (index < C.IDX_LINE_DARK)
    band = np.where(inner, index.astype(np.int64) - C.IDX_BAND0, 0)
    band = clean_patches(band, inner)
    out = index.copy()
    out[inner] = (C.IDX_BAND0 + band[inner]).astype(np.uint8)
    return out
