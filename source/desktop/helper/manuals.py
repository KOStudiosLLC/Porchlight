"""A game's manual as a booklet in its box, made from a PDF or a folder of pictures the person has. Nothing is fetched and nothing leaves this computer.

    pages(source) -> (pages, words)     the pages in order, front first and back last, all of one size; what was cut or fitted, in words
    sheet(pages) -> picture             all of them, numbered, to look at
    booklet(pages, key) -> [(name, data)]   the files as the menu reads them (manualPack.h, gameCase.cpp); case.bin last: before it is there the menu sees no manual
    ask(...)                            the whole of it, in questions; writes nothing before a yes

Needs Pillow and numpy; for a PDF pypdfium2 as well."""
import heapq, os, re, shlex, shutil, statistics, struct, unicodedata
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageOps
import card as disk
from card import Fail
SIDE = 1024                       # dots a side at most: ManualTiles::open()
PAGES = 500                       # at most: manualPack.h, MostPages
MOST = 400000                     # bytes a page; the menu itself has a limit only for a tile
DOUBLE = 1.25                     # so much wider than high: two pages side by side. A DS manual's page is about square, or higher than wide
PICTURES = ('.png', '.jpg', '.jpeg')
FOREIGN = 'CDFHIJKMNQRS'          # the last letter of the code: sold in one country with another language

# ---- the pages

def pdf(path):
    """([(width, height) of each page], draw(number, scale) -> picture). The one place that knows the PDF reader."""
    try: import pypdfium2
    except (ImportError, OSError): raise Fail('PDFs cannot be read here. Save the pages as pictures (PNG or JPG) in a folder of their own, and give that folder.') from None
    try: d = pypdfium2.PdfDocument(str(path)); sizes = [d[n].get_size() for n in range(len(d))]
    except pypdfium2.PdfiumError as e: raise Fail('"%s" cannot be opened: %s' % (path.name, 'it is protected with a password.' if 'password' in str(e).lower() else 'it is damaged or no PDF.')) from None
    def draw(n, scale):
        try: return d[n].render(scale=scale).to_pil().convert('RGB')
        except pypdfium2.PdfiumError: raise Fail('Page %d of "%s" cannot be read.' % (n + 1, path.name)) from None
    return sizes, draw

def picture(path, near=None):
    """near: about this large is enough; a large JPG is read faster then."""
    try:
        im = Image.open(path)
        if near: im.draft('RGB', near)
        else: return im.size[::-1] if im.getexif().get(0x0112, 1) in (5, 6, 7, 8) else im.size      # a photo that lies on its side
        im = ImageOps.exif_transpose(im)
        if im.mode in ('RGBA', 'LA', 'PA') or 'transparency' in im.info: im = im.convert('RGBA'); im = Image.alpha_composite(Image.new('RGBA', im.size, 'white'), im)
        return im.convert('RGB')
    except (OSError, ValueError, SyntaxError, Image.DecompressionBombError): raise Fail('The picture "%s" is damaged or too large.' % Path(path).name) from None

def natural(name): return [int(x) if x.isdecimal() else x for x in re.split(r'(\d+)', unicodedata.normalize('NFC', name).casefold())]      # 2 before 10

def pages(source):
    source = Path(source)
    if source.is_dir():
        files = sorted((p for p in source.iterdir() if p.suffix.lower() in PICTURES and p.name[0] != '.' and p.is_file()), key=lambda p: (natural(p.stem), p.name))
        if not files: raise Fail('There are no pictures (PNG or JPG) in "%s".' % source.name)
        sizes = [picture(p) for p in files]; best = 1
        def whole(n, w, h): return picture(files[n], (2 * w, 2 * h))
    elif source.suffix.lower() == '.pdf' and source.is_file():
        sizes, draw = pdf(source); best = SIDE                            # a PDF has no dots of its own: as large as a page may be
        if not sizes: raise Fail('There are no pages in "%s".' % source.name)
        def whole(n, w, h): return draw(n, 2 * w / sizes[n][0])
    else: raise Fail('"%s" is no PDF and no folder of pictures.' % source.name if source.exists() else 'There is no "%s".' % source)
    if any(min(s) <= 0 for s in sizes): raise Fail('"%s" has a page without a size.' % source.name)
    two = [w > h * DOUBLE for w, h in sizes]; parts = []
    for n, double in enumerate(two): parts += [(n, 0, .5), (n, .5, 1)] if double else [(n, 0, 1)]
    if two[0]: parts.append(parts.pop(0))                                  # the outside of the booklet, laid open: the back is on the left of the front
    if len(parts) > PAGES: raise Fail('These are %d pages; a booklet can have %d.' % (len(parts), PAGES))
    shapes = [(sizes[n][0] * (b - a), sizes[n][1]) for n, a, b in parts]; w, h = (statistics.median_low([s[i] for s in shapes]) for i in (0, 1))
    k = SIDE / max(w, h) if best > 1 else min(1, SIDE / max(w, h)); W, H = (max(1, min(SIDE, round(v * k))) for v in (w, h)); out = []; odd = 0; last = None
    for (n, a, b), (pw, ph) in zip(parts, shapes):
        other = abs(pw / ph / (w / h) - 1) > .03; fit = min(W / pw, H / ph); size = (max(1, round(pw * fit)), max(1, round(ph * fit))) if other else (W, H)
        if last is None or last[0] != n: last = n, whole(n, round(size[0] / (b - a)), size[1])
        im = last[1]; im = im.resize(size, Image.LANCZOS, box=(im.width * a, 0, im.width * b, im.height))
        if other: odd += 1; page = Image.new('RGB', (W, H), 'white'); page.paste(im, ((W - size[0]) // 2, (H - size[1]) // 2)); im = page
        out.append(im)
    words = []
    if any(two):
        cut = [str(n + 1) for n, double in enumerate(two) if double]
        words.append('%s cut in the middle into two pages: %s.' % ('A double page was' if len(cut) == 1 else '%d double pages were' % len(cut), 'all of them' if len(cut) == len(two) > 1 else 'number ' + ', '.join(cut)))
        if two[0]: words.append('The first one is taken for the cover: its right half is the front, its left half the back.')
    if odd: words.append('%s another shape than the rest and got a white margin.' % ('1 page has' if odd == 1 else '%d pages have' % odd))
    return out, ' '.join(words)

def sheet(pages):
    across = min(8 if len(pages) < 255 else 16, max(4, round(len(pages) ** .5 * 1.3)), len(pages)); w = 210; h = max(round(p.height * w / p.width) for p in pages); font = ImageFont.load_default(20); gap, foot = 14, 30
    out = Image.new('RGB', (gap + across * (w + gap), gap + -(-len(pages) // across) * (h + foot + gap)), (70, 74, 84)); d = ImageDraw.Draw(out)
    for n, p in enumerate(pages):
        x, y = gap + n % across * (w + gap), gap + n // across * (h + foot + gap); out.paste(p.convert('RGB').resize((w, round(p.height * w / p.width)), Image.LANCZOS), (x, y))
        d.text((x + w / 2, y + h + foot / 2), '%d%s' % (n + 1, '  front' if n == 0 else '  back' if n == len(pages) - 1 else ''), 'white', font, 'mm')
    return out

# ---- one page, packed: manualPack.h says how it lies there. The same way as the menu's own packer, tools/manual-assets/pack.cpp

ZIG = np.array([0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63])
LIGHT = np.array([16,11,10,16,24,40,51,61,12,12,14,19,26,58,60,55,14,13,16,24,40,57,69,56,14,17,22,29,51,87,80,62,18,22,37,56,68,109,103,77,24,35,55,64,81,104,113,92,49,64,78,87,103,121,120,101,72,92,95,98,112,100,103,99])[ZIG]
COLOUR = 12 + 9 * np.maximum(ZIG >> 3, ZIG & 7)
BITS, TILE_MOST, PLACES = 10, 4096, 528
_c = np.array([[(.5 if k else .125 ** .5) * np.cos((2 * x + 1) * k * np.pi / 16) for x in range(8)] for k in range(8)])
TURN = np.einsum('vy,ux->vuyx', _c, _c).reshape(64, 64)[ZIG].T.astype('f4')        # 64 dots of a block -> its 64 frequencies, in zigzag order
SIZE = np.array([v.bit_length() for v in range(4096)])
_i = np.arange(256)      # what each light is aimed at: past the end for black and white, and inside its step of the screen's 32 for the rest, so that even grounds stay even
AIM = np.where(_i > 247, np.maximum(_i, 252) + 16, np.where(_i < 8, np.minimum(_i, 3) - 16, np.clip(_i, (_i >> 3) * 8 + 3, (_i >> 3) * 8 + 5))).astype('f4')

def colours(a): a = a.astype('<u2') >> 3; return (0x8000 | a[..., 0] | a[..., 1] << 5 | a[..., 2] << 10).astype('<u2').tobytes()
def tiles(im, size):
    """64 x 64 dots each, row by row. Beyond the edge the edge goes on: nobody sees it and it packs well."""
    w, h = ((n + (1 << size) - 1) >> size for n in im.size); a = np.asarray(im.resize((w, h), Image.LANCZOS) if size else im)
    a = np.pad(a, ((0, -h % 64), (0, -w % 64), (0, 0)), 'edge'); return a.reshape(a.shape[0] // 64, 64, -1, 64, 3).swapaxes(1, 2).reshape(-1, 64, 64, 3)

def lengths(counts):
    """Huffman, no code longer than BITS."""
    w = [int(n) for n in counts]; used = [i for i, n in enumerate(w) if n]; out = np.zeros(len(w), int)
    if len(used) < 2: out[used] = 1; return out
    while True:
        q = [(w[i], i) for i in used]; heapq.heapify(q); up = {}; new = len(w)
        while len(q) > 1: a = heapq.heappop(q); b = heapq.heappop(q); up[a[1]] = up[b[1]] = new; heapq.heappush(q, (a[0] + b[0], new)); new += 1
        deep = {new - 1: 0}
        for i in range(new - 2, -1, -1):
            if i in up: deep[i] = deep[up[i]] + 1
        if max(deep[i] for i in used) <= BITS: out[used] = [deep[i] for i in used]; return out
        w = [n // 2 + 1 if n else 0 for n in w]
def codes(length):
    out = np.zeros(len(length), 'u8'); at = 0
    for n in range(1, BITS + 1):
        for s in np.flatnonzero(length == n): out[s] = at >> (BITS - n); at += 1 << (BITS - n)
    return out

class Packer:
    """The packed sizes of a page, 1 and then 0: made once, then tried at any coarseness."""
    def __init__(self, im):
        parts = [tiles(im, 1), tiles(im, 0)]; mip = np.repeat([1, 0], [len(p) for p in parts]); dots = np.concatenate(parts); self.many = len(dots)
        keep = np.flatnonzero((dots < 248).any((1, 2, 3))); a = AIM[dots[keep].reshape(-1, 8, 8, 8, 8, 3).swapaxes(2, 3).reshape(-1, 64, 64, 3)]      # white ones have no bytes; block by block
        r, g, b = a[..., 0], a[..., 1], a[..., 2]; planes = np.stack([(r + 2 * g + b) / 4 - 128, (r - b) / 2, (2 * g - r - b) / 4], 2)              # tile, block, light / orange / green, dot
        colour = (np.abs(planes[:, :, 1:]).max((1, 2, 3), initial=0) > 5) | (np.abs(planes[:, :, 1:].sum(-1)).max((1, 2), initial=0) > 64 * 1.9)    # a ground one step beside grey is not grey
        there = np.zeros(planes.shape[:3], bool); there[:, :, 0] = True; there[colour] = True; t, _, self.c = np.nonzero(there)
        self.f = np.einsum('ij,jk->ik', planes[there], TURN)     # not @: numpy's OpenBLAS gives wrong numbers on a Mac when several threads multiply at once
        self.tile = keep[t]; self.kind = mip[self.tile] * 2 + (self.c > 0); self.first = np.flatnonzero(np.diff(self.tile, prepend=-1)); self.coloured = colour
        # Where the same kind of value stood last in this tile: one row back in a grey tile, three in a coloured one.
        back = np.where(colour[t], 3, 1); n = np.arange(len(t)); start = self.first[t] if len(t) else n; self.before = np.where(n - back >= start, n - back, -1)
    def at(self, scale):
        """(bytes of each tile, all that is needed to write them)"""
        k = [max(.16, scale * of) for of in (1, .55)]; q = np.array([np.clip(np.floor(v * x + .5), 1, 255) for x in k for v in (LIGHT, COLOUR)]); c = (self.c > 0).astype(int)
        f = self.f * (1 / q).astype('f4')[self.kind]; dc = (np.floor(np.abs(f[:, 0]) + .5) * np.sign(f[:, 0])).astype(int); diff = dc - np.where(self.before >= 0, dc[self.before], 0); ds = SIZE[np.abs(diff)]
        ac = f[:, 1:].ravel(); hit = np.flatnonzero(np.abs(ac) >= .6); v = np.minimum((np.abs(ac[hit]) + .4).astype(int), 1023); neg = ac[hit] < 0; row, pos = hit // 63, hit % 63
        gap = pos - np.where(np.diff(row, prepend=-1) == 0, np.roll(pos, 1), -1) - 1; zs = SIZE[v]; sym = (gap & 15) << 4 | zs; far = gap >> 4; n = np.bincount(row, minlength=len(f)); end = np.full(len(f), -1); end[row] = pos; end = end != 62
        ca = c[row]; count = np.bincount(ca * 256 + sym, minlength=512) + np.bincount(ca * 256 + 0xF0, far, 512).astype(int) + np.bincount(c * 256, end, 512).astype(int); first = np.bincount(c * 16 + ds, minlength=32)
        dl = np.concatenate([lengths(first[:16]), lengths(first[16:])]); al = np.concatenate([lengths(count[:256]), lengths(count[256:])])
        bits_d = dl[c * 16 + ds] + ds; bits_a = far * al[ca * 256 + 0xF0] + al[ca * 256 + sym] + zs; bits_e = end * al[c * 256]; bits_d[self.first] += 1
        size = np.bincount(self.tile, bits_d + bits_e + np.bincount(row, bits_a, len(f)), self.many).astype(int) + 7 >> 3
        return size, (q, dl, al, c, diff, ds, row, ca, far, sym, zs, np.where(neg, (1 << zs) - 1 - v, v), n, end, bits_d, bits_a, bits_e)
    def write(self, size, made):
        q, dl, al, c, diff, ds, row, ca, far, sym, zs, v, n, end, bits_d, bits_a, bits_e = made; dc, ac = np.concatenate([codes(dl[:16]), codes(dl[16:])]), np.concatenate([codes(al[:256]), codes(al[256:])]); u = lambda x: x.astype('u8')
        head = np.cumsum(n + 2) - n - 2; what = np.zeros(int((n + 2).sum()), 'u8'); long = np.zeros(len(what), int)      # of each block: its first value, the others, its end
        what[head] = dc[c * 16 + ds] << u(ds) | u(np.where(diff < 0, diff + (1 << ds) - 1, diff)); what[head[self.first]] |= u(self.coloured) << u(bits_d[self.first] - 1); long[head] = bits_d
        others = np.arange(len(row)) + 2 * row + 1; w = np.zeros(len(row), 'u8'); zl, zc = al[ca * 256 + 0xF0], ac[ca * 256 + 0xF0]
        for k in range(3): w = np.where(far > k, w << u(zl) | zc, w)
        what[others] = (w << u(al[ca * 256 + sym]) | ac[ca * 256 + sym]) << u(zs) | u(v); long[others] = bits_a; what[head + n + 1] = np.where(end, ac[c * 256], 0); long[head + n + 1] = bits_e
        place = np.cumsum(size) - size; at = np.cumsum(long) - long; at += np.repeat(place[self.tile[self.first]] * 8 - at[head[self.first]], np.diff(np.append(head[self.first], len(what)))) if len(what) else 0
        which = np.repeat(np.arange(len(what)), long); inner = np.arange(len(which)) - np.repeat(np.cumsum(long) - long, long); bits = np.zeros(int(size.sum()) * 8, 'u1'); bits[at[which] + inner] = what[which] >> u(long[which] - 1 - inner) & np.uint64(1)
        halves = np.concatenate([dl[:16], al[:256], dl[16:], al[256:]]); return q[[2, 3, 0, 1]].astype('u1').tobytes() + (halves[::2] | halves[1::2] << 4).astype('u1').tobytes(), place, np.packbits(bits).tobytes()

def page(im, number, code, most=MOST, fixed=None):
    """One page file, as good as fits into so many bytes and never better than is of use. fixed: this coarseness and no other."""
    w, h = im.size; raw = colours(tiles(im, 3)) + colours(tiles(im, 2)); p = Packer(im); part = 512 + len(raw); begin = part + PLACES + (p.many + 1) * 4
    fits = lambda t: begin + t[0].sum() <= most and t[0].max() <= TILE_MOST
    lo = fixed or 1; best = p.at(lo)                                       # 1: nothing of it is seen on the screen
    if not fixed and not fits(best):
        hi = 12; best = p.at(hi)
        if not fits(best): raise Fail('Page %d has too much in it to be packed.' % (number + 1))
        for _ in range(7):
            mid = (lo * hi) ** .5; t = p.at(mid)
            if fits(t): hi, best = mid, t
            else: lo = mid
    head, place, data = p.write(*best); end = begin + len(data)
    return struct.pack('<4sBBBx4sHHIII', b'TWMT', 3, number & 255, 0, code.encode('ascii'), w, h, end, part, p.many).ljust(512, b'\0') + raw + head + (np.append(place, len(data)) + begin).astype('<u4').tobytes() + data

def face(im):
    """Front or back as it lies in the case: the whole page, with a white margin where it is not square."""
    f = ImageOps.contain(im, (128, 128), Image.LANCZOS); c = Image.new('RGB', (128, 128), 'white'); c.paste(f, ((128 - f.width) // 2, (128 - f.height) // 2)); return colours(np.asarray(c))

def booklet(pages, key, say=lambda done, of: None):
    if not re.fullmatch('[A-Z0-9]{4}(-[0-9A-F]{4})?', key): raise Fail('"%s" is no name for a manual.' % key)
    if not 0 < len(pages) <= PAGES or any(max(p.size) > SIDE for p in pages): raise Fail('A booklet has 1 to %d pages of at most %d dots a side.' % (PAGES, SIDE))
    at = 'booklets/%s/' % key; pages = [p if p.mode == 'RGB' else p.convert('RGB') for p in pages]; out = []      # (a copy of 500 pages is 2 GB)
    with ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        for n, data in enumerate(pool.map(lambda x: page(x[1], x[0], key[:4]), enumerate(pages))): out.append(('%s%03d.bin' % (at, n), data)); say(n + 1, len(pages))
    return out + [(at + 'case.bin', struct.pack('<4sBB2x4sBBH16x', b'TWBI', 1, 1, key[:4].encode('ascii'), 128, 128, len(pages)) + face(pages[0]) + face(pages[-1]))]

# ---- on the card

def key_of(menu, game):
    """Where the menu looks for this game's manual (navGameKey, Kept::Inside). A changed copy has the original's until something of its own lies in caseinside."""
    return game.id if game.word == 'copy' and not (menu / 'caseinside' / (game.key + '.bin')).exists() else game.key
def count(path):
    """The pages of the manual this file speaks for; 0: none, or the menu does not take it."""
    try:
        with open(path, 'rb') as f: h = f.read(32)
    except OSError: return 0
    n = h[14] | h[15] << 8 if len(h) == 32 else 0; return n if h[:5] == b'TWBI\1' and h[5] & 1 and h[5] <= 3 and h[12:14] == b'\x80\x80' and n <= PAGES else 0
def manual(menu, key): return count(menu / 'booklets' / key / 'case.bin') or count(menu / 'caseinside' / (key + '.bin'))
def english(menu, key):
    """The English one that is shown before any other: only looked for when the game has something English in caseinside."""
    inside = menu / 'en/caseinside' / (key + '.bin'); return inside.exists() and (count(menu / 'en/booklets' / key / 'case.bin') or count(inside))
def marker(menu, key):
    """What tells the menu that this game has something in English: en/caseinside/<key>.bin. It carries the card's label, the one that is there now."""
    try: b = (menu / 'caseinside' / (key + '.bin')).read_bytes()
    except OSError: b = b''
    label = b[65568:] if len(b) == 98336 and b[:5] == b'TWBI\1' and b[5] & 2 else b''
    return struct.pack('<4sBB2x4sBBH16x', b'TWBI', 1, 2 * bool(label), key[:4].encode('ascii'), 128, 128, 0) + (b[32:65568] if label else b'\xff' * 65536) + label
def lying(menu, key, tongue=''):
    d = menu / (tongue + 'booklets') / key; return sorted((p for p in d.iterdir() if re.fullmatch(r'(\d{3}|case)\.bin', p.name)), key=lambda p: p.name != 'case.bin') if d.is_dir() else []      # the case first: without it the menu sees no manual

def room(sizes): return sum(-(-n // 32768) * 32768 for n in sizes)        # a card gives whole pieces, mostly of 32 KB
def put(menu, made, files, keep=(), tongue=''):
    """All of it or nothing, in place of what lies there. made: helper.Made; keep: folders that stay when they are empty."""
    key = files[0][0].split('/')[1]; top = menu.relative_to(made.card).as_posix(); old = lying(menu, key, tongue); files = [(tongue + n, d) for n, d in files]
    if tongue and not (menu / tongue / 'caseinside' / (key + '.bin')).exists(): files.append(('%scaseinside/%s.bin' % (tongue, key), marker(menu, key)))      # last: without its booklet it says nothing wrong
    free = shutil.disk_usage(made.card).free + room(p.stat().st_size for p in old); need = room(len(d) for _, d in files) + (2 << 20)
    if free < need: raise Fail('The card is full: this manual needs %.1f MB and %.1f MB are free. Nothing was changed.' % (need / 1e6, free / 1e6))
    def away(name): disk.drop(made.card, '%s/%s' % (top, name), keep); made.files.pop(name, None)
    for p in old: away('%sbooklets/%s/%s' % (tongue, key, p.name))
    try:
        for name, data in files: made.put(name, data, key)
    except BaseException:
        try:
            for name, _ in files: away(name)
            made.save()
        except (Fail, OSError): pass                                       # the card is gone. Without its case.bin nobody sees what is left, and the next try replaces it
        raise

# ---- the questions

def given(text):
    """The path somebody typed, or dropped on the window: each system writes those its own way."""
    text = text.strip(); ways = [text, text.strip('"\'')]
    if os.name != 'nt':
        try: ways += [' '.join(shlex.split(text))]
        except ValueError: pass
    found = [Path(w).expanduser() for w in ways if w]
    return next((p for p in found if p.exists()), found[min(1, len(found) - 1)])

def plain(text): return ''.join(c for c in unicodedata.normalize('NFKD', text).casefold() if not unicodedata.combining(c))      # é is found by e, however the card writes it
def pick(menu, games, line):
    """One of the games, or None."""
    show = games
    while True:
        for n, g in enumerate(show[:20], 1): print('  [%d] %s%s' % (n, g.stem, ', has a manual' if manual(menu, key_of(menu, g)) else ''))
        if len(show) > 20: print('  and %d more' % (len(show) - 20))
        print('Which game? Its number, or some letters of its name. Enter alone goes back.', flush=True); said = line()
        if not said: return None
        if said.isdecimal() and 1 <= int(said) <= len(show[:20]): return show[int(said) - 1]
        found = [g for g in games if plain(said) in plain(g.stem)]
        if len(found) == 1: return found[0]
        if not found: print('No game has "%s" in its name.' % said)
        show = found or games

def ask(menu, made, games, viewer, work, ui):
    """menu, made, games: as everywhere in helper.py. viewer, work: its options. ui: helper.py itself, for its way to ask."""
    def line():
        try: return input('> ').strip()
        except EOFError: raise ui.Stop() from None
    can = sorted((g for g in games if g.key and not g.damaged), key=lambda g: g.stem.lower())
    print('\nManuals: the menu shows a game\'s manual as a booklet in its box. It is made from a PDF or pictures of the pages that you have.\nThey stay on this computer; only the booklet goes to the card.')
    if not can: print('There is no game on the card that can have one. Homebrew brings its own.'); return
    while True:
        g = pick(menu, can, line)
        if g is None: return
        key = key_of(menu, g); print('\n' + g.stem); too = [h.stem for h in can if h is not g and key_of(menu, h) == key]
        tongue = ''; e = english(menu, key)
        if key[3] in FOREIGN:
            way = ui.choose('Which manual do you have for it?', english='An English one', own='One in the game\'s own language', back='Go back')
            if way == 'back': continue
            if way == 'english': tongue = 'en/'
            elif e: print('    The menu shows its English manual first. For this one: the game\'s Options, Artwork, Original.')
        elif e: print('    It has an English manual on the card, which the menu shows first. That one stays, and nothing was changed.\n'); continue
        if too: print('    The menu shows the same manual for:' + ui.names([h for h in can if h.stem in too]))
        n = e if tongue else manual(menu, key)
        if (n or any(not made.ours('%sbooklets/%s/%s' % (tongue, key, p.name)) for p in lying(menu, key, tongue))) and not ui.yes('It already has %s%s. Replace it with a new one?' % ('an English manual' if tongue else 'a manual', ' of ' + ui.many(n, 'page') if n else '')): continue
        one(menu, made, g, key, viewer, Path(work), ui, line, tongue)

def one(menu, made, g, key, viewer, work, ui, line, tongue=''):
    while True:
        print('Drag the PDF of the manual in here, or the folder with the pictures of its pages, and press Enter. Enter alone goes back.', flush=True); said = line()
        if not said: return
        try: print('    Reading the pages ...', flush=True); book, words = pages(given(said)); break
        except Fail as e: print(e)
    looks = [work / 'manual.png', work / 'manual-turned.png']; work.mkdir(parents=True, exist_ok=True); turned = False
    try:
        while True:
            sheet(book).save(looks[turned])
            print('    %s.%s' % (ui.many(len(book), 'page'), ' ' + words if words else ''))
            try: ui.show(looks[turned], viewer)
            except OSError: pass                                           # no program for pictures: its place was said
            free = shutil.disk_usage(menu).free; print('    It takes up to %s on the card; %s are free.' % (ui.size_of(room([MOST] * len(book) + [65568])), '%.0f GB' % (free / 1e9) if free >= 1e10 else ui.size_of(free)))
            way = ui.choose('Is this right? The front comes first and the back last.', yes='Yes, put it on the card', turn='Turn the order round', stop='Stop')
            if way == 'stop': print('Nothing was changed.\n'); return
            if way == 'yes': break
            book.reverse(); turned = not turned; words = ''
    finally:
        for p in looks:
            try: p.unlink()
            except OSError: pass
    print('    Making the booklet ...', flush=True)
    try: files = booklet(book, key, lambda n, of: n % 10 == 0 and n < of and print('    %d of %d pages' % (n, of), flush=True)); put(menu, made, files, ui.KEEP, tongue)
    except Fail as e:
        if not menu.is_dir(): raise
        print('    This did not work: %s\n' % e); return
    print('    On the card: %s, %s.\n' % (ui.many(len(book), 'page'), ui.size_of(sum(len(d) for _, d in files))))
