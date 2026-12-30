#!/usr/bin/env python3
"""Build the POWER-tap reply's sound bank: romsel_dsimenutheme/nitrofiles/sound/replyfx.bin.

  build_sounds.py              write the bank
  build_sounds.py --check      fail if the bank is not what this makes (within 2 LSB)
  build_sounds.py --wav DIR    also write each sound as a 16-bit WAV to listen to

Three sounds, synthesised here (numpy only) exactly as the owner heard them in
the approved option clip (ds/agent-coordination-20260916/hud-system/
nothing-paused/src/sfx.py: huh, hm_short, pop, bubble_pop), rendered at the
menu's own effect rate and depth - 44096 Hz, 16-bit mono (defaultfx.bin's
select, back and launch) - into a maxmod soundbank the menu loads beside the
theme's:

  0  Question   "hm?"  - the round tone that lifts a fourth, with the "?"'s
                         tiny pop pluck on its first frame (the clip started
                         both on the same frame; one sample keeps the 8-frame
                         rule true of what is heard)
  1  Hm         "hm"   - a further tap: the same voice, shorter; the menu
                         plays it at the clip's pitch walk (PowerReply::HmRate)
  2  Plip              - the first-ever thought popping in

Level: the clip mixed these over the theme music at 0.42 of the music's own
level; the menu plays its music at full level, so all three are scaled by
1/0.42 - the balance against the music the owner heard, and the same balance
among the three (peaks: "hm?" 0.78, "hm" 0.52, plip 0.33).

Format (maxmod MSL, as mmutil writes it and sound.cpp's populateSfxBankTable
reads it): u16 sampleCount, u16 moduleCount, "*maxmod*", u32 offset[count];
per sample: u32 size, u8 type 2, u8 version 0x18, 0x01 0xBA (mmutil's bytes,
copied), then the sample header {u32 loop 0, u32 length in words, u8 format 1
(16-bit), u8 repeat 2 (one shot), u16 rate 1378 (44096 Hz * 1024 / 32768),
u32 point 0}, the data, and a 4-byte zero tail. size = 16 + data + 4.
"""
import pathlib
import struct
import sys
import wave

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
BANK = ROOT / "romsel_dsimenutheme" / "nitrofiles" / "sound" / "replyfx.bin"
SR = 44096
RATE_FIELD = SR * 1024 // 32768          # 1378
NAMES = ["Question", "Hm", "Plip"]


# ----------------------------------------------------------------------------- synthesis (sfx.py)
def env_exp(n, tau_s):
    return np.exp(-np.arange(n) / (tau_s * SR))


def attack(n, a_s):
    a = int(a_s * SR)
    e = np.ones(n)
    if a > 0:
        e[:a] = np.linspace(0, 1, a, endpoint=False) ** 1.5
    return e


def mode(freq, tau, amp, dur, bend=0.0, bend_tau=0.004):
    n = int(dur * SR)
    t = np.arange(n) / SR
    f = freq * (1 + bend * np.exp(-t / bend_tau))
    ph = 2 * np.pi * np.cumsum(f) / SR
    return amp * np.sin(ph) * env_exp(n, tau)


def lowpass(x, fc):
    X = np.fft.rfft(x)
    fr = np.fft.rfftfreq(len(x), 1 / SR)
    X *= 1 / np.sqrt(1 + (fr / fc) ** 4)
    return np.fft.irfft(X, len(x))


def tail_fade(x):
    """A 6 ms fade on the tail so no sound ends on a step (a click)."""
    n = len(x)
    k = min(n, int(0.006 * SR))
    x = x.copy()
    x[n - k:] *= np.linspace(1, 0, k)
    return x


def huh(pitch=1.0, gain=1.0):
    dur = 0.24
    n = int(dur * SR)
    t = np.arange(n) / SR
    f0 = 523.25 * pitch
    glide = np.clip((t - 0.07) / 0.09, 0, 1)
    glide = glide * glide * (3 - 2 * glide)
    f = f0 * (1 + (4 / 3 - 1) * glide)
    vib = 1 + 0.006 * np.sin(2 * np.pi * 7 * t) * np.clip((t - 0.1) / 0.05, 0, 1)
    ph = 2 * np.pi * np.cumsum(f * vib) / SR
    x = np.sin(ph) + 0.28 * np.sin(2 * ph) + 0.08 * np.sin(3 * ph)
    env = attack(n, 0.012) * np.exp(-np.clip(t - 0.16, 0, None) / 0.035)
    x = lowpass(x * env, 3000)
    x /= np.abs(x).max()
    return tail_fade(0.34 * gain * x)


def hm_short(pitch=1.0, gain=1.0):
    dur = 0.11
    n = int(dur * SR)
    t = np.arange(n) / SR
    f0 = 587.33 * pitch
    glide = np.clip((t - 0.02) / 0.05, 0, 1)
    glide = glide * glide * (3 - 2 * glide)
    f = f0 * (1 + 0.12 * glide)
    ph = 2 * np.pi * np.cumsum(f) / SR
    x = np.sin(ph) + 0.25 * np.sin(2 * ph)
    env = attack(n, 0.008) * np.exp(-np.clip(t - 0.05, 0, None) / 0.025)
    x = lowpass(x * env, 3000)
    x /= np.abs(x).max()
    return tail_fade(0.22 * gain * x)


def pop(gain=1.0):
    dur = 0.06
    x = mode(1320, 0.010, 1.0, dur, bend=0.25, bend_tau=0.006) + mode(2640, 0.005, 0.3, dur)
    x *= attack(len(x), 0.0008)
    x /= np.abs(x).max()
    return tail_fade(0.22 * gain * x)


def bubble_pop(gain=1.0):
    dur = 0.07
    x = mode(1760, 0.012, 1.0, dur, bend=-0.18, bend_tau=0.01)
    x *= attack(len(x), 0.001)
    x /= np.abs(x).max()
    return tail_fade(0.14 * gain * x)


def sounds():
    q = huh(1.0, 0.8)
    p = pop()
    q[:len(p)] += p                        # the clip: "hm?" and the pop on the same frame
    out = [q, hm_short(1.0, 1.0), bubble_pop(1.0)]
    scale = 1 / 0.42                       # the clip's music gain (sfx.py Mix bgm_gain)
    return [np.round(np.clip(x * scale, -1, 1) * 32767).astype("<i2") for x in out], scale


# ----------------------------------------------------------------------------- the bank
def record(pcm):
    data = pcm.tobytes()
    data += b"\0" * (-len(data) % 4)
    header = struct.pack("<IIBBHI", 0, len(data) // 4, 1, 2, RATE_FIELD, 0)
    body = header + data + b"\0" * 4
    return struct.pack("<I", len(body)) + bytes([0x02, 0x18, 0x01, 0xBA]) + body


def bank(pcms):
    recs = [record(p) for p in pcms]
    head = struct.pack("<HH", len(recs), 0) + b"*maxmod*"
    offs, at = [], len(head) + 4 * len(recs)
    for r in recs:
        offs.append(at)
        at += len(r)
    return head + struct.pack(f"<{len(offs)}I", *offs) + b"".join(recs)


def parse(data):
    """-> list of (format, rate field, int16 samples); raises on anything malformed."""
    ns, nm = struct.unpack("<HH", data[:4])
    if data[4:12] != b"*maxmod*" or nm != 0:
        raise ValueError("not a sample-only maxmod bank")
    offs = struct.unpack(f"<{ns}I", data[12:12 + 4 * ns])
    out = []
    for o in offs:
        if o % 4 or o < 12 + 4 * ns:
            raise ValueError(f"bad offset {o}")
        size, typ = struct.unpack("<IB", data[o:o + 5])
        if typ != 2 or size < 20 or o + 8 + size > len(data):
            raise ValueError(f"bad record at {o}")
        loop, length, fmt, rep, rate, point = struct.unpack("<IIBBHI", data[o + 8:o + 24])
        if size != 16 + length * 4 + 4:
            raise ValueError(f"record at {o}: size {size} != 16 + {length * 4} + 4")
        pcm = np.frombuffer(data[o + 24:o + 24 + length * 4], "<i2" if fmt == 1 else "i1")
        out.append((fmt, rate, rep, loop, pcm))
    return out


def main():
    pcms, scale = sounds()
    data = bank(pcms)
    if "--check" in sys.argv:
        have = parse(BANK.read_bytes()) if BANK.exists() else []
        want = parse(data)
        ok = len(have) == len(want) and all(
            h[:4] == w[:4] and len(h[4]) == len(w[4]) and np.abs(h[4].astype(int) - w[4].astype(int)).max() <= 2
            for h, w in zip(have, want))
        if not ok:
            sys.exit(f"FAIL: {BANK.name} is not what build_sounds.py makes - rebuild it")
        print(f"{BANK.name} matches ({len(data)} bytes: " + ", ".join(f"{n} {len(p) / SR * 1000:.0f} ms" for n, p in zip(NAMES, pcms)) + ")")
        return
    BANK.write_bytes(data)
    print(f"wrote {BANK} ({len(data)} bytes, level x{scale:.2f}): " + ", ".join(
        f"{n} {len(p) / SR * 1000:.0f} ms peak {np.abs(p).max() / 32767:.2f}" for n, p in zip(NAMES, pcms)))
    if "--wav" in sys.argv:
        out = pathlib.Path(sys.argv[sys.argv.index("--wav") + 1])
        out.mkdir(parents=True, exist_ok=True)
        for n, p in zip(NAMES, pcms):
            with wave.open(str(out / f"reply-{n.lower()}.wav"), "wb") as w:
                w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(p.tobytes())
        print(f"wav: {out}")


if __name__ == "__main__":
    main()
