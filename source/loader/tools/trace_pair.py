"""One traced paired replay at a time, for finding where a trial and its twin part. Not a sweep.
From build/claude (rig venv): python3 -B src/tools/trace_pair.py FRESH_RUN KIT 234/load 080/load ...
Same tap, dwell and twin length as the library-u5 row of that case. Runs on the trace rig (emux9t: ARM9
interrupt entries, display writes and timer reads from three frames before the tap; with EMURIG_TRACE7 also
the ARM7's interrupt entries and sound writes). One emulator at a time at the lowest priority and without
the Mac-idle gate (a single core of sixteen); library sweeps keep the gate. Never writes to a library folder.
"""
import json
import os
import shutil
import sys
from pathlib import Path

base = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(base))
import rigx
import soundclean


def main(name, kit, *cases):
    os.nice(19)
    rigx.LEAN = True
    rigx.gate = lambda: None
    os.environ['EMURIG_SPU_HW'] = '3'
    os.environ['EMURIG_TRACE7'] = '1'
    rigx.use_emulator(base / os.environ.get('TRACE_EMU', 'emux9t') / 'emurig-melon')
    root = base / 'runs' / name
    root.mkdir()
    for case in cases:
        if shutil.disk_usage(root).free < 130 * 2**30:
            raise SystemExit('low space')
        old = json.loads((base / 'runs/library-u5' / case / 'result.json').read_text())
        row = rigx.PLAN['rows'][old['index'] - 1]
        os.environ['TRACE9_FROM'] = str(old['tap'] - 3)
        d = root / case
        r = rigx.case(d, row, base / 'kits' / kit, tap=old['tap'], dwell=old['back'] - old['tap'], twin_end=old['frames'][0])
        print(rigx.stamp(), case, rigx.line(r), flush=True)
        if 'error' not in r:
            score = soundclean.score(d)
            rigx.write(d / 'score.json', score)
            print(case, score.get('tier'), score.get('fail'), flush=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
