#!/usr/bin/env python3
"""Generate navArabicMarks.h: two Arabic combining-mark glyphs (U+0651 SHADDA,
U+064D KASRATAN) as packed 2bpp supplement bitmaps, placed from MEASURED ink
bounds of the shipped NFTR base forms.

Provenance (pinned, OFL-1.1):
  Noto Sans Arabic 2.013, NotoSansArabic-Regular.ttf
  https://github.com/notofonts/arabic/releases/tag/NotoSansArabic-v2.013
  sha256 bdff3e5659d67e67def05b33f749683b9376ae819d65d3dd62ac4640b3aaef48
  OFL.txt sha256 a7a5a25eb188bf1cd96982030d53e23c33485c69b1044a562254226857ee13af
  upstream archive NotoSansArabic-v2.013.zip
  sha256 1301aceaea84c501cf2e6dcfb3182e2328c8eae5725817fcb239672bda7154f1

Deterministic: no timestamps; rerun must reproduce the header byte-for-byte.
Run with the venv interpreter (Pillow): see tools/arabic-marks/README.md.
"""
import hashlib
import json
import struct
import sys
from pathlib import Path
from PIL import Image, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent                      # repo root
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
OUT_HEADER = SRC / 'graphics/navArabicMarks.h'
TTF = HERE / 'NotoSansArabic-Regular.ttf'
OFL = HERE / 'OFL.txt'
FACES = [
    ('small', ROOT / '7zfile/_nds/TWiLightMenu/extras/fonts/Default/small.nftr'),
    ('large', ROOT / '7zfile/_nds/TWiLightMenu/extras/fonts/Default/large.nftr'),
    ('compact', ROOT / 'romsel_dsimenutheme/nitrofiles/graphics/font/ds.nftr'),
]
# mark -> bases it must attach to (the only catalog uses are these clusters)
MARKS = {
    0x0651: (0xFEFB, 0xFEFC),   # shadda over lam-alef (isolated, final)
    0x064D: (0x0631, 0xFEAE),   # kasratan under reh (isolated, final)
}
SHADDA, KASRATAN = 0x0651, 0x064D
TTF_SHA = 'bdff3e5659d67e67def05b33f749683b9376ae819d65d3dd62ac4640b3aaef48'
OFL_SHA = 'a7a5a25eb188bf1cd96982030d53e23c33485c69b1044a562254226857ee13af'
ZIP_SHA = '1301aceaea84c501cf2e6dcfb3182e2328c8eae5725817fcb239672bda7154f1'


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def parse_nftr(path):
    """Mirror FontGraphic's constructor exactly: tiles, widths, codepoint map."""
    d = Path(path).read_bytes()
    fileSize = len(d)
    tileOffsetByte = d[0x14]
    pos = 0x15 + tileOffsetByte - 1
    chunkSize = struct.unpack_from('<I', d, pos)[0]
    tileW, tileH = d[pos + 4], d[pos + 5]
    tileSize = struct.unpack_from('<H', d, pos + 6)[0]
    tileAmount = (chunkSize - 0x10) // tileSize
    tilesAt = pos + 8 + 4
    tiles = d[tilesAt:tilesAt + tileSize * tileAmount]
    locHDWC = struct.unpack_from('<I', d, 0x24)[0]
    # FontGraphic seeks absolutely to locHDWC-4, reads four bytes, skips eight.
    # Triple layout per glyph: [0]=left bearing, [1]=right bearing, [2]=advance.
    widthsAt = locHDWC + 8
    widths = d[widthsAt:widthsAt + 3 * tileAmount]
    if len(tiles) != tileSize * tileAmount or len(widths) != 3 * tileAmount:
        raise ValueError(f'truncated NFTR glyph data: {path}')
    fontMap = {}
    # The PAMC chain head is the u32 at 0x28 (the constructor's next read).
    locPAMC = struct.unpack_from('<I', d, 0x28)[0]
    seen = set()
    while locPAMC and locPAMC < fileSize:
        if locPAMC in seen:
            raise ValueError(f'cyclic NFTR map chain: {path}')
        seen.add(locPAMC)
        firstChar, lastChar = struct.unpack_from('<HH', d, locPAMC)
        mapType = struct.unpack_from('<I', d, locPAMC + 4)[0]
        nxt = struct.unpack_from('<I', d, locPAMC + 8)[0]
        p = locPAMC + 12
        if mapType == 0:
            firstTile = struct.unpack_from('<H', d, p)[0]
            for c in range(firstChar, lastChar + 1):
                if firstTile + (c - firstChar) < tileAmount:
                    fontMap[firstTile + (c - firstChar)] = c
        elif mapType == 1:
            for i in range(firstChar, lastChar + 1):
                tile = struct.unpack_from('<H', d, p)[0]; p += 2
                if tile < tileAmount:
                    fontMap[tile] = i
        elif mapType == 2:
            groups = struct.unpack_from('<H', d, p)[0]; p += 2
            for _ in range(groups):
                ch, tn = struct.unpack_from('<HH', d, p); p += 4
                if tn < tileAmount:
                    fontMap[tn] = ch
        else:
            raise ValueError(f'unknown NFTR map type {mapType}: {path}')
        locPAMC = nxt
    # Constructor writes tile -> character; invert only after every map block.
    byChar = {}
    for tileIdx, ch in fontMap.items():
        byChar.setdefault(ch, tileIdx)
    for mark, bases in MARKS.items():
        for base in bases:
            idx = byChar.get(base)
            if idx is not None and not 0 <= idx < tileAmount:
                raise ValueError(f'U+{base:04X} for U+{mark:04X} maps outside {tileAmount} tiles')
    return dict(tileW=tileW, tileH=tileH, tileSize=tileSize, amount=tileAmount,
                tiles=tiles, widths=widths, byChar=byChar)


def level(t, w, x, y):
    n = y * w + x
    return (t[n >> 2] >> ((3 - (n & 3)) * 2)) & 3


def ink_bounds(face, codepoint):
    idx = face['byChar'].get(codepoint)
    if idx is None:
        return None
    t = face['tiles'][idx * face['tileSize']:(idx + 1) * face['tileSize']]
    w, h = face['tileW'], face['tileH']
    top = bottom = left = right = None
    for y in range(h):
        for x in range(w):
            if level(t, w, x, y):
                if top is None: top = y
                bottom = y
                if left is None or x < left: left = x
                if right is None or x > right: right = x
    adv = face['widths'][idx * 3 + 2]
    bearing = face['widths'][idx * 3]
    if top is None:
        return dict(idx=idx, adv=adv, bearing=bearing, empty=True)
    return dict(idx=idx, adv=adv, bearing=bearing, top=top, bottom=bottom,
                left=left, right=right, empty=False)


def render_mark(ch, px):
    """Ink bitmap of the mark from the licensed source, quantized 2bpp."""
    f = ImageFont.truetype(str(TTF), px)
    ox, oy = 32, 32
    img = Image.new('L', (64, 64), 0)
    from PIL import ImageDraw
    ImageDraw.Draw(img).text((ox, oy), ch, font=f, fill=255, anchor='ls')
    bb = img.getbbox()
    if not bb:
        raise SystemExit(f'mark {ch:04X} rendered empty at {px}px')
    crop = img.crop(bb)
    w, h = crop.size
    pxs = list(crop.getdata())
    lv = []
    for a in pxs:
        lv.append(3 if a * 3 >= 255 * 2 else (2 if a * 3 >= 255 else (1 if a > 0 else 0)))
    return dict(w=w, h=h, levels=lv)


def pack(levels, w, h):
    padded_w = (w + 3) // 4 * 4
    out = bytearray()
    for y in range(h):
        for xb in range(padded_w // 4):
            b = 0
            for i in range(4):
                x = xb * 4 + i
                v = levels[y * w + x] if x < w else 0
                b = (b << 2) | v
            out.append(b)
    return bytes(out), padded_w


def main():
    for p, want in [(TTF, TTF_SHA), (OFL, OFL_SHA)]:
        got = sha(p)
        if got != want:
            raise SystemExit(f'provenance hash mismatch for {p}: {got}')
    faces, manifest_faces = [], []
    for name, path in FACES:
        face = parse_nftr(path)
        cellH = face['tileH']
        entries = []
        for mark, bases in MARKS.items():
            for base in bases:
                ib = ink_bounds(face, base)
                if ib is None or ib.get('empty'):
                    continue    # face carries no such base; Arabic never renders there
                rm = render_mark(chr(mark), cellH)
                if rm['w'] > ib['adv'] + 2:
                    raise SystemExit(f'{mark:04X} wider than base {base:04X} box on {name}')
                if mark == SHADDA:
                    top = ib['top'] - 1 - rm['h']          # one clear row above ink
                else:
                    top = ib['bottom'] + 2                 # one clear row below ink
                left = ib['left'] + (ib['right'] - ib['left'] + 1 - rm['w']) // 2
                blob, _ = pack(rm['levels'], rm['w'], rm['h'])
                entries.append(dict(mark=mark, base=base, top=top, left=left,
                                    w=rm['w'], h=rm['h'], bytes=list(blob)))
        if not entries:
            manifest_faces.append(dict(face=name, cellHeight=cellH, marks=[]))
            continue
        above = max(0, -min(e['top'] for e in entries))
        below = max(0, max(e['top'] + e['h'] - 1 for e in entries) - (cellH - 1))
        faces.append(dict(name=name, cellH=cellH, above=above, below=below, entries=entries))
        manifest_faces.append(dict(face=name, cellHeight=cellH, extraAbove=above,
                                   extraBelow=below,
                                   marks=[dict(mark=f"U+{e['mark']:04X}", base=f"U+{e['base']:04X}",
                                               top=e['top'], left=e['left'], w=e['w'], h=e['h'])
                                          for e in entries]))

    # Cross-check the two shipped faces against the frozen probe log.
    for f in faces:
        if f['name'] == 'small':
            assert f['above'] == 2 and f['below'] == 5, f'small geometry drifted: {f["above"]}/{f["below"]}'
        if f['name'] == 'large':
            assert f['above'] == 2 and f['below'] == 6, f'large geometry drifted: {f["above"]}/{f["below"]}'

    lines = []
    a = lines.append
    a('// GENERATED by tools/arabic-marks/gen_arabic_marks.py — DO NOT EDIT.')
    a('//')
    a('// Two Arabic combining marks (U+0651 SHADDA, U+064D KASRATAN) as packed')
    a('// 2bpp supplement bitmaps for the NFTR renderer, placed from measured ink')
    a('// bounds of the shipped base forms (lam-alef FEFB/FEFC, reh 0631/FEAE).')
    a('//')
    a('// Derived from Noto Sans Arabic 2.013 (NotoSansArabic-Regular.ttf,')
    a('// sha256 ' + TTF_SHA + '), copyright Google, licensed under the SIL')
    a('// Open Font License 1.1 (full text in tools/arabic-marks/OFL.txt, sha256')
    a('// ' + OFL_SHA + '). Upstream release archive sha256 ' + ZIP_SHA + '.')
    a('// This is a bitmap supplement, not a drop-in NFTR font; the base font and')
    a('// catalog text are unchanged. No OFL Reserved Font Name is used.')
    a('#pragma once')
    a('#include <nds.h>')
    a('')
    a('struct NavArabicMarkGlyph {')
    a('\tu16 mark; u16 base;   // combining mark and the logical base it attaches to')
    a('\ts16 top; s16 left;    // mark box, rows/columns relative to the base CELL top-left')
    a('\tu8 w, h;              // mark ink box in pixels at this face size')
    a('\tconst u8 *ink;        // packed 2bpp, rows padded to a 4-pixel multiple')
    a('};')
    a('struct NavArabicFaceMarks {')
    a('\tu8 cellHeight, extraAbove, extraBelow, count;')
    a('\tconst NavArabicMarkGlyph *glyphs;')
    a('};')
    a('')
    for i, f in enumerate(faces):
        for j, e in enumerate(f['entries']):
            a(f'static const u8 navArabicMarkInk{i}_{j}[] = {{' +
              ','.join(str(b) for b in e['bytes']) + '};')
        a(f'static const NavArabicMarkGlyph navArabicMarkGlyphs{i}[] = {{')
        for j, e in enumerate(f['entries']):
            a(f"\t{{0x{e['mark']:04X}, 0x{e['base']:04X}, {e['top']}, {e['left']}, "
              f"{e['w']}, {e['h']}, navArabicMarkInk{i}_{j}}},")
        a('};')
        a(f'static const NavArabicFaceMarks navArabicFaceMarks{i} = '
          f'{{{f["cellH"]}, {f["above"]}, {f["below"]}, {len(f["entries"])}, '
          f'navArabicMarkGlyphs{i}}};')
    a('static const NavArabicFaceMarks *const navArabicFaceMarksTable[] = {')
    for i in range(len(faces)):
        a(f'\t&navArabicFaceMarks{i},')
    a('};')
    a('inline const NavArabicFaceMarks *navArabicMarksForFace(int cellHeight) {')
    a('\tfor (unsigned i = 0; i < (sizeof(navArabicFaceMarksTable) / sizeof(*navArabicFaceMarksTable)); ++i)')
    a('\t\tif (navArabicFaceMarksTable[i]->cellHeight == cellHeight) return navArabicFaceMarksTable[i];')
    a('\treturn nullptr;')
    a('}')
    a('inline const NavArabicMarkGlyph *navArabicMarkFor(const NavArabicFaceMarks *face, u16 mark, u16 base) {')
    a('\tif (!face) return nullptr;')
    a('\tfor (u8 i = 0; i < face->count; ++i)')
    a('\t\tif (face->glyphs[i].mark == mark && face->glyphs[i].base == base) return &face->glyphs[i];')
    a('\treturn nullptr;')
    a('}')
    OUT_HEADER.write_text('\n'.join(lines) + '\n')

    manifest = dict(
        source='https://github.com/notofonts/arabic/releases/tag/NotoSansArabic-v2.013',
        license='OFL-1.1',
        files={'NotoSansArabic-Regular.ttf': TTF_SHA, 'OFL.txt': OFL_SHA,
               'NotoSansArabic-v2.013.zip': ZIP_SHA},
        faces=manifest_faces)
    (HERE / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print('wrote', OUT_HEADER)
    for mf in manifest_faces:
        print(mf)


if __name__ == '__main__':
    if sha(TTF) != TTF_SHA:
        raise SystemExit('vendored TTF hash mismatch')
    main()
