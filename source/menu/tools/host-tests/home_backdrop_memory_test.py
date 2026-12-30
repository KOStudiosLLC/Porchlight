#!/usr/bin/env python3
"""Real case-stage producer and consumers with a single Home backdrop field."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import argparse, subprocess, importlib.util, tempfile
tmp=tempfile.TemporaryDirectory()
p=argparse.ArgumentParser();p.add_argument('--output',type=Path,default=Path(tmp.name)/'out',help='a new folder that keeps the files');a=p.parse_args()
r=Path(__file__).resolve().parents[2];src=r/'romsel_dsimenutheme/arm9/source';q=a.output.resolve();q.mkdir(parents=True,exist_ok=False)
spec=importlib.util.spec_from_file_location('slices',r/'tools/host-tests/system_text_layout_test.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
old=(r/'tools/host-tests/before/stageBackdrop.inc').read_text()   # before Home had one field of its own
current=(src/'graphics/ThemeTextures.cpp').read_text()
head=r'''
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include "stageCompose.h"
#include "gameCaseBackdrop.h"
using u8=uint8_t;using u16=uint16_t;using u32=uint32_t;using uint=unsigned;
static size_t liveBytes,peakBytes;static bool refuse;
struct Loan{void *p;size_t n;};static Loan loans[4];
void *operator new[](size_t n,const std::nothrow_t&)noexcept{
 if(refuse)return nullptr;void *p=malloc(n);assert(p);
 for(auto &l:loans)if(!l.p){l={p,n};liveBytes+=n;peakBytes=std::max(peakBytes,liveBytes);return p;}abort();
}
void operator delete[](void *p)noexcept{if(!p)return;for(auto &l:loans)if(l.p==p){liveBytes-=l.n;l={};break;}free(p);}
struct Settings{bool macroMode=false,showPhoto=false;} settings;Settings &ms(){return settings;}
struct Config{bool renderPhoto(){return false;}} config;Config &tc(){return config;}
static u16 fieldA[256*192],fieldB[256*192],background[256*192];
static u16 *_bgSubBuffer=fieldA,*_bgSubBuffer2=fieldB,*colorTable=nullptr;
static bool boxArtColorDeband,_bgSubLocked,_caseStageHeld,_stageBare,objectPhotoHidden;static int sent;
static bool _caseStageStraight,_caseStageAnew;static void (*behindArena)(u16*,u16*);   // the case that draws straight onto the stage is not in this check
static uint boxArtWidth,boxArtHeight,photoWidth=0,photoHeight=0;
static StageCompose::Covered caseCovered;
bool showLshoulder,showRshoulder;static u32 vblankCount=1000;
static bool hiddenVisit;static bool hgHwPreparing(){return hiddenVisit;}static bool homeMenuPreparing(){return hiddenVisit;}
static bool navTrace(){return false;}static u32 navTicks(){return 0;}static u32 navTicksToUs(u32 n){return n;}
static void navLogNote(const char*){}static void tonccpy(void*d,const void*s,size_t n){memcpy(d,s,n);}
static void stageChanged(){_stageBare=_caseStageHeld=false;caseCovered.valid=false;}
struct ThemeTextures{
 void resetGameCaseBackdrop();bool gameCaseBackdropReady()const;
 bool drawGameCase(const u16*,const u8*,int,int,const StageCompose::Damage*);
 bool drawObjectRect(const u16*,const u8*,int,int,int,int);
 bool drawObjectRectFrom(const u16*,const u8*,int,int,int,int,int,int,int,int,int,int,int);
 void caseComposeNote(){} void backdropRows(int); void gameCaseBackdropAhead();
 u32 beginCompose(){return 0;}
 void endCompose(u32,int,int,bool){++sent;}void endComposeRect(u32,int,int,int,int,bool){}
 const u16 *objectTopBorder(){return background;}
 void restoreBoxArtRectPixels(uint,uint,bool){stageChanged();memcpy(fieldA,background,sizeof(fieldA));memcpy(fieldB,background,sizeof(fieldB));}
 void drawShoulders(bool,bool){}
};
'''
tests=r'''
static uint64_t hash(const u16*p){uint64_t h=1469598103934665603ull;for(int i=0;i<256*192;++i){h^=p[i];h*=1099511628211ull;}return h;}
int main(){
 ThemeTextures t;static u16 pixels[GameCaseRaster::Pixels];static u8 alpha[GameCaseRaster::Pixels];
 for(int i=0;i<256*192;++i)background[i]=u16(0x8000|((i*37+i/256)&32767));
 for(int dual=0;dual<=1;++dual){
#ifdef HOME_GUEST
  if(dual)continue;
#endif
  caseBackdrop.reset();assert(!liveBytes);caseBackdropRows=0;caseBackdropUnavailable=false;_caseStageHeld=_stageBare=false;boxArtWidth=boxArtHeight=0;caseStageOffset=0;boxArtColorDeband=dual;objectPhotoHidden=false;caseCovered={};
  for(int step=0;step<72;++step){
   for(int y=0;y<GameCaseRaster::Height;++y)for(int x=0;x<GameCaseRaster::Width;++x){int i=y*GameCaseRaster::Width+x;pixels[i]=u16(0x8000|((i*13+step*41)&32767));alpha[i]=(x>32+step%20&&x<160&&y>20&&y<130)?(x+y+step)%32:0;}
   StageCompose::Damage damage;damage.everything();
   int presence=step<20?0:step<28?(step-19)*512:step>66?(72-step)*512:4096;
   int offset=step>=52&&step<=57?(step-52)*3:0;
   ++vblankCount;assert(t.drawGameCase(pixels,alpha,presence,offset,&damage));
   if(step==19)assert(caseBackdropRows==GameCaseRaster::Height);
   if(step==42){damage.clear();damage.add(StageCompose::Rect{20,20,60,60});assert(t.drawGameCase(pixels,alpha,4096,0,&damage));}
   if(step==43)assert(t.drawObjectRect(pixels,alpha,10,10,90,110));
   if(step==44)assert(t.drawObjectRectFrom(pixels,alpha,GameCaseRaster::Width,0,0,GameCaseRaster::Width,GameCaseRaster::Height,0,0,190,150,0,0));
   printf("PIX %d %d %016llx %016llx\n",dual,step,(unsigned long long)hash(fieldA),(unsigned long long)(dual?hash(fieldB):0));
  }
#ifdef HOME_GUEST
  assert(liveBytes==256*152*2);
#else
  assert(liveBytes==256*152*4);
#endif
 }
#ifdef NEW
 // An empty stage: the picture goes down once, the slices touch nothing, and the finished backdrop goes out once. What is made is the same.
 static u8 nothing[GameCaseRaster::Pixels];static u16 whole[2][256*192];
 for(int way=0;way<4;++way){
  boxArtColorDeband=
#ifdef HOME_GUEST
   false;
#else
   true;
#endif
  for(int i=0;i<256*192;++i)background[i]=u16(0x8000|((i*(53+way/2)+i/256)&32767));   // another theme
  t.resetGameCaseBackdrop();sent=0;int calls=0;
#ifndef HOME_GUEST
  if(way==1){                                                             // made ahead, behind a clip: nothing of it reaches the stage
   memset(fieldA,0x55,sizeof(fieldA));memset(fieldB,0x55,sizeof(fieldB));const uint64_t clip=hash(fieldA);int ticks=0;
   while(!t.gameCaseBackdropReady()){t.gameCaseBackdropAhead();assert(++ticks<=39);}
   t.gameCaseBackdropAhead();assert(!sent&&hash(fieldA)==clip&&hash(fieldB)==clip);assert(t.drawGameCase(pixels,nothing,4096,0,nullptr)&&sent==1);
  }
#endif
  while(!t.gameCaseBackdropReady()||!calls){
   if(way>=2&&calls==2){fieldA[60*256+128]^=0x155;stageChanged();const int was=sent;assert(t.drawGameCase(pixels,nothing,4096,0,nullptr));assert(sent==was+1);}   // somebody drew there: put down again
   else assert(t.drawGameCase(pixels,nothing,4096,0,nullptr));
   if(!t.gameCaseBackdropReady())assert(!memcmp(fieldA+20*256,background+20*256,152*512));
   assert(++calls<=5);
  }
  if(way==0)assert(calls<=5&&sent==2);
  if(!way)memcpy(whole[0],fieldA,sizeof(fieldA)),memcpy(whole[1],fieldB,sizeof(fieldB));
  else if(way==1)assert(!memcmp(whole[0]+20*256,fieldA+20*256,152*512)&&(!boxArtColorDeband||!memcmp(whole[1]+20*256,fieldB+20*256,152*512)));
  for(int y=0;y<152;++y)for(int x=0;x<256;++x){const int i=(y+20)*256+x;assert(fieldA[i]==GameCaseBackdrop::pixel(x,y,background[i],0));if(boxArtColorDeband)assert(fieldB[i]==GameCaseBackdrop::pixel(x,y,background[i],1));}
 }
#endif
 caseBackdrop.reset();assert(!liveBytes);caseBackdropRows=0;caseBackdropUnavailable=false;_caseStageHeld=_stageBare=false;boxArtColorDeband=false;refuse=true;
 assert(t.drawGameCase(pixels,alpha,4096,0,nullptr));assert(!caseBackdrop&&caseBackdropUnavailable&&!liveBytes);
 assert(t.drawGameCase(pixels,alpha,4096,0,nullptr));assert(!liveBytes);
#ifdef HOME_GUEST
 // Refused once is not refused for the visit: asked for again two seconds later, and not before.
 refuse=false;vblankCount+=120;assert(t.drawGameCase(pixels,alpha,4096,0,nullptr)&&!liveBytes);
 ++vblankCount;assert(t.drawGameCase(pixels,alpha,4096,0,nullptr)&&liveBytes==256*152*2);
#endif
 printf("PASS actual backdrop producer/fade/full/partial/damage/rect consumers and refused allocation; peak %zu\n",peakBytes);
}
'''
def slices(s):
 if s is old:return s
 ns=s[s.index('namespace {\nstd::unique_ptr<u16[]> caseBackdrop;'):s.index('void ThemeTextures::resetGameCaseBackdrop()')]
 bodies=[m.function(s,sig,sig) for sig in ['void ThemeTextures::resetGameCaseBackdrop()', 'void ThemeTextures::backdropRows(', 'void ThemeTextures::gameCaseBackdropAhead()', 'bool ThemeTextures::gameCaseBackdropReady()', 'static void fadeStageItcm(', 'bool ThemeTextures::drawGameCase(', 'bool ThemeTextures::drawObjectRect(', 'bool ThemeTextures::drawObjectRectFrom(']]
 return ns+'\n'+'\n'.join(bodies)
outputs={}
pixels=lambda label,home:[x for x in outputs[label].splitlines() if x.startswith('PIX ') and (not home or x.startswith('PIX 0 '))]
def run(label,s,flags,caught=False):
 d=q/label;d.mkdir();cpp=d/'case.cpp';cpp.write_text(head+slices(s)+tests)
 cmd=['clang++','-std=c++17']+([] if s is old else ['-DNEW'])+['-g','-O1','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(src),'-I'+str(r/'universal/include')]+flags
 with (d/'compile.log').open('w') as f:subprocess.run(cmd+[str(cpp),'-o',str(d/'case')],stdout=f,stderr=subprocess.STDOUT,check=True)
 with (d/'run.log').open('w') as f:rc=subprocess.run([str(d/'case')],stdout=f,stderr=subprocess.STDOUT).returncode
 outputs[label]=(d/'run.log').read_text();home=bool(flags)
 same=label=='old' or rc==0 and pixels(label,home)==pixels('old',home) and len(pixels(label,home))==(72 if home else 144)
 if caught:assert not same,label+' was not caught';print('PASS: caught:',label)
 else:assert rc==0 and same,(label,rc,outputs[label].splitlines()[-1]);print(label,outputs[label].splitlines()[-1])
H,HW=['-DHOME_GUEST'],['-DHOME_GUEST','-DHOME_GUEST_HW']
run('old',old,[]);run('ordinary',current,[]);run('home',current,H);run('home-on-the-screens',current,HW)
one='caseBackdrop.reset(new (std::nothrow) u16[size]);'
again='if (caseBackdropUnavailable && !caseBackdrop && u32(vblankCount) - refusedAt > 120)'
for label,a,b in [('home-asks-for-both-fields',one,'caseBackdrop.reset(new (std::nothrow) u16[size*2]);'),('refused-for-the-visit',again,'if (false)'),
 ('asked-again-every-frame',again,'if (caseBackdropUnavailable && !caseBackdrop)'),('drawn-over-and-not-put-down-again','_stageBare && caseBackdrop &&','caseBackdropRows && caseBackdrop &&'),
 ('every-slice-goes-to-the-screen','_stageBare && caseBackdrop &&','false && caseBackdrop &&'),
 ('backdrop-one-row-short','caseBackdropRows = endRow;','caseBackdropRows = endRow; if (endRow == Height) caseBackdrop[151 * 256 + 100] ^= 1;')]:
 assert current.count(a)==1,(label,current.count(a));run(label,current.replace(a,b),H,True)
print('PASS: Home 72 stage frames, painted and on the real screens, exactly match old one-field output; both-field pixels of the menu unchanged')
