#include <assert.h>
#include <stdio.h>
#include "home_card_photo.h"
static uint16_t src[49152],out[49152],atlas[16384];
static uint16_t ref(const uint16_t *p) {
 unsigned v=0x8000;
 for(unsigned shift=0;shift<15;shift+=5)v|=(((((p[0]>>shift)&31)+((p[1]>>shift)&31)+((p[256]>>shift)&31)+((p[257]>>shift)&31)+2)/4)<<shift);
 return (uint16_t)v;
}
int main(void){
 unsigned seed=1;
 for(unsigned i=0;i<262144;i++) {
  for(unsigned j=0;j<4;j++){seed=seed*1664525u+1013904223u;src[(j/2)*256+j%2]=(uint16_t)(seed>>16);}
  assert(cpAverage(src)==ref(src));
 }
 for(unsigned p=0;p<65536;p++)for(unsigned shade=0;shade<=16;shade++) {
  unsigned v=0x8000;
  for(unsigned shift=0;shift<15;shift+=5)v|=(((((p>>shift)&31)*shade)/16)<<shift);
  assert(cpShade((uint16_t)p,shade)==v);
 }
 for(unsigned y=0;y<192;y++)for(unsigned x=0;x<256;x++)src[y*256+x]=0x8000|(x%32)|((y%32)<<5)|(((x+y)%32)<<10);
 cpRestImage(out,src);cpBackdrop(atlas,src);
 for(unsigned y=0;y<96;y++)for(unsigned x=0;x<128;x++){
  unsigned i=y*512+x*2;uint16_t p=cpAverage(src+i);
  assert(out[i]==p&&out[i+1]==p&&out[i+256]==p&&out[i+257]==p);
  assert(cpAtlas(x,y)<16384);
  if(x<31||x>=100||y<19||y>=73)assert(atlas[cpAtlas(x,y)]==p);
 }
 assert(atlas[cpAtlas(31,19)]==0xf39c);
 puts("PASS: exact packed-channel equivalence, box-filtered half-size pixels, atlas bounds and photo rim");
}
