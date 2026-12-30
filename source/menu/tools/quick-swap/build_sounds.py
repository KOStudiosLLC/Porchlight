#!/usr/bin/env python3
"""Quick swap's sound bank, romsel_dsimenutheme/nitrofiles/sound/swap.bin (quickSwapPile.cpp), from wav/ (made by lanes/OS/tools/swapfx.py; CardOut is the menu's own).
  0-4 a print lands on the pile, hop after hop  5 the push with nothing beside it  6 a print is lifted (5 dB softer; each quick hop half a tone higher)
The main menu's page has the same and the pull's two behind them, as tools/endings has them: 7 PullIn  8 Swallow (pageswap.bin). Both banks end with the held intake.
build_sounds.py writes both, --check fails if it is not what this makes. 16,000 Hz (the landings hold nothing above 5 kHz), 4 bits as things.bin has them."""
import struct, sys, wave
from pathlib import Path
import numpy as np
H = Path(__file__).resolve().parent; sys.path.insert(0, str(H.parent / 'menu-sounds')); import ima
BANK = H.parents[1] / 'romsel_dsimenutheme/nitrofiles/sound/swap.bin'; PAGE = BANK.with_name('pageswap.bin'); HZ = 16000
SOUNDS = [('LandsB-%d' % i, 0) for i in range(1, 6)] + [('Stop', 0), ('CardOut', -5)]
def sound(name, db):
    w = wave.open(str(H / 'wav' / (name + '.wav'))); assert w.getnchannels() == 1 and w.getsampwidth() == 2
    x = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(float); r = w.getframerate(); k = np.arange(-24, 25); f = .47 * HZ / r
    x = np.convolve(x, 2 * f * np.sinc(2 * f * k) * np.hamming(49), 'same')      # nothing above the new half rate
    return np.clip(np.round(np.interp(np.arange(int(len(x) * HZ / r)) * r / HZ, np.arange(len(x)), x) * 10 ** (db / 20)), -32767, 32767).astype('<i2')
def take(name):
    w = wave.open(str(H.parent / 'endings/takes' / (name + '.wav'))); return np.frombuffer(w.readframes(w.getnframes()), '<i2'), w.getframerate()
def pipe(x, hz, ratio=.67):
    # Sustain only the steady part of PullIn, played at one lower pitch.
    # Match each overlap to the sound already playing, including the wrap.
    size,hop=8192,1024
    length=hop*2
    y=np.zeros(size)
    idx=np.arange(length)
    pos=hz*ratio/HZ
    wave=np.interp(np.arange(0,len(x),pos),np.arange(len(x)),x)
    # Smooth the change in level across the original intake.
    power=np.convolve(wave**2,np.ones(536)/536,mode='same')
    wave=wave/np.sqrt(np.maximum(1,power))
    window=np.sin(np.pi*idx/length)
    for i,ms in enumerate((181,210,172,226,190,237,186,218)):
        j=round(ms*HZ/(1000*ratio))
        k=(idx+i*hop)%size
        test=wave[j-320:j+320+length]
        score=np.correlate(test,y[k]*window,'valid')
        start=j-320+np.argmax(score)
        y[k]+=wave[start:start+length]*window
    # Even out the level across joins, leaving short texture intact.
    wrap=np.pad(y*y, (192,191), mode="wrap")
    y/=np.sqrt(np.maximum(.08,np.convolve(wrap,np.ones(384)/384,"valid")))
    return np.clip(np.rint(y * (22/max(1,y.std()))),-127,127).astype('i1').tobytes()

def bank(takes=()):
    n = len(SOUNDS) + len(takes) + 1; at = 12 + 4 * n; table = body = b''
    for name, db in SOUNDS:
        raw = ima.encode(sound(name, db)); table += struct.pack('<I', at + len(body))
        body += struct.pack('<IBBBB', 16 + len(raw) + 4, 2, 0x18, 1, 0xBA) + struct.pack('<IIBBHI', 0, len(raw) // 4, 2, 2, HZ // 32, 0) + raw + bytes(4)
    for name in takes:
        x, rate = take(name); raw = ima.encode(x); raw += bytes(-len(raw) % 4); table += struct.pack('<I', at + len(body))
        body += struct.pack('<IBBBB', 16 + len(raw) + 4, 2, 0x18, 1, 0xBA) + struct.pack('<IIBBHI', 0, len(raw) // 4, 2, 2, rate // 32, 0) + raw + bytes(4)
    # PCM8 loops on the sound chip and in the Home mixer, with no ADPCM reset.
    raw = pipe(*take('PullIn'))
    table += struct.pack('<I', at + len(body))
    body += struct.pack('<IBBBB', 16 + len(raw) + 4, 2, 0x18, 1, 0xBA) + struct.pack('<IIBBHI', 0, len(raw) // 4, 0, 1, HZ // 32, 0) + raw + bytes(4)
    return struct.pack('<HH8s', n, 0, b'*maxmod*') + table + body
if __name__ == '__main__':
    b, p = bank(), bank(('PullIn', 'Swallow'))
    if '--check' in sys.argv: sys.exit(0 if BANK.read_bytes() == b and PAGE.read_bytes() == p else 'swap.bin or pageswap.bin is not what this makes')
    BANK.write_bytes(b); PAGE.write_bytes(p); print(BANK.name, len(b), 'bytes', PAGE.name, len(p))
    for n, d in SOUNDS:
        s = sound(n, d); q = ima.decode(ima.encode(s))[:len(s)].astype(float); print('%-9s %3d ms, error %5.1f dB below' % (n, len(s) * 1000 // HZ, 10 * np.log10((s.astype(float) ** 2).sum() / max(1, ((q - s) ** 2).sum()))))
