#!/usr/bin/env python3
"""Execute the real text publisher and the real text layer (draw2d.cpp) on recorded video memory, with late IRQ injection.

The bottom screen has no rotation layer any more (graphics/draw2d.h): the two text pages are a plain tile
layer's two tile sets, the handler that shows the drawing writes the scroll, and no DMA is started."""
import desk_gate  # one check at a time on a Mac; probe/checks.sh runs them elsewhere
import subprocess,tempfile,re
from pathlib import Path
import system_text_layout_test as support
ROOT=Path(__file__).resolve().parents[2]
GFX=ROOT/'romsel_dsimenutheme/arm9/source/graphics'
PRELUDE=r'''
#include <nds.h>
#include <cassert>
#include <cstring>
#include <cstdio>
#include "FontGraphic.h"
#include "navSheetText.h"
#include "draw2d.h"
#include "common/tonccpy.h"
alignas(4) static u8 textPages[2][256*192];u8 *FontGraphic::textBuf[2]={textPages[0],textPages[1]};
bool FontGraphic::textTouched[2]={true,true};
bool showdialogbox=false,dboxStopped=false,dbox_showIcon=false,dbox_iconUp=false;float dbox_Ypos=-192;
int vcount=192,bg2cnt=0,bg2hofs=0,bg2vofs=0,bg1hofs=0,bg1vofs=0,bg3cnt=0,bg3hofs=0,bg3vofs=0,dispcnt=0,keyinput=0x3FF,copies=0,pumps=0,d2Blanks=0,vofsAtBlank=-1;
volatile u32 vblankCount=0;bool navFooterEnabled(){return true;}
bool inject=false,startPictureUp=false;
// A sheet's words take the layer of what stands behind a folder's front, and the windows let it through (d2UnderShow).
#define DISPLAY_WIN0_ON (1<<13)
#define DISPLAY_WIN1_ON (1<<14)
int WIN_IN=0,WIN_OUT=0;static bool wordsBehind=false;
// Footer B (graphics/navFooter.h): a sheet with its strip publishes down to row 191.
bool footerSheet=false;bool navFooterSheetActive(){return footerSheet&&showdialogbox;}
// The main engine's background memory, 256 KiB from 0x06000000.
alignas(4) u8 hostVram[0x40000];
#define BgBase reinterpret_cast<uintptr_t>(hostVram)
// draw2d.cpp's handler: too late in the frame it changes nothing and says so (the rule is checked in its source below).
int d2Takes=0;   // lines its drawing takes
bool d2VBlank(){++d2Blanks;vofsAtBlank=bg2vofs;const bool in=vcount>=192&&vcount<=260;if(in)vcount=(vcount+d2Takes)%263;return in;}
// What is seen of a sheet's icon is what the handler before this one drew.
int iconOver=0;void iconSeen(bool);
void swiWaitForVBlank(){++vblankCount;vcount=192;const bool icon=dbox_iconUp;navSheetTextVBlank();iconSeen(icon);}
void bgOperations(bool){
 ++pumps;swiWaitForVBlank();
 if(showdialogbox){dbox_Ypos+=32;if(dbox_Ypos>=0){dbox_Ypos=0;dboxStopped=true;}}
 else {dbox_Ypos+=32;if(dbox_Ypos>=192)dbox_Ypos=-192;}
 navSheetTextSubmitted(int(dbox_Ypos),dbox_Ypos!=-192);
}
'''
# After the real text layer: the publisher's blit is counted, and an interrupt can land inside it.
LAYER_GLUE=r'''
int inView=0;   // whole pages written onto the page the layer shows
void d2TextBlit(int page,const u8 *src,int top,int bottom,int left,int right){++copies;inView+=!startPictureUp&&TEXT_PAGE(page)==d2TextShown();if(inject)navSheetTextVBlank();realTextBlit(page,src,top,bottom,left,right);}
// One dot of a page's tile set, and what the layer puts on screen (GBATEK: a 256x512 text layer of 256 colours).
u8 pagePixel(int page,int x,int y){return hostVram[TextCharBase[page]*0x4000+((y>>3)*32+(x>>3))*64+(y&7)*8+(x&7)];}
u8 screenText(int x,int y){
 assert((bg2cnt&0x80)&&((bg2cnt>>14)&3)==2&&bg2hofs==0);
 const int tiles=(bg2cnt>>2)&15,map=(bg2cnt>>8)&31,sy=(y+bg2vofs)&511;
 u16 cell;memcpy(&cell,hostVram+map*0x800+((sy>>3)*32+(x>>3))*2,2);
 return hostVram[tiles*0x4000+(cell&1023)*64+(sy&7)*8+(x&7)];
}
void iconSeen(bool icon){iconOver+=icon&&screenText(34,34-bg2vofs)==11;}
'''
TEST=r'''
int main(){
 int fail=0;auto require=[&](bool b,const char*s){if(!b){++fail;printf("FAIL %s\n",s);}};
 memset(hostVram,0x5a,sizeof(hostVram));textLayerSetup();
 showdialogbox=true;navPresentText();
 require(!navSheetTextReady()&&pumps==0,"fresh empty dialog does not enter");
 FontGraphic::textBuf[0][32*256+32]=15;
 FontGraphic::textBuf[0][100*256+40]=7;
 FontGraphic::textBuf[0][2*256+2]=15;
 inject=true;navPresentText();inject=false;
 require(dboxStopped&&pumps>1,"first complete publication waits through entrance");
 require(pagePixel(layerPage(front),32,32)==15,"complete text published");
 require(d2TextShown()==layerPage(front)&&((bg2cnt>>2)&15)==TextCharBase[layerPage(front)],"the layer shows the complete page");
 require(pagePixel(layerPage(front),2,2)==0,"panel clip: ink outside the panel is not published");
 const int before=copies;navSheetTextVBlank();
 require(copies==before,"IRQ never copies or draws a text page");
 require(bg2vofs==0&&screenText(32,32)==15&&screenText(40,100)==7&&screenText(2,2)==0,"the settled sheet's text is on screen where it was drawn");
 navSheetTextSubmitted(-37,true);dbox_Ypos=-12;navSheetTextVBlank();
 require(bg2vofs==37,"text uses presented geometry, not next animation position");
 require(screenText(40,63)==7,"a sheet 37 lines up shows its text 37 lines up");
 {bool clear=true;for(int y=155;y<192;++y)for(int x=0;x<256;++x)clear=clear&&screenText(x,y)==0;
  require(clear,"a scrolled page never comes round into view: the lines under it are clear");}
 // No DMA holds the scroll any more: only the handler that shows the drawing moves the text, after it and in the same pass.
 navSheetTextSubmitted(-31,true);
 require(bg2vofs==37,"a submission alone moves nothing");
 {const int b=d2Blanks;navSheetTextVBlank();
  require(d2Blanks==b+1&&vofsAtBlank==37&&bg2vofs==31,"one handler shows the drawing, then moves the text to it");}
 const int oldY=bg2vofs,oldFront=front,oldShown=d2TextShown();
 navSheetTextSubmitted(-20,true);vcount=150;navSheetTextVBlank();
 require(bg2vofs==oldY&&front==oldFront&&d2TextShown()==oldShown&&!navSheetTextCanAdvance(),"late IRQ changes neither scroll nor page");
 vcount=192;navSheetTextVBlank();require(bg2vofs==20,"early blank resumes paired publication");
 // A drawing that ends down in the next picture: a sheet's words go with their panel all the same (it has moved already).
 {const int f=front;navSheetTextSubmitted(-20,true);FontGraphic::textBuf[0][33*256+33]=11;navPresentText();d2Takes=100;navSheetTextVBlank();d2Takes=0;vcount=192;
  require(front!=f&&screenText(33,13)==11,"a long drawing: a sheet's words go with their panel");FontGraphic::textBuf[0][33*256+33]=0;navPresentText();navSheetTextVBlank();}
 // An icon is drawn with the panel: what the handler lets go of now is gone at the next refresh, and the words of a page without one come with that.
 {const int s=bg2vofs;dbox_showIcon=dbox_iconUp=true;swiWaitForVBlank();const int f=front;dbox_showIcon=false;FontGraphic::textBuf[0][34*256+34]=11;navPresentText();
  swiWaitForVBlank();swiWaitForVBlank();require(iconOver==0,"no page's words under the icon of the one before");
  require(front!=f&&!dbox_iconUp&&screenText(34,34-s)==11,"the words come with its going");
  FontGraphic::textBuf[0][34*256+34]=0;navPresentText();navSheetTextVBlank();}
 memset(FontGraphic::textBuf[0],0,256*192);navPresentText();
 require(pagePixel(layerPage(front),32,32)==15,"pre-close clear preserves outgoing sheet ink");
 showdialogbox=false;dbox_Ypos=0;navSheetTextSubmitted(0,true);navPresentText();
 require(!frontModal&&bg2vofs==0&&pending<0,"close completes before ordinary text is published");
 require(pagePixel(layerPage(front),32,32)==0&&screenText(32,32)==0,"closed text is gone");
 // lane/renderer-speed: updateText() publishes through navPresentTextIfChanged(),
 // which skips only a publication that would put up the page already up.
 {
  int c0=copies;navPresentTextIfChanged();navSheetTextVBlank();
  require(copies==c0,"unchanged ordinary text is not published again");
  FontGraphic::textBuf[0][40*256+40]=7;FontGraphic::textBuf[0][2*256+2]=9;FontGraphic::textTouched[0]=true;
  navPresentTextIfChanged();navSheetTextVBlank();
  require(copies==c0+1&&pagePixel(layerPage(front),40,40)==7&&screenText(40,40)==7,"a written bitmap is published");
  require(screenText(2,2)==9,"ordinary text is published whole, to the screen's corners");
  c0=copies;navPresentTextIfChanged();navSheetTextVBlank();
  require(copies==c0,"a written bitmap is published once");
  d2TextShow(1-d2TextShown());   // something else turns the layer to the other page
  navPresentTextIfChanged();navSheetTextVBlank();
  require(copies==c0+1&&d2TextShown()==layerPage(front)&&screenText(40,40)==7,"a page the layer no longer shows is published again");
  FontGraphic::textBuf[0][57*256+60]=9;FontGraphic::textTouched[0]=true;navPresentText();
  d2Takes=100;vcount=192;navSheetTextVBlank();require(screenText(60,57)==0,"a long drawing: the row's words do not change half-way down the picture");
  d2Takes=20;vcount=192;navSheetTextVBlank();d2Takes=0;vcount=192;require(screenText(60,57)==9,"and are there with the next one");
  FontGraphic::textBuf[0][57*256+60]=0;FontGraphic::textTouched[0]=true;navPresentText();navSheetTextVBlank();
  // Words held back like that, and in the same refresh newer ones go straight onto the page on the screen (a step to the side): the older ones never come.
  FontGraphic::textBuf[0][57*256+60]=9;FontGraphic::textTouched[0]=true;navPresentText();d2Takes=100;vcount=192;navSheetTextVBlank();d2Takes=0;vcount=192;
  FontGraphic::textBuf[0][57*256+60]=13;FontGraphic::textTouched[0]=true;navSheetTextOvertaken();d2TextRows(d2TextShown(),FontGraphic::textBuf[0],80);
  require(screenText(60,57)==13,"newer words are seen at once");navSheetTextVBlank();require(screenText(60,57)==13,"and the older ones, held back, do not come over them");
  navPresentTextIfChanged();navSheetTextVBlank();require(screenText(60,57)==13&&pagePixel(layerPage(front),60,57)==13,"the whole page follows");
  FontGraphic::textBuf[0][57*256+60]=0;FontGraphic::textTouched[0]=true;navPresentText();navSheetTextVBlank();
  FontGraphic::textBuf[0][32*256+32]=15;FontGraphic::textTouched[0]=false;   // sheet ink already in the bitmap
  showdialogbox=true;c0=copies;navPresentTextIfChanged();
  require(copies==c0+1&&frontModal&&pagePixel(layerPage(front),32,32)==15,"a sheet opening over unchanged text is published");
  c0=copies;navPresentTextIfChanged();navSheetTextVBlank();
  require(copies==c0,"an unchanged open sheet is not published again");
  showdialogbox=false;c0=copies;navPresentTextIfChanged();
  require(copies==c0+1&&!frontModal,"a sheet closing over unchanged text is published");
 }
 // The words behind a sheet that has changed the row (navSelectViewBehind): others than those it came over, never seen while it is
 // drawn up, all of them there at once when it is not, and gone in the blank that shows the page's own.
 {
  auto behind=[](int x,int y){const int tiles=(bg3cnt>>2)&15,map=(bg3cnt>>8)&31;u16 cell;memcpy(&cell,hostVram+map*0x800+((y>>3)*32+(x>>3))*2,2);
   return hostVram[tiles*0x4000+(cell&1023)*64+(y&7)*8+(x&7)];};
  const auto on=[]{return (dispcnt&DISPLAY_BG3_ACTIVE)!=0;};
  FontGraphic::textBuf[0][40*256+40]=7;FontGraphic::textTouched[0]=true;navPresentText();navSheetTextVBlank();
  showdialogbox=true;FontGraphic::textBuf[0][32*256+32]=15;navPresentText();navSheetTextVBlank();
  require(on()&&behind(40,40)==7,"the words a sheet came over stand behind it");
  navSheetUnderSeen(false);require(!on(),"drawn up, it shows none of them");
  static u8 title[256*192];for(int y=20;y<60;++y)for(int x=16;x<240;++x)title[y*256+x]=(x*7+y*3)%5?0:1+(x+y)%80;
  navSheetUnderNext(title);navSheetUnderSeen(false);navSheetTextVBlank();require(!on(),"the new words are made out of sight");
  navSheetUnderSeen(true);bool same=on();for(int y=0;y<192;++y)for(int x=0;x<256;++x)same=same&&behind(x,y)==title[y*256+x];
  require(same,"the sheet leaves: every dot of the new words is there at once");
  navSheetUnderSeen(true);require(on(),"and stays");
  showdialogbox=false;memcpy(FontGraphic::textBuf[0],title,256*192);FontGraphic::textTouched[0]=true;navPresentText();
  require(!on()&&screenText(16,20)==title[20*256+16]&&screenText(20,20)==title[20*256+20],"the page's own words are shown: the copy is gone in that blank");
  navSheetUnderSeen(true);require(!on(),"nothing old comes back");
  memset(FontGraphic::textBuf[0],0,256*192);FontGraphic::textTouched[0]=true;navPresentText();
 }
 // Footer B: a sheet carrying its strip publishes its page down to row 191;
 // without it the page stops at the panel's foot as before.
 {
  showdialogbox=true;
  FontGraphic::textBuf[0][32*256+32]=15;FontGraphic::textBuf[0][185*256+40]=9;FontGraphic::textBuf[0][185*256+4]=9;FontGraphic::textTouched[0]=true;
  footerSheet=false;navPresentText();navSheetTextVBlank();
  require(pagePixel(layerPage(front),40,185)==0,"no strip: rows below the panel are cleared");
  footerSheet=true;FontGraphic::textTouched[0]=true;navPresentText();navSheetTextVBlank();
  require(pagePixel(layerPage(front),40,185)==9&&pagePixel(layerPage(front),4,185)==0,"the strip's rows reach the screen's foot, still clipped at the sides");
  footerSheet=false;showdialogbox=false;FontGraphic::textTouched[0]=true;navPresentText();
 }
 // Something that moves within some rows (navPresentTextRows): from the second time on only they are written, and what is seen is always
 // the whole page as it would have been published; on a sheet still cut at its sides. A whole publication in between starts it anew.
 for(int modal=0;modal<2;++modal){
  u8 *text=FontGraphic::textBuf[0];for(int y=0;y<192;++y)for(int x=0;x<256;++x)text[y*256+x]=(x*5+y*3)%7?0:1+(x+y)%60;
  showdialogbox=modal;FontGraphic::textTouched[0]=true;navPresentText();navSheetTextVBlank();const int whole=copies;
  for(int step=0;step<12;++step){
   if(step==7){text[30*256+100]^=9;FontGraphic::textTouched[0]=true;navPresentText();if(step&1)navSheetTextVBlank();}
   for(int y=60;y<90;++y)memset(text+y*256+30,(y+step)%4?0:step+1,150);
   if(step&1){const int seen=front;navPresentTextRows(60,90,true);navSheetTextVBlank();require(front==seen,"laid rows wait for their release");navPresentTextNow();}
   else navPresentTextRows(60,90);if(step%3!=1){navSheetTextVBlank();bool same=true;
    for(int y=0;y<192;++y)for(int x=0;x<256;++x){const bool in=!modal||(y>=NavSheet::Top&&y<NavSheet::Bottom&&x>=NavSheet::Left&&x<NavSheet::Right);same=same&&pagePixel(layerPage(front),x,y)==(in?text[y*256+x]:0);}
    require(same,modal?"rows of a sheet: the page is whole":"rows: the page is whole");}
  }
  require(copies==whole+3,"only the first of them publishes the whole page");
  // A whole page the blank came too late for, and in the same refresh the first move within the rows: the page that still stands has older words.
  text[30*256+100]^=9;FontGraphic::textTouched[0]=true;navPresentText();
  for(int step=0;step<4;++step){
   for(int y=60;y<90;++y)memset(text+y*256+30,(y+step)%4?0:step+20,150);
   navPresentTextRows(60,90);navSheetTextVBlank();require(pagePixel(layerPage(front),100,30)==text[30*256+100],"rows after a late blank: no older words come back");}
  showdialogbox=false;memset(text,0,256*192);FontGraphic::textTouched[0]=true;navPresentText();navSheetTextVBlank();
 }
 // The start's scene stands over the menu, with one page for the words. However many went to it meanwhile, seen or not yet: once the scene
 // is gone they are on the screen, and the first new ones are written out of sight.
 for(int pages=1;pages<6;++pages)for(int waits=0;waits<2;++waits){
  u8 *text=FontGraphic::textBuf[0];auto put=[&](int ink){text[40*256+40]=ink;FontGraphic::textTouched[0]=true;navPresentText();};
  startPictureUp=true;d2TextShow(d2TextShown());
  for(int i=0;i<pages;++i){put(20+i);if(!waits||i+1<pages)navSheetTextVBlank();}
  startPictureUp=false;if(waits)navSheetTextVBlank();
  require(screenText(40,40)==19+pages,"the scene goes: its last words are on the screen");
  const int seen=inView;put(50);require(inView==seen&&screenText(40,40)==19+pages,"after the scene: new words are written out of sight");
  navSheetTextVBlank();require(screenText(40,40)==50,"and come whole with the blank");
  put(0);navSheetTextVBlank();
 }
 printf("%s sheet publication: empty/open/presented/late/close, copy-interruption, publish-only-when-changed and footer-strip checks\n",fail?"FAIL":"PASS");
 return fail?1:0;
}
'''
def one(text,needle):
    assert text.count(needle)==1,needle
    return needle
def text_layer():
    # The real text layer, from draw2d.cpp: its constants, its part of the set-up, and every d2Text function.
    draw=(GFX/'draw2d.cpp').read_text()
    consts=one(draw,'constexpr int TextCharBase[2] = {8, 12}, TextMapBase = 0, TextClearTile = 768;')+'\n'+one(draw,'constexpr int PanelCharBase = 1, PanelMapBase = 2, PanelMaxTiles = 768;')
    one(draw,'#define TEXT_PAGE(page) ((page) & 1)')   # both pages; while the start's scene goes on (START_PICTURE, as here) there is one
    consts+='\n'+one(draw,'#define TEXT_PAGE(page) (startPictureUp ? 0 : (page) & 1)')
    # Where a page's tiles lie: never in the still picture's place here (D2_STILL, a change of theme).
    consts+='\n'+one(draw,'constexpr bool stillWords() { return false; }')+'\n'+one(draw,'inline int textBase(int page) { return stillWords() ? PanelCharBase : TextCharBase[TEXT_PAGE(page)]; }')+'\n'+one(draw,'inline int textNote(int page) { return stillWords() ? 0 : TEXT_PAGE(page); }')
    shown=one(draw,'int textShown = D2TextPageA;')
    setup=[one(draw,'    u16 *map = reinterpret_cast<u16 *>(BgBase + TextMapBase * 0x800);'),
           one(draw,'    for (int i = 0; i < 64 * 32; ++i) map[i] = i < 24 * 32 ? i : TextClearTile;'),
           one(draw,'    toncset(reinterpret_cast<void *>(BgBase + TextCharBase[0] * 0x4000), 0, 0xC040);'),
           one(draw,'    toncset(reinterpret_cast<void *>(BgBase + TextCharBase[1] * 0x4000), 0, 0xC040);'),
           one(draw,'    REG_BG2HOFS = 0; REG_BG1HOFS = 0; scrollNow[0] = scrollNow[1] = 0; scrollWrite();')]
    # The scroll words go through one writer (it also carries the whole picture's slide on the console's guest build).
    scroll=draw[draw.index(one(draw,'static u16 scrollNow[2];')):draw.index('namespace {',draw.index(one(draw,'static inline void scrollWrite() {')))]
    start=draw.index(one(draw,'// ================================================================== the text layer'))
    functions=draw[start:draw.index('#endif // !HG_PAINTED',start)]
    # The picture of the page for the next visit stands between them; it reads the text layer and is page_compose_test's.
    page=functions.index(one(functions,'// ================================================================== the page for the next visit'))
    functions=functions[:functions.rindex('#if',0,page)]+functions[functions.index(one(functions,'void *d2TextTiles(int page, int first, int end, const u8 *ink) {')):]
    for name in ('d2TextBlit','d2TextShow','d2TextShown','d2TextScroll','d2TextPlot','d2TextRows'):assert re.search(r'^\w+\s+'+name+r'\(',functions,re.M),name
    blit=one(functions,'void d2TextBlit(int page, const u8 *src, int top, int bottom, int left, int right) {')
    functions=functions.replace(blit,blit.replace('void d2TextBlit','static void realTextBlit'))
    # The handler's own late rule, which the stand-in above repeats.
    assert 'const int line = REG_VCOUNT;' in draw and 'if (line < 192 || line > 260) {' in draw
    return '\n'.join([consts,shown,scroll,functions,'void textLayerSetup(){',*setup,'    d2TextShow(d2TextShown());','}'])+LAYER_GLUE
def layer_header():
    # draw2d.h's text-layer lines, word for word; the rest of that header is the 3D-free drawing, not this test's.
    lines=[l for l in (GFX/'draw2d.h').read_text().splitlines() if re.match(r'(constexpr int D2TextPageA\b|bool d2VBlank\(\)|\w+\s+\*?d2(?:Text|Under)\w+\()',l)]
    assert len(lines)==12,lines   # d2TextRows, the rows a scroll step writes; d2TextTiles with its defaults; d2UnderTake and d2UnderShow, the words behind a sheet; d2UnderErase, Home's alone
    return '#pragma once\n#include <nds.h>\n'+'\n'.join(lines)+'\n'
def main():
    source=(GFX/'navSheetText.cpp').read_text()
    # Whoever writes onto the page on the screen says so first.
    turns=(GFX.parent/'navTransition.cpp').read_text();assert turns.count('d2TextShown()')==2==len(re.findall(r'navSheetTextOvertaken\(\);\s+d2Text(?:Rows|Blit)\(d2TextShown\(\)',turns))
    # No standing DMA carries the scroll any more: the handler writes it itself, so no channel is reserved.
    # (The Home guest's clears use the one-shot fill, which leaves no channel running.)
    code=re.sub(r'/\*.*?\*/|//[^\n]*','',source,flags=re.S)
    assert not re.search(r'\bDMA_(CR|SRC|DEST)\b',code),'the text publisher programs a DMA channel'
    with tempfile.TemporaryDirectory(prefix='sheet-publish-') as d:
        p=Path(d);(p/'shim/common').mkdir(parents=True)
        (p/'shim/nds.h').write_text(support.SHIM_NDS+r'''
#include <stddef.h>
#define START_PICTURE
extern bool startPictureUp;
extern int vcount,bg2cnt,bg2hofs,bg2vofs,bg1hofs,bg1vofs;
#define REG_BG1HOFS bg1hofs
#define REG_BG1VOFS bg1vofs
#define REG_VCOUNT vcount
#define REG_BG2CNT bg2cnt
#define REG_BG2HOFS bg2hofs
#define REG_BG2VOFS bg2vofs
#define BG_PRIORITY(n) (n)
#define BG_TILE_BASE(n) ((n)<<2)
#define BG_MAP_BASE(n) ((n)<<8)
#define BG_COLOR_256 0x80
#define BG_32x64 (2<<14)
#define BG_32x32 0
extern int bg3cnt,bg3hofs,bg3vofs,dispcnt,keyinput;
extern volatile u32 vblankCount;
#define REG_BG3CNT bg3cnt
#define REG_BG3HOFS bg3hofs
#define REG_BG3VOFS bg3vofs
#define REG_DISPCNT dispcnt
#define DISPLAY_BG3_ACTIVE (1<<11)
#define REG_KEYINPUT keyinput
void swiWaitForVBlank();
inline int enterCriticalSection(){return 0;}
inline void leaveCriticalSection(int){}
''')
        (p/'shim/myDSiMode.h').write_text('#pragma once\ninline bool dsiFeatures(){return true;}\n')
        (p/'shim/draw2d.h').write_text(layer_header())
        (p/'shim/common/tonccpy.h').write_text('#pragma once\n#include <string.h>\ninline void tonccpy(void*d,const void*s,unsigned n){memcpy(d,s,n);}\ninline void toncset(void*d,int c,unsigned n){memset(d,c,n);}\n')
        (p/'shim/common/twlmenusettings.h').write_text('struct TWLSettings { enum {EThemeDSi=0,EThemeSaturn=4,EThemeHBL=5};int theme=0;};inline TWLSettings& ms(){static TWLSettings s;return s;}\n')
        layer=text_layer()
        skip_gate=one(source,'if (published && !FontGraphic::textTouched[false] && modal == publishedModal')
        late=one(source,'if (!blankSafe) { ++lateBlanks; return; }')
        show=one(source,'d2TextShow(layerPage(front));')
        presented=one(source,'const int y = frontModal ? -submittedY * 256 : 0;')
        clip=one(source,'if (modal) d2TextBlit(layerPage(back), src, NavSheet::Top,')
        variants=[('production',source,True),('late-negative',source.replace(late,''),False),
                  # the layer left on the old page: the complete page is never shown
                  ('page-not-shown',source.replace(show,''),False),
                  # the text placed by the next animation position, not by the panel on screen
                  ('next-position',source.replace(presented,'const int y = frontModal ? -int(dbox_Ypos) * 256 : 0;'),False),
                  # a sheet's page published whole: ink outside the panel reaches the screen
                  ('unclipped-sheet',source.replace(clip,clip.replace('if (modal)','if (false)')),False),
                  # lane/renderer-speed: a gate that skips a written bitmap must fail
                  ('rows-over-an-old-page',source.replace(one(source,'    if (presenting) return;\n    pagesAlike = false;\n'),'    if (presenting) return;\n'),False),
                  ('rows-after-a-late-blank',source.replace(one(source,'pagesAlike = stood && ('),'pagesAlike = ('),False),
                  # words changed however long the drawing before them took, and a sheet's held back from its panel
                  ('words-after-a-long-drawing',source.replace(one(source,'if (pending >= 0 && !over && ('),'if (pending >= 0 && ('),False),
                  # a page's words at once, under the icon of the page before
                  ('words-under-the-old-icon',source.replace(one(source,'const bool iconFirst = pending >= 0 &&'),'const bool iconFirst = false && pending >= 0 &&'),False),
                  ('older-words-come-over',source.replace(one(source,'if (pending < 0 || pendingModal || frontModal) return;'),'return;'),False),
                  # the pages taken in turn while there is one alone
                  ('pages-in-turn-under-the-scene',source.replace(one(source,'    if (startPictureUp) return pageA;\n'),''),False),
                  ('a-sheet-waits-too',source.replace(one(source,'REG_VCOUNT < 192 && !frontModal && !pendingModal;'),'REG_VCOUNT < 192;'),False),
                  ('skips-written-text',source.replace(skip_gate,'if (published && modal == publishedModal'),False)]
        for name,body,should_pass in variants:
            cpp=p/(name+'.cpp');binary=p/name;cpp.write_text(PRELUDE+layer+body+TEST)
            subprocess.run(['clang++','-std=c++17','-O1','-fsanitize=address,undefined','-I'+str(p/'shim'),'-I'+str(GFX),'-I'+str(GFX.parent),'-I'+str(ROOT/'universal/include'),str(cpp),'-o',str(binary)],check=True)
            result=subprocess.run([str(binary)],capture_output=True,text=True)
            if should_pass:print(result.stdout,end='')
            if (result.returncode==0)!=should_pass:raise SystemExit('FAIL '+name+'\n'+result.stdout+result.stderr)
            if not should_pass:print('  caught',name+':',result.stdout.strip().splitlines()[0] if result.stdout.strip() else result.stderr.strip().splitlines()[-1])
        print('PASS late handler, page not shown, next-position scroll, unclipped sheet and skipped-written-text negative controls caught')
if __name__=='__main__':main()
