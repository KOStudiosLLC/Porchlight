#!/usr/bin/env python3
"""The plaque's native icon pixels at rest, and the folder's pictures mapped
onto their leaf and cards without a tear; actual raster under ASan/UBSan.

The app plaque is checked over idle: removing its grid call reproduces the old
non-integer projected sampling, and a 1.5x grid is a second control. The
folder's face and its three cards are printed on their surfaces (2026-12-17)
and are checked over idle and an open folder for a mapping that never tears.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
HT = ROOT / 'tools/host-tests'


def main():
    with tempfile.TemporaryDirectory(prefix='pixel-scaling-') as tmp:
        tmp = Path(tmp)
        original = (SRC / 'navObjectMotion.h').read_text()
        calls = [line for line in original.splitlines() if 'if (b.count > before) nativeIconGrid(' in line]
        assert len(calls) == 1, 'audit every new icon draw path'
        variants = [('native', original)]
        variants += [(f'old-projection-{i}', original.replace(line, '')) for i, line in enumerate(calls)]
        variants += [('fractional-rest', original.replace('const int size = std::clamp(presence, 1, Max);',
                       'const int size = std::clamp(presence, 1, Max) * 3 / 2;'))]
        for name, header in variants:
            local = tmp / name
            local.mkdir()
            # Local model include makes its quoted header resolve to the mutant.
            shutil.copy(HT / 'render_model.h', local / 'render_model.h')
            shutil.copy(HT / 'pixel_scaling_test.cpp', local / 'pixel_scaling_test.cpp')
            (local / 'navObjectMotion.h').write_text(header)
            exe = local / 'check'
            subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                            '-fno-sanitize-recover=all', '-I', str(local), '-I', str(SRC),
                            '-I', str(ROOT / 'romsel_dsimenutheme/arm9/include'), '-I', str(HT),
                            str(local / 'pixel_scaling_test.cpp'), '-o', str(exe)], check=True)
            result = subprocess.run([str(exe)], text=True, capture_output=True)
            if name == 'native':
                print(result.stdout, end='', flush=True)
                assert result.returncode == 0, result.stderr
            else:
                assert result.returncode == 1 and 'FAIL role=' in result.stdout, result.stdout + result.stderr
                print(f'negative control {name}: rejected ({result.stdout.splitlines()[0]})', flush=True)
        print('PASS pixel_scaling_test: the plaque native, the folder\'s four pictures mapped without a tear, two negative controls')


if __name__ == '__main__':
    main()
