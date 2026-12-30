#!/usr/bin/env python3
"""Check the real initial icon upload path and the distinct deferred path."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
from pathlib import Path
import os,re,subprocess,tempfile
root=Path(__file__).resolve().parents[2]
base=root/'romsel_dsimenutheme/arm9/source'
tmp=tempfile.TemporaryDirectory()   # HOME_STARTUP_ICON_OUT keeps the files
out=Path(os.environ.get('HOME_STARTUP_ICON_OUT') or tmp.name);out.mkdir(parents=True,exist_ok=True)
sources={n:(base/n).read_text() for n in ['main.cpp','fileBrowse.cpp','iconTitle.cpp','navTransition.cpp','graphics/graphics.cpp','graphics/iconHandler.cpp','graphics/iconHandler.h']}
def fn(name,signature):
 s=sources[name];a=s.index(signature);b=s.index('{',a);depth=0
 for z in range(b,len(s)):
  depth+=(s[z]=='{')-(s[z]=='}')
  if not depth:return s[a:z+1]
 raise AssertionError(signature)
# Guard the real initial-state premises and publication ordering used here.
initial=[]
for name,pattern in [('main.cpp',r'int currentBg = 0;'),('fileBrowse.cpp',r'int movingApp = -1;'),('graphics/graphics.cpp',r'static volatile bool carryRowHeld = false;'),('navTransition.cpp',r'enum Phase \{ Idle, Capture, Snapshot, Holding, Playing \};'),('navTransition.cpp',r'volatile Phase phase = Idle;')]:
 m=re.search(pattern,sources[name]);assert m,(name,pattern);initial.append(m.group())
s=sources['fileBrowse.cpp'];browse=s.index('std::string browseForFile(');setup=s.index('getFileInfo(scrn, dirContents, true);',browse);home=s.index('if (homeMenuPreparing()) {',setup);publish=s.index('homeMenuPageReady();',home);assert setup<home<s.index('currentBg = 1;',home)<publish
# The page gate still waits for its producers' commits (its behaviour: home_page_readiness_test).
gate=(base/'homeGuest/menuHome.cpp').read_text().split('void homeMenuPageReady()',1)[1].split('s_pageReady = true;',1)[0]
order=[gate.index(x) for x in ['navBottomBgService();','navFooterService(true);','swiWaitForVBlank();','} while (tex().bgMainCommitQueued()','!navFooterCommitted());']];assert order==sorted(order)
aside=re.search(r'static struct \{ u16 \*palette; u8 \*pixels; \} iconAside;',sources['iconTitle.cpp']);assert aside;initial.append(aside.group())
harness=r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "graphics/iconPalette.h"
using u8=uint8_t;using u16=uint16_t;using u32=uint32_t;
#define NDS_ICON_BANK_COUNT 7
#define BAD_ICON_IDX(i) ((i)<0||(i)>=NDS_ICON_BANK_COUNT)
#define TWL_TEX_HEIGHT 256
constexpr int GL_RGB16=1,TEXTURE_SIZE_32=1,TEXGEN_OFF=0,GL_TEXTURE_COLOR0_TRANSPARENT=1;
int tex_height(int v){return v;}
int REG_VCOUNT=100,critical=0,uploads=0;
int enterCriticalSection(){return critical++;}
void leaveCriticalSection(int old){assert(critical==old+1);critical=old;}
u8 tilesModified[4096],clearTiles[4096],_tileCache[7][4096],deviceTiles[7][4096];
u16 blackPalette[16],_paletteCache[7][16],devicePalette[7][16];
PendingIcon pendingIcons[7];
#ifndef HG_PAINTED
// Each tile's picture names its owner (iconTitle.cpp): it must arrive with it.
int _iconTexID[7]={0,1,2,3,4,5,6},shadeOf=-1;u32 loadOwner=0,iconBankOwners[7]={},iconLoadOwner=0,deviceOwner[7];
void d2TexOwner(int id,u32 owner){assert(critical>0);deviceOwner[id]=owner;}
#else
#define glLoadIconFor(owner, ...) glLoadIcon(__VA_ARGS__)
#endif
void navTransitionIconUpload(int,int){}
void glLoadTileSetIntoSlot(int num,int,int,int,int height,int,int,int,int,int,const u16*pal,const u8*tiles,bool){
 assert(critical>0&&num>=0&&num<7);assert(pal==_paletteCache[num]&&tiles==_tileCache[num]);
 memcpy(deviceTiles[num],tiles,height*16);memcpy(devicePalette[num],pal,32);++uploads;REG_VCOUNT+=6;
}
'''
owned='#ifndef HG_PAINTED\n'+fn('graphics/iconHandler.cpp','void glLoadIconFor(')+'\n#endif'
parts=[fn('graphics/graphics.cpp','bool navCarryRowHeld('),fn('navTransition.cpp','bool navTransitionHolding('),fn('graphics/iconHandler.cpp','void glLoadIcon(int num, const u16 *_palette,'),fn('graphics/iconHandler.cpp','void glLoadIcon(int num, const u16 *palette,'),owned,fn('iconTitle.cpp','static void convertIconTilesToRaw('),fn('iconTitle.cpp','void deferLoadIcon('),fn('iconTitle.cpp','void execDeferredIconUpdates('),fn('iconTitle.cpp','static void iconUploadRaw('),fn('iconTitle.cpp','bool iconUploadPending('),fn('iconTitle.cpp','void loadIcon(')]
tests=r'''
#ifndef HG_PAINTED
void setOwner(u32 o){iconLoadOwner=o;} u32 owner(int bank){return deviceOwner[bank];}
#else
void setOwner(u32){} u32 owner(int){return 77;}
#endif
void reset(){currentBg=0;movingApp=-1;phase=Idle;carryRowHeld=false;uploads=critical=0;REG_VCOUNT=100;memset(pendingIcons,0,sizeof(pendingIcons));memset(deviceTiles,0,sizeof(deviceTiles));}
int main(){
 u8 tiles[4096],expected[4096];u16 pal[16];
 for(int i=0;i<4096;++i)tiles[i]=(i*29+7)&255;
 for(int i=0;i<16;++i)pal[i]=i*61+3;
 // Fresh initial Home: every normal/animated DS icon reaches GL immediately,
 // without waiting for a VBlank or relying on the bounded deferred queue.
 for(bool twl:{false,true}){
  reset();convertIconTilesToRaw(tiles,expected,twl);
  for(int bank=0;bank<7;++bank){loadIcon(tiles,pal,bank,twl);assert(uploads==bank+1);assert(!iconUploadPending(bank));assert(!memcmp(deviceTiles[bank],expected,twl?4096:512));assert(!memcmp(devicePalette[bank],pal,32));}
 }
 // Folder/system/custom raw uploads are synchronous under the same initial hold state.
 reset();for(int bank=0;bank<7;++bank){iconUploadRaw(bank,pal,tiles,32);assert(uploads==bank+1&&!iconUploadPending(bank));assert(!memcmp(deviceTiles[bank],tiles,512));}
 // Each actual defer condition remains distinct, and holds every upload back
 // until the queue is served; the Home argument is direct uploads, not that drain.
 for(int reason=0;reason<4;++reason){
  reset();setOwner(77);if(reason==0)currentBg=1;if(reason==1)movingApp=0;if(reason==2)phase=Holding;if(reason==3)carryRowHeld=true;
  for(int bank=0;bank<7;++bank)loadIcon(tiles,pal,bank,true);
  assert(uploads==0);for(int bank=0;bank<7;++bank)assert(iconUploadPending(bank));
  setOwner(0);execDeferredIconUpdates(); // the whole row in one pass, each picture with the tile it was queued for
  assert(uploads==7);for(int bank=0;bank<7;++bank){assert(!iconUploadPending(bank));assert(!memcmp(deviceTiles[bank],expected,4096));assert(owner(bank)==77);}
  execDeferredIconUpdates();assert(uploads==7);
 }
 puts("PASS: actual loadIcon/raw/GL paths complete initial uploads synchronously; all four defer conditions hold a row back until one pass takes it whole; initial source state and the page gate's order checked");
}
'''
def run(tag,program,flags=(),caught=False):
 cpp=out/(tag+'.cpp');cpp.write_text(program)
 exe=out/tag;subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-sanitize-recover=all',*flags,'-I'+str(base),str(cpp),'-o',str(exe)],check=True)
 r=subprocess.run([str(exe)],stdout=subprocess.DEVNULL if caught else None,stderr=subprocess.PIPE if caught else None,text=True)
 if caught:assert r.returncode and 'Assertion failed' in r.stderr,tag+' was not caught';print('PASS: caught:',tag)
 else:assert r.returncode==0,tag
program=harness+'\n'+'\n'.join(initial+parts)+'\n'+tests
run('startup-icons',program)                       # the menu, and Home on the real screens
run('startup-icons-painted',program,['-DHG_PAINTED'])  # Home drawn into frames
for tag,old,new in [
 ('initial-row-deferred','if (currentBg == 1 ||','if (currentBg == 0 || currentBg == 1 ||'),
 ('held-row-not-deferred',' || navCarryRowHeld()) {',') {'),
 ('one-icon-a-pass','\t\tpending.ready = false;\n','\t\tpending.ready = false;\n\t\tbreak;\n'),
 ('owner-lost','glLoadIconFor(pending.owner,','glLoadIconFor(0u,')]:
 assert program.count(old)==1,(tag,program.count(old));run(tag,program.replace(old,new),caught=True)
