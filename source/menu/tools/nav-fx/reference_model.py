"""The FX vocabulary as the console would run it: events in, OAM out.

Each beat of the carry fires one EFFECT: a short, fixed script of sprites
(piece, whole-pixel position, flip, layer) per frame since it fired, and at most
one sound. Nothing is random and nothing is scaled; an effect is a pure function
of its age, like PowerReply::Reply::view(). The three directions are three
RECIPES: which effect each beat fires, where, and which sound.

Layers (the bottom screen's OBJ priority, graphics: BG2 text is 0, the 3D row is
1, the wallpaper BG3 is 3):
  FRONT  OBJ priority 1: in front of the row and the raised tile, behind the text
  FLOOR  OBJ priority 2: behind the row, in front of the wallpaper - shows only
         where no tile, arrow or text covers the wallpaper (dust on the floor)

Positions are the carry's own geometry (capture.py): the raised tile's
silhouette is x 103..152, its top edge at `top` (7 at rest); in the row its
feet are on the floor line y 148.
"""
from dataclasses import dataclass, field

FRONT, FLOOR = 1, 2
TILE_X0, TILE_X1 = 103, 152          # the tile's silhouette columns (box x 96, 64 wide, cols 7..56)
TILE_CX = 128
FLOOR_Y = 148                        # a row tile's bottom edge (box top 85 + 63)
REST_TOP = 7                         # the raised tile's top edge at rest (85 - 82 + 4)
SHAKE = (0, 3, 3, -3, -3, 3, 3, -2, -2, 1, 1, -1, 0, 0)   # NavFolderOrder::backShakeOffset: the one "no"


@dataclass
class Spr:
    name: str
    x: int
    y: int
    hflip: bool = False
    layer: int = FRONT


@dataclass
class Sound:
    name: str
    frame: int
    gain: float = 1.0
    rate: float = 1.0


@dataclass
class Effect:
    start: int
    fn: object                       # fn(t) -> list[Spr] or None when finished
    what: str = ''

    def at(self, frame):
        t = frame - self.start
        if t < 0:
            return []
        r = self.fn(t)
        return r or []


def seq(frames):
    """A list of (duration, value) -> value at age t (None past the end)."""
    def at(t):
        for d, v in frames:
            if t < d:
                return v
            t -= d
        return None
    return at


def size_of(name):
    import art
    return art.piece(name).shape      # (h, w)


def centred(name, cx, cy, hflip=False, layer=FRONT):
    h, w = size_of(name)
    return Spr(name, cx - w // 2, cy - h // 2, hflip, layer)


# ============================================================================= geometry
# The raised tile (at rest): silhouette x 103..152, top edge 7, mid-height 35.
# It sits at the very top of the screen: there is no room ABOVE it, so marks go
# beside it. A tile in the row after a landing: the START border x 96..159,
# y 81..160; the neighbours' boxes end 12 px away (gaps x 84..95 and 160..171);
# the title panel's bottom edge is at y 78; the floor band is y 149..171.
MID_Y = REST_TOP + 28
BORDER_X0, BORDER_X1, BORDER_Y0, BORDER_Y1 = 96, 159, 81, 160
GAP_L, GAP_R = 84, 160               # left edge of the left gap, left edge of the right gap (both 12 wide)
ROW_MID_Y = 118
# The landed tile's lit corner: the stage light is up and to the left (StageLight),
# so light catches the tile's frame at its upper-left corner.
LIT_X, LIT_Y = 106, 93


def trailing_x(d, w, gap=2):
    """x for a mark of width w on the trailing side of the raised tile moving d."""
    return TILE_X0 - w - gap if d > 0 else TILE_X1 + 1 + gap


def leading_x(d, w, gap=2):
    return TILE_X1 + 1 + gap if d > 0 else TILE_X0 - w - gap


# ============================================================================= shared scripts
def glint_at(cx, cy, layer=FRONT):
    """The glint: small, full, big (held), full, small, dot. 13 frames; its
    brightest frame is t = 6."""
    s = seq([(2, 'glint1'), (2, 'glint2'), (2, 'glint3'), (3, 'glint4'), (2, 'glint3'), (1, 'glint2'), (1, 'glint1')])

    def fn(t):
        n = s(t)
        return None if n is None else [centred(n, cx, cy, layer=layer)]
    return fn


def arcs_around(x0, x1, cy, strong=False, frames=13, gap=2):
    """Shake arcs either side of a shape, on two frames, off one."""
    def fn(t):
        if t >= frames:
            return None
        if t % 3 == 2:
            return []
        l, r = ('arc2_l', 'arc2_r') if strong else ('arc_l', 'arc_r')
        h, w = size_of(l)
        return [Spr(l, x0 - w - gap, cy - h // 2), Spr(r, x1 + 1 + gap, cy - h // 2)]
    return fn


# ============================================================================= recipes
# Each recipe maps a beat to (effects, sounds). `e` is the event dict:
#   kind  lift | step | bump | page | land | cancel | refuse | backrefuse | success
#   f     the frame it fires on: lift = the frame the tile is first drawn at
#         the row (it rises from f+1); step = the row's first moved frame;
#         bump = the first nudged frame; page = the switch sound; land = the
#         frame the tile reaches the row (the START border shows at f+1);
#         cancel = the first frame of the slide home; refuse = the frame the
#         "couldn't save" notice shows; backrefuse = the Back tile's first shake
#   dir   +1 the tile travels right (relative to the row), -1 left
#   top   for lift: the tile's top edge per frame since f


class Recipe:
    name = ''
    title = ''

    def fire(self, e):
        return getattr(self, e['kind'])(e)


class SoftDust(Recipe):
    """A. Weight. Every physical beat is a little dust cloud - left on the floor
    when it springs up, puffed behind it when it moves, squashed against an end,
    trailed when it travels far, squeezed out from under it when it lands.
    Success is one glint of light on its corner; a refusal is the shake arcs.
    Foley sounds."""
    name, title = 'A', 'Soft Dust'

    def lift(self, e):
        f = e['f'] + 1
        s = seq([(1, 'dustS'), (3, 'dustL'), (2, 'dustM'), (1, 'dustS'), (1, 'dustXS')])
        dx = [0, 1, 2, 3, 4, 5, 6, 7]
        dy = [0, 0, 1, 1, 1, 2, 2, 3]

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            y = 153 - h - dy[t]
            return [Spr(n, 121 - w // 2 - dx[t], y, False, FLOOR),
                    Spr(n, 135 - w // 2 + dx[t], y, True, FLOOR)]
        return [Effect(f, fn, 'dust left in the slot')], [Sound('dust_lift', f)]

    def step(self, e):
        f, d = e['f'], e['dir']
        s = seq([(3, None), (2, 'dustS'), (2, 'dustXS')])

        def fn(t):
            if t >= 7:
                return None
            n = s(t)
            if n is None:
                return []
            h, w = size_of(n)
            return [Spr(n, trailing_x(d, w, t - 2), MID_Y + 12 - h // 2, d < 0)]
        return [Effect(f, fn, 'air puff')], [Sound('dust_air', f + 3)]

    def bump(self, e):
        f, d = e['f'], e['dir']
        s = seq([(1, 'dustS'), (3, 'dustM'), (2, 'dustS'), (1, 'dustXS')])

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            return [Spr(n, leading_x(d, w, 1 + t // 2), MID_Y + 2 - h // 2 - t // 2, d > 0)]
        return [Effect(f, fn, 'squashed puff')], [Sound('dust_bump', f)]

    def _trail(self, f, d, frames, spawn=3, what='dust trail'):
        """A trail of small clouds: one spawns at the trailing side every `spawn`
        frames for `frames` frames; each drifts back and shrinks."""
        life = seq([(2, 'dustM'), (2, 'dustS'), (2, 'dustXS')])
        births = list(range(0, frames, spawn))
        rows = [0, 9, 4]

        def fn(t):
            if t >= frames + 6:
                return None
            out = []
            for i, b in enumerate(births):
                a = t - b
                n = life(a) if a >= 0 else None
                if n is None:
                    continue
                h, w = size_of(n)
                out.append(Spr(n, trailing_x(d, w, 1 + 2 * a), MID_Y - 6 + rows[i % 3] - h // 2, d < 0))
            return out
        return Effect(f, fn, what)

    def page(self, e):
        f, d = e['f'], e['dir']
        return [self._trail(f, d, 6, 2, 'dust trail')], [Sound('dust_whoosh', f)]

    def cancel(self, e):
        f, d, n = e['f'], e['dir'], e.get('frames', 11)
        return [self._trail(f, d, n, 3, 'dust trail home')], [Sound('dust_whoosh', f, 0.8)]

    def land(self, e, soft=False):
        f = e['f'] + 1
        s = seq([(3, 'flatM' if soft else 'flatL'), (2, 'flatM'), (2, 'flatS')])
        dx = [0, 3, 6, 8, 9, 10, 11]
        dy = [0, 0, 0, 1, 1, 2, 2]

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            y = 158 - h - dy[t]
            return [Spr(n, 101 - w - dx[t], y, False, FLOOR), Spr(n, 154 + dx[t], y, True, FLOOR)]
        return [Effect(f, fn, 'squeezed-out dust')], [Sound('dust_land', e['f'], 0.7 if soft else 1.0)]

    def success(self, e):
        f = e['f'] + 7
        return [Effect(f, glint_at(LIT_X, LIT_Y), 'glint on its lit corner')], [Sound('dust_glint', f + 6)]

    def refuse(self, e):
        f = e['f']
        return [Effect(f, arcs_around(BORDER_X0, BORDER_X1, ROW_MID_Y, strong=True, gap=2), 'no arcs')], \
               [Sound('dust_refuse', f)]

    def backrefuse(self, e):
        f = e['f']
        return [Effect(f, arcs_around(BORDER_X0, BORDER_X1, ROW_MID_Y, gap=2), 'no arcs')], [Sound('dust_refuse', f, 0.85)]


class LittleEmotes(Recipe):
    """B. Personality. The tile answers like the POWER reply's objects: pop
    ticks as it springs up, a swoosh as it moves, a sweat drop at an end, a
    cross when refused, a sigh when sent home, a glint and a note when placed
    and saved. Voice-like sounds from the "hm?" family."""
    name, title = 'B', 'Little Emotes'

    def lift(self, e):
        f, tops = e['f'], e['top']

        def fn(t):
            if t >= 6:
                return None
            if t == 0:
                return []
            top = tops[min(t, len(tops) - 1)]
            small = t in (1, 5)
            l, c, r = ('popLs', 'popCs', 'popRs') if small else ('popL', 'popC', 'popR')
            hl, wl = size_of(l)
            hc, wc = size_of(c)
            return [Spr(l, TILE_X0 - wl, top - hl + 1), Spr(c, TILE_CX - wc // 2, top - hc - 2),
                    Spr(r, TILE_X1 + 1, top - hl + 1)]
        return [Effect(f, fn, 'pop ticks')], [Sound('emote_hup', f + 1)]

    def step(self, e):
        f, d = e['f'], e['dir']
        s = seq([(2, None), (1, 'swoosh1'), (3, 'swoosh2'), (1, 'swoosh1')])

        def fn(t):
            if t >= 7:
                return None
            n = s(t)
            if n is None:
                return []
            h, w = size_of(n)
            return [Spr(n, trailing_x(d, w, 2), MID_Y - h // 2, d < 0)]
        return [Effect(f, fn, 'swoosh')], [Sound('emote_pip', f + 3, 0.8, 1.0 + 0.05 * (e.get('i', 0) % 4))]

    def bump(self, e):
        f, d = e['f'], e['dir']
        s = seq([(1, 'sweat1'), (13, 'sweat2'), (1, 'sweat1')])

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            x = TILE_X1 + 2 if d < 0 else TILE_X0 - w - 2
            return [Spr(n, x, REST_TOP + 2 + t // 3, d > 0)]
        return [Effect(f, fn, 'sweat drop')], [Sound('emote_nn', f)]

    def _swooshes(self, f, d, frames, what):
        def fn(t):
            if t >= frames:
                return None
            out = []
            n = 'swoosh2' if t < frames - 2 else 'swoosh1'
            h, w = size_of(n)
            for k in range(2 if t < frames - 3 else 1):
                out.append(Spr(n, trailing_x(d, w, 2 + 7 * k), MID_Y - h // 2, d < 0))
            return out
        return Effect(f, fn, what)

    def page(self, e):
        f, d = e['f'], e['dir']
        return [self._swooshes(f, d, 7, 'swooshes')], [Sound('emote_whee', f)]

    def cancel(self, e):
        f, d, n = e['f'], e['dir'], e.get('frames', 11)
        return [self._swooshes(f, d, n, 'swooshes home')], [Sound('emote_fwee', f)]

    def land(self, e, soft=False):
        f = e['f'] + 1

        def fn(t):
            if t >= 5:
                return None
            small = t in (0, 4)
            l, r = ('popRs', 'popLs') if small else ('popR', 'popL')
            h, w = size_of(l)
            o = min(t, 2)
            return [Spr(l, BORDER_X0 - w - o, BORDER_Y1 - h + 2 + o), Spr(r, BORDER_X1 + 1 + o, BORDER_Y1 - h + 2 + o)]
        eff = [Effect(f, fn, 'landing ticks')]
        snd = [Sound('emote_hm', e['f'], 0.8 if soft else 1.0)]
        if e.get('sigh'):
            s2 = seq([(1, 'dustS'), (10, 'dustM'), (1, 'dustS')])

            def fn2(t):
                n = s2(t)
                if n is None:
                    return None
                h, w = size_of(n)
                return [Spr(n, GAP_L + 1 - t // 4, BORDER_Y0 + 8 - h - t // 3)]
            eff.append(Effect(f + 4, fn2, 'sigh'))
        return eff, snd

    def success(self, e):
        f = e['f'] + 4
        eff = [Effect(f, glint_at(106, 93), 'glint')]

        def note(t):
            if t >= 26:
                return None
            if t in (0, 25):
                return [Spr('popCs', GAP_R + 5, BORDER_Y0 + 12)]
            return [Spr('note', GAP_R + 1, BORDER_Y0 + 8 - min(t, 9) // 3 - (1 if t in (1, 2) else 0))]
        eff.append(Effect(f + 5, note, 'note'))
        return eff, [Sound('emote_tada', f + 5)]

    def _cross(self, cx, cy):
        pop = [0, -2, -2, -1, -1]

        def fn(t):
            if t >= 18:
                return None
            n = 'cross1' if t in (0, 17) else 'cross2'
            h, w = size_of(n)
            return [Spr(n, cx - w // 2, cy - h // 2 + (pop[t] if t < 5 else 0))]
        return fn

    def refuse(self, e):
        f = e['f']
        return [Effect(f, self._cross(GAP_R + 6, BORDER_Y0 + 16), 'cross'),
                Effect(f + 1, arcs_around(BORDER_X0, BORDER_X1, ROW_MID_Y + 10), 'arcs')], [Sound('emote_nono', f)]

    def backrefuse(self, e):
        f = e['f']
        return [Effect(f, self._cross(GAP_R + 6, BORDER_Y0 + 16), 'cross'),
                Effect(f + 1, arcs_around(BORDER_X0, BORDER_X1, ROW_MID_Y + 10), 'arcs')], [Sound('emote_nono', f, 0.85)]


class CleanInk(Recipe):
    """C. Precision. No clouds, no symbols: ink strokes with a white keyline at
    the tile's edges - lift-off lines, trailing ticks, a fan of rays at an end,
    long speed lines, corner impact rays, a line twinkle, brackets and a thin
    cross. Crisp UI clicks."""
    name, title = 'C', 'Clean Ink'

    def lift(self, e):
        f, tops = e['f'], e['top']
        s = seq([(1, None), (2, 'liftC3'), (1, 'liftC2'), (1, 'liftC1')])

        def fn(t):
            if t >= 5:
                return None
            n = s(t)
            if n is None:
                return []
            top = tops[min(t, len(tops) - 1)]
            h, w = size_of(n)
            y = top + 57 + 2
            # under the tile but inside the slot it left (x 115..140), clear of the neighbours
            return [Spr(n, 116, y), Spr(n, 140 - w, y, True)]
        return [Effect(f, fn, 'lift-off lines')], [Sound('ink_tick', f + 1)]

    def step(self, e):
        f, d = e['f'], e['dir']
        s = seq([(3, None), (3, 'tickC2'), (2, 'tickC1')])

        def fn(t):
            if t >= 8:
                return None
            n = s(t)
            if n is None:
                return []
            h, w = size_of(n)
            return [Spr(n, trailing_x(d, w, 2), MID_Y - h // 2, d < 0)]
        return [Effect(f, fn, 'ticks')], []

    def bump(self, e):
        f, d = e['f'], e['dir']
        s = seq([(3, 'raysC2'), (2, 'raysC1')])

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            return [Spr(n, leading_x(d, w, 2 + t // 2), MID_Y - h // 2, d < 0)]
        return [Effect(f, fn, 'bump rays')], [Sound('ink_tsk', f)]

    def _speed(self, f, d, frames, what):
        third = max(1, frames // 3)
        s = seq([(third + 1, 'speedC3'), (third, 'speedC2'), (frames - 2 * third, 'speedC1')])

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            return [Spr(n, trailing_x(d, w, 2), MID_Y - h // 2, d < 0)]
        return Effect(f, fn, what)

    def page(self, e):
        return [self._speed(e['f'], e['dir'], 7, 'speed lines')], [Sound('ink_zip', e['f'])]

    def cancel(self, e):
        return [self._speed(e['f'], e['dir'], e.get('frames', 11), 'speed lines home')], [Sound('ink_zip', e['f'], 0.8)]

    def land(self, e, soft=False):
        f = e['f'] + 1
        s = seq([(2, 'impactC2' if soft else 'impactC3'), (2, 'impactC2'), (1, 'impactC1')])

        def fn(t):
            n = s(t)
            if n is None:
                return None
            h, w = size_of(n)
            y = 148 - h + 1
            return [Spr(n, BORDER_X0 - w - t, y), Spr(n, BORDER_X1 + 1 + t, y, True)]
        return [Effect(f, fn, 'impact rays')], [Sound('ink_tock', e['f'], 0.75 if soft else 1.0)]

    def success(self, e):
        f = e['f'] + 5
        s = seq([(1, 'twinkC1'), (2, 'twinkC2'), (3, 'twinkC3'), (2, 'twinkCX'), (1, 'twinkC1')])

        def fn(t):
            n = s(t)
            if n is None:
                return None
            return [centred(n, 150, 93)]
        return [Effect(f, fn, 'twinkle')], [Sound('ink_ting', f + 3)]

    def _brackets(self, x0, x1, cy, frames=13):
        def fn(t):
            if t >= frames:
                return None
            if t % 3 == 2:
                return []
            h, w = size_of('bracketC_l')
            return [Spr('bracketC_l', x0 - w - 2, cy - h // 2), Spr('bracketC_r', x1 + 3, cy - h // 2)]
        return fn

    def refuse(self, e):
        f = e['f']

        def cross(t):
            if t >= 16:
                return None
            n = 'xcrossC1' if t in (0, 15) else 'xcrossC2'
            return [centred(n, GAP_R + 6, BORDER_Y0 + 16)]
        return [Effect(f, self._brackets(BORDER_X0, BORDER_X1, ROW_MID_Y + 10), 'brackets'), Effect(f, cross, 'cross')], \
               [Sound('ink_tsktsk', f)]

    def backrefuse(self, e):
        f = e['f']
        return [Effect(f, self._brackets(BORDER_X0, BORDER_X1, ROW_MID_Y + 10), 'brackets')], [Sound('ink_tsk', f, 0.9)]


class Pick(Recipe):
    """P. The pick, after three critique rounds: ONE rule for which family a
    beat gets, taking the best mark per beat from A and B.
      contact (it leaves or meets the floor)  -> A's dust, foley sound
      motion (a step, a page, the way home)    -> B's swoosh, faint air
      outcome (the end, saved, sent home, no)  -> B's emotes; the voice only
                                                  when the menu answers
      success                                  -> the glint (and B's note)"""
    name, title = 'P', 'Pick: dust for contact, emotes for outcomes'

    def __init__(self):
        self.a, self.b = SoftDust(), LittleEmotes()

    def lift(self, e):
        return self.a.lift(e)

    def step(self, e):
        eff, _ = self.b.step(e)
        return eff, [Sound('dust_air', e['f'] + 3)]

    def bump(self, e):
        return self.b.bump(e)

    def page(self, e):
        eff, _ = self.b.page(e)
        return eff, [Sound('dust_whoosh', e['f'])]

    def cancel(self, e):
        eff, _ = self.b.cancel(e)
        return eff, [Sound('dust_whoosh', e['f'], 0.8)]

    def land(self, e, soft=False):
        eff, snd = self.a.land(e, soft)
        if e.get('sigh'):
            s2 = seq([(1, 'dustS'), (10, 'dustM'), (1, 'dustS')])

            def fn2(t):
                n = s2(t)
                if n is None:
                    return None
                h, w = size_of(n)
                return [Spr(n, GAP_L + 1 - t // 4, BORDER_Y0 + 8 - h - t // 3)]
            eff = eff + [Effect(e['f'] + 5, fn2, 'sigh')]
        return eff, snd

    def success(self, e):
        f = e['f'] + 7
        eff = [Effect(f, glint_at(LIT_X, LIT_Y), 'glint on its lit corner')]

        def note(t):
            if t >= 26:
                return None
            if t in (0, 25):
                return [Spr('popCs', GAP_R + 5, BORDER_Y0 + 12)]
            return [Spr('note', GAP_R + 1, BORDER_Y0 + 8 - min(t, 9) // 3 - (1 if t in (1, 2) else 0))]
        eff.append(Effect(f + 4, note, 'note'))
        return eff, [Sound('emote_tada', f + 6)]

    def refuse(self, e):
        return self.b.refuse(e)

    def backrefuse(self, e):
        return self.b.backrefuse(e)


RECIPES = {'A': SoftDust(), 'B': LittleEmotes(), 'C': CleanInk(), 'P': Pick()}


def run_events(recipe, events):
    """-> (effects, sounds) for a list of events."""
    effects, sounds = [], []
    for e in events:
        k = e['kind']
        if k == 'land':
            eff, snd = recipe.land(e, soft=e.get('soft', False))
            if e.get('silent'):
                snd = []
        else:
            eff, snd = recipe.fire(e)
        effects += eff
        sounds += snd
    return effects, sounds


def sprites_at(effects, frame):
    out = []
    for ef in effects:
        out += ef.at(frame)
    return out
