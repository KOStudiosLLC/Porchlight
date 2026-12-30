#!/usr/bin/env python3
"""Round 4: every number the family-style arrow is made of, in one place.

The SOLID is round 3's, unchanged (imported from ../../src, never edited).
What changes in round 4 is how it is RENDERED and how it MOVES, and both now
follow rules measured off the product's own renderer (see STYLE-FAMILY.md).
"""
import math

# ---- the solid (round 3's values, unchanged)
LEG_END_X = 13.75
KHEAD = 1.3
KJOINT = 1.8
DOME_D = 9.5
HEAD_SCALE = 1.0          # 1.0 = the approved tile's own head; see MEASURES.md "head size"

# ---- the family's camera (navObjectMotion.h, units of 32768 per turn)
UNIT = 360.0 / 32768.0
YAW_FOLDER = -2800 * UNIT          # -30.76
YAW_BACK_SHIPPED = -3400 * UNIT    # -37.35  (the arrow in the build)
YAW_APP = -1800 * UNIT             # -19.78
YAW_CASE = -2000 * UNIT            # -21.97  (gameCase.cpp)
TILT_OBJECTS = -1200 * UNIT        # -13.18
TILT_CASE = -420 * UNIT            # -4.61
REST_SCALE = 6144.0                # Q12: the objects read at 1.5x
REST_LIFT = 8.0                    # px before scale

# ---- the rest pose chosen in round 4 (filled in by posesweep.py's measurement)
YAW_REST = -2400 * UNIT            # -26.37: see MEASURES.md "rest pose"
TILT_REST = TILT_OBJECTS

# ---- the family's idle (navObjectMotion.h: IdleTurn 170, IdleBob 96, IdlePeriod 300)
IDLE_TURN_UNITS = 170              # 1.87 deg
IDLE_BOB_Q8 = 96                   # 0.375 px before the 1.5x scale
IDLE_LIFE_STEP = 32768 // 300 * 2  # 218, every second tick

# ---- the family's light
# Where it comes from: the UPPER RIGHT and in FRONT OF THE VIEWER.  The family's
# objects show you a bright face with thin dark edges on the left and the bottom
# (folder, plaque, case - STYLE-FAMILY.md section 3); the approved 2D tile is lit
# from the upper LEFT.  So this is the tile's own light vector with x mirrored,
# expressed in the VIEWER's frame at the rest pose (x right, y down, z away) -
# which also gives the visible surface the tile's own share of light and dark
# (72% of the fill in the two lightest tones), instead of a half-dark object.
# How it behaves: it is FIXED TO THE OBJECT.  The family pre-lights its faces -
# a face keeps its tone as the object turns - so the bands are part of the body
# and never crawl across it while it sways.
LIGHT_VIEW = (0.52, -0.62, -0.59)
LIGHT_MODE = 'view-at-rest, fixed to the object'

# ---- pixels
SS = 8                             # 64 samples a pixel, resolved to HARD pixels
NBANDS = 5
LIT_CUT = 0.45                     # the tile's own rule for the two navy line tones

# palette indices of a frame
IDX_CLEAR = 0
IDX_BAND0 = 1                      # ..5
IDX_LINE_DARK = 6
IDX_LINE_LIGHT = 7
# RGB555, the approved tile's own entries (navBackArrowArt.h palette 1..7)
PALETTE = [(0, 0, 0), (5, 8, 17), (9, 13, 22), (12, 18, 26), (16, 22, 28), (20, 26, 30), (1, 2, 7), (3, 5, 12)]


def norm(v):
    n = math.sqrt(sum(c * c for c in v))
    return tuple(c / n for c in v)
