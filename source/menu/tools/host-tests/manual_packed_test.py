#!/usr/bin/env python3
"""Packed manual pages (version 3): made with the real packer, read through the reader's own code. Once as files of their own, once one behind the other in a large file
(a booklet a program brings along). Ten faults are put in on purpose and have to be found."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import random, shutil, subprocess, tempfile
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]; SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
def page(w, h, n):
    a = Image.new('RGB', (w, h), (255, 255, 255)); d = ImageDraw.Draw(a)
    for y in range(0, h // 2, 2): d.line((0, y, w // 2, y), fill=(y * 255 // h, 90 + n * 40, 255 - y * 200 // h), width=2)
    for i in range(0, h // 14): d.text((w // 3 + 7 * (i % 5), i * 14), 'The princess of page %d, line %d, small letters' % (n, i), fill=((200, 0, 30), (0, 0, 0), (20, 60, 190))[i % 3])
    for i in range(12): d.ellipse((w * i // 14, h * 3 // 4 - i * 9, w * i // 14 + 70, h * 3 // 4 + 60), fill=(250 - i * 20, i * 20, 120 + i * 9))
    return a
def specks(pack, w, h, source):      # of the white dots, how many of a hundred the reader gets not quite white
    b = subprocess.run([str(pack), 'TEST', '0', '460000', str(w), str(h)], input=source, check=True, capture_output=True).stdout; got = subprocess.run([str(pack), '-u', '0'], input=b, check=True, capture_output=True).stdout
    white = off = 0
    for i in range(0, len(source), 3):
        if min(source[i:i + 3]) >= 251: white += 1; off += min(got[i:i + 3]) < 248
    return 100 * off / white
def tints(pack, grain):                     # even grounds of any colour, some a step beside grey, small letters on them: how many blocks of 8 x 8 do not come back as the one step they are
    w = h = 1024; k = random.Random(7); a = Image.new('RGB', (w, h)); d = ImageDraw.Draw(a)
    for y in range(0, h, 64):
        for x in range(0, w, 128):
            g = k.randrange(256); c = [(231, 247, 255), (184, 184, 196), tuple(k.randrange(256) for _ in range(3)), tuple(min(255, max(0, g + k.choice((-8, 0, 8)))) for _ in range(3))][k.randrange(4)]
            d.rectangle((x, y, x + 127, y + 63), fill=c); d.text((x + 30, y + 26), 'small', fill=(0, 0, 0))
    s = a.tobytes()
    if grain: s = bytes(v & 248 | g & 7 for v, g in zip(s, k.randbytes(w * h * 3)))      # the grain of a scan, inside each step: the reader shows none of it
    b = subprocess.run([str(pack), 'TEST', '0', '460000', str(w), str(h)], input=s, check=True, capture_output=True).stdout; got = subprocess.run([str(pack), '-u', '0'], input=b, check=True, capture_output=True).stdout; even = off = 0
    for y in range(0, h, 8):
        for x in range(0, w, 8):
            rows = [((y + i) * w + x) * 3 for i in range(8)]; one = bytes(v & 248 for v in s[rows[0]:rows[0] + 3])
            if all(bytes(v & 248 for v in s[q:q + 24]) == one * 8 for q in rows): even += 1; want = bytes(v | v >> 5 for v in one) * 8; off += any(got[q:q + 24] != want for q in rows)
    return even, off
def main():
    with tempfile.TemporaryDirectory(prefix='manual-packed-') as t:
        t = Path(t); cc = ['clang++', '-std=c++17']; subprocess.run(cc + ['-O2', '-I', str(SRC), str(ROOT / 'tools/manual-assets/pack.cpp'), '-o', str(t / 'pack')], check=True, capture_output=True); names = []
        for n, (w, h) in enumerate(((1024, 1024), (725, 800), (400, 300))):
            f = t / ('p%d' % n); names.append(str(f)); b = subprocess.run([str(t / 'pack'), 'TEST', str(n), '460000', str(w), str(h)], input=page(w, h, n).tobytes(), check=True, capture_output=True).stdout; Path(str(f) + '.page').write_bytes(b)
            for l in range(4): Path('%s.%d' % (f, l)).write_bytes(subprocess.run([str(t / 'pack'), '-u', str(l)], input=b, check=True, capture_output=True).stdout)
        # The same pages in one file, none of them at an even place, each with some room left over and another right behind it, as the maker's tool lays them; last a page of the second one's number and size, with another picture.
        twin = subprocess.run([str(t / 'pack'), 'TEST', '1', '460000', '725', '800'], input=page(725, 800, 5).tobytes(), check=True, capture_output=True).stdout; big = t / 'all'; whole = b'\x11' * 4097
        for f, b in [(f, Path(f + '.page').read_bytes()) for f in names] + [(str(big) + '.twin', twin)]: n = len(b) // 32 * 32 + 32; Path(f + '.at').write_text('%d %d' % (len(whole), n)); whole += b.ljust(n, b'\x22')
        big.write_bytes(whole + b'\x33' * 777); assert all(int(Path(f + '.at').read_text().split()[0]) % 2 for f in names)
        # The page drawn here is busier than a real one (letters over stripes and circles): 3.6 and 10.0 of 100; four real pages gave 0.7 to 1.7 and 5.7 to 9.6.
        packer = (ROOT / 'tools/manual-assets/pack.cpp').read_text(); a = 'constexpr float Over = 16;'; assert packer.count(a) == 1; (t / 'plain.cpp').write_text(packer.replace(a, 'constexpr float Over = 0;'))
        subprocess.run(cc + ['-O2', '-I', str(SRC), str(t / 'plain.cpp'), '-o', str(t / 'plain')], check=True, capture_output=True); dots = page(725, 800, 1).tobytes(); clean, dirty = specks(t / 'pack', 725, 800, dots), specks(t / 'plain', 725, 800, dots)
        assert clean < 5 and dirty > clean * 2, 'white around letters: %.1f of 100 dots off, without the aiming %.1f' % (clean, dirty); print('PASS white stays white: %.1f of 100 dots off, without the aiming %.1f' % (clean, dirty), flush=True)
        a = 'constexpr float Off = 3;'; assert packer.count(a) == 1; (t / 'edge.cpp').write_text(packer.replace(a, 'constexpr float Off = 0;')); c = 't.colour = fabsf(m) > 64 * 1.9f;'; assert packer.count(c) == 1; (t / 'grey.cpp').write_text(packer.replace(c, ''))
        c = 'e[k] = i == 31 ? max(q[k], 252.f) + Over : !i ? min(q[k], 3.f) - Over :'; assert packer.count(c) == 1; (t / 'last.cpp').write_text(packer.replace(c, 'e[k] = q[k] >= 251 ? q[k] + Over : q[k] <= 4 ? q[k] - Over :'))
        for n in ('edge', 'grey', 'last'): subprocess.run(cc + ['-O2', '-I', str(SRC), str(t / (n + '.cpp')), '-o', str(t / n)], check=True, capture_output=True)
        (even, off), (more, wrong), (_, edge), (_, grey), (_, last) = tints(t / 'pack', False), tints(t / 'pack', True), tints(t / 'edge', False), tints(t / 'grey', False), tints(t / 'last', True); even += more; off += wrong; assert even > 20000 and not off and edge > 500 and grey > 50 and last > 50, (even, off, edge, grey, last); print('PASS even grounds stay even: %d of %d blocks off; aimed at the edge of a step %d, near grey taken for grey %d, only a part of the last step taken for white %d' % (off, even, edge, grey, last), flush=True)
        for name, file, a, b in (('as it is', None, '', ''), ('another page taken for this one', 'manualPaper.h', ' || p.page != packed->page', ''), ('a tile somebody else has read to its end', 'manualPaper.h', ' || p.at.row * 512 != partGot', ''), ('a packed piece keeps its colours under a filter', 'manualPaper.h', 'ManualTiles::seen(to, n, filter);', 'if (!unpacks) ManualTiles::seen(to, n, filter);'), ('the wrong tile of a row', 'manualPacked.h', 'place[n] - place[first]', 'place[first] - place[first]'),
                                 ('the place in the large file forgotten', 'manualPacked.h', 'long(in.from + place[n])', 'long(place[n])'), ('two booklets taken for one', 'manualPacked.h', ' || in.from != i.from', ''), ('read past the page into the next', 'manualPacked.h', 'if (in.bytes && place[tiles] > in.bytes) return false;', ''),
                                 ('a place past the file', 'manualTiles.h', 'in.from>uint32_t(all)||', ''), ('a page with room behind it refused', 'manualTiles.h', 'in.bytes<mine', 'in.bytes!=mine'), ('a place shorter than its page taken', 'manualTiles.h', 'in.bytes<mine||', '')):
            d = t / name.replace(' ', '-'); (d / 'romsel_dsimenutheme/arm9').mkdir(parents=True); shutil.copytree(SRC, d / 'romsel_dsimenutheme/arm9/source', ignore=lambda p, n: [x for x in n if not (x.startswith('manual') or x == 'gameCoverView.h')])
            (d / 'tools/host-tests').mkdir(parents=True); shutil.copy(ROOT / 'tools/host-tests/manual_packed_test.cpp', d / 'tools/host-tests')
            if file: p = d / 'romsel_dsimenutheme/arm9/source' / file; s = p.read_text(); assert s.count(a) == 1, name; p.write_text(s.replace(a, b))
            subprocess.run(cc + ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', str(d / 'tools/host-tests/manual_packed_test.cpp'), '-o', str(d / 'check')], check=True, capture_output=True, text=True)
            r = subprocess.run([str(d / 'check')] + names, capture_output=True, text=True)
            if not r.returncode: print(r.stdout, end=''); r = subprocess.run([str(d / 'check'), '-in', str(big)] + names, capture_output=True, text=True)
            if not file: assert r.returncode == 0, (r.stdout + r.stderr)[-1500:]; print(r.stdout, end='', flush=True)
            else: assert r.returncode, name; print('PASS fault found: ' + name, flush=True)
if __name__ == '__main__': main()
