#!/usr/bin/env python3
"""The part of Setup that makes a cartridge's label: test_labels.py
Draws its own pictures and invents its own games; the card is a folder of its own. Needs Pillow and numpy."""
import contextlib, io, struct, sys, tempfile
from pathlib import Path
import test_manuals as T
from test_manuals import Image, ImageDraw, disk, expect, fails, game, helper, manuals, np, tree
import labels
def paper(w=425, h=470, at=(200, 60, 40)):
    im = Image.new('RGB', (w, h), at); d = ImageDraw.Draw(im); d.rectangle((0, 0, w, h * 17 // 100), fill=(250, 250, 250)); d.rectangle((0, h * 88 // 100, w, h), fill=(250, 250, 250))
    d.ellipse((w // 4, h // 3, w * 3 // 4, h * 3 // 4), fill=(30, 90, 200)); d.rectangle((w // 10, h * 5 // 8, w // 4, h * 5 // 6), fill=(20, 20, 20)); return im
def whole(label, turn=0):
    im = Image.new('RGB', (517, 564), (60, 62, 64)); im.paste(label, (45, 25)); a = np.asarray(im.rotate(turn, Image.BICUBIC, fillcolor=(60, 62, 64))).astype(float)
    return Image.fromarray(np.clip(a + np.random.default_rng(1).normal(0, 3, a.shape), 0, 255).astype('u1'))
def off(a, b): return float(np.abs(np.asarray(a.convert('RGB').resize((104, 105)), float) - np.asarray(b.convert('RGB').resize((104, 105)), float)).mean())
def run(card, *said, only=None):
    menu = card / helper.MENU; made = helper.Made(menu); games, _ = helper.read(card, menu, made); answers = iter(said); seen = []; out = io.StringIO(); was = helper.show
    helper.show = lambda p, viewer: seen.append(Image.open(p).copy()); helper.input = lambda _: next(answers)
    try:
        with contextlib.redirect_stdout(out): labels.update(menu, made, games, 'none', card.parent / 'work', helper)
        assert next(answers, None) is None, 'not every answer was asked for:\n' + out.getvalue()
    except StopIteration: raise AssertionError('asked more than expected:\n' + out.getvalue()) from None
    finally: helper.show = was; del helper.input
    return out.getvalue(), seen
def main(t):
    p = paper(); p.save(t / 'alone.png'); whole(p).save(t / 'whole.png'); whole(p, 2).save(t / 'turned.png'); whole(p).save(t / 'photo.jpg', quality=88)
    for n, want in (('alone', 0), ('whole', 1), ('turned', 1)):
        im, cut = labels.label(t / (n + '.png')); expect(cut == want and off(im, p) < 9, 'the label out of the picture "%s"' % n, (cut, off(im, p)))
    im, cut = labels.label(t / 'photo.jpg'); expect(cut and off(im, p) < 9, 'and out of a JPG')
    Image.new('RGB', (40, 44)).save(t / 'small.png'); Image.new('RGB', (900, 200)).save(t / 'long.png'); (t / 'broken.png').write_bytes(b'\x89PNG\r\n\x1a\nnothing')
    expect(fails(lambda: labels.label(t / 'small.png'), 'too small') and fails(lambda: labels.label(t / 'long.png'), 'shape') and fails(lambda: labels.label(t / 'broken.png'), 'damaged'), 'a small, a long and a damaged picture are refused')
    c = labels.cartridge(p); b = labels.dots(c); v = np.frombuffer(b, '<u2').reshape(128, 128); fallback = next((q for q in [T.ROOT / 'menu/romsel_dsimenutheme/nitrofiles/graphics/fallback-card-label.bin'] if q.exists()), None)
    expect(len(b) == 32768 and (v >> 15).all(), 'the cartridge is 128 x 128 dots, none of them see-through')
    if fallback:
        f = np.frombuffer(fallback.read_bytes(), '<u2').reshape(128, 128); edge = np.ones((128, 128), bool); edge[2:117, 7:121] = False      # as far as the label's own edge reaches when it is made smaller
        expect((f[edge] == v[edge]).all(), 'its plastic is the one of the menu\'s own card')
    card = t / 'card'; menu = card / helper.MENU; (menu / 'gameinfo').mkdir(parents=True); roms = card / 'roms'
    game(roms / 'One.nds', 'ZQAE', 'One Game', 0x1111); game(roms / 'Zwei é日.nds', 'ZQBE', 'Other Game', 0x2222); game(roms / 'Three.nds', 'ZQCE', 'Third Game', 0x3333)
    before = tree(card); said, seen = run(card); expect(not said and not seen and tree(card) == before, 'without a picture nothing is asked and nothing written')
    p.save(roms / 'One.label.png'); whole(paper(at=(40, 160, 60))).save(roms / 'Zwei é日.label.jpg', quality=92); (menu / 'caseinside').mkdir(); mine = struct.pack('<4sBB2x4sBBH16x', b'TWBI', 1, 3, b'ZQCE', 128, 128, 7) + bytes(98304); (menu / 'caseinside/ZQCE.bin').write_bytes(mine); p.save(roms / 'Three.label.png')
    before = tree(card); said, seen = run(card, 'n'); expect(len(seen) == 1 and '2 new cartridge labels' in said and tree(card) == before, 'two new ones are shown on one sheet; after a no nothing is on the card', said)
    expect('Three: its cartridge label is one of your own files' in said, 'a label file of the person\'s stays, and that is said')
    said, seen = run(card, 'y'); one = (menu / 'caseinside/ZQAE.bin').read_bytes(); two = (menu / 'caseinside/ZQBE.bin').read_bytes()
    expect(len(one) == labels.WHOLE and one[:16] == struct.pack('<4sBB2x4sBBH', b'TWBI', 1, 2, b'ZQAE', 128, 128, 0) and one[65568:] == b, 'the file is as the menu wants it: a label, no manual')
    green = np.frombuffer(two[65568:], '<u2').reshape(128, 128)[30, 24]; expect(green >> 5 & 31 > 14 and green & 31 < 10 and (menu / 'caseinside/ZQCE.bin').read_bytes() == mine, 'each game has its own', hex(green))
    made = helper.Made(menu); expect(made.ours('caseinside/ZQAE.bin') and made.files['caseinside/ZQAE.bin'][2] == 'ZQAE', 'and it is on the list of what Setup made')
    before = tree(card); said, seen = run(card); expect('One' not in said and not seen and tree(card) == before, 'a second time there is nothing to do', said)
    q = paper(at=(230, 200, 30)); q.save(roms / 'One.label.png'); manuals_en = manuals.marker(menu, 'ZQAE'); made = helper.Made(menu); made.put('en/caseinside/ZQAE.bin', manuals_en, 'ZQAE'); run(card, 'y')
    new = (menu / 'caseinside/ZQAE.bin').read_bytes(); expect(new[65568:] == labels.dots(labels.cartridge(q)) and (menu / 'en/caseinside/ZQAE.bin').read_bytes()[65568:] == new[65568:], 'another picture replaces it, beside an English manual too')
    kept = labels.inside(mine, 'ZQCE', b); expect(kept[:32] == mine[:32] and kept[32:65568] == mine[32:65568] and kept[65568:] == b, 'a manual in the same file stays')
    fitted = labels.sheet([('A very long name of a game that does not fit', c)] * 7); expect(fitted.width == 5 * 150 + 12 and fitted.height == 2 * 168 + 12, 'seven on a sheet stand in two rows')
if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='labels-') as d: main(Path(d))
    print('PASS all' if not T.problems else 'FAIL: %d' % len(T.problems)); sys.exit(bool(T.problems))
