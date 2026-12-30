"""beads.py  -> beads.bin, the light map of the box's back, from the measuring pictures in bake3/ (the front needs none: front_model.py)

draw() is the back's model for the console: whole numbers only, one row at a time, nothing kept but that row.
The file: 16-byte head, 32 x u16 light of a 5-bit colour, 1024 x u8 back again, then the rows of the picture.
A row is 128 cells of 12 bytes:
  u16 bead[3]   bits 0-10 which bead (0-1023 = icon pixel y*32+x; 2047 = none), bits 11-15 its light, 0-31
  u8  part[3]   how much of the pixel that bead covers, 0-255
  u8  shine     light that lies on the beads whatever their colour, 0-255
  u8  paper     light on the bare paper, 0-255
  u8  spot      0
After the picture: 128 x 115 x (u8 x, u8 y), the paper under the pixel in quarters of a bead, from the icon's upper
left corner, plus 64. The back is a close-up: window() says how far the icon is moved under the camera, by whole beads."""
import sys, json, struct
from pathlib import Path
import numpy as np
from PIL import Image

W, H, NONE = 128, 115, 2047
lin = lambda v: np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)
srgb = lambda v: np.where(v <= .0031308, v * 12.92, 1.055 * np.clip(v, 0, None) ** (1 / 2.4) - .055)


def view(v, nx, ny, z, sx=.5, sy=.5):
    J = json.load(open(f'bake3/{v}-empty.png.json')); eye = np.array(J['eye']); c0, c1, c2, c3 = [np.array(v) for v in J['corners']]
    U = ((np.arange(nx) + sx) / nx)[None, :, None]; V = ((np.arange(ny) + sy) / ny)[:, None, None]
    d = (c3 * (1 - U) + c0 * U) * (1 - V) + (c2 * (1 - U) + c1 * U) * V - eye
    return (eye + d * ((z - eye[2]) / d[..., 2:]))[..., :2]


def side(v, bits, empty):
    I = lambda n: np.asarray(Image.open(f'bake3/{v}-{n}.png').convert('RGB'), float) / 255
    w, b = I('white'), I('black'); g = np.clip(w - b, 0, 1).mean(-1); hh, ww = g.shape; num = np.zeros(g.shape, int); ok = g > .035
    for k in bits: num |= ((I(k) - b).mean(-1) > g * .5).astype(int) << int(k)
    if 1:                                            # a bead can only be seen near its own place; a loose one never on the board
        at = view(v, ww, hh, .6); near = (np.abs(at[..., 0] + 15.5 - num % 32) < 1) & (np.abs(15.5 - at[..., 1] - num // 32) < 1); off = np.abs(at).max(-1) > 16.2
        ok &= np.where(num < 1024, near, off & (num < 1032))
    lit = g > .035
    for _ in range(10):
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            o2, n2 = np.roll(ok, (dy, dx), (0, 1)), np.roll(num, (dy, dx), (0, 1)); take = lit & ~ok & o2; num[take] = n2[take]; ok |= take
    pix = ((np.arange(hh) * H // hh)[:, None] * W + (np.arange(ww) * W // ww)[None]).ravel(); cnt = np.bincount(pix, minlength=H * W).astype(float); s = ok.ravel(); n = num.ravel()
    u, inv = np.unique(pix[s] * 2048 + n[s], return_inverse=True); T = np.bincount(inv, g.ravel()[s]); C = np.bincount(inv); P = u // 2048; o = np.lexsort((-T, P)); P, u, T, C = P[o], u[o], T[o], C[o]
    first = np.r_[True, P[1:] != P[:-1]]; rank = np.arange(len(P)) - np.maximum.accumulate(np.where(first, np.arange(len(P)), 0)); keep = rank < 3
    bead = np.full((H * W, 3), NONE); light = np.zeros((H * W, 3)); part = np.zeros((H * W, 3)); bead[P[keep], rank[keep]] = u[keep] % 2048; light[P[keep], rank[keep]] = T[keep]; part[P[keep], rank[keep]] = C[keep]
    full, area = np.bincount(P, T, H * W), np.bincount(P, C, H * W)
    light *= (full / np.maximum(light.sum(1), 1e-9))[:, None] / cnt[:, None]; part *= (area / np.maximum(part.sum(1), 1e-9))[:, None] / cnt[:, None]
    light = np.round(light * 31).clip(0, 31).astype(int); bead[light == 0] = NONE; part[light == 0] = 0
    shine = np.bincount(pix[s], b.mean(-1).ravel()[s], H * W) / np.maximum(np.bincount(pix[s], minlength=H * W), 1) * (light.sum(1) > 0)
    e = I(empty).mean(-1).ravel(); q = np.ones(hh * ww, bool)       # the paper's light, only from places where paper is seen
    lb = np.clip(I('white') - I('black'), 0, 1).mean(-1).ravel() > .035
    q = ~(lb & (np.abs(view(v, ww, hh, 0)).max(-1).ravel() > 16.2))
    n1 = np.bincount(pix[q], minlength=H * W); paper = np.bincount(pix[q], e[q], H * W) / np.maximum(n1, 1) / lin(128 / 255); paper = paper.reshape(H, W); gap = (n1 == 0).reshape(H, W)
    while gap.any():                                                # no paper seen there in the measuring pictures: carry on from the places around it
        s_, k_ = np.zeros((H, W)), np.zeros((H, W)); P_, O_ = np.pad(paper * ~gap, 1), np.pad(~gap, 1).astype(float)
        for dy, dx in ((0, 1), (2, 1), (1, 0), (1, 2)): s_ += P_[dy:dy + H, dx:dx + W]; k_ += O_[dy:dy + H, dx:dx + W]
        now = gap & (k_ > 0); paper[now] = s_[now] / k_[now]; gap &= ~now
    paper = paper.ravel()
    return bead, light, np.round(part * 255).clip(0, 255).astype(int), np.round(shine * 255).clip(0, 255).astype(int), np.round(paper * 160).clip(0, 255).astype(int)      # 160 = plain daylight


def build():
    bead, light, part, shine, paper = side('back', [str(k) for k in range(10)], 'empty')
    up = np.round(lin(np.arange(32) / 31) * 1023).astype('<u2'); down = np.round(srgb(np.arange(1024) / 1023) * 255).clip(0, 255).astype('u1')
    out = struct.pack('<4sHBBBB6x', b'BEAD', 2, W, H, 32, 8) + up.tobytes() + down.tobytes(); cell = np.dtype([('b', '<u2', 3), ('p', 'u1', 3), ('s', 'u1'), ('l', 'u1'), ('z', 'u1')])
    a = np.zeros(H * W, cell); a['b'] = bead | light << 11; a['p'] = part; a['s'] = shine; a['l'] = paper; out += a.tobytes()
    at = view('back', W, H, 0).reshape(-1, 2); out += np.stack([np.floor((at[:, 0] + 16) * 4) + 64, np.floor((16 - at[:, 1]) * 4) + 64], -1).clip(0, 255).astype('u1').tobytes()
    Path('beads.bin').write_bytes(out); print('beads.bin', len(out), 'bytes')


PAPER = [(240, 104, 88), (84, 196, 168), (248, 186, 66), (86, 160, 232), (158, 130, 224), (244, 136, 170), (28, 142, 156), (240, 226, 198), (52, 66, 124)]


def crc(text):
    import zlib; return zlib.crc32(text.encode())


def paper(icon, name):
    rim = [c[:3] for i, c in enumerate(icon) if c[3] and (i % 32 in (0, 31) or i // 32 in (0, 31) or not all(icon[j][3] for j in (i - 1, i + 1, i - 32, i + 32)))]; every = [c[:3] for c in icon if c[3]]
    far = lambda p, c: min(90000, 2 * (p[0] - c[0] * 8) ** 2 + 4 * (p[1] - c[1] * 8) ** 2 + 3 * (p[2] - c[2] * 8) ** 2) // 64
    off = [2 * sum(far(p, c) for c in rim) // max(1, len(rim)) + sum(far(p, c) for c in every) // max(1, len(every)) for p in PAPER]
    return PAPER[sorted(range(9), key=lambda k: (-off[k], k))[crc(name) % 4]]


def window(icon):
    """the liveliest 12 x 10 beads of the picture, for the close-up on the back -> how far to move the icon"""
    at = lambda x, y: icon[y * 32 + x] if 0 <= x < 32 and 0 <= y < 32 and icon[y * 32 + x][3] else None; best = None
    for wy in range(23):
        for wx in range(21):
            n = e = 0; seen = set()
            for y in range(wy, wy + 10):
                for x in range(wx, wx + 12):
                    p = at(x, y)
                    if p is None: continue
                    n += 1; seen.add((p[0] // 3, p[1] // 3, p[2] // 3))
                    for q in (at(x + 1, y), at(x, y + 1)):
                        if q is not None: e += min(20, max(abs(p[k] - q[k]) for k in range(3)))
            s = e * 4 + 240 * min(8, len(seen)) - (120 - n) * 44 - 20 * (abs(wx - 10) + abs(wy - 8))
            if best is None or s > best[0]: best = (s, wx - 10, wy - 11)
    return best[1], best[2]


def one_colour(icon, p):
    """the back: the same picture with every bead in the box's own colour, only lighter and darker"""
    grey = [c[0] * 77 + c[1] * 151 + c[2] * 28 for c in icon]; there = [v for v, c in zip(grey, icon) if c[3]] or [0]; lo, wide = min(there), max(1, max(there) - min(there)); out = []
    for v, c in zip(grey, icon):
        if not c[3]: out.append(c); continue
        v = (v - lo) * 255 // wide; k = 150 + min(v, 158) * 106 // 158; w = max(0, v - 158)      # 150/256 of the colour at the darkest, the colour itself at 158, then towards white
        out.append(tuple(min(255, (q * k >> 8) + (255 - q) * w // 170) >> 3 for q in p) + (1,))
    return out


def draw(icon, name):
    """the back -> 128 x 115 pixels, 15-bit"""
    d = Path('beads.bin').read_bytes(); up = struct.unpack_from('<32H', d, 16); down = d[80:1104]; base = 1104; place = 1104 + W * H * 12; mx, my = window(icon)
    own = paper(icon, name); pc = [up[v >> 3] for v in own]; icon = one_colour(icon, own); lit = [tuple(up[v] for v in c[:3]) if c[3] else None for c in icon]
    spread = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5); out = []
    def cell(x, y): x += mx; y += my; return lit[y * 32 + x] if 0 <= x < 32 and 0 <= y < 32 else None
    here = lambda x, y: cell(x >> 2, y >> 2) is not None
    for y in range(H):
        for x in range(W):
            i = y * W + x; b0, b1, b2, p0, p1, p2, shine, light, _ = struct.unpack_from('<3H6B', d, base + i * 12); r = g = b = 0; bare = 255; lies = 0
            for w, p in ((b0, p0), (b1, p1), (b2, p2)):
                k = w & 2047; c = None if k == NONE else cell(k & 31, k >> 5)
                if c is None: continue
                q = w >> 11; r += c[0] * q; g += c[1] * q; b += c[2] * q; bare -= p; lies += p
            if bare < 0: bare = 0
            px, py = d[place + i * 2] - 64, d[place + i * 2 + 1] - 64     # the holes of the beads are dark, and the beads throw a shadow to the lower right
            if here(px, py): light = light >> 3
            elif here(px - 1, py - 1) or here(px - 3, py - 3): light = light * 17 >> 5
            elif here(px - 4, py - 4): light = light * 24 >> 5
            f = shine * lies >> 8; v = light * bare
            px = [min(1023, (s >> 5) + (f << 2) + (v * t // 40800)) for s, t in zip((r * 33 >> 5, g * 33 >> 5, b * 33 >> 5), pc)]
            n = spread[(y & 3) * 4 + (x & 3)]; c5 = [min(31, (down[t] * 31 * 16 // 255 + n) >> 4) for t in px]; out.append(0x8000 | c5[0] | c5[1] << 5 | c5[2] << 10)
    return out


def tables():
    """the light of a 5-bit colour, and back again: the front uses them too"""
    d = Path('beads.bin').read_bytes(); return struct.unpack_from('<32H', d, 16), d[80:1104]


if __name__ == '__main__': build()
