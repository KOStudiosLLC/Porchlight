/* A0/A1: captured picture as affine bitmap OBJs. No write-only BG registers.
 * Atlas: 96 KiB sharp snapshot + 32 KiB of half-resolution Home tiles.
 * The main OAM and atlas tail are restored before the base display transaction.
 */
#include "home_capture.h"
#include "home_card_photo.h"
#include "home_card_motion.h"
#include "home_display_probe.h"
static uint16_t cardSharp[256*192] __attribute__((aligned(32)));
static uint16_t cardHome[16384] __attribute__((aligned(32)));
static uint16_t cardTail[16384] __attribute__((aligned(32)));
static uint16_t cardSavedOam[512] __attribute__((aligned(32)));
static uint16_t cardOam[512] __attribute__((aligned(32)));
static hc_descriptor cardCapture;
static uint32_t cardMain, cardDisp, cardBad, cardEntries, cardRestores;
static uint16_t cardBlend, cardAlpha;
static uint8_t cardBanks[9];
static int cardReady, cardActive, cardIoFailed, cardPanel;
static cmSpring cardScale,cardX,cardY;
static unsigned cardMotion,cardMotionFrame; /* 1 shrink,2 rest,3 grow,4 identity,5 handoff */
static unsigned cardHotkeyHeld;
static volatile unsigned cardResumeAt; /* guest-observed interruption frame */
static uint16_t cardSubPalette,cardBackdrop;
static uint8_t cardGameD;
static unsigned cardVisibleResume;
static uint8_t cardR8(void *c, uint32_t a) { (void)c; return *HT_PTR(volatile uint8_t, a); }
static uint16_t cardR16(void *c, uint32_t a) { (void)c; return *HT_PTR(volatile uint16_t, a); }
static uint32_t cardR32(void *c, uint32_t a) { (void)c; return *HT_PTR(volatile uint32_t, a); }
static void cardW16(void *c, uint32_t a, uint16_t v) { (void)c; *HT_PTR(volatile uint16_t, a) = v; }
static void cardW8(void *c, uint32_t a, uint8_t v) { (void)c; *HT_PTR(volatile uint8_t, a) = v; }
static int cardWaitFrame(void *c) {
    (void)c;
    if (cardIoFailed) return 0;
    unsigned budget = 1u << 22;
    while (*HT_PTR(volatile uint16_t, 0x04000006) >= 192u) if (!--budget) return 0;
    while (*HT_PTR(volatile uint16_t, 0x04000006) < 192u) if (!--budget) return 0;
    return 1;
}
static void cardW32(void *c, uint32_t a, uint32_t v) {
    /* Bank backup can run past VBlank. Arm only at a fresh VBlank, so the
     * following wait covers a complete captured frame, never a partial one. */
    if (a == 0x04000064u && (v & 0x80000000u) && !cardWaitFrame(c)) {
        cardIoFailed = 1; return;
    }
    *HT_PTR(volatile uint32_t, a) = v;
}
/* Wide transfers use the same32-byte LDM/STM shape as the proven publisher.
 * All native snapshot/atlas buffers are word-aligned. The fallback also keeps
 * the host oracle and any future unaligned caller well-defined. */
#ifndef HOME_THEMED_HOST_TEST
__attribute__((target("arm"), noinline))
#endif
static void cardCopy(void *dst,const void *src,uint32_t bytes) {
#ifndef HOME_THEMED_HOST_TEST
    if (!(((uintptr_t)dst|(uintptr_t)src|bytes)&31u) && bytes) {
        uint32_t *d=dst;const uint32_t *s=src;uint32_t n=bytes/32;
        __asm__ volatile("1: ldmia %1!, {r3-r10}\n"
                         "stmia %0!, {r3-r10}\n"
                         "subs %2, %2, #1\n"
                         "bne 1b\n" : "+r"(d),"+r"(s),"+r"(n) : :
                         "r3","r4","r5","r6","r7","r8","r9","r10","cc","memory");
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
        return;
    }
#endif
    uint16_t *d=dst;volatile const uint16_t *s=src;
    for(uint32_t i=0;i<bytes/2;i++)d[i]=s[i];
#ifndef HOME_THEMED_HOST_TEST
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
#endif
}
static void cardFrom(void *c,void *dst,uint32_t a,uint32_t bytes) {
    (void)c;cardCopy(dst,HT_PTR(const void,a),bytes);
}
static void cardTo(void *c,uint32_t a,const void *src,uint32_t bytes) {
    (void)c;cardCopy(HT_PTR(void,a),src,bytes);
}
static const hc_io cardIo = {NULL, cardR8, cardR16, cardR32, cardW8, cardW32,
                              cardFrom, cardTo, cardWaitFrame, cardW16};


static uint32_t cardBankReg(unsigned i) { return 0x04000240u+i+(i>=7); }
static void cardBegin(HomeThemedContext *ctx) {
    hdp_snapshot s; hdp_plan_t plan;
    cardReady=cardActive=cardIoFailed=cardPanel=0; cardCapture.result=HC_DENY_NO_BANK;
    for(unsigned i=0;i<4;i++)s.dma[i]=cardR32(0,0x040000B8u+12*i);
    s.capture=cardR32(0,0x04000064);s.power=cardR16(0,0x04000304);
    for(unsigned i=0;i<9;i++)s.bank[i]=cardR8(0,cardBankReg(i));
    if(!T.haveLaunch || !hdp_plan(&s,&plan) || plan.mainBank>1)return;
    cardMain=(uint32_t)plan.mainBank;
    cardGameD=s.bank[3];cardVisibleResume=0;
    if(hc_capture(&cardIo,cardSharp,HT_PTR(uint8_t,HOME_DISPLAY_SCRATCH_BASE),plan.mainBank,
                  T.launch->identityLo,T.launch->identityHi,&cardCapture)!=HC_OK)return;
    /* Twelve 32x32 Home tiles in the atlas's last 64 rows. Box-filter once. */
    uint16_t *top=HT_PTR(uint16_t,ctx->top);
    memset(cardHome,0,sizeof(cardHome));
    cardBackdropBase(top); /* photo card replaces the old Paused/page header */
    cpBackdrop(cardHome,top);
    cpRestImage(top,cardSharp);
    /* A small pause tab in unused atlas space, outside the12 background tiles. */
    const uint16_t flat=le16(T.bgBottom.data); /* backdrop, not the white label */
    cardBackdrop=flat;
    const uint16_t key=((flat&31)>20&&((flat>>5)&31)<12)?0x801fu:0xe59fu;
    for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++) {
        uint16_t p=0;
        if(x<12&&y<12)p=(x==0||x==11||y==0||y==11)?0xffffu:key;
        if((x==3||x==4||x==7||x==8)&&y>=3&&y<=8)p=0xffffu;
        cardHome[(32+y)*256+128+x]=p;
    }
    cardReady=1;ctx->version=3;
}
static void cardSprite(unsigned n,int x,int y,unsigned size,unsigned tile,unsigned matrix,unsigned priority,unsigned doubled) {
    cardOam[n*4]=(uint16_t)((y&255)|0x0d00u|(doubled?0x200u:0));
    cardOam[n*4+1]=(uint16_t)((x&511)|(matrix<<9)|(size<<14));
    cardOam[n*4+2]=(uint16_t)(0xf000u|(priority<<10)|tile);
}
/* The moving picture: twelve pieces laid out once on whole pixels
 * (home_card_motion.h cmGrid). Right and lower pieces are drawn in front, so a
 * pixel two pieces reach shows the piece that owns it. Matrices 2..13; 0 is
 * the resting half size and 1 the double-size Home backdrop. */
static void cardPicture(int32_t scale,int32_t dx,int32_t dy) {
    cmPiece piece[12];
    cmGrid(scale,dx,dy,piece);
    for(unsigned t=0;t<12;t++) {
        const unsigned m=2+t;
        cardSprite(11-t,piece[t].x,piece[t].y,3,(t/4)*256+(t%4)*8,m,1,0);
        cardOam[(4*m)*4+3]=piece[t].pa;cardOam[(4*m+1)*4+3]=0;
        cardOam[(4*m+2)*4+3]=0;cardOam[(4*m+3)*4+3]=piece[t].pd;
    }
}
static void cardPose(void) {
    for(unsigned i=0;i<128;i++){cardOam[i*4]=0x200;cardOam[i*4+1]=cardOam[i*4+2]=cardOam[i*4+3]=0;}
    /* Affine coordinates are around the sprite's centre, not its top-left. */
    for(unsigned y=0;y<3;y++)for(unsigned x=0;x<4;x++) {
        cardSprite(y*4+x,48+x*32,24+y*32,3,y*8*32+x*8,0,1,0);
        unsigned tile=y*4+x;
        cardSprite(12+tile,(int)x*64,(int)y*64,2,24*32+(tile/8)*4*32+(tile%8)*4,1,2,1);
    }
    cardOam[24*4]=0x0c00u|41;cardOam[24*4+1]=0x4000u|65;
    cardOam[24*4+2]=0xf000u|28*32|16;
    cardOam[3]=512;cardOam[15]=512; /* matrix0: half size */
    cardOam[19]=128;cardOam[31]=128; /* matrix1: double size */
}
#if HOME_CARD_RASTER_BENCH
#include "home_card_raster.h"
static uint16_t cardRasterSoft[12288];
static volatile uint32_t cardFilterTicks;
static volatile uint32_t cardRasterTicks[8],cardCopyTicks[8],cardRasterPixels[8],cardRasterBenchBad;
static void cardRasterTick(void *p){(void)htClock((HomeThemedContext *)p);}
/* Diagnostic only: render/copy while the base owner already has both engines
 * dark, then reconstruct the exact expected prefix before deferred readback. */
static void cardRasterBenchmark(HomeThemedContext *ctx,uint32_t base) {
 static const int32_t poses[8][4]={
  {64667,-211388,-341739,64841}, /* (0, 3) */
  {51047,-423303,-594852,102017}, /* (0, 8) */
  {40626,-145105,-590159,-6525}, /* (0, 13) */
  {32768,0,-524288,0}, /* (0, 33) */
  {45386,-93370,-465710,-11376}, /* (13, 14) */
  {61884,-15127,-89753,-3329}, /* (13, 17) */
  {39825,0,-417736,0}, /* (33, 34) */
  {60967,0,-81050,0}, /* (33, 37) */
};
 uint16_t *top=HT_PTR(uint16_t,ctx->top);
 uint32_t filterStart=htClock(ctx);crDownsample(cardRasterSoft,cardSharp,cardRasterTick,ctx);cardFilterTicks=htClock(ctx)-filterStart;
 for(unsigned i=0;i<8;i++) {
  cardBackdropBase(top);uint32_t begin=htClock(ctx);
  cardRasterPixels[i]=crRaster(top,cardSharp,cardRasterSoft,poses[i][0],poses[i][1],poses[i][2],poses[i][3],cardRasterTick,ctx);
  cardRasterTicks[i]=htClock(ctx)-begin;begin=htClock(ctx);
  for(unsigned off=0;off<98304;off+=12288){cardTo(0,base+off,(uint8_t *)top+off,12288);htClock(ctx);}
  cardCopyTicks[i]=htClock(ctx)-begin;
  for(unsigned j=0;j<49152;j++){if(!(j&511))htClock(ctx);cardRasterBenchBad+=(cardR16(0,base+j*2)!=top[j]);}
 }
 cpRestImage(top,cardSharp);cardTo(0,base,top,98304);htClock(ctx);
}
#endif
static void cardEnter(HomeThemedContext *ctx) {
    (void)ctx;
    uint32_t base=0x06800000u+cardMain*0x20000u;
    cardFrom(0,cardSavedOam,0x07000000,1024);
    cardFrom(0,cardTail,base+98304,32768);
    for(unsigned i=0;i<9;i++)cardBanks[i]=cardR8(0,cardBankReg(i));
    cardDisp=cardR32(0,0x04000000);cardBlend=cardR16(0,0x04000050);cardAlpha=cardR16(0,0x04000052);
    cardScale=(cmSpring){65536,0};cardX=(cmSpring){0,0};cardY=(cmSpring){0,0};
    cardMotion=1;cardMotionFrame=0;cardResumeAt=0;cardHotkeyHeld=(ctx->keys&644u)==644u;
    cardPose();
    cardPicture(65536,0,0);
    cardOam[24*4]=0x200;
#if HOME_CARD_RASTER_BENCH
    cardRasterBenchmark(ctx,base);
#endif
    cardTo(0,base+98304,cardHome,32768);
    cardTo(0,0x07000000,cardOam,1024);
    if (!(ctx->keys & 0x40000000u)) cardWaitFrame(0);
    /* Disable competing main-OBJ mappings; their bytes remain untouched. */
    for(unsigned i=0;i<7;i++)if(i!=2 && i!=3 && (cardBanks[i]&0x87)==0x82)cardW8(0,cardBankReg(i),0);
    cardW8(0,cardBankReg(cardMain),0x82);
    cardW16(0,0x04000050,0);cardW16(0,0x04000052,0);
    cardW32(0,0x04000000,0x00011020); /* graphics, bitmap OBJ, 256-wide atlas */
    cardActive=1;++cardEntries;
}
/* Geometry-only first A2 slice: the owner transaction is unchanged. */
static int cardDelayResume(unsigned action) {
    if(!cardActive || action!=HOME_THEMED_RESUME)return 0;
    if(cardMotion<3){cardResumeAt=cardMotionFrame;cardMotion=3;cardMotionFrame=0;}
    return cardMotion!=5;
}
static void cardAdvance(void) {
    if(!cardActive || cardMotion==2 || cardMotion==5)return;
    unsigned line=cardR16(0,0x04000006);
    if(line<192 || line>250)return; /* OAM changes only in a bounded VBlank slot. */
    if(cardMotion==4){cardMotion=5;return;}
    ++cardMotionFrame;
    if(cardMotion==1) {
        if(cardMotionFrame==1)cardY.v=-2*65536;
        if(cardMotionFrame==3)cardX.v-=251221; /* no rotation kick: see cmGrid */
        cmStep(&cardScale,cardMotionFrame>=3?32768:65536,&cmOutScale);
        cmStep(&cardX,0,&cmOutPosition);cmStep(&cardY,-8*65536,&cmOutPosition);
        if(cardMotionFrame>=33) {
            cardScale=(cmSpring){32768,0};cardX=(cmSpring){0,0};
            cardY=(cmSpring){-8*65536,0};cardMotion=2;
        }
    } else {
        cmStep(&cardScale,65536,&cmInScale);cmStep(&cardX,0,&cmInPosition);
        cmStep(&cardY,0,&cmInPosition);
        int32_t sx=cardScale.x-65536,x=cardX.x,y=cardY.x;
        if(sx>-263 && sx<263 && x>-22938 && x<22938 && y>-22938 && y<22938) {
            cardScale=(cmSpring){65536,0};cardX=cardY=(cmSpring){0,0};cardMotion=4;
        }
    }
    cardPose();
    if(cardMotion!=2) {
        cardPicture(cardScale.x,cardX.x,cardY.x);
        cardOam[24*4]=0x200;
    }
    cardTo(0,0x07000000,cardOam,1024);
}
static int cardLeave(HomeThemedContext *ctx) {
    if(!cardActive){ctx->version=2;return HOME_THEMED_OK;}
    uint32_t base=0x06800000u+cardMain*0x20000u;
    cardWaitFrame(0);
    /* Narrow continuous-return path: the paused game did not use D for its
     * main engine. Keep the other screen on a flat theme colour while D holds
     * the sharp capture, then the base owner restores main before touching D. */
    cardVisibleResume=(ctx->action==HOME_THEMED_RESUME && cardMotion==5 && cardGameD==0x84 && !cardBad);
    if(cardVisibleResume) {
        cardSubPalette=cardR16(0,0x05000400);
        cardW16(0,0x05000400,cardBackdrop);
        cardW32(0,0x04001000,0x10000); /* graphics, no layers: readable palette0 */
        cardW8(0,cardBankReg(3),0x80);
        cardTo(0,0x06860000,cardSharp,98304);
        for(unsigned i=0;i<49152;i++)cardBad+=(cardR16(0,0x06860000+i*2)!=cardSharp[i]);
        cardWaitFrame(0);
        cardW32(0,0x04000000,0xe0000); /* VRAM display D, sharp full-size */
    }
    cardW8(0,cardBankReg(cardMain),0x80);
    if(!cardVisibleResume)cardW32(0,0x04000000,cardDisp);
    cardTo(0,base+98304,cardTail,32768);
    cardTo(0,0x07000000,cardSavedOam,1024);
    for(unsigned i=0;i<16384;i++)cardBad+=(cardR16(0,base+98304+i*2)!=cardTail[i]);
    for(unsigned i=0;i<512;i++)cardBad+=(cardR16(0,0x07000000+i*2)!=cardSavedOam[i]);
    for(unsigned i=0;i<9;i++)if(!cardVisibleResume||i!=3)cardW8(0,cardBankReg(i),cardBanks[i]);
    cardW16(0,0x04000050,cardBlend);cardW16(0,0x04000052,cardAlpha);
    for(unsigned i=0;i<9;i++)cardBad+=(cardR8(0,cardBankReg(i))!=((cardVisibleResume&&i==3)?0x80:cardBanks[i]));
    cardBad+=(cardR16(0,0x04000050)!=cardBlend)+(cardR16(0,0x04000052)!=cardAlpha)+(cardR32(0,0x04000000)!=(cardVisibleResume?0xe0000:cardDisp));
    cardActive=0;++cardRestores;ctx->version=cardVisibleResume?4:2;
    return cardBad?HOME_THEMED_BAD_CTX:HOME_THEMED_OK;
}
static int cardFinishResume(HomeThemedContext *ctx) {
    if(cardVisibleResume) {
        cardW16(0,0x05000400,cardSubPalette);
        cardBad+=(cardR16(0,0x05000400)!=cardSubPalette);
        cardVisibleResume=0;
    }
    ctx->version=2;
    return cardBad?HOME_THEMED_BAD_CTX:HOME_THEMED_OK;
}
