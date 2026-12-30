"""What the files with a DSi unit code do today: one no-tap twin and one Power/B trial each, like a library row.
From build/claude (rig venv):
  python3 -B src/tools/dsi20_probe.py FRESH_RUN KIT [mode=0|1|2] INDEX [INDEX ...]
mode= replaces DSI_MODE in the launch settings of these runs only (0 = start in DS mode, 1 = the card's own
setting: DSi mode when the file has it, 2 = forced). Without it the card's settings are used unchanged.
One emulator at a time at the lowest priority, no Mac-idle gate (not a sweep: at most 20 files). Tap and dwell
are the plan's. Prints rigx's result line and, from the last state, which header copies are in memory and whether
Home's link page and stub are there. Observations only; writes only below runs/FRESH_RUN.
"""
import os
import re
import sys
from pathlib import Path

base = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(base))
import rigx


def main(name, kit, *args):
    os.nice(19)
    rigx.LEAN = True
    rigx.gate = lambda: None
    os.environ['EMURIG_SPU_HW'] = '3'
    rigx.use_emulator(base / os.environ.get('PROBE_EMU', 'emux9t') / 'emurig-melon')
    mode = [a.split('=', 1)[1] for a in args if a.startswith('mode=')]
    if mode:
        plain = rigx.make_ini

        def make_ini(row):
            cfg, n = re.subn(rb'(?m)^DSI_MODE *= *\d+', b'DSI_MODE = ' + mode[0].encode(), plain(row))
            if n != 1:
                raise ValueError('DSI_MODE')
            return cfg
        rigx.make_ini = make_ini
    root = base / 'runs' / name
    root.mkdir()
    for i in [int(a) for a in args if '=' not in a]:
        row = rigx.PLAN['rows'][i - 1]
        r = rigx.case(root / ('%03d' % i), row, base / 'kits' / kit, tap=int(row['active']), dwell=int(row['dwell']))
        last = (r.get('states') or {}).get('last') or {}
        twin = r.get('control_last') or {}
        print(rigx.stamp(), Path(row['path']).name[:44], '|', rigx.line(r), flush=True)
        print('     trial: headers %s link %s sessions %s timers %s | twin: headers %s stub %s | twin resets %s' % (
            last.get('header'), hex(last.get('magic') or 0), last.get('sessions'), last.get('timers7'),
            twin.get('header'), (twin.get('cp15') or {}).get('stub'), (r.get('resets') or {}).get('control')), flush=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
