#!/usr/bin/env python3
"""The colour the Settings leave for the theme just chosen (theme_ground.cpp; settings/arm9/source/themeGround.cpp): the built-in theme's three numbers are what its files give, made files of every kind
come out right, and one cut short is refused without a step past its end. Control: with one of the three numbers changed it has to fail."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import re, struct, subprocess, sys, tempfile, zlib
from pathlib import Path
R = Path(__file__).resolve().parents[2]; C = 'settings/arm9/source/themeGround.cpp'
def png(rgb):
    row = b'\0' + bytes(rgb) * 256; ck = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    return b'\x89PNG\r\n\x1a\n' + ck(b'IHDR', struct.pack('>IIBBBBB', 256, 192, 8, 2, 0, 0, 0)) + ck(b'IDAT', zlib.compress(row * 192)) + ck(b'IEND', b'')
def bmp(v): return b'BM' + struct.pack('<IIIIiiHHIIiiII', 54 + 98304, 0, 54, 40, 256, 192, 1, 16, 0, 98304, 0, 0, 0, 0) + struct.pack('<H', v) * 49152
def grf16(c):   # 16 colours, not packed: every dot colour 3
    g = struct.pack('<I', 24576 << 8) + b'\x33' * 24576; p = struct.pack('<I', 32 << 8) + struct.pack('<16H', *[c if i == 3 else 0 for i in range(16)])
    b = b'GRF ' + b'HDR ' + struct.pack('<I', 16) + bytes([4, 0, 0, 16, 1, 1, 0, 0]) + struct.pack('<II', 256, 192) + b'GFX ' + struct.pack('<I', len(g)) + g + b'PAL ' + struct.pack('<I', len(p)) + p
    return b'RIFF' + struct.pack('<I', len(b)) + b
with tempfile.TemporaryDirectory() as d:
    d = Path(d); exe = d / 't'
    subprocess.run(['c++', '-std=c++20', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I', str(R / 'universal/include'), str(Path(__file__).parent / 'theme_ground.cpp'), str(R / 'universal/source/lodepng/lodepng.cpp'), '-o', str(exe)], check=True)
    q = subprocess.run([str(exe)], cwd=R, capture_output=True, text=True); print(q.stdout.strip())
    if q.returncode: sys.exit('the built-in theme has other colours than themeGround.cpp says\n' + q.stderr[-300:])
    want = {'a.png': (png((80, 160, 240)), 0x8000 | 10 | 20 << 5 | 30 << 10), 'b.bmp': (bmp(5 << 10 | 6 << 5 | 7), 0x8000 | 5 | 6 << 5 | 7 << 10), 'c.grf': (grf16(0x9234), 0x9234), 'hole.bmp': (bmp(0x7C1F), 0)}
    for n, (b, _) in want.items(): (d / n).write_bytes(b)
    got = [int(l.split('\t')[1], 16) for l in subprocess.run([str(exe)] + [str(d / n) for n in want], check=True, capture_output=True, text=True).stdout.splitlines()]
    assert got == [w for _, w in want.values()], [hex(g) for g in got]; print('made files:', ', '.join(want), 'right')
    m = d / 'm'; (m / Path(C).parent).mkdir(parents=True); (m / C).write_text(re.sub(r'InnerTop = 0x\w+', 'InnerTop = 0x8001', (R / C).read_text())); (m / 'romsel_dsimenutheme').symlink_to(R / 'romsel_dsimenutheme')
    if not subprocess.run([str(exe)], cwd=m, capture_output=True).returncode: sys.exit('the control passed: this test sees nothing')
    print('control (another number) fails, as it must')
