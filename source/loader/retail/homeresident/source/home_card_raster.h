#ifndef HOME_CARD_RASTER_H
#define HOME_CARD_RASTER_H
#include "home_card_motion.h"
#include "home_card_photo.h"
/* One inverse transform for the complete picture. Background is already in out.
 * A treated sample is the same box-filtered half-resolution image as A's rest.
 * Source and destination must be distinct256x192 RGB15 buffers. */
static uint16_t crMix(uint16_t sharp,uint16_t soft,unsigned w) {
 unsigned iw=16-w;
 uint32_t rb=(sharp&0x7c1fu)*iw+(soft&0x7c1fu)*w+0x2008u;
 uint32_t g=(sharp&0x03e0u)*iw+(soft&0x03e0u)*w+0x0100u;
 return (uint16_t)(0x8000u|((rb>>4)&0x7c1fu)|((g>>4)&0x03e0u));
}
static void crDownsample(uint16_t *soft,const uint16_t *sharp,void (*tick)(void *),void *clock) {
 for(unsigned y=0;y<96;y++){if(tick && !(y&7))tick(clock);for(unsigned x=0;x<128;x++)soft[y*128+x]=cpAverage(sharp+y*512+x*2);}
}
static int crFloorDiv(int a,int b){int q=a/b;return q-((a<0)&&(a%b));}
static int crCeilDiv(int a,int b){return -crFloorDiv(-a,b);}
/* Clip an entire scanline against the two inverse-coordinate intervals.
 * No per-pixel clipping or independent tile origins remain. */
static void crClip(int origin,int step,int limit,int *lo,int *hi) {
 if(!step){if(origin<0||origin>=limit)*hi=*lo;return;}
 int a,b;
 if(step>0){a=crCeilDiv(-origin,step);b=crFloorDiv(limit-1-origin,step)+1;}
 else{a=crCeilDiv(origin-limit+1,-step);b=crFloorDiv(origin,-step)+1;}
 if(a>*lo)*lo=a;if(b<*hi)*hi=b;
}
#if defined(__arm__) && !defined(HOME_THEMED_HOST_TEST)
__attribute__((target("arm"),optimize("O2"),noinline))
#endif
static unsigned crRaster(uint16_t *out,const uint16_t *sharp,const uint16_t *soft,int32_t scale,
                         int32_t dx,int32_t dy,int32_t angle,
                         void (*tick)(void *),void *clock) {
 if(scale<32768||scale>65536)return 0;
 cmPose m=cmTile(scale,dx,dy,angle,0,0);
 int64_t cx=(128ll<<16)+dx,cy=(96ll<<16)+dy;
 int32_t rowU=32768-(int32_t)((cx*m.pa+cy*m.pb)>>16);
 int32_t rowV=24576-(int32_t)((cx*m.pc+cy*m.pd)>>16);
 unsigned weight=(unsigned)(65536-scale)*16/32768,drawn=0;
 for(unsigned y=0;y<192;y++) {
  if(tick && !(y&15))tick(clock);
  int lo=0,hi=256;crClip(rowU,m.pa,65536,&lo,&hi);crClip(rowV,m.pc,49152,&lo,&hi);
  if(hi>lo) {
   int32_t u=rowU+lo*m.pa,v=rowV+lo*m.pc;
   uint16_t *dst=out+y*256+lo,*end=out+y*256+hi;
   drawn+=(unsigned)(hi-lo);
   if(weight==0) {
    do{*dst++=sharp[(v&0xff00)+(u>>8)]|0x8000u;u+=m.pa;v+=m.pc;}while(dst!=end);
   } else if(weight==16) {
    do{*dst++=soft[((v>>9)<<7)+(u>>9)]|0x8000u;u+=m.pa;v+=m.pc;}while(dst!=end);
   } else {
    do{uint16_t a=sharp[(v&0xff00)+(u>>8)],b=soft[((v>>9)<<7)+(u>>9)];
     *dst++=crMix(a,b,weight);u+=m.pa;v+=m.pc;
    }while(dst!=end);
   }
  }
  rowU+=m.pb;rowV+=m.pd;
 }
 return drawn;
}
#endif
