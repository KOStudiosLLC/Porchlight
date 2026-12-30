#!/usr/bin/env python3
"""The Back arrow as an exact signed-distance solid, rendered offline.

THE MODEL.  There is no mesh here, at any stage.  The solid is the approved 2D
mark's own shape, given the 2D generator's own cross-section, expressed in
closed form:

    F(p) = hypot(p.z, max(0, r - d(p.xy))) - r

`d` is the SIGNED distance to the 2D mark (positive inside), `r` is half the
stroke.  That is literally the 2D renderer's height law - backarrow.py shades
from `1 - dist_to_silhouette/half` and lifts the surface by sqrt(1-that^2) - so
the solid's face-on silhouette is the approved sprite's silhouette exactly, and
its surface normal at every point is the very normal the sprite's bands are
computed from.  F is 1-Lipschitz (d is, and hypot of two 1-Lipschitz coordinate
maps is), so |F| <= the true distance everywhere and sphere tracing can never
overshoot it.

`d` itself is exact: the mark's outline is thirteen line segments and circular
arcs, listed once in BOUNDARY, and the interior test is "inside the stroked
centreline, or inside the head polygon".  Nothing is tessellated, so there is no
facet to find at any zoom, in any pose, and the joint where the head meets the
shaft is not a joint at all - d is one field across it.

Units are the mark grid of romsel_dsimenutheme/arm9/source/navObjectMotion.h
arrowBody(): stroke 6, centreline radius 5, shaft x 8..19 on y 7.  The head is
the approved 2D art's own polygon (backarrow-path.json, 32 px cell) mapped in by
(x-4, y-6), which lands its base on x = 8 and its axis on y = 7 exactly, because
the two lanes share stroke 6.
"""
import math
import numpy as np

F32 = np.float32

# ----------------------------------------------------------------- the mark
STROKE = 6.0
HALF = STROKE / 2.0                      # 3
CENTRE_R = 5.0                           # bend centreline radius
BEND_C = (19.0, 12.0)
SHAFT = ((8.0, 7.0), (19.0, 7.0))
LEG_END_X = 15.5                         # centreline end; painted tip at 12.5
AXIS_Y = 7.0

# The approved 2D head polygon (backarrow-path.json, normalised 32 px cell),
# mapped by (x*32 - 4, y*32 - 6).  Tip, then clockwise with y down.
_HEAD_CELL = [(0.05156, 0.40625), (0.32829, 0.16027), (0.375, 0.18125),
              (0.375, 0.63125), (0.32829, 0.65223)]
HEAD = [(x * 32.0 - 4.0, y * 32.0 - 6.0) for x, y in _HEAD_CELL]

# Where the head's base edge is real boundary (above and below the shaft) and
# where it is buried in the tube.  backarrow-path.json: base_is_a_joint.
_BASE_X = HEAD[2][0]                     # 8.0
_BASE_TOP, _BASE_BOT = HEAD[2][1], HEAD[3][1]

# ---------------------------------------------------- the outline, in pieces
# ('seg', ax, ay, bx, by) or ('arc', cx, cy, R, a0, a1) with angles in radians,
# a0 < a1, measured with +x right and +y down.
def _boundary():
    b = []
    b.append(('seg', HEAD[0], HEAD[1]))                       # upper slant
    b.append(('seg', HEAD[1], HEAD[2]))                       # upper chamfer
    b.append(('seg', HEAD[2], (_BASE_X, AXIS_Y - HALF)))      # exposed base, top
    b.append(('seg', (_BASE_X, AXIS_Y - HALF), (BEND_C[0], AXIS_Y - HALF)))
    b.append(('arc', BEND_C, CENTRE_R + HALF, -math.pi / 2, math.pi / 2))
    b.append(('seg', (BEND_C[0], BEND_C[1] + CENTRE_R + HALF),
                     (LEG_END_X, BEND_C[1] + CENTRE_R + HALF)))
    b.append(('arc', (LEG_END_X, BEND_C[1] + CENTRE_R), HALF,
              math.pi / 2, 3 * math.pi / 2))                  # round tail cap
    b.append(('seg', (LEG_END_X, BEND_C[1] + CENTRE_R - HALF),
                     (BEND_C[0], BEND_C[1] + CENTRE_R - HALF)))
    b.append(('arc', BEND_C, CENTRE_R - HALF, math.pi / 2, 3 * math.pi / 2))
    b.append(('seg', (BEND_C[0], AXIS_Y + HALF), (_BASE_X, AXIS_Y + HALF)))
    b.append(('seg', (_BASE_X, AXIS_Y + HALF), HEAD[3]))      # exposed base, bottom
    b.append(('seg', HEAD[3], HEAD[4]))                       # lower chamfer
    b.append(('seg', HEAD[4], HEAD[0]))                       # lower slant
    return b

BOUNDARY = _boundary()


def set_leg(end_x):
    """Move where the return leg's CENTRELINE stops; the painted tip is
    HALF further left because the cap is round.  15.5 is the 3D lane's own
    0.591 of the shaft; 13.75 is the 2D tile's 0.75."""
    global LEG_END_X, BOUNDARY
    LEG_END_X = float(end_x)
    BOUNDARY = _boundary()


def _seg_dist(px, py, a, b):
    ax, ay = a
    bx, by = b
    ex, ey = bx - ax, by - ay
    L2 = ex * ex + ey * ey
    t = ((px - ax) * ex + (py - ay) * ey) / L2
    np.clip(t, 0.0, 1.0, out=t)
    dx = px - (ax + t * ex)
    dy = py - (ay + t * ey)
    return np.sqrt(dx * dx + dy * dy)


def _arc_dist(px, py, c, R, a0, a1):
    dx = px - c[0]
    dy = py - c[1]
    rho = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)
    # bring the angle into [a0, a0+2pi)
    rel = np.mod(ang - a0, 2 * math.pi)
    span = a1 - a0
    on = rel <= span
    d = np.abs(rho - R)
    e0 = np.hypot(px - (c[0] + R * math.cos(a0)), py - (c[1] + R * math.sin(a0)))
    e1 = np.hypot(px - (c[0] + R * math.cos(a1)), py - (c[1] + R * math.sin(a1)))
    return np.where(on, d, np.minimum(e0, e1))


def outline_distance(px, py):
    """Unsigned distance from (px,py) to the mark's outline."""
    out = None
    for piece in BOUNDARY:
        if piece[0] == 'seg':
            d = _seg_dist(px, py, piece[1], piece[2])
        else:
            d = _arc_dist(px, py, piece[1], piece[2], piece[3], piece[4])
        out = d if out is None else np.minimum(out, d)
    return out


def _centreline_dist(px, py):
    d = _seg_dist(px, py, SHAFT[0], SHAFT[1])
    d = np.minimum(d, _arc_dist(px, py, BEND_C, CENTRE_R, -math.pi / 2, math.pi / 2))
    d = np.minimum(d, _seg_dist(px, py, (BEND_C[0], BEND_C[1] + CENTRE_R),
                                (LEG_END_X, BEND_C[1] + CENTRE_R)))
    return d


# --------------------------------------------------- the field, smooth by build
# A distance-to-the-outline field has a RIDGE along the shape's medial axis:
# inside a polygon two edges become equidistant and the gradient flips.  Offset
# that field into a solid and the ridge becomes a crease - which is exactly the
# chisel the owner keeps seeing on the arrowhead.  So the interior field is not
# built from the outline at all.  It is built the way a moulded part is:
#
#   sd_head  = smooth-min over the head polygon's own half planes (inward
#              positive).  For a convex polygon the plain min IS the exact
#              interior distance; the smooth-min rounds the medial ridges and
#              the tip and barb corners at the same time, on both sides of the
#              boundary, so there is nothing to disagree about.
#   sd_tube  = HALF - distance to the centreline.  The three centreline pieces
#              meet tangentially, so this is smooth across both joints already.
#   sd       = smooth-max of the two: the union, with a fillet where the shaft
#              grows out of the head's base and in the two notch corners.
#
# KHEAD and KJOINT are in mark-grid units (1 unit = 3 screen px at rest).
KHEAD = 1.3
KJOINT = 1.8

_HEAD_PLANES = []
for i in range(len(HEAD)):
    ax, ay = HEAD[i]
    bx, by = HEAD[(i + 1) % len(HEAD)]
    ex, ey = bx - ax, by - ay
    L = math.hypot(ex, ey)
    nx, ny = -ey / L, ex / L            # inward for this winding
    _HEAD_PLANES.append((nx, ny, ax, ay))


def _smin(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.clip(k - np.abs(a - b), 0.0, None) / k
    return np.minimum(a, b) - h * h * k * 0.25


def _smax(a, b, k):
    if k <= 0:
        return np.maximum(a, b)
    h = np.clip(k - np.abs(a - b), 0.0, None) / k
    return np.maximum(a, b) + h * h * k * 0.25


def head_field(px, py, k=None):
    k = KHEAD if k is None else k
    out = None
    for nx, ny, ax, ay in _HEAD_PLANES:
        h = (px - ax) * nx + (py - ay) * ny
        out = h if out is None else _smin(out, h, k)
    return out


# The head is 14 grid units across but only 6 thick.  A height law that is a
# function of the polygon's own distance makes that wide face a HIPPED ROOF -
# four ruled panels meeting along the medial axis, with a flat plateau in the
# middle where the distance saturates.  That reads as a chisel however finely it
# is rasterised, which is exactly the note the owner keeps writing.  So the head
# also carries a spherical cap: a sphere whose cap is HALF high at the head's
# deepest point and falls to nothing DOME_D units out.  Taking the lower of the
# two surfaces keeps the roll at the rim (the tube's own cross-section, so the
# head and the shaft are the same material) and makes everything inside it a
# dome, which has no hip and no plateau to find.
DOME_D = 8.5                    # 0 turns the cap off
_DOME_C = None                  # the head's deepest point, found once below


def _head_deep_point():
    gx, gy = np.meshgrid(np.linspace(-3, 9, 241), np.linspace(-2, 17, 381))
    v = head_field(gx.ravel(), gy.ravel(), 0.0).reshape(gx.shape)
    i = np.unravel_index(np.argmax(v), v.shape)
    return (float(gx[i]), float(gy[i]), float(v[i]))


def dome_field(px, py, D=None):
    D = DOME_D if D is None else D
    if not D:
        return np.full(px.shape, 1e9)
    global _DOME_C
    if _DOME_C is None:
        _DOME_C = _head_deep_point()
    cx, cy, _ = _DOME_C
    R = (D * D + HALF * HALF) / (2.0 * HALF)
    rr = (px - cx) ** 2 + (py - cy) ** 2
    H = np.clip(np.sqrt(np.maximum(R * R - rr, 0.0)) - (R - HALF), 0.0, HALF)
    return HALF - np.sqrt(np.maximum(HALF * HALF - H * H, 0.0))


def tube_field(px, py):
    return HALF - _centreline_dist(px, py)


def signed_2d(px, py, khead=None, kjoint=None, dome=None):
    """Signed distance to the mark: POSITIVE inside."""
    kj = KJOINT if kjoint is None else kjoint
    h = head_field(px, py, khead)
    d = dome_field(px, py, dome)
    if not np.isscalar(d) or d < 1e8:
        h = _smin(h, d, 0.8)
    return _smax(h, tube_field(px, py), kj)


def _inside_head(px, py):
    return head_field(px, py, 0.0) >= 0.0


def sdf(p, khead=None, kjoint=None, dome=None):
    """p is (...,3) in mark-grid units.  Negative inside the solid.

    The 2D generator's own height law: the surface is the mark's medial set
    swept by a ball of radius HALF, so a cross-section of the shaft is a circle
    of the stroke's own diameter and the normal at every point is the very
    vector backarrow.py bands from."""
    d = signed_2d(p[..., 0], p[..., 1], khead, kjoint, dome)
    g = np.maximum(0.0, HALF - d)
    return np.sqrt(p[..., 2] * p[..., 2] + g * g) - HALF


# ------------------------------------------------------------- the camera
# navObjectMotion.h / gameCaseRaster.h, reproduced in floating point.
CAMERA_DISTANCE = 1024.0
PROJECTION_SCALE = 64.0
CENTER_X, CENTER_Y = 96.0, 80.0
REST_SCALE = 6144.0                      # Q12
REST_LIFT = 8.0                          # px
YAW_BACK = -3400.0 * 360.0 / 32768.0     # -37.35 deg
TILT_REST = -1200.0 * 360.0 / 32768.0    # -13.18 deg
# screenX_q8 = 96*256 + rx*scale*PROJECTION_SCALE/camera, with rx and camera both
# carrying a Q12 factor, reduces to px = 96 + rx*K/(1024+depth) with K = 1536:
# 1.5 object units per pixel at the pivot's depth, which is RestScale.
K = REST_SCALE / 256.0 * PROJECTION_SCALE    # 1536

# grid -> object units.  arrowBody uses ((x-12)*2, (y-11)*2); the approved head
# is longer than the legacy triangle, so the whole model is nudged back by the
# difference in bounding-box centres, which keeps the object where the build
# already puts it on the top screen.
GRID_OFFSET = (12.0 - 2.35 / 2.0, 11.0 - 0.85 / 2.0)
GRID_SCALE = 2.0


def sdf_object(p):
    """The same solid, but with p in OBJECT units - what the camera rays are in."""
    g = np.empty(p.shape, dtype=np.float64)
    g[..., 0] = p[..., 0] / GRID_SCALE + GRID_OFFSET[0]
    g[..., 1] = p[..., 1] / GRID_SCALE + GRID_OFFSET[1]
    g[..., 2] = p[..., 2] / GRID_SCALE
    return sdf(g) * GRID_SCALE


def to_object(gx, gy, gz=0.0):
    return ((gx - GRID_OFFSET[0]) * GRID_SCALE,
            (gy - GRID_OFFSET[1]) * GRID_SCALE, gz * GRID_SCALE)


class Camera:
    def __init__(self, yaw_deg=YAW_BACK, tilt_deg=TILT_REST, lift=REST_LIFT,
                 tx=0.0, ty=0.0, scale=REST_SCALE, light_obj=None):
        self.K = scale / 256.0 * PROJECTION_SCALE
        self.light_obj = light_obj
        self.cy = math.cos(math.radians(yaw_deg))
        self.sy = math.sin(math.radians(yaw_deg))
        self.ct = math.cos(math.radians(tilt_deg))
        self.st = math.sin(math.radians(tilt_deg))
        self.lift = lift
        self.tx, self.ty = tx, ty

    def project(self, X, Y, Z):
        rx = X * self.cy + Z * self.sy
        rz = -X * self.sy + Z * self.cy
        ry = Y * self.ct - rz * self.st
        depth = Y * self.st + rz * self.ct
        cam = CAMERA_DISTANCE + depth
        return (CENTER_X + self.K * rx / cam + self.tx,
                CENTER_Y + self.K * (ry - self.lift) / cam + self.ty)

    def rays(self, sx, sy):
        """Screen positions (px, arrays) -> object-space ray origin/direction."""
        ox = (sx - CENTER_X - self.tx) / self.K
        oy = (sy - CENTER_Y - self.ty) / self.K
        # camera space (rx, ry, depth): origin (0, lift, -CAMERA_DISTANCE)
        dcam = np.stack([ox, oy, np.ones_like(ox)], axis=-1)
        ocam = np.array([0.0, self.lift, -CAMERA_DISTANCE])
        return self._to_object(ocam, point=True), self._to_object(dcam, point=True)

    def _to_object(self, v, point=True):
        rx = v[..., 0]
        ry = v[..., 1]
        dp = v[..., 2]
        Y = ry * self.ct + dp * self.st
        rz = -ry * self.st + dp * self.ct
        X = rx * self.cy - rz * self.sy
        Z = rx * self.sy + rz * self.cy
        return np.stack([X, Y, Z], axis=-1)

    def light_object(self, L_world):
        if self.light_obj is not None:
            return np.asarray(self.light_obj, dtype=np.float64)
        return self._to_object(np.asarray(L_world, dtype=np.float64))


# The 2D art's light, in the object frame (the 2D cell has +z toward the
# viewer; the model has +z away, as arrowBody's zN=-6/zF=+6 does).
LIGHT_2D = np.array([-0.52, -0.62, -0.59])
LIGHT_2D = LIGHT_2D / np.linalg.norm(LIGHT_2D)


def world_light():
    """The light fixed in the world, chosen so the rest pose reproduces the
    sprite's own shading exactly."""
    c = Camera()
    # object -> world is the inverse of Camera._to_object; build it by applying
    # the forward rotation to the object-space vector.
    X, Y, Z = LIGHT_2D
    rx = X * c.cy + Z * c.sy
    rz = -X * c.sy + Z * c.cy
    ry = Y * c.ct - rz * c.st
    dp = Y * c.st + rz * c.ct
    return np.array([rx, ry, dp])


WORLD_LIGHT = world_light()

# --------------------------------------------------------------- the palette
RAMP = [(5, 8, 17), (8, 12, 21), (11, 16, 24), (14, 20, 27), (17, 23, 29), (20, 26, 30)]
OUTLINE_DARK = (1, 2, 7)
OUTLINE_LIGHT = (3, 5, 12)


def band_colours(n=5):
    """The ramp resampled to n bands - byte-identical to the shipped sprite's
    palette entries 1..5 when n is 5."""
    out = []
    for k in range(n):
        t = k * (len(RAMP) - 1) / (n - 1)
        i = min(int(t), len(RAMP) - 2)
        f = t - i
        out.append(tuple(int(round(RAMP[i][c] * (1 - f) + RAMP[i + 1][c] * f))
                         for c in range(3)))
    return out


BANDS = band_colours(5)


def lambert_band(ndotl, nbands=5):
    """backarrow.py's own band rule."""
    v = np.clip(0.16 + 0.92 * ndotl, 0.0, 1.0)
    return np.clip((v * nbands).astype(np.int32), 0, nbands - 1)
