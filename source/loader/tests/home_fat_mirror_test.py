#!/usr/bin/env python3
"""Actual ARM9 SD adapter with a mocked FIFO medium; ASan/UBSan fault cases."""
from pathlib import Path
import subprocess,sys
root=Path(__file__).resolve().parents[1];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
inc=out/'nds';(inc/'arm9').mkdir(parents=True)
(inc/'disc_io.h').write_text('''#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef uint32_t sec_t;typedef uint8_t u8;
typedef bool(*FN_MEDIUM_STARTUP)(void);typedef bool(*FN_MEDIUM_ISINSERTED)(void);typedef bool(*FN_MEDIUM_READSECTORS)(sec_t,sec_t,void*);typedef bool(*FN_MEDIUM_WRITESECTORS)(sec_t,sec_t,const void*);typedef bool(*FN_MEDIUM_CLEARSTATUS)(void);typedef bool(*FN_MEDIUM_SHUTDOWN)(void);
typedef struct {int type,features;FN_MEDIUM_STARTUP startup;FN_MEDIUM_ISINSERTED inserted;FN_MEDIUM_READSECTORS read;FN_MEDIUM_WRITESECTORS write;FN_MEDIUM_CLEARSTATUS clear;FN_MEDIUM_SHUTDOWN shutdown;} DISC_INTERFACE;
#define DEVICE_TYPE_DSI_SD 1
#define FEATURE_MEDIUM_CANREAD 1
#define FEATURE_MEDIUM_CANWRITE 2
''')
(inc/'fifomessages.h').write_text('''#pragma once
#define FIFO_SDMMC 1
#define SDMMC_HAVE_SD 2
#define SDMMC_SD_START 3
#define SDMMC_SD_IS_INSERTED 4
#define SDMMC_SD_READ_SECTORS 5
#define SDMMC_SD_WRITE_SECTORS 6
typedef struct {int type;struct {uint32_t startsector,numsectors;void*buffer;}sdParams;} FifoMessage;
''')
(inc/'fifocommon.h').write_text('''#pragma once
void fifoSendValue32(int,int);int fifoCheckValue32(int);void fifoWaitValue32(int);int fifoGetValue32(int);void fifoSendDatamsg(int,int,u8*);
''')
(inc/'system.h').write_text('#pragma once\n')
(inc/'arm9/cache.h').write_text('#pragma once\nvoid DC_FlushRange(const void*,unsigned);\n')
code=r'''
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "nds/disc_io.h"
#include "nds/fifomessages.h"
static unsigned char disk[2400][512];static int answer,calls,failAt,dropAt,corruptAt,writes;
static int sharedScratch(const void*,unsigned);
void fifoSendValue32(int a,int b){(void)a;answer=b==SDMMC_SD_START?0:1;}
int fifoCheckValue32(int a){(void)a;return 1;}void fifoWaitValue32(int a){(void)a;}
int fifoGetValue32(int a){(void)a;return answer;}void DC_FlushRange(const void*p,unsigned n){(void)p;(void)n;}
void fifoSendDatamsg(int a,int n,u8*b){(void)a;(void)n;FifoMessage*m=(FifoMessage*)b;unsigned s=m->sdParams.startsector,c=m->sdParams.numsectors;assert(c&&s+c<=2400);++calls;answer=0;if(calls==failAt){answer=1;return;}if(m->type==SDMMC_SD_READ_SECTORS){assert(sharedScratch(m->sdParams.buffer,c*512));memcpy(m->sdParams.buffer,disk[s],c*512);}else{++writes;if(calls!=dropAt)memcpy(disk[s],m->sdParams.buffer,c*512);if(calls==corruptAt)disk[s][31]^=1;}}
#include "DRIVER"
static int sharedScratch(const void*p,unsigned n){uintptr_t a=(uintptr_t)p,lo=(uintptr_t)&homeFatVolume,hi=lo+sizeof(homeFatVolume);return !(a&31)&&a>=lo&&a<=hi&&n<=hi-a;}
static void w16(unsigned char*p,unsigned v){p[0]=v;p[1]=v>>8;}static void w32(unsigned char*p,unsigned v){w16(p,v);w16(p+2,v>>16);}
static void setup(int fat32,int partitioned){memset(disk,0,sizeof(disk));answer=calls=failAt=dropAt=corruptAt=writes=0;unsigned start=partitioned?63:0;unsigned char*b=disk[start];b[0]=0xeb;w16(b+11,512);b[13]=1;w16(b+14,32);b[16]=2;w16(b+510,0xaa55);if(fat32){w32(b+32,32+2*513+65530);w32(b+36,513);w32(b+44,2);memcpy(b+82,"FAT32   ",8);}else{w16(b+17,512);w16(b+22,20);w16(b+19,32+40+32+5000);memcpy(b+54,"FAT16   ",8);}if(partitioned){b=disk[0];b[0x1be]=0x80;b[0x1c2]=fat32?12:6;w32(b+0x1c6,start);w32(b+0x1ca,fat32?32+1026+65530:5104);w16(b+510,0xaa55);}assert(my_sdio_Startup());calls=0;}
int main(void){unsigned char b[1536];memset(b,0xa5,sizeof(b));
for(int ft=0;ft<2;ft++)for(int part=0;part<2;part++){setup(ft,part);unsigned first=homeFatVolume.first,size=homeFatVolume.sectors;assert(first==32u+(unsigned)part*63u&&size==(ft?513:20));assert(my_sdio_WriteSectors(first+3,1,b));assert(!memcmp(disk[first+3],b,512)&&!memcmp(disk[first+size+3],b,512)&&writes==2);assert(my_sdio_WriteSectors(first+2*size+2,2,b));assert(writes==3);}
/* Every actual FIFO operation in a mirrored write (both written, both read back) must fail closed. */
for(int op=1;op<=4;op++){setup(1,1);failAt=op;assert(!my_sdio_WriteSectors(100,1,b));int before=calls;assert(!my_sdio_WriteSectors(100,1,b)&&calls==before&&homeFatVolume.failed);}
for(int op=1;op<=2;op++){setup(1,1);dropAt=op;assert(!my_sdio_WriteSectors(100,1,b)&&homeFatVolume.failed);setup(1,1);corruptAt=op;assert(!my_sdio_WriteSectors(100,1,b)&&homeFatVolume.failed);}
setup(1,1);disk[613][0]=1;assert(my_sdio_WriteSectors(100,1,b)&&writes==2&&calls==4&&!memcmp(disk[100],b,512)&&!memcmp(disk[613],b,512)); /* a second copy left behind by another program: both are the new one */
setup(1,1);disk[613][0]=1;assert(my_sdio_WriteSectors(613,1,b)&&writes==0&&calls==0&&disk[613][0]==1); /* the second copy is never written on its own */
setup(1,1);assert(my_sdio_WriteSectors(94,2,b));assert(!memcmp(disk[94],b,512)&&!memcmp(disk[95],b+512,512)&&!memcmp(disk[608],b+512,512));
setup(1,1);memset(b+512,0,512);assert(my_sdio_WriteSectors(607,2,b));assert(!memcmp(disk[607],b,512)&&!memcmp(disk[1120],b,512)&&writes==2); /* page extends into the second copy */
setup(1,1);memset(b+512,0x5a,512);assert(my_sdio_WriteSectors(607,2,b)&&writes==2&&disk[608][0]==0&&!memcmp(disk[1120],b,512)); /* what an old page holds of it is not written */
setup(1,1);assert(!my_sdio_WriteSectors(UINT32_MAX,2,b));assert(!my_sdio_WriteSectors(100,0,b));
setup(1,1);disk[63][40]=0x80;assert(my_sdio_Startup()&&!homeFatVolume.sectors);assert(my_sdio_WriteSectors(100,1,b)&&writes==1); /* active-FAT layout left to library; loader refuses capability */
setup(1,1);disk[63][16]=1;assert(my_sdio_Startup()&&!homeFatVolume.sectors);
setup(1,1);calls=0;failAt=1;assert(!my_sdio_Startup());setup(1,1);calls=0;failAt=2;assert(!my_sdio_Startup());
puts("PASS actual ARM9 driver: FAT16/FAT32 MBR/superfloppy, fresh mirrored writes/readback, data passthrough, FAT boundaries, all four IO failures, dropped/partial writes, a second copy left behind is brought up to date by the write, never written on its own, geometry/overflow and startup failure");}
'''.replace('DRIVER',str(root/'retail/arm9/source/my_sd.c'))
(out/'driver-test.c').write_text(code)
subprocess.run(['clang','-std=c11','-Wall','-Wextra','-Werror','-DHOME_GUEST','-fsanitize=address,undefined','-I',str(out),'-I',str(root/'retail/arm9/include'),str(out/'driver-test.c'),'-o',str(out/'driver-test')],check=True)
subprocess.run([str(out/'driver-test')],check=True)
