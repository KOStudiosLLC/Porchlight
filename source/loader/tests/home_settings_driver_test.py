#!/usr/bin/env python3
"""Execute the actual bounded command and settings wrappers with MMIO mocks."""
import pathlib,re,subprocess,sys
root=pathlib.Path(__file__).resolve().parents[1]
out=pathlib.Path(sys.argv[1]);out.mkdir(exist_ok=True,parents=True)
src=(root/'retail/common/source/my_sdmmc.c').read_text()
hdr=(root/'retail/common/include/my_sdmmc.h').read_text()
def fun(name):
 m=re.search(r'^(?:static )?(?:void|int) '+name+r'\([^\n]*\)\s*\{',src,re.M);assert m,name
 start=m.start();at=src.index('{',start);depth=1;i=at+1
 while depth:
  depth+=(src[i]=='{')-(src[i]=='}');i+=1
 return src[start:i]
constants='\n'.join(l for l in hdr.replace('\\\n','').splitlines() if l.startswith('#define REG_') or l.startswith('#define TMIO_') or (l.startswith('#define CARD_') and 'BLOCKLEN' not in l))
struct=hdr[hdr.index('typedef struct mmcdevice'):hdr.index('} mmcdevice;')+len('} mmcdevice;')]
mock=r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef volatile u8 vu8;
static u32 hopSdBudget;
#define DATA32_SUPPORT
'''+constants+'\n'+struct+r'''
static struct mmcdevice handleSD;
static unsigned mode,issued,commands,fifoWrites,fifoReads,dataArg,dataBlocks,dataSent,forgets;
static u32 response=0x900,once,regs[512];
static void set_target(struct mmcdevice*c){(void)c;}
static u16 sdmmc_read16(u16 r){
 if(r==REG_SDSTATUS1)return mode==1||(mode==2&&issued)?TMIO_STAT1_CMD_BUSY:0;
 if(r==REG_SDSTATUS0)return mode==3?0:TMIO_STAT0_CMDRESPEND|TMIO_STAT0_DATAEND;
 if(r==REG_SDDATACTL32)return 0x100;
 if(r==REG_SDBLKLEN32)return 512;
 if(r==REG_SDRESP0)return response&65535;
 if(r==REG_SDRESP1)return (response|once)>>16;
 return regs[r];
}
static void sdmmc_write16(u16 r,u16 v){regs[r]=v;if(r==REG_SDCMD){issued=1;commands++;once=0;if(v==0x2C19||v==0x3C12){dataSent++;dataArg=regs[REG_SDCMDARG0]|regs[REG_SDCMDARG1]<<16;dataBlocks=regs[REG_SDBLKCOUNT];if(v==0x2C19&&forgets){forgets--;once=1u<<19;}}}}
static void sdmmc_mask16(u16 r,u16 a,u16 b){(void)r;(void)a;(void)b;}
static u32 sdmmc_read32(u16 r){assert(r==REG_SDFIFO32);fifoReads++;return 0x12345678;}
static void sdmmc_write32(u16 r,u32 v){assert(r==REG_SDFIFO32);(void)v;fifoWrites++;}
'''
ack=hdr[hdr.index('static inline void sdmmc_ack16('):];ack=ack[:ack.index('\n}')+2]  # the loader's own, from its header (since 2640e69)
body=ack+'\n'+'\n'.join(fun(n) for n in ['get_error','sdmmc_send_command_bounded','sdmmc_send_command','home_sdmmc_ready','home_sdmmc_wait','home_sdmmc_stop','home_sdmmc_lost','home_sdmmc_record'])
body=body.replace('int home_sdmmc_ready(void)','static u32 said;\nint home_sdmmc_ready(void)',1)
body+=''.join('\n'+l for l in (root/'retail/cardenginei/arm7/source/homeGuestService.c').read_text().splitlines() if l.startswith('#define home_sdmmc_'))
main=r'''
int main(void){
 u32 buffer[128]={0};handleSD.initarg=7;handleSD.isSDHC=1;
 assert(home_sdmmc_ready());assert(commands==1);
 unsigned before=commands;response=0xe00;assert(!home_sdmmc_ready());assert(commands-before==128);
 response=0x900|(1u<<22);assert(!home_sdmmc_ready());response=0x900;
 mode=1;issued=0;before=commands;sdmmc_send_command_bounded(&handleSD,0x1040d,0,4);assert(get_error(&handleSD)&&commands==before);
 mode=2;issued=0;sdmmc_send_command_bounded(&handleSD,0x1040d,0,4);assert(get_error(&handleSD));
 mode=3;issued=0;sdmmc_send_command_bounded(&handleSD,0x1040d,0,4);assert(get_error(&handleSD));
 mode=0;issued=0;sdmmc_send_command(&handleSD,0x1040d,0);assert(!get_error(&handleSD));
 assert(home_sdmmc_write_record(900,(u8*)buffer));assert(fifoWrites==128&&dataBlocks==1&&dataArg==900&&dataSent==1);
 forgets=1;assert(home_sdmmc_write_record(900,(u8*)buffer));assert(dataSent==3);
 forgets=2;assert(!home_sdmmc_write_record(900,(u8*)buffer));assert(dataSent==5&&!forgets);
 handleSD.isSDHC=0;assert(home_sdmmc_read_record(9,(u8*)buffer));assert(fifoReads==128&&dataArg==9*512&&buffer[127]==0x12345678);
 puts("PASS actual bounded SD driver: busy-before-command and completion timeout, READY/TRAN vs programming/error, ordinary wrapper, one-sector PIO read/write, a write the card did not keep made once more and then said, SDHC addressing");
}
'''
p=out/'driver-test.c';p.write_text(mock+body+main)
subprocess.run(['clang','-std=c11','-Wno-pointer-to-int-cast','-Wno-macro-redefined','-fsanitize=address,undefined',str(p),'-o',str(out/'driver-test')],check=True)
subprocess.run([str(out/'driver-test')],check=True,timeout=20)
