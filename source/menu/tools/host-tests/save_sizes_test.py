#!/usr/bin/env python3
"""The packed list of save sizes (saveSizes.h) against ROMList.h: the same size for every code of four letters and digits, and for codes no game has. What a
new save is made with hangs on it: too small and the game cannot save."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import importlib.util, re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]; ARM9 = ROOT / 'romsel_dsimenutheme/arm9/source'
spec = importlib.util.spec_from_file_location('pack', ROOT / 'tools/pack-save-sizes.py'); pack = importlib.util.module_from_spec(spec); spec.loader.exec_module(pack)
header = (ARM9 / 'saveSizes.h').read_text()
assert header == pack.text(ROOT), 'saveSizes.h is not what ROMList.h gives today: run tools/pack-save-sizes.py'
main = (ARM9 / 'main.cpp').read_text(); body = main[main.index('u32 saveSizeOf('):]; body = body[:body.index('\n}\n') + 3]
PROGRAM = r'''
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
using u32 = uint32_t; using vu32 = uint32_t;
#include "ROMList.h"
#include "saveMap.h"
#include "saveSizes.h"
''' + body + r'''
int main() {
    std::unordered_map<u32, u32> old; for (auto &e : ROMList) old.emplace(e.GameCode, e.SaveMemType);
    const auto was = [&](const char *c) { u32 h; memcpy(&h, c, 4); const auto i = old.find(h); return i == old.end() || i->second == 0xFFFFFFFF ? 524288u : u32(sramlen[i->second]); };
    const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; long looked = 0, bad = 0, other = 0;
    const auto look = [&](const char *c) { ++looked; other += was(c) != 524288; if (saveSizeOf(c) != was(c) && bad++ < 5) printf("  %.4s: %u, was %u\n", c, saveSizeOf(c), was(c)); };
    for (int i = 0; i < 36 * 36 * 36 * 36; ++i) { const char c[5] = {a[i / 46656], a[i / 1296 % 36], a[i / 36 % 36], a[i % 36], 0}; look(c); }
    for (const char *c : {"####", "\0\0\0\0", "asme", "AS E", "ASM\0", "@@@@", "[[[[", "\xff\xff\xff\xff"}) look(c);
    printf("%ld codes, %ld with a size of their own, %zu entries in the old list, %ld different\n", looked, other, old.size(), bad);
    return bad || old.size() < 6000 || other < 6000;
}
'''
def run(header):
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'saveSizes.h').write_text(header); (d / 't.cpp').write_text(PROGRAM)
        subprocess.run(['c++', '-std=c++20', '-O1', '-w', '-fsanitize=address,undefined', '-I', str(d), '-I', str(ROOT / 'universal/include'), str(d / 't.cpp'), '-o', str(d / 't')], check=True)
        return subprocess.run([str(d / 't')], capture_output=True, text=True)
r = run(header); print(r.stdout, end=''); assert r.returncode == 0, r.stderr[-800:]
for name, a, b in (('a country taken for another', "code[3])", "code[3] == 'E' ? 'P' : code[3])"), ('the long step read wrong', '<< 8', '<< 7'), ('the rarer pairs read wrong', 'pair += Records[i++]', 'pair -= Records[i++]')):
    assert header.count(a) == 1, name; assert run(header.replace(a, b)).returncode, name + ': not noticed'
print('three broken ones noticed')
