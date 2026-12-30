"""The FX vocabulary's sprites: authored grids -> DS 16-colour OBJ tiles.

One legend for every piece, the POWER reply's (tools/power-reply/build_art.py):

  .  transparent      o  ink (outline)      w  fill (white)      s  shade

Colour index = legend order, so ONE 16-colour OBJ palette per theme colours every
piece (palette() below). No frame is a scaled copy of another: every size is its
own drawing, and nothing is ever resampled, rotated or squashed on the console -
pieces only change frame and move by whole pixels.

Grids are drawn with the light from the upper left (StageLight): the shade sits on
the lower right of a filled shape. Pieces are small next to a 50x56 tile.
"""
import numpy as np

LEGEND = '.ows'
CLEAR, INK, FILL, SHADE = 0, 1, 2, 3


def grid(rows):
    w = max(len(r) for r in rows)
    for r in rows:
        if len(r) != w:
            raise SystemExit('ragged grid row: %r' % (r,))
        for ch in r:
            if ch not in LEGEND:
                raise SystemExit('unknown legend character %r in %r' % (ch, r))
    return np.array([[LEGEND.index(ch) for ch in r] for r in rows], np.uint8)


def mirror(rows):
    return [r[::-1] for r in rows]


def flip(rows):
    return list(rows[::-1])


# ============================================================================= shared marks
# Sized to the house scale (the approved "?" is 16x21) and drawn to read on a
# busy wallpaper at 1x: A and B are white shapes with an ink edge, never a lone
# 1-px line; C is ink lines with a white keyline.

# Shake arcs (refusals): white crescents with an ink edge, either side.
ARC_L = [
    '..oo',
    '.owo',
    'owo.',
    'owo.',
    'owo.',
    'owo.',
    'owo.',
    '.owo',
    '..oo',
]
ARC_R = mirror(ARC_L)
ARC2_L = [
    '...oo',
    '..owo',
    '.owo.',
    '.owo.',
    'owo..',
    'owo..',
    'owo..',
    '.owo.',
    '.owo.',
    '..owo',
    '...oo',
]
ARC2_R = mirror(ARC2_L)

# The glint (success): pure light, so no shade - a white four-point star with
# concave sides and thin ink rays. Each size is its own drawing.
GLINT_1 = [
    '.o.',
    'owo',
    '.o.',
]
GLINT_2 = [
    '..o..',
    '.owo.',
    'owwwo',
    '.owo.',
    '..o..',
]
GLINT_3 = [
    '....o....',
    '....o....',
    '...owo...',
    '..owwwo..',
    'oowwwwwoo',
    '..owwwo..',
    '...owo...',
    '....o....',
    '....o....',
]
GLINT_4 = [
    '......o......',
    '......o......',
    '.....owo.....',
    '.....owo.....',
    '....owwwo....',
    '..oowwwwwoo..',
    'oowwwwwwwwwoo',
    '..oowwwwwoo..',
    '....owwwo....',
    '.....owo.....',
    '.....owo.....',
    '......o......',
    '......o......',
]

# ============================================================================= A  Soft Dust
# Dust clouds: unions of pixel discs (tools: cloudgen), then checked on the real
# floor at 8x. The lit upper/left edge is the shade colour (soft, it dissolves
# into the air); the lower/right edge is ink; a shade crescent inside.
# DUST_XL is a spare: drawn and checked, not used by the carry (a bigger impact,
# e.g. a folder landing on the top screen).
DUST_XL = [
    '......sssso......',
    '.....swwwwwo.....',
    '...sswwwwwwwso...',
    '..swwwwwwwwwwwo..',
    '.swwwwwwwwwwwwwo.',
    '.swwwwwwwwwwwwwo.',
    '.swwwwwwwwwwwwso.',
    '.owwwwwwwwwwwsso.',
    '..ooooosssooooo..',
    '.......ooo.......',
]
DUST_L = [
    '....sssso....',
    '...swwwwwo...',
    '..swwwwwwwso.',
    '.swwwwwwwwwo.',
    '.swwwwwwwwwo.',
    '.owwwwwwwwso.',
    '..ooosssoooo.',
    '.....ooo.....',
]
DUST_M = [
    '....so....',
    '...swwo...',
    '.sswwwwso.',
    '.swwwwwwo.',
    '.swwwwwwso',
    '.ossoosso.',
    '..oo..oo..',
]
DUST_S = [
    '...so..',
    '.sswwo.',
    'swwwwso',
    'osssso.',
    '.oooo..',
]
DUST_XS = [
    '.so.',
    'swwo',
    '.oo.',
]
# The squeeze-out at a landing: flat, it runs along the floor (drawn going
# left; mirrored going right).
FLAT_L = [
    '.....sssssso....',
    '...sswwwwwwwso..',
    '..swwwwwwwwwwwo.',
    '.swwwwwwwwwwwwo.',
    '.swwwwwwwwwwwwso',
    '.owssowwsssssso.',
    '..ooo.oooooooo..',
]
FLAT_M = [
    '....sso....',
    '..sswwwso..',
    '.swwwwwwwo.',
    '.swwwwwwwso',
    '.swsssssso.',
    '.ooooooooo.',
]
FLAT_S = [
    '..sso..',
    '.swwwo.',
    'swwwwso',
    '.ooooo.',
]

# ============================================================================= B  Little Emotes
# Pop ticks (the POWER reply's three, drawn bold): left, centre, right, each an
# OBJ of its own, a small frame first.
POP_L = [
    'oo....',
    'owo...',
    '.owo..',
    '..owo.',
    '...owo',
    '....oo',
]
POP_C = [
    '.o.',
    'owo',
    'owo',
    'owo',
    'owo',
    'owo',
    '.o.',
]
POP_R = mirror(POP_L)
POP_LS = [
    'oo..',
    'owo.',
    '.owo',
    '..oo',
]
POP_CS = [
    '.o.',
    'owo',
    'owo',
    'owo',
    '.o.',
]
POP_RS = mirror(POP_LS)
# Motion swoosh: a white crescent trailing a tile that moves right.
SWOOSH_2 = [
    '...oo',
    '..owo',
    '.owo.',
    '.owo.',
    'owo..',
    'owo..',
    'owo..',
    'owo..',
    'owo..',
    '.owo.',
    '.owo.',
    '..owo',
    '...oo',
]
SWOOSH_1 = [
    '..oo',
    '.owo',
    'owo.',
    'owo.',
    'owo.',
    'owo.',
    'owo.',
    '.owo',
    '..oo',
]
# Sweat drop (ran into the end): pointed top, round bottom, shaded.
SWEAT_2 = [
    '...o...',
    '...o...',
    '..owo..',
    '..owo..',
    '.owwwo.',
    'owwwwwo',
    'owwwwso',
    'owwwsso',
    '.owsso.',
    '..ooo..',
]
SWEAT_1 = [
    '.o.',
    '.o.',
    'owo',
    'oso',
    '.o.',
]
# The "no" cross: two white strokes, ink edge, the shade on the lower-right arm.
CROSS_2 = [
    '.oo.....oo.',
    'owwo...owwo',
    'owwwo.owwwo',
    '.owwwowwwo.',
    '..owwwwwo..',
    '...owwwo...',
    '..owwwwso..',
    '.owwwowsso.',
    'owwwo.owsso',
    'owwo...osso',
    '.oo.....oo.',
]
CROSS_1 = [
    'oo...oo',
    'owo.owo',
    '.owowo.',
    '..owo..',
    '.owoso.',
    'owo.oso',
    'oo...oo',
]
# An eighth note (placed and saved): white head, ink stem and flag.
NOTE = [
    '.....ooo.',
    '.....owwo',
    '.....o.ow',
    '.....o..o',
    '.....o...',
    '.....o...',
    '.....o...',
    '..ooooo..',
    '.owwwwo..',
    'owwwwwo..',
    'owwwsso..',
    '.ooooo...',
]

# ============================================================================= C  Clean Ink
# Ink lines with a white keyline - the inverse of A and B, crisp and thin.
# Lift-off lines under a bottom corner (the left one; the right is its mirror).
LIFTC_3 = [
    '.w...w.',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    '.w...w.',
]
LIFTC_2 = [
    '.w...w.',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    'wow.wow',
    '.w...w.',
]
LIFTC_1 = [
    '.....w.',
    '....wow',
    '....wow',
    '.....w.',
]
# Step ticks: two keylined strokes trailing a tile that moves right.
TICKC_2 = [
    '.wwwwwwwwwwww.',
    'woooooooooooow',
    '.wwwwwwwwwwww.',
    '.....wwwwwww..',
    '....wooooooow.',
    '.....wwwwwww..',
]
TICKC_1 = [
    '...wwwwww.',
    '..woooooow',
    '...wwwwww.',
    '......www.',
    '.....wooow',
    '......www.',
]
# Bump rays (the end is on the right): a fan of three rays bursting away.
RAYSC_2 = [
    '.....ww',
    '....wow',
    '...wow.',
    '..wow..',
    '..ww...',
    '.......',
    'wwwwww.',
    'oooooow',
    'wwwwww.',
    '.......',
    '..ww...',
    '..wow..',
    '...wow.',
    '....wow',
    '.....ww',
]
RAYSC_1 = [
    '...ww',
    '..wow',
    '..ww.',
    '.....',
    'wwww.',
    'oooow',
    'wwww.',
    '.....',
    '..ww.',
    '..wow',
    '...ww',
]
# Impact rays at the left corner of a landing (the right is the mirror): a fan
# bursting out to the left.
IMPACTC_3 = [
    'ww......',
    'wow.....',
    '.wow....',
    '..wow...',
    '...ww...',
    '........',
    '.wwwww..',
    'wooooow.',
    '.wwwww..',
]
IMPACTC_2 = [
    'ww.....',
    'wow....',
    '.wow...',
    '..ww...',
    '.......',
    '.wwww..',
    'woooow.',
    '.wwww..',
]
IMPACTC_1 = [
    'ww...',
    'wow..',
    '.ww..',
    '.....',
    '.www.',
    'wooow',
    '.www.',
]
# Speed lines: three keylined strokes (trailing a tile moving right), right-
# aligned to the tile, each line an ink row with a white keyline all round.
def keylined(lengths, width):
    rows = []
    for n in lengths:
        pad = width - (n + 2)
        rows += ['.' * pad + '.' + 'w' * n + '.', '.' * pad + 'w' + 'o' * n + 'w', '.' * pad + '.' + 'w' * n + '.']
    return rows


SPEEDC_3 = keylined([18, 26, 14], 28)
SPEEDC_2 = keylined([12, 19, 9], 28)
SPEEDC_1 = keylined([5, 9, 3], 28)
# Brackets (refused): thin keylined arcs.
BRACKETC_L = [
    '.ww',
    'wow',
    'wo.',
    'wo.',
    'wo.',
    'wo.',
    'wo.',
    'wo.',
    'wo.',
    'wo.',
    'wo.',
    'wow',
    '.ww',
]
BRACKETC_R = mirror(BRACKETC_L)
# The thin cross.
XCROSSC_2 = [
    'ww.....ww',
    'wow...wow',
    '.wow.wow.',
    '..wowow..',
    '...wow...',
    '..wowow..',
    '.wow.wow.',
    'wow...wow',
    'ww.....ww',
]
XCROSSC_1 = [
    'ww...ww',
    'wow.wow',
    '.wowow.',
    '..wow..',
    '.wowow.',
    'wow.wow',
    'ww...ww',
]
# The line twinkle (success): a plus that opens, then its diagonals.
TWINKC_1 = [
    '..w..',
    '.wow.',
    'wo.ow',
    '.wow.',
    '..w..',
]
TWINKC_2 = [
    '....w....',
    '...wow...',
    '...wow...',
    '....w....',
    'ww.....ww',
    'oow...woo',
    'ww.....ww',
    '....w....',
    '...wow...',
    '...wow...',
    '....w....',
]
TWINKC_3 = [
    '......w......',
    '.....wow.....',
    '.....wow.....',
    '.....wow.....',
    '......w......',
    '.............',
    'www.......www',
    'ooow.....wooo',
    'www.......www',
    '.............',
    '......w......',
    '.....wow.....',
    '.....wow.....',
    '.....wow.....',
    '......w......',
]
TWINKC_X = [
    'ww.......ww',
    'wow.....wow',
    '.wow...wow.',
    '..ww...ww..',
    '...........',
    '...........',
    '...........',
    '..ww...ww..',
    '.wow...wow.',
    'wow.....wow',
    'ww.......ww',
]

# ============================================================================= the catalogue
PIECES = {
    # shared
    'arc_l': ARC_L, 'arc_r': ARC_R, 'arc2_l': ARC2_L, 'arc2_r': ARC2_R,
    'glint1': GLINT_1, 'glint2': GLINT_2, 'glint3': GLINT_3, 'glint4': GLINT_4,
    # A
    'dustXL': DUST_XL, 'dustL': DUST_L, 'dustM': DUST_M, 'dustS': DUST_S, 'dustXS': DUST_XS,
    'flatL': FLAT_L, 'flatM': FLAT_M, 'flatS': FLAT_S,
    # B
    'popL': POP_L, 'popC': POP_C, 'popR': POP_R, 'popLs': POP_LS, 'popCs': POP_CS, 'popRs': POP_RS,
    'swoosh2': SWOOSH_2, 'swoosh1': SWOOSH_1, 'sweat2': SWEAT_2, 'sweat1': SWEAT_1,
    'cross2': CROSS_2, 'cross1': CROSS_1, 'note': NOTE,
    # C
    'liftC3': LIFTC_3, 'liftC2': LIFTC_2, 'liftC1': LIFTC_1, 'tickC2': TICKC_2, 'tickC1': TICKC_1,
    'raysC2': RAYSC_2, 'raysC1': RAYSC_1, 'impactC3': IMPACTC_3, 'impactC2': IMPACTC_2, 'impactC1': IMPACTC_1,
    'speedC3': SPEEDC_3, 'speedC2': SPEEDC_2, 'speedC1': SPEEDC_1,
    'bracketC_l': BRACKETC_L, 'bracketC_r': BRACKETC_R, 'xcrossC2': XCROSSC_2, 'xcrossC1': XCROSSC_1,
    'twinkC1': TWINKC_1, 'twinkC2': TWINKC_2, 'twinkC3': TWINKC_3, 'twinkCX': TWINKC_X,
}

_cache = {}


def piece(name, mirrored=False):
    """Index array of a piece (0 = clear). Mirrored pieces are their own OBJ
    entries on the console (the OBJ H-flip bit), never a second drawing in VRAM."""
    key = (name, mirrored)
    if key not in _cache:
        g = grid(PIECES[name])
        _cache[key] = g[:, ::-1].copy() if mirrored else g
    return _cache[key]


# ============================================================================= palette
def rgb(r, g, b):
    return (max(0, min(31, r)), max(0, min(31, g)), max(0, min(31, b)))


def palette(tone16):
    """The FX palette for a theme, from the surface the FX sit on (bottom
    background mean over the carry band, 1/16 steps) - PowerReply::palette()'s
    rule with the bottom screen's surface in place of the top stage:
      ink   a quarter of the way from a deep blue-black (1,1,6) to the surface
      fill  white
      shade the surface's hue at full brightness, a little into shadow, cooler
    Returns index -> (r,g,b) 0..31 for indices 1..3 (0 is transparent)."""
    s = tone16
    hi = max(s)
    ink_base, depth = (1, 1, 6), (6, 6, 1)
    ink = [(3 * 16 * ink_base[i] + s[i] + 32) >> 6 for i in range(3)]
    hue = [s[i] * 31 * 16 // hi if hi else 31 * 16 for i in range(3)]
    shade = [(hue[i] - depth[i] * 16 + 8) >> 4 for i in range(3)]
    return {INK: rgb(*ink), FILL: rgb(31, 31, 31), SHADE: rgb(*shade)}


# ============================================================================= DS numbers
OBJ_SHAPES = [(8, 8), (16, 16), (32, 32), (64, 64), (16, 8), (32, 8), (32, 16), (64, 32),
              (8, 16), (8, 32), (16, 32), (32, 64)]


def obj_fit(h, w):
    """Smallest single OBJ shape that holds an h x w drawing (tiles = w*h/64)."""
    best = None
    for (ow, oh) in OBJ_SHAPES:
        if ow >= w and oh >= h:
            area = ow * oh
            if best is None or area < best[2]:
                best = (ow, oh, area)
    return best


def vram_bytes(names):
    """4bpp tile bytes for a set of pieces, each in its smallest OBJ, each block
    starting on a 128-byte unit (SpriteMapping_1D_128, as the reply does)."""
    total = 0
    for n in names:
        h, w = piece(n).shape
        ow, oh, _ = obj_fit(h, w)
        b = ow * oh // 2
        total += (b + 127) // 128 * 128
    return total
