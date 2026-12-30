#!/usr/bin/env python3
"""ABI 2.4's real pure helpers, layout and refusal controls. No device writes."""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
INC = ROOT / 'retail/common/include'
MUTANTS = [
    ('checksum', 'home_exit.h', 'r->check != hsvExitCheck(r)', '0'),
    ('save-age', 'home_exit.h', 'saveAge < 60u', '(void)saveAge, 0'),
    ('mutex', 'home_exit.h', '!mutexHeld', '(void)mutexHeld, 0'),
    ('fs-clean', 'home_exit.h', 'r->fsClean != 1u', '0'),
    ('name-end', 'home_exit.h', 'r->reserved[8] >> 24', '0'),
    ('capability', 'home_exit.h', '!endsReady', '(void)endsReady, 0'),
    ('switch', 'home_exit.h', 'code == HGA_EXIT_SWITCH &&', '0 && code == HGA_EXIT_SWITCH &&'),
    ('hold-wins', 'homeGuestInput.h', '(cause & 2u) ? 2u', '(cause == 2u) ? 2u'),
    ('release-tail', 'homeGuestInput.h', '&& state->homeArmed', ''),
    ('power-counter', 'homeGuestInput.h', 'keys->powerTaps != state->powerTaps', 'keys->held & HGA_KEY_POWER'),
    ('flag-clash', 'homeGuestAbi.h', '#define HGA_BOOT_HARDWARE       (1u << 11)', '#define HGA_BOOT_HARDWARE       (1u << 9)'),
    ('fade-end', 'home_hw.h', '(f + (16u - f) * i / HSV_HW_FADE_STEPS)', '(f + (15u - f) * i / HSV_HW_FADE_STEPS)'),
    ('fade-white', 'home_hw.h', '0x4000u | (f * (half - i) / half)', '0x4000u | (f * i / half)'),
    ('white-end', 'home_hw.h', '{ 0, 6, 11, 14, 16 }', '{ 0, 6, 11, 14, 15 }'),
    ('white-from-dark', 'home_hw.h', 'mode == 2u ? -f : 0;\n    const int32_t light', 'mode == 2u ? f : 0;\n    const int32_t light'),
    ('shrink-law', 'home_hw.h', '(9u * left + 19u) / 20u', '(9u * left) / 20u'),
    ('shrink-repeat', 'homeGuestAbi.h', '? 512u : 256u', '? 512u : 128u'),
    ('shrink-row', 'home_hw.h', 'top + (b >> 2) * h, y', 'top + (b >> 2) * w, y'),
    ('block-size', 'home_hw.h', '{ 0x48, 0, 32 }', '{ 0x48, 0, 16 }'),
]

def run(folder):
    exe = folder / 'test'
    subprocess.run(['cc', '-std=c11', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-I'+str(folder),
                    str(ROOT/'tools/home_abi_test.c'), '-o', str(exe)], check=True)
    return subprocess.run([str(exe)], capture_output=True, text=True)

with tempfile.TemporaryDirectory(prefix='home-abi-') as tmp:
    tmp = Path(tmp)
    for name in ['real'] + [m[0] for m in MUTANTS]:
        d = tmp/name; shutil.copytree(INC, d)
        if name != 'real':
            _, file, old, new = next(m for m in MUTANTS if m[0] == name)
            p = d/file; s = p.read_text()
            assert s.count(old) == 1, (name, old)
            p.write_text(s.replace(old, new))
        result = run(d)  # a mutant compilation failure is not a caught control
        if name == 'real':
            assert result.returncode == 0, result.stderr
            print(result.stdout.strip(), flush=True)
        else:
            assert result.returncode != 0 and 'FAIL ' in result.stderr, (name, result.stdout, result.stderr)
            print('caught '+name+': '+result.stderr.strip().splitlines()[0], flush=True)
print('PASS: %d/%d compiled negative controls caught' % (len(MUTANTS), len(MUTANTS)))
