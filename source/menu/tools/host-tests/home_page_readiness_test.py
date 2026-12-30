#!/usr/bin/env python3
"""Exercise actual Home gate and footer completion against delayed commits."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess, tempfile
root = Path(__file__).resolve().parents[2]
def body(path, signature):
    text = (root / path).read_text(); start = text.index(signature)
    first = text.index('{', start); depth = 1; end = first + 1
    while depth:
        depth += (text[end] == '{') - (text[end] == '}'); end += 1
    return text[start:end]
footer = body('romsel_dsimenutheme/arm9/source/graphics/navFooter.cpp', 'bool navFooterCommitted()')
gate = body('romsel_dsimenutheme/arm9/source/homeGuest/menuHome.cpp', 'void homeMenuPageReady()')
source = r'''
#include <cassert>
namespace NavFooter { constexpr unsigned SettleFrames = 6; }
bool enabled=true,haveStaged=false,visible=false,stagedVisible=false;
int pending=-1; unsigned vblankCount=0,settleAt[3]={};
struct { bool settling; } lastInputs;
bool navFooterEnabled(){return enabled;}
''' + footer + r'''
enum { MARK_ROW, MARK_READY }; void mark(int){}
bool s_pageReady=false, queued=false, subQueued=false, s_leaving=false;
int waits=0,bgCalls=0,footerCalls=0,delay=0,late=0,entry=0,presenter=0,sound=0,spare=0;   // late: which of the three is
struct Texture { bool bgMainCommitQueued(){return queued;} bool bgSubCommitQueued(){return subQueued;} } texture;
Texture& tex(){return texture;}
void navBottomBgService(){++bgCalls;queued=late==0&&waits<delay;subQueued=late==1&&waits<delay;}
void navFooterService(bool initialComplete){assert(initialComplete);++footerCalls;haveStaged=true;visible=stagedVisible=true;lastInputs.settling=late==2&&waits<delay;for(auto &n:settleAt)n=vblankCount-NavFooter::SettleFrames;}
void swiWaitForVBlank(){++waits;++vblankCount; assert(waits<100);}
bool landing();
void ready(){assert(!queued&&!subQueued&&navFooterCommitted());}
void hgSpareMemory(){++spare;} void homeSoundOpen(){assert(presenter==1||landing());++sound;}
#ifdef HOME_GUEST_HW
// The visit on the real screens: lit by its own fade, the held game's card standing first; on the
// held game's tile the browse loop lands and lights it (s_landDue), else this call does.
#define HG_SAYS_ABI_MINOR 6
bool reopened=false; bool hgReopened(){return reopened;}
#define s_heldSelection s_pausedSelection   // one game waits, as in menuHome.cpp without QUICK_SWAP
int card=0,hgHwMenuBright[2]; bool preparing=false,s_pausedSelection=false,s_landDue=false,s_openDue=false;
void homeCardStand(){assert(!waits);++card;}
void ClearBrightness(){ready();hgHwMenuBright[0]=hgHwMenuBright[1]=7;}
void menuHomeShow(){ready();assert(card==1&&s_pageReady&&!hgHwMenuBright[0]&&!hgHwMenuBright[1]);assert((s_pausedSelection||reopened)&&!s_landDue&&!s_openDue);++presenter;}
bool landing(){return !s_pausedSelection&&!reopened&&s_landDue&&s_openDue;}
bool hgHwPreparing(){return preparing;}
void newVisit(int n){card=0;s_landDue=s_openDue=false;s_pausedSelection=n&1;preparing=n&2;reopened=n&4;}
#else
constexpr bool preparing=false;
void hgVideoBeginEntry(){ready();++entry;}
void hgVideoStartPresenter(){assert(entry==1);++presenter;}
bool hgVideoMotionBusy(){return false;}
void newVisit(int){}
bool landing(){return false;}
#endif
''' + gate + r'''
int main(){
 assert(!navFooterCommitted()); haveStaged=true; pending=0; assert(!navFooterCommitted());
 pending=-1; lastInputs.settling=true; assert(!navFooterCommitted());
 lastInputs.settling=false; stagedVisible=true; assert(!navFooterCommitted());
 visible=true; vblankCount=5; assert(!navFooterCommitted());
 vblankCount=6; assert(navFooterCommitted());
 settleAt[2]=1; assert(!navFooterCommitted()); vblankCount=7; assert(navFooterCommitted());
 for(int visit=0;visit<8;++visit)for(late=0;late<3;++late)for(delay=0;delay<18;++delay){
  newVisit(visit);s_leaving=late==1&&delay==3;
  s_pageReady=false;queued=subQueued=false;waits=bgCalls=footerCalls=entry=presenter=sound=spare=0;
  vblankCount=0;for(auto &n:settleAt)n=0;
  homeMenuPageReady();assert(waits>=1&&waits>delay&&bgCalls==waits&&footerCalls==waits&&presenter==(landing()?0:1)&&spare==1);
  assert(sound==(preparing||s_leaving?0:1));
  homeMenuPageReady();assert(presenter==(landing()?0:1)&&spare==1);
 }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    def run(tag,text,flags=(),caught=False):
        (p/(tag+'.cpp')).write_text(text)
        subprocess.run(['clang++','-std=c++17','-fsanitize=address,undefined','-g',*flags,str(p/(tag+'.cpp')),'-o',str(p/tag)],check=True)
        done=subprocess.run([str(p/tag)],capture_output=caught,text=True)
        assert (done.returncode!=0 and 'Assertion failed' in done.stderr) if caught else done.returncode==0,tag
        if caught: print('PASS: caught:',tag)
    for flavour,flags in (('painted',[]),('on-the-screens',['-DHOME_GUEST_HW'])):
        run('page-'+flavour,source,flags)
        if flags:
            run('reopened-landed-again',source.replace(' && !hgReopened()', ''),flags,True)
        for tag,old in (('main-commit-not-awaited','tex().bgMainCommitQueued() || '),('sub-commit-not-awaited','tex().bgSubCommitQueued() || '),
                        ('footer-not-awaited',' || !navFooterCommitted()')):
            assert source.count(old)==1,(tag,source.count(old))
            run(tag+'-'+flavour,source.replace(old,''),flags,True)
print('PASS actual footer completion and Home producer gate, painted and on the real screens; each of the three commits late by 0..17')
