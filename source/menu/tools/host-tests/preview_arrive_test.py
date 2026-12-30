#!/usr/bin/env python3
"""A clip's way in and out: Home's own mixing (PreviewMotion::arrive and layer) against the menu's layer. The second program here plays the second engine with the numbers
clipFade.cpp writes (show(), put()): its scale, its window, two rows of three upside down, its sixteenths. Every dot of every strength must be the same, and
nothing outside the three pictures and the 256 bytes may be touched. Two wrong versions must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
fade = (SRC / 'graphics/clipFade.cpp').read_text()
for line in ('const int scale = 3840 + int(of32) * 8;', 'const int pa = 256 * 4096 / scale, pd = 170 * 4096 / scale, x = 128 * 256 - 128 * pa, y = 64 * 256 - 96 * pd;',
             'constexpr int sourceOf(int r) { return (3 * r + 1) >> 1; }', 'REG_BLDALPHA_SUB = (of32 + 1) / 2 | (16 - (of32 + 1) / 2) << 8;',
             'REG_BG2Y_SUB = Rows * 256 - 1 - y -'):
    assert line in fade, 'the menu\'s layer has changed, this check with it: ' + line
assert re.search(r'if \(entering\) PreviewMotion::arrive\(', (SRC / 'gamePreview.cpp').read_text()), 'Home does not use it'
TEST = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "previewMotion.h"
using u16 = uint16_t;
static u16 blend(u16 top, u16 under, int a, int b) {
    int out = 0x8000;
    for (int s = 0; s < 15; s += 5) { int v = ((top >> s & 31) * a + (under >> s & 31) * b) / 16; out |= (v > 31 ? 31 : v) << s; }
    return out;
}
int main() {
    constexpr int N = 256 * 192, G = 512;
    std::vector<u16> stage(N), clip(N), out(N + 2 * G), layer(256 * 128);
    std::vector<uint8_t> room(256 + 2 * G);
    srand(7);
    for (auto &v : stage) v = rand() | 0x8000;
    for (auto &v : clip) v = rand() | 0x8000;
    for (int r = 0; r < 128; ++r) memcpy(&layer[(127 - r) * 256], &clip[((3 * r + 1) >> 1) * 256], 512);
    long wrong = 0;
    for (int of32 = 0; of32 <= 32; ++of32) {
        for (auto &v : out) v = 0x1234;
        for (auto &v : room) v = 0xA5;
        PreviewMotion::arrive(out.data() + G, stage.data(), clip.data(), of32, room.data() + G);
        for (int i = 0; i < G; ++i) if (out[i] != 0x1234 || out[G + N + i] != 0x1234 || room[i] != 0xA5 || room[G + 256 + i] != 0xA5) { printf("wrote outside at %d\n", of32); return 1; }
        const int scale = 3840 + of32 * 8, pa = 256 * 4096 / scale, pd = 170 * 4096 / scale, bx = 128 * 256 - 128 * pa, y = 64 * 256 - 96 * pd;
        const int left = bx < 0 ? (-bx + pa - 1) / pa : 0, top = y < 0 ? (-y + pd - 1) / pd : 0, by = 128 * 256 - 1 - y;
        for (int sy = 0; sy < 192; ++sy) for (int sx = 0; sx < 256; ++sx) {
            u16 want = stage[sy * 256 + sx];
            const int tx = (bx + sx * pa) >> 8, ty = (by - sy * pd) >> 8;
            if (of32 == 32) want = clip[sy * 256 + sx];              // the frame itself takes its place (clipFadeVBlank, In)
            else if (sx >= left && sx < 256 - left && sy >= top && sy < 192 - top) {
                if (tx < 0 || tx > 255 || ty < 0 || ty > 127) { printf("the layer has no dot at %d %d\n", sx, sy); return 1; }
                want = blend(layer[ty * 256 + tx], want, (of32 + 1) / 2, 16 - (of32 + 1) / 2);
            }
            wrong += out[G + sy * 256 + sx] != want;
        }
    }
    // The way out: the same pictures into Home's sprites (layer), from the 128 rows alone, in three goes, and nowhere else.
    std::vector<uint8_t> index(N), rows(128 * 256); std::vector<u16> colours(256); std::vector<uint32_t> table(256 + 2 * G), blocks(0x18000 / 4 + 2 * G);
    for (auto &v : index) v = rand() >> 4; for (auto &v : colours) v = rand() | 0x8000;
    for (int r = 0; r < 128; ++r) memcpy(&rows[r * 256], &index[((3 * r + 1) >> 1) * 256], 256);
    for (int of32 = 0; of32 <= 32; ++of32) {
        for (auto &v : table) v = 0xA5A5A5A5; for (auto &v : blocks) v = 0x12345678;
        const auto at = [&](int x, int y) { return reinterpret_cast<volatile uint32_t *>(reinterpret_cast<uint8_t *>(blocks.data() + G) + ((y >> 6) * 4 + (x >> 6)) * 0x2000 + (y & 63) * 128); };
        const auto put = [&](int x, int y, const uint32_t *dots) { for (int i = 0; i < 32; ++i) at(x, y)[i] = dots[i]; };
        const auto row = [&](int r) { return static_cast<const uint8_t *>(rows.data() + r * 256); };
        PreviewMotion::layer(stage.data(), row, colours.data(), of32, table.data() + G, 0, 100, put);
        PreviewMotion::layer(stage.data(), row, colours.data(), of32, table.data() + G, 128, 192, put);
        if (at(0, 100)[0] != 0x12345678 || at(192, 127)[31] != 0x12345678) { printf("wrote rows it was not asked for\n"); return 1; }
        PreviewMotion::layer(stage.data(), row, colours.data(), of32, table.data() + G, 100, 128, put);
        for (int i = 0; i < G; ++i) if (table[i] != 0xA5A5A5A5 || table[G + 256 + i] != 0xA5A5A5A5 || blocks[i] != 0x12345678 || blocks[G + 0x18000 / 4 + i] != 0x12345678) { printf("wrote outside at %d\n", of32); return 1; }
        const int scale = 3840 + of32 * 8, pa = 256 * 4096 / scale, pd = 170 * 4096 / scale, bx = 128 * 256 - 128 * pa, y = 64 * 256 - 96 * pd;
        const int left = bx < 0 ? (-bx + pa - 1) / pa : 0, top = y < 0 ? (-y + pd - 1) / pd : 0, by = 128 * 256 - 1 - y;
        for (int sy = 0; sy < 192; ++sy) for (int sx = 0; sx < 256; ++sx) {
            u16 want = stage[sy * 256 + sx];
            const int tx = (bx + sx * pa) >> 8, ty = 127 - ((by - sy * pd) >> 8);
            if (sx >= left && sx < 256 - left && sy >= top && sy < 192 - top) want = blend(colours[rows[ty * 256 + tx]], want, (of32 + 1) / 2, 16 - (of32 + 1) / 2);
            wrong += reinterpret_cast<const volatile u16 *>(at(sx & ~63, sy))[sx & 63] != want;
        }
    }
    printf("%ld dots differ\n", wrong);
    return wrong != 0;
}
'''
cxx = shutil.which('c++') or shutil.which('g++') or sys.exit('no C++ compiler')
def run(header):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        (d / 'previewMotion.h').write_text(header); (d / 't.cpp').write_text(TEST)
        subprocess.run([cxx, '-std=c++17', '-O1', '-fsanitize=address,undefined', '-fno-sanitize=shift', '-I', str(d), '-I', str(SRC), str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
good = (SRC / 'previewMotion.h').read_text()
r = run(good)
print('as it is:', r.stdout.strip() or r.stderr[-300:])
assert r.returncode == 0
for what, a, b in (('one row late', '((3 * ((y0 + y * pd) >> 8) + 1) >> 1) * 256', '((3 * ((y0 + y * pd) >> 8) + 2) >> 1) * 256'), ('thirty-seconds', '(of32 + 1) / 2 * 2;', 'of32;'),
                   ('out: one row late', '(fy + y * pd) >> 8 : 0', '(fy + y * pd + 256) >> 8 : 0'), ('out: a dot of the edge mixed', '(left + 1) & ~1', 'left & ~1'),
                   ('out: thirty-seconds', '(of32 + 1) / 2 * 2, table', 'of32, table')):
    assert good.count(a) == 1, what
    assert run(good.replace(a, b)).returncode != 0, what + ' is not caught'      # a dot differs, or the sanitizer stops it (on a Mac with another code than 1)
    print('caught:', what)
print('preview_arrive_test: PASS')
