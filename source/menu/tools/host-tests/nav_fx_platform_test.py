#!/usr/bin/env python3
"""Run navFx.cpp itself against recorded main OBJ hardware and Maxmod calls.
The core's authored-pixel parity is nav_fx_test; here the real glue must obey
VBlank ownership, main-thread audio, theme-once uploads, lifecycle, and bounds.
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import re
import os
import subprocess
import tempfile
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'romsel_dsimenutheme/arm9/source'
source=(SRC/'navFx.cpp').read_text()
source=re.sub(r'^#include.*\n','',source,flags=re.M)
source += re.sub(r'^#include.*\n','',(SRC/'navFxFileOps.cpp').read_text(),flags=re.M)
shim=r'''
#include <cassert>
#include <cstring>
#include <cstdio>
#include "navFx.h"
#include "navSpriteBudget.h"
#include "navCarryMotion.h"
#include "navFileOpsMenu.h"
using u8=uint8_t; using u16=uint16_t; using u32=uint32_t;
volatile u32 vblankCount=0;
bool showdialogbox=false,dboxInFrame=false,dboxStopped=false,showSTARTborder=true,applaunch=false,applaunchprep=false,fadeSleep=false;
int movingApp=-1,shakes=0;
bool navBurstSaid(){return false;}   // navBurst.h: what bursts has told it
namespace NavUndo { bool byItself=false; bool quietly(){return byItself;} }   // navUndo.h: the oldest in "Deleted" went to make room
void navBackTileShake(int,unsigned){++shakes;}
uint16_t OAM[128*4],SPRITE_PALETTE[256];
uint32_t SPRITE_GFX[4096];
uint32_t REG_DISPCNT=0;
constexpr unsigned DISPLAY_SPR_ACTIVE=1<<12;
constexpr int SpriteMapping_1D_128=2;
int oamMain=0, uploads=0, audioCalls=0, lastCue=-1;
bool inVblank=false;
void swiWaitForVBlank();
int enterCriticalSection(){return 1;}
void leaveCriticalSection(int){}
void oamInit(int*,int,bool){for(int i=0;i<128;++i)OAM[4*i]=0x200;REG_DISPCNT|=DISPLAY_SPR_ACTIVE;}
void oamUpdate(int*){}
void tonccpy(void *dst,const void *src,unsigned bytes){++uploads;std::memcpy(dst,src,bytes);}
namespace TWLSettings { enum {EThemeDSi=0}; }
struct Settings { int theme=0; bool macroMode=false; int cursorPosition[2]={},secondaryDevice=0; } settings;
Settings &ms(){return settings;}
void navThingsService() {}   // navThings.h has its own test
struct SoundControl { void playFx(int which){assert(!inVblank);++audioCalls;lastCue=which;} } soundControl;
SoundControl &snd(){return soundControl;}
'''
checks=r'''
void vb(){++vblankCount;inVblank=true;navFxVBlank();inVblank=false;}
// The effects' own sprite entries, wherever navSpriteBudget.h puts them (68-75 since the bottom screen's picture
// is sprites too and the drawn pieces take the numbers under them).
constexpr int FX=NAV_SPRITE_MAIN_FX_OAM, FXN=NAV_SPRITE_MAIN_FX_OAMS;
bool fxEntry(int word){return word>=FX*4 && word<(FX+FXN)*4;}
bool shown(){for(int i=0;i<FXN;++i)if(!(OAM[(FX+i)*4]&0x200))return true;return false;}
void frame(){vb();navFxService();}
void swiWaitForVBlank(){vb();}
int main(){
    uint16_t bg[256*192]; for(auto &c:bg)c=0xffff;
    navFxInit(); navFxTheme(bg);
    for(int i=0;i<512;++i)if(!fxEntry(i))OAM[i]=0xbeef; // every other client's entries, under and over the effects'
    for(int i=16;i<256;++i)SPRITE_PALETTE[i]=0xcafe;
    for(int i=1024;i<4096;++i)SPRITE_GFX[i]=0x12345678;
    frame(); const int initialUploads=uploads;
    for(int i=0;i<30;++i)frame();
    assert(uploads==initialUploads && !shown());
    navFxFire(NavFx::Beat::Lift,128,148,1,1);
    navFxLiftReady(); assert(shown() && audioCalls==1 && lastCue==NavFx::LiftSound);
    for(int i=0;i<10;++i)frame(); assert(!shown());
    // Row turns cancel the old row, keep Browse/Recent silent and sound a page.
    for(int i=0;i<20;++i)frame();
    const int beforeRows=audioCalls;
    navFxFire(NavFx::Beat::Saved,128,148,1,30);
    navFxRowTurn(true,-1);
    for(int i=0;i<50;++i)frame();
    assert(audioCalls==beforeRows && !shown());
    navFxRowTurn(false,1);frame();assert(!shown());frame();
    assert(shown() && audioCalls==beforeRows+1 && lastCue==NavFx::Whoosh);
    for(int i=0;i<5;++i)if(!(OAM[4*(FX+i)]&0x200))assert((OAM[4*(FX+i)]&255)>=100 && (OAM[4*(FX+i)]&255)<130);
    for(int i=0;i<30;++i)frame();
    const int beforeReady=audioCalls;
    navFxRowTurn(false,-1);navFxLiftReady();
    assert(shown() && audioCalls==beforeReady+1 && lastCue==NavFx::Whoosh);
    for(int i=0;i<30;++i)frame();
    // Each lifecycle edge drops visible and delayed FX and their queued sound.
    for(int edge=0;edge<4;++edge){
        navFxFire(NavFx::Beat::Saved); for(int i=0;i<9;++i)frame(); assert(shown());
        const int soundsBefore=audioCalls;
        if(edge==0)showdialogbox=true;
        if(edge==1)fadeSleep=true;
        if(edge==2)applaunchprep=true;
        if(edge==3)navFxCancel();
        frame(); assert(!shown());
        showdialogbox=fadeSleep=applaunchprep=false;
        for(int i=0;i<50;++i)frame(); assert(!shown() && audioCalls==soundsBefore);
    }
    // Persistence and publication are separate: no outcome before row ready.
    const int beforeOutcome=audioCalls;
    navFxQueuePublished(false);for(int i=0;i<20;++i){frame();assert(!shown());}
    navFxListingReady();bool successSeen=false;
    for(int i=0;i<40;++i){frame();successSeen|=shown();}
    assert(successSeen && audioCalls==beforeOutcome+1 && lastCue==NavFx::Tada);
    navFxPublished(true);bool sighSeen=false;
    for(int i=0;i<30;++i){frame();sighSeen|=shown();}
    assert(sighSeen && audioCalls==beforeOutcome+1);
    navFxQueuePublished(false);fadeSleep=true;frame();fadeSleep=false;
    navFxListingReady();for(int i=0;i<40;++i){frame();assert(!shown());}
    assert(audioCalls==beforeOutcome+1);
    // Exercise the strong publication hook with every real operation kind.
    for (auto op : {NavFileOps::Op::CreateFolder, NavFileOps::Op::DropCreate,
                    NavFileOps::Op::Move, NavFileOps::Op::MoveAllOut, NavFileOps::Op::Rename,
                    NavFileOps::Op::DeleteGame, NavFileOps::Op::DeleteFolder}) {
        const int beforeHook=audioCalls;
        navFileOpsDidFinish(op,"sd:/FX checks/item");
        bool saw=false; for(int i=0;i<45;++i){frame();saw|=shown();}
        const bool removed=op==NavFileOps::Op::DeleteGame || op==NavFileOps::Op::DeleteFolder;
        assert(saw && audioCalls==beforeHook+(removed ? 0 : 1));
        if(!removed)assert(lastCue==NavFx::Tada);
    }
    // What goes by itself, to make room in "Deleted", has no mark and no sound: nobody pressed a key for it.
    const int beforeRoom=audioCalls;
    NavUndo::byItself=true;navFileOpsDidFinish(NavFileOps::Op::RemoveDeleted,"");
    for(int i=0;i<45;++i){frame();assert(!shown());}
    NavUndo::byItself=false;assert(audioCalls==beforeRoom);
    // Recent confirms persistence before its outgoing sheet clears. The
    // new listing's acknowledgment survives that close, but cannot appear
    // underneath the panel or be consumed by an early browse iteration.
    showdialogbox=dboxInFrame=dboxStopped=true;frame();
    showdialogbox=false;navFxQueuePublished(true);
    for(int i=0;i<15;++i){navFxListingReady();frame();assert(!shown());}
    dboxInFrame=dboxStopped=false;frame();
    navFxListingReady();frame();assert(shown());sighSeen=false;
    for(int i=0;i<30;++i){frame();sighSeen|=shown();}assert(sighSeen);
    // Hide/unhide's in-place row can finish before that same sheet clears.
    const int beforeShow=audioCalls;
    showdialogbox=dboxInFrame=dboxStopped=true;frame();showdialogbox=false;
    navFxPublished(false);
    for(int i=0;i<15;++i){navFxListingReady();frame();assert(!shown());}
    dboxInFrame=dboxStopped=false;navFxListingReady(); // main thread resumes before the next FX VBlank
    for(int i=0;i<40;++i)frame();
    assert(audioCalls==beforeShow+1 && lastCue==NavFx::Tada);
    // All wrong answers use the same voice. Repeated input cannot restart it
    // every frame; a panel owns only its new compact answer, never browse FX.
    for(int i=0;i<25;++i)frame();
    const int beforeNo=audioCalls;
    navFxNo();frame();frame();assert(shown() && lastCue==NavFx::No && shakes==1);
    for(int i=0;i<10;++i){navFxNo();frame();}assert(shakes==1 && audioCalls==beforeNo+1);
    for(int i=0;i<30;++i)frame();
    navFxNo();showdialogbox=true;dboxStopped=true;frame();assert(!shown());
    dboxInFrame=true;dboxStopped=false;
    for(int i=0;i<6;++i){frame();assert(!shown());}
    dboxStopped=true;frame();assert(shown() && lastCue==NavFx::No && audioCalls==beforeNo+2);
    for(int i=0;i<5;++i)if(!(OAM[4*(FX+i)]&0x200))assert((OAM[4*(FX+i)]&255)>=170 && (OAM[4*(FX+i)]&255)<190 && (OAM[4*(FX+i)+1]&511)>=218);
    for(int i=0;i<25;++i)frame();navFxNo();
    fadeSleep=true;frame();assert(!shown());fadeSleep=false;
    for(int i=0;i<30;++i){frame();assert(!shown());}
    assert(audioCalls==beforeNo+2);
    showdialogbox=false;frame();assert(!shown());dboxInFrame=dboxStopped=false;
    for(int i=0;i<30;++i)frame();
    // Details return starts only once the outgoing sheet is actually gone.
    showdialogbox=dboxInFrame=true; frame(); assert(!shown());
    showdialogbox=false;
    for(int i=0;i<12;++i){frame();assert(!shown());}
    dboxInFrame=false;
    bool returnSeen=false;
    for(int i=0;i<15;++i){frame();returnSeen|=shown();}
    assert(returnSeen);
    for(int i=0;i<20;++i)frame();assert(!shown());
    navFxFire(NavFx::Beat::Saved);frame();
    navFxLaunchBegin();
    for(int i=0;i<40;++i){navFxFire(NavFx::Beat::Lift);frame();assert(!shown());}
    navFxLaunchEnd(false);frame();assert(!shown());
    navFxLaunchEnd(true);
    returnSeen=false;for(int i=0;i<15;++i){frame();returnSeen|=shown();}assert(returnSeen);
    for(int i=0;i<20;++i)frame();
    navFxFire(NavFx::Beat::Lift); frame(); assert(shown());
    navFxLaunchBegin();
    navFxSuspend(); assert(!shown() && !(REG_DISPCNT&DISPLAY_SPR_ACTIVE));
    for(int i=0;i<10;++i)frame();
    navFxResume(); navFxFire(NavFx::Beat::Lift); frame(); assert(shown());
    navFxCancel(); frame();
    // Service stalled on card I/O cannot play an old cue or a burst on return.
    for(int i=0;i<9;++i)frame();
    const int soundsBefore=audioCalls;
    navFxFire(NavFx::Beat::Lift); for(int i=0;i<5;++i)vb();
    navFxService(); assert(audioCalls==soundsBefore);
    for(int i=0;i<10;++i)frame();
    navFxCancel(); frame();
    // Contact follows the actual carry curve; landing is one frame after
    // the GL contact, dust another frame later, with no sound on refusal.
    const unsigned contact=navFxCarryLanding(82,NavFx::Beat::SilentLand,false);
    assert(contact>0 && NavCarryMotion::landing(contact,82).landed);
    assert(!NavCarryMotion::landing(contact-1,82).landed);
    for(unsigned i=0;i<=contact;++i){frame();assert(!shown());}
    frame(); assert(shown());
    for(int i=0;i<50;++i)frame(); assert(!shown());
    for(int i=0;i<512;++i)if(!fxEntry(i))assert(OAM[i]==0xbeef);
    for(int i=16;i<256;++i)assert(SPRITE_PALETTE[i]==0xcafe);
    for(int i=1024;i<4096;++i)assert(SPRITE_GFX[i]==0x12345678);
    navFxFire(NavFx::Beat::Lift);frame();assert(shown());
    settings.theme=1;navFxTheme(bg);navFxFire(NavFx::Beat::Lift);frame();assert(!shown());
    settings.theme=0;settings.macroMode=true;navFxTheme(bg);navFxFire(NavFx::Beat::Lift);frame();assert(!shown());
    puts("PASS nav_fx_platform: actual glue; OBJ bounds, uploads, main-thread audio, stale cues, dialog/lid/launch/cancel/resume, contact curve");
}
'''
with tempfile.TemporaryDirectory(prefix='fx-glue-') as td:
    cpp=Path(td)/'test.cpp';exe=Path(td)/'test'
    cpp.write_text(shim+source+checks)
    subprocess.run(['c++','-std=c++17','-DNAV_FX_BRACKETS=1',*(['-O0'] if os.environ.get('NAV_FX_NEGATIVE') else ['-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer']),
        '-I'+str(SRC),'-I'+str(SRC.parent/'include'),'-I'+str(ROOT/'universal/include'),str(cpp),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
