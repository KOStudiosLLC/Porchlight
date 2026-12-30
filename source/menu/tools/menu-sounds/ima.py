"""The DS sound chip's 4-bit format (IMA ADPCM): a 4-byte header (first value, first step), then two samples a byte, low
half first. decode() is the chip's own arithmetic; encode() looks 32 ways ahead for the least error (whole numbers only,
so every machine makes the same bytes) and picks the first step that fits, so a sound that starts loud starts right."""
import numpy as np
STEP = np.array([7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
                 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024,
                 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
                 29794, 32767], np.int64)
MOVE = np.array([-1, -1, -1, -1, 2, 4, 6, 8] * 2, np.int64)
_h = np.arange(16); _s = STEP[:, None]
DIFF = (_s >> 3) + (_s >> 2) * (_h & 1) + (_s >> 1) * (_h >> 1 & 1) + _s * (_h >> 2 & 1); DIFF = np.where(_h & 8, -DIFF, DIFF)
NEXT = np.clip(np.arange(89)[:, None] + MOVE, 0, 88)
def decode(raw):
    p = int(np.frombuffer(raw[:2], '<i2')[0]); i = raw[2] & 127; out = np.zeros((len(raw) - 4) * 2, '<i2')
    for k in range(len(out)):
        h = raw[4 + k // 2] >> 4 * (k & 1) & 15; p = max(-32767, min(32767, p + int(DIFF[i, h]))); i = int(NEXT[i, h]); out[k] = p
    return out
def encode(s, ways=32):
    s = np.pad(np.asarray(s, np.int64), (0, -len(s) % 8)); i = np.arange(89); p = np.zeros(89, np.int64); e = np.zeros(89, np.int64)
    first = i.copy(); back = []
    for v in s:
        q = np.clip(p[:, None] + DIFF[i], -32767, 32767); c = (e[:, None] + (q - v) ** 2).ravel()
        o = np.argsort(c, kind='stable')[:ways]; a = o >> 4; h = o & 15
        back.append((a, h)); p = q.ravel()[o]; i = NEXT[i[a], h]; e = c[o]
    k = 0; h = np.zeros(len(s), np.uint8)
    for t in range(len(s) - 1, -1, -1): a, b = back[t]; h[t] = b[k]; k = a[k]
    return bytes([0, 0, int(first[k]), 0]) + (h[0::2] | h[1::2] << 4).tobytes()
