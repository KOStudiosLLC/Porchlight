"""clip.py: write a preview clip and its sound in the menu's format.

write(root, name, pics, sounds, lens): pics = 200 pictures (n, 192, 256) of 15-bit colours, red in the low bits;
sounds = one float array per shot from cut(); lens = each shot's length in DS frames (60 a second), 600 in all.
Files: root/preview/<B>/<name>/clip.pv and root/gamesfx/<B>/<name>.wav, <B> = first letter or digit, else _.

clip.pv, little-endian: "TWPV", u8 version 1, u8 pictures a second, u16 pictures, u16 width, u16 height, u8 bits a pixel 8,
u8 flags 6, u16 0; 256 u16 colours (bit 15 set); one u32 file position a picture; each picture: u32 length, LZ4 block.
Sound: WAV, one channel, 16 bit, 16000 Hz, 160360 samples (the console's real rate makes that ten seconds)."""
import struct, wave
from pathlib import Path
import numpy as np, lz4.block
W, H, FPS, TOTAL = 256, 192, 20, 600
VB = 280095 / 1048            # sound samples per DS frame at the menu's "16000" rate (timer 1048 clocks)
def bucket(s): c = s[0].upper(); return c if c.isascii() and c.isalnum() else '_'
def near(K, P):                # nearest row of K for every row of P
    k2 = (K ** 2).sum(1); return np.concatenate([np.argmin(k2 - 2 * P[i:i + 4096] @ K.T, 1) for i in range(0, len(P), 4096)])
FIR = np.sinc(np.arange(-48, 49) / 3 * .94) * np.kaiser(97, 8); FIR /= FIR.sum()
def lab(c):                   # 5-bit colours -> Oklab
    c = (c / 31.0) ** 2.2; m = np.array([[.4122, .5363, .0515], [.2119, .6807, .1074], [.0883, .2817, .6300]])
    q = np.cbrt(c @ m.T); return q @ np.array([[.2105, 1.978, .0259], [.7936, -2.4286, .7828], [-.0041, .4506, -.8087]])
def palette(F):               # F: n,H,W 15-bit colour numbers -> 256 colours, index table
    hist = np.zeros(32768); 
    for f in F: hist += np.minimum(np.bincount(f.ravel(), minlength=32768), 3000) ** .75
    u = np.flatnonzero(hist); c = np.stack([u & 31, u >> 5 & 31, u >> 10 & 31], 1).astype(float); w = hist[u]; P = lab(c)
    if len(u) <= 256: C = c
    else:
        rng = np.random.default_rng(1); idx = [int(np.argmax(w))]; dist = ((P - P[idx[0]]) ** 2).sum(1)
        for _ in range(255): i = int(np.argmax(dist * w ** .5)); idx.append(i); dist = np.minimum(dist, ((P - P[i]) ** 2).sum(1))
        K = P[idx]
        for _ in range(25):
            a = near(K, P); s = np.bincount(a, w, 256); 
            for k in range(3): K[:, k] = np.where(s > 0, np.bincount(a, w * P[:, k], 256) / np.maximum(s, 1e-9), K[:, k])
        a = near(K, P); s = np.maximum(np.bincount(a, w, 256), 1e-9)
        C = np.stack([np.bincount(a, w * c[:, k], 256) / s for k in range(3)], 1)
    C = np.clip(np.rint(C), 0, 31).astype(int); m = near(lab(C.astype(float)), P)
    t = np.zeros(32768, np.uint8); t[u] = m; e = np.abs(C[m] - c).max(1)
    return np.pad(C, ((0, 256 - len(C)), (0, 0))), t
LIMIT, FIRST, MEAN = 32768, 24576, 26624      # card reads: bytes a picture may take (length word included), first ten, average
def pack1(f): c = lz4.block.compress(f.tobytes(), mode='high_compression', compression=12, store_size=False); return struct.pack('<I', len(c)) + c
def fit(f, D, limit):         # make a picture small enough: a pixel takes its left neighbour's colour when the two are nearly the same
    c = pack1(f); tol = 0
    while len(c) > limit:
        tol += .012; g = f.copy()
        if tol > .3: raise ValueError('a picture does not fit the size limit')
        for x in range(1, W): q = g[:, x - 1]; same = D[f[:, x], q] < tol; g[:, x] = np.where(same, q, f[:, x])
        c = pack1(g)
    return c, tol
def cut(x, a0, a1, n, pad=.12):       # x: mono floats at 48000 Hz; n DS frames from sample a0 to a1 -> the console's rate, with pad s before and after
    q = int(pad * 48000); s, e = max(0, a0 - q), min(len(x), a1 + q); y = np.pad(x[s:e], (s - a0 + q, a1 + q - e))
    N = round(n * VB) + round(2 * pad * 60 * VB / 60 * 59.8261); y = np.convolve(y, FIR, 'same')[::3]; y = np.interp(np.linspace(0, len(y) - 1, N), np.arange(len(y)), y); return y - y.mean()
def blank(p):                         # nothing bright on it, or one flat colour
    l = (p & 31) * .3 + (p >> 5 & 31) * .59 + (p >> 10 & 31) * .11; return (l > 5).mean() < .004 or l.std() < .6
def write(root, name, F, sounds, lens, level=-17):
    F = np.asarray(F); n = len(F)
    if sum(lens) != TOTAL or n != TOTAL * FPS // 60 or len(sounds) != len(lens): raise ValueError('a clip is %d frames and %d pictures' % (TOTAL, TOTAL * FPS // 60))
    if any(blank(p) for p in F): raise ValueError('black or blank picture in the clip')
    A = []
    for x in sounds: rms = 20 * np.log10(max(1e-6, np.sqrt((x ** 2).mean()))); A.append(x * 10 ** ((0 if rms < -55 else min(24, level - rms)) / 20))
    total = round(TOTAL * VB); pad = len(A[0]) - round(lens[0] * VB); p = pad // 2; y = np.zeros(total + pad); pos = acc = 0; ramp = np.sin(np.linspace(0, np.pi / 2, 2 * p))
    for l, x in zip(lens, A):         # equal-power crossfades centred on every cut
        x = x.copy(); x[:2 * p] *= ramp; x[-2 * p:] *= ramp[::-1]; e = min(len(y), acc + len(x)); y[acc:e] += x[:e - acc]; pos += l; acc = round(pos * VB)
    z = y[p:p + total].copy(); z[:p] += y[p + total:p + total + p]; z[-p:] += y[:p]                 # the loop's own cut
    th = .82; m = np.abs(z); z = np.where(m > th * .7, np.sign(z) * (th * .7 + th * .3 * np.tanh((m - th * .7) / (th * .3))), z)
    pal, t = palette(F); P = (pal[:, 0] | pal[:, 1] << 5 | pal[:, 2] << 10 | 0x8000).astype('<u2'); Q = lab(pal.astype(float)); D = np.sqrt(((Q[:, None] - Q[None]) ** 2).sum(2)); cap = LIMIT
    while True:
        C = [fit(t[f], D, min(cap, FIRST) if i < 10 else cap)[0] for i, f in enumerate(F)]
        if sum(map(len, C)) / n <= MEAN: break
        cap -= 1024
    off = 528 + 4 * n; T = []
    for c in C: T.append(off); off += len(c)
    a = Path(root) / 'preview' / bucket(name) / name; a.mkdir(parents=True, exist_ok=True); b = Path(root) / 'gamesfx' / bucket(name); b.mkdir(parents=True, exist_ok=True)
    (a / 'clip.pv').write_bytes(b'TWPV' + struct.pack('<BBHHHBBH', 1, FPS, n, W, H, 8, 6, 0) + P.tobytes() + struct.pack('<%dI' % n, *T) + b''.join(C))
    w = wave.open(str(b / (name + '.wav')), 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes((z * 32767).astype('<i2').tobytes()); w.close()
    return a / 'clip.pv', b / (name + '.wav')
