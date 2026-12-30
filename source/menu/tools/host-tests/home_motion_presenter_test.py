#!/usr/bin/env python3
"""Exercise real presenter control flow with deterministic display callbacks."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
source = (ROOT / 'universal/home_guest/runtime/hgVideo.c').read_text()
tmp = tempfile.TemporaryDirectory()   # HOME_MOTION_TEST_OUT keeps the files
out = Path(os.environ.get('HOME_MOTION_TEST_OUT') or tmp.name)
out.mkdir(parents=True, exist_ok=True)

def function(signature):
    start=source.index(signature);begin=source.index('{',start);depth=0
    for end in range(begin,len(source)):
        depth+=(source[end]=='{')-(source[end]=='}')
        if not depth:return source[start:end+1]
    raise AssertionError(signature)

import re
def line(pattern):
    found=re.findall(pattern,source,re.M);assert len(found)==1,(pattern,found);return found[0]
storage=line(r'^static u16 s_lowerStorage\[.*?;')+'\n'+line(r'^static u16 \*const s_frameOther.*?;|^#define s_frameOther .*')

harness=r'''
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <initializer_list>
#include "homeGuestRuntime.h"
#include "hgHomeMotion.h"
#include "hgHomePixels.h"
using u16=uint16_t;using u32=uint32_t;
constexpr unsigned HG_PRESENT_LAST_LINE=244;
u32 REG_VCOUNT=192;
volatile u32 __hg_vblank_count=0;
volatile u32 hgVisit[128];
u16 s_frame[256*192],*s_motionHome=nullptr,s_still[HG_HOME_BASE_CUT_PIXELS];
const u16 *s_lowerView=nullptr,*s_motionSource=nullptr;
bool s_aBelow=false,s_twoScreens=false;
u16 cardShown[256*192],lowerShown[256*192],paused[256*192],menuTop[256*192],menuBottom[256*192];
u16 expected[256*192],lowerBase[256*192];
HgHomeMotion s_motion;
struct { bool mainOnTop=false; } __hg_vv;
bool s_motionPrepared=false,s_motionEnabled=false,s_resumeMotion=false,s_pending[2]={};
u32 s_resumeDetail=0,s_published=0,s_publishedOther=0,s_firstShownVblank=0;
u32 hgHomeEntryMode=0,hgHomeMotionProgress=0,hgHomeMotionPairs=0,hgHomeMotionLate=0,s_presentFirst=0;
u32 hgHomeMotionTrace[16][6]={},hgHomeMotionTraceCount=0;
u32 clipGeneration=0,clipPresentation=0,lastClip=0,lastMoving=0,moveGeneration=0;
u32 nowLine(){return __hg_vblank_count*263+REG_VCOUNT-192;}
struct { bool valid; } s_snap[2];
volatile HgPresenterStats __hg_presenter;
u32 s_landingStep=0;bool s_landingActive=false,s_cardVisible=true;
bool asked=false,captured=true,otherReady=true;u32 cardVb=0,lastPairVb=0,requestAt=0;
HomeGuestBoot boot;
struct Complete{};
const HomeGuestBoot *hgBoot(){return &boot;}
bool hgOtherReady(){return otherReady;}
const u16 *hgPausedFrame(){return captured?paused:nullptr;}
void render(bool sub,u16 *out){memcpy(out,sub?menuTop:menuBottom,HGA_FRAME_BYTES);}
bool hgLeaveRequested(){return asked;}
void hgRequestLeave(uint32_t code,uint32_t detail){assert(code==HGA_EXIT_RESUME&&detail==123);asked=true;}
void hgLeaveIfSafe(){assert(__hg_vblank_count>lastPairVb);throw Complete{};}
void hgExit(uint32_t,uint32_t){assert(false);abort();}
// The card (physical top) goes first, the lower picture in the same VBlank. The screen that takes
// engine A's picture shows every pixel; the other one only those with bit 15.
u32 publish(bool card,bool other,const u16 *p){
    const bool moving=s_motion.active;
    if(moving){
        assert(!s_resumeMotion && REG_VCOUNT>=192 && REG_VCOUNT<=200);
        if(card)hc_card_compose(expected,menuTop,s_motionSource,s_motion.prepared);
        else{
            assert(!s_twoScreens||cardVb==__hg_vblank_count);
            for(int i=0;i<256*192;++i)lowerBase[i]=menuBottom[i]|0x8000;
            hc_lower_compose(expected,lowerBase,s_motion.prepared,lowerBase[0],1);
        }
        for(int i=0;i<256*192;++i){
            if(other){assert(p[i]&0x8000);assert(p[i]==(expected[i]|0x8000));}
            else assert(p[i]==expected[i]);
        }
    }
    if(card)cardVb=__hg_vblank_count;
    lastPairVb=__hg_vblank_count;memcpy(card?cardShown:lowerShown,p,HGA_FRAME_BYTES);return 1;
}
u32 hgTopPublish(const u16 *p){return publish(!s_aBelow,false,p);}
u32 hgOtherPublish(const u16 *p){assert(s_twoScreens);return publish(s_aBelow,true,p);}
extern "C" bool hgVideoRequestResume(uint32_t);
void threadWaitForVBlank(){
    ++__hg_vblank_count;assert(__hg_vblank_count<90);
    REG_VCOUNT=__hg_vblank_count==1?201:192;
    if(__hg_vblank_count==requestAt)assert(hgVideoRequestResume(123));
}
'''+storage+r'''
// The rounds at rest have their own check; they leave a picture only for a screen that can show it.
void composeRound(){render(true,s_frame);render(false,s_frameOther);for(int i=0;i<2;++i)s_pending[i]=s_twoScreens||i==int(s_aBelow);}
'''
parts=[function(sig) for sig in ['static bool available(', 'static u32 publishPhysical(', 'static void opaqueCard(',
    'bool hgVideoMotionBusy(', 'void hgVideoBeginEntry(', 'bool hgVideoRequestResume(',
    'static void prepareMotionBase(', 'static void composeMotion(', 'static void presentMotion(', 'static bool movingNow(',
    'static void presentPending(', 'static int presenterMain(']]
code='\n'.join(parts).replace('s_motionHome=malloc(','s_motionHome=(u16 *)malloc(')   # C's own conversion
tests=r'''
void run(u32 request,bool gameAbove,bool capture,bool two){
    s_motionPrepared=s_motionEnabled=s_resumeMotion=false;s_pending[0]=s_pending[1]=false;
    s_published=s_publishedOther=s_firstShownVblank=s_presentFirst=0;
    hgHomeMotionProgress=hgHomeMotionPairs=hgHomeMotionLate=hgHomeMotionTraceCount=0;
    __hg_vblank_count=cardVb=lastPairVb=0;asked=s_landingActive=false;s_landingStep=0;requestAt=request;
    REG_VCOUNT=192;memset((void *)hgVisit,0,sizeof(hgVisit));
    memset(cardShown,0,sizeof(cardShown));memset(lowerShown,0,sizeof(lowerShown));
    boot.displayFlags=gameAbove?HGA_DISP_ENGINE_A_TOP:0;captured=capture;otherReady=two;
    hgVideoBeginEntry();
    assert(hgHomeEntryMode==(!two?4u:!capture?2u:gameAbove?1u:3u)&&hgVisit[HV_entry]==hgHomeEntryMode);
    assert(!capture||s_motionSource==paused);
    try {presenterMain(nullptr);} catch(Complete&) {}
    free(s_motionHome);
    assert(asked&&s_motion.returning&&!s_motion.active&&s_motion.progress==0);
    const bool cardSeen=two||gameAbove;
    if(cardSeen)for(int i=0;i<256*192;++i)assert(cardShown[i]==(s_motionSource[i]|(gameAbove?0:0x8000)));
    assert(hgHomeMotionPairs>=1 && hgHomeMotionLate>=1 && hgVisit[HV_late_pairs]==hgHomeMotionLate);
    assert(s_published && s_publishedOther==(two?s_published:0));
    assert(hgVisit[two?HV_entry_pairs:HV_entry_solo]+hgVisit[two?HV_return_pairs:HV_return_solo]==hgHomeMotionPairs);
    assert(hgHomeMotionTraceCount==hgHomeMotionPairs && hgHomeMotionTraceCount<=16);
    for(u32 i=0;i<hgHomeMotionTraceCount;++i){
        auto &t=hgHomeMotionTrace[i];
        assert(t[0]<=t[1]&&t[1]<=t[2]&&t[2]<=t[3]&&t[3]<=t[4]);
    }
}
int main(){
    for(int i=0;i<256*192;++i){paused[i]=(i*11+7)&0xffff;menuTop[i]=0x8312;menuBottom[i]=(i*37+23)&0xffff;}
    for(int mode=0;mode<8;++mode)for(u32 request:{1u,4u,20u})run(request,mode&1,mode&2,mode&4);
    puts("PASS: actual presenter defers a late pair, reverses entry and rest, publishes both screens together, and retains exact endpoint through the next VBlank before exit; game above or below, with and without its picture, two screens or one");
}
'''
def run(tag,body,caught=False):
    cpp=out/(tag+'.cpp');exe=out/tag
    cpp.write_text(harness+'\n'+body+'\n'+tests)
    subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-missing-field-initializers',
                    '-fsanitize=address,undefined','-fno-sanitize-recover=all',
                    '-I'+str(ROOT/'universal/include'),'-I'+str(ROOT/'universal/home_guest/include'),
                    str(cpp),'-o',str(exe)],check=True)
    done=subprocess.run([str(exe)],capture_output=caught,text=True)
    if caught:
        assert done.returncode and 'Assertion failed' in done.stderr,tag+' was not caught';print('PASS: caught:',tag)
    else:assert done.returncode==0,tag
run('presenter',code)
for tag,old,new in [('late-pair-shown','line > 200u','line > 262u'),
                    ('pair-shown-after-the-press','\tif (s_resumeMotion) return;\n',''),
                    ('card-see-through-below','    opaqueCard(p);\n',''),
                    ('left-in-the-same-refresh','\t\tif (hgLeaveRequested()) {\n\t\t\thgLeaveIfSafe();\n\t\t\tcontinue;\n\t\t}\n\t\tif (hgVideoMotionBusy()) presentMotion();\n\t\telse presentPending();\n',
                     '\t\tif (hgVideoMotionBusy()) presentMotion();\n\t\telse presentPending();\n\t\tif (s_motion.returning && !s_motion.active) hgLeaveIfSafe();\n')]:
    assert code.count(old)==1,(tag,code.count(old))
    run(tag,code.replace(old,new),True)
