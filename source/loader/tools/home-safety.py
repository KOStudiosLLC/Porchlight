from pathlib import Path
import sys,argparse,json,time,subprocess,struct
import numpy as np
from PIL import Image
P=Path(__file__).resolve().parents[1];K=P.parent/'ds/agent-coordination-20260916/tools/native';sys.path.insert(0,str(K))
from common import *
from menu_tool import stop
p=parser('home-safety');p.add_argument('--profile',type=Path);p.add_argument('--card',action='store_true');p.add_argument('--visible-label',default='Paused');p.add_argument('--corruption-address',type=lambda v:int(v,0),required=True);a=p.parse_args()
variant=a.build.resolve().parent.name
def chord(s,d):run([K/'bin/chord',s.runtime['pid'],d,'12,125,49'],stdout=subprocess.DEVNULL)
def glass_state():
 g=stop(a.port)
 try:
  sy=profile['glass_symbols']
  return {k:int.from_bytes(g.mem(int(sy[k],0),1 if k in ('state','view') else 4),'little') for k in ('glassActive','state','view','page','cursor')}
 finally:g.detach()
def card_state():
 g=stop(a.port)
 try:
  sy=profile['card_symbols']
  return {k:int.from_bytes(g.mem(int(v,0),4),'little') for k,v in sy.items()}
 finally:g.detach()
def enter(s,label):
 run([K/'bin/focus',s.runtime['pid']],stdout=subprocess.DEVNULL)
 chord(s,'down');time.sleep(1.5+(profile.get('home_settle_seconds',0) if a.profile else 0))
 before=card_state() if a.card else None
 if a.profile and profile.get('glass_symbols'):
  end=time.monotonic()+6
  while True:
   before=glass_state()
   if not before['glassActive'] or before['state']==2:break
   if time.monotonic()>end:raise RuntimeError('Under glass entry did not settle')
   time.sleep(.25)
 held=s.ocr(label+'-held');chord(s,'up');time.sleep(1.2);text=s.ocr(label)
 after=card_state() if a.card else glass_state() if before is not None else None
 return {'held':held,'released':text,'held_state':before,'released_state':after}
def resume(s,label):
 run([K/'bin/focus',s.runtime['pid']],stdout=subprocess.DEVNULL)
 s.key(6,350,1.5);text=s.ocr(label)
 if 'START' not in text.upper():raise RuntimeError('Game title not restored: '+label)
 first=s.capture(label+'-motion1')
 def top(p):
  im=Image.open(p).convert('RGB');header=im.height-im.width*3//2
  return np.asarray(im.crop((0,header,im.width,header+im.width*3//4)).resize((256,192)))[20:180]
 changed=0
 observations=[]
 for n,delay in enumerate((.17,.41,.73),2):
  time.sleep(delay);second=s.capture(label+'-motion'+str(n))
  changed=int(np.count_nonzero(np.any(top(first)!=top(second),axis=2)))
  observations.append({'delay':delay,'changed':changed})
  if changed>=10:break
 if changed<10:
  g=stop(a.port)
  try:dump(s.out/(label+'-no-motion-evidence.json'),{'samples':observations,'display':g.mem(0x2af0400,352).hex(),'pc':hex(g.regs()[15])})
  finally:g.detach()
  raise RuntimeError('No native game animation after '+label)
 return {'text':text,'changed_top_pixels':changed,'motion_samples':observations}
r={'variant':variant,'cycles':[]}
with PrivateRun(a) as s:
 if a.profile:
  from overlay import filesystem,path
  profile=json.loads(a.profile.read_text());fs=filesystem(s.fixture/'image.bin')
  try:
   for item in profile['sd_files']:
    source=Path(item['source'])
    if sha(source)!=item['sha256']:raise RuntimeError('Staged asset mismatch')
    rel=Path(item['destination'].lstrip('/'));path(fs,rel.parent,True);dest=path(fs,rel)
    if fs.exists(dest):fs.remove(dest)
    fs.writebytes(dest,source.read_bytes())
    if fs.readbytes(dest)!=source.read_bytes():raise RuntimeError('Asset copy mismatch')
  finally:fs.close()
 s.launch()
 for _ in range(30):
  if 'START' in s.ocr('ready').upper():break
  time.sleep(1)
 else:raise RuntimeError('Game not ready')
 address=a.corruption_address
 g=stop(a.port);original=g.mem(address,1);assert g.cmd(f'M{address:x},1:{original[0]^1:02x}')=='OK';g.detach()
 e=enter(s,'corrupt-home');g=stop(a.port);status=int.from_bytes(g.mem(0x2a4002c,4),'little');reason=g.mem(0x2a40044,64).split(b'\0')[0].decode(errors='replace');g.detach()
 r['corruption']={'address':hex(address),'original':original.hex(),'status':status,'reason':reason,**e};dump(s.out/'result.json',r)
 if status!=3 or reason!='theme missing' or 'Paused' in e['released']:raise RuntimeError('Damaged theme was not refused on diagnostic surface')
 r['corruption']['resume']=resume(s,'corrupt-resume')
 g=stop(a.port);assert g.cmd(f'M{address:x},1:'+original.hex())=='OK';g.detach();dump(s.out/'result.json',r)
 print(variant,'one-byte damage refused and game resumed',flush=True)
 for i in range(1,11):
  rec=None
  if i==1 and a.profile and (profile.get('glass_symbols') or 'cardMotion' in profile.get('card_symbols',{})):
   rec=subprocess.Popen([str(K/'bin/record-native'),str(s.runtime['wid']),str(s.fixture/'transition-capture'),'12'],stdout=(s.out/'capture.log').open('w'),stderr=subprocess.STDOUT);time.sleep(.3)
  e=enter(s,f'home-{i:02}')
  if a.card:
   if e['released_state']['cardActive']!=1 or e['released_state']['cardBad']!=0:raise RuntimeError('Card did not open cleanly: '+str(e['released_state']))
  elif a.visible_label not in e['released']:raise RuntimeError('Restored theme failed to open')
  if a.profile and profile.get('glass_symbols'):
   g=stop(a.port);sy=profile['glass_symbols'];d=g.mem(int(sy['glassCapture'],0),16);active=int.from_bytes(g.mem(int(sy['glassActive'],0),4),'little');g.detach()
   e['capture']={'active':active,'descriptor':d.hex(),'status':d[15]}
   if active!=1 or d[15]!=0:raise RuntimeError('Under glass capture did not succeed')
  # Compare guest menu state; OCR cannot identify a view during the travelling band.
  if a.card:
   e['held_hotkey_same_view']=e['held_state']['cardActive']==e['released_state']['cardActive']==1
  elif e['held_state'] is not None:
   e['held_hotkey_same_view']=all(e['held_state'][k]==e['released_state'][k] for k in ('view','page','cursor'))
  else:e['held_hotkey_same_view']=('Browse' in e['held'] and 'Browse' in e['released'])
  if not e['held_hotkey_same_view']:raise RuntimeError('Held entry hotkey changed the Home view')
  e['resume']=resume(s,f'resume-{i:02}')
  if a.card:
   e['after_resume']=card_state()
   if e['after_resume']['cardActive'] or e['after_resume']['cardBad']:raise RuntimeError('Card state failed to restore')
  if rec and rec.wait()!=0:raise RuntimeError('Native capture failed')
  e['cycle']=i;r['cycles'].append(e);dump(s.out/'result.json',r);print(variant,'entry/resume',i,'PASS',flush=True)
 g=stop(a.port)
 try:
  dump(s.out/'counters.json',{'descriptor':g.mem(0x2800000,60).hex(),'display':g.mem(0x2af0400,256).hex()})
  with (s.out/'arena.bin').open('wb') as f:
   for offset in range(0,0x300000,256):f.write(g.mem(0x2800000+offset,256))
 finally:g.detach()
 r['status']='PASS';dump(s.out/'result.json',r)
print(variant,'closed',flush=True)
