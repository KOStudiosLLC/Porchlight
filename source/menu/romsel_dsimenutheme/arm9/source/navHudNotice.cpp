#include <nds.h>
#include <string.h>
#include <algorithm>
#include "navHudNotice.h"
#include "navHudLayerState.h"
#include "graphics/fontHandler.h"
#ifndef HOME_GUEST
#include "graphics/navFooterStrip.h"
#include "graphics/tilePageMenu.h"
#endif
#include "sound.h"
#include "navThings.h"
extern FontGraphic *compactFont;
extern volatile u32 vblankCount;
namespace {
struct Message { uint16_t key=0; char text[2][25]{}; unsigned revision=0;
#ifndef HOME_GUEST
    NoticeDoes does=NoticeDoes::Nothing;
#endif
};
Message messages[4];
struct Picture { alignas(4) uint8_t tiles[3072]{}; uint16_t palette[16]{}; uint16_t key=0; unsigned generation=0;
#ifndef HOME_GUEST
    int w=0,h=0;
#endif
};
alignas(32) Picture pictures[2];volatile int ready=-1;
constexpr int SoundNews=2;   // hudCore.h: ids above HUD_SOUND_WRONG are the platform's
uint16_t shownKey=0;volatile bool soundPending=false;
#ifndef HOME_GUEST
// It gives while SELECT is down. The one that was taken falls faster and
// faster, by its own clock: its lane knows nothing of it and runs out behind it.
NoticeDoes asks=NoticeDoes::Nothing;            // for the message that is being written
constexpr int Badge=NAV_SELECT_W+5;             // SELECT's key and the room behind it
constexpr int Read=15;                          // so long it has to have stood, all of it: a press before that was meant for the row, and it is not whole while it comes out from under the bar
volatile int fall=-1,stood=0;volatile uint16_t stands=0,gone=0;int shownPicture=-1,taken=-1;int16_t lastX=0,lastY=0;
struct Later{NoticeDoes does=NoticeDoes::Nothing;uint16_t key=0;char text[2][25]{};int priority=0;}later;      // it came over a page
constexpr uint8_t Falls[]={0,1,3,6,11,18,27,39,53,70,89,111,136,164,192};
#endif
#ifndef HOME_GUEST
bool asksFor(uint16_t key){for(const auto &m:messages)if(key&&m.key==key)return m.does!=NoticeDoes::Nothing;return false;}
#endif
bool held(uint16_t key){const HudLane &l=hudLayer.core.lane[HUD_LANE_NOTICE];if(l.cur.key==key)return true;for(int i=0;i<l.nwait;++i)if(l.wait[i].key==key)return true;return false;}
void pixel(uint8_t *tiles,int x,int y,int c){
    int part=x/64; x%=64;int b=part*1024+((y/8)*8+x/8)*32+(y%8)*4+(x%8)/2;
    tiles[b]=uint8_t((tiles[b]&~(15<<((x&1)*4)))|(c<<((x&1)*4)));
}
}
bool hudNotice(uint16_t key,const char *first,const char *second,int priority,bool refusal){
    // A pill is its words: a notice with nothing to read never comes up (the
    // caller keeps its durable log, as for a full queue).
    auto blank=[](const char *t){if(t)for(;*t;++t)if(*t!=' ')return false;return true;};
    if(!key||blank(first))return false;
    int irq=enterCriticalSection();Message *m=nullptr;
    for(auto &s:messages)if(s.key==key){m=&s;break;}
    if(!m)for(auto &s:messages)if(!s.key||!held(s.key)){m=&s;break;}
    if(!m){leaveCriticalSection(irq);return false;}
    m->key=key;strncpy(m->text[0],first,24);m->text[0][24]=0;
    strncpy(m->text[1],second?second:"",24);m->text[1][24]=0;++m->revision;
#ifndef HOME_GUEST
    m->does=asks;if(gone==key)gone=0;
    const int badge=asks!=NoticeDoes::Nothing?Badge:0,more[2]={m->text[1][0]?0:badge,m->text[1][0]?badge:0};
#else
    constexpr int more[2]={0,0};
#endif
    leaveCriticalSection(irq);
    const int width=compactFont?std::max(calcCompactFontWidth(FontGraphic::utf8to16(m->text[0]))+more[0],calcCompactFontWidth(FontGraphic::utf8to16(m->text[1]))+more[1])+20:188;
    HudEvent e;hudEvNotice(&e,key,priority,strlen(m->text[0])+strlen(m->text[1])+(more[0]+more[1])*2,std::min(188,width),m->text[1][0]?2:1,refusal?HUD_SOUND_WRONG:SoundNews,refusal?1:0);
    hudLayerPost(e);
    irq=enterCriticalSection();bool kept=held(key);leaveCriticalSection(irq);return kept;
}
void hudNoticePrepare(uint16_t body,uint16_t ink){
    if(soundPending){soundPending=false;snd().playWrong();}
#ifndef HOME_GUEST
    if(later.key&&!tilePageUp()){const Later l=later;later.key=0;hudNoticeAsks(l.does,l.key,l.text[0],l.text[1],l.priority);}
#endif
    if(ready>=0||!compactFont)return;
    HudLaneFrame f{};if(!hudLayerNext(HUD_LANE_NOTICE,f)||!f.key||f.pose<=0)return;
    const Message *m=nullptr;for(auto &s:messages)if(s.key==f.key){m=&s;break;}if(!m)return;
    static unsigned revision=~0u,generation=~0u;static int key=-1,w=-1,h=-1,cut=-1;static uint16_t color=0;static int write=0;
    const int clipped=std::max(0,24-int(f.y));
    if(key==f.key&&revision==m->revision&&generation==hudLayerGeneration()&&w==f.w&&h==f.h&&cut==clipped&&color==body)return;
    key=f.key;revision=m->revision;generation=hudLayerGeneration();w=f.w;h=f.h;cut=clipped;color=body;
    Picture &p=pictures[write];memset(p.tiles,0,sizeof p.tiles);p.key=f.key;p.generation=hudLayerGeneration();
    p.palette[1]=body&0x7fff;p.palette[2]=ink&0x7fff;
    // Inner rim plus contrasting outer keyline. Rounded capsule, 20 or 32 high.
    auto inside=[&](int x,int y,int inset){int r=h/2-inset,cx=x<r+inset?r+inset:x>=w-r-inset?w-r-inset-1:x,cy=h/2;int dx=x-cx,dy=y-cy;return x>=inset&&x<w-inset&&y>=inset&&y<h-inset&&dx*dx+dy*dy<=r*r;};
    for(int y=clipped;y<h&&y<32;++y)for(int x=0;x<w&&x<188;++x)if(inside(x,y,0))pixel(p.tiles,x,y,inside(x,y,1)?1:2);
    int glyphs=0;
    for(int row=0;row<(m->text[1][0]?2:1);++row){
        memset(FontGraphic::textBuf[1],0,256*compactFont->height());
        compactFont->print(0,0,true,FontGraphic::utf8to16(m->text[row]),Alignment::left,FontPalette::regular);
#ifndef HOME_GUEST
        const int key=m->does!=NoticeDoes::Nothing&&row==(m->text[1][0]?1:0)?Badge:0;
#else
        constexpr int key=0;
#endif
        int tx=(w-key-calcCompactFontWidth(FontGraphic::utf8to16(m->text[row])))/2+key,ty=m->text[1][0]?4+row*12:(h-compactFont->height())/2;
        for(int y=0;y<compactFont->height();++y)for(int x=0;x<188;++x)if(tx+x>=2&&tx+x<w-2&&ty+y<h-1&&(FontGraphic::textBuf[1][y*256+x]&3)){
            ++glyphs;if(ty+y>=clipped)pixel(p.tiles,tx+x,ty+y,2);}
#ifndef HOME_GUEST
        if(key){
            uint8_t cap[NAV_SELECT_H*NAV_SELECT_W]{};NavFooter::drawKeycap(cap,NAV_SELECT_W,NAV_SELECT_H,0,0,1);
            const int top=ty+compactFont->capCentreRow()-NAV_SELECT_H/2;
            for(int y=0;y<NAV_SELECT_H;++y)for(int x=0;x<NAV_SELECT_W;++x)if(cap[y*NAV_SELECT_W+x]&&top+y>=clipped&&top+y<h-1)pixel(p.tiles,tx-key+x,top+y,2);
        }
#endif
    }
    // Words the font cannot draw leave an empty capsule: it is not published,
    // so the lane shows nothing of it. (Words hidden under the bar while the
    // notice drops in are still words: that picture goes out.)
    if(!glyphs){key=-1;return;}
#ifndef HOME_GUEST
    p.w=w;p.h=h;
#endif
    asm volatile("":::"memory");ready=write;write^=1;hudLayerPending(HudPendNotice);
}
void hudNoticeVBlank(const HudLaneFrame &f){
    static unsigned currentGeneration=~0u;
    if(currentGeneration!=hudLayerGeneration()){currentGeneration=hudLayerGeneration();shownKey=0;}
    const int r=ready;
    if(r>=0&&pictures[r].generation!=currentGeneration)ready=-1;
#ifndef HOME_GUEST
    int x0=f.x+f.dx,y0=f.y;const bool falls=fall>=0,covered=asksFor(f.key)&&tilePageUp();      // covered: it was on its way when a page opened, and SELECT is that page's
    if(gone&&(f.pose<=0||f.key!=gone))gone=0;
    if(falls){                                       // the next one's picture waits until this one is off the screen
        x0=lastX;y0=lastY+Falls[fall];
        if(y0>=192||fall+1>=int(sizeof Falls)){fall=-1;gone=taken>=0?pictures[taken].key:0;y0=192;}else fall=fall+1;
    }else if(hudNoticeAsking&&!(REG_KEYINPUT&KEY_SELECT))y0+=2;
    if(ready>=0&&!falls){shownPicture=r;const Picture &p=pictures[r];
#else
    if(ready>=0){const Picture &p=pictures[r];
#endif
        memcpy((uint8_t*)SPRITE_GFX_SUB+NAV_SPRITE_NOTICE_BYTE,p.tiles,3072);memcpy(SPRITE_PALETTE_SUB+NAV_SPRITE_NOTICE_PALETTE*16,p.palette,32);shownKey=p.key;ready=-1;}
    for(int i=0;i<3;++i){
#ifndef HOME_GUEST
        const bool visible=falls?y0<192:f.pose>0&&f.key==shownKey&&f.key!=gone&&!covered;
#else
        const bool visible=f.pose>0&&f.key==shownKey;const int x0=f.x+f.dx,y0=f.y;
#endif
        hudLayerOamSet(NAV_SPRITE_NOTICE_OAM+i,visible?uint16_t((y0&255)|(1<<14)):HudPlace::Hidden,
                      uint16_t(((x0+i*64)&511)|(3<<14)),uint16_t((NAV_SPRITE_NOTICE_BYTE+i*1024)/128|(NAV_SPRITE_NOTICE_PALETTE<<12)));
    }
#ifndef HOME_GUEST
    if(!falls){
        const uint16_t now=f.pose>0&&f.key==shownKey&&f.key!=gone&&!covered?f.key:0;
        stood=!now||now!=stands||f.y<24||f.y!=lastY?0:std::min(stood+1,int(Read));
        stands=now;lastX=int16_t(x0);lastY=int16_t(f.y);
    }
    hudNoticeAsking=stood>=Read&&!falls&&asksFor(stands);
#endif
    if(f.sound&&f.pose>0&&f.key==shownKey){if(f.sound==SoundNews)navThingsNotice(vblankCount);else soundPending=true;}
}
#ifndef HOME_GUEST
volatile bool hudNoticeAsking=false;
bool hudNoticeAsks(NoticeDoes does,uint16_t key,const char *first,const char *second,int priority){
    if(tilePageUp()){
        later={};later.does=does;later.key=key;later.priority=priority;strncpy(later.text[0],first,24);if(second)strncpy(later.text[1],second,24);return true;
    }
    asks=does;const bool kept=hudNotice(key,first,second,priority,false);asks=NoticeDoes::Nothing;return kept;
}
NoticeDoes hudNoticeTake(){
    int irq=enterCriticalSection();NoticeDoes does=NoticeDoes::Nothing;
    if(fall<0&&stands&&shownPicture>=0&&pictures[shownPicture].key==stands)for(const auto &m:messages)if(m.key==stands)does=m.does;
    if(does!=NoticeDoes::Nothing){if(stood>=Read){taken=shownPicture;fall=0;}else{does=NoticeDoes::Nothing;gone=stands;}}      // too early: what SELECT opens otherwise has it in its first line
    leaveCriticalSection(irq);return does;
}
bool hudNoticeFell(){return fall<0;}
bool hudNoticePill(NoticePill &to){
    if(taken<0)return false;
    const Picture &p=pictures[taken];to={p.w,p.h,uint16_t(p.palette[1]),uint16_t(p.palette[2]),p.tiles};return p.w>0;
}
#endif
