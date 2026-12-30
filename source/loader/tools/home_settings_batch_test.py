#!/usr/bin/env python3
"""Execute actual ARM7 settingsServe/sdServe with mapped hardware doubles."""
from pathlib import Path
import subprocess,sys
r=Path(__file__).resolve().parents[1];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
s=(r/'retail/cardenginei/arm7/source/homeGuestService.c').read_text()
body=s[s.index('static bool sdBufferOk('):s.index('\n/* The card cache\'s refill')]
# Only hardware-address translation changes. Bounds still see 32-bit DS addresses.
body=body.replace('(u8 *)buffer','hostBuffer(buffer)').replace('(const volatile u8 *)buffer','hostBuffer(buffer)').replace('(u8*)buf','hostBuffer(buf)')
prefix=r'''
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "home_supervisor.h"
#include "home_settings_service.h"
typedef uint32_t u32;typedef uint8_t u8;
static HsvLink link;static HomeGuestSd box;static HsvSettingsMap fixtureMap;static HgsRecordWork fixtureWork;
static uint8_t buffer[32*512] __attribute__((aligned(32))),disk[512][512];
static unsigned reads,writes,failRead,readyOk=1,stops;
#undef HSV_RES_SD
#undef HSV_SETTINGS_MAP_ADDR
#undef HSV_SETTINGS_WORK_ADDR
#define HSV_RES_SD ((uintptr_t)&box)
#define HSV_SETTINGS_MAP_ADDR ((uintptr_t)&fixtureMap)
#define HSV_SETTINGS_WORK_ADDR ((uintptr_t)&fixtureWork)
#define BASE 0x02001000u
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static u8 *hostBuffer(u32 address){CHECK(address>=BASE && address<BASE+sizeof buffer);return buffer+(address-BASE);}
int home_sdmmc_ready(void){return readyOk==1||(readyOk==2&&stops);} /* 2: only after it was stopped */
void home_sdmmc_stop(void){++stops;}
int home_sdmmc_record(u32 cmd,u32 sector,u8 *data){CHECK(sector>=1000&&sector<1512);CHECK(cmd==0x33C12||cmd==0x52C19);
 if(cmd==0x52C19){++writes;memcpy(disk[sector-1000],data,512);return 1;}
 if(++reads==failRead)return 0;memcpy(data,disk[sector-1000],512);return 1;}
#define B4DS 1 /* the lid's sleep has its own proof; here only the card */
static bool my_sdio_ReadSectors(u32 sector,u32 count,void *data){(void)sector;(void)count;(void)data;return true;}
'''
main=r'''
static void reset(void){
 memset(&link,0,sizeof link);memset(&box,0,sizeof box);memset(&fixtureWork,0,sizeof fixtureWork);memset(disk,0,sizeof disk);
 link.lent.count=1;link.lent.r[0].start=BASE;link.lent.r[0].end=BASE+sizeof buffer;
 fixtureWork.enabled=1;fixtureMap.magic=HGS_MAP_MAGIC;for(unsigned n=0;n<512;n++)fixtureMap.sectors[n]=1000+(n^1u);fixtureMap.crc=hgsMapCrc(&fixtureMap);
 memset(buffer,0xcc,sizeof buffer);reads=writes=failRead=stops=0;readyOk=1;
}
static unsigned request(unsigned op,unsigned index,unsigned count,unsigned address){
 box.req.op=op;box.req.sector=index;box.req.count=count;box.req.buffer=address;++box.req.seq;sdServe(&link);
 CHECK(box.rep.seq==box.req.seq);return box.rep.status;
}
int main(void){
 reset();for(unsigned n=0;n<512;n++)memset(disk[n],n&255,512);
 CHECK(request(HGS_SD_READ,480,32,BASE)==HGA_SD_OK&&box.rep.sectors==32&&reads==32&&!writes);
 for(unsigned n=0;n<32;n++)for(unsigned k=0;k<512;k++)CHECK(buffer[n*512+k]==((480+n)^1u)%256);
 for(unsigned n=1;n<=32;n++){reset();CHECK(request(HGS_SD_READ,512-n,n,BASE)==HGA_SD_OK&&box.rep.sectors==n&&reads==n);}
 const unsigned counts[]={0,33,UINT32_MAX};
 for(unsigned n=0;n<3;n++){reset();CHECK(request(HGS_SD_READ,0,counts[n],BASE)==HGA_SD_BAD_REQUEST&&!reads);}
 const unsigned indexes[]={481,512,UINT32_MAX};
 for(unsigned n=0;n<3;n++){reset();CHECK(request(HGS_SD_READ,indexes[n],32,BASE)==HGA_SD_BAD_REQUEST&&!reads);}
 reset();CHECK(request(HGS_SD_READ,0,32,BASE+32)==HGA_SD_BAD_BUFFER&&!reads);
 reset();CHECK(request(HGS_SD_READ,0,1,BASE+1)==HGA_SD_BAD_BUFFER&&!reads);
 reset();link.lent.r[0].end=BASE+512;CHECK(request(HGS_SD_READ,0,32,BASE)==HGA_SD_BAD_BUFFER&&!reads);
 reset();fixtureMap.crc^=1;CHECK(request(HGS_SD_READ,0,32,BASE)==HGA_SD_WRITES_OFF&&!reads);
 reset();fixtureWork.enabled=0;CHECK(request(HGS_SD_READ,0,32,BASE)==HGA_SD_WRITES_OFF&&!reads);
 for(unsigned failure=1;failure<=32;failure++){
  reset();failRead=failure;CHECK(request(HGS_SD_READ,0,32,BASE)==HGS_SD_UNCERTAIN);
  CHECK(box.rep.sectors==0&&reads==failure&&fixtureWork.uncertain&&!writes);
  failRead=0;CHECK(request(HGS_SD_READ,0,32,BASE)==HGA_SD_OK&&!fixtureWork.uncertain);
 }
 reset();readyOk=0;CHECK(request(HGS_SD_READ,0,32,BASE)==HGS_SD_UNCERTAIN&&!reads&&fixtureWork.uncertain);
 reset();readyOk=2;CHECK(request(HGS_SD_READ,0,32,BASE)==HGA_SD_OK&&reads==32&&stops==1&&!fixtureWork.uncertain);
 reset();CHECK(request(HGS_SD_COMMIT,0,2,BASE)==HGA_SD_BAD_REQUEST&&!reads&&!writes);
 reset();int32_t values[29]={0};values[3]=2;CHECK(hgsRecordBuild(buffer,"sample.nds",1,8,values));
 CHECK(request(HGS_SD_COMMIT,0,1,BASE)==HGA_SD_OK&&box.rep.sectors==1&&writes==1&&reads==3);
 CHECK(link.a7p.sdWrites==1&&hgsRecordValid(disk[1])&&!hgsRecordValid(disk[0]));
 puts("PASS actual ARM7 dispatcher: mapped batches1..32, full range/buffer/fixtureMap/capability, every partial failure+retry, single-sector commit/readback");
}
'''
variants={'actual':body,'one-sector-buffer-mutant':body.replace('sdBufferOk(L, buf, count << 9)','sdBufferOk(L, buf, 512)'), 'partial-success-mutant':body.replace('if (!settingsRead(0, map->sectors[index + i], hostBuffer(buffer) + i * 512u)) return HGS_SD_UNCERTAIN;', 'if (!settingsRead(0, map->sectors[index + i], hostBuffer(buffer) + i * 512u)) return HGA_SD_OK;')}
for name,code in variants.items():
 if name!='actual':assert code!=body,name
 src=out/(name+'.c');src.write_text(prefix+code+main);exe=out/name
 subprocess.run(['clang','-std=c11','-Wall','-Wextra','-Werror','-Wno-unknown-attributes','-fsanitize=address,undefined','-I',str(r/'retail/common/include'),str(src),'-o',str(exe)],check=True)
 cp=subprocess.run([str(exe)],capture_output=True,text=True);(out/(name+'.log')).write_text(cp.stdout+cp.stderr)
 if name=='actual':print(cp.stdout,end='');assert cp.returncode==0,cp.stderr
 else:assert cp.returncode!=0,name;print('PASS negative rejects',name,cp.returncode)
# Power polls remain adjacent to each bounded service call in production.
assert '\t\tpowerServe(L);\n\t\tsdServe(L);\n\t\tpowerServe(L);' in s
print('PASS existing Power-before/after-request ordering retained')
