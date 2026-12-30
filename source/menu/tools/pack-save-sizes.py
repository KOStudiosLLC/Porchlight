#!/usr/bin/env python3
"""pack-save-sizes.py [ROOT]: universal/include/ROMList.h (6,778 game codes, 54 KB) -> romsel_dsimenutheme/arm9/source/saveSizes.h (some 9 KB).

A game's code is three letters and one for its country, and nearly always all countries' saves are of one kind. So the packed list has one
record for three letters and the countries that share a kind, two bytes each: how far on from the record before, and which kind and countries
(the pairs of those lie in a table, the common ones first). What makes no difference to the menu is left out: 512 KB is what a game gets
that is not listed. tools/host-tests/save_sizes_test.py holds the two lists against each other, code for code.
"""
import collections, math, re, sys
from pathlib import Path
A = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'
def lists(root):
    body = re.search(r'ROMListEntry ROMList\[\] =\s*\{(.*?)\};', (root / 'universal/include/ROMList.h').read_text(), re.S)[1]
    kinds = {}
    for a, b in re.findall(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*(0x[0-9A-Fa-f]+)\s*\}', body): kinds.setdefault(int(a, 16).to_bytes(4, 'little').decode('ascii'), int(b, 16))
    sizes = [math.prod(int(n) for n in x.split('*')) for x in re.search(r'sramlen\[\] =\s*\{(.*?)\};', re.sub(r'//.*', '', (root / 'universal/include/saveMap.h').read_text()), re.S)[1].split(',')]
    return kinds, sizes
def packed(root):
    kinds, sizes = lists(root); usual = sizes.index(512 * 1024); by = collections.defaultdict(int)
    for code, kind in kinds.items():
        if kind in (usual, 0xFFFFFFFF): continue
        assert kind < 16 and len(code) == 4 and all(c in A for c in code) and code[3] <= 'Z' and code[3].isalpha(), code
        by[A.index(code[0]) * 1296 + A.index(code[1]) * 36 + A.index(code[2]), kind] |= 1 << ord(code[3]) - 65
    records = [(at, kind << 28 | lands) for (at, kind), lands in sorted(by.items())]
    pairs = [p for p, _ in sorted(collections.Counter(p for _, p in records).items(), key=lambda x: (-x[1], x[0]))]; assert len(pairs) <= 510
    out = []; last = 0
    for at, pair in records:
        step, i = at - last, pairs.index(pair); last = at
        out += [step] if step < 255 else [255, step & 255, step >> 8]
        out += [i] if i < 255 else [255, i - 255]
    return pairs, out
def text(root):
    pairs, out = packed(root)
    rows = lambda v, n, f: '\n'.join('\t' + ' '.join(f % x + ',' for x in v[i:i + n]) for i in range(0, len(v), n))
    return '''#pragma once
// Made by tools/pack-save-sizes.py from universal/include/ROMList.h, which says how; not to be changed by hand.
#include <stdint.h>
#include <stddef.h>
namespace SaveSizes {
constexpr uint32_t Pairs[] = {   // kind (saveMap.h) << 28, and a bit for each country's letter
%s
};
constexpr uint8_t Records[] = {
%s
};
// The kind of save of the game with this code, or -1: not listed, or 512 KB.
inline int kindOf(const char *code) {
	const auto digit = [](char c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= '0' && c <= '9' ? c - '0' + 26 : -1; };
	const int a = digit(code[0]), b = digit(code[1]), c = digit(code[2]), land = digit(code[3]);
	if (a < 0 || b < 0 || c < 0 || land < 0 || land > 25) return -1;
	const int wanted = a * 1296 + b * 36 + c;
	int at = 0;
	for (size_t i = 0; i < sizeof(Records);) {
		int step = Records[i++];
		if (step == 255) { step = Records[i] | Records[i + 1] << 8; i += 2; }
		unsigned pair = Records[i++];
		if (pair == 255) pair += Records[i++];
		if ((at += step) > wanted) break;
		if (at == wanted && Pairs[pair] >> land & 1) return Pairs[pair] >> 28;
	}
	return -1;
}
}
''' % (rows(pairs, 10, '0x%08x'), rows(out, 40, '%d'))
if __name__ == '__main__':
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[1]
    to = root / 'romsel_dsimenutheme/arm9/source/saveSizes.h'; to.write_text(text(root)); p, o = packed(root); print('%d pairs, %d bytes of records: %d bytes' % (len(p), len(o), len(p) * 4 + len(o)))
