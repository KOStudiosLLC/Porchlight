#!/usr/bin/env python3
"""One unmodified AM entry/resume observed without debugger stops."""
from pathlib import Path
import os,sys,json,time,subprocess
kit=Path(os.environ['NATIVE_TOOLS']);sys.path.insert(0,str(kit))
from common import PrivateRun,parser,sha,dump,ROOT,run
from overlay import filesystem,path
p=parser('home-input-observer');p.add_argument('--profile',type=Path,required=True);p.add_argument('--packet',type=Path,required=True);args=p.parse_args()
profile=json.loads(args.profile.read_text());assert sha(args.build)==profile['bootstrap_sha256']
def records(prefix):
 f=prefix.with_suffix('.jsonl');result=[]
 if not f.exists():return result
 for row in f.read_text().splitlines():
  try:result.append(json.loads(row))
  except json.JSONDecodeError:break # writer may be between two chunks
 return result
def wait_for(session,prefix,predicate,label,seconds=45):
 end=time.monotonic()+seconds
 while time.monotonic()<end:
  if session.proc.poll() is not None:raise RuntimeError('Observer emulator exited: '+label)
  data=records(prefix)
  if predicate(data):return data
  time.sleep(.05)
 raise RuntimeError('Timed out waiting for '+label)
old=os.environ.get('MELONDS_HOME_OBSERVER');host=[]
try:
 with PrivateRun(args) as s:
  prefix=s.out/'observer';subprocess.run([sys.executable,str(Path(__file__).with_name('make-am-config.py')),str(args.packet),str(prefix)],check=True,stdout=subprocess.DEVNULL)
  os.environ['MELONDS_HOME_OBSERVER']=str(prefix.with_suffix('.cfg'))
  fs=filesystem(s.fixture/'image.bin')
  try:
   for item in profile['sd_files']:
    src=Path(item['source']);assert sha(src)==item['sha256'];s.sources[str(src.resolve())]=item['sha256'];rel=Path(item['destination'].lstrip('/'));path(fs,rel.parent,True);dest=path(fs,rel)
    if fs.exists(dest):fs.remove(dest)
    fs.writebytes(dest,src.read_bytes());assert fs.readbytes(dest)==src.read_bytes()
  finally:fs.close()
  s.launch()
  for attempt in range(30):
   if 'START' in s.ocr('game-ready').upper():break
   time.sleep(1)
  else:raise RuntimeError('Title not visible')
  def chord(direction):
   host.append({'event':'suspend_'+direction+'_dispatch_begin','host':time.monotonic()});run([ROOT/'bin/chord',s.runtime['pid'],direction,'12,125,49']);host.append({'event':'suspend_'+direction+'_dispatch_end','host':time.monotonic()});dump(s.out/'host-input.json',host)
  chord('down')
  try:wait_for(s,prefix,lambda es:any(e.get('name')=='suspend_keys_sampled' for e in es),'guest suspend sample')
  finally:chord('up')
  data=wait_for(s,prefix,lambda es:any(e.get('words',{}).get('cardMotion')==2 for e in es),'resting card')
  resting=max(e['frame_index'] for e in data if e['type']=='state')
  wait_for(s,prefix,lambda es:any(e.get('frame_index',-1)>=resting+12 for e in es),'twelve held-pose frames')
  host.append({'event':'resume_dispatch_begin','host':time.monotonic()});s.key(6,120,.1);host.append({'event':'resume_dispatch_end','host':time.monotonic()});dump(s.out/'host-input.json',host)
  data=wait_for(s,prefix,lambda es:any(e['type']=='complete' for e in es),'complete frame sequence',60)
  required=['suspend_keys_sampled','suspend_mutex_commit','igm_entry','resident_begin','owner_reveal','resume_keys_sampled','resume_action_store','owner_return','igm_return_to_engine']
  missing=[n for n in required if not any(e.get('name')==n for e in data)];assert not missing,missing
  frames=[e for e in data if e['type']=='frame'];assert prefix.with_suffix('.rgba').stat().st_size==len(frames)*2*256*192*4
  last=[e for e in data if e['type']=='state'][-1]['words'];assert last['cardBad']==0 and last['cardActive']==0 and last['cardRestores']==1,last
  s.capture('returned');dump(s.out/'result.json',{'status':'CAPTURE_COMPLETE_NOT_VISUAL_ACCEPTANCE','frames':len(frames),'guest_bootstrap':sha(args.build),'card':last,'required_sites_observed':required,'note':'Actual scanout classification and native timer calibration are separate; host dispatch times are intervals, not guest sample timestamps'})
finally:
 if old is None:os.environ.pop('MELONDS_HOME_OBSERVER',None)
 else:os.environ['MELONDS_HOME_OBSERVER']=old
