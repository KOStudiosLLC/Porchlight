#!/usr/bin/env python3
"""How loud the folder's click is beside the theme's step (navStepLoud.h, nav_step_loud_test.cpp): against the measure of tools/menu-sounds/build_sounds.py
(WANT), with the built-in bank's own step and the same step in the bank's other two formats, 8 and 4 bits.
nav_step_loud_test.py [sfx.bin ...]: the themes' banks named as well."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, struct, subprocess, sys, tempfile
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/menu-sounds')); sys.dont_write_bytecode = True
import build_sounds as made, ima
def samples(b):
    at, = struct.unpack_from('<I', b, 12 + 4 * 5); size, _, start, length, form, _, rate, _ = struct.unpack_from('<IIIIBBHI', b, at); raw = b[at + 24:at + 24 + min((start + length) * 4, size - 16)]
    return (np.frombuffer(raw, 'i1') / 128 if form == 0 else np.frombuffer(raw, '<i2') / 32768 if form == 1 else ima.decode(raw) / 32768), rate * 32
def bank(raw, form, hz):   # one with nothing in it but the step
    at = 12 + 4 * 7; return struct.pack('<HH8s', 7, 0, b'*maxmod*') + struct.pack('<I', at) * 7 + struct.pack('<IBBBB', 16 + len(raw) + 4, 2, 0x18, 1, 0xBA) + struct.pack('<IIBBHI', 0, len(raw) // 4, form, 2, hz // 32, 0) + raw + bytes(4)
with tempfile.TemporaryDirectory(prefix='nav-step-') as td:
    exe = td + '/t'
    subprocess.run(['c++', '-std=c++17', '-g', '-fsanitize=address,undefined', '-I' + str(ROOT / 'romsel_dsimenutheme/arm9/include'), str(ROOT / 'tools/host-tests/nav_step_loud_test.cpp'), '-o', exe], check=True)
    own = made.OUT / 'defaultfx.bin'; x, hz = samples(own.read_bytes()); s = np.round(x * 32767).astype('<i2'); s = s[:len(s) // 8 * 8]
    eight = pathlib.Path(td, '8.bin'); eight.write_bytes(bank((s // 256).astype('i1').tobytes(), 0, hz)); four = pathlib.Path(td, '4.bin'); four.write_bytes(bank(ima.encode(s), 2, hz))
    files = [own, eight, four, *map(pathlib.Path, sys.argv[1:])]
    lines = subprocess.run([exe, *map(str, files)], check=True, capture_output=True, text=True).stdout.split('\n')
    for f, line in zip(files, lines):
        step, volume, form = line.split(); x, hz = samples(f.read_bytes()); want = made.loud(x, hz); right = min(255, max(160, 160 * (want / .025) ** (1 / 3)))
        assert abs(int(volume) - right) <= 2, (str(f), line, want, right)
        if f in files[3:]: print('%-40s step %.4f, click %s' % ('/'.join(f.parts[-3:-1])[-40:], want, volume))
print('the click beside %d steps: ok' % len(files))
