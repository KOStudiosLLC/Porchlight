"""The FX vocabulary's sounds: synthesised here (numpy only), in the menu's own
UI-sound format, and mixed into the clips.

Format - exactly the POWER reply's bank (tools/power-reply/build_sounds.py,
nitrofiles/sound/replyfx.bin): a maxmod MSL sample bank, 44096 Hz, 16-bit mono,
one-shot, played with mmEffectEx at rate 1024 (as recorded), volume 255, centre
pan, into SOUNDBANK after the theme's seven (and the reply's three).

  python3 sounds.py bank A|B|C OUT.bin      write one direction's bank
  python3 sounds.py wavs DIR                every sound as a 16-bit WAV
  python3 sounds.py levels                  peak/RMS table against the theme's

Level rule: an FX sound is a LAYER under the theme's own UI sounds (the theme's
sound is the word, the FX sound is the body). Each is normalised so its loudest
40 ms sits at or under the theme's own 'stop' (the landing's settle) - the FX
never shout over the menu.

The clip rule for timing (HUD spec 4.7, the reply's rule): no two FX sounds
closer than 8 frames; the later one is dropped. Theme sounds are not counted.
"""
import os
import struct
import sys
import wave

import numpy as np

SR = 44096
RATE_FIELD = SR * 1024 // 32768          # 1378, as replyfx.bin
GAP_FRAMES = 8


# ----------------------------------------------------------------------------- building blocks
def t_(dur):
    return np.arange(int(dur * SR)) / SR


def env_exp(n, tau):
    return np.exp(-np.arange(n) / (tau * SR))


def attack(n, a):
    k = int(a * SR)
    e = np.ones(n)
    if k > 0:
        e[:k] = np.linspace(0, 1, k, endpoint=False) ** 1.5
    return e


def mode(freq, tau, amp, dur, bend=0.0, bend_tau=0.004):
    """One damped resonance; `bend` starts it a little sharp (a struck body)."""
    t = t_(dur)
    f = freq * (1 + bend * np.exp(-t / bend_tau))
    return amp * np.sin(2 * np.pi * np.cumsum(f) / SR) * env_exp(len(t), tau)


def noise(dur, lo, hi, seed):
    n = int(dur * SR)
    x = np.random.default_rng(seed).standard_normal(n)
    X = np.fft.rfft(x)
    fr = np.fft.rfftfreq(n, 1 / SR)
    X[(fr < lo) | (fr > hi)] = 0
    y = np.fft.irfft(X, n)
    return y / (np.abs(y).max() + 1e-9)


def lowpass(x, fc):
    X = np.fft.rfft(x)
    fr = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 / np.sqrt(1 + (fr / fc) ** 4)
    return np.fft.irfft(X, len(x))


def highpass(x, fc):
    X = np.fft.rfft(x)
    fr = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 / np.sqrt(1 + (fc / np.maximum(fr, 1)) ** 4)
    return np.fft.irfft(X, len(x))


def sweep_noise(dur, f0, f1, width, seed, shape=None):
    """Noise through a band that moves from f0 to f1 (Hz) - air moving past."""
    n = int(dur * SR)
    x = np.random.default_rng(seed).standard_normal(n)
    out = np.zeros(n)
    hop = 256
    win = np.hanning(hop * 2)
    for i in range(0, n - hop * 2, hop):
        c = f0 + (f1 - f0) * (i / max(1, n - hop * 2))
        seg = x[i:i + hop * 2] * win
        X = np.fft.rfft(seg)
        fr = np.fft.rfftfreq(len(seg), 1 / SR)
        X *= np.exp(-0.5 * ((fr - c) / (width / 2)) ** 2)
        out[i:i + hop * 2] += np.fft.irfft(X, len(seg))
    if shape is not None:
        out *= shape(np.arange(n) / n)
    return out / (np.abs(out).max() + 1e-9)


def voice(f_curve, dur, bright=0.28, third=0.08, vib=0.0, lp=3000, a=0.010, tail=0.03):
    """The "hm?" voice (build_sounds.huh): a round tone with a little 2nd/3rd
    harmonic, low-passed; f_curve(t) gives the pitch in Hz."""
    t = t_(dur)
    f = f_curve(t) * (1 + vib * np.sin(2 * np.pi * 7 * t))
    ph = 2 * np.pi * np.cumsum(f) / SR
    x = np.sin(ph) + bright * np.sin(2 * ph) + third * np.sin(3 * ph)
    env = attack(len(t), a) * np.exp(-np.clip(t - (dur - tail - 0.02), 0, None) / tail)
    return lowpass(x * env, lp)


def smooth(p):
    p = np.clip(p, 0, 1)
    return p * p * (3 - 2 * p)


def fade_tail(x, ms=6):
    k = min(len(x), int(ms / 1000 * SR))
    x = x.copy()
    x[len(x) - k:] *= np.linspace(1, 0, k)
    return x


def rms40(x):
    k = int(0.04 * SR)
    if len(x) <= k:
        return float(np.sqrt((x ** 2).mean()))
    c = np.cumsum(np.concatenate([[0], x ** 2]))
    return float(np.sqrt(((c[k:] - c[:-k]) / k).max()))


def norm(x, target):
    """Scale so the loudest 40 ms has RMS `target` (native sample level), never
    past a 0.9 peak."""
    x = x * (target / (rms40(x) + 1e-12))
    p = np.abs(x).max()
    if p > 0.9:
        x = x * (0.9 / p)
    return fade_tail(x)


def cat(*parts):
    """Overlay parts given as (offset seconds, signal)."""
    n = max(int(o * SR) + len(s) for o, s in parts)
    out = np.zeros(n)
    for o, s in parts:
        k = int(o * SR)
        out[k:k + len(s)] += s
    return out


# ----------------------------------------------------------------------------- A  Soft Dust (foley)
def dust_lift():
    """"fup": a card springing off felt - a short breath of air and a soft low
    knock of the card leaving, with a faint upward pluck (the spring)."""
    air = noise(0.10, 350, 2600, 11) * env_exp(int(0.10 * SR), 0.022) * attack(int(0.10 * SR), 0.004)
    thump = mode(150, 0.020, 0.6, 0.10, bend=0.3) + mode(310, 0.012, 0.3, 0.10)
    pluck = mode(980, 0.018, 0.18, 0.10, bend=-0.20, bend_tau=0.02)
    return lowpass(air * 0.9 + thump + pluck, 3200)


def dust_air():
    """"whff": the lightest breath past a moving card."""
    n = int(0.07 * SR)
    x = sweep_noise(0.07, 900, 2200, 1400, 12, lambda p: np.sin(np.pi * np.clip(p, 0, 1)) ** 1.5)
    return lowpass(x, 3000) * env_exp(n, 0.05)


def dust_bump():
    """"thup": a card nudging a padded wall - a low, damped knock, no ring."""
    body = mode(175, 0.028, 1.0, 0.11, bend=0.18) + mode(340, 0.014, 0.45, 0.11) + mode(760, 0.006, 0.18, 0.11)
    click = noise(0.11, 400, 1800, 13) * env_exp(int(0.11 * SR), 0.004) * 0.35
    return lowpass((body + click) * attack(int(0.11 * SR), 0.0015), 1800)


def dust_whoosh():
    """Air swept past a card that travels far: a swell up and away."""
    x = sweep_noise(0.26, 500, 1700, 900, 14, lambda p: (np.sin(np.pi * np.clip(p / 0.45, 0, 1) / 2) ** 2) * np.exp(-np.clip(p - 0.45, 0, None) * 5))
    return lowpass(x, 2600)


def dust_land():
    """"tok": a card set down on felt - a soft wooden knock and the breath of
    air squeezed out from under it."""
    n = int(0.14 * SR)
    knock = (mode(250, 0.030, 1.0, 0.14, bend=0.10) + mode(640, 0.014, 0.45, 0.14) + mode(1450, 0.006, 0.18, 0.14))
    breath = noise(0.14, 600, 3200, 15) * env_exp(n, 0.030) * attack(n, 0.006) * 0.45
    return lowpass((knock + breath) * attack(n, 0.001), 2800)


def dust_glint():
    """"tink": light catching a corner - two high partials, soft."""
    x = mode(2794, 0.090, 0.8, 0.30) + mode(4186, 0.055, 0.40, 0.30) + mode(5588, 0.030, 0.15, 0.30)
    return x * attack(len(x), 0.004)


def dust_refuse():
    """"thup-thup": the same padded knock twice, the second a touch lower."""
    a = dust_bump()
    b = mode(160, 0.028, 1.0, 0.11, bend=0.18) + mode(310, 0.014, 0.45, 0.11)
    b = lowpass(b * attack(len(b), 0.0015), 1800)
    return cat((0, a), (0.085, b * 0.85))


# ----------------------------------------------------------------------------- B  Little Emotes (voice)
def emote_hup():
    """"hup!": a short spring up a fifth (the lift)."""
    d = 0.11
    return voice(lambda t: 440 * (1 + 0.5 * smooth(t / 0.05)), d, a=0.006, tail=0.025)


def emote_pip():
    """"pi": the smallest blip, one per step (rate walks a little)."""
    return voice(lambda t: 880 + 0 * t, 0.045, bright=0.15, third=0.0, a=0.003, tail=0.012)


def emote_nn():
    """"nn!": a short, low, closed-mouth hum, falling a step (the end)."""
    return voice(lambda t: 330 * (1 - 0.11 * smooth(t / 0.06)), 0.10, bright=0.45, third=0.15, lp=1800, a=0.006, tail=0.025)


def emote_whee():
    """A rising slide (a page away)."""
    return voice(lambda t: 420 * (1 + 0.9 * smooth(t / 0.16)), 0.20, bright=0.2, a=0.012, tail=0.04)


def emote_fwee():
    """A falling slide (sent home)."""
    return voice(lambda t: 700 * (1 - 0.48 * smooth(t / 0.17)), 0.21, bright=0.2, a=0.010, tail=0.045)


def emote_hm():
    """"hm!": content - two quick notes up a third (it landed)."""
    a = voice(lambda t: 523 + 0 * t, 0.07, a=0.006, tail=0.02)
    b = voice(lambda t: 659 + 0 * t, 0.09, a=0.006, tail=0.03)
    return cat((0, a), (0.055, b))


def emote_tada():
    """A tiny chime up a triad (saved)."""
    notes = [1047, 1319, 1568]
    parts = []
    for i, f in enumerate(notes):
        x = mode(f, 0.10, 1.0, 0.28) + mode(2 * f, 0.04, 0.25, 0.28)
        parts.append((i * 0.045, x * attack(len(x), 0.002) * (0.85 + 0.15 * i)))
    return cat(*parts)


def emote_nono():
    """"nn-nn": two short falling hums (no, no)."""
    a = voice(lambda t: 392 * (1 - 0.1 * smooth(t / 0.05)), 0.08, bright=0.45, third=0.15, lp=1800, a=0.005, tail=0.02)
    b = voice(lambda t: 349 * (1 - 0.12 * smooth(t / 0.05)), 0.09, bright=0.45, third=0.15, lp=1800, a=0.005, tail=0.025)
    return cat((0, a), (0.11, b))


# ----------------------------------------------------------------------------- C  Clean Ink (UI clicks)
def ink_tick():
    """A crisp high click."""
    x = mode(3600, 0.004, 1.0, 0.03) + mode(5200, 0.002, 0.4, 0.03)
    c = noise(0.03, 2500, 9000, 21) * env_exp(int(0.03 * SR), 0.0012) * 0.5
    return (x + c) * attack(int(0.03 * SR), 0.0003)


def ink_tsk():
    """"tsk": a dry, short, falling click (the end)."""
    x = sweep_noise(0.04, 4200, 2200, 1500, 22, lambda p: np.exp(-p * 6))
    return x * attack(len(x), 0.0005)


def ink_zip():
    """"zip": a quick sweep down (a far move)."""
    x = sweep_noise(0.10, 5000, 1600, 1400, 23, lambda p: np.sin(np.pi * np.clip(p / 0.3, 0, 1) / 2) * np.exp(-np.clip(p - 0.3, 0, None) * 4))
    return x


def ink_tock():
    """A small wood block."""
    x = mode(1150, 0.018, 1.0, 0.08, bend=0.05) + mode(2650, 0.007, 0.4, 0.08)
    c = noise(0.08, 1500, 6000, 24) * env_exp(int(0.08 * SR), 0.0015) * 0.3
    return (x + c) * attack(int(0.08 * SR), 0.0004)


def ink_ting():
    """A clear little bell."""
    x = mode(2093, 0.13, 1.0, 0.32) + mode(3136, 0.07, 0.35, 0.32) + mode(5274, 0.03, 0.12, 0.32)
    return x * attack(len(x), 0.001)


def ink_tsktsk():
    a = ink_tsk()
    return cat((0, a), (0.075, a * 0.8))


# ----------------------------------------------------------------------------- the banks
# name -> (synth, loudest-40-ms RMS at native level). Measured on Cinnamoroll
# (review/levels in the README): the theme's own sounds span 'select' 0.041 to
# 'back' 0.423 (native), the music sits near 'switch'. Main beats sit at the
# music's level - above 'stop' and 'wrong', well under 'back' - so they are
# heard without shouting; success and motion sounds sit lower, the step's air
# lowest. (The first cut at 0.110 measured 6-12 dB under the music in the clip:
# masked.)
MAIN, LIGHT, FAINT = 0.200, 0.120, 0.060
SOUNDS = {
    'A': {'dust_lift': (dust_lift, MAIN), 'dust_air': (dust_air, FAINT), 'dust_bump': (dust_bump, MAIN),
          'dust_whoosh': (dust_whoosh, LIGHT), 'dust_land': (dust_land, MAIN), 'dust_glint': (dust_glint, LIGHT),
          'dust_refuse': (dust_refuse, MAIN)},
    'B': {'emote_hup': (emote_hup, MAIN), 'emote_pip': (emote_pip, FAINT), 'emote_nn': (emote_nn, MAIN),
          'emote_whee': (emote_whee, LIGHT), 'emote_fwee': (emote_fwee, LIGHT), 'emote_hm': (emote_hm, MAIN),
          'emote_tada': (emote_tada, LIGHT), 'emote_nono': (emote_nono, MAIN)},
    'C': {'ink_tick': (ink_tick, LIGHT), 'ink_tsk': (ink_tsk, MAIN), 'ink_zip': (ink_zip, LIGHT),
          'ink_tock': (ink_tock, MAIN), 'ink_ting': (ink_ting, LIGHT), 'ink_tsktsk': (ink_tsktsk, MAIN)},
}
_cache = {}


def sound(name):
    if name not in _cache:
        for d in SOUNDS.values():
            if name in d:
                fn, peak = d[name]
                _cache[name] = norm(fn(), peak)
                break
        else:
            raise KeyError(name)
    return _cache[name]


def pcm16(x):
    return np.round(np.clip(x, -1, 1) * 32767).astype('<i2')


def record(pcm):
    data = pcm.tobytes()
    data += b'\0' * (-len(data) % 4)
    header = struct.pack('<IIBBHI', 0, len(data) // 4, 1, 2, RATE_FIELD, 0)
    body = header + data + b'\0' * 4
    return struct.pack('<I', len(body)) + bytes([0x02, 0x18, 0x01, 0xBA]) + body


def bank(pcms):
    recs = [record(p) for p in pcms]
    head = struct.pack('<HH', len(recs), 0) + b'*maxmod*'
    offs, at = [], len(head) + 4 * len(recs)
    for r in recs:
        offs.append(at)
        at += len(r)
    return head + struct.pack('<%dI' % len(offs), *offs) + b''.join(recs)


def write_wav(path, x, sr):
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm16(x).tobytes())


# ----------------------------------------------------------------------------- the clip mix
def resample(x, sr_in, sr_out, rate=1.0):
    """Linear resample; `rate` > 1 plays it faster/higher (mmEffectEx rate/1024)."""
    n = int(len(x) * sr_out / sr_in / rate)
    pos = np.arange(n) * (sr_in * rate / sr_out)
    i = np.clip(pos.astype(int), 0, len(x) - 1)
    j = np.clip(i + 1, 0, len(x) - 1)
    fr = pos - i
    return x[i] * (1 - fr) + x[j] * fr


# How loud the DS makes a 16-bit sample played at volume 255, relative to a
# full-scale capture sample: measured on the theme's own 'stop' and 'back'
# (sfx.bin sample vs the silent-music capture), see `levels`.
DS_GAIN = 0.48


def mix_fx(base, fx_sounds, direction, sr, fps, log=None):
    out = base.copy()
    last = -999
    for frame, s in sorted(fx_sounds, key=lambda p: p[0]):
        if frame - last < GAP_FRAMES:
            if log is not None:
                log.append(('dropped (8-frame rule)', frame, s.name))
            continue
        last = frame
        x = resample(sound(s.name), SR, sr, s.rate) * s.gain * DS_GAIN
        k = int(round(frame / fps * sr))
        if k >= len(out):
            continue
        e = min(len(out), k + len(x))
        out[k:e] += x[:e - k]
        if log is not None:
            log.append(('played', frame, s.name))
    peak = np.abs(out).max()
    if peak > 0.98:
        out *= 0.98 / peak
    return out


if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'bank':
        d = sys.argv[2]
        names = list(SOUNDS[d])
        data = bank([pcm16(sound(n)) for n in names])
        open(sys.argv[3], 'wb').write(data)
        print('wrote %s: %d bytes, %s' % (sys.argv[3], len(data), ', '.join('%s %d ms' % (n, len(sound(n)) * 1000 // SR) for n in names)))
    elif cmd == 'wavs':
        os.makedirs(sys.argv[2], exist_ok=True)
        for d, ss in SOUNDS.items():
            for n in ss:
                write_wav(os.path.join(sys.argv[2], '%s.wav' % n), sound(n), SR)
        print('wavs in', sys.argv[2])
