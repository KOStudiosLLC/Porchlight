#!/usr/bin/env python3
"""NFTR character maps: FontGraphic's table reads (fontMapRead.h, one fread per
table) build exactly the tile -> character table the per-character reads they
replaced built, on the host.

The per-character version read a type-1 map with one 2-byte fread per
character and a type-2 map with two per group: thousands of freads for a large
font, each through the C library's stream lock (most of FontGraphic's share of
the menu's start-up; home-stage3 STATUS, the sampling profiler). The new one
reads each table whole.

Compiles romsel_dsimenutheme/arm9/source/graphics/fontMapRead.h beside the
previous loop (below, as it was in FontGraphic.cpp at FONT_BASE) and runs both
on every .nftr in the repository (the menus' own fonts and the SD card's
Default fonts, CJK included), with the table pre-filled so untouched entries
compare too. Negative controls: three mutants must each be caught.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
HEADER = ROOT / 'romsel_dsimenutheme' / 'arm9' / 'source' / 'graphics' / 'fontMapRead.h'

HARNESS = r'''
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "fontMapRead.h"
typedef uint16_t u16; typedef uint32_t u32;

// FontGraphic.cpp's map loop before the table reads (reference; unchanged).
static void oldReadMaps(FILE *file, u32 fileSize, u16 *fontMap, int tileAmount) {
	fseek(file, 0x28, SEEK_SET);
	u32 locPAMC, mapType;
	fread(&locPAMC, 4, 1, file);
	while (locPAMC && locPAMC < fileSize) {
		u16 firstChar, lastChar;
		fseek(file, locPAMC, SEEK_SET);
		fread(&firstChar, 2, 1, file);
		fread(&lastChar, 2, 1, file);
		fread(&mapType, 4, 1, file);
		fread(&locPAMC, 4, 1, file);
		switch(mapType) {
			case 0: {
				u16 firstTile;
				fread(&firstTile, 2, 1, file);
				for (unsigned i=firstChar;i<=lastChar;i++) {
					if (firstTile+(i-firstChar) < (unsigned)tileAmount)
						fontMap[firstTile+(i-firstChar)] = i;
				}
				break;
			} case 1: {
				u16 tile = 0xFFFF;   // (was uninitialised: only a file cut inside a table reads it)
				for (int i=firstChar;i<=lastChar;i++) {
					if (fread(&tile, 2, 1, file) != 1) break;   // a cut table: the characters it holds
					if (tile < tileAmount)
						fontMap[tile] = i;
				}
				break;
			} case 2: {
				u16 groupAmount = 0;
				fread(&groupAmount, 2, 1, file);
				for (int i=0;i<groupAmount;i++) {
					u16 charNo, tileNo;
					if (fread(&charNo, 2, 1, file) != 1) break;
					if (fread(&tileNo, 2, 1, file) != 1) break;
					if (tileNo < tileAmount)
						fontMap[tileNo] = charNo;
				}
				break;
			}
		}
	}
}

// tileAmount exactly as FontGraphic computes it.
static int tilesOf(FILE *f) {
	fseek(f, 0x14, SEEK_SET);
	int tileOffset = fgetc(f);
	fseek(f, tileOffset - 1, SEEK_CUR);
	u32 chunkSize = 0; fread(&chunkSize, 4, 1, f);
	fgetc(f); fgetc(f);
	u16 tileSize = 0; fread(&tileSize, 2, 1, f);
	return tileSize ? (int)((chunkSize - 0x10) / tileSize) : 0;
}

int main(int argc, char **argv) {
	int bad = 0, fonts = 0, cuts = 0; long entries = 0;
	for (int a = 1; a < argc; a++) {
		FILE *f = fopen(argv[a], "rb");
		if (!f) { printf("cannot open %s\n", argv[a]); return 2; }
		std::string bytes; char b[65536]; size_t n;
		while ((n = fread(b, 1, sizeof b, f)) > 0) bytes.append(b, n);
		fclose(f);
		// The whole font. (A font cut short inside its map chain loops forever in
		// both versions - the chain's next-block read fails and the same block is
		// read again - so the fonts are compared whole; the menu's are whole.)
		for (int cut = 0; cut <= 0; cut++) {
			size_t len = bytes.size();
			if (len < 0x40) continue;
			FILE *g = fmemopen((void *)bytes.data(), len, "rb");
			const int tiles = tilesOf(g);
			if (tiles <= 0 || tiles > 200000) { fclose(g); continue; }
			std::vector<u16> mo(tiles, 0xABCD), mn(tiles, 0xABCD);
			oldReadMaps(g, (u32)len, mo.data(), tiles);
			nftrReadMaps(g, (u32)len, mn.data(), tiles);
			fclose(g);
			entries += tiles;
			if (mo != mn) {
				int k = 0; while (mo[k] == mn[k]) k++;
				if (bad < 10) printf("FAIL %s (cut to %zu bytes): tile %d maps to %u, was %u\n", argv[a], len, k, mn[k], mo[k]);
				bad++;
			}
			if (cut) cuts++; else fonts++;
		}
	}
	// Synthetic fonts: the repository's fonts carry type 0 and 2 maps; these
	// carry all three types, chains of up to 6 blocks, tiles past the font's
	// count and the 0xFFFF 'no tile' mark.
	srand(20260925);
	int synth = 0;
	for (int k = 0; k < 3000; k++) {
		const int tiles = 20 + rand() % 400, tileSize = 16;
		std::vector<unsigned char> f(0x40, 0);
		auto put16 = [&](size_t at, unsigned v) { if (f.size() < at + 2) f.resize(at + 2); f[at] = v & 255; f[at + 1] = v >> 8; };
		auto put32 = [&](size_t at, unsigned v) { put16(at, v & 0xFFFF); put16(at + 2, v >> 16); };
		f[0x14] = 0x20;                                   // tileOffset: the size word at 0x34
		put32(0x34, 0x10 + tileSize * tiles);
		f[0x38] = 8; f[0x39] = 8; put16(0x3A, tileSize);
		size_t at = 0x40 + tileSize * tiles;
		f.resize(at);
		put32(0x28, (unsigned)at);                        // locPAMC: the first block
		const int blocks = 1 + rand() % 6;
		for (int b = 0; b < blocks; b++) {
			const unsigned first = rand() % 60000, count = rand() % 300, type = rand() % 3;
			const unsigned last = count ? first + count - 1 : (first ? first - 1 : 0);
			put16(at, first); put16(at + 2, last); put32(at + 4, type);
			size_t data = at + 12, next;
			if (type == 0) { put16(data, rand() % (tiles + 50)); next = data + 2; }
			else if (type == 1) {
				const unsigned n = last >= first ? last - first + 1 : 0;
				for (unsigned i = 0; i < n; i++) put16(data + 2 * i, rand() % 8 == 0 ? 0xFFFF : rand() % (tiles + 50));
				next = data + 2 * n;
			} else {
				const unsigned groups = rand() % 200;
				put16(data, groups);
				for (unsigned i = 0; i < groups; i++) { put16(data + 2 + 4 * i, rand() % 65536); put16(data + 4 + 4 * i, rand() % (tiles + 50)); }
				next = data + 2 + 4 * groups;
			}
			next = (next + 3) & ~3u;
			put32(at + 8, b + 1 < blocks ? (unsigned)next : 0);
			if (f.size() < next) f.resize(next);
			at = next;
		}
		FILE *g = fmemopen(f.data(), f.size(), "rb");
		const int t = tilesOf(g);
		std::vector<u16> mo(t, 0xABCD), mn(t, 0xABCD);
		oldReadMaps(g, (u32)f.size(), mo.data(), t);
		nftrReadMaps(g, (u32)f.size(), mn.data(), t);
		fclose(g);
		entries += t;
		if (mo != mn) {
			int q = 0; while (mo[q] == mn[q]) q++;
			if (bad < 10) printf("FAIL synthetic font %d: tile %d maps to %u, was %u\n", k, q, mn[q], mo[q]);
			bad++;
		}
		synth++;
	}
	printf("font maps: %d fonts whole and %d synthetic, %ld table entries, %d different\n", fonts, synth, entries, bad);
	return bad ? 1 : 0;
}
'''

MUTANTS = [
    ('type-1 table: characters off by one', 'fontMap[tiles[k]] = firstChar + k;', 'fontMap[tiles[k]] = firstChar + k + 1;'),
    ("type-1 table: the tile bound dropped", 'if (tiles[k] < tileAmount)', 'if (tiles[k] < 0xFFFF)'),
    ('type-2 groups: character and tile swapped', 'const u16 charNo = pairs[2 * k], tileNo = pairs[2 * k + 1];',
     'const u16 tileNo = pairs[2 * k], charNo = pairs[2 * k + 1];'),
]


def fail(msg):
    print('FAIL font_map_test: ' + msg)
    sys.exit(1)


def run(tmp, header_text, fonts, tag):
    d = tmp / tag
    d.mkdir()
    (d / 'fontMapRead.h').write_text(header_text)
    (d / 't.cpp').write_text(HARNESS)
    cxx = os.environ.get('CXX') or shutil.which('c++') or shutil.which('clang++')
    exe = d / 't'
    r = subprocess.run([cxx, '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                        '-I%s' % d, str(d / 't.cpp'), '-o', str(exe)], capture_output=True, text=True)
    if r.returncode:
        return None, 'compile: ' + (r.stderr or r.stdout)[-1500:]
    r = subprocess.run([str(exe)] + [str(p) for p in fonts], capture_output=True, text=True, timeout=600)
    return r.returncode, (r.stdout + r.stderr)[-1500:]


def main():
    fonts = sorted(p for p in ROOT.rglob('*.nftr') if 'archived' not in p.parts)
    if len(fonts) < 10:
        fail('only %d fonts found' % len(fonts))
    src = HEADER.read_text()
    with tempfile.TemporaryDirectory(prefix='fontmap.') as tmp:
        tmp = pathlib.Path(tmp)
        rc, out = run(tmp, src, fonts, 'real')
        if rc != 0:
            fail('the table reads differ from the per-character reads:\n' + out)
        print(out.strip().splitlines()[-1])
        caught = 0
        for name, old, new in MUTANTS:
            if src.count(old) != 1:
                fail('mutant "%s": its anchor is gone from fontMapRead.h; update the control' % name)
            rc, out = run(tmp, src.replace(old, new), fonts, 'm%d' % caught)
            if rc is None:
                fail('mutant "%s" did not compile: %s' % (name, out))
            if rc == 0:
                fail('negative control not caught: %s' % name)
            print('negative control caught: %s (%s)' % (name, out.strip().splitlines()[0][:130]))
            caught += 1
    print('PASS font_map_test: the table reads build the same character map as the per-character reads; '
          '%d of %d negative controls caught' % (caught, len(MUTANTS)))


if __name__ == '__main__':
    main()
