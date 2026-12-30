"""Paired targeted replay, preserving original tap, dwell and twin length.
From build/claude: python3 -B src/tools/replay_taps.py FRESH_RUN KIT EMU 009/active ...
A diagnostic emux9t run logs from tap-3. Never writes to a library folder.
Use --source library-u17 for a finished pass. Default remains library-u5.
Use --plan to inspect original timings without starting the emulator.
"""
import argparse
import json
import os
import shutil
import sys
from pathlib import Path

base = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(base))
import rigx
import soundclean


def originals(source, cases, plan):
    root = base / 'runs' / source
    if not plan and source != 'library-u5' and not (root / 'DONE').is_file():
        raise SystemExit('source library is unfinished: ' + source)
    for case in cases:
        old = json.loads((root / case / 'result.json').read_text())
        row = rigx.PLAN['rows'][old['index']-1]
        if old['code'] != row['code'] or old['path'] != row['path'] or old['index'] != int(case.split('/')[0]):
            raise ValueError('case identity mismatch: ' + case)
        yield case, row, old['tap'], old['back'] - old['tap'], old['frames'][0]


def main(name, kit, emu, *cases, source='library-u5', plan=False):
    timings = list(originals(source, cases, plan))
    if plan:
        for case, row, tap, dwell, end in timings:
            print(source, case, row['code'], 'tap', tap, 'dwell', dwell, 'twin end', end)
        return
    os.nice(15)
    rigx.LEAN = True
    os.environ['EMURIG_SPU_HW'] = '3'
    rigx.use_emulator(base / emu / 'emurig-melon')
    root = base / 'runs' / name
    root.mkdir()
    for case, row, tap, dwell, end in timings:
        if shutil.disk_usage(root).free < 160 * 2**30:
            raise SystemExit('low space')
        os.environ['TRACE9_FROM'] = str(tap-3)
        if emu == 'emuxse':
            os.environ['EMURIG_TRACE7'] = '1'
        d = root / case
        r = rigx.case(d, row, base / 'kits' / kit, tap=tap, dwell=dwell, twin_end=end)
        print(rigx.stamp(), case, rigx.line(r), flush=True)
        if 'error' not in r:
            score = soundclean.score(d)
            rigx.write(d / 'score.json', score)
            print(case, score.get('tier'), score.get('fail'), flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', default='library-u5')
    parser.add_argument('--plan', action='store_true')
    parser.add_argument('name')
    parser.add_argument('kit')
    parser.add_argument('emu')
    parser.add_argument('cases', nargs='+')
    args = parser.parse_args()
    main(args.name, args.kit, args.emu, *args.cases, source=args.source, plan=args.plan)
