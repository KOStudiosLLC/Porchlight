"""covers.py: its PNG reader against Pillow's in every form there is, the file as the menu reads it, and which picture is whose."""
import io, struct, sys, tempfile, time, zlib
from pathlib import Path
from types import SimpleNamespace as G
sys.path.insert(0, str(Path(__file__).resolve().parent))
import covers as C
import numpy as np
from PIL import Image
rng = np.random.default_rng(3); n = 0
def ok(what, say):
    global n; assert what, say; n += 1
def file_of(im, **k): b = io.BytesIO(); im.save(b, 'PNG', **k); return b.getvalue()
def by_hand(w, h, bits, colour, how, table=b''):
    """A PNG with one filter all through, which Pillow would not write on demand; Pillow reads it back."""
    per = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[colour]; line = (w * per * bits + 7) // 8; raw = b''.join(bytes([how if how < 5 else y % 5]) + rng.integers(0, 256, line, np.uint8).tobytes() for y in range(h))
    part = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, bits, colour, 0, 0, 0)) + (part(b'PLTE', table) if table else b'') + part(b'IDAT', zlib.compress(raw)) + part(b'IEND', b'')
for colour, sizes in {0: (1, 2, 4, 8), 2: (8, 16), 3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}.items():
    for bits in sizes:
        for how in range(6):
            b = by_hand(37, 23, bits, colour, how, rng.integers(0, 256, 3 << bits, np.uint8).tobytes() if colour == 3 else b''); w, h, rows = C.png(b); mine = np.frombuffer(b''.join(rows), np.uint8).reshape(h, w, 3)
            im = Image.open(io.BytesIO(b))
            if bits == 16 and colour == 4: continue                        # Pillow rounds there; the high byte is what the menu's decoder takes
            theirs = np.asarray(im.convert('RGBA'))[..., :3] if colour != 4 else np.repeat(np.asarray(im)[..., :1], 3, 2)
            ok((mine == theirs).all(), 'colour type %d, %d bits, filter %d' % (colour, bits, how))
big = Image.fromarray(rng.integers(0, 256, (193, 256, 3), np.uint8)); ok(C.png(file_of(big)) is None, 'too high for the menu')
ok(C.png(b'no picture') is None and C.png(file_of(big.crop((0, 0, 128, 115)))[:900]) is None, 'damaged')
# few() keeps the picture: how far off a smooth one is, and one with few colours not at all
y, x = np.mgrid[:115, :128]; smooth = Image.fromarray(np.stack([x * 2, y * 2, 255 - x], -1).astype(np.uint8)); d = C.flat(file_of(smooth)); t = time.time(); colours, dots = C.few(d); took = time.time() - t
off = np.mean([abs((v >> s & 31) - (colours[k] >> s & 31)) for v, k in zip(d, dots) for s in (0, 5, 10)]); ok(off < 1.2, 'off by %.2f' % off); ok(max(dots) < 246, 'a colour that is none')
plain = [v % 200 * 7 for v in range(128 * 128)]; colours, dots = C.few(plain); ok([colours[k] & 0x7FFF for k in dots] == plain, 'few colours stay as they are')
# the file, against the tool the menu's own tests use, and a whole card
menu_tool = next((p for p in (Path(__file__).resolve().parents[2] / 'menu/tools/row-covers/make.py',) if p.exists()), None)
with tempfile.TemporaryDirectory() as t:
    card = Path(t); m = card / C.MENU
    for d in ('caseart', 'en/caseart', 'boxart', 'en/boxart', 'helper'): (m / d).mkdir(parents=True)
    art = lambda seed, form=7: b'TWCB\1' + bytes([form, 0, 0, 0, 0, 0, 0, 128, 128, 16]).ljust(27, b'\0') + np.random.default_rng(seed).integers(0, 32768, 2 * 128 * 128 + 16 * 128, np.uint16).tobytes()
    def g(file, i, crc, word): apart = '%s-%04X' % (i, crc); return G(file=file, stem=file[:-4], path=card / 'roms' / file, word=word, damaged=False, apart=apart, finds={'own': [i], 'copy': [apart, i], 'other': [apart]}.get(word, []))
    (card / 'roms').mkdir(); pic = file_of(smooth); games = [g('Case.nds', 'AAAE', 1, 'own'), g('Both.nds', 'BBBJ', 2, 'own'), g('Flat.nds', 'CCCE', 3, 'own'), g('Hack.nds', 'CCCE', 4, 'copy'), g('Named.nds', 'DDDE', 5, 'own'), g('Beside.nds', 'EEEE', 6, 'own'), g('Other.nds', 'FFFE', 7, 'other'), g('None.nds', 'GGGE', 8, 'own'), g('Homebrew.nds', '', 9, None), g('Hack 2.nds', 'AAAE', 10, 'copy')]
    (m / 'caseart/AAAE.bin').write_bytes(art(1)); (m / 'caseart/BBBJ.bin').write_bytes(art(2, 1)); (m / 'en/caseart/BBBJ.bin').write_bytes(art(3)); (m / 'caseart/AAAE-000A.bin').write_bytes(art(4))
    for p in (m / 'boxart/CCCE.png', m / 'boxart/Named.nds.png', card / 'roms/Beside.menu.png', m / 'boxart/FFFE-0007.png'): p.write_bytes(pic)
    want = {k: p.name for k, p in C.wanted(m, games).items()}
    ok(want == {'AAAE': 'AAAE.bin', 'AAAE-000A': 'AAAE-000A.bin', 'BBBJ': 'BBBJ.bin', 'BBBJ+': 'BBBJ.bin', 'CCCE': 'CCCE.png', 'DDDE': 'Named.nds.png', 'EEEE-0006': 'Beside.menu.png', 'FFFE-0007': 'FFFE-0007.png'}, want)
    ok(C.wanted(m, games)['BBBJ+'].parent.parent.name == 'en', 'the English one'); ok(C.update(card, games) == 8, 'all made'); f = m / C.FILE; b = f.read_bytes(); have = C.held(b); ok(set(have) == set(want), 'all in the file')
    ok(have['AAAE'][0] == 5 and have['BBBJ'][0] == 1 and have['CCCE'][0] == 9, 'their forms'); ok(len(b) == 512 + 512 * (struct.unpack_from('<H', b, 8)[0] // 32) + 8 * C.SIZE, 'its length')
    ok(C.update(card, games) == 0 and f.read_bytes() == b, 'a second run writes nothing')
    if menu_tool:
        import importlib.util as u; s = u.spec_from_file_location('make', menu_tool); mk = u.module_from_spec(s); s.loader.exec_module(mk); form, src, *_ = mk.cover(art(1)); ok(have['AAAE'][:2] == (form, src), "the menu's tool says the same of a picture"); mk.make([('ZZZE', art(9))], f); ok(set(C.held(f.read_bytes())) == {'ZZZE'}, 'its file is read')
        ok(C.update(card, games) == 8 and 'ZZZE' in C.held(f.read_bytes()), 'what the menu made stays')
    (m / 'boxart/CCCE.png').write_bytes(file_of(smooth.transpose(Image.Transpose.FLIP_LEFT_RIGHT))); before = C.held(f.read_bytes()); ok(C.update(card, games) == 1, 'another picture: that one anew'); now = C.held(f.read_bytes()); ok([k for k in now if now[k] != before[k]] == ['CCCE'], 'and only that one')
    f.write_bytes(b'TWRC' + bytes(600)); ok(C.update(card, games) == 8, 'a spoiled file is made again'); f.write_bytes(f.read_bytes()[:-9000]); ok(C.update(card, games) == 1, 'cut off: the last one again')
    (m / 'boxart/CCCE.png').write_bytes(b'broken'); C.update(card, games); ok(not [p for p in m.rglob('*') if p.name.startswith('part')], 'nothing half made is left')
print('covers: %d checks, one cover in %.2f s' % (n, took))
