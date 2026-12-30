#!/usr/bin/env python3
"""Render guest hello's entry motion on the host, for design review.

    preview_hello_scene.py --out DIR [--picture GAME.png] [--banner GAME.banner] [--devkitarm PATH]

Compiles romsel_dsimenutheme/arm9/source/homeGuest/hello/helloScene.cpp (the
code guest hello draws with) for the host and renders, frame by frame:

  frame +1   the paused game dimmed by the supervisor (MASTER_BRIGHT down 6/16);
             shown only with --picture
  +2 ...     the guest's motion frames, then the resting card

for each content the card can have: the game's picture (what ABI 2.1's
boot->gameFrame gives; --picture is a 256x192 capture of the top screen before
the dim) with the banner icon as a badge; the banner alone (the identity card;
--banner is the game's 0x840-byte NDS banner); and neither (the paused panel). Writes each
frame as PNG (DIR/<variant>/NNN.png), a contact sheet, and animated GIFs at
1x speed and 1/4 speed, each at 1x and 3x size. The pixels are the guest's
own (same code, same integer math); the colour expansion is melonDS's.
"""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
HELLO = ROOT / 'romsel_dsimenutheme' / 'arm9' / 'source' / 'homeGuest' / 'hello'
W, H = 256, 192

DRIVER = r'''
#include "helloScene.h"
#include <cstdio>
#include <vector>
using namespace helloScene;
static bool readAll(const char *p, void *buf, size_t n) {
	FILE *f = std::fopen(p, "rb"); if (!f) return false;
	size_t got = std::fread(buf, 1, n, f); std::fclose(f); return got == n;
}
int main(int argc, char **argv) {
	if (argc != 5) return 2;
	static uint8_t fontBytes[2048], banner[0x840];
	static uint16_t pic[kW * kH];
	if (!readAll(argv[1], fontBytes, sizeof(fontBytes))) return 3;
	bool havePic = argv[2][0] != '-', haveBanner = argv[3][0] != '-';
	if (havePic && !readAll(argv[2], pic, sizeof(pic))) return 4;
	if (haveBanner && !readAll(argv[3], banner, sizeof(banner))) return 6;
	font = fontBytes;
	Content content{havePic ? pic : nullptr, haveBanner ? banner : nullptr};
	FILE *out = std::fopen(argv[4], "wb"); if (!out) return 5;
	std::vector<uint16_t> fb(kW * kH);
	const uint16_t wait = rgb(26, 20, 4), ok = rgb(6, 24, 8);
	for (int f = 0; f <= kMotionFrames; f++) {
		// hello's own text: the heap check passes behind motion frame 1
		Layout l{"GUEST HELLO", "ABI 2.0  SESSION 1", f < 2 ? "HEAP: CHECKING" : "HEAP: 2 REGIONS, FAIL-SOFT",
			f < 2 ? wait : ok, "IRQS: CHECKING", wait, "A: BACK TO THE GAME"};
		if (f < kMotionFrames) drawMotion(fb.data(), f, content, l);
		else drawRest(fb.data(), content, l, 0);
		std::fwrite(fb.data(), 2, fb.size(), out);
	}
	std::fclose(out);
	return 0;
}
'''


def tool(dka, name):
    p = Path(dka) / 'bin' / ('arm-none-eabi-' + name)
    if not p.is_file():
        sys.exit('preview: FAIL %s not found' % p)
    return str(p)


def expand(c5):
    c6 = 2 * c5
    return c6 * 4 + (c6 >> 4)


def to_rgb(frame16):
    img = Image.new('RGB', (W, H))
    px = img.load()
    for i, v in enumerate(frame16):
        px[i % W, i // W] = (expand(v & 31), expand((v >> 5) & 31), expand((v >> 10) & 31))
    return img


def hw_dim(img, factor=6):
    """MASTER_BRIGHT down: what the supervisor's dim shows on frame +1."""
    return img.point(lambda v: v - (v * factor) // 16)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', required=True)
    ap.add_argument('--picture', help='256x192 capture of the top screen (the game before the dim)')
    ap.add_argument('--banner', help="the game's NDS banner (0x840 bytes from the header's banner offset)")
    ap.add_argument('--devkitarm', default=os.environ.get('DEVKITARM', '/opt/devkitpro/devkitARM'))
    a = ap.parse_args()
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    cxx = shutil.which('c++') or shutil.which('clang++') or shutil.which('g++')
    if not cxx:
        sys.exit('preview: FAIL no host C++ compiler')
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        # libnds' console font, the bytes guest hello links (default_font.bin.o)
        subprocess.run([tool(a.devkitarm, 'ar'), 'x', str(Path(a.devkitarm).parent / 'libnds' / 'lib' / 'libnds9.a'),
                        'default_font.bin.o'], cwd=tmp, check=True)
        subprocess.run([tool(a.devkitarm, 'objcopy'), '-O', 'binary', '-j', '.rodata.default_font_bin',
                        'default_font.bin.o', 'font.bin'], cwd=tmp, check=True)
        (tmp / 'driver.cpp').write_text(DRIVER)
        subprocess.run([cxx, '-std=c++17', '-O2', '-Wall', '-Werror', '-I', str(HELLO), str(HELLO / 'helloScene.cpp'),
                        str(tmp / 'driver.cpp'), '-o', str(tmp / 'driver')], check=True)
        game = None
        ban = str(Path(a.banner).resolve()) if a.banner else '-'
        variants = [('panel', '-', '-')]
        if a.banner:
            variants.insert(0, ('identity', '-', ban))
        if a.picture:
            game = Image.open(a.picture).convert('RGB')
            if game.size != (W, H):
                sys.exit('preview: FAIL --picture is %dx%d, want 256x192' % game.size)
            raw = bytearray()
            for y in range(H):
                for x in range(W):
                    r, g, b = game.getpixel((x, y))
                    raw += struct.pack('<H', (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000)
            (tmp / 'pic.raw').write_bytes(bytes(raw))
            variants.insert(0, ('gameframe', str(tmp / 'pic.raw'), ban))
        sheets = []
        for name, pic, bn in variants:
            r = subprocess.run([str(tmp / 'driver'), str(tmp / 'font.bin'), pic, bn, str(tmp / (name + '.raw'))])
            if r.returncode:
                sys.exit('preview: FAIL the driver exited %d' % r.returncode)
            data = (tmp / (name + '.raw')).read_bytes()
            n = len(data) // (W * H * 2)
            frames = [to_rgb(struct.unpack_from('<%dH' % (W * H), data, k * W * H * 2)) for k in range(n)]
            labels = ['+%d' % (k + 2) for k in range(n)]
            if game is not None:
                frames.insert(0, hw_dim(game))
                labels.insert(0, '+1 dim')
                frames.insert(0, game)
                labels.insert(0, 'press')
            d = out / name
            d.mkdir(exist_ok=True)
            for k, im in enumerate(frames):
                im.save(d / ('%03d.png' % k))
            hold = [frames[-1]] * 30   # the resting card, half a second
            for speed, ms in (('1x', 17), ('quarter', 67)):
                for scale in (1, 3):
                    seq = [im.resize((W * scale, H * scale), Image.NEAREST) for im in frames + hold]
                    seq[0].save(out / ('%s-%s-%dx.gif' % (name, speed, scale)), save_all=True,
                                append_images=seq[1:], duration=ms, loop=0)
            cols = 6
            rows = (len(frames) + cols - 1) // cols
            sheet = Image.new('RGB', (cols * (W + 6), rows * (H + 20)), (40, 40, 40))
            dr = ImageDraw.Draw(sheet)
            for k, im in enumerate(frames):
                x, y = (k % cols) * (W + 6), (k // cols) * (H + 20)
                sheet.paste(im, (x + 3, y + 17))
                dr.text((x + 5, y + 3), '%s  %s' % (name, labels[k]), fill=(255, 255, 0))
            sheet.save(out / ('%s-sheet.png' % name))
            sheets.append(out / ('%s-sheet.png' % name))
            print('preview: %s: %d frames -> %s' % (name, len(frames), d))
    for s in sheets:
        print('preview: sheet %s' % s)
    return 0


if __name__ == '__main__':
    sys.exit(main())
