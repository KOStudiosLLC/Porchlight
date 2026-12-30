#!/usr/bin/env python3
"""The letters printed on a drawn box, as one file the console reads a letter at a time:
    make_letters.py <RocknRollOne-Regular.ttf> <letters.bin>
Head, 16 bytes: "BLET", u16 version, u16 letters, u8 em (28), u8 width (32), u8 height (38), u8 ascent, 4 x 0.
256 x u16: where the letters of each high byte of the code begin; then per letter u16 code, u8 advance in quarters of a pixel, u8 0;
then per letter 32 x 38 pixels of two bits, the first in the top bits. Column 2 is the pen, the baseline is row `ascent`.
Greek and Cyrillic stand in full Japanese cells in this face; here each takes its own width, two pixels free on either side.
Accented letters it lacks (Greek, Polish, Czech, Turkish and so on) are put together from the letter and the accent, and those of the
Ukrainian and Serbian alphabets that look like a Latin one are that one. A letter still missing comes from the menu's own font.
Which letters: Latin, Greek, Cyrillic, kana, signs and the first level of JIS kanji, as far as the face has them.
RocknRoll One: SIL Open Font License 1.1, its text goes beside the file."""
import struct, sys, unicodedata
from PIL import Image, ImageChops, ImageDraw, ImageFont
EM, W, H, BASE = 28, 32, 38, 30
SAME = dict(zip(map(ord, 'ІіЇїЅѕЈј'), 'IiÏïSsJj'))
BELOW = '\u0327\u0328\u0326'

def cmap(path):
    d = open(path, 'rb').read(); n = struct.unpack_from('>H', d, 4)[0]
    at = next(struct.unpack_from('>I', d, 12 + 16 * i + 8)[0] for i in range(n) if d[12 + 16 * i:16 + 16 * i] == b'cmap'); out = set()
    for i in range(struct.unpack_from('>H', d, at + 2)[0]):
        t = at + struct.unpack_from('>I', d, at + 4 + 8 * i + 4)[0]
        if struct.unpack_from('>H', d, t)[0] != 4: continue
        c = struct.unpack_from('>H', d, t + 6)[0] // 2; end, start, delta, ro = (struct.unpack_from(f'>{c}H', d, t + 14 + k) for k in (0, 2 * c + 2, 4 * c + 2, 6 * c + 2))
        for k in range(c):
            for u in range(start[k], min(end[k], 0xFFFE) + 1):
                g = (u + delta[k]) & 0xFFFF if not ro[k] else struct.unpack_from('>H', d, t + 14 + 6 * c + 2 + 2 * k + ro[k] + 2 * (u - start[k]))[0]
                if g: out.add(u)
    return out

def wanted(u):
    if u < 0x20 or 0x7F <= u < 0xA0: return False
    if u < 0x530 or 0x2010 <= u < 0x2700 or 0x3000 <= u < 0x3100 or 0xFF00 <= u < 0xFFF0: return True
    try: return 0x30 <= chr(u).encode('euc_jp')[0] - 0x80 <= 0x4F     # JIS X 0208, rows 16-47
    except (UnicodeEncodeError, ValueError): return False

def parts(u, have):
    """the letter and the accent to put on it, or None"""
    d = unicodedata.normalize('NFD', chr(u))
    if u in have or not (0xC0 <= u < 0x250 or 0x370 <= u < 0x530) or len(d) != 2 or d[0] == 'j' or not {ord(d[0]), ord(d[1])} <= have: return None
    return ('ı' if d[0] == 'i' and d[1] not in BELOW else d[0]), d[1]

def draw(c, font):
    """a letter with its pen at 6, its baseline at 4 + BASE; and its width"""
    im = Image.new('L', (W + 8, H + 8), 0); ImageDraw.Draw(im).text((6, 4 + BASE), c, font=font, fill=255, anchor='ls'); return im, font.getlength(c)

def put_together(base, mark, font):
    beside = mark == '\u030C' and base in 'dtlL'                                   # these have an apostrophe for it
    if beside: mark = '\u02BC'
    im, wide = draw(base, font); x0, y0, x1, _ = im.getbbox(); big = Image.new('L', (W * 3, H * 3), 0); ImageDraw.Draw(big).text((W, H * 2), mark, font=font, fill=255, anchor='ls'); box = big.getbbox(); m = big.crop(box)
    if base in 'ΑΕΗΙΟΥΩ' and mark == '\u0301':                                    # a Greek capital's stands before it
        im = ImageChops.offset(im, 4, 0); im.paste(m, (max(0, x0 + 3 - m.width), y0 - 1), m); return im, wide + 4
    x = x1 - m.width if mark == '\u0328' else (x0 + x1 - m.width) // 2; y = 4 + BASE + box[1] - H * 2 if mark in BELOW else max(4, y0 - 2 - m.height)
    if beside: x = x1 + (base != 't') - 1; y = y0
    on = Image.new('L', im.size, 0); on.paste(m, (x, y)); return ImageChops.lighter(im, on), max(wide, x + m.width - 5)

def main():
    font = ImageFont.truetype(sys.argv[1], EM); have = cmap(sys.argv[1]); codes = sorted(u for u in have | {u for u in range(0xC0, 0x530) if parts(u, have) or u in SAME} if wanted(u)); table = bytearray(); pictures = bytearray(); cut = []
    for u in codes:
        c = SAME.get(u) if u not in have and u in SAME else chr(u); two = parts(u, have) if c == chr(u) else None; im, wide = put_together(*two, font) if two else draw(c, font)
        box = im.getbbox()
        if box and (box[0] < 4 or box[1] < 4 or box[2] > W + 4 or box[3] > H + 4): cut.append(c)
        left = 4
        if box and 0x370 <= u < 0x530: left = box[0] - 4; wide = box[2] - box[0] + 4
        p = im.crop((left, 4, W + left, H + 4)).tobytes(); table += struct.pack('<HBB', u, min(255, round(wide * 4)), 0)
        q = [min(3, (v * 3 + 127) // 255) for v in p]; pictures += bytes(q[i] << 6 | q[i + 1] << 4 | q[i + 2] << 2 | q[i + 3] for i in range(0, W * H, 4))
    first = [sum(u >> 8 < h for u in codes) for h in range(256)]
    data = struct.pack('<4sHH4B4x', b'BLET', 1, len(codes), EM, W, H, BASE) + struct.pack('<256H', *first) + table + pictures
    open(sys.argv[2], 'wb').write(data); print(len(codes), 'letters,', len(data), 'bytes; ascent, descent', font.getmetrics(), '; a little cut:', ''.join(cut)[:80], len(cut))
if __name__ == '__main__': main()
