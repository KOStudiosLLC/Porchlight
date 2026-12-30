"""Read-only check of unattended summaries and targeted paired replays.
From build/claude, rig venv: python3 -B src/tools/quick_receipt.py runs/u15-cap-*
The original workers' sound tiers are not used for the targeted cases.
"""
import csv
import json
import sys
from pathlib import Path

from hold_reads import compare
from score_stereo import score


def report(root):
    print(root)
    done = aligned = clean = resets = saves = 0
    for path in sorted(root.glob('*/*/score.json')):
        d = path.parent
        r = json.loads((d/'result.json').read_text())
        w = r.get('after_resume', {})
        audio = score(d)
        new_resets = sorted(set(r['resets']['trial']) - set(r['resets']['control']))
        try:
            _, _, _, _, _, extra, missing, order = compare(d)
            reads = f'{order} +{extra}/-{missing}'
        except ValueError:
            reads = 'unscored'
        ok = w.get('frames',0) > 0 and w.get('exact')
        done += 1
        aligned += int(bool(ok))
        clean += int(audio.get('clean') is True)
        resets += len(new_resets)
        saves += len(r['save_differences'])
        print(' ',d.relative_to(root),'tap',r['tap'],'answer+',r.get('tap_to_departure'),
              'B+',r.get('b_to_resume'),'bad/frames',w.get('events'),w.get('frames'),
              'sound',audio.get('tier'), 'reads',reads,'resets',new_resets,
              'save diffs',len(r['save_differences']))
    print('  scored',done,'in step',aligned,'sound clean',clean,'new resets',resets,'save differences',saves)
    for d in sorted(root.glob('*/*')):
        if d.is_dir() and not (d/'score.json').exists():
            print(' ',d.relative_to(root),'pending or error; check log')


if __name__ == '__main__':
    for name in ('library-u5','library-u9'):
        d = Path('runs')/name
        summary = d/'summary.txt'
        print(name)
        if summary.exists():
            print(summary.read_text())
        elif (d/'table.tsv').exists():
            with (d/'table.tsv').open() as f:
                print('no summary yet;',sum(bool(r.get('finished')) for r in csv.DictReader(f, delimiter='\t')),'rows')
        else:
            print('no summary or table yet')
    for arg in sys.argv[1:]:
        report(Path(arg))
