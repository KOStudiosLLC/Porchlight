#!/usr/bin/env python3
"""Home's own memcpy, memmove and memset (universal/home_guest/runtime/hgMem.c) against a byte by byte copy: every
alignment of both ends, every size to 80 and some large ones, every overlap to 48 bytes both ways; nothing beside the
range is touched. The blocks of eight words load all of a block before they store it, as ldm and stm do.
Two altered copies of the file must fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = (ROOT / 'universal/home_guest/runtime/hgMem.c').read_text()
DRIVER = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t blocks;
void hgTestCopy(void *dst, const void *src, size_t n) {
	unsigned *d = dst; const unsigned *s = src;
	if (((uintptr_t)dst | (uintptr_t)src | n) & 3) { printf("FAILED a block copy that is not on words\n"); exit(1); }
	for (; n >= 32; n -= 32) { unsigned t[8]; for (int i = 0; i < 8; ++i) t[i] = *s++; for (int i = 0; i < 8; ++i) *d++ = t[i]; ++blocks; }
	for (; n; n -= 4) *d++ = *s++;
}
void hgTestFill(void *dst, uint32_t v, size_t n) {
	unsigned *d = dst; if (((uintptr_t)dst | n) & 3) { printf("FAILED a block fill that is not on words\n"); exit(1); }
	for (; n; n -= 4) *d++ = v; ++blocks;
}
static unsigned char a[4096 + 64] __attribute__((aligned(4))), b[4096 + 64] __attribute__((aligned(4)));
static void fill(void) { unsigned x = 12345; for (size_t i = 0; i < sizeof a; ++i) { x = x * 1103515245u + 12345u; a[i] = b[i] = (unsigned char)(x >> 16); } }
static void same(const char *what, int p, int q, size_t n) { if (memcmp(a, b, sizeof a)) { printf("FAILED %s to %d from %d, %zu bytes\n", what, p, q, n); exit(1); } }
int main(void) {
	static const size_t large[] = {127, 128, 129, 255, 511, 1000, 1023};
	long cases = 0;
	for (int z = 0; z < 88; ++z) {
		const size_t n = z < 81 ? (size_t)z : large[z - 81];
		for (int p = 0; p < 4; ++p) {
			for (int q = 0; q < 4; ++q, ++cases) {
				fill(); if (hgTest_memcpy(a + 16 + p, a + 2048 + q, n) != a + 16 + p) { printf("FAILED the result of memcpy\n"); return 1; }
				for (size_t i = 0; i < n; ++i) b[16 + p + i] = b[2048 + q + i];
				same("memcpy", p, q, n);
			}
			for (int o = -48; o <= 48; ++o, ++cases) {
				static unsigned char t[1100];
				fill(); if (hgTest_memmove(a + 1024 + p + o, a + 1024 + p, n) != a + 1024 + p + o) { printf("FAILED the result of memmove\n"); return 1; }
				memcpy(t, b + 1024 + p, n); memcpy(b + 1024 + p + o, t, n);
				same("memmove", p + o, p, n);
			}
			for (int v = -1; v < 300; v += 101, ++cases) {
				fill(); if (hgTest_memset(a + 16 + p, v, n) != a + 16 + p) { printf("FAILED the result of memset\n"); return 1; }
				for (size_t i = 0; i < n; ++i) b[16 + p + i] = (unsigned char)v;
				same("memset", p, v, n);
			}
		}
	}
	if (blocks < 1000) { printf("FAILED the blocks are not used\n"); return 1; }
	printf("PASS %ld cases, %zu blocks\n", cases, blocks);
	return 0;
}
'''

def run(text, name):
    with tempfile.TemporaryDirectory(prefix='home-guest-mem-') as d:
        d = pathlib.Path(d); (d / 't.c').write_text(text + DRIVER)
        b = subprocess.run(['cc', '-std=gnu11', '-O1', '-g', '-fsanitize=address,undefined', '-fno-builtin', '-DHG_MEM_TEST', str(d / 't.c'), '-o', str(d / 't')], capture_output=True, text=True)
        if b.returncode: sys.exit('FAIL: %s does not build:\n%s' % (name, b.stderr[:2000]))
        r = subprocess.run([str(d / 't')], capture_output=True, text=True); return r.returncode, (r.stdout + r.stderr).strip()

code, said = run(SRC, 'hgMem.c'); print(said)
if code: sys.exit('FAIL: home guest memory')
for name, old, new in (('a move that always goes forwards', '>= n) return NAME(memcpy)', '>= 0) return NAME(memcpy)'), ('a fill that forgets its last bytes', 'd += words, n &= 3u;\n\t}\n\twhile (n--) *d++ = v;', 'd += words, n = 0;\n\t}\n\twhile (n--) *d++ = v;')):
    assert SRC.count(old) == 1, name
    code, said = run(SRC.replace(old, new), name)
    if code == 0: sys.exit('FAIL: not caught: ' + name)
    print('caught:', name, '|', said.splitlines()[0][:80])
print('PASS: home guest memory')
