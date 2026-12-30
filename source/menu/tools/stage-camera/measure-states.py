#!/usr/bin/env python3
"""Read existing ARM9 render counters from unmodified-ROM emulator snapshots.

The 300-draw counter wraps are recovered from the existing RAM log ring. No
debug calls or telemetry are added to the renderer. Each steady item interval
must have every log sequence present, otherwise measurement fails.
"""
import argparse,hashlib,json,re,subprocess,sys
from pathlib import Path

def main():
    ap=argparse.ArgumentParser();ap.add_argument('--run',type=Path,required=True);ap.add_argument('--elf',type=Path,required=True);ap.add_argument('--out',type=Path,required=True)
    ap.add_argument('--item',choices=('manual','card','both'),default='both')
    ap.add_argument('--rig',type=Path,default=Path(__file__).resolve().parents[3]/'ds/emurig');a=ap.parse_args()
    sys.path.insert(0,str(a.rig/'lib'))
    from mstate import MelonState,STATIC
    from script import compile_script
    _,inputs,_=compile_script((a.run/'script.emu').read_text())
    identity=json.loads((a.run/'run.json').read_text())['rom']
    elf_hash=hashlib.sha256(a.elf.read_bytes()).hexdigest()
    manifest=json.loads(a.elf.with_name(a.elf.name.removesuffix('.arm9.elf')+'.json').read_text())
    assert manifest['artifacts'][a.elf.name]==elf_hash,'ELF differs from its frozen manifest'
    assert manifest['artifacts'][Path(identity['path']).name]==identity['sha256'],'ELF/ROM pair does not match this run'
    nm=subprocess.check_output(['/opt/devkitpro/devkitARM/bin/arm-none-eabi-nm','-S',str(a.elf)],text=True)
    symbols={}
    for line in nm.splitlines():
        fields=line.split()
        if len(fields)==4:symbols[fields[3]]=(int(fields[0],16),int(fields[1],16))
    def symbol(name):
        found=[value for key,value in symbols.items() if key==name or re.search(r'L\d+'+name+r'E$',key)]
        assert len(found)==1,(name,found)
        return found[0]
    names=('logCount','logHead','logSequence','logLine','logSeq','logVb','logTick','renderCount','renderTotalUs','rasterTotalUs','groundUs','vblankCount','interior')
    loc={name:symbol(name) for name in names}
    capacity=loc['logVb'][1]//4;stride=loc['logLine'][1]//capacity
    assert capacity==32 and stride==160,(capacity,stride)
    assert loc['interior'][1]==28 # gameCaseInterior.h: Motion, seven 32-bit fields
    notes={};samples={}
    for path in sorted((a.run/'states').glob('cost-*/state.mst'),key=lambda p:int(p.parent.name.split('-')[1])):
        frame=int(path.parent.name.split('-')[1]);st=MelonState(path)
        # The rig documents this static layout for all 13.x states. These
        # counters need RAM, not the optional full GPU/register field schema.
        tag,offset,size=STATIC['main_ram'];ram=bytes(st.section(tag)[offset:offset+size])
        assert len(ram)==size
        dtcm_base,dtcm_size=st.dtcm_base()
        # These linked BSS symbols are in main RAM, outside the TCM overlay.
        # Read that immutable region once instead of copying 16 MiB per word.
        for address,size in loc.values():
            assert 0x02000000<=address and address+size<=0x02000000+len(ram)
            assert address+size<=dtcm_base or address>=dtcm_base+dtcm_size
        def read_bytes(name,offset,size):
            address=loc[name][0]-0x02000000+offset
            return ram[address:address+size]
        def read(name,index=0):return int.from_bytes(read_bytes(name,4*index,4),'little')
        count,head=read('logCount'),read('logHead');assert count<=capacity and head<capacity
        sample={'frame':frame,'vb':read('vblankCount'),'sequence':read('logSequence'),
            'count':read('renderCount'),'render_us':read('renderTotalUs'),
            'raster_us':read('rasterTotalUs'),'shadow_us':read('groundUs'),
            'interior':{'view':read('interior',0),'selected':read('interior',1),
                'hinge':read('interior',3),'extraction':read('interior',4)}}
        assert sample['count']<300,sample
        for i in range(count):
            slot=(head+i)%capacity;seq=read('logSeq',slot)
            raw=read_bytes('logLine',slot*stride,stride).split(b'\0')[0].decode('utf-8',errors='replace').strip()
            note={'sequence':seq,'vb':read('logVb',slot),'tick':read('logTick',slot),'raw':raw}
            if seq in notes:assert notes[seq]==note,('inconsistent snapshot',seq)
            notes[seq]=note
        samples[frame]=sample
    assert samples,'no cost snapshots'
    batches=[]
    for note in sorted(notes.values(),key=lambda n:n['sequence']):
        if 'case: draw' not in note['raw']:continue
        values={k:int(v) for k,v in re.findall(r'\b(mean|max|raster|shadow|shadowpx|frames)=(\d+)',note['raw'])}
        assert values['frames']==300
        batches.append(dict(note,**values))
    measured={}
    for kind,first,last in [('manual',2400,4200),('card',5800,7600)]:
        if a.item not in ('both',kind):continue
        start,end=samples[first],samples[last]
        assert not any(first<=edge['frame']<last for edge in inputs),(kind,'input inside steady interval')
        expected={'view':2,'selected':0 if kind=='manual' else 1,'hinge':4096,'extraction':4096}
        for frame,sample in samples.items():
            if first<=frame<=last:assert sample['interior']==expected,(kind,frame,sample['interior'])
        missing=[seq for seq in range(start['sequence']+1,end['sequence']+1) if seq not in notes]
        assert not missing,(kind,'lost RAM log sequences',missing)
        wrapped=[b for b in batches if start['sequence']<b['sequence']<=end['sequence']]
        draws=len(wrapped)*300+end['count']-start['count'];assert draws>0
        row={'capture_frames':[first,last],'vblank_interval':[start['vb'],end['vb']],
            'completed_draws':draws,'wrapped_batches':len(wrapped),'missing_sequences':0,
            'mean_rounding_bound_us':len(wrapped)*299/draws}
        for key,note_key in [('render_us','mean'),('raster_us','raster'),('shadow_us','shadow')]:
            total=sum(b[note_key]*300 for b in wrapped)+end[key]-start[key]
            row[key]=total/draws
        measured[kind]=row
    result={'rom':identity,'elf':str(a.elf),'elf_sha256':elf_hash,
        'method':'existing ARM9 counters plus recovered 300-draw wraps; every log sequence in each steady interval accounted for',
        'measurements':measured,'samples':list(samples.values()),'case_batches':batches}
    a.out.write_text(json.dumps(result,indent=2)+'\n')
    for kind,row in measured.items():print(f"PASS {kind}: {row['completed_draws']} draws, {row['render_us']/1000:.3f} ms mean, no missing RAM log sequences")

if __name__=='__main__':main()
