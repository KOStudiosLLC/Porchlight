#!/usr/bin/env python3
"""Home's decoder (navAdpcm.h) against tools/menu-sounds/ima.py: every 4-bit sound of things.bin as recorded and at the
speeds the menu plays (sample for sample), and that no sound starts with a jump its 16-bit original does not have."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, struct, subprocess, sys, tempfile
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]; sys.path.insert(0, str(ROOT / 'tools/menu-sounds'))
import build_sounds as b, ima
bank = (ROOT / 'romsel_dsimenutheme/nitrofiles/sound/things.bin').read_bytes()
SRC = '''#include "navAdpcm.h"
#include <cstdio>
#include <vector>
int main(int, char **v) { FILE *f = fopen(v[1], "rb"); std::vector<uint8_t> d(1 << 17); const unsigned n = fread(d.data(), 1, d.size(), f); d.resize(n);
  const unsigned step = atoi(v[2]), length = NavAdpcm::samples(n); NavAdpcm a; a.start(d.data());
  for (uint32_t p = 0; p >> 12 < length; p += step) { const int16_t s = a.at(p >> 12); fwrite(&s, 2, 1, stdout); } }'''
seen = 0
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d); (d / 't.cpp').write_text('#include <cstdlib>\n' + SRC)
    subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', '-I', str(ROOT / 'romsel_dsimenutheme/arm9/include'), '-o', d / 't', d / 't.cpp'], check=True)
    for k, name in enumerate(b.THINGS):
        at, = struct.unpack_from('<I', bank, 12 + 4 * k); words, fmt, _, field = struct.unpack_from('<IBBH', bank, at + 12)
        assert fmt == {4: 2, 8: 0, 16: 1}[b.BITS.get(name, 4)], name
        if fmt != 2: continue
        raw = bank[at + 24:at + 24 + 4 * words]; (d / 's').write_bytes(raw); want = ima.decode(raw); seen += 1
        for rate in (1024, 767, 912, 1218, 1825):
            step = field * 32 * 4096 // 32728 * rate // 1024
            got = np.frombuffer(subprocess.run([d / 't', d / 's', str(step)], check=True, capture_output=True).stdout, '<i2')
            assert np.array_equal(got, want[np.arange(len(got)) * step >> 12]) and (len(got) * step >> 12) >= len(want), (name, rate)
        s = b.finished(name, b.THINGS[name])[0].astype(int); jump = np.abs(np.diff(want[:80].astype(int), prepend=0)).max(); had = np.abs(np.diff(s[:80], prepend=0)).max()
        assert jump <= max(had * 1.5, 700), (name, 'starts with a jump', jump, had)
print('4-bit sounds: ok,', seen)
