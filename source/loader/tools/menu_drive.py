"""Drive the kit's real menu in the emulator: one run, for looking at its screens and proving a launch setting.
From build/claude (rig venv): python3 -B src/tools/menu_drive.py FRESH_RUN KIT INDEX END "at 760 press Y 4" ...
The game INDEX (plan row) is first in the menu's Recent list, as in harness/native/menu.py (whose staging this
uses; nothing in the harness is changed). The menu waits selected on it from about frame 750. Every further
argument is one script line (at FRAME press KEY FRAMES / at FRAME save NAME / at FRAME power FRAMES).
Prints: the launch file's mode lines at the end, the game header the last snapshot holds, and every change of the
bottom screen with its frame and picture file. Single run, lowest priority, no Mac-idle gate (not a sweep).
Writes only below build/claude/runs/FRESH_RUN."""
import json
import os
import sys
from pathlib import Path

here = Path(__file__).resolve()
base = here.parents[2]
HARNESS = base.parents[1] / 'harness'
sys.path.insert(0, str(HARNESS / 'native'))
sys.path.insert(0, str(HARNESS))
os.chdir(HARNESS / 'native')
import menu          # noqa: E402  (brings exact.py's names: rigcore, FILES, IMG, Card, frames, probe, preflight)
from menu import *   # noqa: E402,F401,F403


def main(name, kit, index, end, *lines):
    os.umask(0o077)
    os.nice(19)
    rows = json.loads((HARNESS / 'batches/baseline403/plan.json').read_text())['rows']
    row, other = rows[int(index) - 1], rows[int(index) % len(rows)]
    root = base / 'runs' / name
    root.mkdir(parents=True)
    kit = base / 'kits' / kit
    puts = menu.stage(root, [row, other], kit)
    script = 'frames %d\nat 750 save selected\n' % int(end) + ''.join(l + '\n' for l in lines) + 'at %d save last\n' % (int(end) - 1)
    run = rigcore.prepare_run(dict(rom=kit / FILES[2], kind='menu', sd=IMG, out=root / 'menu', no_frame_links=True, script=script, sd_put=puts))
    info = rigcore.execute(run, timeout=400)
    print('frames run', info['frames_run'], 'events', info['events_applied'], 'of', info['events_total'], 'stopped', info['guest_stopped'])
    with Card(run / 'sd.img') as card:
        cfg = menu.read_file(card, '/_nds/nds-bootstrap.ini').decode('utf-8', errors='replace')
        keep = [l.strip() for l in cfg.splitlines() if l.split('=')[0].strip() in ('NDS_PATH', 'DSI_MODE', 'BOOST_CPU')]
        per = [k for k in card.files if 'gamesettings' in k and Path(row['path']).name.casefold()[:20] in k]
        print('launch file:', keep)
        for k in per:
            print('per-game file', k, menu.read_file(card, k).decode('utf-8', errors='replace').replace('\r\n', ' | ')[:300])
    try:
        print('last snapshot headers', probe(run / 'states/last')['headers'])
    except Exception as e:
        print('last snapshot not read:', e)
    last = None
    for z in frames(run):
        if z['bottom'] != last and int(z['frame']) >= 740:
            print('frame', z['frame'], 'bottom', z['bottom'], 'top', z['top'])
            last = z['bottom']


if __name__ == '__main__':
    main(*sys.argv[1:])
