#!/usr/bin/env python3
"""The page of wide tiles (universal/source/tilepage), alone and without the menu: pages of 1, 2, 4, 12, 80 and 1,800 lines, every refresh compared dot by dot, ASan + UBSan."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os, re, subprocess, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as d:
    # The row's scene (draw2d.h) that is carried off while a page comes: whoever waits for it asks 'is it there', in memory that has been somebody else's.
    row = re.search(r'^struct D2Row \{.*?^\};\n', (HERE.parents[1] / 'romsel_dsimenutheme/arm9/source/graphics/draw2d.h').read_text(), re.M | re.S).group(0)
    source = lambda row: '#include <cstdint>\n#include <cstdio>\n#include <cstring>\n#include <initializer_list>\n#include <new>\nusing u32 = uint32_t; using u16 = uint16_t; using s16 = int16_t; using u8 = uint8_t; using s8 = int8_t;\n' + row + '''
alignas(D2Row) static unsigned char memory[sizeof(D2Row)];
int main() {
	for (int fill : {0x01, 0x11, 0xFF, 0x00}) {
		memset(memory, fill, sizeof memory); void *volatile at = memory; const D2Row *const r = new (at) D2Row;
		if (r->there || r->whole || r->n || r->back[0].which >= 0 || r->back[1].which >= 0) { printf("FAILED: in memory full of %#x a row nobody has written down says it is there (%d %d, %d pieces, backs %d %d)\\n", fill, r->there, r->whole, r->n, r->back[0].which, r->back[1].which); return 1; }
	}
	printf("a row nobody has written down says so\\n");
}
'''
    for name, text, good in (('row', row, True), ('row_control', re.sub(r' = (\{\{.*?\}\}|0|false)(?=[,;])', '', row), False)):      # the control: without the values it starts with, it must be found out
        assert good or text != row, 'nothing to take away for the control'
        (Path(d) / (name + '.cpp')).write_text(source(text))
        subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++17', '-O0', '-Wall', '-Wextra', '-Werror', Path(d) / (name + '.cpp'), '-o', Path(d) / name], check=True)
        done = subprocess.run([Path(d) / name], timeout=60, capture_output=True, text=True); print(('' if good else 'control: ') + done.stdout.strip(), flush=True)
        assert (done.returncode == 0) == good, name
    exe = Path(d) / 'tile_page'
    subprocess.run([os.environ.get('CXX', 'c++'), '-std=gnu++20', '-O2', '-g1', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    '-I', HERE / 'tile_page', '-I', HERE.parents[1] / 'universal/include', '-DWIDE_TILES=', '-DTILE_COUNTS=', HERE / 'tile_page/test.cpp', *(HERE.parents[1] / 'universal/source/tilepage' / f for f in ('tileText.cpp', 'tileTextPage.cpp')), '-o', exe], check=True)
    subprocess.run([exe], check=True, timeout=600)      # far less; a page that waits for itself must not hold a machine
    # What a page gets as memory has been somebody else's on the console. Here it is nearly always empty: filled with numbers that read as small tiles in use.
    for byte in (0x11, 0x51, 0x91, 0xD1):
        print(f'memory full of {byte:#x}', flush=True)
        subprocess.run([exe, 'short'], check=True, timeout=600, env={**os.environ, 'ASAN_OPTIONS': f'max_malloc_fill_size=16777216:malloc_fill_byte={byte}'})
