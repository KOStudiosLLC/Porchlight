#!/usr/bin/env python3
"""A theme's picture read out of memory (Texture's second constructor, for the thread that prepares a theme beside the menu) is the
one the file constructor makes: every field and every dot, for every picture of the built-in themes and for made ones of each kind.
A file that is cut short or damaged does no harm there (ASan/UBSan) and never asks for more than one screen's dots, colours and the
unpacker. The picture reader is the menu's own Texture.cpp; what it leans on is stubbed. Mutants must be caught."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib
import random
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]
G = ROOT / 'romsel_dsimenutheme/arm9/source/graphics'
STUBS = {
    'nds.h': """#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef unsigned int uint;
#define BIT(n) (1u << (n))
static inline void nocashMessage(const char *) {}
static inline void decompress(const void *, void *, int) {}
enum { LZ77, LZ77Vram };
""",
    'themePackIo.h': """#pragma once
class Texture;
static inline bool themePackTake(Texture &, const std::string &, const std::string &, const std::string &) { return false; }
static inline void themePackRecord(const Texture &, const std::string &, const std::string &, const std::string &) {}
""",
    'paletteEffects.h': '#pragma once\nvoid effectColorModePalette(u16 *, u8);\n',
    'common/tonccpy.h': '#pragma once\nstatic inline void tonccpy(void *d, const void *s, unsigned n) { memcpy(d, s, n); }\n',
    'common/twlmenusettings.h': '#pragma once\n',
    'common/lodepng.h': """#pragma once
#include <vector>
#include <string>
namespace lodepng { extern int asked; unsigned decode(std::vector<unsigned char> &out, unsigned &w, unsigned &h, const std::string &); }
""",
    'common/homeGuestFixed.h': '#pragma once\n',
}
MAIN = r"""
#include "Texture.h"
#include "common/lodepng.h"
#include <cstdlib>
#include <new>
u16 *colorTable = nullptr;
void effectColorModePalette(u16 *p, u8 n) { for (int i = 0; i < n; ++i) p[i] ^= 0x1234; }
int lodepng::asked = 0;
unsigned lodepng::decode(std::vector<unsigned char> &, unsigned &w, unsigned &h, const std::string &) { ++asked; w = h = 0; return 1; }
static size_t held = 0, most = 0; static bool counts = false;
void *operator new(size_t n) { if (counts) { held += n; if (held > most) most = held; } return malloc(n); }
void *operator new[](size_t n) { return operator new(n); }
void *operator new(size_t n, const std::nothrow_t &) noexcept { return operator new(n); }
void *operator new[](size_t n, const std::nothrow_t &) noexcept { return operator new(n); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
int main(int argc, char **argv) {                 // same|harm, then paths without their ending beside the whole path
    const bool same = argv[1][0] == 's';
    int done = 0;
    for (int i = 2; i + 1 < argc; i += 2) {
        FILE *f = fopen(argv[i + 1], "rb"); if (!f) return 3;
        fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f);
        u8 *data = (u8 *)malloc(n ? n : 1); if (fread(data, 1, n, f) != (size_t)n) return 3; fclose(f);
        held = most = 0; counts = true;
        Texture m(data, n);
        counts = false; free(data);
        if (most > 256 * 192 * 2 + 512 + 50000) { printf("%s asks for %zu bytes\n", argv[i + 1], most); return 1; }
        if (same) {
            lodepng::asked = 0;
            Texture t(argv[i], "", "");
            if (lodepng::asked) { if (m.texture() || m.type() != Png) { printf("%s: lodepng's, but made\n", argv[i + 1]); return 1; } ++done; continue; }
            const size_t words = t.type() == CompressedGrf ? t.texCmpLength() / 2 : t.texLength();
            if (!m.texture() || m.type() != t.type() || m.texWidth() != t.texWidth() || m.texHeight() != t.texHeight() || m.texLength() != t.texLength() || m.texCmpLength() != t.texCmpLength() ||
                m.paletteLength() != t.paletteLength() || !t.palette() != !m.palette() || (t.palette() && memcmp(t.palette(), m.palette(), t.paletteLength() * 2)) || memcmp(t.texture(), m.texture(), words * 2)) {
                printf("%s is not the same out of memory\n", argv[i + 1]); return 1; }
        }
        ++done;
    }
    printf("%d\n", done);
}
"""


def bmp(w, h, bits, rnd):
    table = 64 if bits == 4 else 0
    dots = bytes(rnd.randrange(256) for _ in range(w * h * bits // 8))
    return (b'BM' + struct.pack('<IIIIIIHHIIIIII', 54 + table + len(dots), 0, 54 + table, 40, w, h, 1, bits, 0, len(dots), 0, 0, 16 if bits == 4 else 0, 0)
            + bytes(rnd.randrange(256) for _ in range(table)) + dots)


def png(w, h, rnd, interlaced=0):
    chunk = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    rows = b''.join(b'\0' + bytes(rnd.randrange(256) if x % 4 < 3 else rnd.choice((0, 255)) for x in range(w * 4)) for _ in range(h))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, interlaced)) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')


def build(d, mutate=None):
    source = (G / 'Texture.cpp').read_text()
    # the reading part: what draws and recolours comes after it
    source = source[:source.index('void Texture::applyPaletteEffect(')] + source[source.index('u16 Texture::bmpToDS('):source.index('void Texture::copy(')]
    for a, b in zip((mutate or [])[::2], (mutate or [])[1::2]):
        assert source.count(a) == 1, a
        source = source.replace(a, b)
    for name, text in {**STUBS, 'Texture.cpp': source.replace(' noexcept', ''), 'Texture.h': (G / 'Texture.h').read_text().replace(' noexcept', ''), 'pngRows.h': (G / 'pngRows.h').read_text(), 'main.cpp': MAIN}.items():
        (d / name).parent.mkdir(exist_ok=True)
        (d / name).write_text(text)
    out = subprocess.run(['clang++', '-std=c++17', '-funsigned-char', '-O1', '-g', '-w', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-fno-sanitize=alignment', '-I', str(d),
                          str(d / 'Texture.cpp'), str(d / 'main.cpp'), '-o', str(d / 'test')], capture_output=True, text=True)
    if out.returncode:
        sys.exit('does not compile:\n' + out.stderr[:3000])
    return d / 'test'


def main():
    rnd = random.Random(5)
    with tempfile.TemporaryDirectory(prefix='texture-memory-') as t:
        t = pathlib.Path(t)
        made = t / 'made'; made.mkdir()
        for name, data in {'four.bmp': bmp(64, 33, 4, rnd), 'sixteen.bmp': bmp(256, 192, 16, rnd), 'clear.png': png(40, 21, rnd), 'wall.png': png(256, 192, rnd), 'laced.png': png(16, 16, rnd, 1)}.items():
            (made / name).write_bytes(data)
        themes = [p for p in sorted((ROOT / 'romsel_dsimenutheme/nitrofiles/themes').rglob('*')) if p.suffix in ('.grf', '.png', '.bmp')]
        small = [p for p in themes if p.stat().st_size <= 160 * 1024 and not (p.suffix == '.png' and (lambda b: int.from_bytes(b[16:20], 'big') * int.from_bytes(b[20:24], 'big'))(p.read_bytes()[:24]) > 256 * 192)]
        assert len(small) > 60, 'the built-in themes are not where they were'
        whole = [w for p in small + sorted(made.iterdir()) for w in (str(p.with_suffix('')), str(p))]
        harm = t / 'harm'; harm.mkdir(); broken = []
        for n, p in enumerate((rnd.sample(small, 40) + sorted(made.iterdir())) * 8):
            b = bytearray(p.read_bytes())
            if n % 4 == 0: b = b[:rnd.randrange(len(b))]
            elif n % 4 == 1:
                at = rnd.randrange(0, min(56, len(b) - 4)); b[at:at + 4] = rnd.choice((b'\xff\xff\xff\xff', b'\0\0\0\0', b'\xff\xff\xff\x7f', b'\0\0\1\0'))
            else:
                for _ in range(rnd.randrange(1, 6)): b[rnd.randrange(min(len(b), 64 if n % 4 == 2 else len(b)))] = rnd.randrange(256)
            q = harm / ('%d%s' % (n, p.suffix)); q.write_bytes(b); broken += [str(q), str(q)]
        # every word of the head, in one file of each kind
        packed = next(p for p in small if p.suffix == '.grf' and p.read_bytes()[44] & 0xF0 == 0x10)
        flat = next(p for p in small if p.suffix == '.grf' and p.read_bytes()[44] & 0xF0 == 0)
        for p in (packed, flat, *sorted(made.iterdir())):
            for at in range(0, 60, 2):
                for k, word in enumerate((b'\xff\xff\xff\xff', b'\xff\xff\xff\x7f', b'\0\0\x08\0', b'\0\0\0\0', b'\0\4\0\0')):
                    b = bytearray(p.read_bytes()); b[at:at + 4] = word
                    q = harm / ('%s-%d-%d%s' % (p.stem, at, k, p.suffix)); q.write_bytes(b); broken += [str(q), str(q)]
        for name, w, h in (('huge', 1024, 1024), ('long', 1024, 200)): (harm / (name + '.png')).write_bytes(png(w, h, rnd)); broken += [str(harm / (name + '.png'))] * 2
        run = lambda exe, how, files: subprocess.run([str(exe), how, *files], capture_output=True, text=True)
        d = t / 'as-is'; d.mkdir(); exe = build(d)
        for how, files in (('same', whole), ('harm', broken)):
            r = run(exe, how, files)
            if r.returncode: sys.exit('%s: exit %d\n%s%s' % (how, r.returncode, r.stdout[-600:], r.stderr[:1500]))
            print('%s: %s pictures' % (how, r.stdout.strip()))
        # (A flat picture needs no control: its colours lie behind its dots, so one that names more than it holds is refused before anything is asked for.)
        for i, (what, *change) in enumerate((
                ('a packed one is not checked', 'return word(40) >= 4 && word(40) <= std::min(Most, size - 44);', 'return true;'),
                ('a BMP is not checked', '&& w * h * (word(28) & 0xFFFF) / 8 <= (word(34) & ~1u);', ';',
                 'if (offset > there || step * (_texHeight - 1) + row > there - offset) return false;', ''),
                ('a PNG larger than a screen is made', 'return w <= 1024 && h <= 1024 && w * h * 2 <= Most;', 'return true;'),
                ('a BMP names as many colours as it likes', 'if (colors == 0 || colors > 16) colors = 16;', ''))):
            d = t / ('m%d' % i); d.mkdir(); exe = build(d, change)
            if not run(exe, 'same', whole).returncode and not run(exe, 'harm', broken).returncode: sys.exit('MUTANT NOT CAUGHT: ' + what)
            print('caught: ' + what)
    print('texture_memory_test: ok')


main()
