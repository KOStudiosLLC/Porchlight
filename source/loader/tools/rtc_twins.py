"""Replay selected no-tap scripts with the boot clock four seconds later.
From build/claude: python3 -B src/tools/rtc_twins.py NEW_RUN u5 009/active ...
No changes to a worker, its rig, or the library results.
"""
import os
import shutil
import sys
from pathlib import Path

base = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(base))
import rigx


def main(name, kit, *cases):
    os.nice(15)
    os.environ['EMURIG_SPU_HW'] = '3'
    rigx.use_emulator(base / 'emux3/emurig-melon')
    original = rigx.rigcore.prepare_run
    rigx.rigcore.prepare_run = lambda spec: original(dict(spec, rtc='2026-09-22 12:00:04'))
    root = base / 'runs' / name
    root.mkdir()
    for case in cases:
        if shutil.disk_usage(root).free < 160 * 2**30:
            raise SystemExit('low space')
        row = rigx.PLAN['rows'][int(case.split('/')[0])-1]
        src = base / 'runs' / ('library-' + kit) / case
        script = (src / 'control/script.emu').read_text()
        dst = root / case
        dst.mkdir(parents=True)
        shutil.copyfile(src / 'launch.ini', dst / 'launch.ini')
        run, _, _ = rigx.boot(dst / 'control', row, base / 'kits' / kit, script)
        left = rigx.frames(src / 'control')
        right = rigx.frames(run)
        assert len(left) == len(right) == int(script.split()[1])
        print(rigx.stamp(), case, len(left), 'RTC +4s differences top/bottom',
              *(sum(a[s] != b[s] for a,b in zip(left,right)) for s in ('top','bottom')), flush=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
