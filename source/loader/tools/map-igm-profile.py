#!/usr/bin/env python3
"""Draft IGM breakpoint relocation with instruction evidence; review before use."""
import sys,re,json,subprocess,difflib,hashlib
from pathlib import Path
from elftools.elf.elffile import ELFFile
old,new,profile,rom,out=map(Path,sys.argv[1:])
objdump='/opt/devkitpro/devkitARM/bin/arm-none-eabi-objdump'
def load(p):
 with p.open('rb') as f:
  elf=ELFFile(f); syms=sorted((s['st_value']&~1,s['st_size'],s.name) for s in elf.get_section_by_name('.symtab').iter_symbols() if s['st_info']['type']=='STT_FUNC' and s['st_size'])
 text=subprocess.check_output([objdump,'-d',str(p)],text=True);ins={}
 for l in text.splitlines():
  m=re.match(r'\s*([0-9a-f]+):\s+(?:[0-9a-f]{4,8}\s+)+(\S.*)',l)
  if m:ins[int(m[1],16)]=m[2]
 return syms,ins
os,oi=load(old);ns,ni=load(new);byname={n:(a,z) for a,z,n in ns}
with new.open('rb') as f:
 elf=ELFFile(f);thumb={s.name:bool(s['st_value']&1) for s in elf.get_section_by_name('.symtab').iter_symbols() if s['st_info']['type']=='STT_FUNC'}
def norm(s):
 s=s.split(';')[0].strip()
 s=re.sub(r'\b[0-9a-f]+ <([^>+]+)(?:\+[^>]+)?>',r'<\1>',s)
 s=re.sub(r'\[pc, #\d+\]', '[pc, #literal]',s)
 return s
p=json.loads(profile.read_text());report=[];unresolved=[]
p.setdefault('extra_points',{'0x2f8a068':['resume frame returned',4]})
for group in ('entry_points','resume_points','extra_points'):
 for key,(label,kind) in list(p[group].items()):
  if label in ('arena scan2 start','arena scan2 end'):
   del p[group][key];continue
  addr=int(p.get('address_map',{}).get(key,key),0)
  if not 0x2f88000<=addr<0x2f91c00:continue
  hit=next(((a,z,n) for a,z,n in os if a<=addr<a+z),None)
  if not hit:unresolved.append((label,key,'no symbol'));continue
  a,z,n=hit
  if n not in byname:unresolved.append((label,key,n));continue
  na,nz=byname[n]
  x=[(v,oi[v]) for v in sorted(oi) if a<=v<a+z]; y=[(v,ni[v]) for v in sorted(ni) if na<=v<na+nz]
  index=next((i for i,t in enumerate(x) if t[0]==addr),None)
  match=None
  for b in difflib.SequenceMatcher(None,[norm(t[1]) for t in x],[norm(t[1]) for t in y],autojunk=False).get_matching_blocks():
   if b.a<=index<b.a+b.size:match=b.b+index-b.a;break
  if match is None:unresolved.append((label,key,n,x[max(0,index-2):index+3]));continue
  target=y[match][0];p.setdefault('address_map',{})[key]=hex(target);p[group][key][1]=2 if thumb[n] else 4
  report.append({'label':label,'old':key,'new':hex(target),'function':n,'old_context':x[max(0,index-2):index+3],'new_context':y[max(0,match-2):match+3]})
p['validation_intervals']=[i for i in p['validation_intervals'] if i['stage']!='Arena scan 2']
p['bootstrap_sha256']=hashlib.sha256(rom.read_bytes()).hexdigest();p['notes']='Relocated IGM profile: instruction-alignment draft, review profile-map.json before native use.'
out.write_text(json.dumps(p,indent=2)+'\n');out.with_name('profile-map.json').write_text(json.dumps({'mapped':report,'unresolved':unresolved},indent=2)+'\n')
print(json.dumps({'mapped':len(report),'unresolved':unresolved},indent=2))
if unresolved:raise SystemExit(1)
