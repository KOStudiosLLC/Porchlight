#!/usr/bin/env python3
"""Build the menu's own sounds: romsel_dsimenutheme/nitrofiles/sound/defaultfx.bin (the seven every theme has) and
things.bin (what the objects on the screen do; navThings.h).

  build_sounds.py              write both banks
  build_sounds.py --check      fail if the banks are not what this makes
  build_sounds.py --wav DIR    also write each sound as a WAV to listen to

ONE FAMILY, two voices, one loudness.
 - The menu's WORDS (the seven, and the volume's note) are small wooden and metal instruments played once, softly:
   woodblock, marimba, vibraphone, thumb piano, shaker. Recorded notes, free for any use (CC0, the Versilian
   Community Sample Library; recordings/README.md), all from one five-note set: C D E G A.
 - THINGS are heard as what they are: a hard plastic case, a card, paper, cardboard. Recorded takes (recordings/takes,
   cut by cut_takes.py from the takes chosen by measuring), never a note, nothing made up in between.
 Each sound's parts sit on the frames of the motion it belongs to (F() below); the numbers are the motion's own.
Loudness: the loudest 20 ms of each, in one table (WANT). A step along the row is the quietest thing you do often;
a word is a little above it; nothing but the start of a game goes past .26. Nothing under 180 Hz: the console's
speakers have none.

Format: tools/power-reply/build_sounds.py (maxmod's own). Mono, 16,000 Hz. The words are 16-bit. The things are
kept in the sound chip's own 4 bits (ima.py), a quarter of the memory, and at the speed both players mix at (32,736 Hz):
neither smooths between samples, so a slower one would add a false edge above 8,000 Hz to every click. BITS has the exceptions,
each measured against the 16-bit sound. The Home inside a game mixes for itself and decodes them (navAdpcm.h).
"""
import pathlib, struct, sys, wave
import numpy as np
import ima
HERE = pathlib.Path(__file__).resolve().parent; ROOT = HERE.parents[1]
OUT = ROOT / 'romsel_dsimenutheme/nitrofiles/sound'
FIELD = 500; SR = FIELD * 32
FRAME = 1000 / 59.8261
def F(frames): return frames * FRAME          # display frames as ms
def n(ms): return int(SR * ms / 1000)
class Grain:                                   # every sound its own noise: changing one never changes another
    rng = None
def noise(m): return Grain.rng.normal(size=m)

def fade(x, a, e, sr):
    a, e = int(sr * a / 1000), int(sr * e / 1000); x = x.copy()
    if a: x[:a] *= np.linspace(0, 1, a)
    if e: x[-e:] *= np.linspace(1, 0, e) ** 1.5
    return x

def recording(name, ms=None, semis=0.0):
    w = wave.open(str(HERE / 'recordings' / (name + '.wav'))); x = np.frombuffer(w.readframes(w.getnframes()), '<i2') / 32768; sr = w.getframerate()
    step = 2 ** (semis / 12); m = int(len(x) * SR / sr / step)
    X = np.fft.rfft(x); X[np.fft.rfftfreq(len(x), 1 / sr) > SR / 2 / max(step, 1) * .94] = 0; x = np.fft.irfft(X, len(x))
    y = np.interp(np.arange(m) * sr * step / SR, np.arange(len(x)), x)
    if ms and n(ms) < m: y = y[:n(ms)]; e = n(ms * .4); y[-e:] *= np.linspace(1, 0, e) ** 1.5
    return y

TAKE = 32736                                   # Hz: the rate the console's mixer and Home's both run at
# piece: (take, from, struck at, to), in ms of the whole take. cut_takes.py cuts them.
PIECES = {
    'case-clip': ('CaseOpen3', 250, 259, 340),          # the clip lets go
    'lamp-click': ('LampClick1', 0, 4.9, 65),           # the porch's lamp, mixed from several takes: cut_takes.py leaves it alone
    'case-lies': ('CaseOpen3', 1194, 1208, 1290),       # the lid taps down
    'case-lifts': ('CaseClose2', 309, 315, 366),        # a finger under the lid
    'case-shuts': ('CaseClose1', 876, 896, 1052),       # both halves, and the clip 60 ms later
    'case-stands': ('CaseOpen2', 181, 190, 262),         # one light hollow knock (its own three takes are several knocks in a room)
    'card-springs': ('CardOut2', 146, 152, 240),         # pops, and flicks free
    'card-pressed': ('CardIn4', 618, 705, 765),          # slides, snaps in
    'paper-flicks': ('Page2', 645, 718, 800),           # the booklet drawn out (its own three takes are a second of rushing)
    'paper-slides': ('BookIn2', 1240, 1315, 1336),
    'paper-pat': ('BookIn2', 1476, 1499, 1580),
    'page-turns': ('Page3', 429, 596, 694),
    'board-lets-go': ('FolderOpen4', 425, 437, 562),
    'board-lies': ('FolderOpen4', 582, 595, 690),
    'board-shuts': ('FolderClose1', 1447, 1547, 1645),  # what is inside knocks, then the lid
    'sheet-comes': ('SheetIn2', 172, 230, 440),
    'sheet-rests': ('SheetIn2', 1240, 1250, 1345),
    'sheet-goes': ('SheetOut1', 318, 434, 520),
    'slot-guide': ('Slot4', 238, 505, 516),             # down the guide, up to where it strikes
    'slot-latch': ('Slot1', 1879, 1904, 1955),
}
def play(name, at, level=1, a=1, e=12, shape=None):
    """A piece with its struck moment at `at` ms; `level` of its loudest; faded in and out over a and e ms."""
    w = wave.open(str(HERE / 'recordings/takes' / (name + '.wav'))); assert w.getframerate() == TAKE
    x = fade(np.frombuffer(w.readframes(w.getnframes()), '<i2') / 30000 * level, a, e, TAKE)
    if shape: x *= np.interp(np.linspace(0, 1, len(x)), [q[0] for q in shape], [q[1] for q in shape])
    _, first, hit, _ = PIECES[name]; return at - (hit - first), x
CEILING = .72                                  # what music and a clip leave room for
def loud(x, hz): w = int(hz * .02); return np.sqrt(np.convolve(x * x, np.ones(w) / w, 'full').max())
def levelled(x, want):
    """As loud as `want` says (its loudest 20 ms). A real click is a spike: where one would pass CEILING the level gives way for
    that moment, a millisecond before it, and is back 4 ms after; never by more than half."""
    def held(g):
        over = np.maximum(np.abs(x) * g / CEILING, 1); k = TAKE // 1000
        need = np.array([over[max(0, i - 4):i + 5].max() for i in range(0, len(x), 4)]).repeat(4)[:len(x)]
        ahead = np.max([np.roll(np.pad(need, (0, k), constant_values=1), -s)[:len(x)] for s in range(0, k, 4)], axis=0); r = np.log(ahead)
        for i in range(1, len(r)): r[i] = max(r[i], r[i - 1] * (1 - 1 / (4 * k)))
        r = np.convolve(np.pad(r, (k // 2, k // 2), 'edge'), np.ones(k) / k, 'same')[k // 2:][:len(x)]
        return x * g * np.exp(-r), np.exp(r.max())
    lo, hi = 0, want / loud(x, TAKE) * 4
    for _ in range(18):
        g = (lo + hi) / 2; y, r = held(g)
        if loud(y, TAKE) > want or r > 2: hi = g
        else: lo = g
    return held(lo)[0]
class Take(np.ndarray): pass                   # a sound at TAKE Hz
def put(*parts):
    """Pieces on the motion's own time, one over the other; what would start before the motion is cut."""
    m = max(int(at * TAKE / 1000) + len(x) for at, x in parts); y = np.zeros(m)
    for at, x in parts:
        k = int(at * TAKE / 1000)
        if k < 0: x = fade(x[-k:], 1, 0, TAKE); k = 0
        y[k:k + len(x)] += x
    return y.view(Take)

# The case's lid and what is taken out of it move on one spring (gameCaseInterior.h): it is under way at once, passes
# the half after 3 frames and is as good as there after 8.
MID = 3
# ---------------------------------------------------------------------------- the things (navThings.h has the order)
def note(name, ms):
    def make(): x = np.zeros(n(ms)); y = recording(name, ms)[:len(x)]; x[:len(y)] = y; e = n(8); x[-e:] *= np.linspace(1, 0, e); return x
    return make
THINGS = {
    # The clip lets go and the hinge turns; the lid's end is CaseLies.
    'CaseOpen': lambda: put(play('case-clip', 9)),
    # A finger under the lid; its end is CaseShuts.
    'CaseClose': lambda: put(play('case-lifts', 4)),
    # A thumb on the card: it springs from its bed, and is free.
    'CardOut': lambda: put(play('card-springs', 6)),
    # Back over the bed, pressed in.
    'CardIn': lambda: put(play('card-pressed', F(MID + 2), a=6)),
    # The booklet flicks out from under its tabs.
    'BookOut': lambda: put(play('paper-flicks', F(MID + 1), a=4)),
    # It goes back under them and is patted flat.
    'BookIn': lambda: put(play('paper-slides', F(MID + 3) - 24, .22, a=6), play('paper-pat', F(MID + 3), a=3)),
    # One sheet: over, and down on the others. The leaf of manualLeaf.h takes 20 frames; held down, the next comes after 35.
    'Page': lambda: put(play('page-turns', F(10), a=8), play('paper-pat', F(19), .3)),      # the leaf is half way there, and lies
    # The closed case set down in front of you.
    'CaseStand': lambda: put(play('case-stands', 9)),
    # A cardboard folder: its front lets go, comes over (9 frames), and lies down on the shelf.
    'FolderOpen': lambda: put(play('board-lets-go', 10, .55, a=4), play('board-lies', F(9), a=4)),
    # The front swings up, the cards inside knock together, it is shut.
    'FolderClose': lambda: put(play('board-shuts', F(6), a=4)),
    # The sheet is let down in front of the menu (15 frames, slower and slower) and stops.
    'SheetIn': lambda: put(play('sheet-comes', 58, .6, a=2, e=60, shape=[(0, .8), (.2, 1), (1, .2)]), play('sheet-rests', F(15), .55, a=3)),
    # And up again, out of sight.
    'SheetOut': lambda: put(play('sheet-goes', 116, a=6, e=60)),
    # The volume's note, low and high; played faster or slower for the steps between.
    'NoteLow': note('thumb-piano-A4', 330),
    'NoteHigh': note('thumb-piano-E5', 300),
    # The delete bar's note, climbing in eight steps.
    'NoteHold': note('vibraphone-D5', 190),
    # The lid lies open; the lid meets the case, both halves, then the clip. Played when it is seen down (navThings.h, LidWatch).
    'CaseLies': lambda: put(play('case-lies', 14)),
    'CaseShuts': lambda: put(play('case-shuts', 20)),
    # A card into the console: down the guide for 17 frames (GameCartridgeLaunch: 14 to 31) ...
    'SlotIn': lambda: put(play('slot-guide', F(17) - 11, a=4, e=3)),
    # ... past the latch, and held.
    'SlotLatch': lambda: put(play('slot-latch', 24, a=2)),
    # The folder with its games standing in it (navFolderSounds.h plays each in the refresh its moment is seen). Its front
    # lets go, no more: it opens like a mouth and lies on nothing.
    'FolderMouth': lambda: put(play('board-lets-go', 6, a=2, e=40)),
    # It is thrown shut and knocks: the lid of 'FolderClose' without what comes before it.
    'FolderKnock': lambda: put(play('board-shuts', 5, a=2)),
    # Pushed against the row's end: cardboard is stopped, and what stands in it goes on for a moment.
    'FolderEnd': lambda: put(play('board-lies', 5, a=2), play('card-springs', F(3), .22, a=2, e=30)),
    # One game springs up; lands on its tile; drops back into the cardboard. Small: there are three in a sixth of a second.
    'GamePops': lambda: put(play('card-springs', 4, a=2, e=30)),
    'GameLands': lambda: put(play('case-lies', 4, a=2, e=40)),
    'GameDrops': lambda: put(play('board-lies', 4, .8, a=2, e=40), play('case-lies', 5, .45, a=2, e=40)),
    'FolderClick': lambda: put(play('lamp-click', 4.9, a=.2, e=2)),
}
# ---------------------------------------------------------------------------- the seven words, in every theme's order
WORDS = {
    'Startup': lambda: recording('marimba-C5-E5-G5'),
    'Wrong': lambda: recording('marimba-C5-sag'),
    'Launch': lambda: np.zeros(64),                         # not ours to give: the installer takes it from the person's official copy
    'Stop': lambda: np.zeros(64),                           # the row coming to rest says nothing: his word
    'Switch': lambda: recording('shaker-and-tap'),
    'Select': lambda: recording('woodblock-C6'),
    'Back': lambda: recording('vibraphone-G5-D5'),
}
WANT = dict(Startup=.26, Wrong=.24, Launch=0, Stop=0, Switch=.19, Select=.17, Back=.22,
            CaseOpen=.19, CaseLies=.077, CaseClose=.034, CaseShuts=.21, CardOut=.18, CardIn=.19, BookOut=.15, BookIn=.16, Page=.15, CaseStand=.14,
            FolderOpen=.19, FolderClose=.19, SheetIn=.09, SheetOut=.07, NoteLow=.20, NoteHigh=.20, NoteHold=.18, SlotIn=.08, SlotLatch=.22,
            FolderMouth=.10, FolderKnock=.13, FolderEnd=.13, GamePops=.055, GameLands=.065, GameDrops=.05, FolderClick=.25)
# One struck moment and nothing else: held under CEILING it would lose its edge, so it is only scaled. The menu and Home play these at half scale at most, beside music
# at half: there is room for it, and how loud it is heard goes with the theme (navStepLoud.h).
WHOLE = ('FolderClick',)

# In 4 bits every one stays within a decibel or so of its 16-bit self in each part of the scale; these two, all spike, are
# closer in 8 for 3.7 KB (the press-in's edge is 1.4 dB off in 4, the latch only 17 dB over its own noise).
BITS = dict(CardIn=8, SlotLatch=8)

def finished(name, make):
    Grain.rng = np.random.default_rng([20261222, *name.encode()])
    x = make()
    if isinstance(x, tuple): s, hz = x; return np.pad(s, (0, len(s) % 2)), hz
    hz = TAKE if isinstance(x, Take) else SR; x = np.asarray(x)
    if WANT[name] and hz == TAKE:
        x = x * (WANT[name] / loud(x, hz)) if name in WHOLE else levelled(x, WANT[name])
    elif WANT[name]:
        f = np.fft.rfftfreq(len(x), 1 / SR); x = np.fft.irfft(np.fft.rfft(x) / np.sqrt(1 + (150 / np.maximum(f, 1)) ** 6), len(x))
        w = n(20); x = x * WANT[name] / np.sqrt(np.convolve(x * x, np.ones(w) / w, 'full').max())
    assert np.abs(x).max() < .98, (name, np.abs(x).max())
    s = np.round(x * 32767).astype('<i2'); return np.pad(s, (0, len(s) % 2)), hz
def stored(name, s):
    """The bytes in the bank, their format there (0: 8 bits, 1: 16, 2: 4), and what is heard of them."""
    bits = BITS.get(name, 4) if name in THINGS else 16
    if bits == 4: raw = ima.encode(s); return raw, 2, ima.decode(raw)
    if bits == 16: return s.tobytes(), 1, s
    s = s.astype(float); e = np.round(s / 256 + Grain.rng.uniform(-.5, .5, len(s)) * (np.abs(s) > 65)).astype('i1'); e = np.pad(e, (0, -len(e) % 4))
    return e.tobytes(), 0, e.astype('<i2') * 256
def bank(sounds):
    data = []
    for k, f in sounds.items(): s, hz = finished(k, f); data.append((*stored(k, s)[:2], hz))
    head = struct.pack('<HH8s', len(data), 0, b'*maxmod*'); at = 12 + 4 * len(data); table, body = b'', b''
    for raw, fmt, hz in data:
        table += struct.pack('<I', at + len(body))
        body += struct.pack('<IBBBB', 16 + len(raw) + 4, 2, 0x18, 1, 0xBA) + struct.pack('<IIBBHI', 0, len(raw) // 4, fmt, 2, hz // 32, 0) + raw + bytes(4)
    return head + table + body
BANKS = {'defaultfx.bin': WORDS, **({'things.bin': THINGS} if all((HERE / 'recordings/takes' / (k + '.wav')).is_file() for k in PIECES) else {})}   # without the takes: the words only
if __name__ == '__main__':
    bad = []
    if 'things.bin' not in BANKS:
        # In source distributions only the three instrument samples are live.
        # Check those against their CC0 originals, and the rest for silence.
        data = (OUT / 'things.bin').read_bytes()
        assert struct.unpack_from('<HH8s', data) == (len(THINGS), 0, b'*maxmod*')
        offsets = (*struct.unpack_from(f'<{len(THINGS)}I',data,12),len(data))
        for k,(start,end) in zip(THINGS,zip(offsets,offsets[1:])):
            if k in ('NoteLow','NoteHigh','NoteHold'):
                if data[start:end] != bank({k:THINGS[k]})[16:]: bad.append(k)
            elif any(data[start+24:end]): bad.append(k)
    for file, sounds in BANKS.items():
        b = bank(sounds)
        if '--check' in sys.argv: bad += [file] * ((OUT / file).read_bytes() != b); continue
        (OUT / file).write_bytes(b); print(file, len(b), 'bytes', {k: round(len(finished(k, f)[0]) / finished(k, f)[1] * 1000) for k, f in sounds.items()})
        if '--wav' in sys.argv:
            d = pathlib.Path(sys.argv[sys.argv.index('--wav') + 1]); d.mkdir(parents=True, exist_ok=True)
            for k, f in sounds.items():
                s, hz = finished(k, f); s = stored(k, s)[2]
                with wave.open(str(d / (k + '.wav')), 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(hz); w.writeframes(s.tobytes())
    if bad: sys.exit('not what this makes: ' + ' '.join(bad))
