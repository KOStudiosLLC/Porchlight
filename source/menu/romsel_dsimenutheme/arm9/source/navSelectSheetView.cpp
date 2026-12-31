#include "navAhead.h"
#include "graphics/draw2d.h"
#include "navSelectSheetView.h"
#include "coldPages.h"
#if NAV_SELECT_SHEET
#include "navSelectSheetSprites.h"
#include "navSelectSheetInput.h"
#include "navSelectSheetMetrics.h"
#include "navTrace.h"
#include "navSelectSheetText.h"
#include "graphics/navFooterStrip.h"
#include "graphics/navSheetLayout.h"
#include "navSpriteBudget.h"
#include "navSelectMenuItems.h"
#include "navInput.h"
#include "navHistory.h"
#include "navEarly.h"
#include "graphics/fontHandler.h"
#include "graphics/navSheetText.h"
#include "graphics/ThemeTextures.h"
#include "graphics/navStatusInk.h"
#include <algorithm>
#include "common/twlmenusettings.h"
#include "common/navShortcutTable.h"
#include "common/tonccpy.h"
#include "common/homeGuestFixed.h"
#include "navBackArrowArt.h"
#include <cstring>
#include <memory>
#include <new>

extern FontGraphic *smallFont, *compactFont;
extern bool showdialogbox, dbox_selectMenu, dbox_showIcon;
extern void bgOperations(bool);
using namespace NavSelectSheet;
namespace {
Sheet sheet;
Metrics metrics;
bool active = false, suspended = false;
bool selectPressed = false;
std::unique_ptr<u8[]> browse;
std::string lastText;
alignas(4) u8 tiles[TileBytes];
u16 palettes[6][16];
IconBox boxes[MaxRows];
volatile bool artPending = false;
u16 paper = 0x7fff;
Input input;
unsigned openingCue = 0;
NavArb::Intent openingIntent = {};
static_assert(TileBytes <= NAV_SPRITE_MAIN_SELECT_BYTES, "SELECT art fits bank G");
static_assert(MaxSprites <= NAV_SPRITE_MAIN_SELECT_OAMS, "SELECT OAM fits");
void hide() {
#ifdef HOME_GUEST_HW
    if (d2PhotoStands()) return;   // a visit's photo stands in these places (graphics/draw2d.h); no sheet is up then
#endif
    for (unsigned i=0;i<MaxSprites;++i) OAM[(NAV_SPRITE_MAIN_SELECT_OAM+i)*4]=ATTR0_DISABLED; }
int texPixel(const Texture *t, int x, int y) {
    if (!t || !t->palette() || t->paletteLength()>16 || x<0 || y<0 || unsigned(x)>=t->texWidth() || unsigned(y)>=t->texHeight()) return 0;
    const unsigned n = unsigned(y)*t->texWidth()+x;
    return (t->bytes()[n/2] >> ((n&1)*4))&15;
}
u16 paperColour() {
    const Texture *t=tex().selectPaperTexture();
    if (!t || !t->palette()) return 0x7fff;
    unsigned counts[16]={};
    for(int y=32;y<128;++y)for(int x=64;x<192;++x) ++counts[texPixel(t,x,y)];
    int best=0;for(int i=1;i<16;++i)if(counts[i]>counts[best])best=i;
    return t->palette()[best];
}
void icon(int row,int op) {
    auto *dst=tiles+IconByte+row*IconBytes;
    memset(dst,0,IconBytes); boxes[row]={32,32,0,0};
    if(op==NavSelectMenu::SystemMenu&&ms().consoleModel<2){   // "Leave to DSi Menu": the way back's own arrow
        memcpy(dst,navBackArrowFrames[0],IconBytes);
        memcpy(palettes[row+1],navBackArrowPalette,32);
    }else{
        const Texture *t=nullptr; int tile=0;
        if(op==NavSelectMenu::SystemMenu||op==NavSelectMenu::Settings){t=tex().selectCornerTexture();tile=op==NavSelectMenu::SystemMenu?1:0;}
        else if(op==NavSelectMenu::Manual)t=tex().selectManualTexture();
        else {t=tex().selectCartTexture();tile=op==NavSelectMenu::GbaMode?3:0;}
        if(t && t->palette() && t->paletteLength()<=16){
            memcpy(palettes[row+1],t->palette(),t->paletteLength()*2);
            const int cols=t->texWidth()/32;
            if(cols && !copyLinearIcon(t->bytes(),t->texWidth(),t->texHeight(),tile,dst))
              for(int y=0;y<32;++y)for(int x=0;x<32;++x)
                pixel4(dst,32,x,y,texPixel(t,(tile%cols)*32+x,(tile/cols)*32+y));
        }
    }
    boxes[row]=iconBounds(dst);
}
u8 *lineScratch = nullptr;   // 24 rows
bool queue(const std::u16string &s,const TextRun &run,int anchor,int axis,Alignment align=Alignment::left){
    return paintText(s,run,anchor,axis,lineScratch,FontPalette::dialog,align);
}
// The menu's page, drawn while the row rests (navSelectViewAhead): the press only puts it up. Its small pictures wait in
// `tiles`, `palettes` and `boxes` for as long as no other page is drawn there.
NavFooter::Spots footSpots, drawnSpots;   // the bar's words that stand, and those of the page drawn last
struct Kept { std::string key; std::unique_ptr<u8[]> page; Layout l; NavFooter::Spots spots; u16 paper=0,ink=0; bool rtl=false; int rows=0,value=-1,turns=-1; bool lifts=false; volatile bool whole=false; } kept;
bool earlyUp=false;
bool keptFits(){return !kept.key.empty()&&kept.ink==BG_PALETTE[15]&&kept.rtl==ms().rtl();}
LIST_COLD std::string pageKey(const std::string &title,const std::string &hint,const std::string *labels,const std::string *values,
                    const std::string &footer,int n){
    std::string key=title+'\n'+hint+'\n'+footer;
    for(int i=0;i<n;++i){key+='\n';key+=labels[i];if(values){key+='\t';key+=values[i];}}
    return key;
}
}
bool navSelectViewEnabled(){return ms().theme==TWLSettings::EThemeDSi && !ms().macroMode;}
bool navSelectViewActive(){return active&&!suspended;}
bool navSelectViewRetainsBrowseBar(){return active;}
bool navSelectViewKeyPressed(){return selectPressed;}
void navSelectViewSample(unsigned context,unsigned held){
    // Physical keycap feedback only. Opening still requires the arbiter's
    // accepted tap; brightness chords and stale keys never open a sheet here.
    selectPressed=navSelectViewEnabled() && (context==NavArb::CtxBrowse || context==NavArb::CtxRecent) && (held&NavArb::KSelect);
}
LIST_COLD bool navSelectViewBegin(){
    if(!navSelectViewEnabled())return false;
    browse.reset(new(std::nothrow)u8[256*(192+24)]);
    if(!browse){openingCue=0;hide();return false;}
    lineScratch=browse.get()+256*192;
    memcpy(browse.get(),FontGraphic::textBuf[0],256*192);
    lastText.clear();
    earlyUp=navSheetEarlyTake(NavSheetSelect);
    if(!earlyUp){
        sheet.open(Style(NAV_SELECT_SHEET),Page::Menu,0,0);
        sheet.enter();
        input=Input{};
        paper=keptFits()?kept.paper:paperColour();
        active=true;suspended=false;
    }
    if(navTrace())metrics.begin();
    return true;
}
LIST_COLD void navSelectViewPage(Page page,int count,int row){
    if(earlyUp&&page==Page::Menu&&count==sheet.rows&&row==sheet.row)return;   // it stands so already
    const int irq=enterCriticalSection();sheet.setPage(page,count,row);
    if(sheet.phase==Phase::Entering && !navSheetTextReady())sheet.hl.x=sheet.axisQ8(sheet.row);
    leaveCriticalSection(irq);
    lastText.clear();
}
void navSelectViewValue(int row,bool lifts,int turns){const int irq=enterCriticalSection();sheet.valueRow=row;sheet.turnRow=turns;sheet.lifts=lifts;leaveCriticalSection(irq);}
bool navSelectViewLifted(){return active&&sheet.lifted();}
bool navSelectViewQuiet(){return active&&sheet.quiet();}
static volatile bool quietNext=false,quietShown=false;   // of the drawing that is closed, of the one on the screen
bool navSelectViewQuietShown(){return quietShown;}
int navSelectViewDim(){return sheet.dim;}
// The colours that at least so many dots of a picture have, a bit for each: not one that only its palette knows, or a small sign on it.
static unsigned usedColours(const Texture *t,unsigned least){
    if(!t||!t->palette()||t->paletteLength()>16)return 0;
    unsigned dots[16]={},used=0;const u8 *b=t->bytes();
    for(unsigned n=t->texWidth()*t->texHeight()/2;n;--n,++b)++dots[*b&15],++dots[*b>>4];
    for(int i=1;i<t->paletteLength();++i)if(dots[i]>=least)used|=1u<<i;
    return used;
}
static unsigned frameUsed=0,ownUsed=0;static bool coloursRead=false;   // read once a theme, when they are first asked for
unsigned short navThemeMark(unsigned short on){return navThemeMark(on,BG_PALETTE[15]);}
unsigned short navThemeMark(unsigned short on,unsigned short ink){
    const Texture *frame=tex().selectBorderTexture(),*own=tex().selectPaperTexture();
    if(!coloursRead){frameUsed=usedColours(frame,32);ownUsed=usedColours(own,100);coloursRead=true;}
    return markOf(frame?frame->palette():nullptr,frameUsed,own?own->palette():nullptr,ownUsed,on,ink);
}
// On a sheet: the line round what is chosen, and what it is filled with (`part` of twenty on the paper).
static u16 choiceOf(u16 paper,u16 &filling,int &part){
    const u16 accent=navThemeMark(paper);
    filling=accent;     // the fill keeps the theme's colour as it is; only the line goes lighter
    const auto seen=[&]{return nav_ink_contrast(nav_ink_light(mix(paper,filling,part,20)),nav_ink_light(paper))>=14;};
    // On a dark sheet a fifth of the accent may not be seen at all: more of it, until the chosen line stands off its page.
    part=4;
    if(luma(paper)<DarkPage)while(part<10&&!seen())++part;
    // A sheet of a middling tone can swallow every mixture (orange on blue, yellow on slate): then the paper's own shade, away from the words.
    if(luma(paper)<MiddlePage&&!seen())for(filling=luma(BG_PALETTE[15])>luma(paper)?0:0x7fff,part=2;part<12&&!seen();)++part;
    return lineOn(accent,paper);
}
constexpr int NameRoom=150;   // of the 210 a line has, for a name from the card and its two arrows
std::string navSelectViewName(const std::string &label,const std::string &name){
    const auto beside=fitText(FontGraphic::utf8to16(label),198,*smallFont,*compactFont);
    const int room=std::min(NameRoom,198-(beside.font?beside.width:0));
    const auto fits=[&](const std::u16string &s){return fitText(u"‹ "+s+u" ›",room,*smallFont,*compactFont).font!=nullptr;};
    std::u16string whole=FontGraphic::utf8to16(name);
    // One face writes all of a line. Which one lacks fewer of its letters?
    std::u16string best;int least=1000;
    for(FontGraphic *f:{smallFont,compactFont}){
        std::u16string s=whole;int lacks=0;
        for(char16_t &c:s)if(!f->covers(std::u16string_view(&c,1))){c=u'?';++lacks;}
        if(lacks<least){least=lacks;best=std::move(s);}
    }
    std::u16string s=best;
    const char16_t *const more=fits(u"…")?u"…":u"...";
    while(!fits(s)&&!best.empty()){best.pop_back();while(!best.empty()&&best.back()==u' ')best.pop_back();s=best+more;}
    std::string out;
    for(const char16_t c:s){
        if(c<0x80)out+=char(c);
        else if(c<0x800){out+=char(0xC0|c>>6);out+=char(0x80|(c&63));}
        else{out+=char(0xE0|c>>12);out+=char(0x80|(c>>6&63));out+=char(0x80|(c&63));}
    }
    return out;
}
// Draws a page's words into the text page and its small pictures into the tiles. `ahead`: into a spare page, nothing is up.
LIST_COLD static bool drawPage(const std::string &title,const std::string &hint,const std::string *labels,const std::string *values,
                     const int *icons,const std::string &footer,int n,Style style,Page page,bool value,int turns,Layout &l,bool ahead){
    const unsigned paintStarted=navTrace()?navTicks():0;
    l=layout(style,page,n,value);
    std::u16string words[MaxRows], vals[MaxRows]; TextRun runs[MaxRows], vruns[MaxRows];
    for(int i=0;i<n;++i){words[i]=FontGraphic::utf8to16(labels[i]); if(values)vals[i]=FontGraphic::utf8to16(values[i]);}
    // The entire page uses one label column. Wide translations relinquish
    // the optional icon column; a word is never squeezed into the old grid.
    for(int i=0;i<n && l.icons;++i) if(!fitText(words[i],168,*smallFont,*compactFont).font)l.icons=false;
    l.labelX=l.icons?58:23;l.valueRight=233;
    for(int i=0;i<n;++i){
        vruns[i]=fitText(vals[i],i==turns?NameRoom:120,*smallFont,*compactFont);
        const int room=l.valueRight-l.labelX-(values&&!vals[i].empty()?vruns[i].width+12:0);
        runs[i]=fitText(words[i],room,*smallFont,*compactFont);
        if(!runs[i].font || (values && !vruns[i].font))return false;
    }
    auto heading=FontGraphic::utf8to16(title), shortcut=FontGraphic::utf8to16(hint), foot=FontGraphic::utf8to16(footer);
    auto hr=fitText(heading,210,*smallFont,*compactFont), sr=fitText(shortcut,210,*smallFont,*compactFont), fr=fitText(foot,216,*smallFont,*compactFont);
    if(!hr.font||!sr.font||!fr.font)return false;
    const bool twoHeaders=!hint.empty()&&hr.width+sr.width+12>210;
    if(twoHeaders)twoLineHeader(l,value);
    const unsigned fitEnded=navTrace()?navTicks():0;
    if(!ahead){clearText(false); updateText(false,false);}
    const Alignment labelAlign=ms().rtl()?Alignment::right:Alignment::left;
    const Alignment valueAlign=ms().rtl()?Alignment::left:Alignment::right;
    if(!queue(heading,hr,ms().rtl()?233:23,l.header,labelAlign))return false;
    if(!hint.empty()&&!queue(shortcut,sr,ms().rtl()?23:233,twoHeaders?l.header+14:l.header,valueAlign))return false;
    for(int i=0;i<n;++i){
        if(!queue(words[i],runs[i],ms().rtl()?256-l.labelX:l.labelX,l.axis[i],labelAlign))return false;
        if(values&&!vals[i].empty()&&!queue(vals[i],vruns[i],ms().rtl()?256-l.valueRight:l.valueRight,l.axis[i],valueAlign))return false;
        l.backAt[i]=values&&!vals[i].empty()&&vals[i][0]==u'‹'?ms().rtl()?256-l.valueRight:l.valueRight-vruns[i].width:0;
        l.onEnd[i]=l.backAt[i]?l.backAt[i]+vruns[i].width:0;
    }
    if(!queue(foot,fr,0,181,Alignment::center))return false;
    drawnSpots={};
    for(size_t i=0;i<foot.size();++i)if(NavFooter::isMark(foot[i])){
        size_t end=i+1;while(end<foot.size()&&!NavFooter::isMark(foot[end]))++end;
        const uint32_t key=NavFooter::penKey(foot[i]);
        const auto x=[&](size_t at){return (256-fr.width)/2+int(fr.font->calcWidth(std::u16string_view(foot).substr(0,at)));};
        int left=x(i);while(end>i+1&&foot[end-1]==u' ')--end;
        int right=x(end);if(ms().rtl()){const int from=left;left=256-right;right=256-from;}
        drawnSpots.add(left,right,key);i=end-1;
    }
    const unsigned textEnded=navTrace()?navTicks():0;
    // Prepare static art only on a new page/value. The IRQ publishes it in
    // blank; row motion changes OAM only and never rerasterises text.
    artPending=false;
    memset(tiles,0,sizeof(tiles));memset(palettes,0,sizeof(palettes));
    highlightTiles(style,l.up+l.down+1,tiles);
    int part;u16 filling;const u16 accent=choiceOf(paper,filling,part);
    auto c=colours(style,accent,paper,BG_PALETTE[15]);
    if(style==Style::Glide){
        c.obj[PalFill]=mix(paper,filling,part,20);c.obj[PalShade]=mix(paper,filling,part+1,20);c.obj[PalGloss]=mix(paper,filling,part*5,160);if(luma(paper)<DarkPage)c.obj[PalKey]=accent;}
    memcpy(palettes[0],c.obj,32);
    for(int i=0;i<n;++i)if(l.icons && icons && i<IconRows)icon(i,icons[i]);else boxes[i]={};
    if(navTrace()&&!ahead){
        const unsigned ended=navTicks();
        metrics.paint(navTicksToUs(ended-paintStarted),navTicksToUs(fitEnded-paintStarted),
                      navTicksToUs(textEnded-fitEnded),navTicksToUs(ended-textEnded));
    }
    return true;
}
LIST_COLD bool navSelectViewText(const std::string &title,const std::string &hint,const std::string *labels,
                       const std::string *values,const int *icons,const std::string &footer){
    std::string key=pageKey(title,hint,labels,values,footer,sheet.rows);
    if(key==lastText)return true;
    Layout l;
    if(keptFits()&&key==kept.key){
        clearText(false);updateText(false,false);
        memcpy(FontGraphic::textBuf[0],kept.page.get(),256*192);fontTextTouched(false);
        l=kept.l;drawnSpots=kept.spots;
    }else{
        kept.key.clear();kept.whole=false;
        if(!drawPage(title,hint,labels,values,icons,footer,sheet.rows,sheet.style,sheet.L.page,sheet.L.page==Page::Menu&&sheet.valueRow>=0,sheet.L.page==Page::Menu?sheet.turnRow:-1,l,false))return false;
    }
    const int irq=enterCriticalSection();
    sheet.L=l;footSpots=drawnSpots;
    if(sheet.phase==Phase::Entering && !navSheetTextReady())sheet.hl.x=sheet.axisQ8(sheet.row);
    artPending=true;leaveCriticalSection(irq);
    lastText=std::move(key);
    updateText(false);
    if(earlyUp){earlyUp=false;navSheetEarlyAwait();}
    return true;
}
#ifdef NAV_AHEAD
static std::string refused;   // a page this face cannot write is not tried again and again
void navSelectViewThemeCame(){refused.clear();kept.key.clear();kept.whole=false;navSheetEarlyHold(NavSheetSelect,nullptr);}
LIST_COLD bool navSelectViewAhead(const std::string &title,const std::string &hint,const std::string *labels,const std::string *values,const int *icons,
                        const std::string &footer,int count,int value,bool lifts,int turns){
    if(active||artPending||!navSelectViewEnabled())return false;
    std::string key=pageKey(title,hint,labels,values,footer,count);
    if(keptFits()&&key==kept.key){kept.lifts=lifts;return true;}
    if(key==refused)return true;
    kept.key.clear();
    if(!kept.page)kept.page.reset(new(std::nothrow)u8[256*(192+24)]);
    if(!kept.page)return false;
    kept.whole=false;
    paper=paperColour();kept.value=value;kept.turns=turns;
    static struct { const std::string *title,*hint,*labels,*values,*footer; const int *icons; int count; bool drawn; } want;
    want={&title,&hint,labels,values,&footer,icons,count,false};
    lineScratch=kept.page.get()+256*192;
    const u8 *page=navTextAhead([]{
        want.drawn=drawPage(*want.title,*want.hint,want.labels,want.values,want.icons,*want.footer,want.count,
                            Style(NAV_SELECT_SHEET),Page::Menu,kept.value>=0,kept.turns,kept.l,true);
    },true);
    if(!page)return false;
    if(!want.drawn){refused=std::move(key);return true;}
    memcpy(kept.page.get(),page,256*192);
    kept.paper=paper;kept.ink=BG_PALETTE[15];kept.rtl=ms().rtl();kept.key=std::move(key);
    kept.rows=count;kept.lifts=lifts;kept.spots=drawnSpots;
    kept.whole=navSheetEarlyHold(NavSheetSelect,kept.page.get());
    return true;
}
bool navSelectViewEarlyReady(){return kept.whole&&!active&&kept.ink==BG_PALETTE[15];}
LIST_COLD void navSelectViewEarly(){
    sheet.open(Style(NAV_SELECT_SHEET),Page::Menu,0,0);
    sheet.enter();
    sheet.valueRow=kept.value;sheet.turnRow=kept.turns;sheet.lifts=kept.lifts;
    sheet.setPage(Page::Menu,kept.rows,kept.value);
    sheet.L=kept.l;footSpots=kept.spots;sheet.hl.x=sheet.axisQ8(sheet.row);
    input=Input{};
    paper=kept.paper;
    artPending=true;suspended=false;active=true;
}
#endif
// A tap on a line is its A: the line with a value goes on to the next one, as in Preferences; only the value's arrow back is left.
// The page is where the panel stands:
// a short sheet stands higher, and one drawn up shows its last line at the top of the screen. What a drawn-up sheet has uncovered
// is there to be looked at: the second of two quick taps on the line falls there, and must not close the list.
LIST_COLD unsigned navSelectViewTouch(int x,int y){
    if(!navSelectViewActive()||!sheet.panelAtRest())return 0;
    y-=sheet.standsAt();
    if(y>=192)return sheet.lifted()?0:KEY_B;
    if(x<NavSheet::Left||x>=NavSheet::Right||y<NavSheet::Top)return KEY_B;   // beside the list
    if(y>=NAV_BAR_TOP-2)return footSpots.key(x);
    const int i=x>=BandLeft&&x<=BandRight?sheet.lineAt(y):-1;
    if(i<0)return 0;
    if(i!=sheet.row)sheet.step(i-sheet.row);
    return sheet.backArrow(i,x)?KEY_LEFT:sheet.arrowOn(i,x)?KEY_RIGHT:KEY_A;
}
void navSelectViewTurn(int dir){const int irq=enterCriticalSection();sheet.value(dir);leaveCriticalSection(irq);}
int navSelectViewTurned(){return sheet.turned;}
int navSelectViewRow(){const int irq=enterCriticalSection();int r=sheet.row;leaveCriticalSection(irq);return r;}
int navSelectViewChosen(){const int irq=enterCriticalSection();int r=sheet.chosen>=0?sheet.chosen:sheet.row;leaveCriticalSection(irq);return r;}
LIST_COLD void navSelectViewObserve(unsigned ctx,const NavArb::Intent &it){
    if(!active && navSelectViewEnabled() && (ctx==NavArb::CtxBrowse || ctx==NavArb::CtxRecent)
       && it.action==NavArb::ActSelectMenu) {
        if(it.gen!=openingIntent.gen || it.frame!=openingIntent.frame || it.row!=openingIntent.row) {
            openingIntent=it; openingCue=0;   // the sheet comes at once
            navEarlyStart(KEY_SELECT);
        }
        return;
    }
    if(navSelectViewActive() && input.observe(sheet,ctx,it))showdialogbox=false;
}
LIST_COLD void navSelectViewVBlank(){
    if(!active) {
        if(!openingCue)return;
        // Accepted SELECT tap only (after modifier arbitration). An immutable
        // two-pixel leading edge can answer while main assembles the page.
        alignas(4) u8 edge[128]={};
        for(int y=0;y<2;++y)for(int x=0;x<32;++x)pixel4(edge,32,x,y,PalKey);
        tonccpy((u8*)SPRITE_GFX+NAV_SPRITE_MAIN_SELECT_BYTE+EdgeByte,edge,sizeof(edge));
        SPRITE_PALETTE[NAV_SPRITE_MAIN_SELECT_PALETTE*16+PalKey]=BG_PALETTE[15];
        Sheet lead;lead.open(Style(NAV_SELECT_SHEET),Page::Menu,0,0);lead.enter();
        Sprite out[MaxSprites];sprites(lead,-192,false,false,nullptr,out,NAV_SPRITE_MAIN_SELECT_BYTE/NAV_SPRITE_UNIT,NAV_SPRITE_MAIN_SELECT_PALETTE);
        for(unsigned i=0;i<MaxSprites;++i){volatile u16 *o=OAM+(NAV_SPRITE_MAIN_SELECT_OAM+i)*4;o[0]=out[i].a0;o[1]=out[i].a1;o[2]=out[i].a2;}
        if(!--openingCue)hide();
        return;
    }
    openingCue=0;
    if(suspended){hide();return;}
    if(!navSheetTextCanAdvance())return;
    if(artPending){
        tonccpy((u8*)SPRITE_GFX+NAV_SPRITE_MAIN_SELECT_BYTE,tiles,sizeof(tiles));
        tonccpy((u16*)SPRITE_PALETTE+NAV_SPRITE_MAIN_SELECT_PALETTE*16,palettes,sizeof(palettes));
        artPending=false;
    }
    quietShown=quietNext;
    navSheetUnderSeen(!quietShown);   // the title behind it would look out below its edge
    if(navSheetTextReady())sheet.tick();
    quietNext=navSelectViewQuiet();
    Sprite out[MaxSprites];
    const bool visible=navSheetTextPresentedY()>-192&&navSheetTextPresentedY()<192;
    sprites(sheet,navSheetTextPresentedY(),visible,ms().rtl(),boxes,out,NAV_SPRITE_MAIN_SELECT_BYTE/NAV_SPRITE_UNIT,NAV_SPRITE_MAIN_SELECT_PALETTE);
    for(unsigned i=0;i<MaxSprites;++i){volatile u16 *o=OAM+(NAV_SPRITE_MAIN_SELECT_OAM+i)*4;o[0]=out[i].a0;o[1]=out[i].a1;o[2]=out[i].a2;}
}
int navSelectViewPanelY(){return sheet.panelY();}
void navSelectViewFrameCost(unsigned us,unsigned vb){if(active)metrics.frame(us,vb);}
void navSelectViewIsrCost(unsigned us){if(active||openingCue)metrics.irq(us);}
LIST_COLD void navSelectViewReport(void *file){
    if(!file||!metrics.opens)return;
    const int irq=enterCriticalSection();const Metrics m=metrics;leaveCriticalSection(irq);
    fprintf(static_cast<FILE*>(file),"select totals opens=%lu bg_frames=%lu bg_max=%luus bg_over=%lu wait_gaps=%lu paints=%lu paint_max=%luus irqs=%lu irq_max=%luus fit_max=%luus text_max=%luus art_max=%luus\r\n",
        (unsigned long)m.opens,(unsigned long)m.frames,(unsigned long)m.bgMax,(unsigned long)m.bgOver,
        (unsigned long)m.gaps,(unsigned long)m.paints,(unsigned long)m.paintMax,(unsigned long)m.irqs,(unsigned long)m.irqMax,
        (unsigned long)m.fitMax,(unsigned long)m.textMax,(unsigned long)m.artMax);
}
bool navSelectViewPanelStopped(){return sheet.panelAtRest();}
unsigned short navSelectViewPaper(){return paper;}
static u16 sheetPaper=0x7fff;
static int sheetArtEnd=0;
// The last row at the top of the theme's sheet, 0 to 31, with a drawing of its own where a page's words stand (columns 20 to 235).
// Eight quiet rows must follow, or it is a pattern all over the sheet, which the words stand on as ever: 0.
static int paperArtEnd() {
    const Texture *t=tex().selectPaperTexture();
    if (!t || !t->palette()) return 0;
    const auto drawn=[&](int y){
        for(int x=20;x<236;++x){
            const u16 c=t->palette()[texPixel(t,x,y)]&0x7fff;
            if(c!=sheetPaper && nav_ink_contrast(nav_ink_light(c),nav_ink_light(sheetPaper))>=15)return true;
        }
        return false;
    };
    int last=0,quiet=0;
    for(int y=8;y<40 && quiet<8;++y){ if(drawn(y)){last=y;quiet=0;} else if(y>=16)++quiet; }
    return quiet>=8 && last<32 ? last : 0;
}
unsigned navThemeReads=0;
void navSheetPaperRead(){coloursRead=false;++navThemeReads;sheetPaper=paperColour()&0x7fff;sheetArtEnd=paperArtEnd();}
unsigned short navSheetPaper(){return sheetPaper;}
bool navSheetGoesOn(){return tex().sheetGoesOn();}
bool navSheetWoven(){return tex().sheetWoven();}
unsigned short navSheetChoice(unsigned short &fill){int part;u16 filling;const u16 line=choiceOf(sheetPaper,filling,part);fill=mix(sheetPaper,filling,part,20);return line;}
void navSheetChoiceShow(){u16 fill;BG_PALETTE[NavChoiceLine]=navSheetChoice(fill);BG_PALETTE[NavChoiceFill]=fill;}
int navSheetArtEnd(){return sheetArtEnd;}
void navSelectViewClose(){const int irq=enterCriticalSection();sheet.leave();leaveCriticalSection(irq);showdialogbox=false;}
void navSelectViewSuspend(bool value){const int irq=enterCriticalSection();suspended=value;leaveCriticalSection(irq);lastText.clear();}
LIST_COLD void navSelectViewBehind(void (*words)()){
    if(!active)return;
    // The page on the screen is the sheet's, and its bitmap is again when this is done.
    u32 *const page=reinterpret_cast<u32*>(FontGraphic::textBuf[0]),*const under=reinterpret_cast<u32*>(browse.get());
    memcpy(under,page,256*192);
    clearText(false);updateText(false,false);
    words();updateText(false,false);
    navSheetUnderNext(FontGraphic::textBuf[0]);
    for(int i=0;i<256*192/4;++i)std::swap(page[i],under[i]);
    navClearHeader();   // its line over the title does not run on the sheet's page
    FontGraphic::textTouched[0]=false;
}
LIST_COLD void navSelectViewEnd(void (*other)(),bool unseen){
    if(!active)return;
    navSelectViewClose();
    if(unseen){const int irq=enterCriticalSection();sheet.gone();leaveCriticalSection(irq);swiWaitForVBlank();}   // the handler takes the panel and the dim away
    // The pre-modal page is queued before departure. The shared publisher
    // keeps the last sheet page until the panel is wholly off screen.
    if(!unseen){                                     // else another theme has come, and its page writes all of it anew
        clearText(false);updateText(false,false);
        if(other){other();updateText(false,false);}
        else memcpy(FontGraphic::textBuf[0],browse.get(),256*192);
        fontTextTouched(false);navPresentText();
    }
    const int irq=enterCriticalSection();active=quietNext=quietShown=false;hide();leaveCriticalSection(irq);
    browse.reset();lastText.clear();
}
#endif
