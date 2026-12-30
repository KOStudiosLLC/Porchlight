/* A's additional owner transaction: readable state only, exact inverse. */
#define HOME_THEMED_HOST_TEST 1
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
#include "home_pack.h"
static uint8_t regs[0x10000],vram[4*131072],oam[2048],scratch[263168],top[98304];
static uint8_t palette[2048];
static unsigned scan;
static int breakReadback;
static void *map(uint32_t a) {
 if(a==0x04000006){static uint16_t line;line=(scan++&1)?192:0;return &line;}
 if(a>=0x04000000 && a<0x04010000)return regs+(a-0x04000000);
 if(a==0x06818002 && breakReadback){vram[98306]^=1;breakReadback=0;}
 if(a>=0x06800000 && a<0x06880000)return vram+(a-0x06800000);
 if(a>=0x05000000 && a<0x05000800)return palette+(a-0x05000000);
 if(a>=0x07000000 && a<0x07000800)return oam+(a-0x07000000);
 if(a>=0x02ab0000 && a<0x02af0400)return scratch+(a-0x02ab0000);
 if(a>=0x02a80000 && a<0x02a98000)return top+(a-0x02a80000);
 assert(!"unmapped access");return 0;
}
#define HT_PTR(t,a) ((t*)map(a))
static struct {int haveLaunch;HomeLaunchRecord *launch;struct {const uint8_t *data;unsigned stride;} bgBottom;} T;
static uint16_t le16(const uint8_t *p){return p[0]|((uint16_t)p[1]<<8);}
static void cardBackdropBase(uint16_t *pixels){(void)pixels;}
#include "home_card.inc"
#include "home_display_owner.h"
static HomeThemedContext *finishCtx;
static uint32_t expectedMain;
static unsigned liveMoves;
static void testFrom(void *c,void *d,uintptr_t a,size_t n){cardFrom(c,d,(uint32_t)a,(uint32_t)n);}
static void testTo(void *c,uintptr_t a,const void *s,size_t n){
 if(a==0x06800000){assert(cardR32(0,0x04000000)==0xe0000);assert(!memcmp(vram+3*131072,cardSharp,98304));++liveMoves;}
 if(a==0x06860000){assert(cardR32(0,0x04000000)==expectedMain);assert(!memcmp(vram,scratch,98304));++liveMoves;}
 assert(cardR16(0,0x0400006c)!=HD_BLANK_BLACK);
 assert(cardR16(0,0x0400106c)!=HD_BLANK_BLACK);
 cardTo(c,(uint32_t)a,s,(uint32_t)n);
}
static bool testWait(void *c){return cardWaitFrame(c)!=0;}
static void testFinish(void *c){(void)c;assert(cardFinishResume(finishCtx)==HOME_THEMED_OK);}
int main(void) {
 for(unsigned i=0;i<sizeof(vram);i++)vram[i]=(i*17+i/256)&255;
 for(unsigned i=0;i<sizeof(oam);i++)oam[i]=(i*19+i/7)&255;
 for(unsigned i=0;i<sizeof(regs);i++)regs[i]=(i*13+i/5)&255;
 for(unsigned i=0;i<16384;i++)cardHome[i]=(uint16_t)(i|0x8000);
 /* Exact state of the base transaction before A's extra ownership. */
 regs[0x240]=0x80;regs[0x241]=0x82;regs[0x244]=0x82;
 *(uint32_t*)(regs+0)=0x20000;
 uint8_t oldR[sizeof(regs)],oldV[sizeof(vram)],oldO[sizeof(oam)];
 memcpy(oldR,regs,sizeof regs);memcpy(oldV,vram,sizeof vram);memcpy(oldO,oam,sizeof oam);
 HomeThemedContext c={0};c.keys=0x40000000u;cardMain=0;cardEnter(&c);
 assert(scan==0); /* pre-reveal activation needs no second VBlank wait */
 cardPose(); /* A1 resting geometry remains the settled A2 endpoint. */
 assert(cardActive && cardEntries==1 && regs[0x240]==0x82 && regs[0x241]==0);
 assert(!memcmp(vram,oldV,98304)); /* captured source is never rewritten */
 assert(!memcmp(regs+0x20,oldR+0x20,0x30)); /* affine/window/mosaic write-only ports */
 assert(regs[0x54]==oldR[0x54] && regs[0x55]==oldR[0x55]);
 assert(cardOam[3]==512 && cardOam[15]==512 && cardOam[19]==128 && cardOam[31]==128);
 /* Four columns by three rows: at half size, each64px tile contributes32px,
    centred in its64px bound; left48+16=64, upper24+16=40. */
 for(unsigned y=0;y<3;y++)for(unsigned x=0;x<4;x++) {
  unsigned n=y*4+x;
  assert((cardOam[n*4]&255)==24+y*32);
  assert((cardOam[n*4+1]&511)==48+x*32);
  assert((cardOam[n*4+2]&1023)==y*256+x*8);
 }
 assert(cardDelayResume(HOME_THEMED_RESUME));
 cardAdvance();
 assert(cardLeave(&c)==HOME_THEMED_OK && cardBad==0 && cardRestores==1);
 assert(!memcmp(regs,oldR,sizeof regs));assert(!memcmp(vram,oldV,sizeof vram));assert(!memcmp(oam,oldO,sizeof oam));
 assert(cardLeave(&c)==HOME_THEMED_OK && cardRestores==1); /* idempotent */
 cardEnter(&c);breakReadback=1;
 assert(cardLeave(&c)==HOME_THEMED_BAD_CTX && cardBad==1);
 assert(!memcmp(regs,oldR,sizeof regs) && !memcmp(oam,oldO,sizeof oam));
 /* Model the whole base-owner return, not just the card's inverse. */
 cardBad=0;cardActive=0;
 memcpy(regs,oldR,sizeof regs);memcpy(vram,oldV,sizeof vram);memcpy(oam,oldO,sizeof oam);
 cardW32(0,0x04000000,0x10100);cardW32(0,0x04001000,0x11100);
 cardW16(0,0x0400006c,0);cardW16(0,0x0400106c,0);
 cardW8(0,0x04000240,0x81);cardW8(0,0x04000243,0x84);
 cardW16(0,0x05000400,0x4291);
 memcpy(oldR,regs,sizeof regs);memcpy(oldV,vram,sizeof vram);memcpy(oldO,oam,sizeof oam);
 HdOwner owner={0};owner.active=true;owner.plan.mainBank=0;owner.scratch=scratch;
 owner.dispcnt_main=cardR32(0,0x04000000);owner.dispcnt_sub=cardR32(0,0x04001000);
 owner.bank_main=regs[0x240];owner.bank_d=regs[0x243];owner.bank_i=regs[0x249];
 owner.masterbright_main=cardR16(0,0x0400006c);owner.masterbright_sub=cardR16(0,0x0400106c);
 owner.blcntl_sub=cardR16(0,0x04001050);owner.bldalpha_sub=cardR16(0,0x04001052);owner.power=cardR16(0,0x04000304);
 memcpy(scratch,vram,98304);memcpy(scratch+131072,vram+3*131072,98304);memcpy(scratch+262144,oam+1024,1024);
 cardW32(0,0x04000000,0x20000);cardW32(0,0x04001000,0x11020);
 cardW8(0,0x04000240,0x80);cardW8(0,0x04000249,0);
 cardW16(0,0x04001050,0);cardW16(0,0x04001052,0);
 memset(vram,0x77,98304);memset(vram+3*131072,0x88,98304);memset(oam+1024,0x99,1024);
 cardGameD=0x84;cardBackdrop=0x7fff;
 for(unsigned i=0;i<49152;i++)cardSharp[i]=(uint16_t)(i|0x8000);
 c.keys=0x40000000;c.action=HOME_THEMED_RESUME;cardEnter(&c);cardMotion=5;
 assert(cardLeave(&c)==HOME_THEMED_OK && c.version==4 && cardVisibleResume);
 expectedMain=owner.dispcnt_main;finishCtx=&c;
 HdIo io={0,cardR8,cardR16,cardR32,cardW8,cardW16,cardW32,testFrom,testTo,testWait,0,true,testFinish};
 assert(hd_leave(&owner,&io) && !owner.active && liveMoves==2);
 assert(c.version==2 && !cardVisibleResume && cardBad==0);
 assert(cardR16(0,0x05000400)==0x4291);
 assert(!memcmp(regs,oldR,sizeof regs));assert(!memcmp(vram,oldV,sizeof vram));assert(!memcmp(oam,oldO,sizeof oam));
 puts("PASS: card geometry/inverse/refusal; visible return holds sharp D then restored main, no black writes, exact VRAM/OAM/register/palette inverse");
}
