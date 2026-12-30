#!/usr/bin/env python3
"""AM-only reviewed instruction sites. No cross-build address guessing."""
from pathlib import Path
from elftools.elf.elffile import ELFFile
import argparse,json,hashlib
p=argparse.ArgumentParser();p.add_argument('packet',type=Path);p.add_argument('prefix',type=Path);p.add_argument('--frames',type=int,default=600);a=p.parse_args();base=a.packet.resolve();prefix=a.prefix.resolve()
profile=json.loads((base/'profile.json').read_text());assert hashlib.sha256((base/'bootstrap.nds').read_bytes()).hexdigest()==profile['bootstrap_sha256']
assert json.loads((base/'source-revision.json').read_text())['source_commit']=='9f499a6','AM-only sites require source9f499a6'
paths={'7':base/'source/retail/cardenginei/arm7/build/cardenginei_arm7.elf','9':base/'source/retail/cardenginei/arm9_igm/build/cardenginei_arm9_igm.elf','r':base/'source/retail/homeresident/homeresident.elf'}
def instruction(key,pc,width):
 with paths[key].open('rb') as f:
  elf=ELFFile(f)
  for sec in elf.iter_sections():
   start=sec['sh_addr'];end=start+sec['sh_size']
   if start<=pc and pc+width<=end and sec['sh_type']!='SHT_NOBITS':return int.from_bytes(sec.data()[pc-start:pc-start+width],'little')
 raise ValueError(f'Unmapped instruction {key}:{pc:x}')
rows=[
 ('7',0x037e23d0,2,0x881b,2,0x284,0,1,'suspend_keys_sampled'),
 ('7',0x037e25a4,2,0xf000,-1,0,0,0,'suspend_mutex_commit'),
 ('9',0x02f8ce60,4,None,-1,0,0,0,'igm_entry'),
 ('r',0x02814d5c,2,None,-1,0,0,0,'resident_begin'),
 ('r',0x02814784,2,None,-1,0,0,0,'card_enter'),
 ('9',0x02f8c278,4,None,-1,0,0,0,'owner_reveal'),
 ('r',0x02813750,2,None,-1,0,0,0,'card_pose'),
 ('9',0x02f89e18,2,None,0,2,2,0,'resume_keys_sampled'),
 ('r',0x028132a0,2,0x5099,1,0xffffffff,1,0,'resume_action_store'),
 ('r',0x02813e90,2,None,0,0xffffffff,1,0,'resume_target_check'),
 ('9',0x02f8a980,2,None,-1,0,0,0,'owner_leave'),
 ('9',0x02f8bc3c,4,None,-1,0,0,0,'owner_return')]
rows.append(('9',0x02f88f68,4,None,-1,0,0,0,'igm_return_to_engine'))
# The base profile must agree with the reviewed AM resident and IGM addresses.
assert profile['card_symbols']['cardMotion']=='0x02a40188'
assert profile['address_map']['0x2f8cf58']=='0x2f8ce60'
lines=[f'output {prefix}',f'frames {a.frames}'];evidence=[]
for key,pc,width,expected,reg,mask,value,start,name in rows:
 op=instruction(key,pc,width)
 if expected is not None:assert op==expected,(name,hex(op))
 lines.append(f'point {1 if key=="7" else 0} {pc:x} {width} {op:x} {reg} {mask:x} {value:x} {start} {name}')
 evidence.append({'name':name,'pc':hex(pc),'opcode':hex(op),'width':width,'source_elf':str(paths[key])})
for name,addr in profile['card_symbols'].items():lines.append(f'word {int(addr,0):x} {name}')
lines.extend(['word 02a40020 owner_action','word 02a69c10 pending_action'])
config=prefix.with_suffix('.cfg');config.write_text('\n'.join(lines)+'\n')
prefix.with_suffix('.sites.json').write_text(json.dumps({'bootstrap_sha256':profile['bootstrap_sha256'],'sites':evidence,'note':'resume_action_store is pre-execution of actual T.action=RESUME store; not a later animation target or deferred owner handoff','elf_sha256':{k:hashlib.sha256(v.read_bytes()).hexdigest() for k,v in paths.items()}},indent=2)+'\n')
print(config)
