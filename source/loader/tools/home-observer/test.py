#!/usr/bin/env python3
"""Exercise actual observer code with a minimal read-only emulator-state fixture."""
from pathlib import Path
import tempfile,subprocess,os,json
here=Path(__file__).resolve().parent
mock=r'''
#pragma once
#include <cstdint>
#include <memory>
namespace melonDS {
struct GPUStub {struct {bool IsRendererAccelerated()const{return false;}} GPU3D;unsigned VCount=42;int FrontBuffer=0;std::unique_ptr<uint32_t[]> Framebuffer[2][2];};
struct NDS {uint64_t ARM7Timestamp=123,ARM9Timestamp=246;unsigned ARM9ClockShift=1,NumFrames=10;uint8_t ram[16]={7};uint8_t*MainRAM=ram;unsigned MainRAMMask=15;GPUStub GPU;};
struct ARM {unsigned Num=1,CPSR=0x20,CurInstr=0xabcd,R[16]{};melonDS::NDS& NDS;};
}
'''
main=r'''
#include "HomeObserver.h"
#include "Mock.h"
using namespace melonDS;
int main(int argc,char**argv){NDS n;for(auto& pair:n.GPU.Framebuffer)for(auto&f:pair){f=std::make_unique<uint32_t[]>(256*192);f[0]=0x11223344;}
ARM a{1,0x20,0xabcd,{},n};a.R[15]=0x1004;a.R[2]=2;
if(argc>1&&argv[1][0]=='p'){HomeObserveInstruction(a);return 9;}
HomeObserveFrame(n,100);a.R[2]=1;HomeObserveInstruction(a);a.R[2]=2;
if(argc>1&&argv[1][0]=='o')a.CurInstr=0xbad;
HomeObserveInstruction(a);n.NumFrames++;HomeObserveFrame(n,200);n.NumFrames++;HomeObserveFrame(n,300);
return HomeObserverEnabled?8:0;}
'''
with tempfile.TemporaryDirectory(prefix='home-observer-test-') as tmp:
 p=Path(tmp);(p/'Mock.h').write_text(mock)
 for name in ('ARM.h','NDS.h','GPU.h'):(p/name).write_text('#include "Mock.h"\n')
 (p/'main.cpp').write_text(main)
 subprocess.run(['clang++','-std=c++17','-O1','-fsanitize=address,undefined','-I'+str(p),'-I'+str(here),str(here/'HomeObserver.cpp'),str(p/'main.cpp'),'-o',str(p/'test')],check=True)
 for case in ('ok','opcode','preframe'):
  prefix=p/case;config=p/(case+'.cfg');config.write_text(f'output {prefix}\nframes 3\npoint 1 1000 2 abcd 2 ff 2 1 sample\nword 02000000 state\n')
  env=dict(os.environ,MELONDS_HOME_OBSERVER=str(config));args=[] if case=='ok' else [case]
  r=subprocess.run([str(p/'test'),*args],env=env,capture_output=True,text=True)
  if case!='ok':assert r.returncode==2 and 'HOME OBSERVER FAIL' in r.stderr,(case,r.returncode,r.stderr);continue
  assert r.returncode==0,r.stderr
  events=[json.loads(s) for s in prefix.with_suffix('.jsonl').read_text().splitlines()]
  frames=[e for e in events if e['type']=='frame'];points=[e for e in events if e['type']=='point']
  assert [f['cycles'] for f in frames]==[100,200,300] and frames[0]['pretrigger']
  assert len(points)==1 and points[0]['cycles']==123 and points[0]['pc']==0x1000
  assert events[-1]=={'type':'complete','frames':3,'events':1}
  assert [e['words'] for e in events if e['type']=='state']==[{'state':7},{'state':7}]
  assert prefix.with_suffix('.rgba').stat().st_size==3*2*256*192*4
  r=subprocess.run([str(p/'test')],env=env,capture_output=True,text=True)
  assert r.returncode==2 and 'output exists' in r.stderr
print('PASS: actual observer trigger/filter, pre-input frame, all frames, exact clocks/PC, completion, wrong-opcode/no-preframe/existing-output refusal (ASan/UBSan)')
