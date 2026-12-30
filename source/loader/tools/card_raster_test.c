#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "home_card_raster.h"
static uint16_t source[49152],out[49152],ref[49152],soft[12288];
int main(void){
 for(unsigned i=0;i<49152;i++)source[i]=(i*71+i/256)|0x8000;
 crDownsample(soft,source,0,0);memset(out,0,sizeof out);assert(crRaster(out,source,soft,65536,0,0,0,0,0)==49152);assert(!memcmp(out,source,sizeof out));
 cpRestImage(ref,source);crDownsample(soft,source,0,0);memset(out,0,sizeof out);assert(crRaster(out,source,soft,32768,0,-8*65536,0,0,0)==12288);
 for(unsigned y=0;y<96;y++)for(unsigned x=0;x<128;x++)assert(out[(y+40)*256+x+64]==ref[y*512+x*2]);
 for(unsigned i=0;i<49152;i++)source[i]=0xffff;
 crDownsample(soft,source,0,0);
 for(int s=32768;s<=65536;s+=379)for(int angle=-2;angle<=2;angle++){
  memset(out,0,sizeof out);crRaster(out,source,soft,s,-90000,-400000,angle*65536,0,0);
  double rad=angle*3.141592653589793/180,cs=cos(rad),sn=sin(rad),scale=s/65536.;
  for(int y=0;y<192;y++)for(int x=0;x<256;x++){
   double xx=x-128+90000/65536.,yy=y-96+400000/65536.;
   double u=(xx*cs+yy*sn)/scale+128,v=(-xx*sn+yy*cs)/scale+96;
   if(u>=4&&u<252&&v>=4&&v<188)assert(out[y*256+x]==0xffff);
  }
 }
 puts("PASS: sharp identity bit-exact, filtered half-size matches A, whole-picture coverage across435 fractional/rotated poses");
}
