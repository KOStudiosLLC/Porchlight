#!/usr/bin/env python3
"""Extract real ARM9 counters without treating host speed as device timing."""
import argparse,csv,json,re
from pathlib import Path

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--runs',type=Path,required=True);ap.add_argument('--out',type=Path,required=True)
    ap.add_argument('--timings',type=Path,help='directory with timing-today/a/b.json from measure-states.py');ap.add_argument('--options',nargs='+',choices=('today','a','b','chosen'),default=['today','a','b']);a=ap.parse_args()
    assert a.options[0]=='today' and len(a.options)>=2 and len(set(a.options))==len(a.options)
    results={}
    for option in a.options:
        runs={}
        for name in ('mixed','details-measured'):
            root=a.runs/option/name
            log=(root/'extracted/preview.log').read_text()
            objects=[];cases=[]
            for line in log.splitlines():
                vb=re.search(r'\bvb=(\d+)',line)
                if not vb:continue
                if 'object: left' in line:
                    values={k:int(v) for k,v in re.findall(r'\b(kind|frames|paints|skipped)=(\d+)',line)}
                    for k,v,m in re.findall(r'\b(tick|raster|compose)=(\d+)/(\d+)us',line):values[k+'_us']=int(v);values[k+'_max_us']=int(m)
                    values['vb']=int(vb[1]);values['raw']=line
                    if 'raster_us' in values:
                        values['render_us']=values['raster_us']+values['compose_us']
                        values['render_work_us_per_vblank']=round(values['render_us']*values['paints']/values['frames'],2)
                    objects.append(values)
                if 'case: draw' in line:
                    values={k:int(v) for k,v in re.findall(r'\b(mean|max|raster|shadow|shadowpx|frames)=(\d+)',line)}
                    values.update(vb=int(vb[1]),raw=line);cases.append(values)
            rows=list(csv.DictReader((root/'capture/frames.tsv').open(),delimiter='\t'))
            report=json.loads((root/'report.json').read_text())
            identity=json.loads((root/'run.json').read_text())
            assert len(rows)==report['frames']==identity['frames'],(option,name,'incomplete capture')
            runs[name]={'objects':objects,'case_batches':cases,'frames':len(rows),
                'stretched_frames':sum(int(r['lines'])!=263 for r in rows),
                'audio_overruns':report['audio_overruns'],'rom':identity['rom'],
                'inputs':json.loads((root/'inputs.json').read_text())}
        results[option]=runs
    output={'runs':results}
    for name in ('mixed','details-measured'):
        for option in a.options[1:]:
            assert results[option][name]['inputs']==results['today'][name]['inputs'],(option,name,'different input script')
    if a.timings:
        costs={}
        for option,runs in results.items():
            mixed=runs['mixed'];batches=mixed['case_batches']
            assert len(batches)==2 and all(b['frames']==300 for b in batches),(option,'expected two closed-case batches')
            row={'case':{'render_us':sum(b['mean'] for b in batches)/len(batches),'draws':600,'source_vblanks':[b['vb'] for b in batches]}}
            for kind,number in [('folder',1),('app',3),('back',2)]:
                presentation=max((o for o in mixed['objects'] if o['kind']==number),key=lambda o:o['frames'])
                assert presentation['frames']>=900,(option,kind,'short presentation')
                row[kind]={'render_us':presentation['render_us'],'draws':presentation['paints'],'source_vblank':presentation['vb'],'presentation_vblanks':presentation['frames']}
            held=json.loads((a.timings/f'timing-{option}.json').read_text())
            assert held['rom']['sha256']==runs['details-measured']['rom']['sha256']==mixed['rom']['sha256'],(option,'timing/clip ROM mismatch')
            for kind in ('manual','card'):
                measured=held['measurements'][kind]
                assert measured['missing_sequences']==0
                row[kind]={'render_us':measured['render_us'],'draws':measured['completed_draws'],'capture_frames':measured['capture_frames'],'rounding_bound_us':measured['mean_rounding_bound_us']}
            costs[option]=row
        failures=[]
        for option in a.options[1:]:
            for kind,row in costs[option].items():
                baseline=costs['today'][kind]['render_us']
                row['delta_us']=row['render_us']-baseline;row['delta_percent']=100*row['delta_us']/baseline
                if row['delta_us']>0:failures.append(f'{option}/{kind}: +{row["delta_us"]:.3f} us')
        output.update(costs=costs,no_added_mean_render_cost=not failures)
        a.out.write_text(json.dumps(output,indent=2)+'\n')
        assert not failures,'mean render cost increased: '+', '.join(failures)
        print(f'PASS all {6*(len(a.options)-1)} alternate kind means are at or below Today, from the same ROMs as the selected reels')
    else:a.out.write_text(json.dumps(output,indent=2)+'\n')
    print('PASS extracted actual ARM9 render counters, scanline lengths and audio overruns')

if __name__=='__main__':main()
