#!/usr/bin/env python3
"""The one request made before the cheat list (cheatListRoom.h): on invented records it is what an independent count says, never less than the words and entries, and it leaves the codes out."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import random, struct, subprocess, sys, tempfile
from pathlib import Path
R = Path(__file__).resolve().parents[2]; S = R / 'romsel_dsimenutheme/arm9/source'; rnd = random.Random(7)
pad = lambda b: b + b'\0' * (-len(b) % 4)
size = lambda n: 0 if n <= 15 else (n + 12) // 8 * 8
def text(n): return bytes(rnd.choice(b'abcdefgh ') for _ in range(n))
def make(folders, single, codes, lengths):
    items, count, words, longest = b'', 0, 0, 0
    def say():
        nonlocal words, longest
        a, b = text(rnd.choice(lengths)), text(rnd.choice(lengths)); w = size(len(a)) + size(len(b)); words += w; longest = max(longest, w); return pad(a + b'\0' + b + b'\0')
    def cheat():
        nonlocal count
        count += 1; body = say() + struct.pack('<I', codes) + bytes(4 * codes); return struct.pack('<I', len(body) // 4) + body
    for k in folders:
        head = say(); count += 1; items += struct.pack('<I', 0x10000000 | k) + head + b''.join(cheat() for _ in range(k))
    items += b''.join(cheat() for _ in range(single)); title = text(rnd.randrange(1, 40)); n = (len(title) + 4) & ~3
    return title.ljust(n, b'\0') + struct.pack('<9I', count, *[0] * 8) + items, count * 72 + words + longest + 8192, count
cases = [make([], 0, 0, [3]), make([], 1, 1, [15]), make([], 1, 1, [16]), make([0, 3], 2, 5, [0, 15, 16, 200]), make([5] * 40, 9, 300, [4, 15, 16, 17, 23, 24, 90])]
with tempfile.TemporaryDirectory() as t:
    t = Path(t); (t / 'a.cpp').write_text('#include "cheatListRoom.h"\n#include <cstdio>\n#include <vector>\nint main(int n, char **a) { for (int i = 1; i < n; ++i) { FILE *f = fopen(a[i], "rb"); std::vector<char> d(4 << 20); size_t s = fread(d.data(), 1, d.size(), f); fclose(f); printf("%zu\\n", cheatListRoom(d.data(), s / 8, 68)); } }\n')
    subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', '-I', str(S), str(t / 'a.cpp'), '-o', str(t / 'a')], check=True); names = []
    for i, c in enumerate(cases): (t / str(i)).write_bytes(c[0]); names.append(str(t / str(i)))
    got = [int(x) for x in subprocess.run([str(t / 'a'), *names], check=True, capture_output=True, text=True).stdout.split()]
for g, (rec, want, count) in zip(got, cases): assert g == want, (g, want, count)
assert got[2] - got[1] == 4 * 24, 'a word of 16 letters is a request, one of 15 is not'
assert got[4] < len(cases[4][0]) / 2, 'the codes are counted'
print('PASS cheat list room:', len(cases), 'records, the longest', len(cases[4][0]), 'B asks', got[4], 'B')
