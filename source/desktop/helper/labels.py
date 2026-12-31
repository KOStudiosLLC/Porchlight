"""The label on a game's cartridge, made from a picture the person has. Nothing is fetched and nothing leaves this computer.

    label(picture) -> (label, was it cut out?)   the paper label alone, out of a picture of it or of the whole cartridge
    dots(label) -> bytes                         the cartridge as the menu shows it: 128 x 128, the label on a shell that is drawn here
    update(...)                                  every game with "<its name>.label.png" (or .jpg) beside it; asks before it writes

The menu reads it from caseinside/<key>.bin (gameCase.cpp, contentsStep()). Needs Pillow and numpy."""
import json, struct, zlib
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
import card as disk, manuals
from card import Fail
ENDINGS = ('.label.png', '.label.jpg', '.label.jpeg')
NOTE = 'helper/labels.json'
X0, Y0, X1, Y1 = 12, 7, 116, 112            # where the paper lies on the 128 x 128 dots: as in resources/plain-card-label/build.py of the menu
SHAPE = 425 / 470                           # a real label, width by height
S = 8                                       # drawn eight times as large
HEAD, COVERS = 32, 65536; WHOLE = HEAD + COVERS + 32768

# ---- the picture

def lines(a, lo, hi):
    """How strongly a straight line runs along each column, and how uneven the column is. Paper against plastic is the same all the way along."""
    n = len(a); part = a[int(n * .18):int(n * .80)]; d = part[:, 3:] - part[:, :-3]; e = np.sqrt((d.mean(0) ** 2).sum(-1)) / (12 + .6 * d.std(0).mean(-1))
    r = np.zeros(a.shape[1]); r[2:2 + len(e)] = e; r[:lo] = 0; r[hi:] = 0; return r, part.std(0).mean(-1)

def find(im):
    """(how sure, the turn in degrees, (left, top, right, bottom)) of the paper on a picture of a whole cartridge that stands about straight."""
    w = 360; k = w / im.width; h = round(im.height * k); small = im.resize((w, h), Image.LANCZOS); found = (-1e9, 0, None)
    def best(e, f, a, b, side): return sorted(((e[i] / (1 + f[max(min(i + side * 4, len(f) - 1), 0)] / 22), i) for i in range(int(a), int(b))), reverse=True)[:9]
    for turn in (0, -1, 1, -2, 2, -3, 3):
        g = np.asarray(small.rotate(turn, Image.BICUBIC, fillcolor=(60, 60, 60))).astype(float); (ex, fx), (ey, fy) = lines(g, 4, w - 4), lines(g.transpose(1, 0, 2), 4, h - 4)
        left, right, top, foot = best(ex, fx, w * .02, w * .2, -1), best(ex, fx, w * .8, w * .985, 1), best(ey, fy, h * .015, h * .17, -1), best(ey, fy, h * .78, h * .965, 1)
        for sl, l in left:
            for sr, r in right:
                for st, t in top:
                    for sb, b in foot:
                        off = abs((r - l) / (b - t) / SHAPE - 1); s = sl + sr + st + sb - off * 28 - 260 * max(off - .045, 0) - abs(turn)
                        if s > found[0]: found = s, turn, tuple(round(v / k) for v in (l, t, r, b))
    return found

def rim(im, box):
    """Is there one plain plastic round the box? That tells a cartridge from a label with a frame printed on it."""
    a = np.asarray(im).astype(float); l, t, r, b = box; w, h = r - l, b - t; m = max(2, round(w * .012)); d = max(2, round(w * .02))
    sides = [a[t + h // 5:b - h // 5, max(0, l - m - d):l - m], a[t + h // 5:b - h // 5, r + m:r + m + d], a[max(0, t - m - d):t - m, l + w // 5:r - w // 5]]
    if any(s.size < 12 for s in sides): return False
    mean = [s.reshape(-1, 3).mean(0) for s in sides]
    return all(s.reshape(-1, 3).std(0).mean() < 22 for s in sides) and max(np.abs(x - y).max() for x in mean for y in mean) < 40

def label(path):
    im = manuals.picture(path, (1600, 1600))
    if min(im.size) < 64: raise Fail('The picture "%s" is too small: at least 64 dots a side, please.' % Path(path).name)
    if not .5 < im.width / im.height < 2: raise Fail('The picture "%s" does not have the shape of a cartridge or its label.' % Path(path).name)
    cut = False
    for _ in range(2):                                                     # twice: the first may be the cartridge itself, on the table it lies on
        sure, turn, box = find(im); straight = im.rotate(turn, Image.BICUBIC, fillcolor=(60, 60, 60)) if turn else im
        if sure < 3 or not rim(straight, box): break
        im, cut = straight.crop(box), True
    return im, cut

# ---- the cartridge

def shell():
    """Drawn, not a scan: one grey, a groove round the label, the grip's step below it. The same as on the card with the question mark."""
    u = lambda x: round(x * S); im = Image.new('RGB', (128 * S, 128 * S), (69, 74, 73)); d = ImageDraw.Draw(im); dark, lit = (38, 45, 46), (82, 87, 86)
    d.rectangle((0, 0, 128 * S, u(1) - 1), fill=(50, 56, 56)); d.rectangle((0, 0, u(1) - 1, 128 * S), fill=(46, 50, 50)); d.rectangle((u(127), 0, 128 * S, 128 * S), fill=(34, 39, 40))
    d.rounded_rectangle((u(10), u(4.8), u(117.4), u(114)), u(3), fill=dark)
    step = [(u(x), u(y)) for x, y in ((0, 113.5), (2.6, 113.5), (4, 115), (4, 119), (7.4, 123.4), (10, 124.6), (119, 124.6), (122, 122.4), (122, 118.6), (123.4, 117), (128, 117))]
    d.line([(x, y + u(.9)) for x, y in step], fill=lit, width=u(.8)); d.line(step, fill=dark, width=u(1)); return im

def cartridge(im):
    """The label on the shell, its lower left corner cut off as on a real one."""
    big = shell(); w, h = (X1 - X0) * S, (Y1 - Y0) * S; m = Image.new('L', big.size, 0); d = ImageDraw.Draw(m); cut = round(8.5 * S)
    d.rounded_rectangle((X0 * S, Y0 * S, X1 * S - 1, Y1 * S - 1), 3 * S, fill=255); d.polygon([(X0 * S, Y1 * S - cut), (X0 * S + cut, Y1 * S), (X0 * S, Y1 * S)], fill=0)
    face = Image.new('RGB', big.size); face.paste(im.resize((w, h), Image.LANCZOS), (X0 * S, Y0 * S)); big.paste(face, (0, 0), m); return big.resize((128, 128), Image.LANCZOS)

def dots(im):
    a = np.asarray(im).astype(int) >> 3; return (0x8000 | a[..., 0] | a[..., 1] << 5 | a[..., 2] << 10).astype('<u2').tobytes()

# ---- on the card

def inside(old, key, label):
    """caseinside/<key>.bin with this label. old: what is there now; a manual in it stays."""
    if len(old) == WHOLE and old[:5] == b'TWBI\1' and old[5] <= 3 and old[12:14] == b'\x80\x80': return old[:5] + bytes([old[5] | 2]) + old[6:HEAD + COVERS] + label
    return struct.pack('<4sBB2x4sBBH16x', b'TWBI', 1, 2, key[:4].encode('ascii'), 128, 128, 0) + b'\xff' * COVERS + label

def beside(g):
    for e in ENDINGS:
        p = g.path.with_name(g.stem + e)
        if p.is_file(): return p

def sheet(made):
    """All of them with their names, to look at."""
    across = min(5, len(made)); wide, high = 150, 168; im = Image.new('RGB', (across * wide + 12, -(-len(made) // across) * high + 12), (236, 236, 240)); d = ImageDraw.Draw(im); font = manuals.ImageFont.load_default(12)
    for n, (name, c) in enumerate(made):
        x, y = 12 + n % across * wide, 12 + n // across * high; im.paste(c, (x, y))
        while d.textlength(name, font) > 134: name = name[:-2].rstrip() + '…' if not name.endswith('…') else name[:-2].rstrip() + '…'
        d.text((x, y + 132), name, (30, 30, 36), font)
    return im

def update(menu, made, games, viewer, work, ui):
    """menu, made, games: as everywhere in helper.py; ui: helper.py itself."""
    try: note = json.loads((menu / NOTE).read_text('utf-8')); note = note if isinstance(note, dict) else {}
    except (OSError, ValueError): note = {}
    todo = {}
    for g in sorted(games, key=lambda g: (g.word != 'own', g.stem.lower())):      # where two files share a label, the original's picture counts
        p = None if g.damaged or not g.key else beside(g)
        if not p: continue
        key = manuals.key_of(menu, g); name = 'caseinside/%s.bin' % key; b = p.read_bytes(); sign = '%08x-%d' % (zlib.crc32(b), len(b))
        if key in todo or note.get(key) == sign and (menu / name).exists(): continue
        if (menu / name).exists() and not made.ours(name): print('\n%s: its cartridge label is one of your own files, not from Setup. It stays as it is.' % g.stem); continue
        try: im, cut = label(p)
        except Fail as e: print('\n%s' % e); continue
        todo[key] = g, name, sign, im, cut
    if not todo: return 0
    many = ui.many(len(todo), 'new cartridge label'); print('\nCartridge labels: %s from the pictures beside your games.' % many); look = Path(work) / 'labels.png'; look.parent.mkdir(parents=True, exist_ok=True)
    ready = {k: (g, name, sign, cartridge(im)) for k, (g, name, sign, im, cut) in todo.items()}
    try:
        sheet([(v[0].stem, v[3]) for v in ready.values()]).save(look); ui.show(look, viewer)
        if not ui.yes('Put %s on the card?' % ('it' if len(ready) == 1 else 'them')): print('Nothing was changed. For a better one, crop the picture to the label and start again.'); return 0
    finally:
        try: look.unlink()
        except OSError: pass
    done = 0
    for key, (g, name, sign, c) in ready.items():
        old = (menu / name).read_bytes() if (menu / name).exists() else b''
        try:
            if not made.put(name, inside(old, key, dots(c)), key): continue
            en = 'en/' + name                                             # the one that speaks for an English manual has the label too
            if made.ours(en): made.put(en, manuals.marker(menu, key), key)
        except OSError as e: ui.passed(menu, g, e); continue
        note[key] = sign; done += 1
    if done: disk.write(made.card, '%s/%s' % (ui.MENU, NOTE), json.dumps(note, indent=0, sort_keys=True).encode('utf-8')); print('%s on the card.' % ui.many(done, 'cartridge label'))
    return done
