"""Bounded native A1 dialog or guard-refusal check on a private fixture."""
from pathlib import Path
import sys,json,time
P=Path(__file__).resolve().parents[1]; K=P.parent/'ds/agent-coordination-20260916/tools/native';sys.path.insert(0,str(K))
from common import *
from menu_tool import stop
p=parser('home-card-smoke');p.add_argument('--profile',type=Path,required=True);p.add_argument('--guard',action='store_true');p.add_argument('--interrupt',choices=['b','home']);p.add_argument('--interrupt-delay',type=float,default=.6);p.add_argument('--guest-frame',type=int);a=p.parse_args()
profile=json.loads(a.profile.read_text());result={}
with PrivateRun(a) as s:
 from overlay import filesystem,path
 fs=filesystem(s.fixture/'image.bin')
 try:
  for item in profile['sd_files']:
   source=Path(item['source']);assert sha(source)==item['sha256']
   rel=Path(item['destination'].lstrip('/'));path(fs,rel.parent,True);dest=path(fs,rel)
   if fs.exists(dest):fs.remove(dest)
   fs.writebytes(dest,source.read_bytes());assert fs.readbytes(dest)==source.read_bytes()
 finally:fs.close()
 s.launch()
 for _ in range(30):
  if 'START' in s.ocr('ready').upper():break
  time.sleep(1)
 else:raise RuntimeError('Game title absent')
 def read(g=None):
  own=g is None
  if own:g=stop(a.port)
  try:
   return dict(card={k:int.from_bytes(g.mem(int(v,0),4),'little') for k,v in profile['card_symbols'].items()},resident=g.mem(0x2800000,60).hex(),display=g.mem(0x2af0400,352).hex())
  finally:
   if own:g.detach()
 if a.guard:
  address=0x280101c # eighth word of the first checked interval
  g=stop(a.port)
  try:
   old=g.mem(address,1);assert g.cmd(f'M{address:x},1:{old[0]^1:02x}')=='OK'
  finally:g.detach()
  result['corruption']={'address':hex(address),'old':old.hex()}
 if a.interrupt:
  rec=subprocess.Popen([str(K/'bin/record-native'),s.runtime['wid'],str(s.fixture/'motion-capture'),'8'],stdout=(s.out/'capture.log').open('w'),stderr=subprocess.STDOUT)
  time.sleep(.3)
  if a.guest_frame:
   from rsp import RSP
   g=stop(a.port);address=int(profile['card_symbols']['cardMotionFrame'],0)
   try:
    assert g.cmd(f'Z2,{address:x},4')=='OK'
    g.send('c')
    run([K/'bin/chord',s.runtime['pid'],'down','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(.12)
    run([K/'bin/chord',s.runtime['pid'],'up','12,125,49'],stdout=subprocess.DEVNULL)
    end=time.monotonic()+30
    while time.monotonic()<end:
     packet=g.packet(1)
     if not packet or packet[:1] not in ('S','T'):continue
     frame=int.from_bytes(g.mem(address,4),'little')
     mode=int.from_bytes(g.mem(int(profile['card_symbols']['cardMotion'],0),4),'little')
     if mode==1 and frame>=a.guest_frame:
      result['guest_trigger']={'frame':frame,'keys':int.from_bytes(g.mem(0x2a4001c,4),'little')};break
     g.send('c')
    else:raise RuntimeError('Guest shrink frame was not reached')
    assert result['guest_trigger']['keys']&644==0,'first Home chord not released in guest'
    assert g.cmd(f'z2,{address:x},4')=='OK'
    run([K/'bin/chord',s.runtime['pid'],'down','12,125,49'],stdout=subprocess.DEVNULL)
    g.send('c');time.sleep(.2)
    run([K/'bin/chord',s.runtime['pid'],'up','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(1.5)
    g.interrupt();result['interrupt']=read(g)
   finally:
    try:g.cmd(f'z2,{address:x},4')
    except Exception:pass
    g.detach()
    run([K/'bin/chord',s.runtime['pid'],'up','12,125,49'],stdout=subprocess.DEVNULL)
   result['resume_text']=s.ocr('interrupted-resume');dump(s.out/'result.json',result)
  else:
   run([K/'bin/chord',s.runtime['pid'],'down','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(.3)
   run([K/'bin/chord',s.runtime['pid'],'up','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(max(0,a.interrupt_delay-.3))
   if a.interrupt=='b':s.key(6,160,1.5)
   else:
    run([K/'bin/chord',s.runtime['pid'],'down','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(.2)
    run([K/'bin/chord',s.runtime['pid'],'up','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(1.5)
   result['interrupt']=read();result['resume_text']=s.ocr('interrupted-resume');dump(s.out/'result.json',result)
  assert rec.wait()==0,'capture failed'
  state=result['interrupt']['card'];assert 0<state['cardResumeAt']<33,('request missed shrink window',state)
  assert not state['cardActive'] and not state['cardBad'] and state['cardMotion']==5,state
  assert 'START' in result['resume_text'].upper(),'game did not return'
  result['status']='PASS';dump(s.out/'result.json',result)
  print('PASS',a.interrupt,'retargeted at guest frame',state['cardResumeAt'])
  sys.exit(0)
 run([K/'bin/chord',s.runtime['pid'],'down','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(3)
 run([K/'bin/chord',s.runtime['pid'],'up','12,125,49'],stdout=subprocess.DEVNULL);time.sleep(1)
 result['entered']=read();result['text']=s.ocr('home');dump(s.out/'result.json',result)
 if a.guard:
  status=int.from_bytes(bytes.fromhex(result['entered']['resident'])[36:40],'little')
  assert status==4,('guard not refused',status)
  proof=bytes.fromhex(result['entered']['resident'])
  assert int.from_bytes(proof[40:44],'little')==0,'payload entered despite bad guard'
  assert all(v==0xa55aa55a for v in result['entered']['card'].values()),'payload BSS changed despite early refusal'
 else:
  assert result['entered']['card']['cardActive']==1
  s.key(36,180,1);result['dialog_text']=s.ocr('close-dialog');result['dialog']=read()
  assert 'Cancel' in result['dialog_text'] and 'Close' in result['dialog_text'],'Close dialog absent'
  assert result['dialog']['card']['cardActive']==1 and not result['dialog']['card']['cardBad']
  s.key(6,180,1);result['cancel_text']=s.ocr('cancelled');result['cancel']=read()
  assert result['cancel']['card']['cardActive']==1 and not result['cancel']['card']['cardBad']
  assert 'Close game' not in result['cancel_text'],'Cancel failed'
  s.key(6,180,1.5);result['resume_text']=s.ocr('resumed');result['resume']=read()
  assert 'START' in result['resume_text'].upper()
  assert not result['resume']['card']['cardActive'] and not result['resume']['card']['cardBad']
 result['status']='PASS';dump(s.out/'result.json',result)
print('PASS', 'eighth-word guard refusal' if a.guard else 'rest/dialog/cancel/resume')
