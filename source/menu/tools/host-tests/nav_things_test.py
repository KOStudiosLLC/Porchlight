#!/usr/bin/env python3
"""The things' sounds: the rules (nav_things_test.cpp), and that both banks are what their generator makes and in
the order navThings.h names them."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import pathlib, re, struct, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[2]; ARM9 = ROOT / 'romsel_dsimenutheme/arm9/source'
sys.path.insert(0, str(ROOT / 'tools/menu-sounds')); sys.dont_write_bytecode = True
with tempfile.TemporaryDirectory(prefix='nav-things-') as td:
    exe = td + '/t'
    subprocess.run(['c++', '-std=c++17', '-g', '-fsanitize=address,undefined', '-I' + str(ARM9), str(ROOT / 'tools/host-tests/nav_things_test.cpp'), '-o', exe], check=True); subprocess.run([exe], check=True)
import build_sounds as made
names = re.search(r'enum Thing[^{]*\{ None = -1,(.*?)Count \}', (ARM9 / 'navThings.h').read_text(), re.S).group(1)
assert [x.strip() for x in names.split(',') if x.strip()] == list(made.THINGS), 'the order differs from navThings.h'
for file, sounds in made.BANKS.items():
    data = (made.OUT / file).read_bytes(); assert data == made.bank(sounds), file + ' is not what build_sounds.py makes'
    assert struct.unpack_from('<H', data)[0] == len(sounds)
print('both banks: ok')
