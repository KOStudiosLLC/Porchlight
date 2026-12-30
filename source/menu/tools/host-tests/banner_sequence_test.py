#!/usr/bin/env python3
"""Compile the production banner functions with host arrays and bounds checks.

Also the icon hygiene of ce0b249df, as ported: every replacement and every
page reset clears a slot's whole animation state; a sidecar whose only change
is a flip stays still; a genuine ROM flip still plays; and an animated
catalogue record keeps animating straight from the catalogue (the generator
only bakes a DSi block whose crc[3] matched the ROM, so no ROM read is added).
"""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
source=root/'romsel_dsimenutheme/arm9/source'
s=(source/'ndsheaderbanner.cpp').read_text();functions=s[s.index('void grabBannerSequence(int iconnum)'):]
def function(text, signature):
 start=text.index(signature);begin=text.index('{',start);depth=0
 for i in range(begin,len(text)):
  depth+=(text[i]=='{')-(text[i]=='}')
  if depth==0:return text[start:i+1]
 raise AssertionError('Unterminated function')
# The tables of the whole row in another order have their own test (nav_row_order_test.py).
functions=functions.replace(function(functions,'void bannerSlotsInOrder(const SlotOrder &order)'),'')
page_reset=function((source/'fileBrowse.cpp').read_text(),'void navPageReset(int entries)')
catalogue=function((source/'navCatalogue.cpp').read_text(),'bool navFillGameInfo(int idx, int num)')
fillable=function((source/'navCatalogue.cpp').read_text(),'bool navEntryFillable(int idx)')
# The real admission checks and the reset they lead to, executed below: the
# slot is cleared before anything of the new entry is written into it.
catalogue_entry=catalogue[:catalogue.index('clearBannerSequence(num);')]+'clearBannerSequence(num);\n return true;\n}'
# The catalogue ROM-read decision: animated records stay on the catalogue path.
assert 'NAVCAT_ICON_DSI' not in fillable, 'an animated record must not be sent back to the ROM reader'
assert catalogue.count('grabBannerSequence(num);')==1 and 'tonccpy(banner.dsi_seq' in catalogue
icon_info=function((source/'iconTitle.cpp').read_text(),'void getGameInfo(')
assert 'if (!fromArgv || customIcon[num] != 2)\n\t\tclearBannerSequence(num);' in icon_info
assert icon_info.count('sidecarBannerChangesImage(')==1
assert 'bannerRead.crc[3] == crc16 && sidecarBannerChangesImage(banner.dsi_seq)' in icon_info
macros='\n'.join(l for l in (source/'ndsheaderbanner.h').read_text().splitlines() if l.startswith('#define SEQ_'))
harness=r'''
#include <cassert>
#include <cstring>
#include <cstdint>
#include <climits>
#include <cstdio>
#include <initializer_list>
#include "bannerAnimationPolicy.h"
using u16=uint16_t;
using u32=uint32_t;
constexpr int GL_FLIP_NONE=1,GL_FLIP_V=2,GL_FLIP_H=4;   // gl2d.h's own values
u16 bnriconframeseq[41][64],bannerDelayNum[41];
struct Banner {u16 dsi_seq[64];} bnriconTile[41];
int currentbnriconframeseq[41],bnriconPalLine[41],bnriconframenumY[41],bannerFlip[41];
int bnriconPalLinePrev[41],bnriconframenumYPrev[41],bannerFlipPrev[41];
int bnriconPalLoaded[41];bool bnriconisDSi[41];
u32 bannerSlotEpoch[41];
bool homePageStill;             // homeGuest/menuHome.h
void clearBannerSequence(int);
int enterCriticalSection(){return 0;} void leaveCriticalSection(int){}
bool navSlotReady[40],navTwoPhaseActive;
u32 navPageGeneration,navSlotsStreamed,navSlotsOnDemand,navSlotsCancelled,navSlotsDeferred;
int navTwoPhaseEntries,navTwoPhaseWindow;
void navTwoPhaseReport(const char*){}
void navGameForget(){}
void navSlotWindow(int &f,int &c){f=0;c=5;}
namespace NavFolderPreview { int resets=0; void resetPage(){++resets;} }
// The icon slots' side of a page reset (iconTitle.cpp): every reset starts a new listing, so no tile's icon
// is shown from a picture loaded for the listing before.
static int iconListings=0;void iconNewListing(){++iconListings;}
struct NavCatEntry {int bnrRomType,iconKind;} catEntries[2];
int entryMap[2]={0,1};constexpr int NAVCAT_ICON_DSI=1;
bool navEntryUsable(int idx){return idx>=0 && idx<2;}
'''
tests=r'''
int main() {
 for(int i=0;i<64;++i) bnriconTile[40].dsi_seq[i]=u16(((i%8)<<8)|1);
 bannerDelayNum[40]=200;grabBannerSequence(40);assert(bannerDelayNum[40]==0 && bnriconisDSi[40]);
 for(int i=0;i<640;++i) {playBannerSequence(40);assert(currentbnriconframeseq[40]==(i+1)%64);}
 for(int bad: {-1,64,INT_MAX}) {currentbnriconframeseq[40]=bad;playBannerSequence(40);assert(currentbnriconframeseq[40]==1);}
 clearBannerSequence(40);assert(currentbnriconframeseq[40]==0 && bannerDelayNum[40]==0 && !bnriconisDSi[40]);
 for(int i=0;i<100;++i) {playBannerSequence(40);assert(currentbnriconframeseq[40]==0);}
 bnriconTile[0].dsi_seq[0]=0x0302;bnriconTile[0].dsi_seq[1]=0x0501;bnriconTile[0].dsi_seq[2]=0;
 grabBannerSequence(0);playBannerSequence(0);assert(currentbnriconframeseq[0]==0 && bnriconframenumY[0]==3);
 playBannerSequence(0);assert(currentbnriconframeseq[0]==1);playBannerSequence(0);assert(currentbnriconframeseq[0]==0 && bnriconframenumY[0]==5);
 // The rules of the console's own menu, each measured there (ANIMATED-ICONS.md): what a list shows, VBlank by VBlank.
 {struct Case {const char *name;std::initializer_list<u16> seq;std::initializer_list<int> want;};   // want: picture byte, count, ...; -1: animation off, the still icon
  const Case cases[]={
   {"loop",{0x0302,0x0501},{3,2,5,1,3,2,5,1}},
   {"stop keeps the last picture",{0x0008,0x0408,0x0508,0x0100},{0,8,4,8,5,900}},
   {"stop keeps the last flip",{0x0008,0x4008,0x0100},{0,8,0x40,900}},
   {"still mark on another picture",{0x0504,0x0100},{5,900}},
   {"still mark",{0x0001,0x0100},{0,900}},
   {"no time is one VBlank",{0x0008,0x0500,0x0708,0x0408},{0,8,5,1,7,8,4,8,0,8,5,1}},
   {"0x0200 is a picture, not a stop",{0x0008,0x0708,0x0200},{0,8,7,8,2,1,0,8,7,8,2,1}},
   {"0x8100 is a picture, not a stop",{0x0008,0x8100,0x0708},{0,8,0x81,1,7,8,0,8}},
   {"flips",{0x0002,0x4002,0x8002,0xC002},{0,2,0x40,2,0x80,2,0xC0,2,0,2}},
   {"palettes",{0x0009,0x0909,0x3F09},{0,9,9,9,0x3F,9,0,9}},
   {"empty first word",{0x0000,0x0508,0x0708},{-1}},
   {"stop as first word",{0x0100,0x0508},{-1}},
  };
  for(const Case &c:cases){
   memset(bnriconTile[7].dsi_seq,0,128);int n=0;for(u16 w:c.seq)bnriconTile[7].dsi_seq[n++]=w;
   grabBannerSequence(7);const int *w=c.want.begin();
   if(*w<0){assert(!bnriconisDSi[7]);continue;}
   int before=-1;
   for(;w!=c.want.end();w+=2)for(int k=0;k<w[1];++k){
    const bool changed=playBannerSequence(7);
    const int shown=(bannerFlip[7]&GL_FLIP_V?0x80:0)|(bannerFlip[7]&GL_FLIP_H?0x40:0)|(bnriconPalLine[7]<<3)|bnriconframenumY[7];
    if(shown!=w[0]){printf("%s: shows %02x, want %02x at its VBlank %d\n",c.name,shown,w[0],k);return 1;}
    assert(changed==(shown!=(before<0?0:before)));before=shown;
   }
  }
  // A lifted tile goes on from the row's picture; another file's list is left alone.
  for(int i=0;i<64;++i)bnriconTile[7].dsi_seq[i]=bnriconTile[40].dsi_seq[i]=i<5?u16(((i+1)<<8)|7):0;
  grabBannerSequence(7);for(int i=0;i<17;++i)playBannerSequence(7);
  grabBannerSequence(40);followBannerSequence(40,7);
  for(int i=0;i<200;++i){playBannerSequence(7);playBannerSequence(40);assert(bnriconframenumY[7]==bnriconframenumY[40]);}
  // While Home's page is held still its picture is there and stays, and goes on from there afterwards.
  {const int at=currentbnriconframeseq[7],delay=bannerDelayNum[7];homePageStill=true;for(int i=0;i<200;++i)playBannerSequence(7);
   assert(currentbnriconframeseq[7]==at&&bannerDelayNum[7]==delay&&bnriconframenumY[7]==SEQ_BMP(bnriconframeseq[7][at]));
   homePageStill=false;for(int i=0;i<200;++i)playBannerSequence(7);assert(currentbnriconframeseq[7]!=at||bannerDelayNum[7]!=delay);}
  bnriconTile[40].dsi_seq[2]=0x0705;grabBannerSequence(40);followBannerSequence(40,7);assert(currentbnriconframeseq[40]==0);
  clearBannerSequence(40);followBannerSequence(40,7);followBannerSequence(-1,7);followBannerSequence(40,99);assert(currentbnriconframeseq[40]==0);
  clearBannerSequence(7);}
 for(int bad: {-1,41,INT_MAX}) {grabBannerSequence(bad);clearBannerSequence(bad);assert(!playBannerSequence(bad));}
 // The slot epoch (the 3D folder face's binding, navFolderFace.h): every clear
 // and grab moves it; playing the sequence never does.
 {const u32 e=bannerSlotEpoch[0];for(int i=0;i<200;++i)playBannerSequence(0);assert(bannerSlotEpoch[0]==e);
  clearBannerSequence(0);assert(bannerSlotEpoch[0]==e+1);grabBannerSequence(0);assert(bannerSlotEpoch[0]==e+2);
  const u32 e1=bannerSlotEpoch[1];navPageReset(3);assert(bannerSlotEpoch[1]==e1+1);}

 // Animate every slot, replace one with static, then reset to a shorter page.
 for(int slot=0;slot<41;++slot){
  bnriconTile[slot].dsi_seq[0]=0xDB01;bnriconTile[slot].dsi_seq[1]=0;
  grabBannerSequence(slot);playBannerSequence(slot);bnriconPalLoaded[slot]=3;
  assert(bnriconisDSi[slot] && bannerFlip[slot]==(GL_FLIP_H|GL_FLIP_V) && bnriconframenumY[slot]==3 && bnriconPalLine[slot]==3);
 }
 clearBannerSequence(0);
 assert(!bnriconisDSi[0] && bannerFlip[0]==GL_FLIP_NONE && bannerFlipPrev[0]==GL_FLIP_NONE && !bnriconframenumYPrev[0] && !bnriconPalLinePrev[0] && !bnriconPalLoaded[0]);
 const int resetsBefore=NavFolderPreview::resets,listingsBefore=iconListings;
 navPageReset(1);
 assert(NavFolderPreview::resets==resetsBefore+1);
 assert(iconListings==listingsBefore+1);   // one new listing per reset, counted in this one place
 for(int slot=0;slot<40;++slot){
  assert(!navSlotReady[slot] && !bnriconisDSi[slot] && bannerFlip[slot]==GL_FLIP_NONE && bannerFlipPrev[slot]==GL_FLIP_NONE);
  assert(!bnriconframenumY[slot] && !bnriconframenumYPrev[slot] && !bnriconPalLine[slot] && !bnriconPalLinePrev[slot]);
  assert(!currentbnriconframeseq[slot] && !bannerDelayNum[slot] && !bnriconPalLoaded[slot]);
  for(auto word:bnriconframeseq[slot])assert(word==0);
 }
 assert(bnriconisDSi[40]); // Separate moving-app slot isn't a page entry.
 // The catalogue fill's own admission checks, then the whole reset, before any
 // of the record is copied in - an animated record included.
 grabBannerSequence(0);playBannerSequence(0);
 catEntries[0]={0,NAVCAT_ICON_DSI};catEntries[1]={1,0};
 assert(navFillGameInfo(0,0) && !bnriconisDSi[0] && bannerFlip[0]==GL_FLIP_NONE && !bnriconframenumY[0] && !bnriconPalLine[0]);
 grabBannerSequence(0);playBannerSequence(0);
 assert(!navFillGameInfo(1,0) && bnriconisDSi[0]);           // not a ROM record: nothing touched
 assert(!navFillGameInfo(0,41));assert(!navFillGameInfo(-1,0));

 u16 sidecar[64]={0x0011,0x401D,0};
 assert(!sidecarBannerChangesImage(sidecar));
 sidecar[1]=0x411D;assert(sidecarBannerChangesImage(sidecar)); // Bitmap changes.
 sidecar[1]=0x481D;assert(sidecarBannerChangesImage(sidecar)); // Palette changes.
 {const u16 held[64]={0x0011,0x401D,0x0100};assert(!sidecarBannerChangesImage(held));}   // the stop mark is not a picture
 sidecar[1]=0;sidecar[2]=0x411D;assert(!sidecarBannerChangesImage(sidecar));
 for(auto &word:sidecar)word=0x4001;
 assert(!sidecarBannerChangesImage(sidecar));sidecar[63]=0x4101;assert(sidecarBannerChangesImage(sidecar));
 assert(!sidecarBannerChangesImage(nullptr));
 // The normal ROM player still honors a genuine flip-only sequence.
 bnriconTile[0].dsi_seq[0]=0x0001;bnriconTile[0].dsi_seq[1]=0x4001;bnriconTile[0].dsi_seq[2]=0;
 grabBannerSequence(0);playBannerSequence(0);playBannerSequence(0);assert(bannerFlip[0]==GL_FLIP_H);
}
'''
with tempfile.TemporaryDirectory(prefix='banner-sequence-') as d:
 p=Path(d);(p/'test.cpp').write_text('#include <initializer_list>\n'+harness+macros+'\n'+functions+'\n'+page_reset+'\n'+catalogue_entry+tests)
 subprocess.run(['clang++','-std=c++17','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(source),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('PASS: full64/bounds/timing, animated-to-static-to-short-page reset, catalogue entry reset (animated records stay catalogued), sidecar-only flip policy, genuine ROM flips (ASan/UBSan)')
