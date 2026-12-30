#!/usr/bin/env python3
"""Build the endings' sound bank: romsel_dsimenutheme/nitrofiles/sound/endings.bin (homeEnding.cpp, navEnding.h).

  build_sounds.py              write the bank
  build_sounds.py --check      fail if the bank is not what this makes
  build_sounds.py --wav DIR    also write each sound as a WAV to listen to

What a small plastic card and a game case sound like, made here (numpy only): short knocks of hard plastic (a few
damped tones that are not in tune with each other) and the rub of plastic on plastic (noise in a narrow band). No
notes: these are things, not music. One family: the same material, the same room, nothing under 180 Hz (the
console's speakers have none).

  0 Down     the card is pushed home before it lets go: one small dull tick
  1 Release  the latch lets go and the spring pushes the card out: a bright tick, a rub, a soft stop
  2 PullIn   the held picture is sucked into the slot, louder all the way, and the slot snaps shut on it
  3 Swallow  a gulp, then a shudder that rises until the cartridge is thrown out
  4 Spit     it shoots out: one round pop
  5 Pop      the held picture pops: a soft cork, the puff of its cloud, and its little tiles coming down

2 to 4 are one machine and are cut to the pictures of navEnding.h's Close (the owner's pace, 26 Dec 2026): takes/, made with ElevenLabs' sound
effects on the owner's account and brought into one tone and one room (lanes/F/feel/desk/foursound.py in the project). Not CC0: look at that
service's terms before anything here is made public. They are kept in the sound chip's 4-bit format.

Format: tools/power-reply/build_sounds.py (maxmod's own). Mono, 22,016 Hz, the others 16 bit.
"""
import pathlib, struct, sys, wave
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'menu-sounds')); import ima
ROOT = pathlib.Path(__file__).resolve().parents[2]
BANK = ROOT / 'romsel_dsimenutheme/nitrofiles/sound/endings.bin'
FIELD = 688; SR = FIELD * 32
rng = np.random.default_rng(20261222)

def n(ms): return int(SR * ms / 1000)
def knock(tones, ms, bite=0.35):
    """Hard plastic struck: (Hz, decay ms, level) each, and the first instant's grain."""
    t = np.arange(n(ms)) / SR; x = np.zeros(len(t))
    for f, d, a in tones: x += a * np.sin(2 * np.pi * f * t * (1 + 0.012 * np.exp(-t * 400)) + 0.6) * np.exp(-t * 1000 / d)
    g = rng.normal(size=len(t)) * np.exp(-t * 1000 / 1.6) * bite
    x += np.convolve(g, [0.25, 0.5, 0.25], 'same'); x[:n(0.4)] *= np.linspace(0, 1, n(0.4))
    return x
def rub(ms, lo, hi, shape):
    """Plastic along plastic: noise between lo and hi Hz, its loudness following `shape` (points 0..1)."""
    m = n(ms); X = np.fft.rfft(rng.normal(size=m)); f = np.fft.rfftfreq(m, 1 / SR)
    X *= 1 / np.sqrt(1 + (lo / np.maximum(f, 1)) ** 4) / np.sqrt(1 + (f / hi) ** 4)
    x = np.fft.irfft(X, m); x /= np.abs(x).max()
    return x * np.interp(np.linspace(0, 1, m), [p[0] for p in shape], [p[1] for p in shape])
def pop():
    """A soft cork: air let out of a small round space, up and gone in 40 ms."""
    t = np.arange(n(45)) / SR; f = 270 + 520 * np.minimum(1, t / .020) ** 1.5
    x = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 1000 / 11); x[:n(1.2)] *= np.linspace(0, 1, n(1.2)); return x
def tiles():
    """The tiles as they come down: a few small ticks, no two alike, fewer and fainter."""
    at = [96, 131, 150, 187, 214, 262, 317, 371]
    return [(a, .13 * (1 - i / 10), knock([(q * k, d, g) for q, d, g in SMALL], 30, .3)) for i, (a, k) in enumerate(zip(at, [1, 1.31, .84, 1.17, .93, 1.42, 1.08, .8]))]
def mix(ms, *parts):
    x = np.zeros(n(ms))
    for at, level, p in parts: a = n(at); b = min(len(x), a + len(p)); x[a:b] += level * p[:b - a]
    # the room: two short early answers, dull and low
    for d, g in ((7.3, 0.16), (12.9, 0.09)):
        k = n(d); y = np.convolve(x, np.ones(5) / 5, 'same'); x[k:] += g * y[:-k]
    e = n(6); x[-e:] *= np.linspace(1, 0, e); return x
SMALL = [(2350, 5.5, .9), (3710, 3.6, .55), (1240, 8, .5), (5230, 2.2, .3)]
FIRM = [(1480, 9, .9), (2290, 6.5, .6), (760, 15, .7), (3900, 3, .3)]
CASE = [(410, 26, .95), (690, 19, .75), (1130, 12, .55), (1920, 7, .35), (260, 30, .5)]
SOUNDS = {
    'Down': mix(60, (0, 1, knock([(1050, 7, .8), (1730, 5, .45), (620, 10, .5)], 40, .2))),
    'Release': mix(150, (0, 1, knock(SMALL, 45, .45)), (10, .20, rub(85, 1500, 5200, [(0, .3), (.25, 1), (1, 0)])), (92, .34, knock([(980, 10, .8), (1650, 6, .5)], 45, .1))),
    'Pop': mix(420, (0, 1, pop()), (4, .5, rub(210, 260, 1700, [(0, 0), (.06, 1), (.3, .5), (1, 0)])), *tiles()),
}
# Loudness: a knock's peak says little of how loud it is, so each is set by its loudest 20 ms.
WANT = {'Down': .10, 'Release': .16, 'Pop': .20}
TAKES = ('PullIn', 'Swallow', 'Spit')
ORDER = ('Down', 'Release', *TAKES, 'Pop')
def finished(name):
    if name in TAKES:
        with wave.open(str(pathlib.Path(__file__).parent / 'takes' / (name + '.wav'))) as w: assert w.getframerate() == SR; return np.frombuffer(w.readframes(w.getnframes()), '<i2')
    x = SOUNDS[name]; w = n(20)
    if WANT[name]:
        rms = np.sqrt(np.convolve(x * x, np.ones(w) / w, 'full').max()); x = x * WANT[name] / rms
    assert np.abs(x).max() < .98, (name, np.abs(x).max())
    s = np.round(x * 32767).astype('<i2'); return np.pad(s, (0, len(s) % 2))
def stored(name):
    if name in TAKES: raw = ima.encode(finished(name)); return raw + bytes(-len(raw) % 4), 2
    return finished(name).tobytes(), 1
def bank():
    head = struct.pack('<HH8s', len(ORDER), 0, b'*maxmod*'); at = 12 + 4 * len(ORDER); table, body = b'', b''
    for name in ORDER:
        raw, kind = stored(name); table += struct.pack('<I', at + len(body))
        body += struct.pack('<IBBBB', 16 + len(raw) + 4, 2, 0x18, 1, 0xBA) + struct.pack('<IIBBHI', 0, len(raw) // 4, kind, 2, FIELD, 0) + raw + bytes(4)
    return head + table + body
if __name__ == '__main__':
    b = bank()
    if '--check' in sys.argv: sys.exit(0 if BANK.read_bytes() == b else 'endings.bin is not what this makes')
    BANK.write_bytes(b); print(BANK.name, len(b), 'bytes', {k: round(len(finished(k)) / SR * 1000) for k in ORDER})
    if '--wav' in sys.argv:
        d = pathlib.Path(sys.argv[sys.argv.index('--wav') + 1]); d.mkdir(parents=True, exist_ok=True)
        for k in ORDER:
            with wave.open(str(d / (k + '.wav')), 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(finished(k).tobytes())
