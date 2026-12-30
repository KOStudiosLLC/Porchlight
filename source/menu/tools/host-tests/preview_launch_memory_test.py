#!/usr/bin/env python3
"""Execute the real preview launch/cancel code with failed backdrop allocation.

Only hardware publication, audio acknowledgement and VRAM are substituted.
The front page and partially decoded next frame must survive a full launch
fade and cancellation, including when all new allocations fail. The test also
checks three-slot stills and an already-allocated video backdrop, and the
start whose card takes the clip (graphics/launchCard.h).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'romsel_dsimenutheme/arm9/source'
source = Path(sys.argv[1]).read_text() if len(sys.argv) > 1 else (SRC / 'gamePreview.cpp').read_text()

def function(signature):
    start = source.index(signature)
    begin = source.index('{', start)
    depth = 0
    for end in range(begin, len(source)):
        depth += (source[end] == '{') - (source[end] == '}')
        if not depth:
            return source[start:end + 1]
    raise AssertionError(signature)

parts = [function(s) for s in ['void releaseLaunchHold()', 'void gamePreviewBeginLaunch()', 'static bool clipStands()', 'bool gamePreviewLaunchCard()',
    'bool gamePreviewLaunchHidden()', 'void gamePreviewCancelLaunch()',
    'bool gamePreviewLaunchRestored()', 'static void launchLeaves()', 'static bool launchComesBack()', 'static void launchFreeze() {', 'void gamePreviewAdvanceLaunch()']]
# The regular menu has nothing to do when the switch to the clip is armed: its own line, there exactly once.
arm = 'inline void hwArmSwitch() {}'
assert source.split('\n').count(arm) == 1, 'not exactly one line: ' + arm
parts.insert(0, arm)
harness = r'''
#define LAUNCH_CARD 1
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <new>
#include "previewSlotCache.h"
using u8=uint8_t; using u16=uint16_t; using u32=uint32_t;
#define PREVIEW_PIXELS (256*192)
#define PREVIEW_BYTES (PREVIEW_PIXELS*2)
#define PREVIEW_IDX_BYTES PREVIEW_PIXELS
static bool failAlloc=false;
void *operator new[](size_t n,const std::nothrow_t&) noexcept {
    return failAlloc ? nullptr : ::operator new[](n);
}
PreviewFrameSlots previewSlots;
u16 *scratch=nullptr, *launchVideoStash=nullptr, *launchBackground=nullptr;
u8 *idxStage=nullptr;
bool launchFilm=false,launchHeld=false,launchFrozen=false,launchReturning=false,launchSwitched=false;
bool launchResumeRequested=false,launchVideo=false,launchPicture=false,launchBackgroundOwned=false;
bool video8bpp=false,owningTopScreen=false,videoFlipPending=false,videoSwitchPending=false;
bool videoRestorePending=false,videoWrapLatched=false,exitActive=false;
bool reloadDate=false,reloadTime=false,shouldersRendered=false;
u32 vblankCount=10,launchFreezeVb=0,launchFrameVb=0,launchAudioCursor=0;
u32 videoStartVb=1,videoLastWrapVb=0,videoWrapVb=0,introStartVb=0,introLastVb=0;
u32 exitStartVb=0,lastVblank=0,statLogVb=0,gamesfx_play_ptr=731;
int videoCurFrame=17,launchVideoFrame=0,launchFade=0,videoFrontPage=0;
unsigned launchCoverage=0,introBaseCoverage=0,exitBaseCoverage=0;
enum State {StIntro,StVideoPlay,StShowing}; State state=StVideoPlay;
namespace PreviewMotion { constexpr int ExitFrames=12; unsigned amount(int a,int b){return a*32/b;} }
u16 front[PREVIEW_PIXELS/2],shadow[PREVIEW_PIXELS],shown[PREVIEW_PIXELS];
u8 expectedFront[PREVIEW_IDX_BYTES],expectedDecoder[PREVIEW_IDX_BYTES];
struct Textures {
    u16 *beginBgSubModify(){return shown;}
    u16 *bgSubShadow(){return shadow;}
    void drawTopImage(const u16 *p){memcpy(shown,p,PREVIEW_BYTES);}
    void deferBgSub(bool){} bool bgSubCommitQueued(){return false;} bool bgSubDeferred(){return false;} void cancelBgSubCommit(){} void lockBgSub(bool){}
} textures;
Textures &tex(){return textures;}
u16 *slot(int i){return previewSlots.slot(i);}
u16 *videoPage(int){return front;}
void tonccpy(void *d,const void *s,size_t n){memcpy(d,s,n);}
void wholeCopy(void *d,const void *s,unsigned n){memcpy(d,s,n);}
void DC_FlushRange(void *,size_t){}
void expandInto(const u8 *s,u16 *d){for(int i=0;i<PREVIEW_PIXELS;i++)d[i]=0x8000|s[i];}
void restoreTopScreen(bool=false){video8bpp=false;owningTopScreen=false;std::fill_n(shadow,PREVIEW_PIXELS,0x8234);}
void blendPresentation(const u16*,const u16*,unsigned,bool){}
void trackCoverage(unsigned){} unsigned gamePreviewDisplayedCoverage(){return 32;}
void gameSfxPauseForLaunch(){} bool gameSfxLaunchMuted(){return true;}
bool soundAhead=false; int cardLeft();
void gameSfxResumeFromLaunch(){if(cardLeft()>0)soundAhead=true;} bool gameSfxLaunchResumed(){return true;}
u32 gameSfxLatencyVblanks(){return 2;}
bool gameSfxAudible(){return false;} u32 gameSfxLaunchPauseDuration(){return 0;}
void gamePreviewTick(){} void videoAsyncDrop(){}
// The clip that leaves by the screen's mixer (graphics/clipFade.h): its picture comes back from the bytes kept for it.
bool layered=false,launchLayer=false,launchBackAsked=false,introToVideo=true,lidHeld=false,videoWrapPending=false,coverageQueued=false;
unsigned displayedCoverage=0; int videoBackPage=1; enum {PREVIEW_PAGE_A,PREVIEW_PAGE_B};
int enterCriticalSection(){return 0;} void leaveCriticalSection(int){}
u8 *layerSpare(){return reinterpret_cast<u8*>(scratch)+PREVIEW_IDX_BYTES;}
bool clipFadeOut(const u8*,u8*){return layered;}
bool clipFadeIn(const u8 *p){memcpy(front,p,PREVIEW_IDX_BYTES);return true;}
bool clipFadeLanded(){return true;} void cleanStage(){}
void stageIsBack(bool,bool=true){video8bpp=false;owningTopScreen=false;}
bool clipFadeBusy(){return false;}
// The card: it takes the page and its kept copy at the press, and when it has grown back the page's bytes are in page A again.
bool launchByCard=false; int cardTook=0,cardGrows=0; u16 palette[256];
void launchCardClip(const u16 *page,const u8 *kept,const u16*){assert(!memcmp(page,kept,PREVIEW_IDX_BYTES));++cardTook;cardGrows=0;}
bool launchCardLanded(const u8 *p){if(++cardGrows<3)return false;memcpy(front,p,PREVIEW_IDX_BYTES);return true;}
int launchCardBackLeft(){return 3-cardGrows;} int cardLeft(){return launchByCard?launchCardBackLeft():0;}
bool navTrace(){return false;} void navLogNote(const char*){}
void navTraceState(const char*){}
'''
tests = r'''
void step() {
    ++vblankCount;
    gamePreviewAdvanceLaunch();
    // The real IRQ consumes the front page before the main loop restores
    // the decoder bytes. These two copies must remain distinct.
    if(videoSwitchPending){memcpy(front,idxStage,PREVIEW_IDX_BYTES);videoSwitchPending=false;video8bpp=true;}
}
void run(bool video,bool fail,bool fullCache,bool layer=false,bool card=false) {
    layered=layer;const int took=cardTook;soundAhead=false;
    assert(!launchHeld);
    previewSlots.freeAll();
    assert(previewSlots.ensureVideo());
    if(fullCache){assert(previewSlots.ensureStill(1));assert(previewSlots.ensureStill(2));}
    for(int i=0;i<PREVIEW_PIXELS;i++)slot(0)[i]=0x9000|(i&255);
    if(fullCache){std::fill_n(slot(1),PREVIEW_PIXELS,0x9123);std::fill_n(slot(2),PREVIEW_PIXELS,0x9456);}
    for(int i=0;i<PREVIEW_IDX_BYTES;i++){
        expectedFront[i]=(i*7+3)&255;expectedDecoder[i]=(i*11+5)&255;
    }
    memcpy(front,expectedFront,PREVIEW_IDX_BYTES);memcpy(idxStage,expectedDecoder,PREVIEW_IDX_BYTES);
    std::fill_n(shown,PREVIEW_PIXELS,0x9678);
    auto *kept0=slot(0), *kept1=slot(1), *kept2=slot(2);
    const auto allocated=previewSlots.bytesLive();
    owningTopScreen=true;video8bpp=video;state=video?StVideoPlay:StShowing;
    failAlloc=fail;
    if(card){assert(gamePreviewLaunchCard() && launchHeld && launchLayer && cardTook==took+1);assert(!gamePreviewLaunchCard());}
    else gamePreviewBeginLaunch();
    step();if(layer&&!card)step();
    assert(launchFrozen && launchVideo==video && launchLayer==layer);
    if(video){
        assert(launchVideoStash && "video cancel state must survive failed allocations");
        assert(!memcmp(launchVideoStash,expectedFront,PREVIEW_IDX_BYTES));
        assert(!memcmp(reinterpret_cast<u8*>(launchVideoStash)+PREVIEW_IDX_BYTES,expectedDecoder,PREVIEW_IDX_BYTES));
    }
    for(int i=0;i<30&&!gamePreviewLaunchHidden();i++)step();
    assert(gamePreviewLaunchHidden());
    // The old VRAM page is overwritten by the normal background handover.
    memset(front,0,PREVIEW_IDX_BYTES);memset(idxStage,0,PREVIEW_IDX_BYTES);
    gamePreviewCancelLaunch();
    for(int i=0;i<30&&!gamePreviewLaunchRestored();i++)step();
    assert(gamePreviewLaunchRestored() && !launchVideoStash && !launchBackground);
    assert(soundAhead==card);   // called back, the card has its sound asked for before it lands: both are there together
    if(video){
        assert(video8bpp);
        assert(!memcmp(front,expectedFront,PREVIEW_IDX_BYTES));
        assert(!memcmp(idxStage,expectedDecoder,PREVIEW_IDX_BYTES));
    }else{
        assert(std::all_of(slot(0),slot(0)+PREVIEW_PIXELS,[](u16 v){return (v&0xff00)==0x9000;}));
        assert(slot(1)[17]==0x9123 && slot(2)[17]==0x9456);
    }
    assert(slot(0)==kept0 && slot(1)==kept1 && slot(2)==kept2);
    assert(previewSlots.bytesLive()==allocated);
    failAlloc=false;
}
int main(){
    scratch=new u16[PREVIEW_PIXELS];idxStage=new u8[PREVIEW_IDX_BYTES];
    for(int i=0;i<3;i++){
        run(true,true,false);run(true,false,false);run(true,true,true);
        run(false,true,true);run(false,false,true);
        run(true,true,false,true);run(true,false,true,true);
        run(true,true,false,true,true);run(true,false,true,true,true);
    }
    // no clip on the screen: nothing begins, and the start goes another way
    owningTopScreen=true;video8bpp=false;state=StShowing;assert(!gamePreviewLaunchCard() && !launchHeld);
    previewSlots.freeAll();delete[] scratch;delete[] idxStage;
    puts("PASS: real launch/cancel preserves front page, partial decoder and stills with allocation failures; repeated holds do not free borrowed slots");
}
'''
CONTROLS = [
    ('the half decoded picture is not put back', 'memcpy(idxStage, reinterpret_cast<u8 *>(launchVideoStash) + PREVIEW_IDX_BYTES, PREVIEW_IDX_BYTES);', '(void)0;', '!memcmp(idxStage,expectedDecoder'),
    ('the picture on the screen is not kept', 'tonccpy(slot(0),videoPage(videoFrontPage),PREVIEW_IDX_BYTES);', '(void)0;', 'expectedFront'),
    ('a borrowed still is given back as if it were our own', 'if (launchBackgroundOwned) delete[] launchBackground;', 'delete[] launchBackground;', 'AddressSanitizer'),
]
whole = harness + '\n' + '\n'.join(parts) + '\n' + tests


def run(tmp, name, text):
    cpp, exe = Path(tmp) / (name + '.cpp'), Path(tmp) / name
    cpp.write_text(text)
    subprocess.run(['clang++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=all', '-g', '-O1', '-I' + str(SRC), str(cpp), '-o', str(exe)], check=True)
    return subprocess.run([str(exe)], capture_output=True, text=True)


with tempfile.TemporaryDirectory(prefix='preview-launch-memory-') as tmp:
    done = run(tmp, 'test', whole)
    print(done.stdout + done.stderr, end='')
    if done.returncode: raise SystemExit('FAIL')
    for n, (what, old, new, says) in enumerate(CONTROLS):
        assert whole.count(old) == 1, 'the control\'s line is there %d times: %s' % (whole.count(old), what)
        done = run(tmp, 'control%d' % n, whole.replace(old, new))
        if not done.returncode or says not in done.stderr: raise SystemExit('FAIL control not caught: %s\n%s' % (what, done.stderr[:1500]))
        print('control: %s -> caught' % what)
