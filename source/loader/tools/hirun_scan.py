"""Read-only: for every row of a library run, the ARM7 timer record's hiRun flag and the high half's distance
to its overflow at the pause, against the sound tier. Usage: hirun_scan.py <library run> <soundclean tsv>"""
import sys, csv, os
run, tsv = sys.argv[1], sys.argv[2]
sys.argv = ['x']
sys.path.insert(0, os.getcwd())
import htprec
rows = list(csv.DictReader(open(tsv), delimiter='\t'))
out = []
for r in rows:
    f = os.path.join(run, r['case'])
    try:
        rec = htprec.rec(f)
    except Exception as e:
        continue
    if rec['mode'] != 1 or not rec['hiRun']:
        continue
    d = 0x10000 - int(rec['hiCnt'], 16)
    out.append((r['case'], r['tier'], r['fail'], d, rec['hiRel'], rec['hiCnt']))
near = [o for o in out if o[3] <= 512]
print('hiRun rows', len(out), 'of', len(rows), '| within 512 cycles of the overflow:', len(near))
for o in sorted(near, key=lambda o: o[3]):
    print('  near', *o)
fails = [o for o in out if o[1] == 'fail']
print('hiRun rows that fail sound-clean:', len(fails))
for o in fails:
    print('  fail', *o)
allf = [r for r in rows if r['tier'] == 'fail']
print('all sound-clean fails in the table:', len(allf))
