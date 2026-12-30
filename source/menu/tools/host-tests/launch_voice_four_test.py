#!/usr/bin/env python3
"""The launch voice in the sound chip's 4-bit format, as Home writes it piece by piece where all of it finds no place (homeGuest/homeAhead.cpp, NavAdpcmMaker):
decoded with the chip's own arithmetic (tools/menu-sounds/ima.py) it stays with the sound, whatever the pieces' sizes; a cut sound ends in silence."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, struct, subprocess, sys, tempfile
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]; sys.path.insert(0, str(ROOT / 'tools/menu-sounds'))
import ima
A = ROOT / 'romsel_dsimenutheme/arm9'
code = (A / 'source/homeGuest/homeAhead.cpp').read_text(); a = code.index('	const u32 n = want / 2;'); b = code.index('	if (four.made < four.all) return true;', a); body = code[a:b]
fall = (A / 'source/launchVoice.h').read_text(); c = fall.index('inline void fallsBy('); fall = fall[c:fall.index('\n}\n', c) + 3]
SRC = r'''#include "navAdpcm.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
typedef uint32_t u32; typedef uint8_t u8; typedef int16_t s16;
namespace LaunchVoice { constexpr int Falls = 20; %s inline u32 hz(u32 v) { return v; } }
struct Four { s16 *in; u32 room, made, all; NavAdpcmMaker maker; } four;
int main(int, char **v) { FILE *f = fopen(v[1], "rb"); std::vector<s16> d(1 << 18); u32 got = fread(d.data(), 2, d.size(), f) & ~7; const u32 piece = atoi(v[2]); const bool voiceCut = atoi(v[3]); const u32 voiceIs = atoi(v[4]);
  std::vector<u32> room(1 + got / 8); u8 *const voiceRoom = (u8 *)room.data(); four.all = got;
  while (four.made < four.all) { u32 want = (four.all - four.made) * 2; if (want > piece) want = piece; s16 *in = d.data() + four.made;
    %s }
  fwrite(voiceRoom, 1, room.size() * 4, stdout); }''' % (fall, body)
hz = 44096; t = np.arange(hz) / hz
sounds = {'a voice': (np.sin(2 * np.pi * 430 * t) + .5 * np.sin(2 * np.pi * 1290 * t) + .25 * np.sin(2 * np.pi * 3900 * t)) * np.minimum(1, t * 20) * 11000,
          'a loud start': np.sin(2 * np.pi * 900 * t + 1.2) * 30000 * np.exp(-t * 3), 'silence': np.zeros(hz)}
with tempfile.TemporaryDirectory() as d:
    d = pathlib.Path(d); (d / 't.cpp').write_text(SRC)
    subprocess.run(['c++', '-std=c++17', '-fsanitize=address,undefined', '-fno-sanitize=shift', '-I', str(A / 'include'), '-o', d / 't', d / 't.cpp'], check=True)
    for name, s in sounds.items():
        s = np.clip(s, -32768, 32767).astype('<i2')[:hz & ~7]; (d / 's').write_bytes(s.tobytes()); first = None
        for piece in (8192, 4096, 1024, 16):
            raw = subprocess.run([d / 't', d / 's', str(piece), '0', str(hz)], check=True, capture_output=True).stdout
            assert len(raw) == 4 + len(s) // 2, name
            if first is None: first = raw
            assert piece == 16 or raw == first, (name, 'the pieces are heard')        # (its first step comes from the first 32 samples)
            out = ima.decode(raw).astype(float); err = out - s
            assert np.abs(err).max() < 6000 and (name == 'silence' or 10 * np.log10((s.astype(float) ** 2).sum() / (err ** 2).sum()) > 20), (name, piece, np.abs(err).max())
        raw = subprocess.run([d / 't', d / 's', '8192', '1', str(hz)], check=True, capture_output=True).stdout; out = ima.decode(raw)
        assert np.abs(out[-64:]).max() < 40, (name, 'does not end in silence', np.abs(out[-64:]).max())
        print('%-13s ok' % name)
print('launch_voice_four_test: all right')
