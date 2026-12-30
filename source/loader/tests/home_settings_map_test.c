#include "home_protect_builder.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t fats[2][8192];
static unsigned failLba;
static unsigned char raw[HSV_PROTECT_BYTES];
static HsvSettingsMap map;
static HpbWorkspace workspace;
static void put16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static int rd(void*c,uint32_t lba,uint8_t*p){(void)c;if(lba==failLba)return 0;memset(p,0,512);if(!lba){memcpy(p+0x36,"FAT",3);put16(p+510,0xaa55);put16(p+11,512);p[13]=1;put16(p+14,1);p[16]=2;put16(p+17,16);put16(p+19,8192);put16(p+22,32);return 1;}if(lba>=1&&lba<65){unsigned copy=(lba-1)/32,offset=((lba-1)%32)*256;for(unsigned i=0;i<256;i++)put16(p+i*2,fats[copy][offset+i]);return 1;}return 0;}
static void setup(void){memset(fats,0,sizeof fats);memset(raw,0,sizeof raw);failLba=~0u;for(unsigned copy=0;copy<2;copy++){fats[copy][1000]=1001;fats[copy][1001]=0xffff;for(unsigned i=2;i<514;i++)fats[copy][i]=i==513?0xffff:i+1;}}
static int protect(void){HpbFile f={1000,1024};return hpbBuild((HsvProtect*)raw,sizeof raw,rd,0,&f,1,&workspace);}
static int build(void){return hpbMapSettings((HsvProtect*)raw,&map,2,rd,0,&workspace);}
int main(void){
 setup();assert(!protect());assert(!build());assert(map.magic==HGS_MAP_MAGIC&&map.crc==hpbSettingsMapCrc(&map));for(unsigned i=0;i<512;i++)assert(map.sectors[i]==66+i);
 setup();assert(!protect());for(unsigned c=0;c<2;c++){for(unsigned i=0;i<512;i++)fats[c][2+i*2]=i==511?0xffff:4+i*2;}assert(build()==HPB_CHAIN&&map.magic==0); // overlaps busy cluster1000
 setup();assert(!protect());fats[0][2]=1000;fats[1][2]=1000;assert(build()==HPB_CHAIN&&!map.magic);
 setup();assert(!protect());fats[0][513]=2;fats[1][513]=2;assert(build()==HPB_CHAIN&&!map.magic);
 setup();assert(!protect());fats[0][3]=0xffff;fats[1][3]=0xffff;assert(build()==HPB_CHAIN&&!map.magic);
 setup();assert(!protect());fats[1][2]=4;assert(build()==HPB_FAT_COPY&&!map.magic);
 setup();assert(!protect());failLba=1;assert(build()==HPB_READ&&!map.magic);
 setup();assert(!protect());((HsvProtect*)raw)->crc^=1;assert(build()==HPB_CHAIN&&!map.magic);
 puts("PASS actual loader map: exact512 data sectors, busy-file overlap, loop/short/extra chain, mismatched FAT mirror, IO failure and bad protection CRC fail closed");
}
